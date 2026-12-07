#include "Foundation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <tuple>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
using U=std::uint64_t;
const Json null;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?null:i->second;}
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
std::optional<double> num(const Json& j){
    if(j.kind!=Json::Kind::Number)return {};double d=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),d,std::chars_format::general);
    if(r.ec!=std::errc{}||r.ptr!=j.scalar.data()+j.scalar.size()||!std::isfinite(d))return {};return d;
}
std::optional<U> uint(const Json& j){
    if(j.kind!=Json::Kind::Number)return {};U d=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),d);
    if(r.ec!=std::errc{}||r.ptr!=j.scalar.data()+j.scalar.size())return {};return d;
}
U integer(const Json& j){auto n=uint(j);need(n.has_value(),"Expected nonnegative integer");return *n;}
bool yes(const Json& j){return j.kind==Json::Kind::Bool&&j.scalar=="true";}
bool no(const Json& j){return j.kind==Json::Kind::Bool&&j.scalar=="false";}
bool is(const Json& j,const char* s){return j.kind==Json::Kind::String&&j.scalar==s;}
Json real(double d){need(std::isfinite(d),"Nonfinite analysis statistic");char b[96];auto r=std::to_chars(b,b+sizeof(b),d,std::chars_format::general);need(r.ec==std::errc{},"Numeric format");return parseJson(std::string_view(b,r.ptr-b));}
Json opt(std::optional<double> d){return d?real(*d):Json{};}
Json inconclusive(const char* reason){return Json::record({{"status",Json::string("INCONCLUSIVE")},{"reason",Json::string(reason)}});}
Json power(const Json& in){
    auto path=fs::path(wide(get(in,"path").scalar));if(!fs::is_regular_file(path))return {};
    auto rows=parseJsonLines(readFile(path));auto gap=num(get(in,"max_gap")).value_or(5);
    std::vector<double> t;for(const auto& r:rows){auto v=num(get(r,"elapsedSeconds"));if(!v||(!t.empty()&&*v<=t.back()))return inconclusive("insufficient or nonmonotonic samples");t.push_back(*v);}
    if(t.size()<2)return inconclusive("insufficient or nonmonotonic samples");
    double span=t.back()-t.front(),energy=0,duration=0;U count=0;
    for(std::size_t i=1;i<t.size();++i){auto p=num(get(rows[i-1],"gpuPowerDrawW")),q=num(get(rows[i],"gpuPowerDrawW"));double dt=t[i]-t[i-1];
        if(dt<=gap&&p&&q&&*p>=0&&*q>=0&&yes(get(rows[i-1],"gpuPowerSingleBoard"))&&yes(get(rows[i],"gpuPowerSingleBoard"))){energy+=(*p+*q)*.5*dt;duration+=dt;++count;}}
    double coverage=duration/span;return Json::record({{"status",Json::string(count>=3&&coverage>=.8?"OBSERVED":"INCONCLUSIVE")},{"board_energy_j_observed",count?real(energy):Json{}},{"board_mean_w",duration?real(energy/duration):Json{}},{"covered_seconds",real(duration)},{"sample_span_seconds",real(span)},{"coverage",real(coverage)},{"intervals",Json::number(count)},{"scope",Json::string("single GPU board, sampled process lifetime including warmup; not process energy or exact measured-frame energy")}});
}
constexpr std::array<unsigned,10> hard={15,22,35,36,37,38,59,60,62,63};
Json fault(const Json& in){
    auto submitted=uint(get(in,"submitted"));if(!yes(get(in,"detected"))||!submitted)return inconclusive("fault detector not observed");
    auto required=uint(get(in,"required")).value_or(3);need(required>0,"Invalid recovery length");
    std::map<U,Json> current,sources;
    for(const auto& x:get(in,"current").object)current.emplace(integer(parseJson(x.first)),x.second);
    for(const auto& x:get(in,"sources").object)sources.emplace(integer(parseJson(x.first)),x.second);
    auto counters=[&](U f)->const Json&{auto i=sources.find(f);return i==sources.end()?null:i->second;};
    auto valid=[](const Json& a){return a.kind==Json::Kind::Array&&a.array.size()>63&&std::all_of(hard.begin(),hard.end(),[&](unsigned i){return uint(a.array[i]).has_value();});};
    auto clean=[](const Json& a){return std::all_of(hard.begin(),hard.end(),[&](unsigned i){return uint(a.array[i]).value_or(1)==0;});};
    U streak=0,previous=0;
    for(const auto& kv:current){U f=kv.first;if(f<=*submitted)continue;
        if(no(get(kv.second,"used_full_dynamic"))&&valid(counters(f))&&clean(counters(f))){
            if(streak&&f!=previous+1)streak=0;++streak;previous=f;
            if(streak>=required){U later=0,observed=0;std::vector<Json> relapse;
                for(auto i=current.upper_bound(f);i!=current.end();++i)if(no(get(i->second,"used_full_dynamic"))){++later;auto& a=counters(i->first);if(valid(a)){++observed;if(!clean(a))relapse.push_back(Json::number(i->first));}}
                double coverage=later?double(observed)/later:0;
                return Json::record({{"status",Json::string("OBSERVED")},{"first_clean_frame",Json::number(f-required+1)},{"confirmed_frame",Json::number(f)},{"frames_to_confirmation",Json::number(f-*submitted)},{"post_confirmation_partial_frames",Json::number(later)},{"post_confirmation_counter_coverage",later?real(coverage):Json{}},{"observed_relapse_frames",Json::list(relapse)},{"qualification_status",Json::string(!relapse.empty()||f-*submitted>120?"NOT_SUPPORTED":observed>=5&&coverage>=.9?"SUPPORTED":"INCONCLUSIVE")},{"scope",Json::string("sampled counter recovery; provisional 120-frame deadline and 90% post-recovery coverage; not proof of geometry recovery")}});
            }
        }else streak=0;
    }return inconclusive("no consecutive clean observed partial frames after fault");
}
Json lod(const Json& in){
    auto rows=parseCsv(readFile(fs::path(wide(get(in,"path").scalar))));
    need(rows.size()>1,"LOD draw evidence missing");U first=integer(get(in,"first")),stop=integer(get(in,"stop")),stride=integer(get(in,"stride"));bool cycle=yes(get(in,"cycle"));
    need(first<stop&&stride>0&&rows.size()-1==stop-first,"LOD draw evidence missing or repeated");
    std::map<std::string,std::size_t> cols;for(std::size_t i=0;i<rows[0].size();++i)need(cols.emplace(rows[0][i],i).second,"Duplicate LOD column");
    U lo=std::numeric_limits<U>::max(),hi=0,switches=0,last=0;double ratios=0;const U steps[]={1,2,4,2};
    for(std::size_t i=1;i<rows.size();++i){
        need(rows[i].size()==cols.size(),"Invalid LOD row width");
        auto val=[&](const char* k){return integer(parseJson(rows[i][cols.at(k)]));};
        U f=val("frame"),s=val("stride"),g=val("guide_count"),n=val("follower_count"),instances=val("submitted_instances"),v=val("vertices_per_strand");
        need(f==first+i-1&&s==(cycle?steps[((f-first)/120)%4]:stride)&&g>=1&&v>=2&&n<=std::numeric_limits<U>::max()-g&&instances==g+n/s+(n%s!=0),"invalid observed LOD draw");
        lo=std::min(lo,instances);hi=std::max(hi,instances);ratios+=double(instances)/(g+n);if(i>1&&s!=last)++switches;last=s;
    }
    return Json::record({{"status",Json::string("OBSERVED")},{"frames",Json::number(stop-first)},{"min_instances",Json::number(lo)},{"max_instances",Json::number(hi)},{"draw_ratio_mean",real(ratios/(stop-first))},{"switches",Json::number(switches)},{"scope",Json::string("actual ribbon DrawInstanced submission; full simulation topology remains unchanged")}});
}
Json soak(const Json& in){
    auto& record=get(in,"record");auto& process=get(in,"process");auto& n=get(record,"novelty");auto& p=get(record,"performance");auto& counters=get(n,"counter_sum");
    U minFrames=uint(get(in,"minimum_frames")).value_or(108000);std::vector<Json> problems,missing;std::map<std::string,Json> slopes,coverage;
    const char* keys[]={"overflow","owner_mismatch","owner_duplicate","version_mismatch","invalid_payload","descriptor_violation","nan","inf","repair_failure","dispatch_mismatch"};
    for(auto k:keys)if(num(get(counters,k)).value_or(0)>0)problems.push_back(Json::string(k));
    bool slopesOk=true,coverageOk=true;
    for(auto k:{"processPrivateSlopeMiBPerMin","dxgiLocalUsageSlopeMiBPerMin"}){auto v=num(get(process,k));slopes[k]=get(process,k);slopesOk=slopesOk&&v.has_value();if(v&&*v>1)problems.push_back(Json::string(k));}
    for(auto k:{"sampleCoverage","gpuSampleCoverage"}){auto v=num(get(process,k));coverage[k]=get(process,k);coverageOk=coverageOk&&v&&*v>=.9&&*v<=1;}
    auto miss=[&](const char* k){missing.push_back(Json::string(k));};
    auto frames=uint(get(p,"count")).value_or(0);if(frames<minFrames)miss("frame_count");if(!yes(get(record,"quality_gate_passed")))miss("quality_gate");if(!coverageOk)miss("memory_coverage");if(!slopesOk)miss("memory_slopes");
    if(!is(get(record,"variant"),"B0")){
        if(uint(get(n,"route_rows"))!=uint(get(p,"count")))miss("route_coverage");
        if(!uint(get(n,"partial_frames")).value_or(0)||num(get(n,"counter_coverage_of_partial")).value_or(0)<.9)miss("partial_counter_coverage");
        if(!std::all_of(std::begin(keys),std::end(keys),[&](const char* k){return num(get(counters,k)).has_value();}))miss("hard_counters");
    }
    return Json::record({{"status",Json::string(!problems.empty()?"NOT_SUPPORTED":!missing.empty()?"INCONCLUSIVE":"SUPPORTED")},{"observed_problems",Json::list(problems)},{"missing",Json::list(missing)},{"memory_slopes",Json::record(slopes)},{"memory_coverage",Json::record(coverage)},{"criteria",parseJson("{\"maximum_growth_mib_per_min\":1.0,\"minimum_coverage\":0.9,\"minimum_frames\":"+std::to_string(minFrames)+"}")},{"scope",Json::string("provisional sampled robustness criteria; not proof of absence of leaks or errors")}});
}
Json crossover(const Json& in){
    using Key=std::tuple<std::string,std::string,std::string,std::string>;
    auto key=[](const Json& j){return Key{get(j,"arm").scalar,get(j,"scenario").scalar,dumpJson(get(j,"seed")),dumpJson(get(j,"repetition"))};};
    std::map<Key,Json> index;for(const auto& r:get(in,"rows").array)if(is(get(r,"status"),"OBSERVED")&&is(get(r,"variant"),"P"))index[key(r)]=r;
    using Bucket=std::tuple<std::string,std::string,double>;
    std::map<Bucket,std::map<std::string,std::vector<std::pair<double,double>>>> buckets;
    for(const auto& pair:get(in,"pairs").array){
        if(!is(get(pair,"control"),"B0")||!is(get(pair,"profile"),"performance"))continue;
        auto i=index.find(key(pair));if(i==index.end())continue;const auto& p=i->second;auto& n=get(p,"novelty");
        auto floor=num(get(get(n,"actual_controls"),"forced_dynamic_floor_percent")),ratio=num(get(n,"observed_dynamic_ratio_mean")),delta=num(get(pair,"delta_p95_ms_P_minus_control"));
        if(!floor||!ratio||!delta||*ratio<0||*ratio>1||uint(get(n,"partial_frames")).value_or(0)!=uint(get(n,"expected_route_rows")).value_or(std::numeric_limits<U>::max())||num(get(n,"counter_coverage_of_partial")).value_or(0)<.25)continue;
        auto controls=get(p,"runtime_controls");if(controls.kind!=Json::Kind::Object)controls=Json::record({});controls.object.erase("HAIRGPU_N01_DYNAMIC_FLOOR_PERCENT");
        auto signature=dumpJson(Json::record({{"source",get(p,"source_identity")},{"workload",get(p,"workload")},{"controls",controls}}));
        buckets[{get(pair,"scenario").scalar,signature,*floor}][dumpJson(get(pair,"seed"))].push_back({*ratio,*delta});
    }
    std::map<std::pair<std::string,std::string>,std::vector<Json>> data;
    for(const auto& kv:buckets){if(kv.second.size()<3)continue;double r=0,d=0;for(const auto& seed:kv.second){double x=0,y=0;for(auto v:seed.second){x+=v.first;y+=v.second;}r+=x/seed.second.size();d+=y/seed.second.size();}
        data[{std::get<0>(kv.first),std::get<1>(kv.first)}].push_back(Json::record({{"floor_percent",real(std::get<2>(kv.first))},{"actual_ratio",real(r/kv.second.size())},{"delta_p95_ms",real(d/kv.second.size())},{"independent_seeds",Json::number(kv.second.size())}}));}
    std::map<std::string,Json> result;
    for(auto& kv:data){auto& pts=kv.second;auto v=[](const Json& j,const char* k){return *num(get(j,k));};std::stable_sort(pts.begin(),pts.end(),[&](const Json& a,const Json& b){return v(a,"actual_ratio")<v(b,"actual_ratio");});std::vector<Json> brackets;
        for(std::size_t i=1;i<pts.size();++i)if(v(pts[i-1],"actual_ratio")<v(pts[i],"actual_ratio")&&v(pts[i-1],"delta_p95_ms")<0&&v(pts[i],"delta_p95_ms")>0)brackets.push_back(Json::list({get(pts[i-1],"actual_ratio"),get(pts[i],"actual_ratio")}));
        auto& list=result[kv.first.first];list.kind=Json::Kind::Array;list.array.push_back(Json::record({{"status",Json::string(brackets.empty()?"INCONCLUSIVE":"OBSERVED")},{"configuration",parseJson(kv.first.second)},{"points",Json::list(pts)},{"brackets",Json::list(brackets)},{"scope",Json::string("descriptive P local-route vs B0 full p95 crossover bracket; no extrapolation or automatic threshold change")}}));}
    return Json::record(result);
}
}
Json extendedAnalysis(const std::string& operation,const Json& input){
    if(operation=="power")return power(input);if(operation=="fault")return fault(input);if(operation=="lod")return lod(input);if(operation=="soak")return soak(input);if(operation=="crossover")return crossover(input);throw std::runtime_error("Unknown extended analysis operation");
}
void extendedAnalysisSelfTest(){
    auto sample=parseJson(R"({"record":{"variant":"B0","performance":{"count":108000},"quality_gate_passed":true},"process":{"sampleCoverage":1,"gpuSampleCoverage":1,"processPrivateSlopeMiBPerMin":0.1,"dxgiLocalUsageSlopeMiBPerMin":0}})");
    need(get(soak(sample),"status").scalar=="SUPPORTED","Soak self-test");sample.object["process"].object["processPrivateSlopeMiBPerMin"]=Json::number(2);need(get(soak(sample),"status").scalar=="NOT_SUPPORTED","Soak growth");
    need(crossover(parseJson(R"({"rows":[],"pairs":[]})")).object.empty(),"Empty crossover");
    sample.object["process"]=Json::record({});need(get(soak(sample),"status").scalar=="INCONCLUSIVE","Missing soak evidence");
    auto routes=Json::record({}),sources=Json::record({});std::vector<Json> zeros(64,Json::number(0));
    for(unsigned i=2;i<12;++i){routes.object[std::to_string(i)]=parseJson(R"({"used_full_dynamic":false})");sources.object[std::to_string(i)]=Json::list(zeros);}
    auto fi=Json::record({{"current",routes},{"sources",sources},{"submitted",Json::number(1)},{"detected",Json::boolean(true)}});
    need(get(fault(fi),"confirmed_frame").scalar=="4"&&get(fault(fi),"qualification_status").scalar=="SUPPORTED","Recovery confirmation");
    fi.object["sources"].object.at("9").array[35]=Json::number(1);need(get(fault(fi),"qualification_status").scalar=="NOT_SUPPORTED","Recovery relapse");
    fi.object["sources"].object.erase("3");fi.object["current"].object.erase("6");fi.object["current"].object.erase("9");need(get(fault(fi),"status").scalar=="INCONCLUSIVE","Recovery requires consecutive observed frames");
    auto root=fs::temp_directory_path()/(L"HairExtended_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Extended test directory");
    try{
        std::string p,missing;for(unsigned i=0;i<5;++i){
            auto row=Json::record({{"elapsedSeconds",Json::number(i)},{"gpuPowerDrawW",Json::number(100)},{"gpuPowerSingleBoard",Json::boolean(true)}});p+=dumpJson(row)+"\n";row.object.erase("gpuPowerSingleBoard");missing+=dumpJson(row)+"\n";
        }
        writeNewFile(root/L"power.jsonl",p);writeNewFile(root/L"missing.jsonl",missing);
        auto payload=[&](const wchar_t* n){return Json::record({{"path",Json::string(utf8((root/n).wstring()))}});};
        auto observed=power(payload(L"power.jsonl"));need(get(observed,"status").scalar=="OBSERVED"&&num(get(observed,"board_energy_j_observed")).value_or(0)==400,"Power integration");
        need(get(power(payload(L"missing.jsonl")),"board_energy_j_observed").kind==Json::Kind::Null,"Unidentified board power");
        writeNewFile(root/L"lod.csv","frame,stride,guide_count,follower_count,submitted_instances,vertices_per_strand\n120,4,4000,96000,28000,256\n");
        auto l=payload(L"lod.csv");l.object["first"]=Json::number(120);l.object["stop"]=Json::number(121);l.object["stride"]=Json::number(4);
        need(std::abs(num(get(lod(l),"draw_ratio_mean")).value_or(0)-.28)<1e-12,"LOD ratio");
        l.object["stop"]=Json::number(122);bool rejected=false;try{lod(l);}catch(...){rejected=true;}need(rejected,"LOD missing frame accepted");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
