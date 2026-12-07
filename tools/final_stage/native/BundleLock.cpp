#include "Foundation.h"
#include <algorithm>
#include <set>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
void need(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
Json records(const fs::path& root){
    std::vector<std::pair<std::string,fs::path>> entries;
    for(auto& e:fs::recursive_directory_iterator(root)){
        auto a=GetFileAttributesW(e.path().c_str());need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),"Reparse point in frozen bundle");
        if(e.is_directory())continue;need(e.is_regular_file(),"Nonregular bundle member");
        auto n=utf8(e.path().filename().wstring());
        if(n=="frozen_bundle_lock.json"||n=="frozen_asset_bundle_snapshot.zip"||n=="frozen_asset_bundle_snapshot.zip.sha256"||n.find(".tmp.")!=std::string::npos||(n.size()>=4&&n.substr(n.size()-4)==".tmp"))continue;
        entries.emplace_back(utf8(e.path().lexically_relative(root).generic_wstring()),e.path());
    }
    // Windows pathlib ordering is case-insensitive, with path components.
    auto lower=[](std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;};
    std::sort(entries.begin(),entries.end(),[&](const auto& a,const auto& b){return lower(a.first)<lower(b.first);});
    std::vector<Json> out;for(const auto& e:entries)out.push_back(Json::record({{"path",Json::string(e.first)},{"sizeBytes",Json::number(fs::file_size(e.second))},{"sha256",Json::string(sha256File(e.second))}}));
    return Json::list(out);
}
Json load(const fs::path& p){auto s=readFile(p);if(s.compare(0,3,"\xef\xbb\xbf")==0)s.erase(0,3);return parseJson(s);}
void verify(const fs::path& root,const Json& lock){
    auto files=records(root);need(lock.object.at("schemaVersion").scalar=="hairgpu-frozen-bundle-lock-v1","Lock schema mismatch");
    need(dumpJson(files)==dumpJson(lock.object.at("files")),"Frozen bundle file list, size, or SHA-256 changed");
    need(sha256Bytes(dumpJson(files))==lock.object.at("bundleTreeSha256").scalar,"Bundle tree SHA-256 mismatch");
    need(lock.object.at("manifestPath").scalar=="frozen_asset_manifest.json","Unexpected manifest path");
    need(sha256File(root/L"frozen_asset_manifest.json")==lock.object.at("manifestSha256").scalar,"Frozen asset manifest SHA-256 mismatch");
}
Json build(const fs::path& root,const fs::path& cfg,const std::string& branch,const std::string& commit){
    auto files=records(root);need(!files.array.empty(),"Empty frozen bundle");
    return Json::record({{"schemaVersion",Json::string("hairgpu-frozen-bundle-lock-v1")},{"lockedUtc",Json::string(utcNow())},{"sourceBranch",Json::string(branch)},{"sourceCommitSha",Json::string(commit)},
        {"configurationPath",Json::string(utf8(fs::canonical(cfg).wstring()))},{"configurationSha256",Json::string(sha256File(cfg))},
        {"manifestPath",Json::string("frozen_asset_manifest.json")},{"manifestSha256",Json::string(sha256File(root/L"frozen_asset_manifest.json"))},
        {"fileCount",Json::number(files.array.size())},{"bundleTreeSha256",Json::string(sha256Bytes(dumpJson(files)))},{"files",files},{"regenerationPolicy",Json::string("explicit-refreeze-only")}});
}
void store(const fs::path& root,const Json& lock,bool refreeze){
    auto path=root/L"frozen_bundle_lock.json",tmp=root/(L"frozen_bundle_lock.json.tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64()));
    writeNewJson(tmp,lock);
    if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(refreeze?MOVEFILE_REPLACE_EXISTING:0))){std::error_code ec;fs::remove(tmp,ec);throw std::runtime_error("Atomic bundle lock publish failed");}
    verify(root,lock);
}
}
void bundleLock(const fs::path& bundle,const fs::path& cfg,const fs::path& repo,const fs::path& git,bool refreeze){
    auto root=fs::canonical(bundle),path=root/L"frozen_bundle_lock.json";
    need(fs::is_regular_file(root/L"frozen_asset_manifest.json"),"Frozen manifest missing");
    if(fs::exists(path)&&!refreeze){verify(root,load(path));return;}
    auto scratch=fs::temp_directory_path()/(L"HairLockGit_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    need(fs::create_directory(scratch),"Lock scratch directory exists");
    try{
        auto invoke=[&](const wchar_t* name,std::vector<std::wstring> args){auto p=scratch/name;auto r=runProcess({fs::canonical(git),fs::canonical(repo),p,std::move(args),20000});need(!r.timedOut&&r.exitCode==0,"Git identity failed");auto s=readFile(p/L"stdout.log");while(!s.empty()&&(s.back()=='\n'||s.back()=='\r'))s.pop_back();return s;};
        auto branch=invoke(L"branch",{L"branch",L"--show-current"}),commit=invoke(L"commit",{L"rev-parse",L"HEAD"});
        need(!branch.empty()&&commit.size()==40,"Invalid Git identity");store(root,build(root,cfg,branch,commit),refreeze);
    }catch(...){std::error_code ec;fs::remove_all(scratch,ec);throw;}fs::remove_all(scratch);
}
void bundleLockSelfTest(){
    auto root=fs::temp_directory_path()/(L"HairBundle_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    need(fs::create_directory(root),"Bundle test directory exists");
    try{
        auto bundle=root/L"bundle";fs::create_directory(bundle);writeNewFile(root/L"cfg.json","{}");
        writeNewFile(bundle/L"frozen_asset_manifest.json","{}");writeNewFile(bundle/L"asset.bin","asset");
        auto lock=build(bundle,root/L"cfg.json","test",std::string(40,'a'));store(bundle,lock,false);verify(bundle,load(bundle/L"frozen_bundle_lock.json"));
        fs::remove(bundle/L"asset.bin");writeNewFile(bundle/L"asset.bin","changed");
        bool rejected=false;try{verify(bundle,lock);}catch(...){rejected=true;}need(rejected,"Modified asset accepted");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
