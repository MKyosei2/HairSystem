#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <numeric>
#include <set>
#include <stdexcept>
#include <tuple>
#include <limits>

namespace experiment {
namespace {
constexpr const char* algorithm="sha256-scenario-physical-input-v2";
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
const Json& field(const Json& v,const char* key){
    need(v.kind==Json::Kind::Object&&v.object.count(key)==1,"Missing input field");
    return v.object.at(key);
}
unsigned number(const Json& v){
    need(v.kind==Json::Kind::Number,"Expected unsigned number");
    unsigned n=0;auto r=std::from_chars(v.scalar.data(),v.scalar.data()+v.scalar.size(),n);
    need(r.ec==std::errc{}&&r.ptr==v.scalar.data()+v.scalar.size(),"Invalid unsigned number");
    return n;
}
std::string str(const Json& v){need(v.kind==Json::Kind::String,"Expected string");return v.scalar;}
unsigned scenarioNumber(const std::string& code){
    need(code.size()==3&&code[0]=='S'&&code[1]>='0'&&code[1]<='9'&&code[2]>='0'&&code[2]<='9',"Invalid scenario code");
    unsigned n=static_cast<unsigned>((code[1]-'0')*10+code[2]-'0');
    need(n>=1&&n<=18,"Unknown scenario");return n;
}
std::uint64_t prefix(const std::string& bytes,unsigned digits){
    auto h=sha256Bytes(bytes);std::uint64_t v=0;
    auto r=std::from_chars(h.data(),h.data()+digits,v,16);
    need(r.ec==std::errc{}&&r.ptr==h.data()+digits,"Invalid SHA-256 prefix");return v;
}
double unit(unsigned seed,const std::string& s,const char* salt){
    auto n=prefix(std::string(algorithm)+"|"+std::to_string(seed)+"|"+s+"|"+salt,16);
    return static_cast<double>(n)/18446744073709551616.0;
}
double signedUnit(unsigned seed,const std::string& s,const char* salt){return unit(seed,s,salt)*2.0-1.0;}
// Python repr(float) conventions for finite binary64, preserving -0.0 and .0.
// std::to_chars scientific without precision provides the shortest roundtrip.
Json real(double v){
    need(std::isfinite(v),"Nonfinite physical value");
    char buf[128];auto r=std::to_chars(buf,buf+sizeof(buf),v,std::chars_format::scientific);
    need(r.ec==std::errc{},"Cannot format physical value");
    std::string text(buf,r.ptr);auto e=text.find('e');need(e!=std::string::npos,"Scientific formatting failed");
    int exponent=std::stoi(text.substr(e+1));
    std::string mantissa=text.substr(0,e),sign;
    if(mantissa[0]=='-'){sign="-";mantissa.erase(0,1);}
    std::string digits=mantissa;auto dot=digits.find('.');if(dot!=std::string::npos)digits.erase(dot,1);
    std::string value;
    if(exponent>=-4&&exponent<16){
        int point=exponent+1;
        if(point<=0)value="0."+std::string(static_cast<std::size_t>(-point),'0')+digits;
        else if(static_cast<std::size_t>(point)>=digits.size())value=digits+std::string(static_cast<std::size_t>(point)-digits.size(),'0')+".0";
        else value=digits.substr(0,point)+"."+digits.substr(point);
    }else{
        auto exp=std::to_string(std::abs(exponent));
        if(exp.size()<2)exp.insert(0,1,'0');
        value=mantissa+"e"+(exponent<0?"-":"+")+exp;
    }
    Json j;j.kind=Json::Kind::Number;j.scalar=sign+value;return j;
}
Json vec(double x,double y,double z){return Json::list({real(x),real(y),real(z)});}
Json event(const char* id,unsigned frame,const char* type,Json value={},bool target=false){
    auto j=Json::record({{"id",Json::string(id)},{"frame",Json::number(frame)},{"type",Json::string(type)}});
    if(value.kind!=Json::Kind::Null)j.object["value"]=std::move(value);
    if(target)j.object["targetIndex"]=Json::number(0);
    return j;
}
Json events(const std::string& s,unsigned seed,unsigned warmup,unsigned measure,unsigned duration){
    need(seed>=1&&seed<=1000000&&warmup<=1000000&&measure>=1&&measure<=1000000&&duration>=2,"Invalid seed/frame range");
    auto first=std::max(warmup,1u);
    auto last=std::max(first,std::min(duration-2,first+std::max(measure>2?measure-2:0u,1u)));
    auto span=std::max(last-first,1u),slots=std::min(span+1,257u);
    unsigned step=1;
    for(unsigned candidate:{97,89,83,79,73,71,67,61,59,53,47,43,41,37,31,29,23,19,17,13,11,7,5,3,1})
        if(std::gcd(candidate,slots)==1){step=candidate;break;}
    auto bias=static_cast<unsigned>(prefix(s+"|seed-frame-bias",8)%slots);
    auto jitter=static_cast<unsigned>((bias+static_cast<std::uint64_t>(seed-1)*step)%slots);
    auto start=std::min(first+jitter,last),quarter=std::min(first+span/4+jitter/2,last);
    auto middle=std::min(first+span/2+jitter/3,last),three=std::min(first+span*3/4,last);
    double amp=signedUnit(seed,s,"amplitude"),phase=signedUnit(seed,s,"phase");
    double x=0.10+0.025*amp,y=0.02+0.010*phase,cy=1.62+0.010*phase,z=0.06*signedUnit(seed,s,"z");
    double wind=1.05+0.20*unit(seed,s,"wind"),nearCamera=0.32+0.06*unit(seed,s,"camera-near"),farCamera=3.80+0.45*unit(seed,s,"camera-far");
    std::vector<Json> a;
    switch(scenarioNumber(s)){
    case 1:a={event("seed-static",start,"force_all_static")};break;
    case 2:a={event("seed-breathe-a",start,"set_root_translation",vec(x*0.25,y,0.0)),event("seed-breathe-b",middle,"set_root_translation",vec(-x*0.20,-y,0.0))};break;
    case 3:a={event("seed-walk-a",start,"set_root_rotation",vec(0.0,14.0+4.0*amp,0.0)),event("seed-walk-b",middle,"set_root_rotation",vec(0.0,-12.0+3.0*phase,0.0))};break;
    case 4:a={event("seed-stop-move",start,"set_root_translation",vec(x,0.0,z)),event("seed-stop",middle,"set_root_translation",vec(0.0,0.0,0.0))};break;
    case 5:a={event("seed-head-left",start,"set_root_rotation",vec(0.0,24.0+5.0*amp,0.0)),event("seed-head-right",middle,"set_root_rotation",vec(0.0,-24.0+5.0*phase,0.0))};break;
    case 6:a={event("seed-teleport",start,"teleport_root",vec(0.28+0.08*amp,y,z))};break;
    case 7:a={event("seed-collider-near",start,"set_collider_transform",vec(x,cy,z),true),event("seed-collider-closer",middle,"set_collider_transform",vec(x*0.55,cy,z*0.40),true)};break;
    case 8:a={event("seed-boundary-collider",start,"set_collider_transform",vec(x*0.80,cy,z),true),event("seed-boundary-edit",middle,"inject_local_edit")};break;
    case 9:a={event("seed-strong-wind",start,"set_wind",real(wind))};break;
    case 10:a={event("seed-wind-on",start,"set_wind",real(wind)),event("seed-wind-off",middle,"set_wind",real(0.0))};break;
    case 11:a={event("seed-edit-a",start,"inject_local_edit"),event("seed-edit-b",three,"inject_local_edit")};break;
    case 12:a={event("seed-trap-collider",start,"set_collider_transform",vec(x*0.70,cy,z),true),event("seed-trap-wind",quarter,"set_wind",real(0.18+0.04*amp)),event("seed-trap-stop",middle,"set_wind",real(0.0))};break;
    case 13:a={event("seed-repair-a",start,"inject_repair_storm"),event("seed-repair-b",middle,"inject_repair_storm"),event("seed-repair-c",three,"inject_repair_storm")};break;
    case 14:a={event("seed-all-dynamic",start,"force_all_dynamic")};break;
    case 15:a={event("seed-all-static",start,"force_all_static")};break;
    case 16:a={event("seed-thrash-d1",start,"force_all_dynamic"),event("seed-thrash-s1",quarter,"force_all_static"),event("seed-thrash-d2",middle,"force_all_dynamic"),event("seed-thrash-s2",three,"force_all_static")};break;
    case 17:a={event("seed-camera-near",start,"set_camera_distance",real(nearCamera)),event("seed-pool-dynamic",quarter,"force_all_dynamic")};break;
    case 18:a={event("seed-camera-far",start,"set_camera_distance",real(farCamera))};break;
    default:throw std::runtime_error("Unreachable scenario");
    }
    std::sort(a.begin(),a.end(),[](const Json& l,const Json& r){
        return std::make_pair(number(field(l,"frame")),str(field(l,"id")))<std::make_pair(number(field(r,"frame")),str(field(r,"id")));
    });return Json::list(std::move(a));
}
std::string bytes(const Json& j){return dumpJson(j)+"\n";}
}
Json seededEvents(const std::string& scenario,unsigned seed,unsigned warmup,unsigned measurement,unsigned duration){
    return events(scenario,seed,warmup,measurement,duration);
}
Json seededTimeline(const fs::path& repo,const std::string& scenario,unsigned seed,unsigned warmup,unsigned measurement){
    (void)scenarioNumber(scenario);
    need(warmup<=1000000&&measurement>=1&&measurement<=1000000,"Invalid frame range");
    const auto relative="benchmarks/novelty01/sgapt_scenarios/"+scenario+".json";
    auto payload=parseJson(readFile(repo/fs::path(relative)));
    need(str(field(payload,"novelty01DesignScenario"))==scenario,"Canonical timeline mismatch");
    unsigned duration=std::max(number(field(payload,"durationFrames")),warmup+measurement+60);
    payload.object["durationFrames"]=Json::number(duration);
    auto ev=events(scenario,seed,warmup,measurement,duration);
    payload.object["events"]=ev;
    auto assertions=field(payload,"assertions");need(assertions.kind==Json::Kind::Object,"Invalid timeline assertions");
    assertions.object["timelineFinalFrameRequired"]=Json::boolean(true);
    payload.object["assertions"]=std::move(assertions);
    payload.object["seedDriven"]=Json::boolean(true);
    payload.object["generatedFromCanonical"]=Json::string(relative);
    auto physical=sha256Bytes(bytes(ev));
    auto material=Json::record({{"algorithm",Json::string(algorithm)},{"seed",Json::number(seed)},{"scenario",Json::string(scenario)},
        {"physicalInputSha256",Json::string(physical)},{"events",ev}});
    payload.object["seedInput"]=Json::record({{"algorithm",Json::string(algorithm)},{"seed",Json::number(seed)},
        {"scenario",Json::string(scenario)},{"methodIndependent",Json::boolean(true)},{"repetitionIndependent",Json::boolean(true)},
        {"seedMaterialSha256",Json::string(sha256Bytes(bytes(material)))},{"physicalInputSha256",Json::string(physical)}});
    return payload;
}
void materializeDevelopmentInputs(const fs::path& repo,const fs::path& output,bool qualification,unsigned cycles){
    auto plan=experimentRunPlan(repo,qualification,cycles);
    auto root=fs::absolute(output);
    need(fs::create_directory(root),"Input output must be a new directory with existing parent");
    writeNewJson(root/L"matrix_plan.json",plan);
    std::map<std::tuple<std::string,unsigned,unsigned,unsigned>,std::pair<std::string,std::string>> parity;
    std::map<std::tuple<std::string,std::string,unsigned,unsigned>,std::set<std::string>> pairs;
    std::vector<Json> records;
    for(const auto& run:field(plan,"runs").array){
        auto scenario=str(field(run,"scenario")),variant=str(field(run,"variant")),stage=str(field(run,"stage"));
        auto id=str(field(run,"caseId"));
        auto seed=number(field(run,"seed")),warmup=number(field(run,"warmupFrames")),measurement=number(field(run,"measurementFrames")),rep=number(field(run,"repetition"));
        auto timeline=seededTimeline(repo,scenario,seed,warmup,measurement);
        auto encoded=bytes(timeline),digest=sha256Bytes(encoded),physical=str(field(field(timeline,"seedInput"),"physicalInputSha256"));
        auto key=std::make_tuple(scenario,seed,warmup,measurement);
        auto digests=std::make_pair(digest,physical);
        auto added=parity.emplace(key,digests);
        need(added.second||added.first->second==digests,"Method/repetition input mismatch");
        auto& methods=pairs[std::make_tuple(stage,scenario,seed,rep)];
        need(methods.insert(variant).second,"Duplicate method");
        auto dir=root/fs::path(stage)/fs::path(id);
        need(fs::create_directories(dir),"Case output exists");
        writeNewFile(dir/L"seeded_timeline.json",encoded);
        need(sha256File(dir/L"seeded_timeline.json")==digest,"Written input hash mismatch");
        auto draft=Json::record({{"schema",Json::string("hairsystem-cpp-case-draft-v1")},{"formalEvidence",Json::boolean(false)},
            {"executableCase",Json::boolean(false)},{"status",Json::string("INPUT_ONLY_RUNTIME_BINDING_REQUIRED")},
            {"case_id",Json::string(id)},{"run_name",Json::string(id)},{"method",Json::string(variant)},{"variant",Json::string(variant)},
            {"novelty01_design_scenario",Json::string(scenario)},{"scenario",field(run,"runtimeScenario")},{"seed",Json::number(seed)},
            {"random_seed",Json::number(seed)},{"repetition_index",Json::number(rep)},{"warmup_frames",Json::number(warmup)},
            {"measurement_frames",Json::number(measurement)},{"measurement_mode",field(run,"measurementMode")},
            {"scenario_timeline",Json::string("seeded_timeline.json")},{"seed_algorithm",Json::string(algorithm)},
            {"scenario_input_sha256",Json::string(digest)},{"physical_scenario_input_sha256",Json::string(physical)},
            {"assertions",Json::record({{"min_applied_events",Json::number(field(timeline,"events").array.size())}})},
            {"fixedWorkload",field(plan,"fixedWorkload")}});
        writeNewJson(dir/L"development_case_draft.json",draft);
        records.push_back(Json::record({{"runKey",field(run,"runKey")},{"scenarioInputSha256",Json::string(digest)},
            {"physicalScenarioInputSha256",Json::string(physical)},{"draftSha256",Json::string(sha256File(dir/L"development_case_draft.json"))}}));
    }
    for(const auto& pair:pairs)need(pair.second==std::set<std::string>{"B0","P"},"Incomplete pair");
    writeNewJson(root/L"input_result.json",Json::record({{"schema",Json::string("hairsystem-cpp-input-result-v1")},
        {"status",Json::string("MATERIALIZED_NOT_EXECUTED")},{"formalEvidence",Json::boolean(false)},
        {"runCount",Json::number(records.size())},{"pairedInputParity",Json::boolean(true)},{"runs",Json::list(std::move(records))}}));
}
void seededInputSelfTest(){
    need(real(0.0).scalar=="0.0"&&real(-0.0).scalar=="-0.0"&&real(0.0001).scalar=="0.0001"&&real(0.00001).scalar=="1e-05"&&real(1e16).scalar=="1e+16","Float canonical formatting");
    const unsigned expected[]={1,2,2,2,2,1,2,2,1,2,2,3,3,1,1,4,2,1};
    for(unsigned n=1;n<=18;++n){
        auto s=std::string("S")+(n<10?"0":"")+std::to_string(n);
        auto a=events(s,1,600,6000,7200),b=events(s,1,600,6000,7200),c=events(s,2,600,6000,7200);
        need(a.array.size()==expected[n-1]&&bytes(a)==bytes(b)&&bytes(a)!=bytes(c),"Seed event count or determinism");
        std::set<std::string> hashes;
        for(unsigned k=1;k<=5;++k){
            auto first=seededEvents(s,k,120,360,7200);
            need(bytes(first)==bytes(seededEvents(s,k,120,360,7200)),"Seed repeatability");
            hashes.insert(sha256Bytes(bytes(first)));
        }
        need(hashes.size()==5,"Five-seed input uniqueness");
    }
}
}
