#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <iostream>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace completion {
using Rows=std::vector<Json>;
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
void need(bool ok,const std::string& m){if(!ok)throw std::runtime_error(m);}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \t\r\n");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected JSON object: "+utf8(p.wstring()));return j;}
Json real(double v){char b[96];auto r=std::to_chars(b,b+sizeof(b),v);need(std::isfinite(v)&&r.ec==std::errc{},"Nonfinite result");return parseJson(std::string_view(b,r.ptr-b));}
std::optional<double> num(const Json& j){if(j.kind==Json::Kind::Bool)return j.scalar=="true"?1.:0.;if(j.kind!=Json::Kind::String&&j.kind!=Json::Kind::Number)return {};auto s=trim(j.scalar);if(!s.empty()&&s[0]=='+')s.erase(0,1);double x=0;auto r=std::from_chars(s.data(),s.data()+s.size(),x);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(x))return {};return x;}
long long integer(const Json& j,long long fallback=0){auto x=num(j);return x&&*x>=-9223372036854775808.&&*x<9223372036854775808.?static_cast<long long>(*x):fallback;}
bool truth(const Json& j){return j.kind==Json::Kind::Bool&&j.scalar=="true";}
bool ends(const std::string& s,const std::string& e){return s.size()>=e.size()&&s.compare(s.size()-e.size(),e.size(),e)==0;}
fs::path resolve(const fs::path& config,const Json& value){need(value.kind==Json::Kind::String&&!value.scalar.empty(),"Configured path missing");auto p=fs::path(wide(value.scalar));return fs::weakly_canonical(p.is_absolute()?p:config.parent_path()/p);}
Json issue(std::string code,std::string message,Json expected={},Json observed={},std::string run={}){auto j=Json::record({{"code",Json::string(code)},{"message",Json::string(message)},{"expected",expected},{"observed",observed}});if(!run.empty())j.object["run"]=Json::string(run);return j;}
void append(Rows& a,Rows b){a.insert(a.end(),b.begin(),b.end());}
std::vector<fs::path> files(const fs::path& dir,const std::string& suffix){std::vector<fs::path> out;if(fs::is_directory(dir))for(auto& e:fs::directory_iterator(dir))if(e.is_regular_file()&&ends(utf8(e.path().filename().wstring()),suffix))out.push_back(e.path());std::sort(out.begin(),out.end());return out;}
std::string name(const fs::path& p,const std::string& suffix){auto s=utf8(p.filename().wstring());return s.substr(0,s.size()-suffix.size());}
void flat(const Json& j,std::map<std::string,Json>& out,const std::string& prefix=""){for(auto& kv:j.object){auto k=prefix.empty()?kv.first:prefix+"."+kv.first;if(kv.second.kind==Json::Kind::Object)flat(kv.second,out,k);else out[k]=kv.second;}}
Json firstMap(const Json& j,std::initializer_list<const char*> keys){for(auto k:keys)if(get(j,k).kind==Json::Kind::Object)return get(j,k);return Json::record({});}
bool equivalent(const Json& a,const Json& b){if(a.kind==Json::Kind::Bool||b.kind==Json::Kind::Bool){auto x=num(a),y=num(b);return x&&y&&*x==*y;}auto x=num(a),y=num(b);if(x&&y){if(std::abs(*x)>1e15||std::abs(*y)>1e15)return *x==*y;return std::round(*x*1e9)==std::round(*y*1e9);}return a.kind==b.kind&&trim(a.scalar)==trim(b.scalar)&&dumpJson(a)==dumpJson(b);}
Rows settings(const fs::path& p){
    auto j=read(p),r=firstMap(j,{"requested","requestedSettings","requested_settings","request"}),a=firstMap(j,{"applied","appliedSettings","applied_settings"}),o=firstMap(j,{"observed","observedSettings","observed_settings","runtime"});Rows result;
    auto run=name(p,"_settings.json");if(r.object.empty()||a.object.empty()||o.object.empty())return {issue("E_SETTINGS_SECTIONS","Settings sections missing",{},path(p),run)};
    std::map<std::string,Json> rr,aa,oo;flat(r,rr);flat(a,aa);flat(o,oo);unsigned comparable=0;
    for(auto& kv:rr){auto k=lower(kv.first);bool relevant=false;for(auto t:{"width","height","fixed","timestep","vsync","present","strand","guide","follower","particle","solver","method","asset","shader","executable","commit"})if(k.find(t)!=std::string::npos)relevant=true;if(!relevant)continue;++comparable;
        if(!aa.count(kv.first)){result.push_back(issue("E_SETTINGS_APPLIED_MISSING",kv.first,kv.second,{},run));continue;}
        if(!oo.count(kv.first)){result.push_back(issue("E_SETTINGS_OBSERVED_MISSING",kv.first,kv.second,{},run));continue;}
        if(!equivalent(kv.second,aa.at(kv.first)))result.push_back(issue("E_SETTINGS_REQUEST_APPLY",kv.first,kv.second,aa.at(kv.first),run));
        if(!equivalent(aa.at(kv.first),oo.at(kv.first)))result.push_back(issue("E_SETTINGS_APPLY_OBSERVE",kv.first,aa.at(kv.first),oo.at(kv.first),run));
    }if(!comparable)result.push_back(issue("E_SETTINGS_EMPTY_CONTRACT","No comparable settings",{},path(p),run));return result;
}
Rows hardware(const Json& cfg,const fs::path& cp,const fs::path& out){
    Rows result;auto docs=files(out,"_environment.json");if(docs.empty())return {issue("E_HARDWARE_OUTPUT_NONE","No environment outputs",{},path(out))};
    auto profiles=read(resolve(cp,get(cfg,"hardware_profiles")));auto profileName=str(get(cfg,"run_defaults"),"hardware_profile");auto profile=get(get(profiles,"profiles"),profileName);
    if(profile.kind!=Json::Kind::Object)return {issue("E_HARDWARE_PROFILE","Hardware profile missing",{},Json::string(profileName))};
    auto target=get(profile,"target"),contract=get(profile,"executionContract");auto match=[](const std::string& s,const std::string& p){return p.empty()||std::regex_search(s,std::regex(p,std::regex::icase));};
    for(auto& p:docs){auto run=name(p,"_environment.json");auto j=read(p),pre=get(j,"pre"),post=get(j,"post"),process=get(j,"process"),gpu=get(pre,"gpu"),end=get(post,"gpu");auto add=[&](const std::string& code,const Json& exp,const Json& obs){result.push_back(issue(code,code,exp,obs,run));};
        if(!match(str(gpu,"name"),str(target,"gpuNameRegex")))add("E_GPU_NAME",get(target,"gpuNameRegex"),get(gpu,"name"));
        if(!match(str(get(pre,"power"),"activeScheme"),str(contract,"requiredPowerSchemeRegex")))add("E_POWER_SCHEME",get(contract,"requiredPowerSchemeRegex"),get(get(pre,"power"),"activeScheme"));
        auto vram=num(get(gpu,"memoryTotalMiB"));for(auto kv:std::vector<std::pair<std::string,bool>>{{"minimumDedicatedVramMiB",true},{"maximumDedicatedVramMiB",false}}){auto lim=num(get(target,kv.first));if(lim&&(!vram||(kv.second?*vram<*lim:*vram>*lim)))add(kv.second?"E_GPU_VRAM_MIN":"E_GPU_VRAM_MAX",real(*lim),vram?real(*vram):Json{});}
        std::vector<double> temps;for(auto g:{gpu,end})if(auto x=num(get(g,"temperatureC")))temps.push_back(*x);
        auto temp=num(get(contract,"maximumGpuTemperatureCelsius")),spread=num(get(contract,"maximumGpuTemperatureSpreadCelsius"));if(temp&&(temps.empty()||*std::max_element(temps.begin(),temps.end())>*temp))add("E_GPU_TEMPERATURE",real(*temp),temps.empty()?Json{}:real(*std::max_element(temps.begin(),temps.end())));
        if(spread&&temps.size()==2&&std::abs(temps[0]-temps[1])>*spread)add("E_GPU_TEMPERATURE_SPREAD",real(*spread),real(std::abs(temps[0]-temps[1])));
        auto c0=num(get(gpu,"graphicsClockMHz")),c1=num(get(end,"graphicsClockMHz")),lim=num(get(contract,"maximumGpuClockDropRatio"));if(c0&&c1&&*c0>0&&lim){auto d=std::max(0.,(*c0-*c1)/ *c0);if(d>*lim)add("E_GPU_CLOCK_DROP",real(*lim),real(d));}
        if(!num(get(process,"peakProcessPrivateMiB")))add("E_PROCESS_MEMORY_MISSING",{},{});
        if(!num(get(process,"peakDxgiLocalUsageMiB")))add("E_GPU_MEMORY_MISSING",{},get(process,"gpuProbe"));
    }return result;
}
Json summary(const fs::path& root,const std::string& run){for(auto suffix:{L"_validation.json",L"_summary.json"}){auto p=root/(wide(run)+suffix);if(fs::is_regular_file(p))return read(p);}return Json::record({});}
Json hashes(const fs::path& root,const std::string& run){
    auto j=summary(root,run);auto a=get(j,"aggregate");if(a.kind==Json::Kind::Object)j=a;std::map<std::string,Json> f,r;flat(j,f);
    for(auto kv:std::map<std::string,std::string>{{"stateSequenceHash","state_sequence_hash"},{"compactionSequenceHash","compaction_sequence_hash"},{"finalPositionHash","final_position_hash"}})for(auto& e:f)if((ends(e.first,kv.first)||ends(e.first,kv.second))&&e.second.kind!=Json::Kind::Null&&!e.second.scalar.empty()){r[kv.first]=Json::string(e.second.scalar);break;}
    return Json::record(r);
}
Rows determinism(const Json& cfg,const fs::path& out){
    Rows issues;for(auto& replay:get(cfg,"determinism_replays").array){auto id=str(replay,"id");auto n=integer(get(replay,"repetitions"),1);need(!id.empty()&&n>0&&n<=10000,"Invalid replay contract");Rows h;
        for(long long i=0;i<n;++i){auto run=id+"_r"+(i<10?"0":"")+std::to_string(i);auto j=hashes(out,run);if(j.object.size()!=3)issues.push_back(issue("E_DETERMINISM_HASH_MISSING","Required replay hashes missing",{},j,run));h.push_back(j);}
        for(auto k:{"stateSequenceHash","compactionSequenceHash","finalPositionHash"}){std::set<std::string> v;Rows observed;for(auto& j:h){v.insert(str(j,k));observed.push_back(get(j,k));}if(v.size()!=1||v.count("")){auto j=issue("E_DETERMINISM_MISMATCH",k,Json::string("all equal"),Json::list(observed));j.object["replay"]=Json::string(id);issues.push_back(j);}}
    }return issues;
}
Rows longRuns(const Json& cfg,const fs::path& out){
    Rows issues;auto gates=get(cfg,"long_run_gates");for(auto& entry:get(cfg,"long_runs").array){auto run=str(entry,"id");need(!run.empty(),"Long-run name missing");auto j=summary(out,run);if(j.object.empty()){issues.push_back(issue("E_LONG_RUN_MISSING","Long-run validation missing",{},Json::string(run)));continue;}auto process=get(j,"processMemory");
        auto check=[&](const std::string& code,const std::string& key,const std::string& limit,const Json& value){auto l=num(get(gates,limit)),v=num(value);if(l&&(!v||*v>*l))issues.push_back(issue(code,key,real(*l),v?real(*v):Json{},run));};
        for(auto kv:std::map<std::string,std::string>{{"processPrivateSlopeMiBPerMin","max_process_private_slope_mib_per_min"},{"dxgiLocalUsageSlopeMiBPerMin","max_dxgi_local_usage_slope_mib_per_min"},{"peakProcessPrivateMiB","max_peak_process_private_mib"},{"peakDxgiLocalUsageMiB","max_peak_dxgi_local_usage_mib"}})check("E_LONG_RUN_GATE",kv.first,kv.second,get(process,kv.first));
        auto p=out/(wide(run)+L"_frames.csv");std::vector<double> frames;if(fs::is_regular_file(p)){auto a=parseCsv(readFile(p));if(!a.empty()){auto it=std::find(a[0].begin(),a[0].end(),"frameMilliseconds");if(it!=a[0].end()){auto i=static_cast<std::size_t>(it-a[0].begin());for(std::size_t k=1;k<a.size();++k){if(a[k].size()!=a[0].size())throw std::runtime_error("Invalid long-run CSV width");auto v=num(Json::string(a[k][i]));if(!v||*v<=0)throw std::runtime_error("Invalid long-run frame duration");frames.push_back(*v);}}}}
        if(frames.empty()){issues.push_back(issue("E_LONG_RUN_FRAMES","Long-run frame telemetry missing",{},Json::string(run)));continue;}
        auto n=std::max<std::size_t>(1,frames.size()/10);auto first=summarize(std::vector<double>(frames.begin(),frames.begin()+n),16.6667).p99,last=summarize(std::vector<double>(frames.end()-n,frames.end()),16.6667).p99;
        check("E_LONG_RUN_P99_DEGRADATION","p99 degradation","max_p99_degradation_ratio",first>0?real(last/first):Json{});
        check("E_LONG_RUN_QUERY_SLOPE","Unresolved query slope","max_query_unresolved_slope",get(j,"unresolvedQuerySlope"));
    }return issues;
}
Rows suite(const fs::path& root){
    Rows r;for(auto k:{"suite_preflight.json","suite_dry_run.json","suite_metrics.csv","suite_metrics.json","suite_summary.json","final_runtime_suite.sqlite","final_runtime_suite_artifacts.zip"})if(!fs::is_regular_file(root/wide(k)))r.push_back(issue("E_SUITE_ARTIFACT","Missing suite artifact",{},Json::string(k)));
    if(fs::is_regular_file(root/L"suite_summary.json")){auto j=read(root/L"suite_summary.json");auto s=integer(get(j,"selectedRunCount"),-1),c=integer(get(j,"completedRowCount"),-2),v=integer(get(j,"validRunCount"),-3);if(s<=0||s!=c||s!=v)r.push_back(issue("E_SUITE_INCOMPLETE","Suite selected/completed/valid counts differ",get(j,"selectedRunCount"),j));}return r;
}
void replace(const fs::path& p,std::string_view bytes){auto t=p;t+=L".tmp.native."+std::to_wstring(GetCurrentProcessId());writeNewFile(t,bytes);if(!MoveFileExW(t.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){fs::remove(t);throw std::runtime_error("Completion report atomic write failed");}}
}
int completionGate(const fs::path& configInput,const fs::path& outputInput,const std::string& mode){
    using namespace completion;
    try{
        need(mode=="formal"||mode=="determinism"||mode=="long-run"||mode=="all","Invalid completion mode");auto cp=fs::canonical(configInput),out=fs::absolute(outputInput);auto cfg=read(cp);fs::create_directories(out);Rows issues;Json manifest;
        try{auto p=resolve(cp,get(get(cfg,"source"),"asset_manifest"));need(p.filename()==L"frozen_asset_manifest.json","Canonical manifest filename required");manifest=read(p);verifyFormalAsset(p.parent_path());}catch(const std::exception& e){issues.push_back(issue("E_FROZEN_BUNDLE",e.what()));}
        append(issues,suite(out));auto ss=files(out,"_settings.json");if(ss.empty())issues.push_back(issue("E_SETTINGS_OUTPUT_NONE","No settings output",{},path(out)));for(auto& p:ss)append(issues,settings(p));
        append(issues,hardware(cfg,cp,out));if(mode=="determinism"||mode=="all")append(issues,determinism(cfg,out));if(mode=="long-run"||mode=="all")append(issues,longRuns(cfg,out));
        auto report=Json::record({{"schemaVersion",Json::string("hairgpu-test-environment-completion-v1")},{"status",Json::string(issues.empty()?"PASS":"FAIL")},{"mode",Json::string(mode)},{"configPath",path(cp)},{"outputDirectory",path(out)},{"frozenAssetBundleSha256",get(manifest,"bundleSha256")},{"issues",Json::list(issues)}});
        replace(out/L"TEST_ENVIRONMENT_COMPLETION.json",dumpJson(report)+"\n");std::ostringstream md;md<<"# HairSystem Test Environment Completion Report\n\n- Status: **"<<str(report,"status")<<"**\n- Issue count: "<<issues.size()<<"\n\n";for(auto& i:issues)md<<"- "<<str(i,"code")<<" "<<str(i,"message")<<" — expected="<<dumpJson(get(i,"expected"))<<", observed="<<dumpJson(get(i,"observed"))<<"\n";replace(out/L"TEST_ENVIRONMENT_COMPLETION.md",md.str());std::cout<<dumpJson(report)<<"\n";return issues.empty()?0:4;
    }catch(const std::exception& e){std::cerr<<"Completion gate configuration error: "<<e.what()<<"\n";return 2;}
}
void completionGateSelfTest(){
    using namespace completion;
    need(equivalent(Json::string("1"),Json::number(1))&&equivalent(parseJson("0.0166666666666"),parseJson("0.016666666667")),"Settings scalar parity");
    auto root=fs::temp_directory_path()/(L"HairCompletionFixture_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Completion fixture directory");
    try{auto s=root/L"a_settings.json";writeNewJson(s,parseJson(R"({"requested":{"width":1920},"applied":{"width":1920},"observed":{"width":1920}})"));need(settings(s).empty(),"Settings match fixture");auto bad=root/L"b_settings.json";writeNewJson(bad,parseJson(R"({"requested":{"width":1920},"applied":{"width":1920},"observed":{"width":1280}})"));need(settings(bad).size()==1&&str(settings(bad)[0],"code")=="E_SETTINGS_APPLY_OBSERVE","Settings mismatch fixture");
        auto cfg=parseJson(R"({"determinism_replays":[{"id":"D","repetitions":2}]})");for(auto n:{L"D_r00_summary.json",L"D_r01_summary.json"})writeNewJson(root/n,parseJson(R"({"stateSequenceHash":1,"compactionSequenceHash":2,"finalPositionHash":3})"));need(determinism(cfg,root).empty(),"Determinism match fixture");fs::remove(root/L"D_r01_summary.json");writeNewJson(root/L"D_r01_summary.json",parseJson(R"({"stateSequenceHash":1,"compactionSequenceHash":2,"finalPositionHash":4})"));need(determinism(cfg,root).size()==1,"Determinism mismatch fixture");
        need(!suite(root).empty(),"Missing suite accepted");
    }catch(...){fs::remove_all(root);throw;}fs::remove_all(root);
}

