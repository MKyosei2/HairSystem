#include "FinalDatabase.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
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
using Rows=std::vector<Json>;
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
void need(bool b,const std::string& m){if(!b)throw std::runtime_error(m);}
bool truth(const Json& j){return (j.kind==Json::Kind::Bool&&j.scalar=="true")||(j.kind==Json::Kind::Number&&j.scalar=="1");}
unsigned count(const Json& j,unsigned fallback=0){if(j.kind==Json::Kind::Null)return fallback;need(j.kind==Json::Kind::Number||j.kind==Json::Kind::String,"Invalid counter");unsigned n=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),n);need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size(),"Invalid counter");return n;}
bool ends(const std::string& s,const std::string& e){return s.size()>=e.size()&&s.compare(s.size()-e.size(),e.size(),e)==0;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected JSON object "+utf8(p.wstring()));return j;}
Json first(std::initializer_list<Json> v){for(auto& j:v)if(j.kind!=Json::Kind::Null&&!j.scalar.empty())return j;return {};}
Json pick(const Json& sum,const Json& settings,const std::string& k){auto j=get(sum,k);if(j.kind!=Json::Kind::Null&&!j.scalar.empty())return j;for(auto s:{"observed","applied","requested"}){j=get(get(settings,s),k);if(j.kind!=Json::Kind::Null&&!j.scalar.empty())return j;}return {};}
fs::path resolve(const fs::path& config,const Json& j){need(j.kind==Json::Kind::String&&!j.scalar.empty(),"Configured path missing");auto p=fs::path(wide(j.scalar));return fs::weakly_canonical(p.is_absolute()?p:config.parent_path()/p);}
void safePath(const fs::path& p){auto a=GetFileAttributesW(p.c_str());need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),"Reparse/missing evidence path: "+utf8(p.wstring()));}
std::string relativeMember(const fs::path& p,const fs::path& root){auto r=p.lexically_relative(root);need(!r.empty()&&!r.is_absolute(),"Path not relative");for(auto& part:r)need(part!=L"..","Evidence path escape");return utf8(r.generic_wstring());}
Json record(const fs::path& p,const fs::path& root){safePath(p);return Json::record({{"path",Json::string(relativeMember(p,root))},{"sizeBytes",Json::number(fs::file_size(p))},{"sha256",Json::string(sha256File(p))}});}
std::vector<fs::path> treeFiles(const fs::path& dir){
    safePath(dir);std::vector<fs::path> r;for(auto& e:fs::recursive_directory_iterator(dir)){safePath(e.path());if(e.is_regular_file())r.push_back(e.path());else need(e.is_directory(),"Unexpected evidence member");}std::sort(r.begin(),r.end());return r;
}
std::vector<fs::path> markers(const fs::path& dir){
    std::vector<fs::path> r;for(auto& e:fs::directory_iterator(dir))if(e.is_regular_file()&&ends(utf8(e.path().filename().wstring()),"_COMPLETE.json"))r.push_back(e.path());std::sort(r.begin(),r.end());return r;
}
Json issue(const std::string& code,const std::string& phase="",const std::string& detail=""){auto j=Json::record({{"code",Json::string(code)}});if(!phase.empty())j.object["phase"]=Json::string(phase);if(!detail.empty())j.object["message"]=Json::string(detail);return j;}
std::map<std::string,unsigned> expectedCounts(const Json& cfg){
    const auto& methods=get(cfg,"methods"),scenarios=get(cfg,"scenarios");need(methods.kind==Json::Kind::Array&&scenarios.kind==Json::Kind::Array,"Methods/scenarios missing");std::set<std::string> m,s;for(auto& x:methods.array)need(!str(x,"code").empty()&&m.insert(str(x,"code")).second,"Duplicate method");for(auto& x:scenarios.array)need(!str(x,"code").empty()&&s.insert(str(x,"code")).second,"Duplicate scenario");need(m==std::set<std::string>{"B0","B6","B8"}&&s.size()==18,"PreNovelty requires B0/B6/B8 and 18 scenarios");
    unsigned d=0;for(auto& x:get(cfg,"determinism_replays").array){auto n=count(get(x,"repetitions"),1);need(n>0&&n<=1000,"Invalid replay count");d+=n;}auto l=get(cfg,"long_runs").array.size();need(d>0&&l>0&&l<=1000,"PreNovelty special runs missing");return {{"smoke",12},{"startup20",20},{"coverage18",54},{"determinism",d},{"soak30",static_cast<unsigned>(l)}};
}
Rows coverageIssues(const Rows& rows,const Json& cfg,unsigned seed){
    std::set<std::pair<std::string,std::string>> exp,obs;for(auto& m:get(cfg,"methods").array)for(auto& s:get(cfg,"scenarios").array)exp.emplace(str(m,"code"),str(s,"code"));Rows issues;
    for(auto& r:rows){auto k=std::make_pair(str(r,"method"),str(r,"scenario"));if(!obs.insert(k).second)issues.push_back(issue("coverage18_duplicate_identity","coverage18",k.first+"/"+k.second));if(count(get(r,"seed"))!=seed||!truth(get(r,"valid"))||!truth(get(r,"quality_gate_passed")))issues.push_back(issue("coverage18_run_failed","coverage18",str(r,"run_name")));}
    if(exp!=obs){auto j=issue("coverage18_matrix_mismatch","coverage18");Rows missing,extra;for(auto& k:exp)if(!obs.count(k))missing.push_back(Json::list({Json::string(k.first),Json::string(k.second)}));for(auto& k:obs)if(!exp.count(k))extra.push_back(Json::list({Json::string(k.first),Json::string(k.second)}));j.object["missing"]=Json::list(missing);j.object["unexpected"]=Json::list(extra);issues.push_back(j);}
    if(rows.size()!=exp.size())issues.push_back(issue("coverage18_row_count","coverage18"));return issues;
}
Json phase(const fs::path& root,const std::string& name,const Json& cfg,unsigned expected,unsigned seed,bool v2,Rows& issues){
    auto dir=root/wide(name);auto j=Json::record({{"phase",Json::string(name)},{"passed",Json::boolean(false)},{"files",Json::list({})}});auto before=issues.size();
    if(!fs::is_directory(dir)){issues.push_back(issue("phase_directory_missing",name));return j;}Rows records;
    auto must=[&](const wchar_t* f){auto p=dir/f;if(!fs::is_regular_file(p)){issues.push_back(issue("phase_summary_missing",name,utf8(p.wstring())));return false;}records.push_back(record(p,root));return true;};
    if(name=="startup20"){
        if(must(L"startup20_summary.json")){auto s=read(dir/L"startup20_summary.json");auto runs=get(s,"runs");unsigned n=0;for(auto& r:runs.array)if(truth(get(r,"passed")))++n;bool ok=truth(get(s,"passed"))&&count(get(s,"requestedRepetitions"))==20&&count(get(s,"completedRepetitions"))==20&&runs.array.size()==20&&n==20;if(!ok)issues.push_back(issue("startup20_failed",name));j.object["requestedRepetitions"]=get(s,"requestedRepetitions");j.object["completedRepetitions"]=get(s,"completedRepetitions");j.object["runRecordCount"]=Json::number(runs.array.size());j.object["passedRunCount"]=Json::number(n);j.object["viewerSha256"]=get(s,"viewerSha256");}
    }else{
        for(auto f:{L"suite_preflight.json",L"suite_metrics.csv",L"suite_metrics.json",L"final_runtime_suite.sqlite",L"suite_post_gates.json",L"suite_summary.json",L"final_runtime_suite_artifacts.zip"})must(f);if(v2)must(L"suite_dry_run.json");
        if(issues.size()==before){
            auto pre=read(dir/L"suite_preflight.json"),post=read(dir/L"suite_post_gates.json"),sum=read(dir/L"suite_summary.json"),metrics=read(dir/L"suite_metrics.json");
            auto n=count(get(sum,"selectedRunCount")),c=count(get(sum,"completedRowCount")),v=count(get(sum,"validRunCount")),q=count(get(sum,"qualityPassCount")),exit=count(get(sum,"worstExitCode"),999);auto marks=markers(dir);auto rows=get(metrics,"rows");
            if(!v2)expected=n;
            bool ok=expected>0&&n==expected&&c==expected&&v==expected&&marks.size()==expected&&exit==0&&get(pre,"problems").kind==Json::Kind::Array&&get(pre,"problems").array.empty()&&truth(get(post,"passed"))&&get(post,"issues").kind==Json::Kind::Array&&get(post,"issues").array.empty()&&truth(get(sum,"postSuiteGatesPassed"));
            if(v2){ok=ok&&q==expected&&rows.kind==Json::Kind::Array&&rows.array.size()==expected;if(name=="coverage18"){auto ci=coverageIssues(rows.array,cfg,seed);issues.insert(issues.end(),ci.begin(),ci.end());}}
            if(!ok)issues.push_back(issue("phase_failed",name));j.object["selectedRunCount"]=Json::number(n);j.object["completedRowCount"]=Json::number(c);j.object["validRunCount"]=Json::number(v);j.object["qualityPassCount"]=Json::number(q);j.object["worstExitCode"]=Json::number(exit);j.object["metricRowCount"]=Json::number(rows.array.size());j.object["completeMarkerCount"]=Json::number(marks.size());j.object["runtimeBranch"]=get(sum,"runtimeBranch");j.object["runtimeCommitSha"]=get(sum,"runtimeCommitSha");
        }
    }
    j.object["expectedRunCount"]=Json::number(expected);j.object["passed"]=Json::boolean(issues.size()==before);j.object["files"]=Json::list(records);return j;
}
struct Temp{fs::path p;explicit Temp(const fs::path& parent){p=parent/(L"HairNativeArchive_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(p),"Archive staging collision");}~Temp(){std::error_code e;fs::remove_all(p,e);}};
std::string git(const fs::path& exe,const fs::path& repo,const fs::path& log,std::vector<std::wstring> args){auto r=runProcess({exe,repo,log,std::move(args),30000});need(r.exitCode==0&&!r.timedOut,"Git identity probe failed");return trim(readFile(log/L"stdout.log"));}
using Members=std::map<std::string,fs::path>;
void addTree(Members& m,const fs::path& root,const std::string& prefix,const std::set<fs::path>& exclude={}){
    for(auto& p:treeFiles(root)){if(exclude.count(p))continue;auto n=utf8(p.filename().wstring());if(ends(n,".tmp")||n.find(".tmp.")!=std::string::npos)continue;need(m.emplace(prefix+relativeMember(p,root),p).second,"Duplicate archive member");}
}
std::string zip(const Members& m,const fs::path& archive,const fs::path& tar,const fs::path& scratch){
    need(!m.empty()&&!fs::exists(archive),"Existing/empty archive");auto stage=scratch/L"package",extract=scratch/L"extract";need(fs::create_directories(stage)&&fs::create_directories(extract),"Archive staging collision");std::map<std::string,std::string> hashes;
    for(auto& kv:m){auto p=stage/fs::path(wide(kv.first));fs::create_directories(p.parent_path());fs::copy_file(kv.second,p);auto h=sha256File(kv.second);need(sha256File(p)==h,"Archive staging hash mismatch");hashes[kv.first]=h;}
    auto tmp=scratch/L"archive.zip";auto r=runProcess({tar,stage,scratch/L"create_logs",{L"-a",L"-cf",tmp.wstring(),L"-C",stage.wstring(),L"."},3600000});need(!r.timedOut&&r.exitCode==0&&fs::is_regular_file(tmp),"ZIP creation failed");r=runProcess({tar,extract,scratch/L"verify_logs",{L"-xf",tmp.wstring(),L"-C",extract.wstring()},3600000});need(!r.timedOut&&r.exitCode==0,"ZIP extraction failed");std::map<std::string,std::string> actual;for(auto& p:treeFiles(extract))actual[relativeMember(p,extract)]=sha256File(p);need(actual==hashes,"Archive round-trip mismatch");
    for(auto& kv:m)need(sha256File(kv.second)==hashes.at(kv.first),"Evidence changed during packaging");need(MoveFileExW(tmp.c_str(),archive.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"ZIP publication failed");auto digest=sha256File(archive);auto side=archive;side+=L".sha256";writeNewFile(side,digest+"  "+utf8(archive.filename().wstring())+"\n");return digest;
}
std::string xml(std::string s){std::string r;for(auto c:s){if(c=='&')r+="&amp;";else if(c=='<')r+="&lt;";else if(c=='>')r+="&gt;";else if(c=='"')r+="&quot;";else r+=c;}return r;}
void bar(const fs::path& out,const std::string& title,const std::string& subtitle,const SqlRows& rows){
    std::vector<std::pair<std::string,double>> points;double maxv=1e-9;for(auto& r:rows.rows){auto v=get(r,"value");if(v.kind==Json::Kind::Null)continue;auto d=std::stod(v.scalar);need(std::isfinite(d)&&d>=0,"Invalid plot metric");points.push_back({str(r,"label"),d});maxv=std::max(maxv,d);}need(!points.empty(),"Coverage graph has no data");std::ostringstream s;s.imbue(std::locale::classic());s<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1280\" height=\""<<140+40*points.size()<<"\"><rect width=\"100%\" height=\"100%\" fill=\"white\"/><g font-family=\"Segoe UI,sans-serif\"><text x=\"40\" y=\"42\" font-size=\"28\" font-weight=\"700\">"<<xml(title)<<"</text><text x=\"40\" y=\"66\" font-size=\"14\">"<<xml(subtitle)<<"</text>";std::size_t i=0;for(auto& p:points){auto y=80+i++*40;double w=920*p.second/maxv;s<<"<text x=\"248\" y=\""<<y+20<<"\" text-anchor=\"end\" font-size=\"14\">"<<xml(p.first)<<"</text><rect x=\"260\" y=\""<<y<<"\" width=\""<<w<<"\" height=\"28\" rx=\"4\" fill=\"#4e79a7\"/><text x=\""<<268+w<<"\" y=\""<<y+20<<"\" font-size=\"14\">"<<std::fixed<<std::setprecision(3)<<p.second<<"</text>";}s<<"</g></svg>\n";writeNewFile(out,s.str());
}
Json detailed(const fs::path& root,const fs::path& cp,const Json& cfg,unsigned seed){
    auto analysis=root/L"analysis";need(fs::create_directory(analysis),"Existing analysis evidence must be preserved");auto database=analysis/L"validated_evidence.sqlite";auto base=str(cfg,"experiment_name");if(base.empty())base="Novelty01_PreNovelty_Complete";std::map<std::string,Json> counts;std::uint64_t total=0;std::vector<fs::path> artifacts;
    {
        NativeSqlite db(database);initializeFinalDatabase(db,resolve(cp,get(get(cfg,"source"),"schema")));
        for(auto phaseName:{"coverage18","determinism","soak30"}){auto dir=root/wide(phaseName);unsigned n=0;for(auto& m:markers(dir)){auto raw=utf8(m.filename().wstring());raw.resize(raw.size()-std::string("_COMPLETE.json").size());auto sum=read(dir/(wide(raw)+L"_summary.json")),settings=read(dir/(wide(raw)+L"_settings.json"));
            auto method=first({pick(sum,settings,"observedMethodCode"),pick(sum,settings,"methodCode"),get(sum,"appliedMethodCode"),get(sum,"requestedMethodCode")});auto scenario=first({get(sum,"scenario"),pick(sum,settings,"scenario")});auto asset=first({get(sum,"formalAssetPath"),get(settings,"formalAssetPath")});auto name=asset.scalar.empty()?Json::string("frozen_100k_asset"):path(fs::path(wide(asset.scalar)).filename());
            auto meta=Json::record({{"experiment_name",Json::string(base+"__"+phaseName)},{"method_code",method},{"scenario_code",scenario},{"asset_name",name},{"run_name",Json::string(std::string(phaseName)+"__"+raw)},{"operator_name",Json::string("prenovelty-complete-v2-native")},{"notes",Json::string(std::string("phase=")+phaseName)}});
            importFinalRun(db,meta,dir,raw);++n;++total;}counts[phaseName]=Json::number(n);}
        auto suite=str(cfg,"suite_name");if(suite.empty())suite="prenovelty_complete_v2";auto coverage=get(read(root/L"coverage18/suite_metrics.json"),"rows");need(coverageIssues(coverage.array,cfg,seed).empty(),"Coverage changed during import");
        for(auto& method:get(cfg,"methods").array)for(auto& scenario:get(cfg,"scenarios").array)db.insert("scenario_coverage",Json::record({{"suite_name",Json::string(suite)},{"scenario_code",get(scenario,"code")},{"required_method_code",get(method,"code")},{"category",Json::string("coverage18")},{"is_present",Json::number(1)},{"notes",Json::string("seed="+std::to_string(seed))},{"created_at",Json::string(utcNow())}}));
        auto graph=analysis/L"graphs";fs::create_directory(graph);std::string filter=" FROM runtime_runs WHERE is_valid=1 AND run_name LIKE 'coverage18__%' ";
        for(auto spec:std::vector<std::vector<std::string>>{{"method_average_fps.svg","Average FPS by method","Coverage18 only; higher is better","method_code","avg_fps"},{"scenario_p99_frame_ms.svg","P99 frame time by scenario","Coverage18 only; milliseconds, lower is better","scenario_code","p99_frame_ms"},{"method_average_hair_gpu_ms.svg","Average hair GPU time by method","Coverage18 only; milliseconds, lower is better","method_code","avg_hair_gpu_ms"}}){auto p=graph/wide(spec[0]);bar(p,spec[1],spec[2],db.query("SELECT "+spec[3]+" AS label, AVG("+spec[4]+") AS value"+filter+"GROUP BY "+spec[3]+" ORDER BY "+spec[3]));artifacts.push_back(p);}
        db.query("PRAGMA wal_checkpoint(TRUNCATE)");
    }
    auto excel=analysis/L"formal_results.xlsx";finalWorkbookExport(database,excel);auto report=analysis/L"formal_report.md";writeNewFile(report,"# Pre-novelty complete formal report\n\n- Imported validated runs: "+std::to_string(total)+"\n- Coverage: B0/B6/B8 across 18 scenarios at seed "+std::to_string(seed)+".\n- Smoke is excluded from statistical imports.\n- GTX 1660: theoretical projection only.\n");artifacts.insert(artifacts.end(),{database,excel,report});
    Rows records;for(auto& p:artifacts)records.push_back(record(p,root));auto manifest=Json::record({{"schemaVersion",Json::string("hairgpu-formal-postprocess-v2")},{"generatedUtc",Json::string(utcNow())},{"importedRunCount",Json::number(total)},{"importedByPhase",Json::record(counts)},{"analysisPhases",parseJson(R"(["coverage18","determinism","soak30"])")},{"artifacts",Json::list(records)}});manifest.object["manifestSha256"]=Json::string(sha256Bytes(dumpJson(manifest)));auto post=analysis/L"postprocess_manifest.json";writeNewJson(post,manifest);records.push_back(record(post,root));return Json::record({{"passed",Json::boolean(true)},{"importedRunCount",Json::number(total)},{"importedByPhase",Json::record(counts)},{"files",Json::list(records)}});
}
}
int preNoveltyAggregate(const fs::path& rootInput,const fs::path& cpInput,const fs::path& repoInput,const fs::path& gitExe,const fs::path& tarExe,unsigned seed,bool v2){
    try{
        auto root=fs::canonical(rootInput),cp=fs::canonical(cpInput),repo=fs::canonical(repoInput);auto cfg=read(cp);auto complete=root/L"complete_manifest.json",archive=root/L"prenovelty_complete_evidence.zip",side=root/L"prenovelty_complete_evidence.zip.sha256";need(!fs::exists(complete)&&!fs::exists(archive)&&!fs::exists(side),"Existing completion evidence must be preserved");
        Temp scratch(root.parent_path());Rows issues,phases;std::map<std::string,unsigned> expected=v2?expectedCounts(cfg):std::map<std::string,unsigned>{};for(auto name:{"smoke","startup20","coverage18","determinism","soak30"}){if(!v2&&std::string(name)=="coverage18")continue;phases.push_back(phase(root,name,cfg,expected[name],seed,v2,issues));}
        Rows bad;for(auto& p:treeFiles(root)){auto n=utf8(p.filename().wstring());if(ends(n,"_ERROR.json")||ends(n,"_INCOMPLETE.json")||ends(n,"_RUNNING.json")||ends(n,".run.lock"))bad.push_back(Json::string(relativeMember(p,root)));}if(!bad.empty()){auto j=issue("bad_markers");j.object["paths"]=Json::list(bad);issues.push_back(j);}
        auto branch=git(gitExe,repo,scratch.p/L"branch",{L"branch",L"--show-current"}),commit=git(gitExe,repo,scratch.p/L"commit",{L"rev-parse",L"HEAD"}),dirty=git(gitExe,repo,scratch.p/L"status",{L"status",L"--porcelain",L"--untracked-files=normal"});if(branch.empty()||commit.size()!=40||!dirty.empty())issues.push_back(issue("repository_identity_invalid","",dirty));
        for(auto& phase:phases){if(!str(phase,"runtimeBranch").empty()&&str(phase,"runtimeBranch")!=branch)issues.push_back(issue("phase_branch_mismatch",str(phase,"phase")));if(!str(phase,"runtimeCommitSha").empty()&&str(phase,"runtimeCommitSha")!=commit)issues.push_back(issue("phase_commit_mismatch",str(phase,"phase")));}
        auto manifest=resolve(cp,get(get(cfg,"source"),"asset_manifest")),bundle=manifest.parent_path(),lock=bundle/L"frozen_bundle_lock.json";if(!fs::is_regular_file(manifest))issues.push_back(issue("frozen_manifest_missing"));if(v2&&!fs::is_regular_file(lock))issues.push_back(issue("frozen_lock_missing"));
        Json post=Json::record({{"passed",Json::boolean(false)}}),snapshot=Json::record({});
        if(issues.empty()&&v2)try{verifyFormalAsset(bundle);post=detailed(root,cp,cfg,seed);Members members;addTree(members,bundle,"frozen_asset_bundle/");Rows records;for(auto& kv:members)records.push_back(record(kv.second,bundle));auto dir=scratch.p/L"snapshot";fs::create_directory(dir);auto digest=zip(members,root/L"frozen_asset_bundle_snapshot.zip",tarExe,dir);snapshot=Json::record({{"fileCount",Json::number(records.size())},{"bundleTreeSha256",Json::string(sha256Bytes(dumpJson(Json::list(records))))},{"snapshotSha256",Json::string(digest)}});}catch(const std::exception& e){issues.push_back(issue("postprocess_failed","",e.what()));}
        bool passed=issues.empty()&&(!v2||truth(get(post,"passed")));auto j=Json::record({{"schemaVersion",Json::string(v2?"hairgpu-prenovelty-complete-v2":"hairgpu-prenovelty-complete-v1")},{"generatedUtc",Json::string(utcNow())},{"status",Json::string(passed?"COMPLETE":"INCOMPLETE")},{"passed",Json::boolean(passed)},{"repository",Json::record({{"root",path(repo)},{"branch",Json::string(branch)},{"commitSha",Json::string(commit)},{"cleanWorktree",Json::boolean(dirty.empty())}})},{"configuration",Json::record({{"path",path(cp)},{"sha256",Json::string(sha256File(cp))},{"coverageSeed",Json::number(seed)}})},{"phases",Json::list(phases)},{"issues",Json::list(issues)},{"archiveFileName",Json::string("prenovelty_complete_evidence.zip")},{"archiveSha256Sidecar",Json::string("prenovelty_complete_evidence.zip.sha256")}});
        auto assetHash=fs::is_regular_file(manifest)?Json::string(sha256File(manifest)):Json::string("");if(v2){j.object["postprocess"]=post;j.object["frozenAsset"]=Json::record({{"manifestPath",path(manifest)},{"manifestSha256",assetHash},{"lockPath",path(lock)},{"lockSha256",fs::is_regular_file(lock)?Json::string(sha256File(lock)):Json::string("")},{"snapshot",snapshot},{"regenerationPolicy",Json::string("explicit-refreeze-only")}});j.object["gtx1660ClaimPolicy"]=parseJson(R"({"status":"theoretical_projection_only","formalEvidence":false,"futureWork":"Physical GTX 1660-class execution using the same frozen workload."})");}else j.object["frozenAssetManifest"]=Json::record({{"available",Json::boolean(fs::is_regular_file(manifest))},{"path",path(manifest)},{"sha256",assetHash}});
        j.object["manifestSha256"]=Json::string(sha256Bytes(dumpJson(j)));
        // Publish a successful completion marker only after the archive has
        // round-tripped; the archive contains precisely the staged marker.
        if(passed){auto staged=scratch.p/L"complete_manifest.json";writeNewJson(staged,j);Members m;addTree(m,root,"results/");m.emplace("configuration/"+utf8(cp.filename().wstring()),cp);m.emplace("complete_manifest.json",staged);auto dir=scratch.p/L"evidence";fs::create_directory(dir);zip(m,archive,tarExe,dir);need(MoveFileExW(staged.c_str(),complete.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Completion publication failed");}else writeNewJson(complete,j);
        std::cout<<dumpJson(j)<<"\n";return passed?0:2;
    }catch(const std::exception& e){std::cerr<<"PreNovelty aggregation failed: "<<e.what()<<"\n";return 3;}
}
void preNoveltySelfTest(){
    auto config=parseJson(R"({"methods":[{"code":"B0"},{"code":"B6"},{"code":"B8"}],"scenarios":[],"determinism_replays":[{"repetitions":5},{"repetitions":5},{"repetitions":5}],"long_runs":[{},{},{},{}]})");
    for(unsigned i=1;i<=18;++i)config.object["scenarios"].array.push_back(Json::record({{"code",Json::string("S"+std::string(i<10?"0":"")+std::to_string(i))}}));
    auto n=expectedCounts(config);need(n==std::map<std::string,unsigned>{{"smoke",12},{"startup20",20},{"coverage18",54},{"determinism",15},{"soak30",4}},"PreNovelty exact counts");Rows rows;
    for(auto& m:get(config,"methods").array)for(auto& s:get(config,"scenarios").array)rows.push_back(Json::record({{"method",get(m,"code")},{"scenario",get(s,"code")},{"seed",Json::number(1103)},{"valid",Json::number(1)},{"quality_gate_passed",Json::number(1)}}));
    need(coverageIssues(rows,config,1103).empty(),"Valid coverage matrix");rows[0].object["seed"]=Json::number(99);need(!coverageIssues(rows,config,1103).empty(),"Wrong coverage seed accepted");rows[0]=rows[1];need(!coverageIssues(rows,config,1103).empty(),"Duplicate coverage accepted");
}
void preNoveltySourceContracts(const fs::path& repo){
    auto batch=readFile(repo/L"tools/final_stage/Run_Final_Runtime_Suite.bat");for(auto k:{"!COMPLETE_ROOT!\\smoke","!COMPLETE_ROOT!\\startup20","!COMPLETE_ROOT!\\coverage18","!COMPLETE_ROOT!\\determinism","!COMPLETE_ROOT!\\soak30","--prenovelty-aggregate","--bundle-lock"," ensure"," refreeze","if /I \"%MODE%\"==\"prenovelty-coverage18\" set \"FILTER_ARGS=--only-seed 1103\""})need(batch.find(k)!=std::string::npos,std::string("PreNovelty launcher contract missing ")+k);
    need(batch.find("if /I \"%MODE%\"==\"prenovelty-coverage18\" set \"FILTER_ARGS=--only-scenario")==std::string::npos,"Coverage scenario filter forbidden");
    auto a=batch.find("if /I \"%MODE%\"==\"prenovelty-complete\""),b=batch.find("if /I \"%MODE%\"==\"phase13-full\"",a);need(a!=std::string::npos&&b!=std::string::npos&&batch.substr(a,b-a).find("--force")==std::string::npos,"Implicit refreeze forbidden");
    auto source=readFile(repo/L"tools/final_stage/native/PreNoveltyArchive.cpp");for(auto k:{"validated_evidence.sqlite","formal_results.xlsx","formal_report.md","method_average_fps.svg","scenario_p99_frame_ms.svg","method_average_hair_gpu_ms.svg","run_name LIKE 'coverage18__%'","base+\"__\"+phaseName","{\"coverage18\",\"determinism\",\"soak30\"}"})need(source.find(k)!=std::string::npos,std::string("PreNovelty analysis contract missing ")+k);
}
}
