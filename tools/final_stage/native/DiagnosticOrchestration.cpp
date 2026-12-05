#include "Foundation.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
namespace experiment {
namespace {
using S=std::vector<std::string>;
using Rows=std::vector<Json>;
const Json nil;
void need(bool ok,const std::string& m){if(!ok)throw std::runtime_error(m);}
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k,const std::string& fallback=""){auto& v=get(j,k);return v.kind==Json::Kind::Null?fallback:v.scalar;}
bool yes(const Json& j,const std::string& k){return get(j,k).kind==Json::Kind::Bool&&str(j,k)=="true";}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json strings(const S& a){Rows r;for(auto& v:a)r.push_back(Json::string(v));return Json::list(r);}
S plus(S a,const S& b){a.insert(a.end(),b.begin(),b.end());return a;}
std::string pad(unsigned n){std::ostringstream s;s<<std::setw(3)<<std::setfill('0')<<n;return s.str();}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
std::map<std::string,S> arms(){
    S cap={"--payload-percent","100"},rec=plus(cap,{"--gpu-only-timing","--recovery-frames","32"}),opt=plus(rec,{"--sparse-render","--direct-full-render","--compact-follower-points"}),qual=plus(opt,{"--dense-payload","--strict-capacity","--rebase-history"});
    return {{"original",{}},{"capacity100",cap},{"recovery",rec},{"optimized",opt},{"qualified",qual}};
}
Json tuple(const std::string& name,const std::string& profile,const std::string& variants,const std::string& scenarios,const std::string& seeds,unsigned repetitions,const S& flags){return Json::list({Json::string(name),Json::string(profile),Json::string(variants),Json::string(scenarios),Json::string(seeds),Json::number(repetitions),strings(flags)});}
bool safeName(const std::string& s){return !s.empty()&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos;}
fs::path requiredPath(const Json& cfg,const char* k){auto s=str(cfg,k);need(!s.empty(),std::string("Missing ")+k);return fs::canonical(fs::path(wide(s)));}
Json read(const fs::path& p){return parseJson(readFile(p));}
struct Runtime{
    fs::path repo,viewer,model,git,python,matrix,root,logs;
    std::string commit;
    explicit Runtime(const Json& c,bool resume){
        repo=requiredPath(c,"repo");git=requiredPath(c,"git");python=requiredPath(c,"legacy_interpreter");
        viewer=fs::canonical(str(c,"viewer").empty()?repo/L"bin/Release/HairSystem/HairSystem.exe":fs::path(wide(str(c,"viewer"))));
        model=fs::canonical(str(c,"template").empty()?repo/L"docs/sample_assets/final_runtime_suite_template.json":fs::path(wide(str(c,"template"))));
        matrix=repo/L"tools/final_stage/hairgpu_novelty01_matrix.py";need(fs::is_regular_file(matrix),"Legacy matrix missing");need(!str(c,"output").empty(),"Output required");root=fs::absolute(fs::path(wide(str(c,"output"))));
        if(resume)need(fs::is_directory(root),"Resume directory missing");else need(fs::create_directories(root),"Output already exists");
        logs=root/L"native_diagnostic_logs";fs::create_directories(logs);
        unsigned attempt=1;while(fs::exists(logs/std::to_wstring(attempt)))++attempt;logs/=std::to_wstring(attempt);need(fs::create_directory(logs),"Orchestration log exists");
        auto g=[&](const wchar_t* label,std::vector<std::wstring> a){auto d=logs/label;auto r=runProcess({git,repo,d,std::move(a),30000});need(!r.timedOut&&r.exitCode==0,"Git check failed");return trim(readFile(d/L"stdout.log"));};
        commit=g(L"head",{L"rev-parse",L"HEAD"});need(commit.size()==40&&commit.find_first_not_of("0123456789abcdef")==std::string::npos,"Invalid HEAD");
        auto status=g(L"status",{L"status",L"--porcelain",L"--untracked-files=no"});need(status.empty()||yes(c,"dry_run"),"Tracked source dirty");
        auto r=runProcess({python,repo,logs/L"interpreter",{L"-c",L"import sys; assert sys.version_info >= (3,10); print(sys.executable)"},20000});need(!r.timedOut&&r.exitCode==0,"Legacy interpreter probe failed");
    }
    std::vector<std::wstring> args(const fs::path& out,const std::string& profile,const std::string& variants,const std::string& scenarios,const std::string& seeds,unsigned reps,const S& controls,bool dry,bool cont){
        std::vector<std::wstring> a={matrix.wstring(),L"--repo",repo.wstring(),L"--viewer",viewer.wstring(),L"--template",model.wstring(),L"--output",out.wstring(),L"--profile",wide(profile),L"--variants",wide(variants),L"--scenarios",wide(scenarios),L"--seeds",wide(seeds),L"--repetitions",std::to_wstring(reps),L"--decision-audit",L"--applied-input-audit"};for(auto& c:controls)a.push_back(wide(c));if(dry)a.push_back(L"--dry-run");if(cont)a.push_back(L"--continue-on-error");return a;
    }
    int run(const std::string& label,const std::vector<std::wstring>& args,const fs::path& asset,const fs::path& log){
        need(safeName(label),"Unsafe arm name");ProcessSpec spec{python,repo,log,args,0};spec.environment[L"HAIRGPU_FROZEN_ASSET_MANIFEST"]=asset.wstring();auto r=runProcess(spec);return static_cast<int>(r.exitCode);
    }
};
}
Json diagnosticPlan(const std::string& phase,const std::string& arm){
    auto a=arms();need(a.count(arm)!=0,"Unknown arm");auto& selected=a.at(arm);auto& opt=a.at("optimized");auto& qualified=a.at("qualified");Rows r;
    auto add=[&](std::string n,std::string p,std::string v,std::string s,std::string seeds,unsigned reps,S c){r.push_back(tuple(n,p,v,s,seeds,reps,c));};
    if(phase=="performance-causes"){
        std::vector<std::pair<std::string,S>> causes={{"cause_optimized",opt},{"cause_strict",plus(opt,{"--strict-capacity"})},{"cause_dense",plus(opt,{"--strict-capacity","--dense-payload"})},{"cause_rebase",plus(opt,{"--strict-capacity","--dense-payload","--rebase-history"})}};
        for(auto& c:causes)for(std::string p:{"formal","performance"})add(c.first+(p=="performance"?"":"_quality"),p,"B0,P","S01,S11,S15","1,2,3",1,c.second);
    }else if(phase=="dense-qualification"){for(std::string n:{"optimized","qualified"})add(n,"smoke","B0,P","S01,S11,S15,S17","1",1,a.at(n));}
    else if(phase=="follower-trajectory")add("follower_trajectory","smoke","P,A12","S01,S11,S15","1,2,3",1,plus(qualified,{"--guide-trajectory","--follower-trajectory"}));
    else if(phase=="guide-reference")add("trajectory","smoke","P,A12","S01,S08,S11,S14,S15,S16","1,2,3",1,plus(qualified,{"--guide-trajectory"}));
    else if(phase=="mechanisms"){std::string v="B0,B2,B3,B5,B6,B7,P";for(unsigned i=1;i<=15;++i)v+=",A"+std::to_string(i);for(std::string p:{"formal","performance"})add(p,p,v,"S01,S11,S15","1,2,3",1,qualified);}
    else if(phase=="low-spec")add("gtx1660","gtx1660","B0,P","S01,S11,S15,S17","1,2,3",1,selected);
    else if(phase=="qualification")add("qualify","smoke","B0,P","S01,S15","1",1,selected);
    else if(phase=="memory"){for(std::string p:{"formal","performance"})for(unsigned v:{25u,50u}){S c={"--payload-percent",std::to_string(v)};c.insert(c.end(),opt.begin()+2,opt.end());add(p+"_pool"+std::to_string(v),p,"P,A1","S01,S15","1,2,3",1,c);}}
    else if(phase=="diagnostic"){for(std::string n:{"original","capacity100","recovery","optimized"})add(n,"smoke","B0,P","S01,S08,S11,S12,S14,S15,S16,S17","1",1,a.at(n));}
    else if(phase=="crossover"){for(unsigned p:{0u,10u,25u,50u,75u,90u,100u})add("crossover"+pad(p),"performance","B0,P","S11,S15","1,2,3",1,plus(selected,{"--dynamic-floor-percent",std::to_string(p),"--dynamic-ratio-percent","100"}));}
    else if(phase=="ratio"){for(unsigned p:{0u,1u,5u,10u,20u,30u,40u,50u,60u,70u,80u,90u,100u})add("floor"+pad(p),"smoke","P,A12","S11,S15","1",1,plus(opt,{"--dynamic-floor-percent",std::to_string(p)}));}
    else if(phase=="lod"){for(unsigned s:{1u,2u,4u})add("lod"+std::to_string(s),"performance","B0,P","S01,S15","1,2,3",1,plus(selected,{"--render-lod-stride",std::to_string(s)}));add("lod_cycle","performance","B0,P","S01,S15","1,2,3",1,plus(selected,{"--render-lod-stride","1","--render-lod-cycle"}));}
    else if(phase=="power")add("power","performance","B0,P","S01,S11,S15","1,2,3",1,selected);
    else if(phase=="reference"){add("range","smoke","P","S01,S08,S11,S12,S14,S15","1",1,plus(a.at("recovery"),{"--same-follower-reference"}));add("point","smoke","P","S01,S08,S11,S12,S14,S15","1",1,plus(opt,{"--same-follower-reference"}));}
    else if(phase=="fault"){for(std::string n:{"invalid-index","stale-version"})add(n,"smoke","P","S01,S11,S15","1",1,plus(opt,{"--fault",n}));}
    else if(phase=="feedback"){add("serial","performance","B0,P","S01,S14,S15","1",1,selected);add("async","performance","B0,P","S01,S14,S15","1",1,plus(selected,{"--async-counters"}));}
    else if(phase=="sensitivity"){
        for(unsigned p:{25u,50u,75u,100u}){S c={"--payload-percent",std::to_string(p)};c.insert(c.end(),opt.begin()+2,opt.end());add("payload"+std::to_string(p),"smoke","P","S01,S11,S14,S15","1",1,c);}
        for(unsigned b:{16u,32u,64u})add("block"+std::to_string(b),"smoke","P","S01,S11,S14,S15","1",1,plus(opt,{"--block-size",std::to_string(b)}));
        for(unsigned t:{35u,65u,90u})add("threshold"+std::to_string(t),"smoke","P","S01,S11,S14,S15","1",1,plus(opt,{"--dynamic-ratio-percent",std::to_string(t)}));
    }else if(phase=="ablation"){for(std::string p:{"formal","performance"})add(p,p,"B0,P,A1,A7,A8,A10,A11,A12","S01,S08,S11,S14,S15","1,2,3",2,{"--payload-percent","100","--sparse-render","--direct-full-render"});}
    else if(phase=="confirmation"){for(std::string p:{"formal","performance","determinism","soak"}){bool all=p=="formal"||p=="performance";add(p,p,"B0,P",all?"all":"S14,S15",all?"1,2,3":"1",p=="soak"?1:3,selected);}}
    else throw std::runtime_error("Unknown diagnostic phase");
    std::set<std::string> ids;for(auto& v:r)need(safeName(v.array[0].scalar)&&ids.insert(v.array[0].scalar).second,"Duplicate arm");return Json::list(r);
}
Json exploratoryPlan(const std::string& phase){
    Rows r;auto add=[&](std::string name,unsigned g,unsigned p,unsigned l,unsigned s=0,unsigned c=1){Rows args={Json::number(g),Json::number(24),Json::number(p),Json::number(l),Json::number(s),Json::number(c)};r.push_back(Json::list({Json::string(name),exploratoryOperation("generation",Json::list(args))}));};
    if(phase=="scale"){for(auto v:std::vector<std::pair<unsigned,unsigned>>{{1000,128},{2000,128},{4000,128},{4000,32},{4000,64}})add("g"+std::to_string(v.first)+"_p"+std::to_string(v.second),v.first,v.second,500);}
    else if(phase=="fiber-patch"){add("fiber25k",1000,64,300,4);add("fiber50k",2000,64,300,4);}
    else if(phase=="multi-scalp"){add("one_50k",2000,128,500);add("one_100k",4000,128,500);add("two_50k",4000,128,500,0,2);}
    else if(phase=="shape"){for(unsigned l:{100u,500u,1000u})add("canonical_l"+std::to_string(l),2000,128,l);add("straight_l500",2000,128,500,1);add("wave_l500",2000,128,500,2);add("curly_l500",2000,128,500,3);}
    else throw std::runtime_error("Unknown exploratory phase");
    return Json::list(r);
}
int diagnosticRun(const Json& cfg,bool exploratory){
    auto phase=str(cfg,"phase"),arm=str(cfg,"arm","optimized");bool resume=yes(cfg,"resume");need(!exploratory||!resume,"Exploratory resume unsupported");Runtime rt(cfg,resume);
    if(exploratory){
        auto plan=exploratoryPlan(phase);writeNewJson(rt.root/L"plan.json",plan);bool failed=false;
        for(auto& item:plan.array){auto name=item.array[0].scalar;auto folder=rt.root/wide(name);fs::create_directory(folder);
            try{
                auto manifest=exploratoryOperation("export",Json::record({{"viewer",path(rt.viewer)},{"repo",path(rt.repo)},{"git",path(rt.git)},{"root",path(folder/L"asset")},{"generation",item.array[1]}}));
                auto asset=fs::path(wide(manifest.scalar));std::vector<std::string> profiles={"exploratory"};if(yes(cfg,"quality"))profiles.push_back("exploratory-quality");
                for(auto& profile:profiles){auto controls=arms().at("qualified");auto args=rt.args(folder/wide(profile),profile,"B0,P",phase=="multi-scalp"||phase=="fiber-patch"?"S01":"S01,S11,S15","1,2,3",1,controls,false,true);
                    auto log=rt.logs/wide(name+"_"+profile);int code=rt.run(name,args,asset,log);failed=failed||code!=0;writeNewFile(folder/(wide(profile)+L".log"),readFile(log/L"stdout.log")+"\n"+readFile(log/L"stderr.log"));}
            }catch(const std::exception& e){failed=true;writeNewJson(folder/L"failure.json",Json::record({{"error",Json::string(e.what())}}));}
        }return failed?1:0;
    }
    auto plan=diagnosticPlan(phase,arm);auto asset=fs::canonical(str(cfg,"asset_manifest").empty()?rt.model.parent_path()/wide(str(get(read(rt.model),"source"),"asset_manifest")):fs::path(wide(str(cfg,"asset_manifest"))));need(fs::is_regular_file(asset),"Frozen manifest missing");
    auto identity=Json::record({{"schema",Json::string("sgapt-final-plan-v1")},{"phase",Json::string(phase)},{"arm",Json::string(arm)},{"commit",Json::string(rt.commit)},{"asset_manifest",path(asset)},{"asset_sha256",Json::string(sha256File(asset))},{"viewer_sha256",Json::string(sha256File(rt.viewer))},{"template_sha256",Json::string(sha256File(rt.model))},{"matrix_sha256",Json::string(sha256File(rt.matrix))},{"dry_run",Json::boolean(yes(cfg,"dry_run"))},{"formalEvidence",Json::boolean(false)}});
    Rows entries;std::map<std::string,std::vector<std::wstring>> commands;
    bool cont=yes(cfg,"continue_on_error")||phase=="fault";
    for(auto& row:plan.array){auto& v=row.array;auto name=v[0].scalar;S controls;for(auto& c:v[6].array)controls.push_back(c.scalar);auto args=rt.args(rt.root/wide(name),v[1].scalar,v[2].scalar,v[3].scalar,v[4].scalar,static_cast<unsigned>(std::stoul(v[5].scalar)),controls,yes(cfg,"dry_run"),cont);commands[name]=args;Rows argv={path(rt.python)};for(auto& arg:args)argv.push_back(Json::string(utf8(arg)));entries.push_back(Json::record({{"name",Json::string(name)},{"command",Json::list(argv)},{"status",Json::string("planned")}}));}
    identity.object["arms"]=Json::list(entries);auto manifest=rt.root/L"final_plan.json";if(resume)need(dumpJson(read(manifest))==dumpJson(identity),"Resume identity or command mismatch");else writeNewJson(manifest,identity);
    auto states=rt.root/L"arm_status";fs::create_directories(states);bool failed=false;
    for(auto& row:entries){auto name=str(row,"name");auto state=states/wide(name);auto out=rt.root/wide(name);
        if(fs::exists(state)){auto complete=state/L"result.json";if(!fs::is_regular_file(complete)||str(read(complete),"status")!="completed")failed=true;continue;}
        need(fs::create_directory(state),"Arm status exists");
        if(fs::exists(out)){failed=true;writeNewJson(state/L"result.json",Json::record({{"status",Json::string("incomplete")}}));continue;}
        writeNewJson(state/L"started.json",Json::record({{"status",Json::string("running")},{"planSha256",Json::string(sha256File(manifest))}}));auto log=rt.logs/wide(name);auto code=rt.run(name,commands.at(name),asset,log);
        writeNewFile(rt.root/(wide(name)+L".log"),readFile(log/L"stdout.log")+"\n"+readFile(log/L"stderr.log"));writeNewJson(state/L"result.json",Json::record({{"status",Json::string(code?"failed":"completed")},{"exit_code",Json::number(static_cast<unsigned>(code))}}));failed=failed||code!=0;if(failed&&!cont)break;
    }return failed?1:0;
}
void diagnosticSelfTest(){
    for(auto kv:std::map<std::string,unsigned>{{"qualification",1},{"dense-qualification",2},{"performance-causes",8},{"diagnostic",4},{"sensitivity",10},{"feedback",2},{"ratio",13},{"crossover",7},{"power",1},{"lod",4},{"reference",2},{"guide-reference",1},{"follower-trajectory",1},{"fault",2},{"memory",4},{"ablation",2},{"mechanisms",2},{"low-spec",1},{"confirmation",4}})need(diagnosticPlan(kv.first,"optimized").array.size()==kv.second,"Diagnostic phase count");
    for(auto kv:std::map<std::string,unsigned>{{"scale",5},{"shape",6},{"multi-scalp",3},{"fiber-patch",2}})need(exploratoryPlan(kv.first).array.size()==kv.second,"Exploratory phase count");
    auto causes=diagnosticPlan("performance-causes","optimized");for(unsigned i=2;i<8;i+=2)need(causes.array[i].array[6].array.size()==causes.array[i-2].array[6].array.size()+1,"Single-factor arms");
}
}
