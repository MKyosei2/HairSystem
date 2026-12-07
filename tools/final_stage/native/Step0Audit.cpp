#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <set>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
bool yes(const Json& j,const std::string& k){return get(j,k).kind==Json::Kind::Bool&&str(j,k)=="true";}
void need(bool v,const char* m){if(!v)throw std::runtime_error(m);}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected JSON object");return j;}
std::optional<double> number(const Json& j){if(j.kind==Json::Kind::Bool)return j.scalar=="true"?1.:0.;if(j.kind!=Json::Kind::String&&j.kind!=Json::Kind::Number)return {};auto s=trim(j.scalar);double v=0;auto r=std::from_chars(s.data(),s.data()+s.size(),v);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(v))return {};return v;}
Json real(double v){char b[96];auto r=std::to_chars(b,b+sizeof(b),v);need(r.ec==std::errc{}&&std::isfinite(v),"Nonfinite statistic");return parseJson(std::string_view(b,r.ptr-b));}
std::optional<bool> flag(const Json& j){auto s=lower(trim(j.scalar));if(s=="true"||s=="yes"||s=="on")return true;if(s=="false"||s=="no"||s=="off")return false;auto n=number(j);return n?std::optional<bool>(*n!=0):std::nullopt;}
const std::vector<std::string> presets={"00_current","01_no_readback","02_no_self_collision","03_low_solver","04_no_debug_draw","05_render_light","06_simulation_light"};
const std::map<std::string,bool> requiredFlags={{"enableNoNoveltyBaseline",true},{"enableMicrotype",false},{"enableBudgetedPhysics",false},{"enableCertificateRender",false},{"enablePerStrandEdit",false},{"enableCBMA",false},{"enablePhysicsIslands",false},{"enableRodRepair",false},{"enableGpuResident",false}};
using Rows=std::vector<Json>;
std::vector<Json> issues(const std::vector<std::string>& a){Rows r;for(auto& s:a)r.push_back(Json::string(s));return r;}
fs::path find(const fs::path& dir,const std::wstring& suffix){
    std::vector<fs::path> paths;for(auto& e:fs::directory_iterator(dir)){auto s=e.path().filename().wstring();if(e.is_regular_file()&&s.size()>=suffix.size()&&s.substr(s.size()-suffix.size())==suffix)paths.push_back(e.path());}
    if(paths.empty())return {};need(paths.size()==1,"Ambiguous preset capture; do not mix runs");return paths[0];
}
Json validatePreset(const fs::path& dir,unsigned minimum){
    std::vector<std::string> errors;fs::path frame,summary;std::vector<double> values;std::map<std::string,Json> observed;std::map<std::string,std::uint64_t> bad={{"fatalFailure",0},{"nanStateCount",0},{"infiniteStateCount",0}};
    try{
        frame=find(dir,L"_frames.csv");if(frame.empty())errors.push_back("frames_csv_missing");
        else{
            auto data=parseCsv(readFile(frame));need(!data.empty(),"CSV header absent");std::map<std::string,std::size_t> cols;for(std::size_t k=0;k<data[0].size();++k)need(cols.emplace(data[0][k],k).second,"Duplicate CSV column");
            std::string time;for(auto k:{"frameMilliseconds","frame_ms","frameTimeMs"})if(cols.count(k)){time=k;break;}if(time.empty())errors.push_back("frame_time_column_missing");
            for(auto& kv:requiredFlags)if(!cols.count(kv.first))errors.push_back("baseline_flag_columns_missing:"+kv.first);
            for(auto& kv:bad)if(!cols.count(kv.first))errors.push_back("runtime_counter_missing:"+kv.first);
            for(std::size_t i=1;i<data.size();++i){
                need(data[i].size()==data[0].size(),"CSV row width mismatch");auto at=[&](const std::string& k){return cols.count(k)?Json::string(data[i][cols.at(k)]):Json{};};
                if(!time.empty()){auto v=number(at(time));if(v&&*v>0)values.push_back(*v);}
                for(auto& kv:bad)if(cols.count(kv.first)){auto v=number(at(kv.first));if(!v||*v<0||*v>4294967295.||std::floor(*v)!=*v){errors.push_back("runtime_counter_unreadable:"+kv.first);break;}kv.second+=static_cast<std::uint64_t>(*v);}
                for(auto& kv:requiredFlags)if(cols.count(kv.first)){auto v=flag(at(kv.first));if(i==1)observed[kv.first]=v?Json::boolean(*v):Json{};if(!v||*v!=kv.second){auto m="baseline_flag_mismatch:"+kv.first;if(std::find(errors.begin(),errors.end(),m)==errors.end())errors.push_back(m);}}
            }
        }
    }catch(const std::exception& e){errors.push_back("frames_csv_invalid:"+std::string(e.what()));}
    try{summary=find(dir,L"_summary.json");if(summary.empty())errors.push_back("summary_json_missing");else{auto j=read(summary);if(!yes(j,"realMeasurement"))errors.push_back("summary_not_real_measurement");auto status=lower(str(j,"validationStatus").empty()?str(j,"status"):str(j,"validationStatus"));if(status=="placeholder"||status=="pending"||status=="not_run"||status=="not-executed")errors.push_back("summary_status_"+status);}}
    catch(const std::exception& e){errors.push_back("summary_json_invalid:"+std::string(e.what()));}
    if(values.size()<minimum)errors.push_back("insufficient_positive_frames:"+std::to_string(values.size()));
    for(auto& kv:bad)if(kv.second)errors.push_back(kv.first+":"+std::to_string(kv.second));
    auto s=summarize(values,16.6667);auto metric=[&](double x){return values.empty()?Json{}:real(x);};
    return Json::record({{"preset",path(dir.filename())},{"valid",Json::boolean(errors.empty())},{"issues",Json::list(issues(errors))},{"frameCsv",path(frame)},{"summaryJson",path(summary)},{"positiveFrameCount",Json::number(values.size())},{"averageFrameMs",metric(s.mean)},{"p95FrameMs",metric(s.p95)},{"p99FrameMs",metric(s.p99)},{"worstFrameMs",metric(s.maximum)},{"frameBudgetOverrunRate",metric(s.overBudgetRate)},{"fatalFailureCount",Json::number(bad.at("fatalFailure"))},{"nanStateCount",Json::number(bad.at("nanStateCount"))},{"infiniteStateCount",Json::number(bad.at("infiniteStateCount"))},{"observedBaselineFlags",Json::record(observed)}});
}
std::string fmt(const Json& j,bool percent=false){auto v=number(j);if(!v)return "-";std::ostringstream s;s<<std::fixed<<std::setprecision(4)<<(*v*(percent?100:1));if(percent)s<<"%";return s.str();}
}
int step0Validate(const fs::path& input,unsigned minimum,const std::string& label){
    auto root=fs::canonical(input);need(minimum>0,"Minimum frames must be positive");Rows rows;std::vector<std::string> errors;
    for(auto& name:presets){auto dir=root/wide(name);auto r=fs::is_directory(dir)?validatePreset(dir,minimum):Json::record({{"preset",Json::string(name)},{"valid",Json::boolean(false)},{"issues",Json::list({Json::string("preset_directory_missing")})}});for(auto& e:get(r,"issues").array)errors.push_back(name+":"+e.scalar);rows.push_back(r);}
    for(auto p:{L"RESULT_REAL.md",L"RESULT_REAL.csv"})if(!fs::is_regular_file(root/p))errors.push_back(utf8(p)+"_missing");
    std::map<std::string,Json> flags;for(auto& kv:requiredFlags)flags[kv.first]=Json::boolean(kv.second);
    auto j=Json::record({{"schemaVersion",Json::string("prenovelty-step0-validation-v2")},{"label",Json::string(label)},{"runDirectory",path(root)},{"baselineMode",Json::string("B0_no_novelty_flags")},{"paperEvidenceEligible",Json::boolean(false)},{"minimumPositiveFramesPerPreset",Json::number(minimum)},{"requiredBaselineFlags",Json::record(flags)},{"valid",Json::boolean(errors.empty())},{"issues",Json::list(issues(errors))},{"presets",Json::list(rows)}});
    std::ostringstream md;md<<"# Pre-Novelty Baseline Validation\n\n- Label: "<<label<<"\n- Status: **"<<(errors.empty()?"PASS":"FAIL")<<"**\n- Evidence: development only\n\n| Preset | Status | Frames | Avg ms | p95 ms | p99 ms | Overrun |\n|---|---|---:|---:|---:|---:|---:|\n";
    for(auto& r:rows)md<<"| "<<str(r,"preset")<<" | "<<(yes(r,"valid")?"PASS":"FAIL")<<" | "<<str(r,"positiveFrameCount")<<" | "<<fmt(get(r,"averageFrameMs"))<<" | "<<fmt(get(r,"p95FrameMs"))<<" | "<<fmt(get(r,"p99FrameMs"))<<" | "<<fmt(get(r,"frameBudgetOverrunRate"),true)<<" |\n";
    if(!errors.empty()){md<<"\n## Issues\n";for(auto& e:errors)md<<"- "<<e<<"\n";}
    need(!fs::exists(root/L"PRENOVELTY_VALIDATION.json")&&!fs::exists(root/L"PRENOVELTY_VALIDATION.md"),"Validation already exists");writeNewFile(root/L"PRENOVELTY_VALIDATION.md",md.str());writeNewJson(root/L"PRENOVELTY_VALIDATION.json",j);return errors.empty()?0:2;
}
int step0Aggregate(const fs::path& list,const fs::path& output){
    auto bytes=readFile(list);if(bytes.rfind("\xef\xbb\xbf",0)==0)bytes.erase(0,3);std::istringstream input(bytes);std::string line;Rows runs,rows;std::set<fs::path> seen;
    while(std::getline(input,line)){line=trim(line);if(line.empty())continue;auto dir=fs::weakly_canonical(fs::absolute(fs::path(wide(line))));need(seen.insert(dir).second,"Duplicate Step0 run directory");try{auto j=read(dir/L"PRENOVELTY_VALIDATION.json");need(str(j,"schemaVersion")=="prenovelty-step0-validation-v2"&&str(j,"paperEvidenceEligible")=="false","Invalid validation schema");runs.push_back(j);}catch(const std::exception& e){runs.push_back(Json::record({{"runDirectory",path(dir)},{"valid",Json::boolean(false)},{"issues",Json::list({Json::string(e.what())})},{"presets",Json::list({})}}));}}
    for(auto& name:presets){std::vector<double> avg,p99;unsigned count=0,valid=0;for(auto& run:runs)for(auto& r:get(run,"presets").array)if(str(r,"preset")==name){++count;if(yes(r,"valid"))++valid;auto a=number(get(r,"averageFrameMs")),b=number(get(r,"p99FrameMs"));if(a)avg.push_back(*a);if(b)p99.push_back(*b);}
        rows.push_back(Json::record({{"preset",Json::string(name)},{"runCount",Json::number(count)},{"validRunCount",Json::number(valid)},{"meanAverageFrameMs",avg.empty()?Json{}:real(summarize(avg,16.6667).mean)},{"meanP99FrameMs",p99.empty()?Json{}:real(summarize(p99,16.6667).mean)}}));}
    auto count=std::count_if(runs.begin(),runs.end(),[](const Json& r){return yes(r,"valid");});bool valid=!runs.empty()&&static_cast<std::size_t>(count)==runs.size();
    auto j=Json::record({{"schemaVersion",Json::string("prenovelty-step0-session-v2")},{"baselineMode",Json::string("B0_no_novelty_flags")},{"paperEvidenceEligible",Json::boolean(false)},{"runCount",Json::number(runs.size())},{"validRunCount",Json::number(count)},{"valid",Json::boolean(valid)},{"runs",Json::list(runs)},{"presetAggregate",Json::list(rows)}});
    fs::create_directories(output);auto p=output/L"PRENOVELTY_SESSION_SUMMARY.json",c=output/L"PRENOVELTY_SESSION_SUMMARY.csv";need(!fs::exists(p)&&!fs::exists(c),"Session report exists");
    std::vector<std::vector<std::string>> table{{"preset","runCount","validRunCount","meanAverageFrameMs","meanP99FrameMs"}};for(auto& r:rows){std::vector<std::string> a;for(auto& k:table[0])a.push_back(str(r,k));table.push_back(a);}writeNewFile(c,dumpCsv(table));writeNewJson(p,j);return valid?0:2;
}
void step0SelfTest(){
    auto root=fs::temp_directory_path()/(L"HairStep0Test_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Step0 fixture directory");
    try{auto run=root/L"run";fs::create_directory(run);writeNewFile(run/L"RESULT_REAL.md","synthetic");writeNewFile(run/L"RESULT_REAL.csv","synthetic");
        for(auto& name:presets){auto d=run/wide(name);fs::create_directory(d);std::vector<std::string> head={"frameMilliseconds","fatalFailure","nanStateCount","infiniteStateCount"},r={"12","0","0","0"};for(auto& kv:requiredFlags){head.push_back(kv.first);r.push_back(kv.second?"1":"0");}writeNewFile(d/L"x_frames.csv",dumpCsv({head,r,r}));writeNewFile(d/L"x_summary.json",R"({"realMeasurement":true,"status":"completed"})");}
        need(step0Validate(run,2,"synthetic")==0,"Step0 positive fixture");writeNewFile(root/L"list.txt",utf8(run.wstring())+"\n");need(step0Aggregate(root/L"list.txt",root/L"aggregate")==0,"Step0 aggregate fixture");
        auto bad=root/L"bad";fs::create_directory(bad);need(step0Validate(bad,2,"synthetic missing")==2,"Missing Step0 accepted");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
