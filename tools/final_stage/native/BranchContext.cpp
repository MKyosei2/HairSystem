#include "Foundation.h"
#include <algorithm>
#include <iomanip>
#include <regex>
#include <sstream>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
const Json null;
void need(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?null:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected JSON object");return j;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
std::string safe(std::string s){s=std::regex_replace(trim(s),std::regex("[^A-Za-z0-9._-]+"),"_");auto a=s.find_first_not_of("._-");return a==std::string::npos?"unknown":s.substr(a,std::min<std::size_t>(96,s.find_last_not_of("._-")-a+1));}
std::string env(const wchar_t* name){auto n=GetEnvironmentVariableW(name,nullptr,0);if(!n)return {};std::wstring s(n,L'\0');auto got=GetEnvironmentVariableW(name,s.data(),n);if(!got||got>=n)return {};s.resize(got);return trim(utf8(s));}
struct Git{
    fs::path repo,exe,logs;unsigned index=0;
    std::string call(std::vector<std::wstring> a,bool optional=false){
        auto dir=logs/std::to_wstring(++index);auto r=runProcess({exe,repo,dir,std::move(a),20000});
        if(r.timedOut||r.exitCode){if(optional)return {};throw std::runtime_error("Git branch context command failed: "+utf8(dir.wstring()));}
        return trim(readFile(dir/L"stdout.log"));
    }
};
Json detect(Git& git,bool allowDetached,bool useActions=true){
    auto commit=git.call({L"rev-parse",L"HEAD"});need(commit.size()==40&&commit.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos,"Invalid Git commit");
    for(auto& c:commit)if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');
    auto branch=git.call({L"branch",L"--show-current"},true);std::string source="git_branch_show_current";
    if(branch.empty()){branch=git.call({L"symbolic-ref",L"--quiet",L"--short",L"HEAD"},true);source="git_symbolic_ref";}
    if(branch.empty()&&useActions){
        auto head=env(L"GITHUB_HEAD_REF"),ref=env(L"GITHUB_REF_NAME");
        if(!head.empty()){branch=head;source="GITHUB_HEAD_REF";}
        else if(!ref.empty()&&(ref.size()<6||ref.substr(ref.size()-6)!="/merge")){branch=ref;source="GITHUB_REF_NAME";}
    }
    bool detached=branch.empty();
    if(detached){need(allowDetached,"Named branch required; detached is diagnostic only");branch="detached-"+commit.substr(0,12);source="detached_commit_fallback";}
    return Json::record({{"schemaVersion",Json::string("hairgpu-suite-branch-context-v1")},{"branch",Json::string(branch)},{"commitSha",Json::string(commit)},{"commitShortSha",Json::string(commit.substr(0,12))},{"detachedHead",Json::boolean(detached)},{"detectionSource",Json::string(source)},{"upstream",Json::string(git.call({L"rev-parse",L"--abbrev-ref",L"--symbolic-full-name",L"@{upstream}"},true))},{"originUrl",Json::string(git.call({L"remote",L"get-url",L"origin"},true))}});
}
fs::path resolve(const fs::path& base,const Json& j){need(j.kind==Json::Kind::String&&!j.scalar.empty(),"Expected configured path");auto p=fs::path(wide(j.scalar));return fs::weakly_canonical(p.is_absolute()?p:base/p);}
void immutable(const fs::path& p,const Json& j){
    if(fs::exists(p)){need(dumpJson(read(p))==dumpJson(j),"Existing context contents differ; use new output");return;}
    fs::create_directories(p.parent_path());writeNewJson(p,j);
}
Json materialize(const fs::path& configInput,const fs::path& overrideOutput,const fs::path& envInput,const Json& context){
    auto config=fs::canonical(configInput),base=config.parent_path();auto hash=sha256File(config);auto resolved=read(config);
    auto output=overrideOutput.empty()?resolve(base,get(resolved,"outputs_dir")):fs::weakly_canonical(fs::absolute(overrideOutput));
    auto branch=str(context,"branch"),commit=str(context,"commitSha");need(!branch.empty()&&commit.size()==40,"Invalid branch context");
    auto contextFile=output/L"suite_branch_context.json";
    if(fs::exists(contextFile)){auto old=read(contextFile);need(str(old,"branch")==branch&&str(old,"commitSha")==commit&&str(old,"originalConfigSha256")==hash,"Output belongs to another branch, commit or configuration");}
    auto root=output/L".suite_context"/wide(safe(branch))/wide(commit.substr(0,12)),timelineRoot=root/L"timelines",resolvedFile=root/L"resolved_suite_config.json";
    auto& source=resolved.object["source"];if(source.kind==Json::Kind::Null)source=Json::record({});need(source.kind==Json::Kind::Object,"source must be an object");
    for(auto k:{"viewer_exe","schema","asset_manifest","shader_root"})if(!str(source,k).empty())source.object[k]=path(resolve(base,get(source,k)));
    if(!str(resolved,"hardware_profiles").empty())resolved.object["hardware_profiles"]=path(resolve(base,get(resolved,"hardware_profiles")));
    auto& scenarios=resolved.object["scenarios"];if(scenarios.kind==Json::Kind::Null)scenarios=Json::list({});need(scenarios.kind==Json::Kind::Array,"scenarios must be an array");
    std::vector<std::pair<fs::path,Json>> pending;std::vector<std::pair<fs::path,std::string>> inputs;
    for(unsigned i=0;i<scenarios.array.size();++i){
        auto& s=scenarios.array[i];need(s.kind==Json::Kind::Object,"Scenario must be an object");
        auto original=resolve(base,get(s,"timeline"));auto t=read(original);auto h=sha256File(original);inputs.emplace_back(original,h);
        std::map<std::string,Json> assertions=get(t,"assertions").object;for(auto& kv:get(s,"assertions").object)assertions[kv.first]=kv.second;
        if(!assertions.empty())t.object["assertions"]=s.object["assertions"]=Json::record(assertions);
        t.object["materializedFrom"]=path(original);t.object["materializedFromSha256"]=Json::string(h);t.object["materializedForBranch"]=Json::string(branch);t.object["materializedForCommitSha"]=Json::string(commit);
        std::ostringstream name;name<<std::setw(2)<<std::setfill('0')<<i<<"_"<<safe(str(s,"code").empty()?"scenario":str(s,"code"))<<".json";
        auto target=timelineRoot/wide(name.str());pending.emplace_back(target,t);s.object["timeline"]=path(target);
    }
    source.object["required_branch"]=source.object["detected_branch"]=Json::string(branch);source.object["detected_commit_sha"]=Json::string(commit);
    source.object["branch_detection_source"]=get(context,"detectionSource");source.object["original_config_path"]=path(config);source.object["original_config_sha256"]=Json::string(hash);
    resolved.object["outputs_dir"]=path(output);resolved.object["telemetry_dir"]=path(output/L"telemetry");
    resolved.object["branch_policy"]=Json::record({{"mode",Json::string("detect_current")},{"allowDetachedHead",get(context,"detachedHead")},{"preventCrossBranchOutputReuse",Json::boolean(true)}});
    resolved.object["resolved_runtime_context"]=context;
    auto payload=context;payload.object["originalConfigPath"]=path(config);payload.object["originalConfigSha256"]=Json::string(hash);payload.object["resolvedConfigPath"]=path(resolvedFile);payload.object["outputDirectory"]=path(output);payload.object["sourceTimelinesModified"]=Json::boolean(false);
    need(sha256File(config)==hash,"Configuration changed");for(auto& v:inputs)need(sha256File(v.first)==v.second,"Timeline changed");
    // Validate all preexisting members before writing; never replace evidence.
    pending.emplace_back(resolvedFile,resolved);pending.emplace_back(contextFile,payload);
    for(auto& v:pending)if(fs::exists(v.first))need(dumpJson(read(v.first))==dumpJson(v.second),"Conflicting context file");
    auto envFile=fs::absolute(envInput);std::string bytes="HAIRGPU_RESOLVED_CONFIG="+utf8(resolvedFile.wstring())+"\nHAIRGPU_RESOLVED_OUTPUT="+utf8(output.wstring())+"\nHAIRGPU_DETECTED_BRANCH="+branch+"\nHAIRGPU_DETECTED_COMMIT="+commit+"\n";
    if(fs::exists(envFile))need(readFile(envFile)==bytes,"Conflicting environment file");
    for(auto& v:pending)immutable(v.first,v.second);
    if(!fs::exists(envFile)){fs::create_directories(envFile.parent_path());writeNewFile(envFile,bytes);}
    return Json::record({{"branch",Json::string(branch)},{"commitSha",Json::string(commit)},{"resolvedConfig",path(resolvedFile)},{"outputDirectory",path(output)}});
}
fs::path scratch(){auto p=fs::temp_directory_path()/(L"HairBranchContext_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(p),"Branch context scratch exists");return p;}
}
Json materializeBranchContext(const fs::path& repo,const fs::path& git,const fs::path& config,const fs::path& output,const fs::path& envFile,bool allowDetached){
    auto logs=scratch();Git g{fs::canonical(repo),fs::canonical(git),logs};need(fs::exists(g.repo/L".git"),"Expected worktree root");
    auto context=detect(g,allowDetached);auto result=materialize(config,output,envFile,context);
    need(str(detect(g,allowDetached),"commitSha")==str(context,"commitSha")&&str(detect(g,allowDetached),"branch")==str(context,"branch"),"Git identity changed");fs::remove_all(logs);return result;
}
void branchContextSelfTest(const fs::path& git){
    auto root=scratch();try{
        auto repo=root/L"repo",logs=root/L"logs";fs::create_directory(repo);fs::create_directory(logs);
        Git g{repo,fs::canonical(git),logs};
        g.call({L"init"});g.call({L"config",L"user.name",L"HairGPU Test"});g.call({L"config",L"user.email",L"test@example.invalid"});writeNewFile(repo/L"seed.txt","seed\n");g.call({L"add",L"seed.txt"});g.call({L"commit",L"-m",L"seed"});g.call({L"switch",L"-c",L"feature/novelty-01"});
        auto c=detect(g,false,false);need(str(c,"branch")=="feature/novelty-01"&&get(c,"detachedHead").scalar=="false","Named branch identity");
        writeNewFile(repo/L"timeline.json",R"({"events":[],"assertions":{"exactAppliedEventCount":0}})");
        writeNewFile(repo/L"suite.json",R"({"outputs_dir":"out","source":{"required_branch":"Novelty","viewer_exe":"viewer.exe"},"scenarios":[{"code":"S01","timeline":"timeline.json","assertions":{"timelineFinalFrameRequired":true}}]})");
        auto ch=sha256File(repo/L"suite.json"),th=sha256File(repo/L"timeline.json");
        auto m=materialize(repo/L"suite.json",root/L"output",root/L"context.env",c),r=read(fs::path(wide(str(m,"resolvedConfig"))));
        need(str(get(r,"source"),"required_branch")=="feature/novelty-01"&&str(get(r,"source"),"detected_commit_sha")==str(c,"commitSha"),"Materialized identity");
        auto t=read(fs::path(wide(str(get(r,"scenarios").array[0],"timeline"))));need(str(get(t,"assertions"),"exactAppliedEventCount")=="0"&&str(get(t,"assertions"),"timelineFinalFrameRequired")=="true","Merged assertions");
        need(sha256File(repo/L"suite.json")==ch&&sha256File(repo/L"timeline.json")==th,"Inputs changed");
        auto bad=c;bad.object["branch"]=Json::string("other");bool rejected=false;try{materialize(repo/L"suite.json",root/L"output",root/L"context.env",bad);}catch(...){rejected=true;}need(rejected,"Cross branch reuse accepted");
        g.call({L"switch",L"--detach",wide(str(c,"commitSha"))});rejected=false;try{detect(g,false,false);}catch(...){rejected=true;}need(rejected&&get(detect(g,true,false),"detachedHead").scalar=="true","Detached policy");
    }catch(...){std::error_code e;fs::remove_all(root,e);throw;}fs::remove_all(root);
}
}
