#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <sstream>
namespace experiment {
namespace {
const Json null;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?null:i->second;}
std::string str(const Json& j,const std::string& k,const std::string& fallback=""){auto& v=get(j,k);return v.kind==Json::Kind::Null?fallback:v.scalar;}
bool yes(const Json& j,const std::string& k){auto& v=get(j,k);return v.kind==Json::Kind::Bool&&v.scalar=="true";}
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
std::string upper(std::string s){for(auto& c:s)if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');return s;}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected object");return j;}
double number(const Json& j,double fallback){if(j.kind==Json::Kind::Null)return fallback;need(j.kind==Json::Kind::Number,"Expected number");double v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size()&&std::isfinite(v),"Invalid number");return v;}
std::string format(double v){char b[96];auto r=std::to_chars(b,b+sizeof(b),v,std::chars_format::general,9);need(r.ec==std::errc{},"Number format");return std::string(b,r.ptr);}
constexpr const char* caseSchema="hairgpu-thesis-practical-case-v1";
std::map<std::string,Json> loadCases(const fs::path& repo){
    std::map<std::string,Json> r;
    for(auto& e:fs::directory_iterator(repo/L"benchmarks/thesis_practical")){
        auto n=e.path().filename().wstring();if(!e.is_regular_file()||n.empty()||n[0]!=L'T'||e.path().extension()!=L".json")continue;
        auto j=read(e.path());auto id=upper(str(j,"id"));need(str(j,"schema")==caseSchema&&!id.empty()&&id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos,"Invalid practical case");need(r.emplace(id,j).second,"Duplicate practical case");
    }need(!r.empty(),"No practical cases");return r;
}
std::vector<std::string> selected(std::string text,const std::map<std::string,Json>& cases){
    std::vector<std::string> r;std::set<std::string> seen;if(upper(trim(text))=="ALL"){for(auto& v:cases)r.push_back(v.first);return r;}
    std::istringstream s(text);std::string id;while(std::getline(s,id,',')){id=upper(trim(id));if(id.empty())continue;need(cases.count(id)!=0,"Unknown practical case");if(seen.insert(id).second)r.push_back(id);}need(!r.empty(),"At least one case required");return r;
}
}
int legacyMatrixOrchestrator(const Json& cfg,bool practical){
    auto repo=fs::canonical(fs::path(wide(str(cfg,"repo"))));
    auto root=fs::absolute(fs::path(wide(str(cfg,"output"))));
    if(practical){
        auto cases=loadCases(repo);auto ids=selected(str(cfg,"cases","T01,T02,T03,T04,T05,T06,T07"),cases);
        std::vector<Json> rows;for(auto& id:ids){auto row=cases.at(id);row.object["case"]=Json::string(id);rows.push_back(row);}
        fs::create_directories(root);
        auto plan=Json::record({{"schema",Json::string("native-practical-plan-v1")},{"formalEvidence",Json::boolean(false)},{"measurementExecuted",Json::boolean(false)},{"status",Json::string("PLAN_ONLY")},{"profile",Json::string(str(cfg,"profile","pilot"))},{"seeds",Json::string(str(cfg,"seeds","1,2"))},{"cases",Json::list(rows)}});
        writeNewJson(root/L"native_practical_plan.json",plan);
        std::cout<<dumpJson(plan)<<"\n";
        if(yes(cfg,"dry_run"))return 0;
        std::cerr<<"Practical custom-control execution is not qualified for the native measurement contract; plan saved, no measurement performed.\n";return 5;
    }
    // Replay only validated, existing evidence. Never substitute a B0/P matrix
    // for the historical all-method experiment.
    auto config=Json::record({{"matrix_summary",path(root/L"novelty01_matrix_summary.json")},{"performance_matrix_summary",path(root/L"novelty01_performance_matrix_summary.json")},{"output",path(root)},{"bootstrap_samples",cfg.object.count("bootstrap_samples")?get(cfg,"bootstrap_samples"):Json::number(10000)},{"confidence",parseJson("0.95")},{"strict_gates",Json::boolean(true)}});
    need(yes(cfg,"report_only"),"Use the native signed B0/P runner for new measurements; this historical command requires report_only=true");
    auto code=legacyNoveltyReport(config);if(code)return code;
    return legacyNoveltyGate(root,root/L"novelty01_merge_gate.json",yes(cfg,"skip_gtx1660"));
}
void legacyOrchestratorSelfTest(){
    std::map<std::string,Json> a={{"T01",Json{}},{"T02",Json{}}};need(selected(" T02,T01,T02 ",a)==std::vector<std::string>{"T02","T01"},"Practical ordering");need(selected("all",a).size()==2,"All cases");bool rejected=false;try{selected("T03",a);}catch(...){rejected=true;}need(rejected,"Unknown case accepted");
}
}
