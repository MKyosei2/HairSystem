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
struct Run {
    fs::path repo,python,viewer,model,root,matrix,logs;
    explicit Run(const Json& c){
        repo=fs::canonical(fs::path(wide(str(c,"repo"))));python=fs::canonical(fs::path(wide(str(c,"legacy_interpreter"))));viewer=fs::canonical(fs::path(wide(str(c,"viewer"))));model=fs::canonical(fs::path(wide(str(c,"template"))));root=fs::absolute(fs::path(wide(str(c,"output"))));
        need(fs::is_regular_file(python)&&fs::is_regular_file(viewer)&&fs::is_regular_file(model),"Required legacy runtime file missing");
        matrix=repo/L"tools/final_stage/hairgpu_novelty01_matrix.py";need(fs::is_regular_file(matrix),"Legacy matrix unavailable");
        fs::create_directories(root);logs=root/L"native_orchestration";need(fs::create_directory(logs),"Existing orchestration output");
        auto probe=runProcess({python,repo,logs/L"interpreter",{L"-c",L"import sys; assert sys.version_info >= (3,10); print(sys.executable)"},20000});
        need(!probe.timedOut&&probe.exitCode==0,"Legacy interpreter probe failed");
    }
    ProcessResult call(const fs::path& out,const std::string& profile,const std::string& variants,const std::string& scenarios,std::vector<std::wstring> extra,const std::string& label,std::map<std::wstring,std::wstring> env={}){
        need(!fs::exists(out),"Matrix output already exists");
        std::vector<std::wstring> a={matrix.wstring(),L"--repo",repo.wstring(),L"--viewer",viewer.wstring(),L"--template",model.wstring(),L"--output",out.wstring(),L"--profile",wide(profile),L"--variants",wide(variants),L"--scenarios",wide(scenarios)};
        a.insert(a.end(),extra.begin(),extra.end());ProcessSpec s{python,repo,logs/wide(label),std::move(a),0};s.environment=std::move(env);return runProcess(s);
    }
};
void copySummary(const fs::path& from,const fs::path& to){auto p=from/L"novelty01_matrix_summary.json";need(fs::is_regular_file(p)&&!fs::exists(to),"Missing summary or existing output");need(fs::copy_file(p,to,fs::copy_options::none)&&sha256File(p)==sha256File(to),"Summary copy failed");}
}
int legacyMatrixOrchestrator(const Json& cfg,bool practical){
    Run run(cfg);
    if(practical){
        auto cases=loadCases(run.repo);auto ids=selected(str(cfg,"cases","T01,T02,T03,T04,T05,T06,T07"),cases);std::vector<Json> results,selection;bool passed=true;
        auto profile=str(cfg,"profile","pilot"),variants=str(cfg,"variants","B0,P"),seeds=str(cfg,"seeds","1,2"),schedule=str(cfg,"schedule","counterbalanced");
        for(auto& id:ids)selection.push_back(Json::string(id));
        for(auto& id:ids){
            auto& c=cases.at(id);auto out=run.root/wide(id);double guide=number(get(c,"guideCount"),1),tip=number(get(c,"tipOffsetMm"),3);need(std::floor(guide)==guide&&guide<=4000,"Invalid edit guide count");guide=std::max(guide,1.);if(tip==0)tip=3;
            bool fallback=yes(c,"forceFallback");std::map<std::wstring,std::wstring> env={{L"HAIRGPU_THESIS_EDIT_EVAL",L"1"},{L"HAIRGPU_THESIS_CASE",wide(id)},{L"HAIRGPU_THESIS_EDIT_GUIDE_COUNT",wide(format(guide))},{L"HAIRGPU_THESIS_EDIT_TIP_MM",wide(format(tip))},{L"HAIRGPU_THESIS_FORCE_FULL_FALLBACK",fallback?L"1":L"0"}};
            std::vector<std::wstring> extra={L"--seeds",wide(seeds),L"--schedule",wide(schedule)};
            if(cfg.object.count("repetitions")){auto n=number(get(cfg,"repetitions"),0);need(n>=1&&std::floor(n)==n,"Invalid repetitions");extra.insert(extra.end(),{L"--repetitions",wide(format(n))});}
            for(auto kv:std::map<std::string,std::wstring>{{"dry_run",L"--dry-run"},{"continue_on_error",L"--continue-on-error"},{"require_fxc",L"--require-fxc"}})if(yes(cfg,kv.first))extra.push_back(kv.second);
            auto r=run.call(out,profile,variants,str(c,"scenario"),extra,id,env);bool ok=!r.timedOut&&r.exitCode==0;passed=passed&&ok;
            fs::create_directories(out);writeNewFile(out/L"thesis_wrapper_stdout.txt",readFile(run.logs/wide(id)/L"stdout.log"));writeNewFile(out/L"thesis_wrapper_stderr.txt",readFile(run.logs/wide(id)/L"stderr.log"));
            results.push_back(Json::record({{"case",Json::string(id)},{"scenario",get(c,"scenario")},{"guideCount",Json::number(static_cast<unsigned>(guide))},{"tipMm",parseJson(format(tip))},{"forceFallback",Json::boolean(fallback)},{"profile",Json::string(profile)},{"returnCode",Json::number(r.exitCode)},{"ok",Json::boolean(ok)},{"output",path(out)}}));
            if(!ok&&!yes(cfg,"continue_on_error"))break;
        }
        auto summary=Json::record({{"schema",Json::string("hairgpu-thesis-practical-matrix-v3")},{"caseSchema",Json::string(caseSchema)},{"profile",Json::string(profile)},{"selectedCases",Json::list(selection)},{"passed",Json::boolean(passed&&!results.empty())},{"results",Json::list(results)}});
        writeNewJson(run.root/L"thesis_practical_matrix_summary.json",summary);std::cout<<dumpJson(summary)<<"\n";return passed?0:1;
    }
    struct Profile{std::string name,variants,scenarios;const wchar_t* summary;};
    std::vector<Profile> p={{"formal","all","all",L"novelty01_matrix_summary.json"},{"performance","B0,B1,B8,P","all",L"novelty01_performance_matrix_summary.json"},{"determinism","P","S01,S02,S03,S06,S12,S16,S18",L"novelty01_determinism_summary.json"},{"soak","P","S15",L"novelty01_soak_summary.json"}};
    bool skip=yes(cfg,"skip_gtx1660");if(!skip)p.push_back({"gtx1660","B1,B8,P","all",L"novelty01_gtx1660_summary.json"});
    for(auto& v:p){auto out=run.root/wide(v.name);auto r=run.call(out,v.name,v.variants,v.scenarios,{L"--require-fxc"},v.name);if(r.timedOut||r.exitCode)return 1;copySummary(out,run.root/v.summary);}
    auto config=Json::record({{"matrix_summary",path(run.root/L"novelty01_matrix_summary.json")},{"performance_matrix_summary",path(run.root/L"novelty01_performance_matrix_summary.json")},{"output",path(run.root)},{"bootstrap_samples",cfg.object.count("bootstrap_samples")?get(cfg,"bootstrap_samples"):Json::number(10000)},{"confidence",parseJson("0.95")},{"strict_gates",Json::boolean(true)}});
    auto code=legacyNoveltyReport(config);if(code)return code;return legacyNoveltyGate(run.root,run.root/L"novelty01_merge_gate.json",skip);
}
void legacyOrchestratorSelfTest(){
    std::map<std::string,Json> a={{"T01",Json{}},{"T02",Json{}}};need(selected(" T02,T01,T02 ",a)==std::vector<std::string>{"T02","T01"},"Practical ordering");need(selected("all",a).size()==2,"All cases");bool rejected=false;try{selected("T03",a);}catch(...){rejected=true;}need(rejected,"Unknown case accepted");
}
}
