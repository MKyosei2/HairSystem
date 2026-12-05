#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <set>
namespace experiment {
namespace {
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
const Json& field(const Json& j,const std::string& k){need(j.kind==Json::Kind::Object&&j.object.count(k)==1,"Missing runtime field");return j.object.at(k);}
std::string scalar(const Json& j){need(j.kind==Json::Kind::String||j.kind==Json::Kind::Number||j.kind==Json::Kind::Bool,"Invalid runtime scalar");return j.scalar;}
std::string envValue(const Json& j){return j.kind==Json::Kind::Bool?(j.scalar=="true"?"1":"0"):scalar(j);}
void eq(const Json& j,const char* k,const Json& v){if(dumpJson(field(j,k))!=dumpJson(v))throw std::runtime_error(std::string("Runtime mismatch: ")+k);}
Json load(const fs::path& p){return parseJson(readFile(p));}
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
void verifyGit(const fs::path& repo,const fs::path& dir,const fs::path& git,const std::string& sha){
    auto run=[&](const wchar_t* name,std::vector<std::wstring> args){auto p=dir/name;auto r=runProcess({git,repo,p,std::move(args),30000});need(!r.timedOut&&r.exitCode==0,"Git check failed");return strip(readFile(p/L"stdout.log"));};
    need(run(L"branch",{L"branch",L"--show-current"})=="cpp-experiment-migration","Development branch required");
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
void runDevelopmentCase(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& git,bool qualification,unsigned cycles,const std::string& runKey){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);
    auto preparation=load(session/L"preparation_result.json"),identity=load(session/L"session.json");
    eq(preparation,"status",Json::string("DEVELOPMENT_ASSET_READY"));eq(preparation,"formalEvidence",Json::boolean(false));
    eq(identity,"formalEvidence",Json::boolean(false));eq(identity,"status",Json::string("DEVELOPMENT_SESSION_CREATED"));
    eq(identity,"commit",field(preparation,"commit"));eq(identity,"sessionId",field(preparation,"sessionId"));
    auto sha=scalar(field(identity,"commit"));
    auto viewer=repo/L"bin"/L"Release"/L"HairSystem"/L"HairSystem.exe";
    auto asset=session/L"development_asset",manifestPath=asset/L"development_asset_manifest.json";
    auto manifest=load(manifestPath);
    eq(manifest,"freezeStatus",Json::string("DEVELOPMENT_FROZEN"));eq(manifest,"formalEvidence",Json::boolean(false));eq(manifest,"sourceCommitSha",Json::string(sha));
    auto templatePath=repo/L"docs"/L"sample_assets"/L"final_runtime_suite_template.json";
    auto paramsPath=repo/L"docs"/L"sample_assets"/L"novelty01_frozen_parameters.json";
    auto hardwarePath=repo/L"benchmarks"/L"novelty01"/L"hardware_profiles.json";
    auto plan=experimentRunPlan(repo,qualification,cycles);
    const auto verify=[&](){
        eq(preparation,"viewerSha256",Json::string(sha256File(viewer)));
        eq(preparation,"viewerSignatureEvidenceSha256",Json::string(sha256File(session/L"viewer_signature.json")));
        auto signedRecord=load(session/L"viewer_signature.json");
        eq(signedRecord,"signatureStatus",Json::string("Valid"));
        eq(signedRecord,"viewerSha256",field(preparation,"viewerSha256"));
        eq(signedRecord,"thumbprint",field(preparation,"viewerSignatureThumbprint"));
        auto verified=verifyViewerSignature(viewer,scalar(field(preparation,"viewerSignatureThumbprint")));
        eq(verified,"viewerSha256",field(preparation,"viewerSha256"));
        eq(preparation,"assetManifestSha256",Json::string(sha256File(manifestPath)));
        eq(preparation,"shaderBundleSha256",Json::string(shaderTreeSha256(repo)));
        eq(preparation,"contractSha256",Json::string(sha256File(repo/L"docs"/L"experiments"/L"NOVELTY01_FORMAL_CONTRACT_7032.json")));
        eq(preparation,"templateSha256",Json::string(sha256File(templatePath)));
        eq(preparation,"frozenParametersSha256",Json::string(sha256File(paramsPath)));
        eq(preparation,"hardwareProfilesSha256",Json::string(sha256File(hardwarePath)));
        verifyMember(asset,manifest,"sourceAssetPath","sourceAssetSha256","asset/novelty01_100k.hairbin");
        verifyMember(asset,manifest,"generatedTopologyPath","generatedTopologySha256","topology/novelty01_100k_topology.bin");
        verifyMember(asset,manifest,"generatorSettingsPath","generatorSettingsSha256","settings/generator_settings.json");
    };
    verify();
    const Json* found=nullptr;for(const auto& r:field(plan,"runs").array)if(scalar(field(r,"runKey"))==runKey){need(!found,"Duplicate run key");found=&r;}
    need(found!=nullptr,"Run key is not in selected matrix");const auto& run=*found;
    auto id=scalar(field(run,"caseId")),method=scalar(field(run,"variant")),scenario=scalar(field(run,"scenario")),profile=scalar(field(run,"profile"));
    auto base=session/L"development_runs"/(qualification?L"qualification":L"formal_design_diagnostic")/wide(scalar(field(run,"stage")))/wide(id);
    need(fs::create_directories(base),"Case output already exists");
    auto result=Json::record({{"schema",Json::string("hairsystem-cpp-development-case-result-v1")},{"formalEvidence",Json::boolean(false)},{"runKey",Json::string(runKey)},{"status",Json::string("RUNNING")}});
    writeNewJson(base/L"run_started.json",result);
    try{
        auto before=base/L"git_before";fs::create_directory(before);verifyGit(repo,before,git,sha);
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
        c["allowed_asset_source_branches"]=Json::list({Json::string("cpp-experiment-migration")});
        c["scenario_input_sha256"]=Json::string(sha256File(timelinePath));c["physical_scenario_input_sha256"]=field(field(timeline,"seedInput"),"physicalInputSha256");
        c["seed_algorithm"]=field(field(timeline,"seedInput"),"algorithm");
        c["assertions"]=Json::record({{"min_applied_events",Json::number(field(timeline,"events").array.size())}});
        c["minimum_visual_non_background_ratio"]=parseJson("0.001");c["minimum_visual_bounding_box_ratio"]=parseJson("0.001");c["minimum_visual_luminance_stddev"]=parseJson("0.0");
        c["visual_validation_policy"]=Json::string("foreground-occupancy-bounds-v3-100k-framing");
        c["hardware_profile_strict"]=Json::boolean(profile!="pilot");
        if(profile!="pilot"){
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
        auto file=[&](const wchar_t* suffix){return base/(wide(id)+suffix);};
        auto casePath=file(L"_case.json"),frames=file(L"_frames.csv"),jsonl=file(L"_telemetry.jsonl");
        writeNewJson(casePath,config);
        ProcessSpec spec{viewer,viewer.parent_path(),base/L"process",{L"--formal-run",L"--no-local-capture"},uintValue(c["timeout_seconds"])*1000u};
        spec.isolateHairGpuEnvironment=true;spec.guardWindow=true;spec.sampleProcess=true;
        auto set=[&](const std::string& name,const std::string& val){spec.environment[wide(name)]=wide(val);};
        for(const auto& kv:controls)set(kv.first,scalar(kv.second));
        for(auto k:{"EXPERIMENT_MODE","AUTO_EXIT_AFTER_CAPTURE","STRICT_VALIDATION","REAL_MEASUREMENT","AUTO_TELEMETRY","ASSET_FROZEN"})set(std::string("HAIRGPU_")+k,"1");
        for(auto kv:std::map<std::string,std::string>{{"CASE_ID","case_id"},{"EXPERIMENT_CASE_ID","case_id"},{"RUN_NAME","run_name"},{"VARIANT","variant"},{"METHOD","method"},{"SCENARIO","scenario"},{"SEED","seed"},{"RANDOM_SEED","seed"},{"REPEAT_INDEX","repetition_index"},{"MEASUREMENT_MODE","measurement_mode"},{"WIDTH","width"},{"HEIGHT","height"},{"RENDER_WIDTH","width"},{"RENDER_HEIGHT","height"},{"FIXED_TIMESTEP","fixed_timestep"},{"FIXED_TIMESTEP_SECONDS","fixed_timestep_seconds"},{"VSYNC","vsync"},{"PRESENT_SYNC_INTERVAL","present_sync_interval"},{"WARMUP_FRAMES","warmup_frames"},{"MEASUREMENT_FRAMES","measurement_frames"},{"GUIDE_STRAND_COUNT","guide_strand_count"},{"GUIDE_COUNT","guide_strand_count"},{"FOLLOWERS_PER_GUIDE","followers_per_guide"},{"DISPLAY_STRAND_COUNT","display_strand_count"},{"PARTICLES_PER_GUIDE","particles_per_guide"},{"SOLVER_ITERATIONS","solver_iterations"},{"GPU_TIMESTAMP_DELAY_FRAMES","gpu_timestamp_delay_frames"},{"BUILD_CONFIGURATION","build_configuration"},{"PLATFORM","platform"},{"HARDWARE_PROFILE","hardware_profile"},{"SETTINGS_HASH","settings_hash"},{"SCENARIO_INPUT_SHA256","scenario_input_sha256"},{"SCENARIO_PHYSICAL_INPUT_SHA256","physical_scenario_input_sha256"}})set("HAIRGPU_"+kv.first,envValue(field(config,kv.second)));
        set("HAIRGPU_EXPLORATORY_WORKLOAD","0");set("HAIRGPU_EXPLORATORY_CHARACTERS","1");set("HAIRGPU_EXPLORATORY_SHAPE","0");
        for(auto kv:std::map<std::string,fs::path>{{"CASE_JSON",casePath},{"OUTPUT_DIR",base},{"TELEMETRY_DIR",base},{"N01_TELEMETRY_DIR",base},{"TELEMETRY_CSV",frames},{"TELEMETRY_JSONL",jsonl},{"SETTINGS_JSON",file(L"_settings.json")},{"SUMMARY_JSON",file(L"_summary.json")},{"VISUAL_CAPTURE_BMP",file(L"_visual.bmp")},{"SCENARIO_TIMELINE",timelinePath},{"ASSET_MANIFEST",manifestPath},{"FROZEN_ASSET_MANIFEST",manifestPath},{"FORMAL_ASSET_PATH",asset/L"asset"/L"novelty01_100k.hairbin"}})set("HAIRGPU_"+kv.first,pathText(kv.second));
        set("HAIRGPU_TELEMETRY_RUN_NAME",id);set("HAIRGPU_COMMIT_SHA",sha);
        set("HAIRGPU_EXECUTABLE_SHA256",scalar(field(preparation,"viewerSha256")));set("HAIRGPU_SCENARIO_TIMELINE_SHA256",scalar(c["scenario_input_sha256"]));
        set("HAIRGPU_ASSET_MANIFEST_SHA256",scalar(field(preparation,"assetManifestSha256")));set("HAIRGPU_SHADER_BUNDLE_SHA256",scalar(field(preparation,"shaderBundleSha256")));
        set("HAIRGPU_ASSET_SHA256",scalar(field(manifest,"sourceAssetSha256")));set("HAIRGPU_FORMAL_ASSET_SHA256",scalar(field(manifest,"sourceAssetSha256")));
        set("HAIRGPU_FORMAL_TOPOLOGY_SHA256",scalar(field(manifest,"generatedTopologySha256")));set("HAIRGPU_GENERATOR_SETTINGS_SHA256",scalar(field(manifest,"generatorSettingsSha256")));
        auto methodHash=sha256Bytes(dumpJson(c["method_settings"]));set("HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256",methodHash);set("HAIRGPU_APPLIED_METHOD_SETTINGS_SHA256",methodHash);
        for(const auto& kv:c["method_settings"].object)set(kv.first=="forceAllDynamic"?"HAIRGPU_FORCEALLDYNAMIC":kv.first=="stateStorage"?"HAIRGPU_STATESTORAGE":flagEnvironment(kv.first),envValue(kv.second));
        std::map<std::string,Json> actual;for(const auto& kv:spec.environment)actual[utf8(kv.first)]=Json::string(utf8(kv.second));writeNewJson(base/L"runtime_environment.json",Json::record(std::move(actual)));
        auto r=runProcess(spec);result.object["nativeExitCode"]=Json::number(r.nativeExitCode);result.object["effectiveExitCode"]=Json::number(r.exitCode);
        need(!r.timedOut&&r.exitCode==0&&r.guardPassed,"Viewer or window guard failed");
        verify();need(sha256File(timelinePath)==scalar(c["scenario_input_sha256"]),"Timeline changed");
        auto after=base/L"git_after";fs::create_directory(after);verifyGit(repo,after,git,sha);
        auto resources=auditProcessSamples(base/L"process"/L"development_process_samples.jsonl",config);
        writeNewJson(base/L"development_hardware_audit.json",resources);
        auto audit=auditDevelopmentTelemetry(frames,jsonl,config);writeNewJson(base/L"development_telemetry_audit.json",audit);
        need(field(audit,"integrityPassed").scalar=="true","Frame telemetry audit failed");
        auto settings=load(file(L"_settings.json")),summary=load(file(L"_summary.json"));
        need(settings.kind==Json::Kind::Object&&summary.kind==Json::Kind::Object,"Settings/summary missing");
        validateObservedSettings(config,settings,summary,spec.environment);
        if(method=="B0")validateBaselineEvidence(base,settings,summary);
        else {
            auto novelty=validateProposalTelemetry(file(L"_novelty01.csv"));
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
        result.object["hardwareStatus"]=field(resources,"status");
        result.object["performanceGatePassed"]=field(audit,"performanceGatePassed");
        result.object["p95ThresholdPassed"]=field(audit,"p95ThresholdPassed");
        result.object["p95FrameMilliseconds"]=field(audit,"p95FrameMilliseconds");
        result.object["artifactIndex"]=evidenceIndex(base);
        result.object["status"]=Json::string("CAPTURED_PENDING_FULL_VALIDATION");
    }catch(...){result.object["status"]=Json::string("FAIL");try{writeNewJson(base/L"run_result.json",result);}catch(...){}throw;}
    writeNewJson(base/L"run_result.json",result);
}
}
