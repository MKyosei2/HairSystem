#include "Foundation.h"
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>
#include <limits>
#include <algorithm>
namespace experiment {
namespace {
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
const Json& field(const Json& v,const std::string& k){need(v.kind==Json::Kind::Object&&v.object.count(k)==1,"Missing telemetry field");return v.object.at(k);}
std::string scalar(const Json& j){
    if(j.kind==Json::Kind::Number||j.kind==Json::Kind::String||j.kind==Json::Kind::Bool)return j.scalar;
    throw std::runtime_error("Non-scalar telemetry field");
}
double numeric(const std::string& s){
    double d=0;auto r=std::from_chars(s.data(),s.data()+s.size(),d,std::chars_format::general);
    need(r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&std::isfinite(d),"Invalid telemetry number");return d;
}
std::uint64_t integer(const std::string& s){
    std::uint64_t n=0;auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    need(r.ec==std::errc{}&&r.ptr==s.data()+s.size(),"Invalid telemetry integer");return n;
}
Json real(double v){
    need(std::isfinite(v),"Nonfinite statistic");char buf[128];
    auto r=std::to_chars(buf,buf+sizeof(buf),v,std::chars_format::general);
    need(r.ec==std::errc{},"Statistic serialization failed");return parseJson(std::string_view(buf,r.ptr-buf));
}
bool parity(const std::string& left,const Json& right){
    auto r=scalar(right);
    if(right.kind==Json::Kind::Bool)return left==r||left==(r=="true"?"1":"0")||left==(r=="true"?"True":"False");
    if(right.kind==Json::Kind::Number){
        // Integers (including uint64 masks and hashes) are compared without rounding.
        if(r.find_first_of(".eE")==std::string::npos&&r[0]!='-'){
            try{return integer(left)==integer(r);}catch(...){return false;}
        }
        try{return std::abs(numeric(left)-numeric(r))<=1e-6;}catch(...){return false;}
    }
    return left==r;
}
Json audit(const std::vector<std::vector<std::string>>& csv,const std::vector<Json>& rows,const Json& cfg){
    need(csv.size()>=2&&!rows.empty(),"Empty telemetry");
    auto expected=integer(scalar(field(cfg,"measurement_frames")));
    auto strands=integer(scalar(field(cfg,"display_strand_count")));
    auto caseId=scalar(field(cfg,"case_id")),scenario=scalar(field(cfg,"scenario"));
    auto seed=integer(scalar(field(cfg,"seed")));
    need(expected>0&&expected<=1000000&&rows.size()==expected&&csv.size()==rows.size()+1,"Frame count mismatch");
    std::map<std::string,std::size_t> columns;
    for(std::size_t i=0;i<csv[0].size();++i)need(!csv[0][i].empty()&&columns.emplace(csv[0][i],i).second,"Duplicate/empty CSV header");
    const std::set<std::string> required={"caseId","scenario","seed","sourceFrameIndex","frameMilliseconds","gpuHairMilliseconds","totalStrandCount","availabilityMask","metricAvailabilityMask","syntheticMetricCount","sameFrameReadbackCount","nanStateCount","infiniteStateCount","fatalFailure","fatalFailureCode"};
    for(const auto& k:required)need(columns.count(k)==1,"Required CSV header absent");
    auto first=integer(scalar(field(rows.front(),"sourceFrameIndex")));
    need(first<=std::numeric_limits<std::uint64_t>::max()-rows.size(),"Frame index overflow");
    std::vector<double> frame;std::size_t gpuCount=0,over100=0;
    for(std::size_t i=0;i<rows.size();++i){
        const auto& r=rows[i];const auto& c=csv[i+1];need(c.size()==columns.size(),"CSV row width mismatch");
        for(const auto& key:required)need(parity(c[columns.at(key)],field(r,key)),"CSV/JSONL parity mismatch");
        auto get=[&](const char* key){return scalar(field(r,key));};
        need(get("caseId")==caseId&&get("scenario")==scenario&&integer(get("seed"))==seed,"Telemetry case identity mismatch");
        need(integer(get("sourceFrameIndex"))==first+i,"Source frame gap");
        need(integer(get("totalStrandCount"))==strands,"Workload mismatch");
        for(const auto* k:{"syntheticMetricCount","sameFrameReadbackCount","nanStateCount","infiniteStateCount","fatalFailure","fatalFailureCode"}){
            auto s=get(k);need(s=="false"||s=="0","Fatal telemetry state or synthetic metric");
        }
        (void)integer(get("availabilityMask"));(void)integer(get("metricAvailabilityMask"));
        auto f=numeric(get("frameMilliseconds")),g=numeric(get("gpuHairMilliseconds"));
        need(f>0&&g>=0,"Invalid frame duration");frame.push_back(f);++gpuCount;if(f>100.0)++over100;
    }
    const auto budget=numeric(scalar(field(cfg,"maximum_p95_frame_ms")));
    auto stats=summarize(frame,16.6667);
    bool p95=stats.p95<=budget;
    return Json::record({{"schema",Json::string("hairsystem-cpp-development-telemetry-audit-v1")},
        {"formalEvidence",Json::boolean(false)},{"integrityPassed",Json::boolean(true)},
        {"scope",Json::string("FRAME_TELEMETRY_ONLY")},{"frameCount",Json::number(stats.count)},
        {"averageFrameMilliseconds",real(stats.mean)},{"averageFps",real(1000.0/stats.mean)},
        {"p95FrameMilliseconds",real(stats.p95)},{"p99FrameMilliseconds",real(stats.p99)},
        {"maximumFrameMilliseconds",real(stats.maximum)},{"framesOver100Milliseconds",Json::number(over100)},
        {"frameBudgetOverrunRate",real(stats.overBudgetRate)},{"gpuTimingNumericCoverage",real(static_cast<double>(gpuCount)/rows.size())},
        {"p95ThresholdMilliseconds",real(budget)},{"p95ThresholdPassed",Json::boolean(p95)},
        {"scientificOutcome",Json::string(p95?"P95_TARGET_MET":"P95_TARGET_MISSED")}});
}
}
Json auditDevelopmentTelemetry(const fs::path& frames,const fs::path& jsonl,const Json& config){
    try{return audit(parseCsv(readFile(frames)),parseJsonLines(readFile(jsonl)),config);}
    catch(const std::exception& e){
        // Preserve fail-closed behavior even on malformed bytes or missing files.
        std::string msg=e.what();try{(void)wide(msg);}catch(...){msg="Native telemetry read error";}
        return Json::record({{"schema",Json::string("hairsystem-cpp-development-telemetry-audit-v1")},{"formalEvidence",Json::boolean(false)},
            {"integrityPassed",Json::boolean(false)},{"message",Json::string(msg)},{"scope",Json::string("FRAME_TELEMETRY_ONLY")}});
    }
}
void runtimeSelfTest(){
    auto b0=methodSettings("B0"),p=methodSettings("P");
    need(field(b0,"enableNoNoveltyBaseline").scalar=="true"&&field(p,"enableNoNoveltyBaseline").scalar=="false"&&field(b0,"forceAllDynamic").scalar=="true","Method settings");
    auto cfg=parseJson(R"({"measurement_frames":2,"display_strand_count":100000,"case_id":"test","scenario":"S01_Idle","seed":1,"maximum_p95_frame_ms":16.6667})");
    auto row=parseJson(R"({"caseId":"test","scenario":"S01_Idle","seed":1,"sourceFrameIndex":600,"frameMilliseconds":25.0,"gpuHairMilliseconds":12.0,"totalStrandCount":100000,"availabilityMask":18446744073709551615,"metricAvailabilityMask":0,"syntheticMetricCount":0,"sameFrameReadbackCount":0,"nanStateCount":0,"infiniteStateCount":0,"fatalFailure":0,"fatalFailureCode":0})");
    std::vector<Json> rows={row,row};rows[1].object["sourceFrameIndex"]=Json::number(601);
    std::vector<std::vector<std::string>> csv(3);
    for(const auto& kv:row.object){csv[0].push_back(kv.first);csv[1].push_back(scalar(kv.second));csv[2].push_back(scalar(rows[1].object.at(kv.first)));}
    auto result=audit(csv,rows,cfg);
    need(field(result,"integrityPassed").scalar=="true"&&field(result,"p95ThresholdPassed").scalar=="false","Scientific outcome must not invalidate telemetry");
    rows[1].object["nanStateCount"]=Json::number(1);
    bool rejected=false;try{(void)audit(csv,rows,cfg);}catch(...){rejected=true;}need(rejected,"Corrupt frame accepted");
}
}
