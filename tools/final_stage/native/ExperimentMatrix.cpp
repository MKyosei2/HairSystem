#include "Foundation.h"
#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <set>
#include <algorithm>
#include <tuple>
#include <charconv>

namespace experiment {
namespace {
void need(bool value,const char* why){if(!value)throw std::runtime_error(why);}
const Json& field(const Json& j,const char* k){
    need(j.kind==Json::Kind::Object&&j.object.count(k)==1,"Missing matrix contract field");return j.object.at(k);
}
void eq(const Json& j,const char* key,const Json& expected){
    if(dumpJson(field(j,key))!=dumpJson(expected))throw std::runtime_error(std::string("Matrix contract mismatch: ")+key);
}
struct Profile {const char* name;unsigned warmup,measurement;const char* mode;bool truth;};
constexpr Profile pilot{"pilot",300,1800,"quality",true};
constexpr Profile quality{"formal",600,6000,"quality",true};
constexpr Profile performance{"performance",600,6000,"performance",false};
constexpr Profile determinism{"determinism",600,6000,"determinism",true};
constexpr Profile soak{"soak",600,108000,"robustness",true};
std::string scenario(unsigned n){return std::string("S")+(n<10?"0":"")+std::to_string(n);}
std::vector<unsigned> allScenarios(){std::vector<unsigned> s;for(unsigned n=1;n<=18;++n)s.push_back(n);return s;}
struct Stage {std::string name;Profile profile;std::vector<unsigned> scenarios;unsigned repetitions;};
std::vector<Stage> stages(bool qualification,unsigned cycles){
    if(!qualification)return {{"Pilot",pilot,{1,7,13,16,17},1},{"Quality",quality,allScenarios(),1},
        {"Performance",performance,allScenarios(),1},{"Determinism",determinism,{1},2},{"Soak",soak,{1,13},1}};
    need(cycles>=1&&cycles<=3,"Thermal cycles must be 1..3");
    std::vector<Stage> result={{"performance_s01_repeat3",performance,{1},3},
        {"performance_representative",performance,{1,7,13,16,17,18},1},{"determinism_s01_repeat3",determinism,{1},3},
        {"ground_truth_repair_stress",quality,{13},1}};
    // The legacy matrix resets counterbalancing for each thermal invocation.
    for(unsigned n=1;n<=cycles;++n)result.push_back({"thermal_cycle_0"+std::to_string(n),pilot,{13},1});
    result.push_back({"soak_full_prequalification",soak,{1,13},1});return result;
}
Json createPlan(const Json& contract,bool qualification,unsigned cycles,const std::map<std::string,std::string>& sourceHashes){
    const auto& comparison=field(contract,"comparisonDesign");
    eq(comparison,"primaryMethods",Json::list({Json::string("B0"),Json::string("P")}));
    eq(comparison,"schedule",Json::string("counterbalanced"));
    eq(comparison,"seeds",Json::list({Json::number(1)}));
    eq(comparison,"repetitions",Json::number(1));
    eq(comparison,"seedInputAlgorithm",Json::string("sha256-scenario-physical-input-v2"));
    eq(comparison,"sameBinary",Json::boolean(true));
    eq(comparison,"sameCanonicalAsset",Json::boolean(true));
    const auto& budget=field(comparison,"runBudget");
    eq(budget,"formalTotalRuns",Json::number(90));eq(budget,"expectedRunsPerMethod",Json::number(45));
    const auto& counts=field(budget,"profileRunCounts");
    eq(counts,"pilot",Json::number(10));eq(counts,"formal",Json::number(36));eq(counts,"performance",Json::number(36));
    eq(counts,"determinism",Json::number(4));eq(counts,"soak",Json::number(4));
    const auto& workload=field(contract,"fixedWorkload");
    for(auto kv:std::map<std::string,unsigned>{{"displayStrandCount",100000},{"guideStrandCount",4000},{"followersPerGuide",24},{"particlesPerStrand",128},{"solverIterations",6},{"groupsPerBlock",32},{"renderWidth",1920},{"renderHeight",1080},{"presentSyncInterval",0}})
        eq(workload,kv.first.c_str(),Json::number(kv.second));
    eq(workload,"vsync",Json::boolean(false));
    const auto& scenarios=field(contract,"scenarios");
    need(scenarios.kind==Json::Kind::Object&&scenarios.object.size()==18,"Expected 18 scenarios");
    std::vector<Json> runs;unsigned b0=0,p=0;
    std::set<std::string> ids;
    for(const auto& stage:stages(qualification,cycles)){
        unsigned stageOrder=0;
        for(std::size_t i=0;i<stage.scenarios.size();++i){
            auto code=scenario(stage.scenarios[i]);
            const auto& sc=field(scenarios,code.c_str());
            auto canonical="benchmarks/novelty01/sgapt_scenarios/"+code+".json";
            eq(sc,"timelinePath",Json::string(canonical));
            const auto& runtime=field(sc,"runtimeScenarioName");
            need(runtime.kind==Json::Kind::String&&!runtime.scalar.empty(),"Missing runtime scenario name");
            for(unsigned rep=0;rep<stage.repetitions;++rep){
                const bool reverse=(i+rep)%2!=0;
                for(unsigned methodIndex=0;methodIndex<2;++methodIndex){
                    const bool proposed=(methodIndex==1)!=reverse;
                    const std::string variant=proposed?"P":"B0";
                    if(proposed)++p;else ++b0;
                    std::ostringstream id;id<<"N01_"<<stage.profile.name<<"_"<<variant<<"_"<<code<<"_seed001_r"<<std::setw(2)<<std::setfill('0')<<rep+1;
                    auto key=stage.name+"/"+id.str();need(ids.insert(key).second,"Duplicate matrix run");
                    auto hash=sourceHashes.find(code);need(hash!=sourceHashes.end(),"Missing canonical source digest");
                    runs.push_back(Json::record({{"runOrder",Json::number(runs.size())},{"stageRunOrder",Json::number(stageOrder++)},
                        {"stage",Json::string(stage.name)},{"caseId",Json::string(id.str())},{"runKey",Json::string(key)},
                        {"profile",Json::string(stage.profile.name)},{"variant",Json::string(variant)},
                        {"scenario",Json::string(code)},{"runtimeScenario",runtime},{"seed",Json::number(1)},
                        {"repetition",Json::number(rep)},{"warmupFrames",Json::number(stage.profile.warmup)},
                        {"measurementFrames",Json::number(stage.profile.measurement)},{"measurementMode",Json::string(stage.profile.mode)},
                        {"groundTruth",Json::boolean(stage.profile.truth)},
                        {"canonicalTimelinePath",Json::string(canonical)},{"canonicalTimelineSha256",Json::string(hash->second)},
                        {"seededInputStatus",Json::string("NOT_MATERIALIZED")}}));
                }
            }
        }
    }
    const unsigned expected=qualification?30+2*cycles:90;
    need(runs.size()==expected&&p==expected/2&&b0==expected/2,"Run count mismatch");
    return Json::record({{"schema",Json::string("hairsystem-cpp-matrix-plan-v1")},
        {"status",Json::string("PLANNED_NOT_EXECUTED")},{"formalEvidence",Json::boolean(false)},
        {"revision",Json::string("70.32")},{"planType",Json::string(qualification?"qualification":"formal")},
        {"runCount",Json::number(expected)},{"B0Count",Json::number(b0)},{"PCount",Json::number(p)},
        {"qualificationThermalCycles",qualification?Json::number(cycles):Json{}},
        {"fixedWorkload",workload},{"runs",Json::list(std::move(runs))}});
}
}
Json experimentRunPlan(const fs::path& repo,bool qualification,unsigned thermalCycles){
    auto root=fs::canonical(repo);
    auto path=root/L"docs"/L"experiments"/L"NOVELTY01_FORMAL_CONTRACT_7032.json";
    auto bytes=readFile(path);auto contract=parseJson(bytes);
    std::map<std::string,std::string> hashes;
    for(unsigned n=1;n<=18;++n){
        auto code=scenario(n);
        auto timeline=root/L"benchmarks"/L"novelty01"/L"sgapt_scenarios"/fs::path(code+".json");
        auto source=readFile(timeline);auto j=parseJson(source);
        eq(j,"novelty01DesignScenario",Json::string(code));
        hashes.emplace(code,sha256Bytes(source));
    }
    auto result=createPlan(contract,qualification,thermalCycles,hashes);
    result.object["contractSha256"]=Json::string(sha256Bytes(bytes));return result;
}
namespace {
const Json emptyValue;
const Json& lookup(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?emptyValue:i->second;}
Json fallback(const Json& j,const std::string& k,Json v){auto i=j.object.find(k);return i==j.object.end()?v:i->second;}
std::string str(const Json& j){need(j.kind==Json::Kind::String,"Expected string");return j.scalar;}
long long integer(const Json& j){need(j.kind==Json::Kind::Number||j.kind==Json::Kind::String,"Expected integer");long long v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size(),"Invalid integer");return v;}
const std::vector<Json>& arr(const Json& j){need(j.kind==Json::Kind::Array,"Expected array");return j.array;}
Json obj(const Json& j){need(j.kind==Json::Kind::Object,"Expected object");return j;}
std::string idx(long long i){return (i<10?"0":"")+std::to_string(i);}
void push(std::vector<Json>& rows,Json row){need(rows.size()<1000000,"Too many cases");rows.push_back(std::move(row));}
Json sn(long long n){return parseJson(std::to_string(n));}
using Key=std::tuple<std::string,std::string,long long>;
Key key(const Json& r){return {str(field(r,"method")),str(field(r,"scenario")),integer(field(r,"seed"))};}
}
Json legacyMatrixOrder(const Json& request){
    const auto& vs=arr(field(request,"variants"));const auto& ss=arr(field(request,"scenarios"));const auto& seeds=arr(field(request,"seeds"));
    auto reps=integer(field(request,"repetitions"));auto schedule=str(field(request,"schedule"));
    need(reps>=0&&reps<=100000,"Invalid repetitions");std::vector<Json> rows;
    for(std::size_t i=0;i<ss.size();++i)for(std::size_t j=0;j<seeds.size();++j)for(long long r=0;r<reps;++r){
        auto reverse=schedule=="counterbalanced"&&(i+j+static_cast<std::size_t>(r))%2!=0;
        for(std::size_t v=0;v<vs.size();++v)push(rows,Json::list({Json::number(rows.size()),ss[i],seeds[j],sn(r),vs[reverse?vs.size()-1-v:v]}));
    }return Json::list(std::move(rows));
}
Json legacySuiteCasePlan(const Json& request){
    auto mode=str(field(request,"mode"));const auto& cfg=field(request,"config");
    need(cfg.kind==Json::Kind::Object,"Invalid suite config");std::vector<Json> rows;
    if(mode=="formal"){
        auto defaults=obj(fallback(cfg,"run_defaults",Json::record({}))),source=obj(fallback(cfg,"source",Json::record({})));
        auto goals=fallback(cfg,"goals",Json::record({}));if(goals.kind!=Json::Kind::Object)goals=Json::record({});
        auto base=fs::canonical(fs::path(wide(str(field(request,"configDir")))));
        auto reps=integer(fallback(cfg,"repetitions_per_seed",Json::number(1)));need(reps>=0&&reps<=100000,"Invalid repetitions");
        auto methods=fallback(cfg,"methods",Json::list({})),scenarios=fallback(cfg,"scenarios",Json::list({})),seeds=fallback(cfg,"seeds",Json::list({}));
        std::set<std::string> names;
        for(const auto& method:arr(methods))for(const auto& scenario:arr(scenarios)){
            auto code=str(field(method,"code")),sc=str(field(scenario,"code")),raw=str(field(scenario,"timeline"));
            need(!raw.empty(),"Missing scenario timeline");auto timeline=fs::weakly_canonical(base/fs::path(wide(raw)));need(fs::is_regular_file(timeline),"Scenario timeline missing");
            auto assertions=fallback(parseJson(readFile(timeline)),"assertions",Json::record({}));need(assertions.kind==Json::Kind::Object,"Invalid timeline assertions");
            if(lookup(scenario,"assertions").kind==Json::Kind::Object)assertions=lookup(scenario,"assertions");
            for(const auto& seed:arr(seeds))for(long long r=0;r<reps;++r){
                auto name=str(fallback(defaults,"run_name_prefix",Json::string("novelty01")))+"_"+code+"_"+sc+"_"+std::to_string(integer(seed))+"_r"+idx(r);
                need(names.insert(name).second,"Duplicate generated suite run name");auto row=defaults;auto& o=row.object;
                o["run_name"]=Json::string(name);o["case_id"]=o["run_name"];o["method"]=Json::string(code);o["variant"]=o["method"];
                o["scenario"]=Json::string(sc);o["scenario_timeline"]=Json::string(utf8(timeline.wstring()));o["seed"]=sn(integer(seed));o["repetition_index"]=sn(r);
                o["measurement_mode"]=fallback(scenario,"measurement_mode",fallback(defaults,"measurement_mode",Json::string("performance")));
                o["assertions"]=assertions;o["asset_manifest"]=lookup(source,"asset_manifest");o["shader_root"]=lookup(source,"shader_root");
                o["allowed_asset_source_branches"]=fallback(source,"allowed_asset_source_branches",Json::list({}));
                (void)arr(o["allowed_asset_source_branches"]);o["special_kind"]=Json::string("formal");
                o["method_settings"]=obj(fallback(method,"settings",Json::record({})));o["scientific_goals"]=goals;push(rows,std::move(row));
            }
        }
    }else{
        need(mode=="determinism"||mode=="long-run","Invalid suite plan mode");std::map<Key,Json> templates;
        for(const auto& row:arr(field(request,"formalRuns")))templates[key(row)]=row;
        auto entries=fallback(cfg,mode=="determinism"?"determinism_replays":"long_runs",Json::list({}));
        for(const auto& entry:arr(entries)){
            auto it=templates.find(key(entry));need(it!=templates.end(),"Special run template not found");auto id=str(field(entry,"id"));need(!id.empty(),"Missing special run id");
            if(mode=="determinism"){
                auto reps=integer(fallback(entry,"repetitions",Json::number(1)));need(reps>=0&&reps<=100000,"Invalid replay repetitions");
                for(long long i=0;i<reps;++i){
                    auto row=it->second;auto& o=row.object;o["run_name"]=Json::string(id+"_r"+idx(i));o["case_id"]=o["run_name"];o["repetition_index"]=sn(i);
                    o["measurement_mode"]=Json::string("determinism");o["special_kind"]=Json::string("determinism");o["settings_hash"]=Json::string("");push(rows,std::move(row));
                }
            }else{
                auto row=it->second;auto& o=row.object;o["run_name"]=Json::string(id);o["case_id"]=o["run_name"];
                o["measurement_frames"]=sn(integer(field(entry,"measurement_frames")));o["timeout_seconds"]=sn(integer(field(entry,"timeout_seconds")));
                o["timeline_repeat"]=fallback(entry,"timeline_repeat",Json::boolean(true));o["special_kind"]=Json::string("long_run");o["settings_hash"]=Json::string("");push(rows,std::move(row));
            }
        }
    }return Json::list(std::move(rows));
}
void legacySuitePlanSelfTest(){
    auto order=legacyMatrixOrder(parseJson(R"({"variants":["B0","P"],"scenarios":["S01","S02"],"seeds":[1,2],"repetitions":2,"schedule":"counterbalanced"})"));
    need(order.array.size()==16&&order.array[0].array[4].scalar=="B0"&&order.array[2].array[4].scalar=="P"&&order.array[4].array[4].scalar=="P"&&order.array[8].array[4].scalar=="P","Legacy paired order");
    auto req=parseJson(R"({"mode":"determinism","config":{"determinism_replays":[{"id":"D","method":"B0","scenario":"S01","seed":1,"repetitions":2}]},"formalRuns":[{"method":"B0","scenario":"S01","seed":1,"run_name":"original","settings_hash":"before"}]})");
    auto d=legacySuiteCasePlan(req);need(d.array.size()==2&&field(d.array[1],"run_name").scalar=="D_r01"&&field(d.array[1],"settings_hash").scalar.empty(),"Legacy replay plan");
    req.object["mode"]=Json::string("long-run");req.object["config"]=parseJson(R"({"long_runs":[{"id":"L","method":"B0","scenario":"S01","seed":1,"measurement_frames":108000,"timeout_seconds":7200}]})");
    auto l=legacySuiteCasePlan(req);need(l.array.size()==1&&field(l.array[0],"measurement_frames").scalar=="108000"&&field(l.array[0],"timeline_repeat").scalar=="true","Legacy soak plan");
    req.object["formalRuns"]=Json::list({});bool rejected=false;try{(void)legacySuiteCasePlan(req);}catch(...){rejected=true;}need(rejected,"Missing replay template accepted");
}
void matrixSelfTest(){
    auto formal=stages(false,3);unsigned n=0;
    for(const auto& s:formal)n+=static_cast<unsigned>(s.scenarios.size())*2*s.repetitions;
    need(n==90,"Formal stage count");
    for(unsigned cycles=1;cycles<=3;++cycles){
        unsigned runs=0;for(const auto& s:stages(true,cycles))runs+=static_cast<unsigned>(s.scenarios.size())*2*s.repetitions;
        need(runs==30+2*cycles,"Qualification stage count");
    }
    need(guardedExitCode(92,false)==92&&guardedExitCode(0,false)==96&&guardedExitCode(0,true)==0,"Guard exit policy");
}
}
