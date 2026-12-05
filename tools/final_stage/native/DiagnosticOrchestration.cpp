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
    auto phase=str(cfg,"phase"),arm=str(cfg,"arm","optimized");
    auto root=fs::absolute(fs::path(wide(str(cfg,"output"))));
    need(!str(cfg,"output").empty(),"Output required");
    need(!yes(cfg,"resume"),"Plan-only mode does not resume measured runs");
    need(fs::create_directories(root),"Output already exists");
    auto plan=exploratory?exploratoryPlan(phase):diagnosticPlan(phase,arm);
    auto record=Json::record({{"schema",Json::string("native-diagnostic-plan-v1")},{"phase",Json::string(phase)},{"arm",Json::string(arm)},{"formalEvidence",Json::boolean(false)},{"measurementExecuted",Json::boolean(false)},{"status",Json::string("PLAN_ONLY")},{"plan",plan}});
    writeNewJson(root/L"final_plan.json",record);
    std::cout<<dumpJson(record)<<"\n";
    if(yes(cfg,"dry_run"))return 0;
    std::cerr<<"Custom-control diagnostic measurement is not qualified for the native runner; plan saved, no measurement performed.\n";return 5;
}
void diagnosticSelfTest(){
    for(auto kv:std::map<std::string,unsigned>{{"qualification",1},{"dense-qualification",2},{"performance-causes",8},{"diagnostic",4},{"sensitivity",10},{"feedback",2},{"ratio",13},{"crossover",7},{"power",1},{"lod",4},{"reference",2},{"guide-reference",1},{"follower-trajectory",1},{"fault",2},{"memory",4},{"ablation",2},{"mechanisms",2},{"low-spec",1},{"confirmation",4}})need(diagnosticPlan(kv.first,"optimized").array.size()==kv.second,"Diagnostic phase count");
    for(auto kv:std::map<std::string,unsigned>{{"scale",5},{"shape",6},{"multi-scalp",3},{"fiber-patch",2}})need(exploratoryPlan(kv.first).array.size()==kv.second,"Exploratory phase count");
    auto causes=diagnosticPlan("performance-causes","optimized");for(unsigned i=2;i<8;i+=2)need(causes.array[i].array[6].array.size()==causes.array[i-2].array[6].array.size()+1,"Single-factor arms");
}
}
