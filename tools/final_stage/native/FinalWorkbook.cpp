#include "NativeSqlite.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>
namespace experiment {
namespace {
const Json nil;
using Rows=std::vector<Json>;using Columns=std::vector<std::string>;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
Json real(double d){char b[96];auto r=std::to_chars(b,b+sizeof(b),d);need(std::isfinite(d)&&r.ec==std::errc{},"Invalid comparison number");return parseJson(std::string_view(b,r.ptr-b));}
bool exists(NativeSqlite& db,const std::string& table){return !db.query("SELECT name FROM sqlite_master WHERE type='table' AND name=?",{Json::string(table)}).rows.empty();}
SqlRows optionalTable(NativeSqlite& db,const std::string& table,const std::string& order){if(!exists(db,table))return {};return db.query("SELECT * FROM "+table+" ORDER BY "+order);}
SqlRows projection(const SqlRows& input,const Columns& cols){SqlRows out;out.columns=cols;for(auto& r:input.rows){std::map<std::string,Json> row;for(auto& k:cols)row[k]=get(r,k);out.rows.push_back(Json::record(row));}return out;}
const Columns metrics={"avg_frame_ms","avg_p95_frame_ms","avg_p99_frame_ms","avg_hair_gpu_ms","avg_sixty_fps_ratio","avg_false_static_rate","avg_predictive_wake_recall","avg_repair_verified_success_rate","avg_collision_miss_rate","avg_state_oscillation_rate","avg_max_boundary_error_mm"};
SqlRows compare(const SqlRows& input,const std::string& method,const std::string& base){
    SqlRows result;result.columns={"scenario_code","method_code","baseline_method_code"};for(auto& m:metrics)for(auto prefix:{"method_","baseline_","delta_"})result.columns.push_back(prefix+m);
    std::map<std::pair<std::string,std::string>,Json> lookup;std::set<std::string> scenarios;
    for(auto& row:input.rows){auto s=str(row,"scenario_code");scenarios.insert(s);lookup[{s,str(row,"method_code")}]=row;}
    for(auto& s:scenarios){auto t=lookup.find({s,method}),b=lookup.find({s,base});if(t==lookup.end()||b==lookup.end())continue;std::map<std::string,Json> r={{"scenario_code",Json::string(s)},{"method_code",Json::string(method)},{"baseline_method_code",Json::string(base)}};
        for(auto& m:metrics){auto a=get(t->second,m),c=get(b->second,m);r["method_"+m]=a;r["baseline_"+m]=c;r["delta_"+m]=(a.kind==Json::Kind::Number&&c.kind==Json::Kind::Number)?real(std::stod(a.scalar)-std::stod(c.scalar)):Json{};}result.rows.push_back(Json::record(r));}
    return result;
}
SqlRows validity(const SqlRows& input){
    SqlRows result;result.columns={"run_name","method_identity","validation_status","real_measurement","thermal_evidence_available","thermal_valid","environment_valid","metric_coverage_valid","ground_truth_valid","determinism_valid","long_run_valid","manifest_present","canonical_hash_present","result_manifest_hash_present","gpu_timing_coverage","same_frame_readback_count","synthetic_metric_count","fatal_runtime_failure_count"};
    for(auto& row:input.rows){std::map<std::string,Json> r;auto pass=[](bool b){return Json::string(b?"PASS":"FAIL");};auto m=str(row,"method_code");
        r["method_identity"]=pass(!m.empty()&&m==str(row,"requested_method_code")&&m==str(row,"applied_method_code")&&m==str(row,"observed_method_code"));
        for(auto k:{"run_name","validation_status","gpu_timing_coverage","same_frame_readback_count","synthetic_metric_count","fatal_runtime_failure_count"})r[k]=get(row,k);
        for(auto k:{"real_measurement","thermal_evidence_available","thermal_valid","environment_valid","ground_truth_valid","determinism_valid","long_run_valid"})r[k]=get(row,k).kind==Json::Kind::Null?Json::string("N/A"):pass(str(row,k)=="1");
        r["metric_coverage_valid"]=pass(str(row,"required_metric_coverage_valid")=="1");
        for(auto kv:std::map<std::string,std::string>{{"manifest_present","manifest_json_path"},{"canonical_hash_present","canonical_result_sha256"},{"result_manifest_hash_present","result_manifest_sha256"}})r[kv.first]=pass(!str(row,kv.second).empty());
        result.rows.push_back(Json::record(r));}
    return result;
}
}
void finalWorkbookExport(const fs::path& dbPath,const fs::path& output,std::size_t framePartRows){
    need(framePartRows>0&&framePartRows<=25000,"Raw frame part size out of range");
    need(!fs::exists(output),"Workbook output already exists");
    fs::create_directories(fs::absolute(output).parent_path());
    need(fs::is_regular_file(dbPath),"Final evidence database missing");NativeSqlite db(dbPath);need(exists(db,"runtime_runs"),"Final database runtime_runs missing");db.script("BEGIN");
    try{
        std::vector<std::pair<std::string,SqlRows>> sheets;auto summary=db.query(R"SQL(SELECT COUNT(*) AS run_count, COUNT(DISTINCT method_code) AS method_count, COUNT(DISTINCT scenario_code) AS scenario_count, MIN(created_at) AS first_created_at, MAX(created_at) AS last_created_at, AVG(avg_frame_ms) AS avg_frame_ms, AVG(p95_frame_ms) AS avg_p95_frame_ms, AVG(p99_frame_ms) AS avg_p99_frame_ms, AVG(avg_hair_gpu_ms) AS avg_hair_gpu_ms, AVG(avg_fps) AS avg_fps, AVG(sixty_fps_ratio) AS avg_sixty_fps_ratio, AVG(false_static_rate) AS avg_false_static_rate, AVG(predictive_wake_recall) AS avg_predictive_wake_recall, AVG(repair_verified_success_rate) AS avg_repair_verified_success_rate, AVG(collision_miss_rate) AS avg_collision_miss_rate FROM runtime_runs WHERE is_valid=1)SQL");SqlRows summaryRows;summaryRows.columns={"metric","value"};
        if(!summary.rows.empty())for(auto& k:summary.columns)summaryRows.rows.push_back(Json::record({{"metric",Json::string(k)},{"value",get(summary.rows[0],k)}}));sheets.push_back({"FormalRunSummary",summaryRows});
        auto runRows=db.query("SELECT * FROM runtime_runs ORDER BY run_id"),comparison=db.query(R"SQL(SELECT method_code, scenario_code, COUNT(*) AS run_count, AVG(avg_frame_ms) AS avg_frame_ms, AVG(p95_frame_ms) AS avg_p95_frame_ms, AVG(p99_frame_ms) AS avg_p99_frame_ms, AVG(worst_frame_ms) AS avg_worst_frame_ms, AVG(avg_hair_gpu_ms) AS avg_hair_gpu_ms, AVG(avg_fps) AS avg_fps, AVG(sixty_fps_ratio) AS avg_sixty_fps_ratio, AVG(false_static_rate) AS avg_false_static_rate, AVG(predictive_wake_recall) AS avg_predictive_wake_recall, AVG(repair_verified_success_rate) AS avg_repair_verified_success_rate, AVG(collision_miss_rate) AS avg_collision_miss_rate, AVG(state_oscillation_rate) AS avg_state_oscillation_rate, AVG(max_boundary_error_mm) AS avg_max_boundary_error_mm, AVG(avg_edit_locality) AS avg_edit_locality, AVG(avg_boundary_naturalness) AS avg_boundary_naturalness, AVG(avg_edit_to_run_latency_ms) AS avg_edit_to_run_latency_ms, AVG(avg_penetration_per_sec) AS avg_penetration_per_sec FROM runtime_runs WHERE is_valid=1 GROUP BY method_code, scenario_code ORDER BY method_code, scenario_code)SQL");
        sheets.push_back({"MethodComparison",db.query(R"SQL(SELECT method_code, COUNT(*) AS run_count, AVG(avg_frame_ms) AS avg_frame_ms, AVG(p95_frame_ms) AS avg_p95_frame_ms, AVG(p99_frame_ms) AS avg_p99_frame_ms, AVG(avg_hair_gpu_ms) AS avg_hair_gpu_ms, AVG(avg_fps) AS avg_fps, AVG(sixty_fps_ratio) AS avg_sixty_fps_ratio, AVG(false_static_rate) AS avg_false_static_rate, AVG(predictive_wake_recall) AS avg_predictive_wake_recall, AVG(repair_verified_success_rate) AS avg_repair_verified_success_rate, AVG(collision_miss_rate) AS avg_collision_miss_rate FROM runtime_runs WHERE is_valid=1 GROUP BY method_code ORDER BY method_code)SQL")});sheets.push_back({"ScenarioSummary",db.query(R"SQL(SELECT scenario_code, COUNT(*) AS run_count, AVG(avg_frame_ms) AS avg_frame_ms, AVG(p95_frame_ms) AS avg_p95_frame_ms, AVG(p99_frame_ms) AS avg_p99_frame_ms, AVG(worst_frame_ms) AS avg_worst_frame_ms, AVG(avg_hair_gpu_ms) AS avg_hair_gpu_ms, AVG(avg_fps) AS avg_fps, AVG(sixty_fps_ratio) AS avg_sixty_fps_ratio, AVG(false_static_rate) AS avg_false_static_rate, AVG(predictive_wake_recall) AS avg_predictive_wake_recall, AVG(repair_verified_success_rate) AS avg_repair_verified_success_rate, AVG(collision_miss_rate) AS avg_collision_miss_rate, AVG(state_oscillation_rate) AS avg_state_oscillation_rate, AVG(max_boundary_error_mm) AS avg_max_boundary_error_mm FROM runtime_runs WHERE is_valid=1 GROUP BY scenario_code ORDER BY scenario_code)SQL")});
        for(auto kv:std::vector<std::pair<std::string,std::string>>{{"B8_Representation","B8"},{"B6_Performance","B6"},{"B0_QualityReference","B0"}})sheets.push_back({kv.first,compare(comparison,"P",kv.second)});
        sheets.push_back({"FormalValidity",validity(runRows)});sheets.push_back({"RawRuns",runRows});if(exists(db,"runtime_frame_metrics")){
            auto total=std::stoull(str(db.query("SELECT COUNT(*) AS n FROM runtime_frame_metrics").rows.at(0),"n"));
            const std::string select="SELECT * FROM runtime_frame_metrics ORDER BY run_id, sample_index";
            if(total<=framePartRows)sheets.push_back({"RawFrames",db.streamRows(select,{},static_cast<std::size_t>(total))});
            else{
                auto parts=fs::absolute(output);parts+=L".frames";need(fs::create_directory(parts),"Raw-frame part directory already exists");
                SqlRows index;index.columns={"part","relative_path","first_row","last_row","row_count","sha256"};std::vector<Json> manifest;std::uint64_t exported=0;
                while(exported<total){
                    auto count=static_cast<std::size_t>(std::min<std::uint64_t>(framePartRows,total-exported));
                    auto name="frames_"+std::to_string(index.rows.size()+1)+".xlsx";auto target=parts/wide(name);
                    auto page=db.streamRows(select+" LIMIT ? OFFSET ?",{Json::number(count),Json::number(exported)},count);
                    writeNativeWorkbook(target,{{"RawFrames",std::move(page)}});
                    auto row=Json::record({{"part",Json::string(name)},{"relative_path",Json::string(utf8(parts.filename().wstring())+"/"+name)},{"first_row",Json::number(exported+1)},{"last_row",Json::number(exported+count)},{"row_count",Json::number(count)},{"sha256",Json::string(sha256File(target))}});
                    index.rows.push_back(row);manifest.push_back(row);exported+=count;
                }
                need(exported==total,"Raw-frame export count mismatch");
                writeNewJson(parts/L"index.json",Json::record({{"schema",Json::string("native-raw-frame-parts-v1")},{"rowCount",Json::number(total)},{"parts",Json::list(manifest)}}));
                sheets.push_back({"RawFrameIndex",std::move(index)});
            }
        }else sheets.push_back({"RawFrames",SqlRows{}});
        for(auto row:std::vector<Columns>{{"Artifacts","run_artifacts","run_id, artifact_id"},{"DerivedMetrics","derived_metrics","run_id, derived_metric_id"},{"ScenarioCoverage","scenario_coverage","suite_name, scenario_code, required_method_code"},{"HypothesisChecks","hypothesis_checks","suite_name, hypothesis_id, check_id"},{"UserTasks","user_task_results","task_result_id"}})sheets.push_back({row[0],optionalTable(db,row[1],row[2])});
        SqlRows user;if(exists(db,"user_task_results")){auto cols=db.query("PRAGMA table_info(user_task_results)");std::set<std::string> present;for(auto& r:cols.rows)present.insert(str(r,"name"));bool valid=true;for(auto k:{"method_code","completion_seconds","redo_count","unintended_change_score","satisfaction_score"})valid=valid&&present.count(k);if(valid)user=db.query(R"SQL(SELECT method_code, COUNT(*) AS task_count, AVG(completion_seconds) AS avg_completion_seconds, AVG(redo_count) AS avg_redo_count, AVG(unintended_change_score) AS avg_unintended_change_score, AVG(satisfaction_score) AS avg_satisfaction_score FROM user_task_results GROUP BY method_code ORDER BY method_code)SQL");}sheets.push_back({"UserTaskSummary",user});
        for(auto kv:std::vector<std::pair<std::string,Columns>>{
            {"FalseStaticAnalysis",{"run_name","method_code","scenario_code","false_static_rate"}},
            {"WakeAnalysis",{"run_name","method_code","scenario_code","predictive_wake_precision","predictive_wake_recall"}},
            {"RepairAnalysis",{"run_name","method_code","scenario_code","repair_execution_success_rate","repair_verified_success_rate","repair_recurrence_rate"}},
            {"BoundaryAnalysis",{"run_name","method_code","scenario_code","max_boundary_error_mm"}},
            {"GroundTruth",{"run_name","method_code","scenario_code","ground_truth_valid","false_static_rate","collision_miss_rate","max_boundary_error_mm","avg_penetration_per_sec"}},
            {"GpuPassTiming",{"run_name","method_code","scenario_code","avg_hair_gpu_ms","p95_hair_gpu_ms","p99_hair_gpu_ms","gpu_timing_coverage"}},
            {"HardwareEnvironment",{"run_name","hardware_profile","gpu_name","gpu_driver","gpu_vendor_id","gpu_device_id","dedicated_vram_mb","cpu_name","power_scheme","thermal_evidence_available","thermal_valid","environment_valid"}},
            {"LongRun",{"run_name","method_code","scenario_code","measurement_mode","long_run_valid","peak_vram_mb","peak_ram_mb","vram_slope_mb_per_min","ram_slope_mb_per_min","p99_degradation_ratio","query_unresolved_slope"}},
            {"Determinism",{"run_name","method_code","scenario_code","seed","repetition_index","determinism_valid","decision_sequence_sha256","state_sequence_sha256","compaction_sequence_sha256","final_position_sha256"}},
            {"ArtifactIntegrity",{"run_name","manifest_json_path","result_manifest_sha256","canonical_result_sha256","summary_sha256","frame_csv_sha256","frame_jsonl_sha256","settings_json_sha256","environment_json_sha256","validation_json_sha256"}}})sheets.push_back({kv.first,projection(runRows,kv.second)});
        SqlRows invalid;invalid.columns=runRows.columns;for(auto& row:runRows.rows)if(str(row,"validation_status")!="complete_valid"||str(row,"is_valid")!="1")invalid.rows.push_back(row);sheets.push_back({"InvalidRuns",invalid});
        writeNativeWorkbook(output,sheets);db.script("COMMIT");
    }catch(...){db.script("ROLLBACK");throw;}
}
}
