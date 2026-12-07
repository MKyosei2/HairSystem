#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>
#include <tuple>
#include <limits>
#include <optional>
#include <iostream>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
void need(bool v,const std::string& msg){if(!v)throw std::runtime_error(msg);}
const Json& get(const Json& j,const std::string& k){need(j.kind==Json::Kind::Object&&j.object.count(k)==1,"Missing field: "+k);return j.object.at(k);}
std::string value(const Json& j){need(j.kind==Json::Kind::String||j.kind==Json::Kind::Bool||j.kind==Json::Kind::Number,"Expected scalar");return j.scalar;}
std::string str(const Json& j,const std::string& k){return value(get(j,k));}
void equal(const Json& a,const Json& b,const std::string& label){need(dumpJson(a)==dumpJson(b),"Evidence mismatch: "+label);}
Json read(const fs::path& p){return parseJson(readFile(p));}
Json real(double x){need(std::isfinite(x),"Nonfinite report metric");char b[128];auto r=std::to_chars(b,b+sizeof(b),x,std::chars_format::general);need(r.ec==std::errc{},"Number format");return parseJson(std::string_view(b,r.ptr-b));}
std::optional<double> number(const std::string& s){
    double x=0;auto r=std::from_chars(s.data(),s.data()+s.size(),x,std::chars_format::general);
    if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(x))return {};return x;
}
bool scalarEqual(const Json& a,const Json& b){
    if(dumpJson(a)==dumpJson(b))return true;
    if(a.kind==Json::Kind::Number&&b.kind==Json::Kind::Number){auto x=number(a.scalar),y=number(b.scalar);return x&&y&&std::abs(*x-*y)<=1e-8;}
    return false;
}
bool inside(const fs::path& child,const fs::path& root){
    auto i=child.begin();for(auto j=root.begin();j!=root.end();++j,++i)if(i==child.end()||CompareStringOrdinal(i->c_str(),-1,j->c_str(),-1,TRUE)!=CSTR_EQUAL)return false;return true;
}
void checkHash(const std::string& s,unsigned n){need(s.size()==n&&s.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos,"Invalid identity hash");}
constexpr double frameBudget=1000.0/60.0;
const std::map<std::string,std::vector<std::string>> aliases={
    {"frameMilliseconds",{"frameMilliseconds","frame_ms","frameTimeMs"}},
    {"gpuHairMilliseconds",{"gpuHairMilliseconds","totalHairGpuMilliseconds","gpu_hair_ms"}},
    {"vramMegabytes",{"vramMegabytes","vramMiB","dxgiLocalUsageMiB"}},
    {"falseStaticRate",{"falseStaticRate"}},{"maxPenetrationMm",{"maxPenetrationMm"}},
    {"nanStateCount",{"nanStateCount"}},{"infiniteStateCount",{"infiniteStateCount"}},{"fatalFailure",{"fatalFailure"}}
};
Json stats(const std::vector<double>& v,bool timing){
    auto s=summarize(v,frameBudget);
    auto j=Json::record({{"available",Json::boolean(s.count!=0)},{"count",Json::number(s.count)}});
    if(s.count){
        j.object["mean"]=real(s.mean);j.object["median"]=real(s.median);j.object["p95"]=real(s.p95);j.object["p99"]=real(s.p99);
        j.object["minimum"]=real(s.minimum);j.object["maximum"]=real(s.maximum);
        if(timing)j.object["overBudgetRate"]=real(s.overBudgetRate);
    }return j;
}
bool timing(const std::string& m){return m=="frameMilliseconds"||m=="gpuHairMilliseconds";}
std::map<std::string,Json> readMetrics(const fs::path& p){
    auto rows=parseCsv(readFile(p));need(rows.size()>1,"Missing measurement frames");
    std::map<std::string,std::size_t> cols;for(std::size_t i=0;i<rows[0].size();++i)need(cols.emplace(rows[0][i],i).second,"Duplicate frame header");
    std::map<std::string,std::vector<double>> samples;
    for(std::size_t i=1;i<rows.size();++i){
        need(rows[i].size()==rows[0].size(),"Invalid frame width");
        for(const auto& kv:aliases)for(const auto& name:kv.second){
            auto col=cols.find(name);if(col==cols.end())continue;
            auto n=number(rows[i][col->second]);if(n){samples[kv.first].push_back(*n);break;}
        }
    }
    std::map<std::string,Json> out;for(const auto& kv:aliases)out[kv.first]=stats(samples[kv.first],timing(kv.first));return out;
}
double med(const Json& j){auto n=number(str(j,"median"));need(n.has_value(),"Invalid median");return *n;}
void table(const fs::path& p,const std::vector<std::string>& header,const std::vector<Json>& data){
    std::vector<std::vector<std::string>> rows{header};
    for(const auto& j:data){std::vector<std::string> row;for(const auto& k:header){
        auto i=j.object.find(k);row.push_back(i==j.object.end()||i->second.kind==Json::Kind::Null?"":value(i->second));
    }rows.push_back(std::move(row));}writeNewFile(p,"\xef\xbb\xbf"+dumpCsv(rows));
}
std::string relpath(const fs::path& p,const fs::path& root){return utf8(p.lexically_relative(root).generic_wstring());}
}
// Existing formal evidence reader. This does not promote development captures.
int formalStatisticalReport(const fs::path& input,const std::string& revision){
    need(revision=="70.29"||revision=="70.30"||revision=="70.31"||revision=="70.32","Unknown formal revision");
    auto session=fs::canonical(input),out=session/L"report";
    auto manifest=read(session/L"formal_session.json");
    auto field=[](const Json& j,const std::string& k,Json fallback=Json{}){auto i=j.object.find(k);return i==j.object.end()?fallback:i->second;};
    auto stringField=[&](const Json& j,const std::string& k,std::string fallback=""){return field(j,k,Json::string(fallback)).scalar;};
    auto truth=[](const Json& j){return j.kind==Json::Kind::Bool&&j.scalar=="true";};
    need(stringField(manifest,"branch")=="main"&&stringField(manifest,"formalCommit").size()==40,"Formal main session required");
    if(revision!="70.29")need(stringField(manifest,"formalRevision")==revision,"Formal revision mismatch");
    need(!fs::exists(out/L"thesis_statistical_report.json")&&!fs::exists(out/L"thesis_aggregate_table.csv")&&!fs::exists(out/L"thesis_paired_b0_p.csv"),"Formal report output already exists");
    std::vector<fs::path> summaries;for(const auto& e:fs::recursive_directory_iterator(session))if(e.is_regular_file()&&e.path().filename()==L"novelty01_matrix_summary.json")summaries.push_back(e.path());
    std::sort(summaries.begin(),summaries.end());need(!summaries.empty(),"No matrix summaries");
    std::vector<Json> cases,aggregates,pairs,quality,fatal,determinism,warnings;
    std::set<std::string> warningSet;
    std::map<std::string,Json> profileStatus;
    std::map<std::tuple<std::string,std::string,std::string,std::string>,std::vector<double>> groups;
    std::map<std::tuple<std::string,std::string,std::string,std::string>,std::map<std::string,Json>> paired;
    for(const auto& path:summaries){
        auto summary=read(path);auto profile=stringField(summary,"profile",utf8(path.parent_path().filename().wstring()));
        auto results=field(summary,"results",Json::list({}));need(results.kind==Json::Kind::Array,"Invalid matrix results");
        auto state=Json::record({{"path",Json::string(utf8(path.wstring()))},{"passed",Json::boolean(truth(field(summary,"passed")))},{"runCount",field(summary,"runCount",Json::number(results.array.size()))}});
        for(auto key:{"scenarioInputParityIssues","seedVariationIssues","determinismIssues"})state.object[key]=field(summary,key,Json::list({}));
        need(profileStatus.emplace(profile,state).second,"Duplicate formal profile");
        for(auto issue:field(summary,"determinismOutcomeIssues").array)if(issue.kind==Json::Kind::Object){issue.object.emplace("profile",Json::string(profile));issue.object.emplace("summaryPath",Json::string(utf8(path.wstring())));determinism.push_back(std::move(issue));}
        for(const auto& result:results.array){
            need(result.kind==Json::Kind::Object,"Invalid result row");auto id=stringField(result,"caseId"),variant=stringField(result,"variant"),scenario=stringField(result,"scenario");
            auto name=fs::path(wide(id));need(!id.empty()&&name==name.filename()&&name!=L"."&&name!=L"..","Invalid case directory identity");
            auto dir=path.parent_path()/name;std::vector<fs::path> frames;
            if(stringField(manifest,"measurementEngine")=="native-cpp")verifyNativeFormalCase(dir,result,manifest);
            if(fs::is_directory(dir))for(const auto& e:fs::directory_iterator(dir))if(e.is_regular_file()){
                auto n=e.path().filename().wstring();if(n.size()>=11&&n.substr(n.size()-11)==L"_frames.csv")frames.push_back(e.path());
            }
            std::map<std::string,Json> metrics;
            if(frames.size()==1)metrics=readMetrics(frames[0]);else for(const auto& kv:aliases)metrics[kv.first]=stats({},timing(kv.first));
            auto row=Json::record({{"profile",Json::string(profile)},{"caseId",Json::string(id)},{"variant",Json::string(variant)},{"scenario",Json::string(scenario)},{"seed",field(result,"seed",Json::number(0))},{"repetition",field(result,"repetition",Json::number(0))},{"runOrder",field(result,"runOrder",parseJson("-1"))},{"ok",Json::boolean(truth(field(result,"ok")))},{"scenarioInputSha256",field(result,"scenarioInputSha256",Json::string(""))},{"physicalScenarioInputSha256",field(result,"physicalScenarioInputSha256",Json::string(""))}});
            for(const auto& kv:metrics){row.object[kv.first]=kv.second;if(truth(field(kv.second,"available"))&&(timing(kv.first)||kv.first=="vramMegabytes"||kv.first=="falseStaticRate"||kv.first=="maxPenetrationMm"))groups[{profile,variant,scenario,kv.first}].push_back(med(kv.second));}
            if(!truth(field(metrics.at("frameMilliseconds"),"available")))warningSet.insert(id+": frameMilliseconds unavailable");
            if((profile=="performance"||profile=="gtx1660")&&!truth(field(metrics.at("gpuHairMilliseconds"),"available")))warningSet.insert(id+": gpuHairMilliseconds unavailable");
            need(paired[{profile,scenario,str(row,"seed"),str(row,"repetition")}].emplace(variant,row).second,"Duplicate formal method pair");
            for(auto issue:field(field(result,"result"),"issues").array)if(issue.kind==Json::Kind::Object){
                for(auto key:{"caseId","profile","variant","scenario"})issue.object.emplace(key,row.object.at(key));
                auto severity=stringField(issue,"severity");if(severity=="quality")quality.push_back(issue);else if(severity=="error")fatal.push_back(issue);
            }
            cases.push_back(std::move(row));
        }
    }
    for(const auto& kv:groups){auto row=stats(kv.second,timing(std::get<3>(kv.first)));row.object["profile"]=Json::string(std::get<0>(kv.first));row.object["variant"]=Json::string(std::get<1>(kv.first));row.object["scenario"]=Json::string(std::get<2>(kv.first));row.object["metric"]=Json::string(std::get<3>(kv.first));aggregates.push_back(std::move(row));}
    for(const auto& kv:paired){
        if(!kv.second.count("B0")||!kv.second.count("P"))continue;
        const auto& b=kv.second.at("B0");const auto& p=kv.second.at("P");auto h=stringField(b,"scenarioInputSha256"),ph=stringField(b,"physicalScenarioInputSha256");
        auto row=Json::record({{"profile",get(b,"profile")},{"scenario",get(b,"scenario")},{"seed",get(b,"seed")},{"repetition",get(b,"repetition")},{"scenarioInputHashMatch",Json::boolean(!h.empty()&&h==stringField(p,"scenarioInputSha256"))},{"physicalScenarioInputHashMatch",Json::boolean(!ph.empty()&&ph==stringField(p,"physicalScenarioInputSha256"))},{"scenarioInputSha256",Json::string(h)},{"physicalScenarioInputSha256",Json::string(ph)}});
        for(const std::string m:{"frameMilliseconds","gpuHairMilliseconds"})if(truth(field(get(b,m),"available"))&&truth(field(get(p,m),"available"))){
            auto x=med(get(b,m)),y=med(get(p,m));row.object[m+"B0Median"]=real(x);row.object[m+"PMedian"]=real(y);row.object[m+"DeltaMs"]=real(y-x);row.object[m+"ImprovementRate"]=x>0?real((x-y)/x):Json{};
        }pairs.push_back(std::move(row));
    }
    for(const auto& s:warningSet)warnings.push_back(Json::string(s));
    auto report=Json::record({{"schema",Json::string("hairgpu-thesis-statistical-report-v2")},{"sessionId",field(manifest,"sessionId")},{"formalCommit",field(manifest,"formalCommit")},{"frameBudgetMilliseconds",real(frameBudget)},{"profileStatus",Json::record(profileStatus)},{"caseCount",Json::number(cases.size())},{"pairedCaseCount",Json::number(pairs.size())},{"warnings",Json::list(warnings)},{"caseRows",Json::list(cases)},{"aggregateRows",Json::list(aggregates)},{"pairedRows",Json::list(pairs)}});
    bool guardPass=true;
    if(revision!="70.29"){
        auto& r=report.object;r["schema"]=Json::string(revision=="70.30"?"hairgpu-thesis-statistical-report-v3-7030-90run":revision=="70.31"?"hairgpu-thesis-statistical-report-v4-7031-90run":"hairgpu-thesis-statistical-report-v5-7032-90run");
        r["formalRevision"]=Json::string(revision);r["samplingPolicy"]=Json::string("paired-thesis-90-v1");r["formalSmokeIncluded"]=Json::boolean(false);r["expectedTotalRunCount"]=Json::number(90);r["expectedMethodRunCount"]=Json::number(45);r["fatalIssuePolicy"]=Json::string("nan-inf-crash-input-mismatch-corruption-v1");
        r["outcomePolicy"]=Json::string("Performance/quality/hardware/determinism misses are reported outcomes; invalid/corrupted evidence is fail-closed. Actual window resize remains fatal; normal HWND destruction near successful process exit is not a resize.");
        r["outcomes"]=Json::record({{"qualityOutcomeIssueCount",Json::number(quality.size())},{"fatalIntegrityIssueCount",Json::number(fatal.size())},{"determinismOutcomeIssueCount",Json::number(determinism.size())},{"qualityOutcomeIssues",Json::list(quality)},{"fatalIntegrityIssues",Json::list(fatal)},{"determinismOutcomeIssues",Json::list(determinism)}});
        if(revision!="70.30"){auto audit=formalGuardAudit(session,revision);guardPass=stringField(audit,"status")=="PASS";r["formalWindowGuard"]=audit;}
    }
    fs::create_directories(out);
    writeNewJson(out/L"thesis_statistical_report.json",report);
    table(out/L"thesis_aggregate_table.csv",{"profile","variant","scenario","metric","count","mean","median","p95","p99","minimum","maximum","overBudgetRate"},aggregates);
    table(out/L"thesis_paired_b0_p.csv",{"profile","scenario","seed","repetition","scenarioInputHashMatch","physicalScenarioInputHashMatch","scenarioInputSha256","physicalScenarioInputSha256","frameMillisecondsB0Median","frameMillisecondsPMedian","frameMillisecondsDeltaMs","frameMillisecondsImprovementRate","gpuHairMillisecondsB0Median","gpuHairMillisecondsPMedian","gpuHairMillisecondsDeltaMs","gpuHairMillisecondsImprovementRate"},pairs);
    std::cout<<dumpJson(Json::record({{"status",Json::string(guardPass?"PASS":"FAIL")},{"caseCount",Json::number(cases.size())},{"pairedCaseCount",Json::number(pairs.size())},{"warningCount",Json::number(warnings.size())}}))<<"\n";
    return guardPass?0:2;
}
void validateObservedSettings(const Json& cfg,const Json& settings,const Json& summary,const std::map<std::wstring,std::wstring>& env){
    auto req=get(settings,"requested"),app=get(settings,"applied"),obs=get(settings,"observedFlags");
    need(req.kind==Json::Kind::Object&&!req.object.empty(),"Requested flags missing");
    equal(req,app,"requested/applied flags");equal(app,obs,"applied/observed flags");
    auto method=str(cfg,"method");
    const auto& requestedConfig=get(cfg,"method_settings");
    for(const auto& kv:requestedConfig.object){
        // forceAllDynamic is a routing control, not an ExperimentMethodFlags
        // field serialized by the Viewer. B0 route evidence is independently
        // checked by validateBaselineEvidence().
        if(kv.first=="forceAllDynamic"){
            need(method=="B0"&&kv.second.kind==Json::Kind::Bool&&kv.second.scalar=="true"&&env.at(L"HAIRGPU_FORCEALLDYNAMIC")==L"1","Invalid full-dynamic route request");
            continue;
        }
        need(req.object.count(kv.first)&&scalarEqual(req.object.at(kv.first),kv.second),"Requested flag differs from case: "+kv.first);
    }
    for(auto k:{"requestedMethodCode","appliedMethodCode"})need(str(settings,k)==method,"Method route mismatch");
    need(str(summary,"observedMethodCode")==method,"Observed method route mismatch");
    const auto& runtime=get(settings,"observed");
    for(const auto& kv:std::map<std::string,std::string>{{"renderWidth","width"},{"renderHeight","height"},{"displayStrandCount","display_strand_count"},{"guideCount","guide_strand_count"},{"particlesPerGuide","particles_per_guide"},{"solverIterations","solver_iterations"},{"vsync","vsync"},{"presentSyncInterval","present_sync_interval"}})
        need(scalarEqual(get(runtime,kv.first),get(cfg,kv.second)),"Observed workload mismatch: "+kv.first);
    need(str(runtime,"adapterType")=="hardware","Non-hardware adapter");
    const std::map<std::string,std::wstring> bindings={{"settingsSha256",L"HAIRGPU_SETTINGS_HASH"},{"commitSha",L"HAIRGPU_COMMIT_SHA"},{"executableSha256",L"HAIRGPU_EXECUTABLE_SHA256"},{"shaderBundleSha256",L"HAIRGPU_SHADER_BUNDLE_SHA256"},{"assetSha256",L"HAIRGPU_ASSET_SHA256"},{"assetManifestSha256",L"HAIRGPU_ASSET_MANIFEST_SHA256"},{"scenarioTimelineSha256",L"HAIRGPU_SCENARIO_TIMELINE_SHA256"},{"requestedMethodSettingsSha256",L"HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256"},{"appliedMethodSettingsSha256",L"HAIRGPU_APPLIED_METHOD_SETTINGS_SHA256"},{"observedMethodSettingsSha256",L"HAIRGPU_REQUESTED_METHOD_SETTINGS_SHA256"}};
    for(const auto& kv:bindings){
        auto observed=str(settings,kv.first);checkHash(observed,kv.first=="commitSha"?40:64);
        need(observed==utf8(env.at(kv.second)),"Runtime identity mismatch: "+kv.first);
        equal(get(settings,kv.first),get(summary,kv.first),kv.first);
    }
    for(auto k:{"requestedMethodCode","appliedMethodCode"})equal(get(settings,k),get(summary,k),k);
    if(cfg.object.count("formal_revision")||str(cfg,"hardware_profile")=="measurement_rtx4070ti_super"){
        for(auto kv:std::map<std::string,std::string>{{"actualRenderWidth","width"},{"actualRenderHeight","height"},{"actualDisplayStrandCount","display_strand_count"}})need(scalarEqual(get(summary,kv.first),get(cfg,kv.second)),"Summary runtime mismatch: "+kv.first);
        for(auto kv:std::map<std::string,std::string>{{"caseId","case_id"},{"scenario","scenario"},{"seed","seed"},{"repetitionIndex","repetition_index"},{"warmupFrames","warmup_frames"},{"measurementFrames","measurement_frames"},{"fixedTimeStepSeconds","fixed_timestep_seconds"}})need(scalarEqual(get(settings,kv.first),get(cfg,kv.second)),"Settings case mismatch: "+kv.first);
        need(str(settings,"methodFlagsMatched")=="true"&&str(settings,"realMeasurement")=="true"&&str(summary,"realMeasurement")=="true"&&str(summary,"status")=="complete_valid"&&str(summary,"gpuTimingUnresolvedFrameCount")=="0","Real measurement or GPU query integrity failed");
        auto gpu=str(runtime,"gpuName");need(gpu=="NVIDIA GeForce RTX 4070 Ti SUPER"||gpu=="GeForce RTX 4070 Ti SUPER","Observed Viewer GPU differs from formal host");
        need(str(summary,"gpuName")==gpu&&str(summary,"formalAssetLoaded")=="true"&&str(summary,"assetFrozen")=="true","Observed GPU or frozen asset mismatch");
        for(auto kv:std::map<std::string,std::wstring>{{"formalAssetSha256",L"HAIRGPU_FORMAL_ASSET_SHA256"},{"formalTopologySha256",L"HAIRGPU_FORMAL_TOPOLOGY_SHA256"},{"generatorSettingsSha256",L"HAIRGPU_GENERATOR_SETTINGS_SHA256"}})
            need(str(summary,kv.first)==utf8(env.at(kv.second)),"Observed frozen member mismatch: "+kv.first);
        need(str(summary,"scenarioAssertionFailureCount")=="0","Viewer scenario assertion failed");
    }
}
Json evidenceIndex(const fs::path& directory){
    auto root=fs::canonical(directory);
    std::map<std::string,Json> items;
    for(const auto& e:fs::recursive_directory_iterator(root)){
        auto attr=GetFileAttributesW(e.path().c_str());
        need(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),"Reparse point in evidence");
        if(e.is_directory())continue;
        need(e.is_regular_file(),"Nonregular evidence file");
        auto name=relpath(e.path(),root);if(name=="run_result.json")continue;
        items.emplace(name,Json::record({{"sizeBytes",Json::number(fs::file_size(e.path()))},{"sha256",Json::string(sha256File(e.path()))}}));
    }
    need(!items.empty(),"Empty evidence index");return Json::record(std::move(items));
}
void verifyEvidenceIndex(const fs::path& directory,const Json& index){equal(evidenceIndex(directory),index,"artifact index");}
void reportDevelopmentMatrix(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& output){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);
    auto plan=experimentRunPlan(repo,false);
    auto prep=read(session/L"preparation_result.json"),identity=read(session/L"session.json");
    need(str(prep,"status")=="DEVELOPMENT_ASSET_READY"&&str(prep,"formalEvidence")=="false","Prepared development session required");
    equal(get(prep,"commit"),get(identity,"commit"),"session commit");
    equal(get(prep,"contractSha256"),get(plan,"contractSha256"),"contract identity");
    auto signedRecord=read(session/L"viewer_signature.json");
    need(sha256File(session/L"viewer_signature.json")==str(prep,"viewerSignatureEvidenceSha256")&&str(signedRecord,"signatureStatus")=="Valid","Signing evidence mismatch");
    equal(get(signedRecord,"viewerSha256"),get(prep,"viewerSha256"),"signed Viewer hash");
    equal(get(signedRecord,"thumbprint"),get(prep,"viewerSignatureThumbprint"),"signature thumbprint");
    auto manifest=read(session/L"development_asset"/L"development_asset_manifest.json");
    need(sha256File(session/L"development_asset"/L"development_asset_manifest.json")==str(prep,"assetManifestSha256"),"Asset manifest changed");
    for(auto keys:{std::pair<const char*,const char*>{"sourceAssetPath","sourceAssetSha256"},{"generatedTopologyPath","generatedTopologySha256"},{"generatorSettingsPath","generatorSettingsSha256"}}){
        auto p=fs::canonical(session/L"development_asset"/wide(str(manifest,keys.first)));
        need(inside(p,session/L"development_asset")&&sha256File(p)==str(manifest,keys.second),"Asset changed");
    }
    const auto root=session/L"development_runs"/L"formal_design_diagnostic";
    std::vector<Json> cases,aggregates,pairs,determinism,warnings;std::set<fs::path> expectedDirectories;
    using PairKey=std::tuple<std::string,std::string,std::string,std::string>;
    std::map<PairKey,std::map<std::string,Json>> paired;
    std::map<std::tuple<std::string,std::string,std::string,std::string>,std::vector<double>> groups;
    std::map<std::pair<std::string,std::string>,std::vector<Json>> repeatHashes;
    for(const auto& run:get(plan,"runs").array){
        const auto id=str(run,"caseId"),stage=str(run,"stage"),profile=str(run,"profile"),variant=str(run,"variant"),scenario=str(run,"scenario");
        auto dir=root/wide(stage)/wide(id);expectedDirectories.insert(fs::canonical(dir));
        auto result=read(dir/L"run_result.json");
        need(str(result,"status")=="CAPTURED_PENDING_FULL_VALIDATION"&&str(result,"formalEvidence")=="false"&&str(result,"runKey")==str(run,"runKey"),"Unaccepted case capture");
        verifyEvidenceIndex(dir,get(result,"artifactIndex"));
        auto guard=read(dir/L"process"/L"development_window_guard.json");
        need(str(guard,"status")=="PASS"&&str(guard,"referenceRevision")=="fixed-client-window-guard-v2"&&get(guard,"violations").kind==Json::Kind::Array&&get(guard,"violations").array.empty(),"Window guard failure");
        need(str(guard,"nativeExitCode")=="0"&&str(guard,"effectiveExitCode")=="0","Viewer failed");
        auto file=[&](const wchar_t* suffix){return dir/(wide(id)+suffix);};
        auto cfg=read(file(L"_case.json")),settings=read(file(L"_settings.json")),summary=read(file(L"_summary.json"));
        need(str(cfg,"case_id")==id&&str(cfg,"method")==variant&&str(cfg,"novelty01_design_scenario")==scenario,"Case identity mismatch");
        equal(get(cfg,"seed"),get(run,"seed"),"seed");equal(get(cfg,"repetition_index"),get(run,"repetition"),"repetition");
        equal(get(cfg,"measurement_frames"),get(run,"measurementFrames"),"measurement frames");equal(get(cfg,"warmup_frames"),get(run,"warmupFrames"),"warmup");
        auto timeline=read(dir/L"seeded_timeline.json");
        need(sha256File(dir/L"seeded_timeline.json")==str(cfg,"scenario_input_sha256"),"Timeline changed");
        auto physical=sha256Bytes(dumpJson(get(timeline,"events"))+"\n");
        need(physical==str(cfg,"physical_scenario_input_sha256"),"Physical input changed");
        auto env=read(dir/L"runtime_environment.json");std::map<std::wstring,std::wstring> environment;
        for(const auto& kv:env.object)environment.emplace(wide(kv.first),wide(value(kv.second)));
        validateObservedSettings(cfg,settings,summary,environment);
        if(variant=="B0")validateBaselineEvidence(dir,settings,summary);
        else {
            auto novelty=validateProposalTelemetry(file(L"_novelty01.csv"));
            equal(novelty,read(dir/L"development_novelty_audit.json"),"novelty telemetry audit");
        }
        for(const auto& kv:std::map<std::string,std::string>{{"commitSha","commit"},{"executableSha256","viewerSha256"},{"shaderBundleSha256","shaderBundleSha256"},{"assetManifestSha256","assetManifestSha256"}})equal(get(settings,kv.first),get(prep,kv.second),kv.first);
        auto telemetry=auditDevelopmentTelemetry(file(L"_frames.csv"),file(L"_telemetry.jsonl"),cfg);
        need(str(telemetry,"integrityPassed")=="true","Telemetry revalidation failed");
        auto visual=auditVisualBmp(file(L"_visual.bmp"),cfg);need(str(visual,"integrityPassed")=="true","Visual revalidation failed");
        auto hardware=auditProcessSamples(dir/L"process"/L"development_process_samples.jsonl",cfg);
        auto metrics=readMetrics(file(L"_frames.csv"));
        auto row=Json::record({{"profile",Json::string(profile)},{"stage",Json::string(stage)},{"caseId",Json::string(id)},{"variant",Json::string(variant)},
            {"scenario",Json::string(scenario)},{"seed",get(run,"seed")},{"repetition",get(run,"repetition")},{"runOrder",get(run,"runOrder")},
            {"scenarioInputSha256",get(cfg,"scenario_input_sha256")},{"physicalScenarioInputSha256",Json::string(physical)},
            {"p95ThresholdPassed",get(telemetry,"p95ThresholdPassed")},{"artifactIndexSha256",Json::string(sha256Bytes(dumpJson(get(result,"artifactIndex"))))}});
        row.object["hardwareAudit"]=hardware;
        row.object["performanceGatePassed"]=get(telemetry,"performanceGatePassed");
        for(auto& kv:metrics){row.object[kv.first]=kv.second;if(str(kv.second,"available")=="true"&&kv.first!="nanStateCount"&&kv.first!="infiniteStateCount"&&kv.first!="fatalFailure")groups[{profile,variant,scenario,kv.first}].push_back(med(kv.second));}
        for(auto metric:{"frameMilliseconds","gpuHairMilliseconds"})need(str(get(row,metric),"available")=="true","Missing timing metrics");
        auto key=PairKey{profile,scenario,str(run,"seed"),str(run,"repetition")};
        need(paired[key].emplace(variant,row).second,"Duplicate method in pair");
        if(profile=="determinism"){
            auto hashes=Json::record({});
            for(auto k:{"stateSequenceHash","compactionSequenceHash","finalPositionHash"}){auto it=summary.object.find(k);hashes.object[k]=it==summary.object.end()?Json{}:it->second;}
            repeatHashes[{variant,scenario}].push_back(hashes);
        }
        cases.push_back(std::move(row));
    }
    for(const auto& e:fs::recursive_directory_iterator(root))if(e.is_regular_file()&&e.path().filename()==L"run_result.json")need(expectedDirectories.count(fs::canonical(e.path().parent_path()))==1,"Unexpected case evidence");
    need(cases.size()==90&&paired.size()==45,"90/45 count failure");
    for(const auto& kv:paired){
        need(kv.second.size()==2&&kv.second.count("B0")&&kv.second.count("P"),"Incomplete B0/P pair");
        const auto& b=kv.second.at("B0");const auto& p=kv.second.at("P");
        equal(get(b,"scenarioInputSha256"),get(p,"scenarioInputSha256"),"paired timeline");equal(get(b,"physicalScenarioInputSha256"),get(p,"physicalScenarioInputSha256"),"paired physics");
        auto j=Json::record({{"profile",get(b,"profile")},{"scenario",get(b,"scenario")},{"seed",get(b,"seed")},{"repetition",get(b,"repetition")},
            {"scenarioInputHashMatch",Json::boolean(true)},{"physicalScenarioInputHashMatch",Json::boolean(true)},
            {"scenarioInputSha256",get(b,"scenarioInputSha256")},{"physicalScenarioInputSha256",get(b,"physicalScenarioInputSha256")}});
        for(const std::string m:{"frameMilliseconds","gpuHairMilliseconds"}){
            double x=med(get(b,m)),y=med(get(p,m));
            j.object[m+"B0Median"]=real(x);j.object[m+"PMedian"]=real(y);j.object[m+"DeltaMs"]=real(y-x);j.object[m+"ImprovementRate"]=x>0?real((x-y)/x):Json{};
        }pairs.push_back(std::move(j));
    }
    for(const auto& kv:groups){
        auto j=stats(kv.second,timing(std::get<3>(kv.first)));
        j.object["profile"]=Json::string(std::get<0>(kv.first));j.object["variant"]=Json::string(std::get<1>(kv.first));j.object["scenario"]=Json::string(std::get<2>(kv.first));j.object["metric"]=Json::string(std::get<3>(kv.first));aggregates.push_back(std::move(j));
    }
    for(const auto& kv:repeatHashes){
        bool available=kv.second.size()==2;for(const auto& h:kv.second)for(const auto& x:h.object)available=available&&x.second.kind!=Json::Kind::Null&&x.second.scalar!="0"&&!x.second.scalar.empty();
        bool matched=available&&dumpJson(kv.second[0])==dumpJson(kv.second[1]);
        determinism.push_back(Json::record({{"variant",Json::string(kv.first.first)},{"scenario",Json::string(kv.first.second)},
            {"status",Json::string(!available?"UNAVAILABLE":matched?"MATCH":"MISMATCH")},{"observations",Json::list(kv.second)}}));
    }
    auto out=fs::weakly_canonical(fs::absolute(output));
    need(!inside(out,root)&&!inside(out,repo)&&fs::create_directory(out),"Report output must be a fresh directory outside captures and repo");
    warnings.push_back(Json::string("Development only: GPU memory, full quality/soak, signing and formal gate parity remain unverified."));
    auto report=Json::record({{"schema",Json::string("hairsystem-cpp-development-statistical-report-v1")},{"formalEvidence",Json::boolean(false)},
        {"sessionId",get(identity,"sessionId")},{"commit",get(prep,"commit")},{"frameBudgetMilliseconds",real(frameBudget)},
        {"caseCount",Json::number(cases.size())},{"pairedCaseCount",Json::number(pairs.size())},{"caseRows",Json::list(cases)},
        {"aggregateRows",Json::list(aggregates)},{"pairedRows",Json::list(pairs)},{"determinismOutcomes",Json::list(determinism)},{"warnings",Json::list(warnings)}});
    writeNewJson(out/L"development_statistical_report.json",report);
    table(out/L"development_aggregate_table.csv",{"profile","variant","scenario","metric","count","mean","median","p95","p99","minimum","maximum","overBudgetRate"},aggregates);
    table(out/L"development_paired_b0_p.csv",{"profile","scenario","seed","repetition","scenarioInputHashMatch","physicalScenarioInputHashMatch","scenarioInputSha256","physicalScenarioInputSha256","frameMillisecondsB0Median","frameMillisecondsPMedian","frameMillisecondsDeltaMs","frameMillisecondsImprovementRate","gpuHairMillisecondsB0Median","gpuHairMillisecondsPMedian","gpuHairMillisecondsDeltaMs","gpuHairMillisecondsImprovementRate"},pairs);
    writeNewJson(out/L"development_integrity_gate.json",Json::record({{"schema",Json::string("hairsystem-cpp-development-gate-v1")},{"formalEvidence",Json::boolean(false)},{"status",Json::string("DEVELOPMENT_CAPTURE_INTEGRITY_PASS")},{"caseCount",Json::number(90)},{"pairCount",Json::number(45)},{"guardCount",Json::number(90)},{"formalCertification",Json::string("NOT_PERFORMED")},{"reportSha256",Json::string(sha256File(out/L"development_statistical_report.json"))}}));
}
void validateDevelopmentQualification(const fs::path& repo,const fs::path& session){
    auto q=read(session/L"development_qualification_capture"/L"result.json");
    need(str(q,"status")=="CAPTURED_PENDING_FULL_VALIDATION"&&str(q,"formalEvidence")=="false","Development qualification capture required");
    auto cyclesText=str(q,"thermalCycles");
    need(cyclesText=="1"||cyclesText=="2"||cyclesText=="3","Invalid thermal cycle count");
    const auto cycles=static_cast<unsigned>(cyclesText[0]-'0');
    auto plan=experimentRunPlan(repo,true,cycles);
    const auto& records=get(q,"capturedRuns");
    need(records.kind==Json::Kind::Array&&records.array.size()==30+2*cycles&&str(q,"runCount")==std::to_string(records.array.size()),"Qualification count mismatch");
    const auto& runs=get(plan,"runs").array;
    const auto& thermal=get(q,"thermalSamples");need(thermal.kind==Json::Kind::Array&&thermal.array.size()==cycles,"Qualification thermal evidence count mismatch");
    std::vector<double> loaded;for(const auto& sample:thermal.array)if(str(sample,"loaded")=="true"){
        auto t=number(str(get(sample,"loadedSample"),"gpuTemperatureC"));
        need(t&&*t>=0&&*t<=150&&str(sample,"temperatureC")==str(get(sample,"loadedSample"),"gpuTemperatureC"),"Invalid loaded thermal sample");
        loaded.push_back(*t);
    }
    bool plateau=loaded.size()>=2&&std::abs(loaded.back()-loaded[loaded.size()-2])<=3.0;
    need(str(q,"thermalPlateauObserved")== (plateau?"true":"false"),"Qualification thermal plateau mismatch");
    need(str(q,"thermalStatus")== (plateau?"PASS_LOADED_PLATEAU":loaded.empty()?"DIAGNOSTIC_ONLY_NOT_LOADED":"DIAGNOSTIC_ONLY_UNSTABLE"),"Qualification thermal classification mismatch");
    for(std::size_t i=0;i<runs.size();++i){
        const auto& run=runs[i];const auto& record=records.array[i];
        equal(get(run,"runKey"),get(record,"runKey"),"Qualification run order");
        auto base=session/L"development_runs"/L"qualification"/wide(str(run,"stage"))/wide(str(run,"caseId"));
        need(sha256File(base/L"run_result.json")==str(record,"resultSha256"),"Qualification result changed");
        auto result=read(base/L"run_result.json");
        need(str(result,"status")=="CAPTURED_PENDING_FULL_VALIDATION"&&str(result,"formalEvidence")=="false","Qualification case incomplete");
        equal(get(result,"runKey"),get(run,"runKey"),"Qualification case key");
        verifyEvidenceIndex(base,get(result,"artifactIndex"));
        auto cfg=read(base/(wide(str(run,"caseId"))+L"_case.json"));
        auto hardware=auditProcessSamples(base/L"process/development_process_samples.jsonl",cfg);
        equal(hardware,read(base/L"development_hardware_audit.json"),"Qualification resource recheck");
        need(str(hardware,"status")=="OBSERVED_WITHIN_LIMITS"||str(hardware,"status")=="THERMAL_OR_CLOCK_OUTCOME_MISSED","Qualification resource integrity failed");
        auto guard=read(base/L"process"/L"development_window_guard.json");
        need(str(guard,"status")=="PASS"&&str(guard,"nativeExitCode")=="0"&&str(guard,"effectiveExitCode")=="0"&&str(guard,"referenceRevision")=="fixed-client-window-guard-v2"&&get(guard,"violations").array.empty(),"Qualification window guard failed");
    }
}
Json checkDevelopmentReady(const fs::path& repoInput,const fs::path& sessionInput){
    auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);
    auto p=read(session/L"preparation_result.json"),identity=read(session/L"session.json");
    need(str(p,"status")=="DEVELOPMENT_ASSET_READY"&&str(p,"formalEvidence")=="false"&&str(identity,"formalEvidence")=="false","Prepared development session required");
    equal(get(p,"commit"),get(identity,"commit"),"session commit");
    equal(get(p,"sessionId"),get(identity,"sessionId"),"session id");
    auto verify=[&](const fs::path& file,const char* hash){need(fs::is_regular_file(file)&&sha256File(file)==str(p,hash),std::string("Prepared file changed: ")+hash);};
    auto viewer=repo/L"bin/Release/HairSystem/HairSystem.exe";
    verify(viewer,"viewerSha256");verify(session/L"viewer_signature.json","viewerSignatureEvidenceSha256");
    auto signature=verifyViewerSignature(viewer,str(p,"viewerSignatureThumbprint"));equal(get(signature,"viewerSha256"),get(p,"viewerSha256"),"signed viewer");
    verify(repo/L"docs/experiments/NOVELTY01_FORMAL_CONTRACT_7032.json","contractSha256");
    verify(repo/L"docs/sample_assets/final_runtime_suite_template.json","templateSha256");
    verify(repo/L"docs/sample_assets/novelty01_frozen_parameters.json","frozenParametersSha256");
    verify(repo/L"benchmarks/novelty01/hardware_profiles.json","hardwareProfilesSha256");
    need(shaderTreeSha256(repo)==str(p,"shaderBundleSha256"),"Shader tree changed");
    auto asset=session/L"development_asset";verify(asset/L"development_asset_manifest.json","assetManifestSha256");
    auto manifest=read(asset/L"development_asset_manifest.json");
    for(auto keys:{std::pair<const char*,const char*>{"sourceAssetPath","sourceAssetSha256"},{"generatedTopologyPath","generatedTopologySha256"},{"generatorSettingsPath","generatorSettingsSha256"}}){
        auto member=fs::canonical(asset/wide(str(manifest,keys.first)));
        need(inside(member,asset)&&sha256File(member)==str(manifest,keys.second),"Frozen member changed");
    }
    validateDevelopmentQualification(repo,session);
    auto q=read(session/L"development_qualification_capture/result.json");
    return Json::record({{"schema",Json::string("hairsystem-cpp-development-readiness-v1")},{"status",Json::string("DEVELOPMENT_READY_FOR_DIAGNOSTIC_MATRIX")},{"formalEvidence",Json::boolean(false)},{"commit",get(p,"commit")},{"sessionId",get(p,"sessionId")},{"preparationSha256",Json::string(sha256File(session/L"preparation_result.json"))},{"qualificationSha256",Json::string(sha256File(session/L"development_qualification_capture/result.json"))},{"qualificationRunCount",get(q,"runCount")},{"thermalStatus",get(q,"thermalStatus")},{"checkedAtUtc",Json::string(utcNow())}});
}
void captureDevelopmentMatrix(const fs::path& repo,const fs::path& session,const fs::path& git){
    validateDevelopmentQualification(repo,session);
    auto plan=experimentRunPlan(repo,false);
    auto dir=session/L"development_matrix_capture";need(fs::create_directory(dir),"Matrix capture already started");
    writeNewJson(dir/L"plan.json",plan);
    std::vector<Json> done;
    try{
        for(const auto& r:get(plan,"runs").array){
            runDevelopmentCase(repo,session,git,false,3,str(r,"runKey"));
            auto base=session/L"development_runs"/L"formal_design_diagnostic"/wide(str(r,"stage"))/wide(str(r,"caseId"));
            auto j=read(base/L"run_result.json");need(str(j,"status")=="CAPTURED_PENDING_FULL_VALIDATION","Run not captured");
            done.push_back(Json::record({{"runKey",get(r,"runKey")},{"resultSha256",Json::string(sha256File(base/L"run_result.json"))}}));
        }
        reportDevelopmentMatrix(repo,session,session/L"development_report");
        writeNewJson(dir/L"result.json",Json::record({{"status",Json::string("DEVELOPMENT_CAPTURE_INTEGRITY_PASS")},{"formalEvidence",Json::boolean(false)},{"capturedRuns",Json::list(done)}}));
    }catch(...){try{writeNewJson(dir/L"result.json",Json::record({{"status",Json::string("FAIL")},{"formalEvidence",Json::boolean(false)},{"capturedRuns",Json::list(done)}}));}catch(...){}throw;}
}
void archiveDevelopmentSession(const fs::path& input,const fs::path& output,const fs::path& tar){
    auto session=fs::canonical(input),out=fs::weakly_canonical(fs::absolute(output));
    auto gate=read(session/L"development_report"/L"development_integrity_gate.json");
    need(str(gate,"status")=="DEVELOPMENT_CAPTURE_INTEGRITY_PASS"&&str(gate,"formalEvidence")=="false","Development gate required");
    need(sha256File(session/L"development_report"/L"development_statistical_report.json")==str(gate,"reportSha256"),"Report changed");
    need(!inside(out,session)&&!inside(session,out)&&fs::create_directory(out),"Archive output must be fresh and separate");
    // Include every file in the package index, including the per-case result manifests.
    auto indexAll=[&](){std::map<std::string,Json> entries;
        for(const auto& e:fs::recursive_directory_iterator(session)){
            auto a=GetFileAttributesW(e.path().c_str());need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),"Reparse point in archive");
            if(e.is_directory())continue;need(e.is_regular_file(),"Nonregular archive file");
            entries.emplace(relpath(e.path(),session),Json::record({{"sha256",Json::string(sha256File(e.path()))},{"sizeBytes",Json::number(fs::file_size(e.path()))}}));
        }return Json::record(entries);};
    auto before=indexAll();writeNewJson(out/L"archive_source_index.json",before);
    auto zip=out/L"development_session.zip";
    auto r=runProcess({tar,session,out/L"archive_process",{L"-a",L"-cf",zip.wstring(),L"-C",session.wstring(),L"."},3600000});
    need(r.exitCode==0&&!r.timedOut&&fs::is_regular_file(zip),"Archive failed");
    auto extraction=out/L"verify_extracted";need(fs::create_directory(extraction),"Extraction directory exists");
    r=runProcess({tar,out,out/L"verify_process",{L"-xf",zip.wstring(),L"-C",extraction.wstring()},3600000});
    need(r.exitCode==0&&!r.timedOut,"Archive verification failed");
    std::map<std::string,Json> recovered;for(const auto& e:fs::recursive_directory_iterator(extraction)){
        auto a=GetFileAttributesW(e.path().c_str());need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),"Unexpected archive member");
        if(e.is_directory())continue;need(e.is_regular_file(),"Unexpected archive file");
        recovered.emplace(relpath(e.path(),extraction),Json::record({{"sha256",Json::string(sha256File(e.path()))},{"sizeBytes",Json::number(fs::file_size(e.path()))}}));
    }
    equal(before,Json::record(recovered),"archive round trip");equal(before,indexAll(),"source changed during archive");
    fs::remove_all(extraction);
    writeNewFile(out/L"development_session.zip.sha256",sha256File(zip)+"  development_session.zip\n");
    writeNewJson(out/L"archive_result.json",Json::record({{"formalEvidence",Json::boolean(false)},{"status",Json::string("DEVELOPMENT_ARCHIVE_VERIFIED")},{"zipSha256",Json::string(sha256File(zip))}}));
}
void reportingSelfTest(){
    hardwareSelfTest();
    // Exact behavior of the retired Python decision audit, including missing,
    // overlapping and invalid counter-source cases, stays covered natively.
    auto s=stats({8,9,10,11,12,13,14,15,17,20},true);
    need(std::abs(med(s)-12.5)<1e-12&&std::abs(*number(str(s,"p95"))-18.65)<1e-12,"Report statistics");
    auto no=stats({},false);need(str(no,"available")=="false","Missing report metric");
    auto path=fs::temp_directory_path()/(L"HairSystemReportTest_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    need(fs::create_directory(path),"Report test directory");
    try{
        auto log=path/L"decisions.jsonl";
        writeNewFile(log,"{\"frame\":0,\"full_dynamic_reason_mask\":1,\"used_full_dynamic\":true,\"decision_counter_valid\":false}\n{\"frame\":1,\"full_dynamic_reason_mask\":0,\"used_full_dynamic\":false,\"decision_counter_valid\":false}\n");
        auto decision=auditDecisionLog(log,0,2,true);need(str(decision,"status")=="OBSERVED"&&str(decision,"full_dynamic_frames")=="1","Decision audit");
        need(str(auditDecisionLog(log,0,3,true),"status")=="INCONCLUSIVE","Decision missing frame");
        auto checkDecision=[&](const wchar_t* name,const char* bytes,const char* expected){
            auto p=path/name;writeNewFile(p,bytes);auto v=auditDecisionLog(p,0,0,false);
            need(str(v,"status")==expected,"Decision audit regression");
            return v;
        };
        auto overlap=checkDecision(L"overlap.jsonl","{\"frame\":1,\"full_dynamic_reason_mask\":384,\"used_full_dynamic\":true,\"decision_counter_valid\":true,\"decision_counter_source_frame\":0}\n{\"frame\":2,\"full_dynamic_reason_mask\":0,\"used_full_dynamic\":false,\"decision_counter_valid\":false}\n","OBSERVED");
        need(str(get(overlap,"reason_counts"),"dynamic_ratio")=="1"&&str(get(overlap,"reason_counts"),"payload_overflow")=="1","Overlapping reason counts");
        checkDecision(L"duplicate.jsonl","{\"frame\":1,\"full_dynamic_reason_mask\":0,\"used_full_dynamic\":false,\"decision_counter_valid\":false}\n{\"frame\":1,\"full_dynamic_reason_mask\":0,\"used_full_dynamic\":false,\"decision_counter_valid\":false}\n","INVALID");
        checkDecision(L"legacy.jsonl","{\"frame\":1,\"used_full_dynamic\":true}\n","INCONCLUSIVE");
        checkDecision(L"no_source.jsonl","{\"frame\":1,\"full_dynamic_reason_mask\":256,\"used_full_dynamic\":true,\"decision_counter_valid\":false}\n","INVALID");
        checkDecision(L"repeat_source.jsonl","{\"frame\":1,\"full_dynamic_reason_mask\":256,\"used_full_dynamic\":true,\"decision_counter_valid\":true,\"decision_counter_source_frame\":0}\n{\"frame\":2,\"full_dynamic_reason_mask\":256,\"used_full_dynamic\":true,\"decision_counter_valid\":true,\"decision_counter_source_frame\":0}\n","INVALID");
        auto index=evidenceIndex(path);verifyEvidenceIndex(path,index);
        writeNewFile(path/L"extra.txt","changed");
        bool rejected=false;try{verifyEvidenceIndex(path,index);}catch(...){rejected=true;}need(rejected,"Extra evidence not rejected");
    }catch(...){std::error_code ec;fs::remove_all(path,ec);throw;}
    fs::remove_all(path);
}
}
