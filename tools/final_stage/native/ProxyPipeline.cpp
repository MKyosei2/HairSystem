#include "ProxyResearch.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
namespace experiment {
namespace {
using Rows=std::vector<Json>;
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k,const std::string& fallback=""){auto& v=get(j,k);return v.kind==Json::Kind::Null?fallback:v.scalar;}
void need(bool v,const std::string& m){if(!v)throw std::runtime_error(m);}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected proxy JSON object");return j;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
double number(const Json& j){need(j.kind==Json::Kind::Number||j.kind==Json::Kind::String,"Expected proxy number");double d=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),d);need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size()&&std::isfinite(d),"Invalid proxy number");return d;}
Json real(double d){char b[96];auto r=std::to_chars(b,b+sizeof(b),d);need(r.ec==std::errc{}&&std::isfinite(d),"Invalid numeric result");return parseJson(std::string_view(b,r.ptr-b));}
Json numeric(const std::string& s){auto v=number(Json::string(s));return real(v);}
Json record(std::initializer_list<std::pair<const std::string,Json>> rows){return Json::record(std::map<std::string,Json>(rows));}
fs::path requiredPath(const Json& cfg,const char* k,bool existing){auto s=str(cfg,k);need(!s.empty(),std::string("Missing ")+k);auto p=fs::absolute(fs::path(wide(s)));return existing?fs::canonical(p):p;}
Json validation(const std::string& text){
    auto first=trim(text);first=first.substr(0,first.find('\n'));for(auto& c:first)if(c=='|')c=' ';std::istringstream in(first);std::string token;std::map<std::string,Json> m;
    while(in>>token){auto pos=token.find('=');if(pos!=std::string::npos){try{m[token.substr(0,pos)]=numeric(token.substr(pos+1));}catch(...){throw std::runtime_error("Invalid validation field: "+token);}}}
    auto val=[&](const char* k,bool count){auto it=m.find(k);return it==m.end()?(count?Json::number(0):Json{}):it->second;};
    return record({{"valid",Json::number(first.rfind("valid",0)==0?1:0)},{"validation_info_count",val("info",true)},{"validation_warning_count",val("warnings",true)},{"validation_error_count",val("errors",true)},{"average_segment_length",val("avgSeg",false)},{"max_segment_length",val("maxSeg",false)}});
}
Rows readRows(const fs::path& p,bool teacher){
    auto a=parseCsv(readFile(p));need(a.size()>1,"Empty proxy CSV");std::set<std::string> cols(a[0].begin(),a[0].end());need(cols.size()==a[0].size(),"Duplicate proxy CSV column");
    if(!teacher)for(auto k:{"frame_index","frame_time_ms","active_cluster_count","penetration_count","max_penetration_depth_mm","visible_hair_ratio","gpu_memory_mb","cpu_memory_mb"})need(cols.count(k)!=0,"Missing proxy frame field");
    Rows r;for(std::size_t i=1;i<a.size();++i){need(a[i].size()==a[0].size(),"Proxy CSV row width");std::map<std::string,Json> row;for(std::size_t j=0;j<a[0].size();++j){auto& k=a[0][j];if(teacher&&(k=="scenario_code"||k=="external_contact_type"))row[k]=Json::string(a[i][j]);else row[k]=numeric(a[i][j]);}r.push_back(Json::record(row));}return r;
}
Json summary(const Json& metrics,const Json& runtime,const Json& val,const Json& cfg,bool research,const fs::path& mp,const fs::path& vp,const fs::path& fp){
    auto r=val;r.object["runtime_mode"]=Json::string(str(runtime,"runtimeMode","proxy"));
    for(auto kv:std::map<std::string,std::string>{{"strand_count","strandCount"},{"guide_count","guideCount"},{"follower_count","followerCount"},{"point_count","pointCount"},{"particles_per_strand","particlesPerStrand"},{"total_length","totalLength"},{"average_length","averageLength"},{"max_length","maxLength"},{"average_width","averageWidth"},{"average_follower_per_guide","averageFollowerPerGuide"}})r.object[kv.first]=get(metrics,kv.second);
    const std::set<std::string> overrides={"fps_60_ratio","frame_time_p95_ms","worst_frame_time_ms","peak_ram_mb","penetration_count_per_sec","max_penetration_depth_mm","silhouette_error","clump_preservation_score","edit_to_run_latency_ms"};
    for(auto kv:std::map<std::string,std::string>{{"frame_count","frameCount"},{"target_fps","targetFps"},{"fps_60_ratio","fps60Ratio"},{"frame_time_p95_ms","frameTimeP95Ms"},{"worst_frame_time_ms","worstFrameTimeMs"},{"peak_ram_mb","peakRamMb"},{"average_active_cluster_count","averageActiveClusterCount"},{"max_active_cluster_count","maxActiveClusterCount"},{"penetration_count_per_sec","penetrationCountPerSec"},{"max_penetration_depth_mm","maxPenetrationDepthMm"},{"silhouette_error","silhouetteError"},{"clump_preservation_score","clumpPreservationScore"},{"edit_to_run_latency_ms","editToRunLatencyMs"}}){auto v=get(runtime,kv.second);if(!research&&overrides.count(kv.first)&&get(cfg,kv.first).kind!=Json::Kind::Null)v=real(number(get(cfg,kv.first)));r.object[kv.first]=v;}
    r.object["metrics_json_path"]=path(mp);r.object["validation_json_path"]=path(vp);r.object["frame_metrics_csv_path"]=path(fp);return r;
}
std::uint64_t id(NativeSqlite& db,const std::string& table,const std::string& field,const std::string& code,const std::string& idName){auto r=db.query("SELECT "+idName+" FROM "+table+" WHERE "+field+"=?",{Json::string(code)});need(r.rows.size()==1,"Unknown proxy scenario/method");return std::stoull(get(r.rows[0],idName).scalar);}
void safeExperiment(const std::string& s){need(!s.empty()&&s.size()<=200&&s.find_first_of("\\/:*?\"<>|") == std::string::npos&&s!="."&&s!="..","Unsafe experiment name");}
}
int proxyPipeline(const Json& cfg,bool research){
    auto repo=requiredPath(cfg,"repo_root",true),dbPath=requiredPath(cfg,"db_path",false),output=requiredPath(cfg,"output_dir",false),asset=requiredPath(cfg,"asset_path",true),cli=requiredPath(cfg,"cli_path",true),git=requiredPath(cfg,"git",true);
    auto experimentName=str(cfg,"experiment_name"),scenario=str(cfg,"scenario_code"),method=str(cfg,"method_code");safeExperiment(experimentName);need(scenario.size()==2&&scenario[0]=='S'&&scenario[1]>='1'&&scenario[1]<='4'&&method.size()==1&&method[0]>='A'&&method[0]<='D',"Invalid proxy scenario or method");
    double frames=get(cfg,"frame_count").kind==Json::Kind::Null?240:number(get(cfg,"frame_count")),fps=get(cfg,"target_fps").kind==Json::Kind::Null?60:number(get(cfg,"target_fps"));need(frames>=1&&frames<=1000000&&std::floor(frames)==frames&&fps>=1&&fps<=1000,"Invalid proxy frame settings");
    need(fs::create_directories(output),"Proxy output directory must be fresh");
    auto logs=output/L"native_process_logs";fs::create_directory(logs);auto stem=asset.stem().wstring();auto file=[&](const wchar_t* suffix){return output/(stem+suffix);};
    auto mp=file(L"_metrics.json"),vp=file(L"_validation.txt"),rp=file(L"_phase1_runtime_summary.json"),fp=file(L"_frame_metrics.csv"),tc=file(L"_teacher.csv"),ts=file(L"_teacher_summary.json");
    auto created=utcNow();std::string stdoutText,stderrText;auto run=[&](const wchar_t* label,std::vector<std::wstring> args,bool allow4){auto folder=logs/label;auto p=runProcess({cli,repo,folder,std::move(args),1800000});stdoutText+=readFile(folder/L"stdout.log")+"\n";stderrText+=readFile(folder/L"stderr.log")+"\n";need(!p.timedOut&&(p.exitCode==0||(allow4&&p.exitCode==4)),"Proxy CLI failed: "+utf8(label)+" exit "+std::to_string(p.exitCode));return p.exitCode;};
    auto head=runProcess({git,repo,logs/L"source_commit",{L"rev-parse",L"HEAD"},30000});need(!head.timedOut&&head.exitCode==0,"Git identity failed");auto commit=trim(readFile(logs/L"source_commit/stdout.log"));need(commit.size()==40&&commit.find_first_not_of("0123456789abcdef")==std::string::npos,"Invalid Git identity");
    auto frameArg=std::to_wstring(static_cast<unsigned>(frames)),fpsArg=wide(real(fps).scalar);
    run(L"metrics",{L"metrics-json",asset.wstring(),mp.wstring()},false);
    auto validationCode=run(L"validation",{L"validate",asset.wstring(),vp.wstring()},true);
    auto runtimeCode=run(L"runtime",{L"phase1-proxy-run",asset.wstring(),rp.wstring(),fp.wstring(),wide(scenario),wide(method),frameArg,fpsArg},true);
    unsigned teacherCode=0;if(research)teacherCode=run(L"teacher",{L"teacher-export-proxy",asset.wstring(),tc.wstring(),ts.wstring(),wide(scenario),frameArg,fpsArg},true);
    auto metrics=read(mp),runtime=read(rp),val=validation(readFile(vp));auto frameRows=readRows(fp,false);need(!frameRows.empty(),"No proxy frames");
    auto sum=summary(metrics,runtime,val,cfg,research,mp,vp,fp);ProxyResearchData extra;if(research)extra=evaluateProxyResearch(readRows(tc,true),read(ts),metrics,method);
    NativeSqlite db(dbPath);initializePhaseDatabase(db,repo/L"tools/phase1/schema.sql");db.script("BEGIN IMMEDIATE");
    std::uint64_t runId=0;
    try{
        auto exp=Json::number(db.insert("experiments",record({{"experiment_name",Json::string(experimentName)},{"created_at",Json::string(created)},{"operator_name",Json::string(str(cfg,"operator_name"))},{"git_commit",Json::string(commit)},{"build_type",Json::string(str(cfg,"build_type","Debug"))},{"notes",Json::string(str(cfg,"notes"))}})));
        auto config=record({{"phase",Json::string(research?"phase2-7":"phase1")},{"runtime_mode",get(sum,"runtime_mode")},{"frame_count",Json::number(static_cast<unsigned>(frames))},{"target_fps",real(fps)},{"notes",Json::string(str(cfg,"notes"))},{"formalEvidence",Json::boolean(false)}});
        if(research)config.object["phase_stack"]=parseJson(R"(["phase1","phase2","phase3","phase4","phase5","phase6","phase7"])");
        for(auto k:{"fps_60_ratio","frame_time_p95_ms","worst_frame_time_ms","peak_ram_mb","penetration_count_per_sec","max_penetration_depth_mm","silhouette_error","clump_preservation_score","edit_to_run_latency_ms"})if(!research&&get(cfg,k).kind!=Json::Kind::Null)config.object[k]=get(cfg,k);
        runId=db.insert("runs",record({{"experiment_id",exp},{"scenario_id",Json::number(id(db,"scenarios","scenario_code",scenario,"scenario_id"))},{"method_id",Json::number(id(db,"methods","method_code",method,"method_id"))},{"asset_name",path(asset.filename())},{"asset_path",path(asset)},{"camera_setup",Json::string(str(cfg,"camera_setup","default"))},{"hardware_profile",Json::string(str(cfg,"hardware_profile","unknown"))},{"status",Json::string(validationCode||runtimeCode||teacherCode?"completed_with_validation_errors":"completed")},{"started_at",Json::string(created)},{"ended_at",Json::string(utcNow())},{"config_json",config},{"cli_stdout",Json::string(stdoutText)},{"cli_stderr",Json::string(stderrText)},{"notes",Json::string(str(cfg,"notes"))}}));
        Rows selected;for(auto& row:frameRows){std::map<std::string,Json> item{{"run_id",Json::number(runId)}};for(auto k:{"frame_index","frame_time_ms","active_cluster_count","penetration_count","max_penetration_depth_mm","visible_hair_ratio","gpu_memory_mb","cpu_memory_mb"})item[k]=get(row,k);selected.push_back(Json::record(item));}db.insertRows("metrics_frame",selected);
        if(research){auto info=proxyResearchPersist(db,runId,output,stem,extra,scenario,created);for(auto& kv:info.object)sum.object[kv.first]=kv.second;}
        sum.object["run_id"]=Json::number(runId);db.insert("metrics_summary",sum);db.script("COMMIT");
    }catch(...){db.script("ROLLBACK");throw;}
    auto name=experimentName;std::replace(name.begin(),name.end(),' ','_');auto workbook=output/(research?wide(name+"_phase7.xlsx"):L"phase1_experiment_log.xlsx");
    exportPhaseWorkbook(db,workbook);
    auto result=record({{"status",Json::string("ok")},{"formalEvidence",Json::boolean(false)},{"measurementClass",Json::string("proxy")},{"db_path",path(dbPath)},{"excel_path",path(workbook)},{"workbook_path",path(workbook)},{"metrics_path",path(mp)},{"validation_path",path(vp)},{"runtime_summary_path",path(rp)},{"frame_metrics_csv_path",path(fp)},{"frame_rows",Json::number(frameRows.size())},{"run_id",Json::number(runId)}});
    if(research){result.object["teacher_csv_path"]=path(tc);result.object["active_set_summary"]=extra.activeSummary;result.object["corrective_summary"]=extra.correctiveSummary;result.object["external_contact_summary"]=extra.externalSummary;for(auto k:{"prior_rmse","residual_rmse","full_model_rmse"})result.object[k]=get(sum,k);}
    writeNewJson(output/L"native_proxy_result.json",result);std::cout<<dumpJson(result)<<"\n";return 0;
}
void phaseWorkbookExport(const fs::path& dbPath,const fs::path& output){need(fs::is_regular_file(dbPath),"Existing phase database required");NativeSqlite db(dbPath);exportPhaseWorkbook(db,output);}
void proxyDatabaseSelfTest(const fs::path& repo,const fs::path& output){
    need(fs::create_directories(output),"Proxy fixture output exists");NativeSqlite db(output/L"phase.sqlite");initializePhaseDatabase(db,repo/L"tools/phase1/schema.sql");initializePhaseDatabase(db,repo/L"tools/phase1/schema.sql");
    need(db.query("SELECT * FROM scenarios").rows.size()==4&&db.query("SELECT * FROM methods").rows.size()==4,"Phase schema seeds");
    auto exp=Json::number(db.insert("experiments",record({{"experiment_name",Json::string("fixture ' 日本語")},{"created_at",Json::string("2026-01-01")}})));
    db.script("BEGIN IMMEDIATE");auto run=[&](const std::string& method,double p95){auto idv=Json::number(db.insert("runs",record({{"experiment_id",exp},{"scenario_id",Json::number(id(db,"scenarios","scenario_code","S1","scenario_id"))},{"method_id",Json::number(id(db,"methods","method_code",method,"method_id"))},{"asset_name",Json::string("fixture.hairbin")},{"status",Json::string("completed")}})));db.insert("metrics_summary",record({{"run_id",idv},{"runtime_mode",Json::string("proxy")},{"frame_time_p95_ms",real(p95)}}));db.insertRows("metrics_frame",{record({{"run_id",idv},{"frame_index",Json::number(0)},{"frame_time_ms",real(p95)}})});};
    run("A",20.);run("D",12.);db.script("COMMIT");
    bool rejected=false;try{db.insert("runs",record({{"experiment_id",Json::number(99999)},{"scenario_id",Json::number(1)},{"method_id",Json::number(1)}}));}catch(...){rejected=true;}need(rejected,"SQLite foreign key disabled");
    exportPhaseWorkbook(db,output/L"phase.xlsx");need(fs::file_size(output/L"phase.xlsx")>1000,"XLSX fixture absent");
}
}
