#include "Foundation.h"
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>
namespace experiment {
namespace {
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
void need(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
const std::set<std::string> codes={"E_HARDWARE_GPU_TEMPERATURE","E_HARDWARE_GPU_TEMPERATURE_SPREAD","E_HARDWARE_GPU_CLOCK_DROP","E_HARDWARE_GPU_TEMPERATURE_ENDPOINT"};
bool finite(const Json& j){
    if(j.kind==Json::Kind::Bool)return false;
    if(j.kind!=Json::Kind::Number&&j.kind!=Json::Kind::String)return false;
    auto s=j.scalar;auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return false;s=s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);if(s[0]=='+')s.erase(0,1);if(s.empty())return false;
    double v=0;auto r=std::from_chars(s.data(),s.data()+s.size(),v);return r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&std::isfinite(v);
}
}
Json formalOutcomePolicy(const Json& input,const std::string& revision){
    need(revision=="70.30"||revision=="70.31"||revision=="70.32","Unsupported evidence revision");need(input.kind==Json::Kind::Object,"Validation must be an object");
    auto result=input;const auto& raw=get(input,"issues");need(raw.kind==Json::Kind::Array,"Validation issues must be an array");
    std::vector<Json> issues,demoted;bool valid=true,quality=true;
    for(auto item:raw.array){need(item.kind==Json::Kind::Object,"Invalid issue object");auto severity=str(item,"severity");need(severity=="error"||severity=="quality"||severity=="warning"||severity=="info","Invalid issue severity");
        if(severity=="error"&&codes.count(str(item,"code"))&&finite(get(item,"observed"))){
            item.object["severity"]=Json::string("quality");item.object["formalOutcomeOnly"]=Json::boolean(true);item.object["originalSeverity"]=Json::string("error");demoted.push_back(item);severity="quality";
        }valid=valid&&severity!="error";quality=quality&&severity!="quality";issues.push_back(item);
    }
    result.object["issues"]=Json::list(issues);result.object["formalRevision"]=Json::string(revision);result.object["fatalIssuePolicy"]=Json::string("nan-inf-crash-input-mismatch-corruption-v1");result.object["nonFatalOutcomeIssues"]=Json::list(demoted);result.object["valid"]=Json::boolean(valid);result.object["qualityGatePassed"]=Json::boolean(valid&&quality);return result;
}
void formalOutcomeSelfTest(){
    auto test=[](const std::string& code,const Json& observed,bool expected){auto j=Json::record({{"valid",Json::boolean(false)},{"qualityGatePassed",Json::boolean(false)},{"issues",Json::list({Json::record({{"severity",Json::string("error")},{"code",Json::string(code)},{"observed",observed}})})}});auto r=formalOutcomePolicy(j,"70.32");need(str(r,"valid")==std::string(expected?"true":"false")&&str(r,"qualityGatePassed")=="false"&&get(r,"nonFatalOutcomeIssues").array.size()==(expected?1:0),"Formal outcome classification");};
    for(auto& code:codes){test(code,Json::number(23),true);test(code,Json::string("0.9226519337016574"),true);for(auto v:{"NaN","Infinity","-Infinity","missing"})test(code,Json::string(v),false);test(code,Json{},false);test(code,Json::boolean(true),false);}
    for(auto code:{"E_HARDWARE_GPU_NAME","E_HARDWARE_AC_POWER","E_HARDWARE_POWER_SCHEME","E_HARDWARE_GPU_CLOCK_SAMPLES","E_HARDWARE_GPU_STABILITY_WINDOW","E_NAN_STATE","E_INF_STATE","E_FORMAL_ASSET_HASH"})test(code,Json::number(1),false);
    bool rejected=false;try{formalOutcomePolicy(parseJson(R"({"issues":[null]})"),"70.32");}catch(...){rejected=true;}need(rejected,"Malformed issue accepted");
}
}
