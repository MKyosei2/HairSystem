#include "Foundation.h"
#include <charconv>
#include <set>
#include <stdexcept>
#include <array>
namespace experiment {
namespace {
bool uintField(const Json& j,const char* key,std::uint64_t& out){
    auto it=j.object.find(key);
    if(it==j.object.end()||it->second.kind!=Json::Kind::Number)return false;
    const auto& s=it->second.scalar;auto r=std::from_chars(s.data(),s.data()+s.size(),out);
    return r.ec==std::errc{}&&r.ptr==s.data()+s.size();
}
bool boolField(const Json& j,const char* key,bool& out){
    auto it=j.object.find(key);
    if(it==j.object.end()||it->second.kind!=Json::Kind::Bool)return false;
    out=it->second.scalar=="true";return true;
}
constexpr std::array<const char*,14> reasons={"optimized_full_dynamic","warmup","hold","missing_warmup_counters","topology","edit","dependency","dynamic_ratio","payload_overflow","gpu_request","repair_failure","false_static","ewma","pre_solve_admission"};
}
Json auditDecisionLog(const fs::path& path,std::uint64_t start,std::uint64_t stop,bool bounded){
    if(bounded&&stop<=start)throw std::runtime_error("Invalid decision audit frame range");
    auto bytes=readFile(path);std::string_view s(bytes);
    if(s.substr(0,3)=="\xef\xbb\xbf")s.remove_prefix(3);
    std::set<std::uint64_t> seen,sources;
    std::map<std::string,Json> counts;std::map<std::string,std::uint64_t> tally;
    std::vector<Json> issues;std::uint64_t full=0,partial=0,unavailable=0,rows=0,lineNo=0;
    while(!s.empty()){
        auto end=s.find('\n');auto line=s.substr(0,end);if(end==std::string_view::npos)s={};else s.remove_prefix(end+1);
        ++lineNo;Json j;std::uint64_t frame=0;
        try{j=parseJson(line);if(!uintField(j,"frame",frame))throw std::runtime_error("invalid frame");}
        catch(...){issues.push_back(Json::string("line "+std::to_string(lineNo)+": invalid frame or JSON"));continue;}
        if(frame<start||(bounded&&frame>=stop))continue;
        if(!seen.insert(frame).second){issues.push_back(Json::string("duplicate frame "+std::to_string(frame)));continue;}
        ++rows;std::uint64_t mask=0,source=0;bool used=false,valid=false;
        if(!uintField(j,"full_dynamic_reason_mask",mask)||!boolField(j,"used_full_dynamic",used)||!boolField(j,"decision_counter_valid",valid)){++unavailable;continue;}
        auto problem=[&](const char* m){issues.push_back(Json::string("frame "+std::to_string(frame)+": "+m));};
        if(mask>>reasons.size()||bool(mask)!=used){problem("inconsistent decision mask");continue;}
        if(valid){if(!uintField(j,"decision_counter_source_frame",source)||source>frame||!sources.insert(source).second){problem("invalid/repeated decision counter source");continue;}}
        else if(mask&0xf80u){problem("counter reason without valid source");continue;}
        if(used)++full;else ++partial;
        for(unsigned i=0;i<reasons.size();++i)if(mask&(1ull<<i))++tally[reasons[i]];
    }
    for(auto kv:tally)counts[kv.first]=Json::number(kv.second);
    auto missing=bounded?stop-start-rows:0;
    return Json::record({{"status",Json::string(!issues.empty()?"INVALID":!rows||unavailable||missing?"INCONCLUSIVE":"OBSERVED")},
        {"rows",Json::number(rows)},{"full_dynamic_frames",Json::number(full)},{"partial_frames",Json::number(partial)},
        {"unavailable_rows",Json::number(unavailable)},{"unique_decision_counter_sources",Json::number(sources.size())},
        {"reason_counts",Json::record(counts)},{"missing_frames",bounded?Json::number(missing):Json{}},{"issues",Json::list(issues)},
        {"scope",Json::record({{"start_inclusive",Json::number(start)},{"stop_exclusive",bounded?Json::number(stop):Json{}}})},
        {"note",Json::string("Reasons may overlap; OBSERVED is not proof of hypothesis support or actual GPU dispatch.")}});
}
}
