#include "FinalDatabase.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>
#include <limits>
namespace experiment {
namespace {
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
void need(bool b,const std::string& m){if(!b)throw std::runtime_error(m);}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \t\r\n");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
bool truth(const Json& j){auto s=lower(trim(j.scalar));return s=="1"||s=="true"||s=="yes"||s=="on";}
Json first(std::initializer_list<Json> values){for(auto& j:values)if(j.kind!=Json::Kind::Null&&!(j.kind==Json::Kind::String&&j.scalar.empty()))return j;return {};}
Json pick(const Json& j,const std::vector<std::string>& keys){for(auto& k:keys)if(get(j,k).kind!=Json::Kind::Null)return get(j,k);return {};}
Json csvPick(const Json& j,const std::vector<std::string>& keys){for(auto& k:keys)if(get(j,k).kind!=Json::Kind::Null&&!get(j,k).scalar.empty())return get(j,k);return {};}
Json flag(bool b){return Json::number(b?1:0);}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json text(const Json& j){return j.kind==Json::Kind::Null?Json::string(""):Json::string(j.scalar);}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Invalid database evidence JSON");return j;}
Json numeric(const Json& j,bool integer){
    if(j.kind!=Json::Kind::Number&&j.kind!=Json::Kind::String)return {};
    auto s=trim(j.scalar);if(s.empty())return {};if(s.front()=='+')s.erase(0,1);
    if(integer){std::int64_t x=0;auto r=std::from_chars(s.data(),s.data()+s.size(),x);if(r.ec==std::errc{}&&r.ptr==s.data()+s.size())return parseJson(std::to_string(x));}
    double x=0;auto r=std::from_chars(s.data(),s.data()+s.size(),x);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(x))return {};
    if(integer){if(x>=9223372036854775808.||x< -9223372036854775808.)return {};return parseJson(std::to_string(static_cast<std::int64_t>(x)));}
    char b[96];auto w=std::to_chars(b,b+sizeof(b),x);need(w.ec==std::errc{},"Metric conversion failed");return parseJson(std::string_view(b,w.ptr-b));
}
std::uint64_t count(const Json& j){auto n=numeric(j,true);if(n.kind==Json::Kind::Null)return 0;need(n.scalar.empty()||n.scalar[0]!='-',"Negative counter");return std::stoull(n.scalar);}
bool table(NativeSqlite& db,const std::string& name){return !db.query("SELECT name FROM sqlite_master WHERE type='table' AND name=?",{Json::string(name)}).rows.empty();}
std::set<std::string> columns(NativeSqlite& db,const std::string& name){std::set<std::string> keys;for(auto& j:db.query("PRAGMA table_info("+name+")").rows)keys.insert(str(j,"name"));return keys;}
void ensure(NativeSqlite& db,const std::string& name,const std::map<std::string,std::string>& defs){auto keys=columns(db,name);need(!keys.empty(),"Missing required SQL table "+name);for(auto& kv:defs)if(!keys.count(kv.first))db.script("ALTER TABLE "+name+" ADD COLUMN "+kv.first+" "+kv.second);}
Json filtered(const Json& j,const std::set<std::string>& keys){std::map<std::string,Json> out;for(auto& kv:j.object)if(keys.count(kv.first))out.insert(kv);need(!out.empty(),"No SQL column match");return Json::record(out);}
struct Mapping{const char* name;bool integer;std::vector<std::string> aliases;unsigned bit;};
const std::vector<Mapping> runMetrics={
    {"peak_vram_mb",false,{"peakVramMb", "peak_vram_mb"},0u},
    {"peak_ram_mb",false,{"peakRamMb", "peak_ram_mb"},0u},
    {"vram_slope_mb_per_min",false,{"vramSlopeMbPerMin", "vram_slope_mb_per_min"},0u},
    {"ram_slope_mb_per_min",false,{"ramSlopeMbPerMin", "ram_slope_mb_per_min"},0u},
    {"p99_degradation_ratio",false,{"p99DegradationRatio", "p99_degradation_ratio"},0u},
    {"query_unresolved_slope",false,{"queryUnresolvedSlope", "query_unresolved_slope"},0u},
    {"sample_count",true,{"sample_count", "sampleCount"},0u},
    {"avg_frame_ms",false,{"avg_frame_ms", "avgFrameMs", "averageFrameMilliseconds"},0u},
    {"p50_frame_ms",false,{"p50_frame_ms", "p50FrameMs", "p50FrameMilliseconds"},0u},
    {"p95_frame_ms",false,{"p95_frame_ms", "p95FrameMs", "p95FrameMilliseconds"},0u},
    {"p99_frame_ms",false,{"p99_frame_ms", "p99FrameMs", "p99FrameMilliseconds"},0u},
    {"p999_frame_ms",false,{"p999_frame_ms", "p999FrameMs", "p999FrameMilliseconds"},0u},
    {"worst_frame_ms",false,{"worst_frame_ms", "worstFrameMs", "maximumFrameMilliseconds"},0u},
    {"avg_simulation_ms",false,{"avg_simulation_ms", "avgSimulationMs"},0u},
    {"avg_hair_gpu_ms",false,{"avg_hair_gpu_ms", "avgHairGpuMs", "averageHairGpuMilliseconds"},0u},
    {"p95_hair_gpu_ms",false,{"p95_hair_gpu_ms", "p95HairGpuMs", "p95HairGpuMilliseconds"},0u},
    {"p99_hair_gpu_ms",false,{"p99_hair_gpu_ms", "p99HairGpuMs", "p99HairGpuMilliseconds"},0u},
    {"avg_fps",false,{"avg_fps", "avgFps"},0u},
    {"sixty_fps_ratio",false,{"sixty_fps_ratio", "sixtyFpsRatio"},0u},
    {"frame_overrun_rate",false,{"frameOverrunRate", "frame_overrun_rate", "frameBudgetOverrunRate"},0u},
    {"guide_count",true,{"guide_count", "guideCount"},0u},
    {"follower_count",true,{"follower_count", "followerCount"},0u},
    {"total_strand_count",true,{"total_strand_count", "totalStrandCount", "displayStrandCount"},0u},
    {"total_particle_count",true,{"total_particle_count", "totalParticleCount"},0u},
    {"false_static_rate",false,{"falseStaticRate"},0u},
    {"predictive_wake_precision",false,{"predictiveWakePrecision"},0u},
    {"predictive_wake_recall",false,{"predictiveWakeRecall"},0u},
    {"repair_execution_success_rate",false,{"repairExecutionSuccessRate"},0u},
    {"repair_verified_success_rate",false,{"repairVerifiedSuccessRate", "repairSuccessRate"},0u},
    {"repair_recurrence_rate",false,{"repairRecurrenceRate"},0u},
    {"collision_miss_rate",false,{"collisionMissRate"},0u},
    {"state_oscillation_rate",false,{"stateOscillationRate"},0u},
    {"max_boundary_error_mm",false,{"staticDynamicBoundaryMaxErrorMm"},0u},
    {"avg_silhouette_error",false,{"avg_silhouette_error", "averageSilhouetteError"},0u},
    {"avg_clump_preservation",false,{"avg_clump_preservation", "averageClumpPreservation"},0u},
    {"avg_edit_locality",false,{"avg_edit_locality", "averageEditLocality"},0u},
    {"avg_boundary_naturalness",false,{"avg_boundary_naturalness", "averageBoundaryNaturalness"},0u},
    {"avg_edit_to_run_latency_ms",false,{"avg_edit_to_run_latency_ms", "averageEditToRunLatencyMs"},0u},
    {"avg_penetration_per_sec",false,{"avg_penetration_per_sec", "avgPenetrationPerSec"},0u},
    {"gpu_timing_coverage",false,{"gpuTimingCoverage"},0u},
    {"counter_coverage",false,{"counterCoverage"},0u},
    {"nan_count",true,{"nanCount", "nanStateCount"},0u},
    {"inf_count",true,{"infCount", "infiniteStateCount"},0u},
    {"full_cpu_upload_count",true,{"fullCpuUploadCount", "fullCpuGroupUploadCount"},0u},
    {"same_frame_readback_count",true,{"sameFrameReadbackCount"},0u},
    {"unavailable_metric_count",true,{"unavailableMetricCount"},0u},
};
const std::vector<Mapping> frameMetrics={
    {"sample_index",true,{"sampleIndex", "sample_index", "measuredFrameIndex"},0u},
    {"source_frame_index",true,{"sourceFrameIndex", "source_frame_index"},0u},
    {"elapsed_seconds",false,{"elapsedSeconds", "elapsed_seconds"},0u},
    {"frame_ms",false,{"frameMilliseconds", "frame_ms"},0u},
    {"frame_interval_ms",false,{"frameIntervalMilliseconds", "frame_interval_ms"},0u},
    {"cpu_frame_work_ms",false,{"cpuFrameWorkMilliseconds", "cpu_frame_work_ms"},0u},
    {"simulation_ms",false,{"simulationMilliseconds", "simulation_ms"},0u},
    {"fps",false,{"fps"},0u},
    {"guide_count",true,{"guideCount", "guide_count"},0u},
    {"follower_count",true,{"followerCount", "follower_count"},0u},
    {"total_strand_count",true,{"totalStrandCount", "total_strand_count"},0u},
    {"total_particle_count",true,{"totalParticleCount", "total_particle_count"},0u},
    {"unavailable_metric_count",true,{"unavailableMetricCount", "unavailable_metric_count"},0u},
    {"synthetic_metric_count",true,{"syntheticMetricCount", "synthetic_metric_count"},0u},
    {"fatal_failure",true,{"fatalFailure", "fatal_failure"},0u},
    {"fatal_failure_code",true,{"fatalFailureCode", "fatal_failure_code"},0u},
    {"total_segment_group_count",true,{"totalSegmentGroupCount", "total_segment_group_count"},0u},
    {"static_cached_group_count",true,{"staticCachedGroupCount", "static_cached_group_count"},0u},
    {"static_transformed_group_count",true,{"staticTransformedGroupCount", "static_transformed_group_count"},0u},
    {"dynamic_group_count",true,{"dynamicGroupCount", "dynamic_group_count"},0u},
    {"deferred_group_count",true,{"deferredCorrectionGroupCount", "deferred_group_count"},0u},
    {"repair_group_count",true,{"repairRequiredGroupCount", "repair_group_count"},0u},
    {"fallback_group_count",true,{"fallbackGroupCount", "fallback_group_count"},0u},
    {"collision_candidate_count",true,{"collisionCandidateCount", "collision_candidate_count"},0u},
    {"collision_miss_count",true,{"collisionMissCount", "collision_miss_count"},6u},
    {"collision_miss_rate",false,{"collisionMissRate", "collision_miss_rate"},6u},
    {"penetration_event_count",true,{"penetrationEventCount", "penetration_event_count"},0u},
    {"mean_penetration_mm",false,{"meanPenetrationMm", "mean_penetration_mm"},0u},
    {"max_penetration_mm",false,{"maxPenetrationMm", "max_penetration_mm"},0u},
    {"predictive_wake_tp",true,{"predictiveWakeTruePositiveCount", "predictive_wake_tp"},7u},
    {"predictive_wake_fp",true,{"predictiveWakeFalsePositiveCount", "predictive_wake_fp"},7u},
    {"predictive_wake_fn",true,{"predictiveWakeFalseNegativeCount", "predictive_wake_fn"},7u},
    {"predictive_wake_precision",false,{"predictiveWakePrecision", "predictive_wake_precision"},7u},
    {"predictive_wake_recall",false,{"predictiveWakeRecall", "predictive_wake_recall"},7u},
    {"wake_delay_frame_max",true,{"wakeDelayFrameMax", "wake_delay_frame_max"},7u},
    {"repair_attempt_count",true,{"repairAttemptCount", "repair_attempt_count"},0u},
    {"repair_execution_success_count",true,{"repairSuccessCount", "repairExecutionSuccessCount", "repair_execution_success_count"},8u},
    {"repair_verified_count",true,{"repairVerifiedCount", "repair_verified_count"},8u},
    {"repair_unverified_count",true,{"repairUnverifiedCount", "repair_unverified_count"},8u},
    {"repair_failure_count",true,{"repairFailureCount", "repair_failure_count"},8u},
    {"repair_recurrence_count",true,{"repairRecurrenceCount", "repair_recurrence_count"},8u},
    {"repair_execution_success_rate",false,{"repairExecutionSuccessRate", "repair_execution_success_rate"},8u},
    {"repair_verified_success_rate",false,{"repairVerifiedSuccessRate", "repair_verified_success_rate"},8u},
    {"repair_recurrence_rate",false,{"repairRecurrenceRate", "repair_recurrence_rate"},8u},
    {"state_transition_count",true,{"stateTransitionCount", "state_transition_count"},0u},
    {"state_oscillation_count",true,{"stateOscillationCount", "state_oscillation_count"},0u},
    {"state_oscillation_rate",false,{"stateOscillationRate", "state_oscillation_rate"},0u},
    {"false_static_count",true,{"falseStaticCount", "false_static_count"},12u},
    {"false_static_rate",false,{"falseStaticRate", "false_static_rate"},12u},
    {"static_dynamic_boundary_mean_error_mm",false,{"staticDynamicBoundaryMeanErrorMm", "static_dynamic_boundary_mean_error_mm"},9u},
    {"static_dynamic_boundary_max_error_mm",false,{"staticDynamicBoundaryMaxErrorMm", "static_dynamic_boundary_max_error_mm"},9u},
    {"shared_point_conflict_count",true,{"sharedPointConflictCount", "shared_point_conflict_count"},9u},
    {"cache_hit_count",true,{"cacheHitCount", "cache_hit_count"},0u},
    {"cache_miss_count",true,{"cacheMissCount", "cache_miss_count"},0u},
    {"cache_invalidation_count",true,{"cacheInvalidationCount", "cache_invalidation_count"},0u},
    {"dynamic_compaction_input_count",true,{"dynamicCompactionInputCount", "dynamic_compaction_input_count"},0u},
    {"dynamic_compaction_output_count",true,{"dynamicCompactionOutputCount", "dynamic_compaction_output_count"},0u},
    {"repair_compaction_output_count",true,{"repairCompactionOutputCount", "repair_compaction_output_count"},0u},
    {"full_cpu_group_upload_count",true,{"fullCpuGroupUploadCount", "full_cpu_group_upload_count"},0u},
    {"same_frame_readback_count",true,{"sameFrameReadbackCount", "same_frame_readback_count"},0u},
    {"nan_state_count",true,{"nanStateCount", "nan_state_count"},0u},
    {"infinite_state_count",true,{"infiniteStateCount", "infinite_state_count"},0u},
    {"block_classification_gpu_ms",false,{"blockClassificationGpuMilliseconds", "block_classification_gpu_ms"},0u},
    {"group_classification_gpu_ms",false,{"groupClassificationGpuMilliseconds", "group_classification_gpu_ms"},0u},
    {"predictive_wake_gpu_ms",false,{"predictiveWakeGpuMilliseconds", "predictive_wake_gpu_ms"},0u},
    {"wake_propagation_gpu_ms",false,{"wakePropagationGpuMilliseconds", "wake_propagation_gpu_ms"},0u},
    {"compaction_gpu_ms",false,{"compactionGpuMilliseconds", "compaction_gpu_ms"},0u},
    {"static_transform_gpu_ms",false,{"staticTransformGpuMilliseconds", "static_transform_gpu_ms"},0u},
    {"dynamic_solve_gpu_ms",false,{"dynamicSolveGpuMilliseconds", "dynamic_solve_gpu_ms"},0u},
    {"velocity_recovery_gpu_ms",false,{"velocityRecoveryGpuMilliseconds", "velocity_recovery_gpu_ms"},0u},
    {"repair_solve_gpu_ms",false,{"repairSolveGpuMilliseconds", "repair_solve_gpu_ms"},0u},
    {"boundary_repair_gpu_ms",false,{"boundaryRepairGpuMilliseconds", "boundary_repair_gpu_ms"},0u},
    {"cache_update_gpu_ms",false,{"cacheUpdateGpuMilliseconds", "cache_update_gpu_ms"},0u},
    {"watchdog_gpu_ms",false,{"watchdogGpuMilliseconds", "watchdog_gpu_ms"},0u},
    {"follower_reconstruction_gpu_ms",false,{"followerReconstructionGpuMilliseconds", "follower_reconstruction_gpu_ms"},0u},
    {"render_preparation_gpu_ms",false,{"renderPreparationGpuMilliseconds", "render_preparation_gpu_ms"},0u},
    {"hair_draw_gpu_ms",false,{"hairDrawGpuMilliseconds", "hair_draw_gpu_ms"},0u},
    {"telemetry_reduction_gpu_ms",false,{"telemetryReductionGpuMilliseconds", "telemetry_reduction_gpu_ms"},0u},
    {"total_hair_gpu_ms",false,{"totalHairGpuMilliseconds", "gpuHairMilliseconds", "total_hair_gpu_ms"},0u},
    {"determinism_mismatch_count",true,{"determinismMismatchCount", "determinism_mismatch_count"},0u},
};
void manifestCheck(const fs::path& manifest,const std::map<std::string,fs::path>& files,const Json& summary){
    auto j=read(manifest);auto expected=lower(str(summary,"resultManifestSha256"));auto physical=sha256File(manifest);auto canonical=lower(str(j,"manifestSha256"));
    if(!expected.empty())need(expected==physical||(!canonical.empty()&&expected==canonical),"Manifest hash mismatch");
    auto& arr=get(j,"artifacts");need(arr.kind==Json::Kind::Array,"Manifest artifacts missing");std::map<std::string,Json> entries;
    for(auto& e:arr.array){auto n=str(e,"path");need(!n.empty()&&entries.emplace(n,e).second,"Duplicate or empty manifest entry");}
    for(auto& kv:files){if(kv.first=="manifest_json")continue;auto n=utf8(kv.second.filename().wstring());need(entries.count(n)!=0,"Missing manifest member "+n);auto& e=entries.at(n);need(lower(str(e,"sha256"))==sha256File(kv.second)&&count(get(e,"sizeBytes"))==fs::file_size(kv.second),"Artifact size/hash mismatch "+n);}
}
Json frame(const Json& j){
    auto availability=count(csvPick(j,{"availabilityMask","availability_mask"}));auto rawMask=csvPick(j,{"metricAvailabilityMask","metric_availability_mask"});auto mask=rawMask.kind==Json::Kind::Null?availability:count(rawMask);
    std::map<std::string,Json> r{{"availability_mask",Json::number(availability)},{"metric_availability_mask",Json::number(mask)}};
    for(auto& m:frameMetrics)r[m.name]=(m.bit&&!(mask&(std::uint64_t(1)<<m.bit)))?Json{}:numeric(csvPick(j,m.aliases),m.integer);
    for(auto kv:std::map<std::string,std::vector<std::string>>{{"state_sequence_hash",{"stateSequenceHash","state_sequence_hash"}},{"compaction_sequence_hash",{"compactionSequenceHash","compaction_sequence_hash"}},{"final_position_hash",{"finalPositionHash","final_position_hash"}}})r[kv.first]=csvPick(j,kv.second);
    need(r.at("sample_index").kind!=Json::Kind::Null,"Frame sample index missing");need(!count(r.at("fatal_failure"))&&!count(r.at("synthetic_metric_count"))&&!count(r.at("nan_state_count"))&&!count(r.at("infinite_state_count")),"Fatal/synthetic frame evidence");return Json::record(r);
}
}
void initializeFinalDatabase(NativeSqlite& db,const fs::path& schema){
    // Migrate the profile-aware identity before executing the schema on older DBs.
    if(table(db,"runtime_runs")){
        ensure(db,"runtime_runs",{{"experiment_profile","TEXT NOT NULL DEFAULT ''"}});
        db.script("DROP INDEX IF EXISTS ux_runtime_run_identity");
    }
    db.script(readFile(schema));
    ensure(db,"runtime_runs",{{"experiment_profile","TEXT NOT NULL DEFAULT ''"}});
    db.script("DROP INDEX IF EXISTS ux_runtime_run_identity; CREATE UNIQUE INDEX ux_runtime_run_identity ON runtime_runs(experiment_id,method_code,scenario_code,COALESCE(asset_sha256,''),COALESCE(seed,-1),COALESCE(hardware_profile,''),COALESCE(repetition_index,-1),COALESCE(measurement_mode,''),experiment_profile);");
    ensure(db,"runtime_runs",{{"manifest_json_path","TEXT"},{"observed_shader_bytecode_sha256","TEXT"},{"result_manifest_sha256","TEXT"},{"summary_sha256","TEXT"},{"frame_csv_sha256","TEXT"},{"frame_jsonl_sha256","TEXT"},{"settings_json_sha256","TEXT"},{"environment_json_sha256","TEXT"},{"validation_json_sha256","TEXT"},{"state_sequence_sha256","TEXT"},{"compaction_sequence_sha256","TEXT"},{"final_position_sha256","TEXT"},{"thermal_valid","INTEGER"},{"environment_valid","INTEGER"},{"required_metric_coverage_valid","INTEGER"},{"evidence_integrity_passed","INTEGER"},{"quality_gate_passed","INTEGER"},{"requested_guide_count","INTEGER"},{"actual_guide_count","INTEGER"},{"requested_particles_per_guide","INTEGER"},{"actual_particles_per_guide","INTEGER"},{"requested_solver_iterations","INTEGER"},{"actual_solver_iterations","INTEGER"},{"p50_frame_ms","REAL"},{"p99_frame_ms","REAL"},{"avg_hair_gpu_ms","REAL"},{"p95_hair_gpu_ms","REAL"},{"p99_hair_gpu_ms","REAL"},{"false_static_rate","REAL"},{"predictive_wake_precision","REAL"},{"predictive_wake_recall","REAL"},{"repair_execution_success_rate","REAL"},{"repair_verified_success_rate","REAL"},{"repair_recurrence_rate","REAL"},{"collision_miss_rate","REAL"},{"state_oscillation_rate","REAL"},{"max_boundary_error_mm","REAL"},{"thermal_evidence_available","INTEGER"},{"ground_truth_valid","INTEGER"},{"determinism_valid","INTEGER"},{"long_run_valid","INTEGER"},{"peak_vram_mb","REAL"},{"vram_slope_mb_per_min","REAL"},{"ram_slope_mb_per_min","REAL"},{"p99_degradation_ratio","REAL"},{"query_unresolved_slope","REAL"},{"formal_asset_path","TEXT"},{"formal_asset_sha256","TEXT"},{"formal_topology_sha256","TEXT"},{"generator_settings_sha256","TEXT"}});
    ensure(db,"runtime_frame_metrics",{{"availability_mask","INTEGER"},{"total_segment_group_count","INTEGER"},{"static_cached_group_count","INTEGER"},{"static_transformed_group_count","INTEGER"},{"dynamic_group_count","INTEGER"},{"deferred_group_count","INTEGER"},{"repair_group_count","INTEGER"},{"fallback_group_count","INTEGER"},{"predictive_wake_precision","REAL"},{"predictive_wake_recall","REAL"},{"repair_execution_success_count","INTEGER"},{"repair_verified_count","INTEGER"},{"repair_unverified_count","INTEGER"},{"repair_execution_success_rate","REAL"},{"repair_verified_success_rate","REAL"},{"repair_recurrence_rate","REAL"},{"state_oscillation_rate","REAL"},{"shared_point_conflict_count","INTEGER"},{"cache_hit_count","INTEGER"},{"cache_miss_count","INTEGER"},{"cache_invalidation_count","INTEGER"},{"dynamic_compaction_input_count","INTEGER"},{"dynamic_compaction_output_count","INTEGER"},{"repair_compaction_output_count","INTEGER"},{"wake_propagation_gpu_ms","REAL"},{"total_hair_gpu_ms","REAL"},{"penetration_event_count","INTEGER"},{"mean_penetration_mm","REAL"},{"max_penetration_mm","REAL"},{"determinism_mismatch_count","INTEGER"},{"state_sequence_hash","TEXT"},{"compaction_sequence_hash","TEXT"},{"final_position_hash","TEXT"}});
}
std::uint64_t importFinalRun(NativeSqlite& db,const Json& meta,const fs::path& directory,const std::string& rawName){
    need(!rawName.empty()&&rawName.find_first_of("/\\:") == std::string::npos&&rawName!="."&&rawName!="..","Unsafe run name");
    auto file=[&](const wchar_t* suffix){return directory/(wide(rawName)+suffix);};
    std::map<std::string,fs::path> files={{"summary_json",file(L"_summary.json")},{"frame_csv",file(L"_frames.csv")},{"frame_jsonl",file(L"_telemetry.jsonl")},{"settings_json",file(L"_settings.json")},{"environment_json",file(L"_environment.json")},{"validation_json",file(L"_validation.json")},{"manifest_json",file(L"_artifact_manifest.json")}};
    for(auto& kv:files)need(fs::is_regular_file(kv.second),"Missing required artifact "+kv.first);
    auto summary=read(files.at("summary_json")),settings=read(files.at("settings_json")),validation=read(files.at("validation_json")),environment=read(files.at("environment_json"));
    auto sv=[&](std::vector<std::string> keys){return pick(summary,keys);};auto metric=[&](std::vector<std::string> keys){return first({pick(summary,keys),pick(get(summary,"formalAggregateMetrics"),keys)});};
    auto status=lower(trim(first({sv({"validationStatus","status"}),get(validation,"status"),Json::string("incomplete")}).scalar));
    need((status=="complete_valid"||status=="quality_gate_failed")&&truth(get(summary,"realMeasurement")),"Run is not real/importable");
    need(truth(first({get(validation,"evidenceIntegrityPassed"),get(validation,"formalContractValid"),get(validation,"isValid")})),"Run evidence invalid");
    auto method=str(meta,"method_code");need(!method.empty()&&trim(str(summary,"requestedMethodCode"))==method&&trim(str(summary,"appliedMethodCode"))==method&&trim(str(summary,"observedMethodCode"))==method,"Run method identity mismatch");
    manifestCheck(files.at("manifest_json"),files,summary);
    auto requested=get(settings,"requested"),applied=get(settings,"applied"),observed=get(settings,"observed");need(!requested.object.empty()&&!applied.object.empty()&&!observed.object.empty(),"Settings sections missing");
    need(!count(get(summary,"fatalRuntimeFailureCount"))&&!count(get(summary,"syntheticMetricCount")),"Fatal/synthetic run evidence");
    auto envStart=get(environment,"start"),envEnd=get(environment,"end"),gpu=get(envStart,"gpu"),adapter=get(environment,"viewerAdapter"),power=get(envStart,"power");if(gpu.object.empty())gpu=get(envEnd,"gpu");
    std::map<std::string,Json> r;for(auto k:{"run_name","method_code","scenario_code","asset_name"}){need(!str(meta,k).empty(),"Missing run metadata");r[k]=get(meta,k);}
    r["experiment_profile"]=Json::string(str(meta,"experiment_profile"));
    r["runtime_source"]=first({get(meta,"runtime_source"),Json::string("dx11_viewer")});r["validation_status"]=Json::string(status);r["invalid_reason_json"]=Json::string("[]");
    for(auto k:{"is_valid","real_measurement","evidence_integrity_passed"})r[k]=Json::number(1);r["quality_gate_passed"]=flag(truth(first({get(validation,"qualityGatePassed"),Json::boolean(status=="complete_valid")})));
    for(auto k:{"requested_method_code","applied_method_code","observed_method_code"})r[k]=Json::string(method);
    for(auto& kv:files){r[kv.first+"_path"]=path(fs::canonical(kv.second));if(kv.first!="manifest_json")r[(kv.first=="summary_json"?"summary":kv.first)+std::string("_sha256")]=Json::string(sha256File(kv.second));}
    for(auto kv:std::map<std::string,std::vector<std::string>>{{"measurement_mode",{"measurementMode","measurement_mode"}},{"commit_sha",{"commitSha","commit_sha"}},{"executable_sha256",{"executableSha256"}},{"shader_bundle_sha256",{"shaderBundleSha256"}},{"observed_shader_bytecode_sha256",{"observedShaderBytecodeSha256"}},{"asset_sha256",{"assetSha256"}},{"asset_manifest_sha256",{"assetManifestSha256"}},{"settings_sha256",{"settingsSha256","settings_hash"}},{"scenario_timeline_sha256",{"scenarioTimelineSha256"}},{"method_settings_sha256",{"appliedMethodSettingsSha256","methodSettingsSha256"}},{"canonical_result_sha256",{"canonicalResultSha256"}},{"decision_sequence_sha256",{"decisionSequenceSha256"}},{"hardware_profile",{"hardwareProfile","hardware_profile"}}})r[kv.first]=sv(kv.second);
    for(auto kv:std::map<std::string,std::vector<std::string>>{{"state_sequence_sha256",{"stateSequenceHash","stateSequenceSha256"}},{"compaction_sequence_sha256",{"compactionSequenceHash","compactionSequenceSha256"}},{"final_position_sha256",{"finalPositionHash","finalPositionSha256"}}})r[kv.first]=text(sv(kv.second));
    r["seed"]=numeric(sv({"seed"}),true);r["repetition_index"]=numeric(sv({"repetitionIndex","repeat_index"}),true);
    r["formal_asset_path"]=first({get(settings,"observedAssetPath"),get(settings,"formalAssetPath")});r["formal_asset_sha256"]=first({get(settings,"formalAssetSha256"),sv({"assetSha256"})});r["formal_topology_sha256"]=get(settings,"formalTopologySha256");r["generator_settings_sha256"]=get(settings,"generatorSettingsSha256");
    r["result_manifest_sha256"]=first({sv({"resultManifestSha256"}),Json::string(sha256File(files.at("manifest_json")))});
    r["gpu_name"]=first({sv({"gpuName"}),get(gpu,"name"),get(adapter,"name")});r["gpu_driver"]=first({sv({"gpuDriver"}),get(gpu,"driverVersion"),get(adapter,"driverVersion")});r["gpu_vendor_id"]=numeric(first({sv({"gpuVendorId"}),first({get(adapter,"vendorId"),get(adapter,"gpuVendorId")})}),true);r["gpu_device_id"]=numeric(first({sv({"gpuDeviceId"}),first({get(adapter,"deviceId"),get(adapter,"gpuDeviceId")})}),true);r["dedicated_vram_mb"]=numeric(first({sv({"dedicatedVramMb"}),get(gpu,"memoryTotalMiB"),get(adapter,"dedicatedVideoMemoryMiB")}),false);r["cpu_name"]=first({sv({"cpuName"}),get(envStart,"processor")});r["power_scheme"]=first({sv({"powerScheme"}),get(power,"activeScheme")});
    for(auto kv:std::map<std::string,std::string>{{"thermal_valid","thermalValid"},{"environment_valid","environmentValid"},{"required_metric_coverage_valid","requiredMetricCoverageValid"}})r[kv.first]=flag(truth(first({get(validation,kv.second),Json::boolean(true)})));
    auto memory=get(validation,"processMemory");
    if(memory.kind==Json::Kind::Object){
        auto healthStatus=str(memory,"status");
        bool available=healthStatus=="OBSERVED_WITHIN_LIMITS"||healthStatus=="THERMAL_OR_CLOCK_OUTCOME_MISSED";
        bool thermal=healthStatus=="OBSERVED_WITHIN_LIMITS";
        for(const auto& j:get(validation,"issues").array){
            auto code=str(j,"code");
            if(code.rfind("E_THERMAL_EVIDENCE",0)==0)available=false;
            if(code.rfind("E_HARDWARE_GPU_TEMPERATURE",0)==0||code=="E_HARDWARE_GPU_CLOCK_DROP")thermal=false;
        }
        r["thermal_evidence_available"]=flag(available);r["thermal_valid"]=available?flag(thermal):Json{};
    }else{
        r["thermal_evidence_available"]=Json{};r["thermal_valid"]=get(validation,"thermalValid").kind==Json::Kind::Null?Json{}:flag(truth(get(validation,"thermalValid")));
    }
    if(r["measurement_mode"].kind==Json::Kind::Null)r["measurement_mode"]=get(meta,"measurement_mode");
    if(r["hardware_profile"].kind==Json::Kind::Null)r["hardware_profile"]=get(meta,"hardware_profile");
    if(get(validation,"aggregate").kind==Json::Kind::Object){
        auto aggregate=get(validation,"aggregate");auto memory=get(validation,"processMemory");
        for(auto kv:std::map<std::string,std::string>{{"avg_frame_ms","averageFrameMilliseconds"},{"p95_frame_ms","p95FrameMilliseconds"},{"p99_frame_ms","p99FrameMilliseconds"},{"sample_count","frameCount"}})
            if(r[kv.first].kind==Json::Kind::Null)r[kv.first]=numeric(get(aggregate,kv.second),kv.first=="sample_count");
        for(auto kv:std::map<std::string,std::string>{{"peak_vram_mb","peakDxgiLocalUsageMiB"},{"peak_ram_mb","peakProcessPrivateMiB"},{"vram_slope_mb_per_min","dxgiLocalUsageSlopeMiBPerMin"},{"ram_slope_mb_per_min","processPrivateSlopeMiBPerMin"}})
            if(r[kv.first].kind==Json::Kind::Null)r[kv.first]=numeric(get(memory,kv.second),false);
    }
    auto mode=lower(r["measurement_mode"].scalar);
    r["ground_truth_valid"]=mode=="quality"&&method=="P"?flag(metric({"falseStaticRate"}).kind!=Json::Kind::Null&&metric({"collisionMissRate"}).kind!=Json::Kind::Null):Json{};
    r["determinism_valid"]=mode=="determinism"?flag(!count(metric({"determinismMismatchCount"}))&&!metric({"stateSequenceHash"}).scalar.empty()&&metric({"stateSequenceHash"}).scalar!="0"&&!metric({"compactionSequenceHash"}).scalar.empty()&&metric({"compactionSequenceHash"}).scalar!="0"&&!metric({"finalPositionHash"}).scalar.empty()&&metric({"finalPositionHash"}).scalar!="0"):Json{};r["long_run_valid"]=mode=="robustness"?flag(truth(sv({"longRunValid"}))):Json{};
    for(auto prefix:{"requested","actual"}){const auto& section=std::string(prefix)=="requested"?requested:observed;for(auto kv:std::map<std::string,std::string>{{"render_width","RenderWidth"},{"render_height","RenderHeight"},{"guide_count","GuideCount"},{"display_strand_count","DisplayStrandCount"},{"particles_per_guide","ParticlesPerGuide"},{"solver_iterations","SolverIterations"}}){auto key=kv.second;key[0]=static_cast<char>(key[0]-'A'+'a');auto v=first({sv({std::string(prefix)+kv.second}),get(section,key)});if(v.kind==Json::Kind::Null&&std::string(prefix)=="requested"&&(key=="renderWidth"||key=="renderHeight"))v=get(section,key=="renderWidth"?"width":"height");if(v.kind==Json::Kind::Null&&std::string(prefix)=="actual"&&key=="displayStrandCount")v=sv({"totalStrandCount"});r[std::string(prefix)+"_"+kv.first]=numeric(v,true);}}
    for(auto& m:runMetrics){auto value=numeric(metric(m.aliases),m.integer);if(value.kind!=Json::Kind::Null||!r.count(m.name))r[m.name]=value;}
    r["fatal_runtime_failure_count"]=Json::number(0);r["synthetic_metric_count"]=Json::number(0);r["created_at"]=Json::string(utcNow());
    auto csv=parseCsv(readFile(files.at("frame_csv")));need(csv.size()>1&&!csv.front().empty(),"Missing frame rows");std::set<std::string> headers(csv.front().begin(),csv.front().end());need(headers.size()==csv.front().size(),"Duplicate frame headers");
    if(r["sample_count"].kind!=Json::Kind::Null)need(count(r["sample_count"])==csv.size()-1,"Summary/frame count mismatch");
    if(get(meta,"expected_frame_count").kind!=Json::Kind::Null)need(count(get(meta,"expected_frame_count"))==csv.size()-1,"Planned/frame count mismatch");
    r["sample_count"]=Json::number(csv.size()-1);
    // The caller validates suite completeness before import. Import itself never
    // overwrites an existing run and must not be used as a fresh formal gate.
    db.script("BEGIN IMMEDIATE");
    try{
        auto exp=get(meta,"experiment_name");need(!exp.scalar.empty(),"Experiment name required");auto found=db.query("SELECT experiment_id FROM experiments WHERE experiment_name=? ORDER BY experiment_id DESC LIMIT 1",{exp});r["experiment_id"]=found.rows.empty()?Json::number(db.insert("experiments",Json::record({{"experiment_name",exp},{"created_at",Json::string(utcNow())},{"operator_name",get(meta,"operator_name")},{"notes",get(meta,"notes")}}))):get(found.rows[0],"experiment_id");
        need(db.query("SELECT run_id FROM runtime_runs WHERE run_name=?",{r["run_name"]}).rows.empty(),"Existing evidence run must be preserved");
        auto id=db.insert("runtime_runs",filtered(Json::record(r),columns(db,"runtime_runs")));auto cols=columns(db,"runtime_frame_metrics");
        std::vector<Json> frames;frames.reserve(2048);std::set<std::uint64_t> indices;
        for(std::size_t i=1;i<csv.size();++i){
            need(csv[i].size()==csv.front().size(),"Frame CSV width mismatch");std::map<std::string,Json> row;
            for(std::size_t j=0;j<csv.front().size();++j)row[csv.front()[j]]=Json::string(csv[i][j]);
            auto f=frame(Json::record(std::move(row)));need(indices.insert(count(get(f,"sample_index"))).second,"Duplicate frame index");
            f.object["run_id"]=Json::number(id);frames.push_back(filtered(f,cols));
            if(frames.size()==2048){db.insertRows("runtime_frame_metrics",frames);frames.clear();}
        }
        db.insertRows("runtime_frame_metrics",frames);
        if(table(db,"run_artifacts"))for(auto& kv:files){auto v=Json::record({{"run_id",Json::number(id)},{"category",Json::string(kv.first=="manifest_json"?"integrity":kv.first=="validation_json"?"validation":"telemetry")},{"label",Json::string(kv.first)},{"artifact_path",path(fs::canonical(kv.second))},{"sha256",Json::string(sha256File(kv.second))},{"size_bytes",Json::number(fs::file_size(kv.second))},{"created_at",Json::string(utcNow())}});db.insert("run_artifacts",filtered(v,columns(db,"run_artifacts")));}
        db.script("COMMIT");return id;
    }catch(...){db.script("ROLLBACK");throw;}
}
void exportNativeFormalDatabase(const fs::path& sessionInput,const fs::path& schema,const fs::path& outputInput){
    auto session=fs::canonical(sessionInput),output=fs::absolute(outputInput);
    auto m=read(session/L"formal_session.json"),gate=read(session/L"integrity/final_gate.json");
    need(str(m,"measurementEngine")=="native-cpp"&&str(m,"formalRevision")=="70.32"&&str(m,"branch")=="main"&&str(gate,"status")=="PASS","Verified native 70.32 formal session required");
    auto rel=output.lexically_normal().lexically_relative(session.lexically_normal());
    need(rel.empty()||rel.is_absolute()||*rel.begin()==L"..","Database export must be outside formal evidence");
    need(fs::create_directories(output),"Fresh database export directory required");
    auto started=Json::record({{"status",Json::string("RUNNING")},{"sessionId",get(m,"sessionId")},{"formalCommit",get(m,"formalCommit")},{"finalGateSha256",Json::string(sha256File(session/L"integrity/final_gate.json"))}});
    writeNewJson(output/L"started.json",started);
    std::uint64_t runs=0,b0=0,p=0,frameCount=0;
    try{
        {
            NativeSqlite db(output/L"formal.sqlite");initializeFinalDatabase(db,schema);
            std::map<std::string,unsigned> expected={{"pilot",10},{"formal",36},{"performance",36},{"determinism",4},{"soak",4}};
            const std::map<std::string,unsigned> expectedFrames={{"pilot",1800},{"formal",6000},{"performance",6000},{"determinism",6000},{"soak",108000}};
            std::set<std::string> profiles;
            for(const auto& e:fs::recursive_directory_iterator(session))if(e.is_regular_file()&&e.path().filename()==L"novelty01_matrix_summary.json"){
                auto matrix=read(e.path());auto profile=str(matrix,"profile");
                need(expected.count(profile)&&profiles.insert(profile).second&&truth(get(matrix,"passed"))&&get(matrix,"results").array.size()==expected.at(profile),"Invalid matrix for DB export");
                for(const auto& row:get(matrix,"results").array){
                    auto name=str(row,"caseId"),method=str(row,"variant");need(!name.empty()&&name.find_first_of("/\\:")==std::string::npos&&name!="."&&name!=".."&&truth(get(row,"ok")),"Invalid case identity");
                    auto dir=e.path().parent_path()/wide(name);verifyNativeFormalCase(dir,row,m);
                    auto cfg=read(dir/(wide(name)+L"_case.json"));
                    auto meta=Json::record({{"experiment_name",get(m,"sessionId")},{"run_name",Json::string(name)},{"method_code",Json::string(method)},{"scenario_code",get(cfg,"scenario")},{"asset_name",Json::string("Novelty01 canonical 100k frozen asset")},{"operator_name",get(m,"operator")},{"measurement_mode",get(cfg,"measurement_mode")},{"hardware_profile",get(cfg,"hardware_profile")}});
                    meta.object["experiment_profile"]=Json::string(profile);
                    meta.object["expected_frame_count"]=Json::number(expectedFrames.at(profile));
                    importFinalRun(db,meta,dir,name);++runs;frameCount+=expectedFrames.at(profile);if(method=="B0")++b0;else if(method=="P")++p;
                }
            }
            need(profiles.size()==5&&runs==90&&b0==45&&p==45,"DB export formal count mismatch");
            need(count(get(db.query("SELECT COUNT(*) AS n FROM runtime_runs").rows.at(0),"n"))==90,"DB row count mismatch");
            need(frameCount==906000&&count(get(db.query("SELECT COUNT(*) AS n FROM runtime_frame_metrics").rows.at(0),"n"))==frameCount,"DB frame count mismatch");
            need(db.query("SELECT r.run_id FROM runtime_runs r LEFT JOIN runtime_frame_metrics f ON r.run_id=f.run_id GROUP BY r.run_id HAVING r.sample_count IS NULL OR COUNT(f.frame_metric_id)<>r.sample_count").rows.empty(),"DB per-run frame count mismatch");
            auto integrity=db.query("PRAGMA integrity_check").rows;need(integrity.size()==1&&integrity[0].object.begin()->second.scalar=="ok","Exported database failed integrity_check");
            need(db.query("PRAGMA foreign_key_check").rows.empty(),"Exported database foreign key integrity failed");
        }
        finalWorkbookExport(output/L"formal.sqlite",output/L"formal.xlsx");
        started.object["status"]=Json::string("PASS");started.object["runCount"]=Json::number(runs);started.object["frameCount"]=Json::number(frameCount);
        started.object["databaseSha256"]=Json::string(sha256File(output/L"formal.sqlite"));started.object["workbookSha256"]=Json::string(sha256File(output/L"formal.xlsx"));
        auto frameIndex=output/L"formal.xlsx.frames/index.json";if(fs::is_regular_file(frameIndex))started.object["rawFrameIndexSha256"]=Json::string(sha256File(frameIndex));
        writeNewJson(output/L"result.json",started);
    }catch(const std::exception& ex){started.object["status"]=Json::string("FAIL");started.object["runCount"]=Json::number(runs);started.object["failureReason"]=Json::string(ex.what());try{writeNewJson(output/L"result.json",started);}catch(...){}throw;}
}
void workbookScaleSelfTest(const fs::path& output){
    need(fs::create_directories(output),"Scale fixture directory already exists");
    constexpr std::size_t count=906000;
    NativeSqlite db(output/L"synthetic.sqlite");
    auto rows=db.streamRows("WITH RECURSIVE series(n) AS (SELECT 1 UNION ALL SELECT n+1 FROM series WHERE n<906000) SELECT n AS synthetic_index, n*0.125 AS synthetic_value FROM series",{},count);
    writeNativeWorkbook(output/L"synthetic_906000.xlsx",{{"SYNTHETIC_NOT_MEASURED",std::move(rows)}});
    writeNewJson(output/L"result.json",Json::record({{"status",Json::string("PASS")},{"formalEvidence",Json::boolean(false)},{"syntheticRowCount",Json::number(count)},{"workbookSha256",Json::string(sha256File(output/L"synthetic_906000.xlsx"))}}));
}
void finalDatabaseScaleSelfTest(const fs::path& repo,const fs::path& output){
    need(fs::create_directories(output),"Formal scale fixture directory already exists");
    const auto dbPath=output/L"synthetic.sqlite", workbook=output/L"synthetic.xlsx";
    const auto plan=experimentRunPlan(repo,false);
    const auto& runs=get(plan,"runs").array;
    need(runs.size()==90,"Synthetic formal plan count mismatch");
    std::uint64_t total=0,b0=0,p=0;
    {
        NativeSqlite db(dbPath);initializeFinalDatabase(db,repo/L"tools/final_stage/schema.sql");
        auto exp=db.insert("experiments",Json::record({{"experiment_name",Json::string("SYNTHETIC_NOT_MEASURED")},{"created_at",Json::string(utcNow())}}));
        db.script("BEGIN IMMEDIATE");
        try{
            for(const auto& run:runs){
                const auto n=count(get(run,"measurementFrames"));
                auto method=str(run,"variant");need(n>0&&(method=="B0"||method=="P"),"Synthetic plan identity mismatch");
                if(method=="B0")++b0;else ++p;
                const auto profile=str(run,"profile");
                const auto name=str(run,"caseId");
                auto id=db.insert("runtime_runs",Json::record({
                    {"experiment_id",Json::number(exp)},{"run_name",Json::string(name)},{"method_code",Json::string(method)},
                    {"scenario_code",get(run,"scenario")},{"experiment_profile",Json::string(profile)},
                    {"measurement_mode",get(run,"measurementMode")},{"seed",get(run,"seed")},{"repetition_index",get(run,"repetition")},
                    {"summary_json_path",Json::string("SYNTHETIC_NOT_MEASURED")},{"frame_csv_path",Json::string("SYNTHETIC_NOT_MEASURED")},
                    {"requested_method_code",Json::string(method)},{"applied_method_code",Json::string(method)},{"observed_method_code",Json::string(method)},
                    {"validation_status",Json::string("synthetic")},{"real_measurement",Json::number(0)},{"is_valid",Json::number(0)},
                    {"sample_count",Json::number(n)},{"created_at",Json::string(utcNow())}}));
                // Use the actual runtime schema and the exact per-run frame budget.
                // All values are synthetic; unavailable metrics remain SQL NULL.
                db.script("WITH RECURSIVE series(n) AS (SELECT 0 UNION ALL SELECT n+1 FROM series WHERE n+1<"+std::to_string(n)+") "
                          "INSERT INTO runtime_frame_metrics(run_id,sample_index,source_frame_index,frame_ms,total_segment_group_count,synthetic_metric_count,final_position_hash) "
                          "SELECT "+std::to_string(id)+",n,n,12.5,508000,1,'18446744073709551614' FROM series;");
                total+=n;
            }
            need(total==906000&&b0==45&&p==45,"Synthetic formal frame budget mismatch");
            need(count(get(db.query("SELECT COUNT(*) AS n FROM runtime_frame_metrics").rows.at(0),"n"))==total,"Synthetic SQLite row count mismatch");
            need(db.query("SELECT r.run_id FROM runtime_runs r LEFT JOIN runtime_frame_metrics f ON r.run_id=f.run_id GROUP BY r.run_id HAVING COUNT(f.frame_metric_id)<>r.sample_count").rows.empty(),"Synthetic SQLite per-run frame count mismatch");
            need(db.query("PRAGMA foreign_key_check").rows.empty(),"Synthetic foreign key check failed");
            db.script("COMMIT");
        }catch(...){db.script("ROLLBACK");throw;}
        auto integrity=db.query("PRAGMA integrity_check").rows;
        need(integrity.size()==1&&integrity[0].object.begin()->second.scalar=="ok","Synthetic SQLite integrity check failed");
    }
    finalWorkbookExport(dbPath,workbook);
    const auto partDir=output/L"synthetic.xlsx.frames";
    auto index=read(partDir/L"index.json");
    const auto& parts=get(index,"parts").array;
    need(count(get(index,"rowCount"))==total&&parts.size()==37,"Synthetic workbook part count mismatch");
    std::uint64_t exported=0;
    for(const auto& part:parts){
        auto n=count(get(part,"row_count"));
        need(n>0&&n<=25000&&count(get(part,"first_row"))==exported+1&&count(get(part,"last_row"))==exported+n,"Synthetic workbook range mismatch");
        auto file=partDir/wide(str(part,"part"));need(sha256File(file)==str(part,"sha256"),"Synthetic workbook hash mismatch");
        exported+=n;
    }
    need(exported==total,"Synthetic workbook frame total mismatch");
    writeNewJson(output/L"result.json",Json::record({{"status",Json::string("PASS")},{"formalEvidence",Json::boolean(false)},{"syntheticRowCount",Json::number(total)},{"runCount",Json::number(runs.size())},{"partCount",Json::number(parts.size())},{"workbookSha256",Json::string(sha256File(workbook))},{"indexSha256",Json::string(sha256File(partDir/L"index.json"))}}));
}
void finalDatabaseSelfTest(const fs::path& schema,const fs::path& output){
    need(fs::create_directories(output),"Final DB fixture already exists");auto dir=output/L"case";fs::create_directory(dir);
    writeNewJson(dir/L"r_summary.json",parseJson(R"({"validationStatus":"quality_gate_failed","realMeasurement":true,"requestedMethodCode":"P","appliedMethodCode":"P","observedMethodCode":"P","sampleCount":1,"p95FrameMs":21.5,"seed":1,"repetitionIndex":0})"));
    writeNewFile(dir/L"r_frames.csv","sampleIndex,frameMilliseconds,availabilityMask,metricAvailabilityMask,falseStaticRate,collisionMissRate,finalPositionHash\n0,21.5,4160,0,0.1,0.2,18446744073709551614\n");
    writeNewFile(dir/L"r_telemetry.jsonl","{}\n");writeNewJson(dir/L"r_settings.json",parseJson(R"({"requested":{"width":1920},"applied":{"width":1920},"observed":{"width":1920}})"));writeNewJson(dir/L"r_environment.json",Json::record({}));writeNewJson(dir/L"r_validation.json",parseJson(R"({"evidenceIntegrityPassed":true,"qualityGatePassed":false})"));
    std::vector<Json> entries;for(auto& e:fs::directory_iterator(dir))entries.push_back(Json::record({{"path",Json::string(utf8(e.path().filename().wstring()))},{"sha256",Json::string(sha256File(e.path()))},{"sizeBytes",Json::number(fs::file_size(e.path()))}}));writeNewJson(dir/L"r_artifact_manifest.json",Json::record({{"artifacts",Json::list(entries)}}));
    NativeSqlite db(output/L"final.sqlite");initializeFinalDatabase(db,schema);
    auto meta=parseJson(R"({"experiment_name":"fixture","method_code":"P","scenario_code":"S01_Idle","asset_name":"asset","run_name":"r","operator_name":"fixture","notes":"fixture"})");
    importFinalRun(db,meta,dir,"r");auto rows=db.query("SELECT p95_frame_ms,quality_gate_passed FROM runtime_runs").rows;need(rows.size()==1&&str(rows[0],"p95_frame_ms")=="21.5"&&str(rows[0],"quality_gate_passed")=="0","Run mapping");
    auto frames=db.query("SELECT false_static_rate,collision_miss_rate,final_position_hash FROM runtime_frame_metrics").rows;need(frames.size()==1&&get(frames[0],"false_static_rate").kind==Json::Kind::Null&&get(frames[0],"collision_miss_rate").kind==Json::Kind::Null&&str(frames[0],"final_position_hash")=="18446744073709551614","Frame availability mapping");
    bool rejected=false;try{importFinalRun(db,meta,dir,"r");}catch(...){rejected=true;}need(rejected,"Duplicate evidence accepted");
    auto tampered=meta;tampered.object["run_name"]=Json::string("r2");writeNewFile(dir/L"bad.txt","bad");fs::remove(dir/L"r_frames.csv");writeNewFile(dir/L"r_frames.csv","sampleIndex,frameMilliseconds\n0,1\n");rejected=false;try{importFinalRun(db,tampered,dir,"r");}catch(...){rejected=true;}need(rejected,"Tampered evidence accepted");
    finalWorkbookExport(output/L"final.sqlite",output/L"formal.xlsx");need(fs::is_regular_file(output/L"formal.xlsx")&&fs::file_size(output/L"formal.xlsx")>1000,"Formal workbook export fixture failed");
    auto integrity=db.query("PRAGMA integrity_check").rows;need(integrity.size()==1&&integrity[0].object.begin()->second.scalar=="ok","SQLite integrity check failed");
    // Additional rows are synthetic CI fixtures, not research measurements.
    db.script("INSERT INTO runtime_frame_metrics(run_id,sample_index) SELECT run_id,1 FROM runtime_runs");
    finalWorkbookExport(output/L"final.sqlite",output/L"split.xlsx",1);
    auto index=read(output/L"split.xlsx.frames/index.json");need(count(get(index,"rowCount"))==2&&get(index,"parts").array.size()==2,"Raw-frame split regression");
    for(const auto& row:get(index,"parts").array){auto part=output/L"split.xlsx.frames"/wide(str(row,"part"));need(sha256File(part)==str(row,"sha256"),"Raw-frame part hash mismatch");}
}
}
