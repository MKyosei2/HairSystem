#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
constexpr const char* schema="hairgpu-local-debug-evidence-v4";
constexpr const char* evidence="diagnostic_debugger";
using Rows=std::vector<Json>;
const Json nil;
void need(bool b,const std::string& m){if(!b)throw std::runtime_error(m);}
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
bool yes(const Json& j,const std::string& k){return get(j,k).kind==Json::Kind::Bool&&str(j,k)=="true";}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
Json read(const fs::path& p){if(!fs::is_regular_file(p))return Json::record({});auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected JSON object");return j;}
Json real(double v){char b[96];auto r=std::to_chars(b,b+sizeof(b),v);need(std::isfinite(v)&&r.ec==std::errc{},"Invalid metric");return parseJson(std::string_view(b,r.ptr-b));}
std::optional<double> number(const Json& j){if(j.kind!=Json::Kind::String&&j.kind!=Json::Kind::Number)return {};auto s=trim(j.scalar);double v=0;auto r=std::from_chars(s.data(),s.data()+s.size(),v);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(v))return {};return v;}
double n(const Json& j,const std::string& k){return number(get(j,k)).value_or(0);}
std::vector<double> column(const Rows& r,const std::string& k,bool positive=false){std::vector<double> v;for(auto& row:r)if(auto x=number(get(row,k));x&&(!positive||*x>0))v.push_back(*x);return v;}
double mean(const std::vector<double>& v){return v.empty()?0:summarize(v,16.6667).mean;}
Json stats(const std::vector<double>& v){auto s=summarize(v,16.6667);auto metric=[&](double x){return v.empty()?Json{}:real(x);};return Json::record({{"count",Json::number(v.size())},{"minimum",metric(s.minimum)},{"mean",metric(s.mean)},{"median",metric(s.median)},{"p95",metric(s.p95)},{"p99",metric(s.p99)},{"maximum",metric(s.maximum)}});}
double frameTime(const Json& j){auto v=n(j,"renderFrameMilliseconds");return v>0?v:n(j,"frameMilliseconds");}
std::string phase(const Json& j){auto p=lower(trim(str(j,"capturePhase")));if(!p.empty())return p;return str(j,"isWarmup")=="0"?"measurement":str(j,"isWarmup")=="1"?"warmup":"";}
void replaceFile(const fs::path& p,std::string_view bytes){
    auto temp=p;temp+=L".native_tmp_"+std::to_wstring(GetCurrentProcessId());
    need(!fs::exists(temp),"Stale output temporary file: "+utf8(temp.wstring()));
    writeNewFile(temp,bytes);if(!MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::error_code ec;fs::remove(temp,ec);throw std::runtime_error("Atomic diagnostic output replacement failed");}
}
void write(const fs::path& p,const Json& j){replaceFile(p,dumpJson(j)+"\n");}
Rows csvRows(const std::vector<std::vector<std::string>>& table){
    need(!table.empty()&&!table[0].empty(),"CSV header absent");std::set<std::string> cols(table[0].begin(),table[0].end());need(cols.size()==table[0].size(),"Duplicate CSV column");Rows rows;
    for(std::size_t i=1;i<table.size();++i){need(table[i].size()==table[0].size(),"CSV row width mismatch");std::map<std::string,Json> r;for(std::size_t k=0;k<table[0].size();++k)r[table[0][k]]=Json::string(table[i][k]);rows.push_back(Json::record(r));}return rows;
}
Rows csv(const fs::path& p){return csvRows(parseCsv(readFile(p)));}
std::string tableBytes(const Rows& rows,const std::vector<std::string>& columns){
    std::vector<std::vector<std::string>> table{columns};for(auto& r:rows){std::vector<std::string> line;for(auto& c:columns)line.push_back(str(r,c));table.push_back(line);}return dumpCsv(table);
}
std::size_t recoverCsv(const fs::path& partial,const fs::path& final,const std::string& index,bool requireTiming){
    std::istringstream in(readFile(partial));std::string line;need(bool(std::getline(in,line)),"Partial CSV has no header");auto header=parseCsv(line);need(header.size()==1&&!header[0].empty(),"Invalid partial header");std::vector<std::vector<std::string>> table{header[0]};
    std::size_t dropped=0;while(std::getline(in,line)){try{auto v=parseCsv(line);if(v.size()!=1||v[0].size()!=table[0].size()){++dropped;continue;}auto j=csvRows({table[0],v[0]}).at(0);auto i=number(get(j,index));if(!i||*i<0||std::floor(*i)!=*i||(requireTiming&&frameTime(j)<=0)){++dropped;continue;}table.push_back(v[0]);}catch(...){++dropped;}}
    need(table.size()>1,"No complete partial CSV samples");auto bytes=dumpCsv(table);if(fs::exists(final))need(readFile(final)==bytes,"Conflicting final and recovered CSV");else writeNewFile(final,bytes);
    return table.size()-1;
}
void recoverJsonl(const fs::path& partial,const fs::path& final){
    std::istringstream in(readFile(partial));std::string line,bytes;bool first=true;
    while(std::getline(in,line)){if(first&&line.rfind("\xef\xbb\xbf",0)==0)line.erase(0,3);first=false;try{auto j=parseJson(line);if(j.kind==Json::Kind::Object)bytes+=dumpJson(j)+"\n";}catch(...){}}
    if(fs::exists(final))need(readFile(final)==bytes,"Conflicting final and recovered JSONL");else writeNewFile(final,bytes);
}
Rows perSecond(const Rows& frames){
    Rows result,current;double seconds=0,wall=0;std::string currentPhase;
    auto flush=[&](bool complete){
        if(current.empty())return;
        std::vector<double> timings;double ticks=0;bool bad=false;for(auto& j:current){if(frameTime(j)>0)timings.push_back(frameTime(j));ticks+=n(j,"simulationTicksThisFrame");bad=bad||n(j,"fatalFailure")!=0||n(j,"nanStateCount")!=0||n(j,"infiniteStateCount")!=0;}
        double duration=std::max(seconds,1e-6),fps=current.size()/duration,hz=ticks/duration;auto& last=current.back();auto dropped=column(current,"droppedSimulationMilliseconds");double end=dropped.empty()?0:dropped.back(),delta=dropped.empty()?0:std::max(0.,end-dropped.front());auto s=summarize(timings,16.6667);auto gpu=column(current,"gpuFrameMilliseconds",true);
        std::string status=bad?"invalid":hz<58||delta>1?"simulation_lag":fps<24?"below_24":fps<59?"realtime_24":"realtime_60";
        auto j=Json::record({{"secondIndex",Json::number(result.size()+1)},{"capturePhase",Json::string(currentPhase)},{"wallTimeStartSeconds",real(wall)},{"wallTimeEndSeconds",real(wall+duration)},{"durationSeconds",real(duration)},{"completeSecond",Json::number(complete?1:0)},{"frameCount",Json::number(current.size())},{"simulationTickCount",real(ticks)},{"renderFps",real(fps)},{"simulationHz",real(hz)},{"meanFrameMilliseconds",real(s.mean)},{"p95FrameMilliseconds",real(s.p95)},{"maxFrameMilliseconds",real(s.maximum)},{"gpuTimingCoverage",real(double(gpu.size())/current.size())},{"droppedSimulationMillisecondsDelta",real(delta)},{"droppedSimulationMillisecondsEnd",real(end)},{"realtimeStatus",Json::string(status)},{"evidenceClass",Json::string(evidence)}});
        for(auto kv:std::map<std::string,std::string>{{"meanCpuWorkMilliseconds","cpuFrameWorkMilliseconds"},{"meanSimulationMilliseconds","simulationMilliseconds"},{"meanGpuFrameMilliseconds","gpuFrameMilliseconds"},{"meanGpuSimulationMilliseconds","gpuSimulationMilliseconds"},{"meanGpuHairDrawMilliseconds","gpuHairDrawMilliseconds"},{"meanTotalHairGpuMilliseconds","totalHairGpuMilliseconds"},{"meanGpuThroughputFps","gpuThroughputFps"},{"meanStaticCachedGroupCount","staticCachedGroupCount"},{"meanStaticTransformedGroupCount","staticTransformedGroupCount"},{"meanDynamicGroupCount","dynamicGroupCount"},{"meanRepairRequiredGroupCount","repairRequiredGroupCount"}})j.object[kv.first]=real(mean(column(current,kv.second,kv.first.rfind("meanGpu",0)==0)));
        for(auto k:{"nanStateCount","infiniteStateCount","fatalFailure"})j.object[std::string(k)+"End"]=get(last,k);
        j.object["presentSyncInterval"]=get(last,"presentSyncInterval");
        for(auto kv:std::map<std::string,std::string>{{"maxFalseStaticRate","falseStaticRate"},{"maxBoundaryErrorMm","staticDynamicBoundaryMaxErrorMm"}}){auto v=column(current,kv.second);j.object[kv.first]=v.empty()?Json{}:real(*std::max_element(v.begin(),v.end()));}
        // Unavailable delta counters are left blank, not fabricated as zeros.
        for(auto k:{"collisionCandidateCount","collisionMissCount","wakeRequestGroupCount","repairAttemptCount","repairSuccessCount","stateTransitionCount","stateOscillationCount"}){auto v=column(current,k);j.object[std::string(k)+"Delta"]=v.size()<2?Json{}:real(std::max(0.,v.back()-v.front()));}
        result.push_back(j);wall+=duration;current.clear();seconds=0;
    };
    for(auto& frame:frames){double dt=std::max(0.,frameTime(frame))/1000.;auto p=phase(frame);if(!current.empty()&&(p!=currentPhase||(seconds+dt>1&&seconds>=.5)))flush(seconds>=.95);currentPhase=p;current.push_back(frame);seconds+=dt;}flush(seconds>=.95);return result;
}
std::string xml(std::string s){std::string r;for(char c:s){switch(c){case '&':r+="&amp;";break;case '<':r+="&lt;";break;case '>':r+="&gt;";break;case '"':r+="&quot;";break;default:r+=c;}}return r;}
using Series=std::vector<std::pair<std::string,std::vector<double>>>;
void graph(const fs::path& path,const std::string& title,const Series& series,bool bars=false){
    std::ostringstream s;s.imbue(std::locale::classic());s<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1000\" height=\"460\" viewBox=\"0 0 1000 460\"><rect width=\"1000\" height=\"460\" fill=\"white\"/><g font-family=\"sans-serif\" fill=\"#20242a\"><text x=\"40\" y=\"35\" font-size=\"20\">"<<xml(title)<<"</text>";
    double maxv=0;std::size_t maxn=1;for(auto& v:series){maxn=std::max(maxn,v.second.size());for(double d:v.second)maxv=std::max(maxv,d);}maxv=std::max(maxv,1e-9);
    for(unsigned i=0;i<=4;++i){auto y=360-70*i;s<<"<path d=\"M80 "<<y<<" H960\" stroke=\"#ddd\"/><text x=\"8\" y=\""<<y<<"\" font-size=\"12\">"<<std::setprecision(4)<<maxv*i/4<<"</text>";}
    const char* colors[]={"#285b95","#c65b27","#227a60","#8056a5","#606060"};
    for(std::size_t k=0;k<series.size();++k){auto& v=series[k];auto color=colors[k%5];if(bars){if(!v.second.empty()){auto x=85+870.*k/std::max<std::size_t>(1,series.size()),w=700./std::max<std::size_t>(1,series.size()),h=280*v.second[0]/maxv;s<<"<rect x=\""<<x<<"\" y=\""<<360-h<<"\" width=\""<<w<<"\" height=\""<<h<<"\" fill=\""<<color<<"\"/><text x=\""<<x<<"\" y=\""<<350-h<<"\" font-size=\"12\">"<<v.second[0]<<"</text>";}}
        else if(!v.second.empty()){auto step=std::max<std::size_t>(1,(v.second.size()+1199)/1200);s<<"<polyline fill=\"none\" stroke=\""<<color<<"\" stroke-width=\"1.5\" points=\"";for(std::size_t i=0;i<v.second.size();i+=step)s<<80+880.*i/std::max<std::size_t>(1,maxn-1)<<","<<360-280*v.second[i]/maxv<<" ";s<<"\"/>";}
        auto lx=40+230*(k%4),ly=395+23*(k/4);s<<"<text x=\""<<lx<<"\" y=\""<<ly<<"\" fill=\""<<color<<"\" font-size=\"12\">"<<xml(v.first)<<"</text>";
    }s<<"</g></svg>\n";replaceFile(path,s.str());
}
struct Handle{HANDLE h=nullptr;~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
struct Mutex{Handle h;bool locked=false;explicit Mutex(const fs::path& dir){auto key=wide(sha256Bytes(utf8(dir.wstring())));h.h=CreateMutexW(nullptr,FALSE,(L"Local\\HairSystemDebug_"+key).c_str());need(h.h!=nullptr,"Debug report mutex unavailable");auto w=WaitForSingleObject(h.h,600000);locked=w==WAIT_OBJECT_0||w==WAIT_ABANDONED;need(locked,"Debug report already active");}~Mutex(){if(locked)ReleaseMutex(h.h);}};
bool waitProcess(unsigned pid,unsigned seconds){
    need(pid!=GetCurrentProcessId(),"Cannot watch self");Handle h;h.h=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!h.h){need(GetLastError()==ERROR_INVALID_PARAMETER,"Cannot safely observe watched process");return true;}
    auto timeout=seconds?static_cast<DWORD>(std::min<std::uint64_t>(std::uint64_t(seconds)*1000,0xfffffffeull)):INFINITE;
    auto r=WaitForSingleObject(h.h,timeout);if(r==WAIT_TIMEOUT)return false;need(r==WAIT_OBJECT_0,"Failed waiting for Viewer");Sleep(350);return true;
}
fs::path gitExe(){
    for(auto key:{L"ProgramFiles",L"ProgramFiles(x86)",L"LOCALAPPDATA"}){wchar_t b[32768];auto size=GetEnvironmentVariableW(key,b,32768);if(size&&size<32768){auto p=fs::path(b)/(std::wstring_view(key)==L"LOCALAPPDATA"?L"Programs/Git/cmd/git.exe":L"Git/cmd/git.exe");if(fs::is_regular_file(p))return fs::canonical(p);}}
    wchar_t b[32768];auto n=SearchPathW(nullptr,L"git.exe",nullptr,32768,b,nullptr);return n&&n<32768&&fs::is_regular_file(b)?fs::canonical(b):fs::path{};
}
struct Git{
    fs::path exe,repo,logs;unsigned count=0;
    explicit Git(const fs::path& r,bool enabled=true):exe(enabled?gitExe():fs::path{}),repo(r){logs=fs::temp_directory_path()/(L"HairDebugGit_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));if(!exe.empty())need(fs::create_directory(logs),"Git log directory exists");}
    ~Git(){std::error_code e;if(!exe.empty())fs::remove_all(logs,e);}
    std::pair<unsigned,std::string> call(std::vector<std::wstring> a){if(exe.empty())return {127,"Git unavailable"};auto d=logs/std::to_wstring(++count);auto r=runProcess({exe,repo,d,std::move(a),120000});return {r.exitCode,trim(readFile(d/L"stdout.log")+"\n"+readFile(d/L"stderr.log"))};}
    Json metadata(){auto b=call({L"branch",L"--show-current"}),c=call({L"rev-parse",L"HEAD"}),o=call({L"remote",L"get-url",L"origin"}),s=call({L"status",L"--short"});return Json::record({{"gitAvailable",Json::boolean(!exe.empty())},{"gitExecutable",path(exe)},{"branch",Json::string(b.first?"":b.second)},{"commitBeforeDataCommit",Json::string(c.first?"":c.second)},{"origin",Json::string(o.first?"":o.second)},{"workingTreeDirty",s.first?Json{}:Json::boolean(!s.second.empty())},{"workingTreeChangeCount",s.first?Json{}:Json::number(s.second.empty()?0:1+std::count(s.second.begin(),s.second.end(),'\n'))}});}
};
std::wstring deliveryPath(const fs::path& repo,const fs::path& run){
    auto relative=run.lexically_relative(repo).generic_wstring();const std::wstring prefix=L"results/committed/local_debug/";need(relative.rfind(prefix,0)==0&&relative.size()>prefix.size(),"Refusing commit outside approved diagnostic directory");
    for(auto p=run;p!=repo;p=p.parent_path()){auto attr=GetFileAttributesW(p.c_str());need(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),"Refusing diagnostic reparse path");need(p!=p.parent_path(),"Invalid repository ancestry");}
    for(auto& e:fs::recursive_directory_iterator(run)){auto attr=GetFileAttributesW(e.path().c_str());need(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),"Refusing diagnostic reparse member");}return relative;
}
void hashes(const fs::path& run){
    std::vector<fs::path> files;for(auto& e:fs::directory_iterator(run))if(e.is_regular_file()&&e.path().filename()!=L"files.sha256"&&e.path().filename().wstring().find(L".native_tmp_")==std::wstring::npos)files.push_back(e.path());std::sort(files.begin(),files.end());std::string s;for(auto& p:files)s+=sha256File(p)+"  "+utf8(p.filename().wstring())+"\n";replaceFile(run/L"files.sha256",s);
}
int report(const fs::path& repo,const fs::path& run,const std::string& name,int exitCode,bool recover,bool commit,bool push,unsigned pid,unsigned seconds,bool gitEnabled){
    need(!name.empty()&&name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos,"Invalid diagnostic run name");need(!push||commit,"Push requires explicit auto-commit");need(fs::is_directory(run),"Diagnostic run directory missing");
    if(pid&&!waitProcess(pid,seconds)){return 4;}Mutex mutex(run);
    if(yes(read(run/L"postprocess_status.json"),"success"))return 0;
    auto file=[&](const wchar_t* suffix){return run/(wide(name)+suffix);};auto frames=file(L"_frames.csv"),partial=file(L"_frames.partial.csv"),jl=file(L"_frames.jsonl"),pj=file(L"_frames.partial.jsonl"),second=file(L"_per_second.csv"),ps=file(L"_per_second.partial.csv");
    if(pid)recover=recover||fs::is_regular_file(partial);
    try{
        auto state=read(run/L"run_state.json");Rows promoted;std::vector<fs::path> removeAfter;
        if(recover){
            if(fs::is_regular_file(partial)){recoverCsv(partial,frames,"sampleIndex",true);promoted.push_back(path(frames.filename()));removeAfter.push_back(partial);}
            if(fs::is_regular_file(pj)){recoverJsonl(pj,jl);promoted.push_back(path(jl.filename()));removeAfter.push_back(pj);}
            if(fs::is_regular_file(ps)){if(!fs::is_regular_file(second)){recoverCsv(ps,second,"secondIndex",false);promoted.push_back(path(second.filename()));removeAfter.push_back(ps);}else need(false,"Conflicting per-second streams");}
        }
        if(!fs::is_regular_file(frames)){state.object["status"]=Json::string("INTERRUPTED");state.object["exitMode"]=Json::string("visual_studio_stop_debugging_before_first_sample");state.object["formalEvidence"]=Json::boolean(false);state.object["capturedFrameCount"]=Json::number(0);write(run/L"run_state.json",state);throw std::runtime_error("No post-warmup frame capture");}
        auto rows=csv(frames);need(!rows.empty(),"Empty frame capture");Rows secondRows;if(fs::is_regular_file(second))secondRows=csv(second);else{secondRows=perSecond(rows);need(!secondRows.empty(),"No timing buckets");std::vector<std::string> columns;for(auto& kv:secondRows[0].object)columns.push_back(kv.first);writeNewFile(second,tableBytes(secondRows,columns));}
        Rows measure,secondMeasure;for(auto& r:rows)if(phase(r)=="measurement")measure.push_back(r);for(auto& r:secondRows)if(phase(r)=="measurement")secondMeasure.push_back(r);const auto& analysis=measure.empty()?rows:measure;const auto& sec=secondMeasure.empty()?secondRows:secondMeasure;
        state.object["schemaVersion"]=Json::string("hairgpu-local-debug-run-state-v1");state.object["status"]=Json::string(recover?"INTERRUPTED":"COMPLETE");state.object["exitMode"]=Json::string(recover?"visual_studio_stop_debugging":"normal_viewer_return");state.object["formalEvidence"]=Json::boolean(false);state.object["partialDataRecovered"]=Json::boolean(recover);state.object["capturedFrameCount"]=Json::number(rows.size());if(recover){state.object["recoveredAtUtc"]=Json::string(utcNow());state.object["promotedFiles"]=Json::list(promoted);}write(run/L"run_state.json",state);
        Git git(repo,gitEnabled);if(commit)deliveryPath(repo,run);
        auto summary=Json::record({{"schemaVersion",Json::string(schema)},{"evidenceClass",Json::string(evidence)},{"formalEvidence",Json::boolean(false)},{"warning",Json::string("Diagnostic only; not formal paper evidence.")},{"runName",Json::string(name)},{"viewerExitCode",parseJson(std::to_string(exitCode))},{"capturedFrameCount",Json::number(rows.size())},{"warmupFrameCount",Json::number(measure.empty()?0:rows.size()-measure.size())},{"measurementFrameCount",Json::number(analysis.size())},{"summaryUsesMeasurementPhase",Json::boolean(!measure.empty())},{"runState",state},{"interrupted",Json::boolean(recover)},{"partialDataRecovered",Json::boolean(recover)},{"perSecondSampleCount",Json::number(secondRows.size())},{"measurementPerSecondSampleCount",Json::number(sec.size())},{"perSecondSummaryUsesMeasurementPhase",Json::boolean(!secondMeasure.empty())},{"git",git.metadata()},{"captureContext",read(run/L"capture_context.json")},{"nativeSummary",read(file(L"_summary.json"))},{"nativeSettings",read(file(L"_settings.json"))}});
        for(auto kv:std::map<std::string,std::string>{{"frameMilliseconds","frameMilliseconds"},{"simulationMilliseconds","simulationMilliseconds"},{"gpuHairMilliseconds","gpuHairMilliseconds"},{"totalHairGpuMilliseconds","totalHairGpuMilliseconds"},{"fps","fps"},{"staticCachedGroups","staticCachedGroupCount"},{"staticTransformedGroups","staticTransformedGroupCount"},{"dynamicGroups","dynamicGroupCount"},{"repairRequiredGroups","repairRequiredGroupCount"}})summary.object[kv.first]=stats(column(analysis,kv.second));
        for(auto kv:std::map<std::string,std::string>{{"perSecondRenderFps","renderFps"},{"perSecondSimulationHz","simulationHz"},{"perSecondGpuThroughputFps","meanGpuThroughputFps"},{"perSecondDroppedSimulationMilliseconds","droppedSimulationMillisecondsDelta"}})summary.object[kv.first]=stats(column(sec,kv.second));
        for(auto kv:std::map<std::string,std::string>{{"maximumBoundaryErrorMm","staticDynamicBoundaryMaxErrorMm"},{"maximumFalseStaticRate","falseStaticRate"}}){auto v=column(analysis,kv.second);summary.object[kv.first]=v.empty()?Json{}:real(*std::max_element(v.begin(),v.end()));}
        auto gpu=column(analysis,"gpuHairMilliseconds",true);summary.object["gpuTimingNonzeroSampleCount"]=Json::number(gpu.size());summary.object["gpuTimingNonzeroCoverage"]=real(double(gpu.size())/analysis.size());
        std::map<std::string,std::uint64_t> counts;for(auto& r:sec)++counts[str(r,"realtimeStatus").empty()?"unknown":str(r,"realtimeStatus")];std::map<std::string,Json> statuses;for(auto& kv:counts)statuses[kv.first]=Json::number(kv.second);summary.object["perSecondRealtimeStatusCounts"]=Json::record(statuses);
        auto variant=lower(str(analysis[0],"variant"));bool metrics=false;for(auto k:{"staticCachedGroupCount","dynamicGroupCount","repairRequiredGroupCount","sharedPointConflictCount"})metrics=metrics||analysis[0].object.count(k)!=0;
        summary.object["novelty01Interpretation"]=Json::record({{"preNoveltyComparable",Json::boolean(variant.size()==2&&variant[0]=='b'&&variant[1]>='0'&&variant[1]<='8')},{"proposalComparable",Json::boolean(variant=="p")},{"pointLinePointGroupMetricsPresent",Json::boolean(metrics)}});
        graph(run/L"frame_time.svg","Frame and GPU time (diagnostic capture)",{{"frame ms",column(analysis,"frameMilliseconds")},{"simulation ms",column(analysis,"simulationMilliseconds")},{"GPU hair ms",column(analysis,"gpuHairMilliseconds")}});
        graph(run/L"per_second_realtime.svg","Per-second realtime status",{{"render FPS",column(sec,"renderFps")},{"simulation Hz",column(sec,"simulationHz")},{"GPU throughput FPS",column(sec,"meanGpuThroughputFps")}});
        graph(run/L"segment_group_state.svg","Segment-group state counts",{{"static cached",column(analysis,"staticCachedGroupCount")},{"static transformed",column(analysis,"staticTransformedGroupCount")},{"dynamic",column(analysis,"dynamicGroupCount")},{"repair required",column(analysis,"repairRequiredGroupCount")}});
        Series passes;for(auto kv:std::vector<std::pair<std::string,std::string>>{{"block classify","blockClassificationGpuMilliseconds"},{"group classify","groupClassificationGpuMilliseconds"},{"compaction","compactionGpuMilliseconds"},{"static transform","staticTransformGpuMilliseconds"},{"dynamic solve","dynamicSolveGpuMilliseconds"},{"boundary repair","boundaryRepairGpuMilliseconds"},{"watchdog","watchdogGpuMilliseconds"},{"follower reconstruction","followerReconstructionGpuMilliseconds"},{"hair draw","hairDrawGpuMilliseconds"}}){auto v=column(analysis,kv.second);if(!v.empty())passes.push_back({kv.first,{mean(v)}});}graph(run/L"gpu_pass_breakdown.svg","Mean GPU pass cost (ms)",passes,true);
        Rows metricsRows;std::ostringstream md;md<<"# HairSystem local debugger capture\n\n**Diagnostic evidence only (not formal).**\n\nRun: "<<name<<"\n\nFrames: "<<rows.size()<<"; measurement: "<<analysis.size()<<"; Viewer exit: "<<exitCode<<"\n\n| Metric | Mean | p95 | p99 | Maximum |\n|---|---:|---:|---:|---:|\n";
        for(auto k:{"frameMilliseconds","simulationMilliseconds","gpuHairMilliseconds","fps","staticCachedGroups","dynamicGroups","repairRequiredGroups","perSecondRenderFps","perSecondSimulationHz","perSecondGpuThroughputFps","perSecondDroppedSimulationMilliseconds"}){auto j=get(summary,k);j.object["metric"]=Json::string(k);metricsRows.push_back(j);md<<"| "<<k<<" | "<<str(j,"mean")<<" | "<<str(j,"p95")<<" | "<<str(j,"p99")<<" | "<<str(j,"maximum")<<" |\n";}
        md<<"\n## Graphs\n\n- [Frame timing](frame_time.svg)\n- [Realtime status](per_second_realtime.svg)\n- [Group state](segment_group_state.svg)\n- [GPU breakdown](gpu_pass_breakdown.svg)\n";
        replaceFile(run/L"summary_metrics.csv",tableBytes(metricsRows,{"metric","count","minimum","mean","median","p95","p99","maximum"}));replaceFile(run/L"report.md",md.str());write(run/L"run_manifest.json",summary);
        for(auto& p:removeAfter)need(fs::remove(p),"Could not retire recovered partial stream");
        write(run/L"postprocess_status.json",Json::record({{"schemaVersion",Json::string(schema)},{"success",Json::boolean(true)},{"recoveredPartial",Json::boolean(recover)},{"delivery",Json::record({{"requested",Json::boolean(commit)},{"pushRequested",Json::boolean(push)},{"gitAvailable",Json::boolean(!git.exe.empty())},{"state",Json::string(!commit?"not_requested":git.exe.empty()?"skipped_git_unavailable":"ready")}})}}));hashes(run);
        if(commit&&!git.exe.empty()){
            auto relative=deliveryPath(repo,run);auto add=git.call({L"add",L"-f",L"--",relative});need(add.first==0,"Git add failed: "+add.second);
            auto result=git.call({L"commit",L"--only",L"-m",L"data(local-debug): "+wide(name),L"--",relative});need(result.first==0||lower(result.second).find("nothing to commit")!=std::string::npos,"Git commit failed: "+result.second);
            if(push){auto branch=git.call({L"branch",L"--show-current"});need(branch.first==0&&!branch.second.empty(),"Refusing push on detached HEAD");auto r=git.call({L"push",L"origin",L"HEAD:refs/heads/"+wide(branch.second)});need(r.first==0,"Git push failed: "+r.second);}
        }return 0;
    }catch(const std::exception& e){if(yes(read(run/L"postprocess_status.json"),"success")){std::cerr<<"Diagnostic delivery failed: "<<e.what()<<"\n";return 2;}replaceFile(run/L"POSTPROCESS_ERROR.txt",std::string(e.what())+"\n");write(run/L"postprocess_status.json",Json::record({{"schemaVersion",Json::string(schema)},{"success",Json::boolean(false)},{"error",Json::string(e.what())}}));std::cerr<<e.what()<<"\n";return 2;}
}
}
int localDebugReport(const fs::path& repo,const fs::path& run,const std::string& name,int exitCode,bool recover,bool commit,bool push,unsigned pid,unsigned seconds){return report(fs::canonical(repo),fs::canonical(run),name,exitCode,recover,commit,push,pid,seconds,true);}
void localDebugSelfTest(const fs::path& ownExe){
    auto root=fs::temp_directory_path()/(L"HairLocalDebug_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Local debug test root");
    try{
        auto fixture=[&](const fs::path& dir,bool partial){fs::create_directories(dir);std::string data="sampleIndex,capturePhase,isWarmup,frameMilliseconds,renderFrameMilliseconds,simulationMilliseconds,fps,gpuHairMilliseconds,variant,simulationTicksThisFrame,staticCachedGroupCount\n";
            for(unsigned i=0;i<32;++i)data+=std::to_string(i)+(i<2?",warmup,1,":",measurement,0,")+"16.6,16.6,4,60,2,P,1,10\n";
            if(partial)data+="32,measurement,0,";
            writeNewFile(dir/(partial?L"local_debug_frames.partial.csv":L"local_debug_frames.csv"),data);writeNewJson(dir/L"run_state.json",Json::record({{"status",Json::string("RUNNING")}}));};
        auto normal=root/L"normal";fixture(normal,false);need(report(root,normal,"local_debug",0,false,false,false,0,0,false)==0,"Normal local-debug report");
        auto j=read(normal/L"run_manifest.json");need(str(j,"evidenceClass")==evidence&&!yes(j,"formalEvidence")&&str(j,"capturedFrameCount")=="32"&&str(j,"measurementFrameCount")=="30"&&yes(get(j,"novelty01Interpretation"),"proposalComparable"),"Diagnostic summary fixture");
        need(!yes(get(j,"git"),"gitAvailable")&&readFile(normal/L"files.sha256").find("postprocess_status.json")!=std::string::npos,"Missing Git and hash status fixture");
        for(auto p:{L"frame_time.svg",L"per_second_realtime.svg",L"segment_group_state.svg",L"gpu_pass_breakdown.svg",L"summary_metrics.csv",L"report.md"})need(fs::is_regular_file(normal/p),"Missing diagnostic artifact");
        auto interrupted=root/L"interrupted";fixture(interrupted,true);need(report(root,interrupted,"local_debug",143,true,false,false,0,0,false)==0,"Partial recovery fixture");need(str(read(interrupted/L"run_state.json"),"status")=="INTERRUPTED"&&str(read(interrupted/L"run_manifest.json"),"capturedFrameCount")=="32","Interrupted state fixture");
        auto outside=root/L"outside";fs::create_directory(outside);bool rejected=false;try{deliveryPath(normal,outside);}catch(...){rejected=true;}need(rejected,"Unapproved delivery path accepted");
        auto watched=root/L"watched";fixture(watched,true);std::wstring cmd=quoteWindowsArgument(ownExe.wstring())+L" --test-child-echo";std::vector<wchar_t> args(cmd.begin(),cmd.end());args.push_back(0);STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        need(CreateProcessW(ownExe.c_str(),args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&pi)!=0,"Watcher fixture process");Handle ph{pi.hProcess},th{pi.hThread};
        need(report(root,watched,"local_debug",143,false,false,false,pi.dwProcessId,5,false)==0,"Watcher finalization fixture");need(str(read(watched/L"run_state.json"),"status")=="INTERRUPTED","Watcher state fixture");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
void localDebugSourceContracts(const fs::path& repo){
    auto app=readFile(repo/L"apps/dx11_viewer/src/AppMain.cpp"),header=readFile(repo/L"apps/dx11_viewer/src/GpuHairViewer.h");auto parts=repo/L"apps/dx11_viewer/src/GpuHairViewer_parts";
    auto check=[&](const std::string& s,std::initializer_list<const char*> a){for(auto k:a)need(s.find(k)!=std::string::npos,std::string("Local debug source contract missing ")+k);};
    check(app,{"RecoverInterruptedLocalDebugRuns","PostprocessCompletedSuccessfully","WriteLatestRunPointer","latest_run.json","LaunchLocalDebugStopWatcher","CREATE_BREAKAWAY_FROM_JOB","--watch-pid","FinalizeLocalDebugStreaming","run_state.json","FindNativeLocalDebugReporter","--local-debug-report"});
    need(app.find("python.exe")==std::string::npos&&app.find("py.exe -3")==std::string::npos,"Viewer retained interpreter launch");
    check(header,{"m_localDebugWarmupFrames","m_localDebugCaptureFrames","m_localDebugPartialCsvPath","m_localDebugCsvStream","LocalDebugSecondAccumulator","m_localDebugPerSecondStream","m_localDebugMeasurementSampleCount","HAIRGPU_LOCAL_DEBUG_PER_SECOND_V3"});
    check(readFile(parts/L"10_phase1_telemetry_csv_jsonl_summary.inl"),{"HAIRGPU_F5_LOCAL_CAPTURE_CONFIG_V2","HAIRGPU_LOCAL_DEBUG_WARMUP_FRAMES","HAIRGPU_LOCAL_DEBUG_CAPTURE_FRAMES","EnsureLocalDebugStreamingInitialized()","HAIRGPU_LOCAL_DEBUG_PARTIAL_STREAM_V1","secondIndex,capturePhase,wallTimeStartSeconds","AppendLocalDebugPerSecondSample","FlushLocalDebugPerSecondBucket","m_localDebugRunDirectory / (runName + L\"_per_second.csv\")","FlushFileBuffers","sample.frameIntervalMilliseconds"});
    auto samples=readFile(parts/L"11_experiment_env_and_performance_sample.inl");check(samples,{"HAIRGPU_F5_LOCAL_CAPTURE_RANGE_V2","static_cast<uint64_t>(m_localDebugWarmupFrames)","static_cast<uint64_t>(m_localDebugCaptureFrames)","AppendLocalDebugSample(localDebugSample)"});need(samples.find("m_measuredFrameIndex < m_experimentCase.measurementFrames")==std::string::npos,"Local sample range");
    check(readFile(parts/L"15_shutdown_and_tail.inl"),{"bool GpuHairViewer::FinalizeLocalDebugStreaming()","std::filesystem::rename(partial, finalPath"});
    auto ignore=readFile(repo/L".gitignore");check(ignore,{"results/committed/local_debug/"});need(ignore.find("!results/committed/local_debug/**")==std::string::npos,"Diagnostic evidence ignore policy");std::cout<<"local_debug_native_contract: PASS\n";
}
}
