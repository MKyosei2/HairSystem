#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <set>
#include <iomanip>
#include <sstream>
#include <tuple>
#include <cmath>
#include <iostream>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
void need(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
const Json& field(const Json& j,const std::string& k){need(j.kind==Json::Kind::Object&&j.object.count(k)==1,"Missing runtime field: "+k);return j.object.at(k);}
std::string scalar(const Json& j){need(j.kind==Json::Kind::String||j.kind==Json::Kind::Number||j.kind==Json::Kind::Bool,"Invalid runtime scalar");return j.scalar;}
std::string envValue(const Json& j){return j.kind==Json::Kind::Bool?(j.scalar=="true"?"1":"0"):scalar(j);}
void eq(const Json& j,const char* k,const Json& v){if(dumpJson(field(j,k))!=dumpJson(v))throw std::runtime_error(std::string("Runtime mismatch: ")+k);}
Json load(const fs::path& p){return parseJson(readFile(p));}
void requireRunningFormalImage(const fs::path& repo,const Json& identity){
    std::wstring module(32768,L'\0');
    const DWORD n=GetModuleFileNameW(nullptr,module.data(),static_cast<DWORD>(module.size()));
    need(n!=0&&n<module.size(),"Cannot identify running native experiment image");
    module.resize(n);
    const auto expected=repo/L"bin/Release/HairSystem/HairSystem.exe";
    need(fs::equivalent(fs::path(module),expected),"Running native experiment is not the deployed HairSystem image");
    eq(identity,"executableTopology",Json::string("single-image-v1"));
    eq(identity,"nativeFormalToolSha256",field(identity,"viewerSha256"));
    eq(identity,"viewerSha256",Json::string(sha256File(expected)));
}
std::string strip(std::string s){while(!s.empty()&&(s.back()=='\r'||s.back()=='\n'))s.pop_back();return s;}
std::string pathText(const fs::path& p){return utf8(p.wstring());}
Json pathJson(const fs::path& p){return Json::string(pathText(p));}
unsigned uintValue(const Json& j){auto s=scalar(j);unsigned n=0;auto r=std::from_chars(s.data(),s.data()+s.size(),n);need(r.ec==std::errc{}&&r.ptr==s.data()+s.size(),"Invalid runtime integer");return n;}
std::string flagEnvironment(const std::string& key){
    std::string out="HAIRGPU_";char prev=0;
    for(char c:key){if(c>='A'&&c<='Z'&&((prev>='a'&&prev<='z')||(prev>='0'&&prev<='9')))out+='_';out+=c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;prev=c;}return out;
}
void verifyMember(const fs::path& root,const Json& manifest,const char* pathKey,const char* hashKey,const char* expected){
    eq(manifest,pathKey,Json::string(expected));const auto p=root/fs::path(expected);
    need(fs::is_regular_file(p)&&!fs::is_symlink(p)&&sha256File(p)==scalar(field(manifest,hashKey)),"Frozen member mismatch");
}
void verifyGit(const fs::path& repo,const fs::path& dir,const fs::path& git,const std::string& sha,const std::string& branch="cpp-experiment-migration"){
    auto run=[&](const wchar_t* name,std::vector<std::wstring> args){auto p=dir/name;auto r=runProcess({git,repo,p,std::move(args),30000});need(!r.timedOut&&r.exitCode==0,"Git check failed");return strip(readFile(p/L"stdout.log"));};
    need(run(L"branch",{L"branch",L"--show-current"})==branch,"Experiment branch changed");
    need(run(L"head",{L"rev-parse",L"HEAD"})==sha,"Session commit changed");
    need(run(L"status",{L"status",L"--porcelain=v1",L"--untracked-files=all"}).empty(),"Dirty worktree");
}
}
Json methodSettings(const std::string& method){
    need(method=="B0"||method=="P","Only B0/P supported");
    std::map<std::string,Json> flags;
    for(auto k:{"enableNoNoveltyBaseline","enableBudgetedPhysics","enableCertificateRender","enablePerStrandEdit","enableCBMA","enablePhysicsIslands","enableRodRepair","enableExternalStateArray","enableStrandSleep","enableBlockSleep"})flags[k]=Json::boolean(false);
    for(auto k:{"enableMicrotype","enableGpuResident","enableSegmentGroupSleep","enableSegmentGroupIntegratedState","enableSharedPointOwnership","enableDirectionalResponsibility","enableStaticCertificate","enablePredictiveWake","enableVelocityRecovery","enableRepair","enableGpuCompaction","enableActiveSet","enableSleepHysteresis","enableStaticCache"})flags[k]=Json::boolean(method=="P");
    flags["enableNoNoveltyBaseline"]=Json::boolean(method=="B0");
    if(method=="B0")flags["forceAllDynamic"]=Json::boolean(true);
    flags["stateStorage"]=Json::string("IntegratedRecord");return Json::record(std::move(flags));
}
namespace {
Json captureNativeCase(const fs::path& repo,const fs::path& session,const fs::path& git,const fs::path& nvidia,const Json& run,const fs::path& base,bool formal,const std::string& revision){
    auto preparation=load(session/(formal?L"formal_session.json":L"preparation_result.json"));
    auto identity=load(session/(formal?L"formal_session.json":L"session.json"));
    auto sha=scalar(field(identity,formal?"formalCommit":"commit"));
    auto viewer=repo/L"bin/Release/HairSystem/HairSystem.exe";
    auto asset=session/(formal?L"asset":L"development_asset");
    auto manifestPath=asset/(formal?L"frozen_asset_manifest.json":L"development_asset_manifest.json");
    auto manifest=load(manifestPath);
    const auto branch=formal?"main":"cpp-experiment-migration";
    const bool localResearch=formal&&identity.object.count("artifactMode")&&scalar(field(identity,"artifactMode"))=="LocalResearch";
    if(formal){
        eq(identity,"branch",Json::string("main"));
        eq(identity,"executableTopology",Json::string("single-image-v1"));
        eq(identity,"nativeFormalToolSha256",field(identity,"viewerSha256"));
        eq(manifest,"freezeStatus",Json::string("FROZEN"));
        eq(manifest,"sourceCommitSha",Json::string(sha));
        eq(identity,"viewerSigningRequired",Json::boolean(!localResearch));
        eq(identity,"viewerSignatureStatus",Json::string(localResearch?"NotSigned":"Valid"));
        if(localResearch){
            eq(identity,"viewerSignatureThumbprint",Json::string(""));
            eq(identity,"viewerExecutionPolicyProbe",Json::string("PASS"));
        }
        need(revision=="70.29"||revision=="70.30"||revision=="70.31"||revision=="70.32","Unsupported formal revision");
        verifyFormalAsset(asset);
    }else{
        eq(preparation,"status",Json::string("DEVELOPMENT_ASSET_READY"));eq(preparation,"formalEvidence",Json::boolean(false));
        eq(identity,"formalEvidence",Json::boolean(false));eq(identity,"status",Json::string("DEVELOPMENT_SESSION_CREATED"));
        eq(identity,"commit",field(preparation,"commit"));eq(identity,"sessionId",field(preparation,"sessionId"));
        eq(manifest,"freezeStatus",Json::string("DEVELOPMENT_FROZEN"));eq(manifest,"formalEvidence",Json::boolean(false));eq(manifest,"sourceCommitSha",Json::string(sha));
    }
    auto templatePath=repo/L"docs"/L"sample_assets"/L"final_runtime_suite_template.json";
    auto paramsPath=repo/L"docs"/L"sample_assets"/L"novelty01_frozen_parameters.json";
    auto hardwarePath=repo/L"benchmarks"/L"novelty01"/L"hardware_profiles.json";

    const auto shaderHash=shaderTreeSha256(repo),contractHash=sha256File(repo/L"docs/experiments/NOVELTY01_FORMAL_CONTRACT_7032.json"),templateHash=sha256File(templatePath),parametersHash=sha256File(paramsPath),hardwareHash=sha256File(hardwarePath);
    const auto verify=[&](){
        eq(preparation,"viewerSha256",Json::string(sha256File(viewer)));
        if(formal){
            auto sign=session/L"integrity/formal_signing.json";
            eq(preparation,"signingEvidenceSha256",Json::string(sha256File(sign)));
            auto signedRecord=load(sign);eq(signedRecord,"status",Json::string("PASS"));eq(signedRecord,"signatureStatus",Json::string(localResearch?"NotSigned":"Valid"));
            if(localResearch){
                eq(signedRecord,"artifactMode",Json::string("LocalResearch"));
                eq(signedRecord,"signerThumbprint",Json::string(""));
                eq(signedRecord,"hashRecordedAfterSigning",Json::boolean(false));
                eq(signedRecord,"hashRecordedAfterExecutionProbe",Json::boolean(true));
                eq(signedRecord,"nativeSelfTest",Json::string("PASS"));
                eq(signedRecord,"shaderSelfTest",Json::string("PASS"));
                eq(signedRecord,"applicationControlExecutionProbe",Json::string("PASS"));
                eq(preparation,"nativeFormalToolSha256",Json::string(sha256File(repo/L"bin/Release/HairSystem/HairSystem.exe")));
            }
            eq(signedRecord,"executableTopology",Json::string("single-image-v1"));
            eq(signedRecord,"nativeFormalToolSha256",field(preparation,"viewerSha256"));
            eq(signedRecord,"viewerSha256",field(preparation,"viewerSha256"));
        }else{
            eq(preparation,"viewerSignatureEvidenceSha256",Json::string(sha256File(session/L"viewer_signature.json")));
            auto signedRecord=load(session/L"viewer_signature.json");
            eq(signedRecord,"signatureStatus",Json::string("Valid"));eq(signedRecord,"viewerSha256",field(preparation,"viewerSha256"));eq(signedRecord,"thumbprint",field(preparation,"viewerSignatureThumbprint"));
            eq(preparation,"shaderBundleSha256",Json::string(shaderHash));eq(preparation,"contractSha256",Json::string(contractHash));eq(preparation,"templateSha256",Json::string(templateHash));eq(preparation,"frozenParametersSha256",Json::string(parametersHash));eq(preparation,"hardwareProfilesSha256",Json::string(hardwareHash));
        }
        if(!localResearch){
            auto verified=verifyViewerSignature(viewer,scalar(field(preparation,"viewerSignatureThumbprint")));
            eq(verified,"viewerSha256",field(preparation,"viewerSha256"));
        }
        eq(preparation,"assetManifestSha256",Json::string(sha256File(manifestPath)));
        need(shaderTreeSha256(repo)==shaderHash&&sha256File(templatePath)==templateHash&&sha256File(paramsPath)==parametersHash&&sha256File(hardwarePath)==hardwareHash,"Source inputs changed");
        verifyMember(asset,manifest,"sourceAssetPath","sourceAssetSha256","asset/novelty01_100k.hairbin");
        verifyMember(asset,manifest,"generatedTopologyPath","generatedTopologySha256","topology/novelty01_100k_topology.bin");
        verifyMember(asset,manifest,"generatorSettingsPath","generatorSettingsSha256","settings/generator_settings.json");
    };
    verify();
    auto id=scalar(field(run,"caseId")),method=scalar(field(run,"variant")),scenario=scalar(field(run,"scenario")),profile=scalar(field(run,"profile"));
    auto runKey=scalar(field(run,"runKey"));
    need(fs::create_directories(base),"Case output already exists");
    auto result=Json::record({{"schema",Json::string(formal?"hairsystem-native-formal-case-v1":"hairsystem-cpp-development-case-result-v1")},{"formalEvidence",Json::boolean(false)},{"runKey",Json::string(runKey)},{"status",Json::string("RUNNING")}});
    writeNewJson(base/L"run_started.json",result);
    try{
        auto before=base/L"git_before";fs::create_directory(before);verifyGit(repo,before,git,sha,branch);
        auto timeline=seededTimeline(repo,scenario,uintValue(field(run,"seed")),uintValue(field(run,"warmupFrames")),uintValue(field(run,"measurementFrames")));
        auto timelinePath=base/L"seeded_timeline.json";writeNewFile(timelinePath,dumpJson(timeline)+"\n");
        auto config=field(load(templatePath),"run_defaults");
        auto& c=config.object;
        c["formalEvidence"]=Json::boolean(false);c["case_id"]=Json::string(id);c["run_name"]=Json::string(id);
        c["method"]=Json::string(method);c["variant"]=Json::string(method);c["novelty01_variant"]=Json::string(method);
        c["scenario"]=field(run,"runtimeScenario");c["novelty01_design_scenario"]=Json::string(scenario);
        c["seed"]=field(run,"seed");c["random_seed"]=c["seed"];c["repetition_index"]=field(run,"repetition");
        c["warmup_frames"]=field(run,"warmupFrames");c["measurement_frames"]=field(run,"measurementFrames");c["measurement_mode"]=field(run,"measurementMode");
        c["follower_strand_count"]=Json::number(96000);c["scenario_timeline"]=pathJson(timelinePath);c["timeline_repeat"]=Json::boolean(true);
        c["asset_manifest"]=pathJson(manifestPath);c["shader_root"]=pathJson(repo/L"apps"/L"dx11_viewer"/L"shaders");
        c["allowed_asset_source_branches"]=Json::list({Json::string(branch)});
        if(formal)c["formal_revision"]=Json::string(revision);
        c["real_measurement_required"]=Json::boolean(true);
        c["process_sample_interval_ms"]=Json::number(1000);
        c["scenario_input_sha256"]=Json::string(sha256File(timelinePath));c["physical_scenario_input_sha256"]=field(field(timeline,"seedInput"),"physicalInputSha256");
        c["seed_algorithm"]=field(field(timeline,"seedInput"),"algorithm");
        c["assertions"]=Json::record({{"min_applied_events",Json::number(field(timeline,"events").array.size())}});
        {
            auto tele=field(load(templatePath),"telemetry_contract");
            c["required_telemetry_fields"]=field(tele,"required_fields");
            // All profiles must expose actual frame/GPU timing and settings.
            c["required_availability"]=Json::list({Json::string("FrameInterval"),Json::string("GpuTiming"),Json::string("ObservedSettings"),Json::string("AdapterIdentity"),Json::string("ResultIntegrity")});
            c["minimum_process_memory_sample_coverage"]=parseJson("0.95");
            c["maximum_process_private_memory_mib"]=Json::number(32768);
        }
        c["minimum_visual_non_background_ratio"]=parseJson("0.001");c["minimum_visual_bounding_box_ratio"]=parseJson("0.001");c["minimum_visual_luminance_stddev"]=parseJson("0.0");
        c["visual_validation_policy"]=Json::string("foreground-occupancy-bounds-v3-100k-framing");
        c["hardware_profile_strict"]=Json::boolean(true);
        {
            c["hardware_profile"]=Json::string("measurement_rtx4070ti_super");
            c["hardware_profile_contract"]=field(field(load(hardwarePath),"profiles"),"measurement_rtx4070ti_super");
            auto limits=field(c["hardware_profile_contract"],"executionContract");
            for(auto kv:std::map<std::string,std::string>{{"minimumGpuTimingCoverage","minimum_gpu_timing_coverage"},{"maximumProcessPrivateMemoryMiB","maximum_process_private_memory_mib"},{"targetProcessPrivateMemoryMiB","target_process_private_memory_mib"},{"maximumDxgiLocalUsageMiB","maximum_dxgi_local_usage_mib"},{"minimumProcessMemorySampleCoverage","minimum_process_memory_sample_coverage"}})c[kv.second]=field(limits,kv.first);
        }
        c["method_settings"]=methodSettings(method);
        c["minimum_average_fps"]=parseJson(method=="P"?"60.0":"24.0");c["minimum_target_fps_ratio"]=parseJson("0.95");
        c["maximum_p95_frame_ms"]=parseJson(method=="P"?"16.6667":"41.6667");c["maximum_p99_frame_ms"]=parseJson(method=="P"?"20.0":"50.0");
        c["maximum_single_frame_ms"]=parseJson(method=="P"?"50.0":"100.0");
        c["evaluation_phase"]=Json::string(method=="P"?"proposal":"prenovelty");
        c["minimum_sixty_fps_ratio"]=parseJson("0.95");
        c["maximum_frame_budget_overrun_rate"]=parseJson("0.05");
        c["maximum_frames_over_100ms"]=Json::number(0);
        if(profile=="soak")c["timeout_seconds"]=Json::number(7200);
        auto parameters=field(load(paramsPath),"parameters");
        std::map<std::string,Json> controls;
        for(const auto& kv:parameters.object){
            const auto& item=kv.second;if(!item.object.count("env"))continue;
            auto name=scalar(field(item,"env"));need(name.rfind("HAIRGPU_N01_",0)==0,"Unexpected frozen environment key");
            controls[name]=Json::string(envValue(field(item,"value")));
        }
        for(auto k:{"GPU_ONLY_TIMING","DENSE_PAYLOAD","REBASE_HISTORY","STRICT_CAPACITY","GUIDE_TRAJECTORY","FOLLOWER_TRAJECTORY","RENDER_LOD_STRIDE","RENDER_LOD_CYCLE","RECOVERY_FRAMES","SPARSE_RENDER","DIRECT_FULL_RENDER","ASYNC_COUNTER_FEEDBACK","COMPACT_FOLLOWER_POINTS","SAME_FOLLOWER_REFERENCE","DYNAMIC_FLOOR_PERCENT","APPLIED_INPUT_AUDIT"})controls[std::string("HAIRGPU_N01_")+k]=Json::string("0");
        for(auto kv:std::map<std::string,std::string>{{"VARIANT","P"},{"GROUND_TRUTH",method=="P"&&field(run,"groundTruth").scalar=="true"?"1":"0"},{"GROUND_TRUTH_INTERVAL",profile=="soak"?"300":"1"},{"FORMAL_TELEMETRY","1"},{"PAYLOAD_PERCENT",scenario=="S17"?"5":"50"},{"BLOCK_SIZE","32"},{"DYNAMIC_RATIO_PERCENT","65"},{"FAULT",""},{"DESIGN_SCENARIO",scenario},{"TIMELINE_OWNS_EXTERNAL_INPUTS","1"},{"SEED",scalar(c["seed"])}})controls["HAIRGPU_N01_"+kv.first]=Json::string(kv.second);
        c["n01_runtime_controls"]=Json::record(controls);
        std::map<std::string,Json> runtime;
        for(auto k:{"width","height","fixed_timestep_seconds","warmup_frames","measurement_frames","guide_strand_count","followers_per_guide","display_strand_count","particles_per_guide","solver_iterations"})runtime[k]=field(config,k);
        c["settings_hash"]=Json::string(sha256Bytes(dumpJson(Json::record({{"method",c["method"]},{"method_settings",c["method_settings"]},{"scenario",c["scenario"]},{"seed",c["seed"]},{"repetition_index",c["repetition_index"]},{"timelineSha256",c["scenario_input_sha256"]},{"assetManifestSha256",field(preparation,"assetManifestSha256")},{"runtime",Json::record(runtime)}}))));
        if(run.object.count("practicalCase")){
            need(formal&&scenario=="S11","Practical capture must use the frozen S11 path");
            c["thesis_practical_case"]=field(run,"practicalCase");
            c["settings_hash"]=Json::string(sha256Bytes(scalar(c["settings_hash"])+dumpJson(c["thesis_practical_case"])));
        }
        auto file=[&](const wchar_t* suffix){return base/(wide(id)+suffix);};
        auto casePath=file(L"_case.json"),frames=file(L"_frames.csv"),jsonl=file(L"_telemetry.jsonl");
        writeNewJson(casePath,config);
        ProcessSpec spec{viewer,viewer.parent_path(),base/L"process",{L"--formal-run",L"--no-local-capture"},uintValue(c["timeout_seconds"])*1000u};
        spec.isolateHairGpuEnvironment=true;spec.guardWindow=true;spec.sampleProcess=true;
        spec.sampleIntervalMs=uintValue(c["process_sample_interval_ms"]);
        if(formal){
            if(revision=="70.31"||revision=="70.32"){
                spec.formalWindowRevision=revision;spec.formalWindowEvidence=base/wide(revision=="70.32"?"formal_window_guard_7032.json":"formal_window_guard_7031.json");
            }
        }
        auto set=[&](const std::string& name,const std::string& val){spec.environment[wide(name)]=wide(val);};
        for(const auto& kv:controls)set(kv.first,scalar(kv.second));
        if(run.object.count("practicalCase")){
            const auto& pc=field(run,"practicalCase");
            set("HAIRGPU_THESIS_EDIT_EVAL","1");
            set("HAIRGPU_THESIS_CASE",scalar(field(pc,"id")));
            set("HAIRGPU_THESIS_EDIT_GUIDE_COUNT",scalar(field(pc,"guideCount")));
            set("HAIRGPU_THESIS_EDIT_TIP_MM",scalar(field(pc,"tipOffsetMm")));
            set("HAIRGPU_THESIS_FORCE_FULL_FALLBACK",envValue(field(pc,"forceFallback")));
        }
        for(auto k:{"EXPERIMENT_MODE","AUTO_EXIT_AFTER_CAPTURE","STRICT_VALIDATION","REAL_MEASUREMENT","AUTO_TELEMETRY","ASSET_FROZEN"})set(std::string("HAIRGPU_")+k,"1");
        for(auto kv:std::map<std::string,std::string>{{"CASE_ID","case_id"},{"EXPERIMENT_CASE_ID","case_id"},{"RUN_NAME","run_name"},{"VARIANT","variant"},{"METHOD","method"},{"SCENARIO","scenario"},{"SEED","seed"},{"RANDOM_SEED","seed"},{"REPEAT_INDEX","repetition_index"},{"MEASUREMENT_MODE","measurement_mode"},{"WIDTH","width"},{"HEIGHT","height"},{"RENDER_WIDTH","width"},{"RENDER_HEIGHT","height"},{"FIXED_TIMESTEP","fixed_timestep"},{"FIXED_TIMESTEP_SECONDS","fixed_timestep_seconds"},{"VSYNC","vsync"},{"PRESENT_SYNC_INTERVAL","present_sync_interval"},{"WARMUP_FRAMES","warmup_frames"},{"MEASUREMENT_FRAMES","measurement_frames"},{"GUIDE_STRAND_COUNT","guide_strand_count"},{"GUIDE_COUNT","guide_strand_count"},{"FOLLOWERS_PER_GUIDE","followers_per_guide"},{"DISPLAY_STRAND_COUNT","display_strand_count"},{"PARTICLES_PER_GUIDE","particles_per_guide"},{"SOLVER_ITERATIONS","solver_iterations"},{"GPU_TIMESTAMP_DELAY_FRAMES","gpu_timestamp_delay_frames"},{"BUILD_CONFIGURATION","build_configuration"},{"PLATFORM","platform"},{"HARDWARE_PROFILE","hardware_profile"},{"SETTINGS_HASH","settings_hash"},{"SCENARIO_INPUT_SHA256","scenario_input_sha256"},{"SCENARIO_PHYSICAL_INPUT_SHA256","physical_scenario_input_sha256"}})set("HAIRGPU_"+kv.first,envValue(field(config,kv.second)));
        set("HAIRGPU_EXPLORATORY_WORKLOAD","0");set("HAIRGPU_EXPLORATORY_CHARACTERS","1");set("HAIRGPU_EXPLORATORY_SHAPE","0");
        for(auto kv:std::map<std::string,fs::path>{{"CASE_JSON",casePath},{"OUTPUT_DIR",base},{"TELEMETRY_DIR",base},{"N01_TELEMETRY_DIR",base},{"TELEMETRY_CSV",frames},{"TELEMETRY_JSONL",jsonl},{"SETTINGS_JSON",file(L"_settings.json")},{"SUMMARY_JSON",file(L"_summary.json")},{"VISUAL_CAPTURE_BMP",file(L"_visual.bmp")},{"SCENARIO_TIMELINE",timelinePath},{"ASSET_MANIFEST",manifestPath},{"FROZEN_ASSET_MANIFEST",manifestPath},{"FORMAL_ASSET_PATH",asset/L"asset"/L"novelty01_100k.hairbin"}})set("HAIRGPU_"+kv.first,pathText(kv.second));
        set("HAIRGPU_TELEMETRY_RUN_NAME",id);set("HAIRGPU_COMMIT_SHA",sha);
        if(formal){
            // The process runner deliberately strips inherited HAIRGPU_* keys.
            // Forward only the session identity and explicitly enabled diagnostic path.
            set("HAIRGPU_FORMAL_SESSION_ID",scalar(field(identity,"sessionId")));set("HAIRGPU_FORMAL_COMMIT",sha);
            auto relative=base.lexically_normal().lexically_relative(session.lexically_normal());
            bool counted=!relative.empty()&&!relative.is_absolute()&&*relative.begin()!=L"..";
            if(!counted)set("HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE",pathText(base/L"viewer_checkpoints.log"));
        }
        set("HAIRGPU_EXECUTABLE_SHA256",scalar(field(preparation,"viewerSha256")));set("HAIRGPU_SCENARIO_TIMELINE_SHA256",scalar(c["scenario_input_sha256"]));
        set("HAIRGPU_ASSET_MANIFEST_SHA256",scalar(field(preparation,"assetManifestSha256")));set("HAIRGPU_SHADER_BUNDLE_SHA256",shaderHash);
        set("HAIRGPU_ASSET_SHA256",scalar(field(manifest,"sourceAssetSha256")));
        for(auto& kv:checkedAssetBinding(manifest,asset/L"asset/novelty01_100k.hairbin",asset/L"topology/novelty01_100k_topology.bin",asset/L"settings/generator_settings.json"))spec.environment[kv.first]=kv.second;
        auto methodHash=sha256Bytes(dumpJson(c["method_settings"]));set("HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256",methodHash);set("HAIRGPU_APPLIED_METHOD_SETTINGS_SHA256",methodHash);
        for(const auto& kv:c["method_settings"].object)set(kv.first=="forceAllDynamic"?"HAIRGPU_FORCEALLDYNAMIC":kv.first=="stateStorage"?"HAIRGPU_STATESTORAGE":flagEnvironment(kv.first),envValue(kv.second));
        std::map<std::string,Json> actual;for(const auto& kv:spec.environment)actual[utf8(kv.first)]=Json::string(utf8(kv.second));writeNewJson(base/L"runtime_environment.json",Json::record(std::move(actual)));
        Json hostBefore,hostAfter;
        if(formal)hostBefore=nativeFormalHostSnapshot(repo,nvidia,base/L"host_pre");
        std::cout<<"CASE_START "<<id<<" frames="<<scalar(c["measurement_frames"])<<" timeoutSeconds="<<scalar(c["timeout_seconds"])<<std::endl;
        auto r=runProcess(spec);result.object["nativeExitCode"]=Json::number(r.nativeExitCode);result.object["effectiveExitCode"]=Json::number(r.exitCode);
        need(!r.timedOut&&r.exitCode==0&&r.guardPassed,"Viewer or window guard failed: "+id+" native="+std::to_string(r.nativeExitCode)+" effective="+std::to_string(r.exitCode)+" evidence="+pathText(base/L"process"));
        verify();need(sha256File(timelinePath)==scalar(c["scenario_input_sha256"]),"Timeline changed");
        auto after=base/L"git_after";fs::create_directory(after);verifyGit(repo,after,git,sha,branch);
        if(formal){
            hostAfter=nativeFormalHostSnapshot(repo,nvidia,base/L"host_post");
            for(auto k:{"gpu","gpuDriver","gpuUuid","gpuVramMiB","physicalCpuCores"})eq(hostAfter,k,field(hostBefore,k));
        }
        auto resources=auditProcessSamples(base/L"process"/L"development_process_samples.jsonl",config);
        writeNewJson(base/L"development_hardware_audit.json",resources);
        {
            auto status=scalar(field(resources,"status"));
            need(status=="OBSERVED_WITHIN_LIMITS"||status=="THERMAL_OR_CLOCK_OUTCOME_MISSED","Process resource evidence missing or memory limit exceeded: "+status);
        }
        auto audit=auditDevelopmentTelemetry(frames,jsonl,config);writeNewJson(base/L"development_telemetry_audit.json",audit);
        if(field(audit,"integrityPassed").scalar!="true")throw std::runtime_error("Frame telemetry audit failed: "+scalar(field(audit,"message")));
        auto settings=load(file(L"_settings.json")),summary=load(file(L"_summary.json"));
        need(settings.kind==Json::Kind::Object&&summary.kind==Json::Kind::Object,"Settings/summary missing");
        validateObservedSettings(config,settings,summary,spec.environment);
        if(method=="B0")validateBaselineEvidence(base,settings,summary);
        else {
            auto novelty=validateProposalTelemetry(file(L"_novelty01.csv"));
            if(formal)writeNewJson(base/L"novelty01_telemetry_validation.json",novelty);
            writeNewJson(base/L"development_novelty_audit.json",novelty);
            auto decisionPath=file(L"_novelty01.jsonl");
            if(fs::is_regular_file(decisionPath)){
                auto decision=auditDecisionLog(decisionPath,0,0,false);
                writeNewJson(base/L"development_decision_audit.json",decision);
                result.object["decisionAuditStatus"]=field(decision,"status");
                need(scalar(field(decision,"status"))!="INVALID","Invalid decision evidence");
            }else result.object["decisionAuditStatus"]=Json::string("UNAVAILABLE");
        }
        auto visual=auditVisualBmp(file(L"_visual.bmp"),config);
        writeNewJson(base/L"development_visual_audit.json",visual);
        need(field(visual,"integrityPassed").scalar=="true","Visual capture audit failed");
        if(summary.object.count("visualValidationPassed")){
            auto value=scalar(field(summary,"visualValidationPassed"));
            need(value=="true"||value=="1"||value=="True"||value=="pass"||value=="passed","Viewer visual validation failed");
        }
        if(run.object.count("practicalCase")){
            const auto& pc=field(run,"practicalCase");
            auto edits=parseCsv(readFile(file(L"_thesis_edits.csv")));
            need(edits.size()>1,"No practical edit episodes");
            std::map<std::string,std::size_t> columns;
            for(std::size_t i=0;i<edits.front().size();++i)need(columns.emplace(edits.front()[i],i).second,"Duplicate practical CSV column");
            auto get=[&](const std::vector<std::string>& row,const std::string& key)->const std::string&{
                need(columns.count(key)==1&&row.size()==edits.front().size(),"Missing practical evidence column: "+key);return row.at(columns.at(key));
            };
            auto u=[&](const std::vector<std::string>& row,const std::string& key){return uintValue(Json::string(get(row,key)));};
            std::vector<Json> episodes;std::set<unsigned> seen;
            for(std::size_t i=1;i<edits.size();++i){
                const auto& row=edits[i];auto frame=u(row,"frame");
                if(frame<uintValue(c["warmup_frames"])||frame>=uintValue(c["warmup_frames"])+uintValue(c["measurement_frames"]))continue;
                need(get(row,"case")==scalar(field(pc,"id"))&&get(row,"method_label")==method,"Practical case/method mismatch");
                need(u(row,"requested_guide_count")==uintValue(field(pc,"guideCount"))&&u(row,"touched_guide_count")==uintValue(field(pc,"guideCount"))&&u(row,"changed_point_count")>0,"Practical edit count mismatch");
                need(std::abs(std::stod(get(row,"requested_tip_mm"))-std::stod(scalar(field(pc,"tipOffsetMm"))))<0.0001,"Practical tip offset mismatch");
                need(get(row,"forced_fallback_requested")==envValue(field(pc,"forceFallback")),"Practical fallback request mismatch");
                need(get(row,"first_present_observed")=="1"&&u(row,"first_present_frame")>=frame,"Missing successful present observation");
                auto latency=std::stod(get(row,"edit_to_first_present_ms"));need(std::isfinite(latency)&&latency>=0,"Invalid present latency");
                auto hash=get(row,"physical_edit_hash");need(!hash.empty()&&hash!="0","Missing physical edit hash");
                need(seen.insert(u(row,"episode")).second,"Duplicate practical episode");
                episodes.push_back(Json::record({{"episode",Json::number(u(row,"episode"))},{"frame",Json::number(frame)},{"physicalEditHash",Json::string(hash)}}));
            }
            need(!episodes.empty(),"No measured practical episodes");
            result.object["practicalEditEpisodes"]=Json::list(episodes);
        }
        result.object["hardwareStatus"]=field(resources,"status");
        result.object["performanceGatePassed"]=field(audit,"performanceGatePassed");
        result.object["p95ThresholdPassed"]=field(audit,"p95ThresholdPassed");
        result.object["p95FrameMilliseconds"]=field(audit,"p95FrameMilliseconds");
        result.object["artifactIndex"]=evidenceIndex(base);
        result.object["status"]=Json::string(formal?"NATIVE_FORMAL_CASE_VALID":"CAPTURED_PENDING_FULL_VALIDATION");
        if(formal){
            std::vector<Json> issues;
            for(auto& outcome:field(audit,"performanceOutcomes").array)if(scalar(field(outcome,"passed"))!="true"){
                issues.push_back(Json::record({{"code",Json::string("Q_"+scalar(field(outcome,"metric")))},{"severity",Json::string("quality")},{"expected",field(outcome,"threshold")},{"observed",field(outcome,"observed")}}));
            }
            for(auto kv:std::map<std::string,std::pair<std::string,double>>{{"gpuTemperatureMaxC",{"E_HARDWARE_GPU_TEMPERATURE",88}},{"gpuTemperatureSpreadC",{"E_HARDWARE_GPU_TEMPERATURE_SPREAD",12}},{"gpuClockDropRatio",{"E_HARDWARE_GPU_CLOCK_DROP",0.15}}}){
                auto observed=field(resources,kv.first);need(observed.kind==Json::Kind::Number,"GPU health evidence unavailable");
                if(std::stod(observed.scalar)>kv.second.second)issues.push_back(Json::record({{"code",Json::string(kv.second.first)},{"severity",Json::string("error")},{"expected",parseJson(std::to_string(kv.second.second))},{"observed",observed}}));
            }
            for(const auto& snapshot:{hostBefore,hostAfter})if(std::stod(scalar(field(snapshot,"temperatureC")))>88)issues.push_back(Json::record({{"code",Json::string("E_HARDWARE_GPU_TEMPERATURE_ENDPOINT")},{"severity",Json::string("error")},{"expected",Json::number(88)},{"observed",field(snapshot,"temperatureC")}}));
            auto validation=Json::record({{"valid",Json::boolean(issues.empty()||std::none_of(issues.begin(),issues.end(),[](const Json& j){return j.object.at("severity").scalar=="error";}))},{"qualityGatePassed",Json::boolean(issues.empty())},{"issues",Json::list(issues)},{"aggregate",audit},{"processMemory",resources},{"visualMetrics",visual}});
            if(revision!="70.29")validation=formalOutcomePolicy(validation,revision);
            validation.object["evidenceIntegrityPassed"]=field(validation,"valid");
            validation.object["formalContractValid"]=field(validation,"valid");
            writeNewJson(file(L"_validation.json"),validation);
            eq(validation,"valid",Json::boolean(true));
            auto snapshot=[&](const Json& host){
                return Json::record({{"gpu",Json::record({{"name",field(host,"gpu")},{"driverVersion",field(host,"gpuDriver")},{"memoryTotalMiB",field(host,"gpuVramMiB")},{"uuid",field(host,"gpuUuid")}})},{"power",Json::record({{"activeScheme",Json::string("High performance")}})},{"nativeHostSnapshot",host}});
            };
            writeNewJson(file(L"_environment.json"),Json::record({{"schema",Json::string("hairsystem-native-formal-environment-v1")},{"start",snapshot(hostBefore)},{"end",snapshot(hostAfter)},{"viewerAdapter",field(settings,"observed")},{"processMemory",resources}}));
            std::vector<Json> manifestEntries;
            for(const auto& kv:evidenceIndex(base).object){
                auto entry=kv.second;entry.object["path"]=Json::string(kv.first);manifestEntries.push_back(std::move(entry));
            }
            writeNewJson(file(L"_artifact_manifest.json"),Json::record({{"schema",Json::string("hairsystem-native-formal-artifacts-v1")},{"caseId",Json::string(id)},{"artifacts",Json::list(std::move(manifestEntries))}}));
            result.object["validation"]=validation;
            result.object["scenarioInputSha256"]=c["scenario_input_sha256"];
            result.object["physicalScenarioInputSha256"]=c["physical_scenario_input_sha256"];
            auto rel=fs::absolute(base).lexically_normal().lexically_relative(fs::absolute(session).lexically_normal());
            const bool counted=!rel.empty()&&!rel.is_absolute()&&*rel.begin()!=L"..";
            result.object["formalEvidence"]=Json::boolean(counted);
            result.object["artifactIndex"]=evidenceIndex(base);
        }
    }catch(const std::exception& ex){result.object["status"]=Json::string("FAIL");result.object["formalEvidence"]=Json::boolean(false);result.object["failureReason"]=Json::string(ex.what());try{writeNewJson(base/L"run_result.json",result);}catch(...){}throw;}
    writeNewJson(base/L"run_result.json",result);std::cout<<"CASE_COMPLETE "<<id<<std::endl;return result;
}
std::vector<std::string> splitList(const std::string& raw){
    std::vector<std::string> out;std::set<std::string> seen;std::istringstream stream(raw);std::string part;
    while(std::getline(stream,part,',')){need(!part.empty()&&seen.insert(part).second,"Invalid or duplicate matrix dimension");out.push_back(part);}
    need(!out.empty(),"Empty matrix dimension");return out;
}
std::string caseId(const std::string& profile,const std::string& variant,const std::string& scenario,unsigned seed,unsigned rep){
    std::ostringstream o;o<<"N01_"<<profile<<"_"<<variant<<"_"<<scenario<<"_seed"<<std::setw(3)<<std::setfill('0')<<seed<<"_r"<<std::setw(2)<<rep+1;return o.str();
}
}
void runDevelopmentCase(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& git,bool qualification,unsigned cycles,const std::string& runKey){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);auto plan=experimentRunPlan(repo,qualification,cycles);
    const Json* found=nullptr;for(const auto& r:field(plan,"runs").array)if(scalar(field(r,"runKey"))==runKey){need(!found,"Duplicate run key");found=&r;}
    need(found,"Run key is not in selected matrix");const auto& r=*found;
    auto base=session/L"development_runs"/(qualification?L"qualification":L"formal_design_diagnostic")/wide(scalar(field(r,"stage")))/wide(scalar(field(r,"caseId")));
    (void)captureNativeCase(repo,session,git,{},r,base,false,"70.32");
}
Json nativeFormalMatrixPlan(const fs::path& repo,const std::string& profile,const std::string& scenarios,const std::string& seeds,unsigned repetitions,const std::string& revision){
    struct Profile{unsigned warm,frames;const char* mode;bool truth;};
    const std::map<std::string,Profile> profiles={{"smoke",{120,360,"quality",true}},{"pilot",{300,1800,"quality",true}},{"formal",{600,6000,"quality",true}},{"performance",{600,6000,"performance",false}},{"determinism",{600,6000,"determinism",true}},{"soak",{600,108000,"robustness",true}}};
    need(profiles.count(profile)==1&&repetitions>0&&repetitions<=100,"Invalid formal profile/repetitions");
    need(revision=="70.29"||revision=="70.30"||revision=="70.31"||revision=="70.32","Invalid revision");
    auto contract=load(repo/L"docs/experiments"/wide(revision=="70.29"?"NOVELTY01_FORMAL_CONTRACT.json":"NOVELTY01_FORMAL_CONTRACT_"+revision.substr(0,2)+revision.substr(3)+".json"));
    auto pr=profiles.at(profile);std::vector<Json> ss,sd;
    if(scenarios=="all"){
        for(unsigned i=1;i<=18;++i){
            auto sc="S"+std::string(i<10?"0":"")+std::to_string(i);
            need(field(contract,"scenarios").object.count(sc)==1,"Missing scenario in contract");ss.push_back(Json::string(sc));
        }
    }else for(auto sc:splitList(scenarios)){need(sc.size()==3&&field(contract,"scenarios").object.count(sc)==1,"Unknown scenario");ss.push_back(Json::string(sc));}
    for(auto raw:splitList(seeds)){unsigned seed=0;auto n=std::from_chars(raw.data(),raw.data()+raw.size(),seed);need(n.ec==std::errc{}&&n.ptr==raw.data()+raw.size()&&seed>0,"Invalid seed");sd.push_back(Json::number(seed));}
    for(auto m:{"B0","P"})eq(field(field(contract,"baselines"),m),"method",Json::string(m));
    auto order=legacyMatrixOrder(Json::record({{"variants",Json::list({Json::string("B0"),Json::string("P")})},{"scenarios",Json::list(ss)},{"seeds",Json::list(sd)},{"repetitions",Json::number(repetitions)},{"schedule",Json::string("counterbalanced")}}));
    std::vector<Json> rows;for(auto& line:order.array){
        auto sc=scalar(line.array[1]),method=scalar(line.array[4]);auto seed=uintValue(line.array[2]),rep=uintValue(line.array[3]);
        auto id=caseId(profile,method,sc,seed,rep);auto runtime=field(field(field(contract,"scenarios"),sc),"runtimeScenarioName");
        rows.push_back(Json::record({{"caseId",Json::string(id)},{"runKey",Json::string(id)},{"profile",Json::string(profile)},{"stage",Json::string(profile)},{"runOrder",line.array[0]},{"variant",line.array[4]},{"scenario",line.array[1]},{"runtimeScenario",runtime},{"seed",line.array[2]},{"repetition",line.array[3]},{"warmupFrames",Json::number(pr.warm)},{"measurementFrames",Json::number(pr.frames)},{"measurementMode",Json::string(pr.mode)},{"groundTruth",Json::boolean(pr.truth)}}));
    }
    return Json::record({{"profile",Json::string(profile)},{"scenarios",Json::list(ss)},{"seeds",Json::list(sd)},{"repetitions",Json::number(repetitions)},{"schedule",Json::string("counterbalanced")},{"runs",Json::list(rows)},{"formalEvidence",Json::boolean(false)}});
}
int runNativeFormalMatrix(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& git,const fs::path& nvidia,const fs::path& outInput,const std::string& profile,const std::string& scenarios,const std::string& seeds,unsigned repetitions,const std::string& revision){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput),out=fs::canonical(outInput);
    need(fs::is_directory(out)&&fs::is_empty(out),"Formal output must be a fresh empty directory");
    need(git.is_absolute()&&nvidia.is_absolute()&&fs::is_regular_file(git)&&fs::is_regular_file(nvidia),"Explicit tool paths required");
    auto manifest=load(session/L"formal_session.json");eq(manifest,"measurementEngine",Json::string("native-cpp"));eq(manifest,"branch",Json::string("main"));
    if(revision!="70.29")eq(manifest,"formalRevision",Json::string(revision));
    eq(manifest,"executableTopology",Json::string("single-image-v1"));
    eq(manifest,"nativeFormalToolSha256",field(manifest,"viewerSha256"));
    eq(manifest,"nativeFormalToolSha256",Json::string(sha256File(repo/L"bin/Release/HairSystem/HairSystem.exe")));
    eq(manifest,"viewerSha256",Json::string(sha256File(repo/L"bin/Release/HairSystem/HairSystem.exe")));
    requireRunningFormalImage(repo,manifest);
    auto plan=nativeFormalMatrixPlan(repo,profile,scenarios,seeds,repetitions,revision);
    auto rel=out.lexically_normal().lexically_relative(session.lexically_normal());
    const bool counted=!rel.empty()&&!rel.is_absolute()&&*rel.begin()!=L"..";
    if(counted&&revision!="70.29"){
        std::string all;for(unsigned i=1;i<=18;++i){if(i>1)all+=",";all+="S"+std::string(i<10?"0":"")+std::to_string(i);}
        const std::map<std::string,std::pair<std::string,unsigned>> exact={{"pilot",{"S01,S07,S13,S16,S17",1}},{"formal",{all,1}},{"performance",{all,1}},{"determinism",{"S01",2}},{"soak",{"S01,S13",1}}};
        const auto expanded=scenarios=="all"?all:scenarios;
        need(exact.count(profile)==1&&exact.at(profile).first==expanded&&exact.at(profile).second==repetitions&&seeds=="1","Counted matrix differs from the paired 90-run contract");
    }
    writeNewJson(out/L"native_matrix_plan.json",plan);
    auto preflight=nativePreflight(repo,true,true);writeNewJson(out/L"novelty01_preflight.json",preflight);eq(preflight,"passed",Json::boolean(true));
    std::vector<Json> results,parity,variation,determinism;bool aborted=false;std::string reason;
    std::map<std::tuple<std::string,std::string,std::string>,std::pair<std::string,std::string>> paired;
    std::map<std::pair<std::string,std::string>,std::map<std::string,std::string>> seedHashes;
    std::map<std::tuple<std::string,std::string,std::string>,std::vector<Json>> repeats;
    for(const auto& run:field(plan,"runs").array){
        auto id=scalar(field(run,"caseId")),variant=scalar(field(run,"variant")),sc=scalar(field(run,"scenario")),seed=scalar(field(run,"seed")),rep=scalar(field(run,"repetition"));
        Json row=Json::record({{"caseId",field(run,"caseId")},{"runOrder",field(run,"runOrder")},{"variant",field(run,"variant")},{"scenario",field(run,"scenario")},{"seed",field(run,"seed")},{"repetition",field(run,"repetition")},{"ok",Json::boolean(false)}});
        try{
            auto dir=out/wide(id);auto capture=captureNativeCase(repo,session,git,nvidia,run,dir,true,revision);
            auto summary=load(dir/(wide(id)+L"_summary.json"));auto h=scalar(field(capture,"scenarioInputSha256")),ph=scalar(field(capture,"physicalScenarioInputSha256"));
            row.object["scenarioInputSha256"]=Json::string(h);row.object["physicalScenarioInputSha256"]=Json::string(ph);
            row.object["seedAlgorithm"]=Json::string("sha256-scenario-physical-input-v2");row.object["result"]=field(capture,"validation");
            row.object["nativeCaseResultSha256"]=Json::string(sha256File(dir/L"run_result.json"));
            row.object["independentBaselineEvidence"]=variant=="B0"?Json::record({{"baselineContractComplete",Json::boolean(true)},{"method",Json::string("B0")},{"novelty01TelemetryFiles",Json::number(0)}}):Json{};
            auto key=std::make_tuple(sc,seed,rep);auto prior=paired.find(key);if(prior==paired.end())paired.emplace(key,std::make_pair(h,ph));else if(prior->second!=std::make_pair(h,ph))parity.push_back(Json::record({{"caseId",Json::string(id)},{"issue",Json::string("paired input mismatch")}}));
            seedHashes[{sc,variant}][seed]=ph;
            if(profile=="determinism"){
                Json hashes=Json::record({});for(auto k:{"stateSequenceHash","compactionSequenceHash","finalPositionHash"}){auto v=field(summary,k);need(!v.scalar.empty()&&v.scalar!="0"&&v.kind!=Json::Kind::Null,"Missing deterministic hash");hashes.object[k]=v;}
                repeats[{sc,seed,variant}].push_back(hashes);
            }
            row.object["ok"]=Json::boolean(true);
        }catch(const std::exception& ex){aborted=true;reason=ex.what();row.object["error"]=Json::string(reason);}
        results.push_back(row);if(aborted)break;
    }
    for(const auto& kv:seedHashes){std::set<std::string> hashes;for(const auto& x:kv.second)hashes.insert(x.second);if(hashes.size()!=kv.second.size())variation.push_back(Json::string("different seeds produced identical physical inputs"));}
    for(auto& kv:repeats){for(auto& hash:kv.second)if(dumpJson(hash)!=dumpJson(kv.second.front())){determinism.push_back(Json::record({{"scenario",Json::string(std::get<0>(kv.first))},{"variant",Json::string(std::get<2>(kv.first))},{"issue",Json::string("determinism hash mismatch")}}));break;}}
    bool passed=!aborted&&parity.empty()&&variation.empty()&&results.size()==field(plan,"runs").array.size()&&(revision!="70.29"||determinism.empty());
    auto summary=Json::record({{"schema",Json::string("novelty01-matrix-native-v1")},{"measurementEngine",Json::string("native-cpp")},{"formalRevision",Json::string(revision)},{"profile",Json::string(profile)},{"variants",Json::list({Json::string("B0"),Json::string("P")})},{"scenarios",field(plan,"scenarios")},{"seeds",field(plan,"seeds")},{"repetitions",field(plan,"repetitions")},{"schedule",field(plan,"schedule")},{"runCount",Json::number(results.size())},{"passed",Json::boolean(passed)},{"aborted",Json::boolean(aborted)},{"abortReason",Json::string(reason)},{"dryRun",Json::boolean(false)},{"scenarioInputParityIssues",Json::list(parity)},{"seedVariationIssues",Json::list(variation)},{"determinismIssues",Json::list(revision=="70.29"?determinism:std::vector<Json>{})},{"determinismOutcomeIssues",Json::list(revision=="70.29"?std::vector<Json>{}:determinism)},{"results",Json::list(results)}});
    writeNewJson(out/L"novelty01_matrix_summary.json",summary);std::cout<<dumpJson(summary)<<"\n";return passed?0:2;
}
int runNativePracticalMatrix(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& git,const fs::path& nvidia,const fs::path& outInput,const std::string& profile,const std::string& cases,const std::string& seeds,unsigned repetitions){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput),out=fs::canonical(outInput);
    need(fs::is_directory(out)&&fs::is_empty(out),"Practical output must be fresh and empty");
    auto rel=out.lexically_relative(session);
    need(!rel.empty()&&!rel.is_absolute()&&*rel.begin()==L"..","Practical output must be outside the counted formal session");
    need(profile=="pilot"||profile=="performance","Practical profile must be pilot or performance");
    need(repetitions>=1&&repetitions<=10,"Invalid practical repetition count");
    auto m=load(session/L"formal_session.json"),g=load(session/L"integrity/final_gate.json");
    eq(m,"status",Json::string("FORMAL_COMPLETE_VALID"));eq(m,"executableTopology",Json::string("single-image-v1"));
    requireRunningFormalImage(repo,m);
    eq(g,"executableTopology",Json::string("single-image-v1"));
    eq(g,"status",Json::string("PASS"));eq(g,"formalCommit",field(m,"formalCommit"));eq(g,"sessionId",field(m,"sessionId"));
    for(const auto& stage:{"Pilot","Quality","Performance","Determinism","Soak"})verifyCompletedNativeStage(repo,session,stage);
    auto preflight=nativePreflight(repo,true,true);writeNewJson(out/L"novelty01_preflight.json",preflight);eq(preflight,"passed",Json::boolean(true));
    std::map<std::string,std::string> names={{"T01","T01_local_1.json"},{"T02","T02_local_4.json"},{"T03","T03_local_16.json"},{"T04","T04_local_64.json"},{"T05","T05_local_256.json"},{"T06","T06_local_1000.json"},{"T07","T07_forced_fallback.json"}};
    auto plan=nativeFormalMatrixPlan(repo,profile,"S11",seeds,repetitions,"70.32");
    std::vector<Json> runs,rows;std::map<std::tuple<std::string,std::string,std::string>,std::pair<std::string,std::string>> pairs;
    for(auto& id:splitList(cases)){
        need(names.count(id)==1,"Unknown practical edit case");
        auto pc=load(repo/L"benchmarks/thesis_practical"/wide(names.at(id)));
        eq(pc,"id",Json::string(id));eq(pc,"scenario",Json::string("S11"));
        for(auto run:field(plan,"runs").array){
            auto name=id+"_"+scalar(field(run,"caseId"));run.object["caseId"]=Json::string(name);run.object["runKey"]=Json::string(name);run.object["practicalCase"]=pc;runs.push_back(run);
        }
    }
    writeNewJson(out/L"practical_plan.json",Json::record({{"formalEvidence",Json::boolean(false)},{"runs",Json::list(runs)},{"sessionId",field(m,"sessionId")}}));
    std::string failure;
    for(auto& run:runs){
        auto id=scalar(field(run,"caseId")),method=scalar(field(run,"variant")),tc=scalar(field(field(run,"practicalCase"),"id"));
        Json row=Json::record({{"caseId",field(run,"caseId")},{"variant",field(run,"variant")},{"ok",Json::boolean(false)}});
        try{
            auto capture=captureNativeCase(repo,session,git,nvidia,run,out/wide(id),true,"70.32");
            eq(capture,"formalEvidence",Json::boolean(false));
            auto key=std::make_tuple(tc,scalar(field(run,"seed")),scalar(field(run,"repetition")));
            auto hash=dumpJson(field(capture,"practicalEditEpisodes"));
            auto prior=pairs.find(key);
            if(prior==pairs.end())pairs.emplace(key,std::make_pair(method,hash));
            else{need(prior->second.first!=method&&prior->second.second==hash,"Practical B0/P physical edits differ");pairs.erase(prior);}
            row.object["runResultSha256"]=Json::string(sha256File(out/wide(id)/L"run_result.json"));
            row.object["ok"]=Json::boolean(true);
        }catch(const std::exception& ex){failure=ex.what();row.object["error"]=Json::string(failure);}
        rows.push_back(row);if(!failure.empty())break;
    }
    bool passed=failure.empty()&&pairs.empty()&&rows.size()==runs.size();
    auto summary=Json::record({{"schema",Json::string("hairsystem-practical-matrix-v1")},{"formalEvidence",Json::boolean(false)},{"formalCommit",field(m,"formalCommit")},{"sessionId",field(m,"sessionId")},{"plannedRunCount",Json::number(runs.size())},{"runCount",Json::number(rows.size())},{"passed",Json::boolean(passed)},{"error",Json::string(failure)},{"results",Json::list(rows)}});
    writeNewJson(out/L"practical_matrix_summary.json",summary);std::cout<<dumpJson(summary)<<"\n";return passed?0:2;
}
void verifyNativeFormalCase(const fs::path& directory,const Json& row,const Json& session,bool counted){
    auto p=directory/L"run_result.json";eq(row,"nativeCaseResultSha256",Json::string(sha256File(p)));auto result=load(p);
    eq(result,"status",Json::string("NATIVE_FORMAL_CASE_VALID"));eq(result,"formalEvidence",Json::boolean(counted));
    eq(result,"scenarioInputSha256",field(row,"scenarioInputSha256"));eq(result,"physicalScenarioInputSha256",field(row,"physicalScenarioInputSha256"));
    verifyEvidenceIndex(directory,field(result,"artifactIndex"));eq(field(result,"validation"),"valid",Json::boolean(true));eq(result,"validation",field(row,"result"));
    auto id=scalar(field(row,"caseId"));auto caseJson=load(directory/(wide(id)+L"_case.json"));
    eq(caseJson,"case_id",field(row,"caseId"));eq(caseJson,"method",field(row,"variant"));eq(caseJson,"seed",field(row,"seed"));
    eq(caseJson,"repetition_index",field(row,"repetition"));
    auto timeline=directory/L"seeded_timeline.json";eq(caseJson,"scenario_input_sha256",Json::string(sha256File(timeline)));eq(caseJson,"scenario_input_sha256",field(row,"scenarioInputSha256"));
    auto observed=load(directory/(wide(id)+L"_summary.json"));
    eq(caseJson,"novelty01_design_scenario",field(row,"scenario"));
    auto physical=sha256Bytes(dumpJson(field(load(timeline),"events"))+"\n");
    eq(caseJson,"physical_scenario_input_sha256",Json::string(physical));
    eq(caseJson,"physical_scenario_input_sha256",field(row,"physicalScenarioInputSha256"));
    auto revision=session.object.count("formalRevision")?scalar(field(session,"formalRevision")):"70.29";
    auto guard=load(revision=="70.32"?directory/L"formal_window_guard_7032.json":revision=="70.31"?directory/L"formal_window_guard_7031.json":directory/L"process/development_window_guard.json");
    eq(guard,"status",Json::string("PASS"));eq(guard,"nativeExitCode",Json::number(0));eq(guard,"effectiveExitCode",Json::number(0));eq(guard,"violations",Json::list({}));
    if(scalar(field(row,"variant"))=="B0")validateBaselineEvidence(directory,load(directory/(wide(id)+L"_settings.json")),observed);
    else (void)validateProposalTelemetry(directory/(wide(id)+L"_novelty01.csv"));
    auto audited=auditDevelopmentTelemetry(directory/(wide(id)+L"_frames.csv"),directory/(wide(id)+L"_telemetry.jsonl"),caseJson);eq(audited,"integrityPassed",Json::boolean(true));
    auto settings=load(directory/(wide(id)+L"_settings.json"));eq(settings,"commitSha",field(session,"formalCommit"));eq(settings,"executableSha256",field(session,"viewerSha256"));eq(settings,"assetManifestSha256",field(session,"assetManifestSha256"));
    auto env=load(directory/L"runtime_environment.json");std::map<std::wstring,std::wstring> bindings;
    for(const auto& kv:env.object)bindings.emplace(wide(kv.first),wide(scalar(kv.second)));
    validateObservedSettings(caseJson,settings,observed,bindings);
    auto resources=auditProcessSamples(directory/L"process/development_process_samples.jsonl",caseJson);
    eq(field(result,"validation"),"processMemory",resources);
    auto status=scalar(field(resources,"status"));need(status=="OBSERVED_WITHIN_LIMITS"||status=="THERMAL_OR_CLOCK_OUTCOME_MISSED","Hardware evidence failed on recheck");
    eq(field(result,"validation"),"aggregate",audited);
}
namespace {
void verifyPlannedMatrix(const fs::path& repo,const fs::path& dir,const Json& identity,const Json& plan,bool counted){
    auto summary=load(dir/L"novelty01_matrix_summary.json");
    eq(summary,"passed",Json::boolean(true));eq(summary,"aborted",Json::boolean(false));eq(summary,"dryRun",Json::boolean(false));
    eq(summary,"measurementEngine",Json::string("native-cpp"));eq(summary,"formalRevision",field(identity,"formalRevision"));
    for(auto k:{"profile","scenarios","seeds","repetitions","schedule"})eq(summary,k,field(plan,k));
    eq(load(dir/L"native_matrix_plan.json"),"runs",field(plan,"runs"));
    const auto& planned=field(plan,"runs").array;const auto& observed=field(summary,"results").array;
    eq(summary,"runCount",Json::number(planned.size()));need(observed.size()==planned.size(),"Matrix row count mismatch");
    for(auto k:{"scenarioInputParityIssues","seedVariationIssues","determinismIssues"})eq(summary,k,Json::list({}));
    std::set<fs::path> expectedCases;
    std::map<std::tuple<std::string,std::string,std::string>,std::pair<std::string,std::string>> pairs;
    for(std::size_t i=0;i<planned.size();++i){
        auto& row=observed[i];auto& run=planned[i];eq(row,"ok",Json::boolean(true));
        for(auto k:{"caseId","variant","scenario","seed","repetition","runOrder"})eq(row,k,field(run,k));
        auto name=scalar(field(row,"caseId"));auto caseDir=dir/wide(name);
        need(expectedCases.insert(fs::canonical(caseDir)).second,"Duplicate case path");
        verifyNativeFormalCase(caseDir,row,identity,counted);
        auto cfg=load(caseDir/(wide(name)+L"_case.json"));
        for(auto kv:std::map<std::string,std::string>{{"warmup_frames","warmupFrames"},{"measurement_frames","measurementFrames"},{"measurement_mode","measurementMode"},{"scenario","runtimeScenario"}})eq(cfg,kv.first.c_str(),field(run,kv.second));
        auto canonical=seededTimeline(repo,scalar(field(run,"scenario")),uintValue(field(run,"seed")),uintValue(field(run,"warmupFrames")),uintValue(field(run,"measurementFrames")));
        eq(row,"scenarioInputSha256",Json::string(sha256Bytes(dumpJson(canonical)+"\n")));
        eq(row,"physicalScenarioInputSha256",field(field(canonical,"seedInput"),"physicalInputSha256"));
        auto key=std::make_tuple(scalar(field(row,"scenario")),scalar(field(row,"seed")),scalar(field(row,"repetition")));
        auto hashes=std::make_pair(scalar(field(row,"scenarioInputSha256")),scalar(field(row,"physicalScenarioInputSha256")));
        auto prior=pairs.emplace(key,hashes);need(prior.second||prior.first->second==hashes,"Paired input mismatch");
    }
    for(const auto& e:fs::recursive_directory_iterator(dir))if(e.is_regular_file()&&e.path().filename()==L"run_result.json")need(expectedCases.count(fs::canonical(e.path().parent_path()))==1,"Unexpected matrix case");
}
}
Json verifyCompletedNativeStage(const fs::path& repoInput,const fs::path& sessionInput,const std::string& stage){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);
    auto m=load(session/L"formal_session.json");
    eq(m,"measurementEngine",Json::string("native-cpp"));eq(m,"formalRevision",Json::string("70.32"));eq(m,"branch",Json::string("main"));
    eq(m,"viewerSha256",Json::string(sha256File(repo/L"bin/Release/HairSystem/HairSystem.exe")));
    eq(m,"executableTopology",Json::string("single-image-v1"));
    eq(m,"nativeFormalToolSha256",field(m,"viewerSha256"));
    eq(m,"nativeFormalToolSha256",Json::string(sha256File(repo/L"bin/Release/HairSystem/HairSystem.exe")));
    requireRunningFormalImage(repo,m);
    eq(m,"assetManifestSha256",Json::string(sha256File(session/L"asset/frozen_asset_manifest.json")));
    verifyFormalAsset(session/L"asset");
    struct Expected{const char* folder;const char* profile;const char* scenarios;unsigned repetitions;};
    const std::map<std::string,Expected> expected={{"Pilot",{"pilot","pilot","S01,S07,S13,S16,S17",1}},{"Quality",{"quality","formal","all",1}},{"Performance",{"performance","performance","all",1}},{"Determinism",{"determinism","determinism","S01",2}},{"Soak",{"soak","soak","S01,S13",1}}};
    need(expected.count(stage)==1,"Unknown recoverable formal stage");
    auto x=expected.at(stage);auto dir=session/wide(x.folder)/L"B0_vs_P";
    auto plan=nativeFormalMatrixPlan(repo,x.profile,x.scenarios,"1",x.repetitions,"70.32");
    verifyPlannedMatrix(repo,dir,m,plan,true);
    return Json::record({{"status",Json::string("PASS")},{"stage",Json::string(stage)},{"runCount",Json::number(field(plan,"runs").array.size())},{"summarySha256",Json::string(sha256File(dir/L"novelty01_matrix_summary.json"))}});
}
Json verifyNativeQualification(const fs::path& repo,const fs::path& session,const fs::path& root){
    auto identity=load(session/L"formal_session.json");
    eq(identity,"measurementEngine",Json::string("native-cpp"));eq(identity,"formalRevision",Json::string("70.32"));
    eq(identity,"executableTopology",Json::string("single-image-v1"));eq(identity,"nativeFormalToolSha256",field(identity,"viewerSha256"));
    requireRunningFormalImage(repo,identity);
    auto q=load(root/L"qualification_result.json");eq(q,"status",Json::string("PASS"));eq(q,"formalEvidence",Json::boolean(false));eq(q,"formalCommit",field(identity,"formalCommit"));eq(q,"sessionId",field(identity,"sessionId"));
    struct Expected{std::string dir,profile,scenarios;unsigned reps;};
    std::vector<Expected> expected={{"performance_s01_repeat3","performance","S01",3},{"performance_representative","performance","S01,S07,S13,S16,S17,S18",1},{"determinism_s01_repeat3","determinism","S01",3},{"ground_truth_repair_stress","formal","S13",1},{"soak_full_prequalification","soak","S01,S13",1}};
    auto thermal=load(root/L"thermal_conditioning/thermal_conditioning.json");
    eq(thermal,"formalEvidence",Json::boolean(false));
    auto cycles=field(thermal,"states").array.size();need(cycles>=1&&cycles<=3,"Invalid conditioning cycle count");
    std::vector<double> loaded;
    for(std::size_t i=0;i<cycles;++i){
        auto& state=field(thermal,"states").array[i];eq(state,"cycle",Json::number(i+1));
        if(scalar(field(state,"loaded"))=="true"){
            auto t=std::stod(scalar(field(state,"temperatureC")));need(std::isfinite(t)&&t>=0&&t<=150,"Invalid loaded thermal observation");
            need(scalar(field(state,"pstate"))!="P8"&&std::stod(scalar(field(state,"graphicsClockMHz")))>=1000&&std::stod(scalar(field(state,"utilizationPercent")))>=20,"Invalid loaded-state admission");
            loaded.push_back(t);
        }
    }
    bool plateau=loaded.size()>=2&&std::abs(loaded.back()-loaded[loaded.size()-2])<=3.0;
    eq(thermal,"status",Json::string(plateau?"PASS_LOADED_PLATEAU":loaded.empty()?"DIAGNOSTIC_ONLY_NOT_LOADED":"DIAGNOSTIC_ONLY_UNSTABLE"));
    for(unsigned i=1;i<=cycles;++i)expected.push_back({"thermal_conditioning/cycle_0"+std::to_string(i),"pilot","S13",1});
    std::set<fs::path> summaries;std::size_t total=0;
    for(auto& x:expected){
        auto dir=root/wide(x.dir),file=dir/L"novelty01_matrix_summary.json";
        auto summary=load(file);summaries.insert(fs::canonical(file));
        eq(summary,"passed",Json::boolean(true));eq(summary,"measurementEngine",Json::string("native-cpp"));eq(summary,"formalRevision",Json::string("70.32"));
        auto plan=nativeFormalMatrixPlan(repo,x.profile,x.scenarios,"1",x.reps,"70.32");
        verifyPlannedMatrix(repo,dir,identity,plan,false);total+=field(plan,"runs").array.size();
    }
    for(const auto& e:fs::recursive_directory_iterator(root))if(e.is_regular_file()&&e.path().filename()==L"novelty01_matrix_summary.json")need(summaries.count(fs::canonical(e.path()))==1,"Unexpected qualification matrix");
    need(total==30+2*cycles,"Qualification total mismatch");
    return Json::record({{"status",Json::string("PASS")},{"formalEvidence",Json::boolean(false)},{"runCount",Json::number(total)},{"thermalCycles",Json::number(cycles)}});
}
void nativeFormalMatrixSelfTest(const fs::path& repo){
    for(const auto& profile:{"formal","performance"}){
        auto all=nativeFormalMatrixPlan(repo,profile,"all","1",1,"70.32");
        need(field(all,"runs").array.size()==36&&field(all,"scenarios").array.size()==18,"All scenario expansion failed");
        bool rejected=false;try{(void)nativeFormalMatrixPlan(repo,profile,"all,S01","1",1,"70.32");}catch(...){rejected=true;}need(rejected,"Mixed all scenario argument accepted");
    }
    auto p=nativeFormalMatrixPlan(repo,"determinism","S01,S13","1,2",2,"70.32");
    auto rows=field(p,"runs").array;need(rows.size()==16&&scalar(field(rows[0],"variant"))=="B0"&&scalar(field(rows[2],"variant"))=="P"&&scalar(field(rows[8],"variant"))=="P","Native formal ordering mismatch");
    need(scalar(field(rows[0],"measurementFrames"))=="6000"&&scalar(field(rows[0],"caseId"))=="N01_determinism_B0_S01_seed001_r01","Native formal case contract mismatch");
}
}
