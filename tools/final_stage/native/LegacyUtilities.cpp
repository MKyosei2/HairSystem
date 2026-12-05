#include "Foundation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>
namespace experiment {
namespace {
using U=std::uint64_t;
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
Json val(const Json& j,const std::string& k,Json fallback={}){auto i=j.object.find(k);return i==j.object.end()?fallback:i->second;}
std::string str(const Json& j,const std::string& k,const std::string& fallback=""){auto v=val(j,k,Json::string(fallback));need(v.kind==Json::Kind::String,"Expected string setting");return v.scalar;}
U uintVal(const Json& j){U n=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),n);need(j.kind==Json::Kind::Number&&r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size(),"Expected unsigned integer");return n;}
std::string seedText(const Json& j){std::int64_t v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);need(j.kind==Json::Kind::Number&&r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size(),"Expected signed integer seed");return std::to_string(v);}
const std::array<const char*,5> oldFlags={"enableMicrotype","enableCBMA","enablePhysicsIslands","enableRodRepair","enableGpuResident"};
const std::array<const char*,5> finalFlags={"enableMicrotype","enableBudgetedPhysics","enableCertificateRender","enablePerStrandEdit","enableGpuResident"};
const std::array<const char*,5> slugs={"microtype","budgeted_physics","certificate_render","per_strand_edit","gpu_resident"};
const std::array<std::array<const char*,3>,10> scenarios={{{"S01_StaticGroom","static","Static groom baseline viewport."},{"S02_HeadMotion","motion","Moderate scalp/head animation."},{"S03_WindMedium","wind","Medium wind response."},{"S04_WindStrong","wind","Strong wind stress case."},{"S05_ContactHeavy_Sphere","contact","Dense sphere contact."},{"S06_ContactHeavy_Capsule","contact","Capsule collider stress case."},{"S07_EditLocalized","edit","Localized groom edit active-set response."},{"S08_EditBoundary","edit","Boundary/parting edit response."},{"S09_LodFar","lod","Far camera LOD budget case."},{"S10_DenseHero","dense","Dense hero groom stress case."}}};
constexpr const char* space="novelty5_plus_no_novelty_baseline";
constexpr const char* policy="enableNoNoveltyBaseline is mutually exclusive with the five novelty feature flags.";
std::string bits(unsigned mask){std::string s(5,'0');for(unsigned i=0;i<5;++i)if(mask&(1u<<i))s[4-i]='1';return s;}
std::string padded(U n){std::ostringstream s;s<<std::setw(4)<<std::setfill('0')<<n;return s.str();}
std::string pathText(const fs::path& p){return utf8(p.wstring());}
std::string md(const Json& j){if(j.kind==Json::Kind::Null)return "";if(j.kind==Json::Kind::String||j.kind==Json::Kind::Bool||j.kind==Json::Kind::Number)return j.scalar;return dumpJson(j);}
double numeric(const Json& j){if(j.kind!=Json::Kind::Number&&j.kind!=Json::Kind::String)throw std::runtime_error("Invalid numeric report field");double d=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),d,std::chars_format::general);need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size()&&std::isfinite(d),"Invalid numeric report field");return d;}
std::string three(const Json& j){std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(3)<<numeric(j);return s.str();}
Json load(const fs::path& p){return parseJson(readFile(p));}
}
Json generateLegacyMatrix(bool final5,const Json& in){
    need(in.kind==Json::Kind::Object,"Expected matrix options object");
    auto seeds=val(in,"seeds",Json::list(final5?std::vector<Json>{Json::number(0)}:std::vector<Json>{Json::number(0),Json::number(1)}));
    need(seeds.kind==Json::Kind::Array&&!seeds.array.empty()&&seeds.array.size()<=100,"Invalid seed list");
    for(auto& v:seeds.array)(void)seedText(v);
    auto warm=val(in,final5?"warmup":"warmup_frames",Json::number(120)),measurement=val(in,final5?"measurement":"measurement_frames",Json::number(600));
    need(uintVal(warm)<=10000000&&uintVal(measurement)>0&&uintVal(measurement)<=10000000,"Invalid measurement length");
    auto viewer=str(in,"viewer_exe","../../bin/Debug/HairSystem/HairSystem.exe"),experiment=str(in,"experiment","exp_650");
    std::vector<std::array<std::string,3>> scene;for(const auto& s:scenarios)scene.push_back({s[0],s[1],s[2]});
    if(final5&&in.object.count("scenarios")){scene.clear();auto a=val(in,"scenarios");need(a.kind==Json::Kind::Array&&a.array.size()<=1000,"Invalid scenario list");for(const auto& s:a.array){need(s.kind==Json::Kind::String&&!s.scalar.empty(),"Invalid scenario");scene.push_back({s.scalar,"",""});}}
    bool full=val(in,"full",Json::boolean(false)).scalar=="true";
    std::vector<Json> runs;
    auto make=[&](unsigned mask,bool baseline,const std::array<std::string,3>& s,const Json& seed){
        auto method=baseline?"Baseline_CurrentProject":"Combo_"+bits(mask),seedStr=seedText(seed);
        auto id=final5?"final5_"+method+"_"+s[0]+"_seed"+seedStr:"case_"+padded(runs.size()+1);
        auto row=Json::record({{"case_id",Json::string(id)},{"run_name",Json::string(final5?id:id+"_"+method+"_"+s[0]+"_seed"+seedStr)},{"experiment",Json::string(final5?"exp_final5":experiment)},{"method",Json::string(method)},{"variant",Json::string(method)},{"scenario",Json::string(s[0])},{"asset",Json::string(final5?"Sample Hybrid":str(in,"asset","default"))},{"seed",seed},{"warmup_frames",warm},{"measurement_frames",measurement},{"viewer_exe",Json::string(viewer)},{"enableNoNoveltyBaseline",Json::boolean(baseline)}});
        auto& r=row.object;
        if(final5){
            r["telemetry_dir"]=Json::string(str(in,"telemetry_dir","results/exp_final5/telemetry")+"/"+method+"/"+s[0]+"/seed"+seedStr);
            r["phase"]=Json::string("phase1_pre_novelty_final_adjustment");r["novelty_mapping_version"]=Json::string("final5_v1");r["top_level_novelty_mask"]=Json::number(mask);r["top_level_novelty_bits"]=Json::string(bits(mask));
            for(auto k:{"enableCBMA","enablePhysicsIslands","enableRodRepair"})r[k]=Json::boolean(false);
            for(unsigned i=0;i<5;++i)r[finalFlags[i]]=Json::boolean((mask&(1u<<(4-i)))!=0);
            r["settings_hash"]=Json::string(sha256Bytes(dumpJson(row)).substr(0,16));
        }else{
            r["scenario_category"]=Json::string(s[1]);r["scenario_description"]=Json::string(s[2]);r["feature_mask"]=Json::number(mask);r["feature_bits"]=Json::string(bits(mask));
            r["combination_bits_6"]=Json::string(bits(mask)+(baseline?"1":"0"));r["combination_space"]=Json::string(space);r["combination_policy"]=Json::string(policy);
            r["output_subdir"]=r["telemetry_dir"]=Json::string("cases/"+id);r["timeout_seconds"]=val(in,"timeout_seconds",Json::number(180));need(uintVal(r["timeout_seconds"])>0,"Invalid timeout");
            r["runtime_source"]=Json::string("dx11_viewer");
            for(unsigned i=0;i<5;++i)r[oldFlags[i]]=Json::boolean(!baseline&&(mask&(1u<<i)));
            std::map<std::string,Json> stable;for(auto k:{"method","variant","scenario","seed","warmup_frames","measurement_frames","enableNoNoveltyBaseline","enableMicrotype","enableCBMA","enablePhysicsIslands","enableRodRepair","enableGpuResident"})stable[k]=r.at(k);
            r["settings_hash"]=Json::string(sha256Bytes(dumpJson(Json::record(stable))));
        }
        runs.push_back(std::move(row));
    };
    for(unsigned mask=0;mask<32;++mask){if(final5&&!full&&mask!=0&&mask!=31)continue;for(auto& s:scene)for(auto& seed:seeds.array)make(mask,false,s,seed);}
    if(!final5){for(auto& s:scene)make(0,true,s,seeds.array.front());need(runs.size()==650,"Expected 650 cases (two seeds, ten scenarios)");}
    Json suite;
    if(final5){
        std::vector<Json> axes;for(unsigned i=0;i<5;++i)axes.push_back(Json::record({{"index",Json::number(i+1)},{"flag",Json::string(finalFlags[i])},{"slug",Json::string(slugs[i])}}));
        suite=Json::record({{"suite_name",Json::string("exp_final5_runtime_suite")},{"experiment_name",Json::string("exp_final5")},{"phase",Json::string("phase1_pre_novelty_final_adjustment")},{"novelty_mapping_version",Json::string("final5_v1")},{"feature_axes",Json::list(axes)},{"smoke_only",Json::boolean(!full)},{"required_smoke_methods",Json::list({Json::string("Combo_00000"),Json::string("Combo_11111")})},{"runs_jsonl",Json::string(str(in,"out_jsonl","results/exp_final5/experiments_final5.jsonl"))},{"runs",Json::list(runs)}});
    }else{
        std::vector<Json> axes;for(auto k:oldFlags)axes.push_back(Json::string(k));
        suite=Json::record({{"suite_name",Json::string("exp_650_runtime_suite")},{"experiment_name",Json::string("exp_650")},{"combination_space",Json::string(space)},{"combination_policy",Json::string(policy)},{"novelty_axes",Json::list(axes)},{"no_novelty_axis",Json::string("enableNoNoveltyBaseline")},{"baseline_method",Json::string("Baseline_CurrentProject")},{"schema",Json::string(str(in,"schema","../../tools/final_stage/schema.sql"))},{"db",Json::string(str(in,"db","runtime_suite.sqlite"))},{"excel",Json::string(str(in,"excel","runtime_suite.xlsx"))},{"telemetry_dir",Json::string(str(in,"telemetry_dir","."))},{"outputs_dir",Json::string(str(in,"outputs_dir","runtime_suite_outputs"))},{"package_zip",Json::string("runtime_suite_outputs.zip")},{"runs",Json::list(runs)}});
    }return suite;
}
void writeLegacyMatrix(bool final5,const Json& in){
    auto suite=generateLegacyMatrix(final5,in);
    auto base=final5?"results/exp_final5/":"results/exp_650/";
    auto a=fs::absolute(fs::path(wide(str(in,"out_jsonl",std::string(base)+(final5?"experiments_final5.jsonl":"experiments_650.jsonl"))))),b=fs::absolute(fs::path(wide(str(in,"out_suite",std::string(base)+(final5?"runtime_suite_final5.json":"runtime_suite_650.json")))));
    need(a!=b&&!fs::exists(a)&&!fs::exists(b),"Matrix output already exists; preserve prior evidence");
    fs::create_directories(a.parent_path());fs::create_directories(b.parent_path());
    std::string lines;for(auto& r:suite.object.at("runs").array)lines+=dumpJson(r)+"\n";writeNewFile(a,lines);writeNewJson(b,suite);
}
void coreEvaluation(const Json& in){
    auto cli=fs::canonical(fs::path(wide(str(in,"cli")))),input=fs::canonical(fs::path(wide(str(in,"input")))),teacher=fs::canonical(fs::path(wide(str(in,"teacher_dir")))),bundle=fs::canonical(fs::path(wide(str(in,"bundle_dir"))));
    auto out=fs::absolute(fs::path(wide(str(in,"output_dir"))));need(fs::create_directories(out),"Core evaluation output must be new");
    std::vector<std::wstring> extra;bool any=false,all=true;
    for(auto k:{"max_active_clusters","max_active_guides","target_frame_ms"}){bool present=in.object.count(k)!=0;any=any||present;all=all&&present;if(present){auto v=val(in,k);need(numeric(v)>0,"Invalid core budget");extra.push_back(wide(v.scalar));}}
    need(!any||all,"Supply all three budget fields together");
    if(in.object.count("colliders")){extra.push_back(L"--colliders");extra.push_back(fs::canonical(fs::path(wide(str(in,"colliders")))).wstring());}
    auto run=[&](const wchar_t* name,std::vector<std::wstring> args,bool withExtra){if(withExtra)args.insert(args.end(),extra.begin(),extra.end());auto r=runProcess({cli,fs::current_path(),out/(std::wstring(name)+L"_process"),std::move(args),3600000});need(!r.timedOut&&r.exitCode==0,"Core evaluation CLI failed");};
    run(L"compare",{L"hybrid-compare",teacher.wstring(),bundle.wstring(),(out/L"compare").wstring()},true);
    run(L"ablation",{L"hybrid-ablate",teacher.wstring(),bundle.wstring(),(out/L"ablation").wstring()},true);
    run(L"edit",{L"proposal-edit-suite-json",input.wstring(),(out/L"edit_suite").wstring()},false);
    run(L"claim",{L"proposal-claim-json",input.wstring(),teacher.wstring(),bundle.wstring(),(out/L"proposal").wstring()},true);
    auto manifest=Json::record({{"compareSummary",Json::string(pathText(out/L"compare/hybrid_compare_summary.json"))},{"ablationSummary",Json::string(pathText(out/L"ablation/hybrid_ablation_summary.json"))},{"editSuiteSummary",Json::string(pathText(out/L"edit_suite/proposal_edit_suite_summary.json"))},{"claimSummary",Json::string(pathText(out/L"proposal/proposal_claim_skeleton.json"))}});
    auto claim=load(out/L"proposal/proposal_claim_skeleton.json"),compare=load(out/L"compare/hybrid_compare_summary.json"),edit=load(out/L"edit_suite/proposal_edit_suite_summary.json");(void)load(out/L"ablation/hybrid_ablation_summary.json");
    auto result=manifest;result.object["skeletonCoveragePercent"]=val(claim,"skeletonCoveragePercent",Json::number(0));result.object["implementedPillars"]=val(claim,"implementedPillars",Json::number(0));result.object["compareVariantCount"]=Json::number(val(compare,"variants").array.size());result.object["editCaseCount"]=Json::number(val(edit,"cases").array.size());
    std::string report="# HairGPU Core Evaluation Report\n\n## Summary\n\n- Skeleton coverage percent: "+three(result.object.at("skeletonCoveragePercent"))+"\n- Implemented pillars: "+md(result.object.at("implementedPillars"))+"\n- Compare variant count: "+md(result.object.at("compareVariantCount"))+"\n- Edit case count: "+md(result.object.at("editCaseCount"))+"\n";
    if(in.object.count("runtime_suite_summary")){
        auto path=fs::canonical(fs::path(wide(str(in,"runtime_suite_summary"))));manifest.object["runtimeSuiteSummary"]=Json::string(pathText(path));auto j=load(path),summary=val(j,"summary",j),hyp=val(j,"hypothesisChecks",Json::list({})),coverage=val(j,"scenarioCoverage",Json::list({}));
        result.object["runtimeSuite"]=summary;result.object["runtimeHypothesisChecks"]=hyp;result.object["runtimeScenarioCoverage"]=coverage;
        report+="\n## Runtime suite overlay\n\n";
        for(auto kv:std::vector<std::pair<std::string,std::string>>{{"Avg p95 frame ms","avg_p95_frame_ms"},{"Avg 60 FPS ratio","avg_sixty_fps_ratio"},{"Avg edit locality","avg_edit_locality"},{"Avg boundary naturalness","avg_boundary_naturalness"},{"Avg edit-to-run latency ms","avg_edit_to_run_latency_ms"},{"Avg penetration/sec","avg_penetration_per_sec"}})report+="- "+kv.first+": "+three(val(summary,kv.second,Json::number(0)))+"\n";
        report+="- Run count: "+md(val(summary,"run_count",Json::number(0)))+"\n";
        if(!hyp.array.empty()){report+="\n## Runtime hypotheses\n\n| ID | Metric | Passed | Notes |\n|---|---|---|---|\n";for(auto& h:hyp.array)report+="| "+md(val(h,"hypothesis_id"))+" | "+md(val(h,"metric_name"))+" | "+md(val(h,"passed"))+" | "+md(val(h,"notes"))+" |\n";}
        if(!coverage.array.empty()){U missing=0;for(auto& c:coverage.array)if(str(c,"present")!="yes")++missing;report+="\n## Runtime scenario coverage\n\n- Required checks: "+std::to_string(coverage.array.size())+"\n- Missing checks: "+std::to_string(missing)+"\n";}
    }
    report+="\n## Output artifacts\n\n";for(auto& kv:manifest.object)report+="- "+kv.first+": "+md(kv.second)+"\n";
    auto summary=fs::path(wide(str(in,"summary_json","final_project_summary.json"))),markdown=fs::path(wide(str(in,"report_markdown","final_project_report.md")));
    need(summary==summary.filename()&&markdown==markdown.filename()&&summary!=markdown,"Output names must be distinct filenames");
    writeNewJson(out/L"core_eval_manifest.json",manifest);writeNewJson(out/summary,result);writeNewFile(out/markdown,report);
}
void legacyUtilitiesSelfTest(){
    auto a=generateLegacyMatrix(false,Json::record({})),b=generateLegacyMatrix(true,Json::record({})),c=generateLegacyMatrix(true,parseJson(R"({"full":true})"));
    need(a.object.at("runs").array.size()==650&&b.object.at("runs").array.size()==20&&c.object.at("runs").array.size()==320,"Legacy matrix counts");
    auto& ar=a.object.at("runs").array;need(ar[0].object.at("method").scalar=="Combo_00000"&&ar[640].object.at("method").scalar=="Baseline_CurrentProject","Legacy baseline distinction");
    need(ar[0].object.at("settings_hash").scalar.size()==64&&b.object.at("runs").array[0].object.at("settings_hash").scalar.size()==16,"Legacy settings hash width");
}
}