Json legacyGateAliases(const Json& request){
    using namespace completion;
    const auto& c=get(request,"case");
    auto v=[&](const char* key,Json fallback){auto i=c.object.find(key);return i==c.object.end()?fallback:i->second;};
    std::map<std::string,Json> a;
    auto put=[&](const char* key,Json j){if(j.kind!=Json::Kind::Null&&!j.scalar.empty())a[key]=Json::string(j.scalar);};
    put("HAIRGPU_EXPERIMENT_CASE_ID",v("case_id",Json::string("")));
    put("HAIRGPU_RENDER_WIDTH",v("width",Json::number(1920)));put("HAIRGPU_RENDER_HEIGHT",v("height",Json::number(1080)));
    put("HAIRGPU_GUIDE_COUNT",v("guide_strand_count",Json::number(4000)));put("HAIRGPU_REPEAT_INDEX",v("repetition_index",Json::number(0)));
    put("HAIRGPU_MEASUREMENT_MODE",v("measurement_mode",Json::string("performance")));
    put("HAIRGPU_BUILD_CONFIGURATION",v("build_configuration",Json::string("Release")));put("HAIRGPU_PLATFORM",v("platform",Json::string("x64")));
    put("HAIRGPU_HARDWARE_PROFILE",v("hardware_profile",Json::string("")));
    auto mh=sha256Bytes(dumpJson(v("method_settings",Json::record({}))));
    put("HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256",Json::string(mh));put("HAIRGPU_APPLIED_METHOD_SETTINGS_SHA256",Json::string(mh));
    put("HAIRGPU_CASE_JSON",get(request,"casePath"));put("HAIRGPU_EXPERIMENT_CASE",get(request,"casePath"));
    for(auto kv:std::map<std::string,std::string>{{"scenario_timeline","HAIRGPU_SCENARIO_TIMELINE_SHA256"},{"asset_manifest","HAIRGPU_ASSET_MANIFEST_SHA256"}}){
        auto s=str(c,kv.first);if(!s.empty()&&fs::is_regular_file(fs::path(wide(s))))a[kv.second]=Json::string(sha256File(fs::path(wide(s))));
    }
    auto shader=str(c,"shader_root");if(!shader.empty()&&fs::exists(fs::path(wide(shader)))){
        auto root=fs::canonical(fs::path(wide(shader))),base=fs::canonical(fs::path(wide(str(request,"repo"))));
        std::vector<fs::path> fspec;if(fs::is_regular_file(root))fspec.push_back(root);else for(auto& e:fs::recursive_directory_iterator(root))if(e.is_regular_file())fspec.push_back(e.path());
        std::sort(fspec.begin(),fspec.end(),[](const fs::path& x,const fs::path& y){return lower(utf8(x.generic_wstring()))<lower(utf8(y.generic_wstring()));});
        std::string bytes;for(auto& f:fspec){auto rel=fs::canonical(f).lexically_relative(base);bool outside=rel.empty()||rel.is_absolute();for(auto& p:rel)if(p==L"..")outside=true;bytes+=utf8((outside?f.filename():rel).generic_wstring());bytes.push_back('\0');bytes+=readFile(f);bytes.push_back('\0');}
        a["HAIRGPU_SHADER_BUNDLE_SHA256"]=Json::string(sha256Bytes(bytes));
    }return Json::record(a);
}
Json legacyGateReplay(const Json& cfg,const fs::path& out){
    using namespace completion;Rows issues;
    auto uintValue=[](const Json& j)->std::optional<std::uint64_t>{
        if(j.kind!=Json::Kind::Number&&j.kind!=Json::Kind::String)return {};
        std::uint64_t n=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),n);
        if(r.ec!=std::errc{}||r.ptr!=j.scalar.data()+j.scalar.size())return {};return n;
    };
    for(auto& replay:get(cfg,"determinism_replays").array){
        auto id=str(replay,"id");auto n=integer(get(replay,"repetitions"),1);
        need(!id.empty()&&id.find_first_of("/\\:")==std::string::npos&&n>0&&n<=10000,"Invalid replay contract");
        Rows observed;std::set<std::string> distinct;
        for(long long i=0;i<n;++i){
            auto run=id+"_r"+(i<10?"0":"")+std::to_string(i);auto p=out/(wide(run)+L"_telemetry.jsonl");
            if(!fs::is_regular_file(p)){issues.push_back(issue("determinism_run_missing","Determinism replay output is missing.",{},Json::string(run)));continue;}
            auto rows=parseJsonLines(readFile(p));if(rows.empty()){issues.push_back(issue("determinism_telemetry_empty","Determinism replay telemetry is empty.",{},Json::string(run)));continue;}
            Rows hashes;bool valid=true;for(auto key:{"stateSequenceHash","compactionSequenceHash","finalPositionHash"}){auto value=uintValue(get(rows.back(),key));if(!value||!*value)valid=false;hashes.push_back(value?Json::number(*value):Json{});}
            std::uint64_t mismatch=0;for(auto& row:rows){need(row.kind==Json::Kind::Object,"Invalid determinism telemetry row");auto& j=get(row,"determinismMismatchCount");if(j.kind==Json::Kind::Null)continue;auto v=uintValue(j);if(!v||*v>UINT64_MAX-mismatch){valid=false;continue;}mismatch+=*v;}
            auto tuple=Json::list(hashes);if(!valid||mismatch)issues.push_back(issue("determinism_hash_invalid","Determinism hashes must be non-zero and mismatch count must be zero.",{},Json::record({{"run",Json::string(run)},{"hashes",tuple},{"mismatchCount",Json::number(mismatch)}})));
            observed.push_back(tuple);distinct.insert(dumpJson(tuple));
        }
        if(distinct.size()>1)issues.push_back(issue("determinism_replay_mismatch","All repetitions must produce identical state, compaction and final-position hashes.",Json::string("all equal"),Json::list(observed)));
    }return Json::list(issues);
}
void legacyGateSelfTest(){
    using namespace completion;
    need(sha256Bytes(dumpJson(parseJson("{\"b\":2,\"a\":1}")))==sha256Bytes(dumpJson(parseJson("{\"a\":1,\"b\":2}"))),"Canonical hash order");
    auto root=fs::temp_directory_path()/(L"HairLegacyGate_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Legacy fixture directory");
    try{
        auto c=parseJson(R"({"case":{"case_id":"case","width":1920,"height":1080,"guide_strand_count":4000,"repetition_index":2,"method_settings":{"enableGpuResident":true}},"casePath":"case.json"})");
        auto aliases=legacyGateAliases(c);for(auto kv:std::map<std::string,std::string>{{"HAIRGPU_EXPERIMENT_CASE_ID","case"},{"HAIRGPU_RENDER_WIDTH","1920"},{"HAIRGPU_RENDER_HEIGHT","1080"},{"HAIRGPU_GUIDE_COUNT","4000"},{"HAIRGPU_REPEAT_INDEX","2"}})need(str(aliases,kv.first)==kv.second,"Alias mismatch");
        need(str(aliases,"HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256").size()==64&&str(aliases,"HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256")==str(aliases,"HAIRGPU_APPLIED_METHOD_SETTINGS_SHA256"),"Alias hash");
        auto cfg=parseJson(R"({"determinism_replays":[{"id":"DET_TEST","repetitions":3}]})");
        for(auto file:{L"DET_TEST_r00_telemetry.jsonl",L"DET_TEST_r01_telemetry.jsonl",L"DET_TEST_r02_telemetry.jsonl"})writeNewFile(root/file,"{\"stateSequenceHash\":18446744073709551614,\"compactionSequenceHash\":22,\"finalPositionHash\":33,\"determinismMismatchCount\":0}\n");
        need(legacyGateReplay(cfg,root).array.empty(),"Equal replay rejection");
        fs::remove(root/L"DET_TEST_r02_telemetry.jsonl");writeNewFile(root/L"DET_TEST_r02_telemetry.jsonl","{\"stateSequenceHash\":18446744073709551615,\"compactionSequenceHash\":22,\"finalPositionHash\":33,\"determinismMismatchCount\":0}\n");
        auto result=legacyGateReplay(cfg,root);need(result.array.size()==1&&str(result.array[0],"code")=="determinism_replay_mismatch","64-bit hash mismatch undetected");
    }catch(...){fs::remove_all(root);throw;}fs::remove_all(root);
}

}
