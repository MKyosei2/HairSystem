#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
namespace experiment {
namespace {
constexpr unsigned measured=600,strands=100000;
const Json nil;
void need(bool ok,const std::string& m){if(!ok)throw std::runtime_error(m);}
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected JSON object");return j;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
std::optional<double> num(const Json& j){if(j.kind==Json::Kind::Bool)return j.scalar=="true"?1.:0.;if(j.kind!=Json::Kind::Number&&j.kind!=Json::Kind::String)return {};auto s=trim(j.scalar);double v=0;auto r=std::from_chars(s.data(),s.data()+s.size(),v);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(v))return {};return v;}
Json real(double d){char b[96];auto r=std::to_chars(b,b+sizeof(b),d);need(r.ec==std::errc{}&&std::isfinite(d),"Metric serialization");return parseJson(std::string_view(b,r.ptr-b));}
std::uint64_t integer(const Json& j){auto n=num(j);need(n&&*n>=0&&*n<=9007199254740991.0&&std::floor(*n)==*n,"Invalid integer telemetry");return static_cast<std::uint64_t>(*n);}
using Rows=std::vector<Json>;
Rows csv(const fs::path& p){
    auto a=parseCsv(readFile(p));need(!a.empty(),"Missing CSV header");std::set<std::string> cols(a[0].begin(),a[0].end());need(cols.size()==a[0].size(),"Duplicate CSV header");
    Rows r;for(std::size_t i=1;i<a.size();++i){need(a[i].size()==a[0].size(),"CSV row width");std::map<std::string,Json> row;for(std::size_t k=0;k<a[0].size();++k)row[a[0][k]]=Json::string(a[i][k]);r.push_back(Json::record(row));}return r;
}
const std::map<unsigned,std::string> zeroCounters={{35,"payload_owner_mismatch"},{36,"payload_version_mismatch"},{37,"duplicate_payload_owner"},{38,"invalid_payload_index"},{47,"ground_truth_violation"},{48,"dispatch_mismatch"},{49,"shared_point_unresolved"},{58,"memory_leak_suspect"},{59,"nan"},{60,"inf"},{62,"descriptor_violation"},{63,"safe_stop"}};
Json audit(const fs::path& dir,const std::string& id,bool proposal){
    auto prefix=dir/wide(id),frames=prefix;frames+=L"_frames.csv";auto jl=prefix;jl+=L"_telemetry.jsonl";if(!fs::is_regular_file(jl)){jl=prefix;jl+=L"_frames.jsonl";}
    auto rows=csv(frames),json=parseJsonLines(readFile(jl));need(rows.size()==measured,"CSV frame count mismatch");need(json.size()==measured,"JSONL frame count mismatch");
    const std::vector<std::string> core={"sourceFrameIndex","totalStrandCount","nanStateCount","infiniteStateCount","fatalFailure"};
    std::uint64_t last=0;
    for(unsigned i=0;i<measured;++i){auto& r=rows[i];auto& j=json[i];need(j.kind==Json::Kind::Object,"JSONL row not object");auto index=integer(get(r,"sourceFrameIndex"));need(i==0||index>last,"Source frames not strictly increasing");last=index;
        need(integer(get(r,"totalStrandCount"))==strands,"Strand count mismatch");
        for(auto k:{"nanStateCount","infiniteStateCount","fatalFailure"})need(integer(get(r,k))==0,"Invalid runtime state");
        for(auto k:{"syntheticMetricCount","sameFrameReadbackCount","fullCpuGroupUploadCount"})if(r.object.count(k)&&(proposal||std::string(k)!="fullCpuGroupUploadCount"))need(integer(get(r,k))==0,"Invalid runtime counter");
        for(auto& k:core)need(integer(get(r,k))==integer(get(j,k)),"CSV/JSONL core parity mismatch: "+k);
    }
    std::string timing;std::vector<double> values;
    for(auto k:{"frameIntervalMilliseconds","renderFrameMilliseconds","frameMilliseconds","cpuFrameWorkMilliseconds"}){
        std::vector<double> a;for(auto& r:rows){auto n=num(get(r,k));if(n&&*n>0)a.push_back(*n);}if(a.size()*100>=measured*95){timing=k;values=std::move(a);break;}
    }
    need(!values.empty(),"No timing field with 95% positive coverage");auto stats=summarize(values,16.6667);std::sort(values.begin(),values.end());
    auto result=Json::record({{"status",Json::string("PASS")},{"formalEvidence",Json::boolean(false)},{"evidenceClass",Json::string(proposal?"novelty01_implementation_readiness_smoke":"implementation_readiness_smoke")},{"runName",Json::string(id)},{"csvRows",Json::number(rows.size())},{"jsonlRows",Json::number(json.size())},{"totalStrandCount",Json::number(strands)},{"timingField",Json::string(timing)},{"timingCoverage",real(double(values.size())/measured)},{"meanTimingMilliseconds",real(stats.mean)},{"p95TimingMilliseconds",real(values[static_cast<std::size_t>(std::ceil(values.size()*.95))-1])},{"framesCsv",path(frames)},{"telemetryJsonl",path(jl)},{"limitations",Json::list({Json::string("Implementation readiness only; not formal performance evidence.")})}});
    if(proposal){
        auto nc=prefix;nc+=L"_novelty01.csv";auto nj=prefix;nj+=L"_novelty01.jsonl";auto ns=prefix;ns+=L"_novelty01_summary.json";
        auto a=csv(nc);need(a.size()>=measured,"SG-APT row count too small");need(!parseJsonLines(readFile(nj)).empty(),"Missing SG-APT JSONL");read(ns);
        for(auto k:{"schema_version","frame","source_frame","variant","feature_mask","ground_truth_samples","false_static_samples","false_dynamic_samples"})need(a[0].object.count(k)!=0,"Missing SG-APT column");
        for(unsigned k=0;k<64;++k)need(a[0].object.count("counter_"+std::to_string(k))!=0,"Missing SG-APT counter");
        auto maximum=[&](const std::string& k){std::uint64_t m=0;for(auto& r:a)m=std::max(m,integer(get(r,k)));return m;};
        std::map<std::string,Json> zeros;for(auto& v:zeroCounters){auto m=maximum("counter_"+std::to_string(v.first));need(m==0,"SG-APT invariant failed: "+v.second);zeros[v.second]=Json::number(m);}
        auto active=maximum("counter_13"),allocated=maximum("counter_32"),dirty=maximum("counter_42"),render=maximum("counter_44"),truth=maximum("ground_truth_samples");
        need((active||allocated)&&dirty&&render&&truth,"Required SG-APT mechanism was not observed");
        for(auto kv:std::map<std::string,std::uint64_t>{{"noveltyRows",a.size()},{"payloadActiveMax",active},{"payloadOverflowMax",maximum("counter_14")},{"payloadAllocatedMax",allocated},{"renderDirtyRangesMax",dirty},{"renderRegeneratedVerticesMax",render},{"groundTruthSamplesMax",truth}})result.object[kv.first]=Json::number(kv.second);
        result.object["safeCounterMaximums"]=Json::record(zeros);result.object["noveltyCsv"]=path(nc);result.object["noveltyJsonl"]=path(nj);result.object["noveltySummary"]=path(ns);
    }return result;
}
void noViewer(){
    auto h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);need(h!=INVALID_HANDLE_VALUE,"Process snapshot failed");PROCESSENTRY32W e{};e.dwSize=sizeof(e);bool found=false;
    if(Process32FirstW(h,&e)){do{if(_wcsicmp(e.szExeFile,L"HairSystem.exe")==0)found=true;}while(Process32NextW(h,&e));}else{CloseHandle(h);throw std::runtime_error("Process enumeration failed");}CloseHandle(h);need(!found,"Close existing HairSystem processes");
}
std::string envFlag(const std::string& k){
    if(k=="forceAllDynamic")return "HAIRGPU_FORCEALLDYNAMIC";if(k=="stateStorage")return "HAIRGPU_STATESTORAGE";
    std::string r="HAIRGPU_";char prev=0;for(char c:k){if(c>='A'&&c<='Z'&&((prev>='a'&&prev<='z')||(prev>='0'&&prev<='9')))r+='_';r+=c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;prev=c;}return r;
}
}
int nativeReadiness(const fs::path& repoInput,const fs::path& viewerInput,const fs::path& gitInput,const fs::path& output,const std::string& method,unsigned warmup,unsigned timeout){
    need((method=="B0"||method=="P")&&warmup==120&&timeout>=1&&timeout<=3600,"Readiness requires B0/P, 120 warmup and 600 measured frames");bool proposal=method=="P";
    auto repo=fs::canonical(repoInput),viewer=fs::canonical(viewerInput),git=fs::canonical(gitInput),out=fs::absolute(output);need(!fs::exists(out),"Readiness output exists");
    noViewer();fs::create_directories(out);auto logs=out/L"process_logs";fs::create_directory(logs);
    auto execute=[&](const fs::path& exe,const fs::path& cwd,const std::wstring& label,std::vector<std::wstring> args,unsigned ms){auto d=logs/label;auto r=runProcess({exe,cwd,d,std::move(args),ms});need(!r.timedOut&&r.exitCode==0,"Readiness subprocess failed: "+utf8(label));return trim(readFile(d/L"stdout.log"));};
    auto g=[&](const std::wstring& label,std::vector<std::wstring> a){return execute(git,repo,label,std::move(a),30000);};
    auto branch=g(L"branch",{L"branch",L"--show-current"}),commit=g(L"head",{L"rev-parse",L"HEAD"});need(commit.size()==40&&commit.find_first_not_of("0123456789abcdef")==std::string::npos,"Invalid HEAD");
    need(branch=="main"||branch=="cpp-experiment-migration"||(proposal&&(branch=="Novelty01"||branch.rfind("integration/novelty01-safe-",0)==0)),"Readiness branch not permitted");
    need(g(L"clean",{L"status",L"--porcelain",L"--untracked-files=no"}).empty(),"Dirty tracked worktree");
    if(proposal)g(L"baseline",{L"merge-base",L"--is-ancestor",L"4f4c6210d7be40a0b5d522789d2684ade86d3de9",L"HEAD"});
    auto viewerHash=sha256File(viewer);auto asset=out/L"canonical_source";fs::create_directory(asset);
    execute(viewer,viewer.parent_path(),L"export",{L"--export-frozen-source",asset.wstring()},900000);
    execute(viewer,viewer.parent_path(),L"validate",{L"--validate-frozen-source",asset.wstring()},300000);
    auto settings=read(asset/L"generator_settings.json");
    for(auto kv:std::map<std::string,unsigned>{{"guideStrandCount",4000},{"followersPerGuide",24},{"displayStrandCount",100000},{"particlesPerStrand",128},{"solverIterations",6},{"groupsPerBlock",32}})need(integer(get(settings,kv.first))==kv.second,"Asset generation mismatch: "+kv.first);
    auto manifest=Json::record({{"assetName",Json::string("Novelty01 canonical 100k readiness asset")},{"manifestVersion",Json::string("novelty01-100k-v1.6")},{"freezeStatus",Json::string("FROZEN")},{"formalEvidence",Json::boolean(false)},{"generationMode",Json::string("viewer-canonical-export")},{"generatorSettingsSchemaVersion",Json::string("novelty01-generator-settings-v1")},{"generation",parseJson(R"({"displayStrandCount":100000,"primaryGuideStrandCount":4000,"followersPerGuide":24,"particlesPerGuide":128,"solverIterations":6,"groupsPerBlock":32})")},{"sourceCommitSha",Json::string(commit)},{"assetSourceCommitSha",Json::string(commit)},{"sourceBranch",Json::string(branch)},{"minimumCompatibleRuntimeVersion",Json::number(5)},{"assetFormatVersion",Json::number(1)},{"topologyFormatVersion",Json::number(1)},{"assetInternalValidation",Json::string("PASS")},{"topologyInternalValidation",Json::string("PASS")},{"roundTripValidation",Json::string("PASS")}});
    std::map<std::string,fs::path> members={{"sourceAsset",asset/L"novelty01_100k.hairbin"},{"generatedTopology",asset/L"novelty01_100k_topology.bin"},{"generatorSettings",asset/L"generator_settings.json"}};
    for(auto& kv:members){need(fs::is_regular_file(kv.second)&&fs::file_size(kv.second)>0,"Missing asset member");manifest.object[kv.first+"Path"]=path(kv.second);manifest.object[kv.first+"Sha256"]=Json::string(sha256File(kv.second));}manifest.object["sourceAssetSizeBytes"]=Json::number(fs::file_size(members.at("sourceAsset")));
    auto manifestPath=out/L"frozen_asset_manifest.json";writeNewJson(manifestPath,manifest);
    auto data=out/L"data";fs::create_directory(data);auto id=proposal?"novelty01_readiness":"b0_readiness";auto file=[&](const wchar_t* suffix){return data/(wide(id)+suffix);};
    auto timeline=repo/L"benchmarks/novelty01/scenarios/S01_idle.json";auto flags=methodSettings(method);auto config=read(repo/L"docs/sample_assets/final_runtime_suite_template.json").object.at("run_defaults");
    auto& c=config.object;c["case_id"]=c["run_name"]=Json::string(id);c["method"]=c["variant"]=Json::string(method);c["scenario"]=Json::string("S01_Idle");c["scenario_timeline"]=path(timeline);c["asset_manifest"]=path(manifestPath);c["shader_root"]=path(repo/L"apps/dx11_viewer/shaders");c["seed"]=Json::number(1103);c["repetition_index"]=Json::number(0);c["warmup_frames"]=Json::number(warmup);c["measurement_frames"]=Json::number(measured);c["measurement_mode"]=Json::string(proposal?"quality":"performance");c["method_settings"]=flags;c["formalEvidence"]=Json::boolean(false);
    for(auto k:{"hardware_profile_strict","strict_visual_validation"})c[k]=Json::boolean(false);c["required_telemetry_fields"]=c["required_availability"]=Json::list({});c["minimum_process_memory_sample_coverage"]=Json::number(0);c["assertions"]=parseJson(R"({"min_applied_events":0,"min_collision_candidates":0,"min_wake_requests":0,"min_repairs":0,"min_state_transitions":0})");
    c["evaluation_phase"]=Json::string(proposal?"novelty01_readiness_smoke":"readiness_smoke");c["settings_hash"]=Json::string(sha256Bytes(dumpJson(config)));
    if(proposal){c["novelty01_variant"]=Json::string("P");c["novelty01_design_scenario"]=Json::string("S01");}
    auto casePath=file(L"_case.json");writeNewJson(casePath,config);
    ProcessSpec spec{viewer,viewer.parent_path(),logs/L"capture",{L"--formal-run",L"--no-local-capture"},timeout*1000u};spec.isolateHairGpuEnvironment=true;
    auto set=[&](std::string k,std::string v){spec.environment[wide("HAIRGPU_"+k)]=wide(v);};
    for(auto k:{"EXPERIMENT_MODE","AUTO_EXIT_AFTER_CAPTURE","STRICT_VALIDATION","REAL_MEASUREMENT","AUTO_TELEMETRY","ASSET_FROZEN"})set(k,"1");
    for(auto kv:std::map<std::string,std::string>{{"CASE_ID","case_id"},{"EXPERIMENT_CASE_ID","case_id"},{"RUN_NAME","run_name"},{"METHOD","method"},{"VARIANT","variant"},{"SCENARIO","scenario"},{"SEED","seed"},{"REPEAT_INDEX","repetition_index"},{"MEASUREMENT_MODE","measurement_mode"},{"WIDTH","width"},{"HEIGHT","height"},{"RENDER_WIDTH","width"},{"RENDER_HEIGHT","height"},{"FIXED_TIMESTEP","fixed_timestep"},{"FIXED_TIMESTEP_SECONDS","fixed_timestep_seconds"},{"VSYNC","vsync"},{"PRESENT_SYNC_INTERVAL","present_sync_interval"},{"WARMUP_FRAMES","warmup_frames"},{"MEASUREMENT_FRAMES","measurement_frames"},{"GUIDE_STRAND_COUNT","guide_strand_count"},{"GUIDE_COUNT","guide_strand_count"},{"FOLLOWERS_PER_GUIDE","followers_per_guide"},{"DISPLAY_STRAND_COUNT","display_strand_count"},{"PARTICLES_PER_GUIDE","particles_per_guide"},{"SOLVER_ITERATIONS","solver_iterations"},{"GPU_TIMESTAMP_DELAY_FRAMES","gpu_timestamp_delay_frames"},{"BUILD_CONFIGURATION","build_configuration"},{"PLATFORM","platform"},{"SETTINGS_HASH","settings_hash"}}){auto& v=c.at(kv.second);set(kv.first,v.kind==Json::Kind::Bool?(v.scalar=="true"?"1":"0"):v.scalar);}
    for(auto kv:std::map<std::string,fs::path>{{"CASE_JSON",casePath},{"OUTPUT_DIR",data},{"TELEMETRY_DIR",data},{"N01_TELEMETRY_DIR",data},{"TELEMETRY_CSV",file(L"_frames.csv")},{"TELEMETRY_JSONL",file(L"_telemetry.jsonl")},{"SETTINGS_JSON",file(L"_settings.json")},{"SUMMARY_JSON",file(L"_summary.json")},{"VISUAL_CAPTURE_BMP",file(L"_visual.bmp")},{"SCENARIO_TIMELINE",timeline},{"ASSET_MANIFEST",manifestPath},{"FORMAL_ASSET_PATH",members.at("sourceAsset")}})set(kv.first,utf8(kv.second.wstring()));
    for(auto kv:std::map<std::string,std::string>{{"TELEMETRY_RUN_NAME",id},{"COMMIT_SHA",commit},{"EXECUTABLE_SHA256",viewerHash},{"ASSET_SHA256",str(manifest,"sourceAssetSha256")},{"FORMAL_ASSET_SHA256",str(manifest,"sourceAssetSha256")},{"FORMAL_TOPOLOGY_SHA256",str(manifest,"generatedTopologySha256")},{"GENERATOR_SETTINGS_SHA256",str(manifest,"generatorSettingsSha256")},{"SCENARIO_TIMELINE_SHA256",sha256File(timeline)},{"ASSET_MANIFEST_SHA256",sha256File(manifestPath)},{"SHADER_BUNDLE_SHA256",shaderTreeSha256(repo)},{"REQUESTED_METHOD_SETTINGS_SHA256",sha256Bytes(dumpJson(flags))},{"APPLIED_METHOD_SETTINGS_SHA256",sha256Bytes(dumpJson(flags))}})set(kv.first,kv.second);
    for(auto& kv:checkedAssetBinding(manifest,members.at("sourceAsset"),members.at("generatedTopology"),members.at("generatorSettings")))spec.environment[kv.first]=kv.second;
    for(auto& kv:flags.object)spec.environment[wide(envFlag(kv.first))]=wide(kv.second.kind==Json::Kind::Bool?(kv.second.scalar=="true"?"1":"0"):kv.second.scalar);
    if(proposal)for(auto kv:std::map<std::string,std::string>{{"VARIANT","P"},{"DESIGN_SCENARIO","S01"},{"GROUND_TRUTH","1"},{"GROUND_TRUTH_INTERVAL","1"},{"FORMAL_TELEMETRY","1"},{"PAYLOAD_PERCENT","50"},{"RENDER_DIRTY_CACHE","1"}})set("N01_"+kv.first,kv.second);
    std::map<std::string,Json> env;for(auto& kv:spec.environment)env[utf8(kv.first)]=Json::string(utf8(kv.second));writeNewJson(out/L"runtime_environment.json",Json::record(env));
    noViewer();auto r=runProcess(spec);need(!r.timedOut&&(r.exitCode==0||r.exitCode==1),"Viewer readiness process failed");
    need(sha256File(viewer)==viewerHash&&g(L"head_after",{L"rev-parse",L"HEAD"})==commit&&g(L"clean_after",{L"status",L"--porcelain",L"--untracked-files=no"}).empty(),"Source or Viewer changed");
    for(auto& kv:members)need(sha256File(kv.second)==str(manifest,kv.first+"Sha256"),"Asset member changed");
    auto result=audit(data,id,proposal);result.object["viewerExitCode"]=Json::number(r.exitCode);result.object["branch"]=Json::string(branch);result.object["commit"]=Json::string(commit);result.object["method"]=Json::string(method);result.object["scenario"]=Json::string("S01_Idle");result.object["assetDirectory"]=path(asset);result.object["assetSha256"]=get(manifest,"sourceAssetSha256");result.object["output"]=path(out);
    writeNewJson(out/(proposal?L"NOVELTY01_READINESS_RESULT.json":L"READINESS_SMOKE_RESULT.json"),result);std::cout<<dumpJson(result)<<"\n";return 0;
}
void readinessSelfTest(){
    auto root=fs::temp_directory_path()/(L"HairReadinessTest_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Readiness fixture directory");
    try{
        auto fixture=[&](std::string id,unsigned count,bool fatal){std::string csv="sourceFrameIndex,totalStrandCount,nanStateCount,infiniteStateCount,fatalFailure,syntheticMetricCount,sameFrameReadbackCount,frameIntervalMilliseconds\n",jl;for(unsigned i=0;i<count;++i){auto f=fatal&&i==17?1:0;csv+=std::to_string(i)+",100000,0,0,"+std::to_string(f)+",0,0,16\n";jl+=dumpJson(Json::record({{"sourceFrameIndex",Json::number(i)},{"totalStrandCount",Json::number(100000)},{"nanStateCount",Json::number(0)},{"infiniteStateCount",Json::number(0)},{"fatalFailure",Json::number(f)}}))+"\n";}writeNewFile(root/(wide(id)+L"_frames.csv"),csv);writeNewFile(root/(wide(id)+L"_telemetry.jsonl"),jl);};
        fixture("valid",600,false);auto j=audit(root,"valid",false);need(str(j,"status")=="PASS"&&str(j,"formalEvidence")=="false"&&str(j,"timingField")=="frameIntervalMilliseconds","Readiness fixture");
        for(auto id:{"short","fatal"}){fixture(id,std::string(id)=="short"?599:600,std::string(id)=="fatal");bool rejected=false;try{audit(root,id,false);}catch(...){rejected=true;}need(rejected,"Invalid readiness fixture accepted");}
        need(zeroCounters.size()==12&&zeroCounters.count(37)==1,"Counter 37 gate");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
