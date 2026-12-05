#include "Foundation.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <powrprof.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <set>

namespace experiment {
namespace {
void need(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
const Json& field(const Json& v,const char* key){
    need(v.kind==Json::Kind::Object&&v.object.count(key)==1,std::string("Missing object field: ")+key);
    return v.object.at(key);
}
void equal(const Json& v,const char* key,const Json& expected){
    need(dumpJson(field(v,key))==dumpJson(expected),std::string("Contract mismatch: ")+key);
}
Json load(const fs::path& p){return parseJson(readFile(p));}
std::string trim(std::string s){
    auto first=s.find_first_not_of(" \t\r\n");
    if(first==std::string::npos)return {};
    return s.substr(first,s.find_last_not_of(" \t\r\n")-first+1);
}
unsigned parseUInt(const std::string& raw){
    auto s=trim(raw);unsigned v=0;
    auto r=std::from_chars(s.data(),s.data()+s.size(),v);
    need(r.ec==std::errc{}&&r.ptr==s.data()+s.size(),"Invalid numeric GPU field");
    return v;
}
bool expectedGpu(const std::string& s){
    auto n=trim(s);return n=="NVIDIA GeForce RTX 4070 Ti SUPER"||n=="GeForce RTX 4070 Ti SUPER";
}
std::string execute(const fs::path& exe,const fs::path& cwd,const fs::path& log,
                    std::vector<std::wstring> args,std::uint32_t timeout){
    auto r=runProcess({exe,cwd,log,std::move(args),timeout});
    need(!r.timedOut&&r.exitCode==0,"Process failed: "+utf8(exe.wstring())+
        " exit="+std::to_string(r.exitCode)+" evidence="+utf8(log.wstring()));
    return readFile(log/L"stdout.log");
}
std::string queryNvidia(const fs::path& exe,const fs::path& cwd,const fs::path& log,const std::vector<std::wstring>& args){
    need(fs::create_directory(log),"NVIDIA query evidence directory already exists");
    std::string error;
    for(unsigned attempt=1;attempt<=3;++attempt){
        try{return execute(exe,cwd,log/wide("attempt_"+std::to_string(attempt)),args,30000);}
        catch(const std::exception& ex){error=ex.what();if(attempt<3)std::this_thread::sleep_for(std::chrono::seconds(2));}
    }
    throw std::runtime_error("NVIDIA query failed after 3 attempts: "+error);
}
std::string git(const PrepareSpec& p,const fs::path& session,const wchar_t* label,std::vector<std::wstring> args){
    return trim(execute(p.git,p.repo,session/label,std::move(args),30000));
}
void checkGit(const PrepareSpec& p,const fs::path& session){
    need(git(p,session,L"verify_branch",{L"branch",L"--show-current"})=="cpp-experiment-migration","Branch changed");
    need(git(p,session,L"verify_head",{L"rev-parse",L"HEAD"})==p.expectedCommit,"HEAD changed");
    need(git(p,session,L"verify_status",{L"status",L"--porcelain=v1",L"--untracked-files=all"}).empty(),"Worktree changed");
}
void validateGenerator(const Json& settings){
    equal(settings,"schemaVersion",Json::string("novelty01-generator-settings-v1"));
    for(auto kv:std::map<std::string,unsigned>{{"guideStrandCount",4000},{"followersPerGuide",24},{"displayStrandCount",100000},{"particlesPerStrand",128},{"solverIterations",6},{"groupsPerBlock",32}})
        equal(settings,kv.first.c_str(),Json::number(kv.second));
    equal(settings,"maskSourceMode",Json::string("Procedural"));
    equal(settings,"editStackApplied",Json::boolean(false));
}
void validateGeneration(const Json& generation){
    for(auto kv:std::map<std::string,unsigned>{{"primaryGuideStrandCount",4000},{"followersPerGuide",24},{"displayStrandCount",100000},{"particlesPerGuide",128},{"solverIterations",6},{"groupsPerBlock",32}})
        equal(generation,kv.first.c_str(),Json::number(kv.second));
}
std::vector<std::string> gpuRow(const std::string& csv,std::size_t fields){
    std::vector<std::string> selected;
    for(auto row:parseCsv(csv)){
        if(row.empty()||!expectedGpu(row[0]))continue;
        need(row.size()==fields&&selected.empty(),"GPU query must identify one matching device");
        selected=std::move(row);
    }
    need(!selected.empty(),"Required RTX 4070 Ti SUPER not found");
    return selected;
}
Json hostAdmission(const PrepareSpec& p,const fs::path& session){
    // Never change OS settings implicitly. Require the operator's chosen formal conditions.
    // GUID for High Performance (SCHEME_MIN).
    const GUID high={0x8c5e7fda,0xe8bf,0x4a96,{0x9a,0x85,0xa6,0xe2,0x3a,0x8c,0x63,0x5c}};
    GUID* active=nullptr;
    auto status=PowerGetActiveScheme(nullptr,&active);
    bool powerOk=status==ERROR_SUCCESS&&active&&IsEqualGUID(*active,high);
    if(active)LocalFree(active);
    need(powerOk,"High Performance power plan required");
    DEVMODEW dm{};dm.dmSize=sizeof(dm);
    need(EnumDisplaySettingsW(nullptr,ENUM_CURRENT_SETTINGS,&dm)!=FALSE&&dm.dmPelsWidth==1920&&dm.dmPelsHeight==1080,
        "Primary display must be 1920x1080");
    SYSTEM_POWER_STATUS power{};
    need(GetSystemPowerStatus(&power)&&power.ACLineStatus==1,"AC power required");
    DWORD bytes=0;GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&bytes);
    need(bytes>0,"Cannot query physical CPU cores");
    std::vector<unsigned char> buffer(bytes);
    need(GetLogicalProcessorInformationEx(RelationProcessorCore,reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()),&bytes)!=FALSE,"CPU query failed");
    unsigned cores=0;
    for(DWORD offset=0;offset<bytes;){
        auto* info=reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()+offset);
        need(info->Size>0&&info->Size<=bytes-offset,"Malformed CPU topology");
        ++cores;offset+=info->Size;
    }
    need(cores>=6,"At least six physical CPU cores required");
    constexpr unsigned long long minFree=20ull*1024*1024*1024;
    need(fs::space(session).available>=minFree&&fs::space(p.repo).available>=minFree,"At least 20 GiB free on repo and output volumes required");
    auto row=gpuRow(queryNvidia(p.nvidia,p.repo,session/L"gpu_identity",
        {L"--query-gpu=name,memory.total,driver_version",L"--format=csv,noheader,nounits"}),3);
    unsigned vram=parseUInt(row[1]);need(vram>=15000&&vram<=17000,"GPU VRAM outside contract");
    std::vector<Json> samples;std::vector<unsigned> utilization;
    for(unsigned i=0;i<7;++i){
        if(i)std::this_thread::sleep_for(std::chrono::seconds(5));
        auto r=gpuRow(queryNvidia(p.nvidia,p.repo,session/(L"gpu_idle_"+std::to_wstring(i)),
            {L"--query-gpu=name,utilization.gpu,memory.used,temperature.gpu",L"--format=csv,noheader,nounits"}),4);
        unsigned u=parseUInt(r[1]),m=parseUInt(r[2]),t=parseUInt(r[3]);need(u<=100&&m<=vram&&t<=150,"Invalid GPU sample");
        utilization.push_back(u);
        samples.push_back(Json::record({{"atUtc",Json::string(utcNow())},{"gpuUtilizationPercent",Json::number(u)},{"memoryUsedMiB",Json::number(m)},{"temperatureC",Json::number(t)}}));
    }
    std::sort(utilization.begin(),utilization.end());
    auto record=Json::record({{"schema",Json::string("hairsystem-cpp-development-host-v1")},{"formalEvidence",Json::boolean(false)},
        {"status",Json::string(utilization[3]<=5&&utilization[6]<=20?"PASS":"FAIL")},
        {"gpu",Json::string(trim(row[0]))},{"vramMiB",Json::number(vram)},{"gpuDriver",Json::string(trim(row[2]))},
        {"physicalCpuCores",Json::number(cores)},{"displayResolution",Json::string("1920x1080")},
        {"acPower",Json::boolean(true)},{"powerPlan",Json::string("8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c")},
        {"medianUtilizationPercent",Json::number(utilization[3])},{"peakUtilizationPercent",Json::number(utilization[6])},{"samples",Json::list(std::move(samples))}});
    writeNewJson(session/L"host_admission.json",record);
    need(utilization[3]<=5&&utilization[6]<=20,"GPU idle admission failed");
    return record;
}
Json fileEntry(const fs::path& root,const char* relative){
    auto p=root/fs::path(relative);
    need(fs::is_regular_file(p)&&!fs::is_symlink(p)&&fs::file_size(p)>0,"Missing/empty asset member");
    return Json::record({{"path",Json::string(relative)},{"sizeBytes",Json::number(fs::file_size(p))},{"sha256",Json::string(sha256File(p))}});
}
Json entries(const fs::path& root){
    // Canonical entry array sorted by ASCII path, matching Python's canonical
    // JSON encoding for these string and integer-only records.
    return Json::list({fileEntry(root,"asset/novelty01_100k.hairbin"),
        fileEntry(root,"settings/generator_settings.json"),fileEntry(root,"topology/novelty01_100k_topology.bin")});
}
void copyMember(const fs::path& source,const fs::path& target){
    need(fs::is_regular_file(source)&&!fs::is_symlink(source)&&fs::file_size(source)>0,"Invalid canonical source");
    fs::create_directories(target.parent_path());
    need(fs::copy_file(source,target,fs::copy_options::none),"Asset copy failed");
    need(fs::file_size(source)==fs::file_size(target)&&sha256File(source)==sha256File(target),"Copied asset differs");
}
void freezeDevelopmentAsset(const PrepareSpec& p,const fs::path& session,const fs::path& viewer,const std::string& viewerHash){
    auto templatePath=p.repo/L"docs"/L"sample_assets"/L"novelty01_100k_asset_manifest.json";
    auto model=load(templatePath);auto generation=field(model,"generation");validateGeneration(generation);
    auto source=session/L"asset_source";need(fs::create_directory(source),"Source directory exists");
    execute(viewer,viewer.parent_path(),session/L"asset_export",{L"--export-frozen-source",source.wstring()},600000);
    validateGenerator(load(source/L"generator_settings.json"));
    execute(viewer,viewer.parent_path(),session/L"asset_validate_source",{L"--validate-frozen-source",source.wstring()},600000);
    auto stage=session/L"asset_staging";need(fs::create_directory(stage),"Asset staging exists");
    copyMember(source/L"novelty01_100k.hairbin",stage/L"asset"/L"novelty01_100k.hairbin");
    copyMember(source/L"novelty01_100k_topology.bin",stage/L"topology"/L"novelty01_100k_topology.bin");
    copyMember(source/L"generator_settings.json",stage/L"settings"/L"generator_settings.json");
    auto members=entries(stage);auto bundleHash=sha256Bytes(dumpJson(members));
    validateGenerator(load(stage/L"settings"/L"generator_settings.json"));
    execute(viewer,viewer.parent_path(),session/L"asset_validate_bundle",{L"--validate-frozen-source",stage.wstring()},600000);
    need(dumpJson(entries(stage))==dumpJson(members),"Asset changed during validation");
    need(sha256File(viewer)==viewerHash,"Viewer changed during asset export");
    auto manifest=Json::record({{"schema",Json::string("hairsystem-cpp-development-asset-v1")},
        {"freezeStatus",Json::string("DEVELOPMENT_FROZEN")},{"formalEvidence",Json::boolean(false)},
        {"sourceCommitSha",Json::string(p.expectedCommit)},{"sourceBranch",Json::string("cpp-experiment-migration")},
        {"viewerSha256",Json::string(viewerHash)},{"templateSha256",Json::string(sha256File(templatePath))},
        {"generation",generation},{"bundleFiles",members},{"bundleSha256",Json::string(bundleHash)},
        {"sourceAssetPath",Json::string("asset/novelty01_100k.hairbin")},{"sourceAssetSha256",field(members.array[0],"sha256")},
        {"generatorSettingsPath",Json::string("settings/generator_settings.json")},{"generatorSettingsSha256",field(members.array[1],"sha256")},
        {"generatedTopologyPath",Json::string("topology/novelty01_100k_topology.bin")},{"generatedTopologySha256",field(members.array[2],"sha256")},
        {"frozenAtUtc",Json::string(utcNow())}});
    // Record the canonical format identifiers without misrepresenting this
    // migration-branch bundle as the main-branch formal frozen artifact.
    for(const auto& kv:model.object)if(!manifest.object.count(kv.first))manifest.object[kv.first]=kv.second;
    manifest.object["manifestVersion"]=Json::string("novelty01-100k-v1.6");
    manifest.object["assetFormatVersion"]=Json::number(1);
    manifest.object["topologyFormatVersion"]=Json::number(1);
    manifest.object["minimumCompatibleRuntimeVersion"]=Json::number(5);
    manifest.object["generationMode"]=Json::string("viewer-canonical-export");
    manifest.object["generatorSettingsSchemaVersion"]=Json::string("novelty01-generator-settings-v1");
    manifest.object["sourceAssetSizeBytes"]=field(members.array[0],"sizeBytes");
    manifest.object["assetSourceCommitSha"]=Json::string(p.expectedCommit);
    manifest.object["sourceRefType"]=Json::string("branch");
    manifest.object["sourceCommitPolicy"]=Json::string("exact-runtime-head-recorded");
    manifest.object["assetInternalValidation"]=Json::string("PASS");
    manifest.object["topologyInternalValidation"]=Json::string("PASS");
    manifest.object["roundTripValidation"]=Json::string("PASS");
    manifest.object["freezeTool"]=Json::string("HairSystemExperiment.exe");
    manifest.object["freezeToolVersion"]=Json::string("cpp-development-v1");
    manifest.object["evidenceGate"].object["requireMainBranchAtFreeze"]=Json::boolean(true);
    writeNewJson(stage/L"development_asset_manifest.json",manifest);
    // Same-volume, no replace: publish only after all source and target validations.
    auto dest=session/L"development_asset";
    need(MoveFileExW(stage.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Asset publish failed");
    need(dumpJson(entries(dest))==dumpJson(members),"Published asset hash mismatch");
}
Json phase(const char* name,const char* profile,std::vector<const char*> scenarios,unsigned repetitions){
    std::vector<Json> values;for(auto s:scenarios)values.push_back(Json::string(s));
    return Json::record({{"name",Json::string(name)},{"profile",Json::string(profile)},{"scenarios",Json::list(std::move(values))},
        {"seed",Json::number(1)},{"repetitions",Json::number(repetitions)},{"methods",Json::list({Json::string("B0"),Json::string("P")})},
        {"runCount",Json::number(2*scenarios.size()*repetitions)}});
}
}
Json qualificationPlan(){
    return Json::record({{"schema",Json::string("hairsystem-cpp-qualification-plan-v1")},
        {"formalEvidence",Json::boolean(false)},{"status",Json::string("PLANNED_NOT_EXECUTED")},
        {"fixedRuns",Json::number(30)},{"minimumRuns",Json::number(32)},{"maximumRuns",Json::number(36)},
        {"phases",Json::list({
            phase("performance_s01_repeat3","performance",{"S01"},3),
            phase("performance_representative","performance",{"S01","S07","S13","S16","S17","S18"},1),
            phase("determinism_s01_repeat3","determinism",{"S01"},3),
            phase("ground_truth_repair_stress","formal",{"S13"},1),
            Json::record({{"name",Json::string("thermal_conditioning")},{"profile",Json::string("pilot")},{"scenario",Json::string("S13")},
                {"methods",Json::list({Json::string("B0"),Json::string("P")})},{"maximumCycles",Json::number(3)},
                {"minimumLoadedUtilizationPercent",Json::number(20)},{"minimumLoadedClockMHz",Json::number(1000)},
                {"stableLoadedCycles",Json::number(2)},{"maximumLoadedSpreadC",Json::number(3)},{"rejectP8",Json::boolean(true)}}),
            phase("soak_full_prequalification","soak",{"S01","S13"},1)
        })}});
}
namespace {
constexpr const char* formalBranch="main";
constexpr const char* formalManifestVersion="novelty01-100k-v1.6";
const std::vector<std::pair<std::string,std::string>> formalMembers={{"sourceAsset","asset/novelty01_100k.hairbin"},{"generatorSettings","settings/generator_settings.json"},{"generatedTopology","topology/novelty01_100k_topology.bin"}};
void noReparse(const fs::path& p){
    auto a=GetFileAttributesW(p.c_str());need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),"Missing or reparse asset path: "+utf8(p.wstring()));
}
std::string lowercase(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
bool digest(const std::string& s,unsigned size){return s.size()==size&&s.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos;}
fs::path scratch(const wchar_t* prefix){
    auto p=fs::temp_directory_path()/(std::wstring(prefix)+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    need(fs::create_directory(p),"Native freeze scratch already exists");return p;
}
Json formalManifestBytes(const fs::path& root){
    noReparse(root);for(auto folder:{L"asset",L"settings",L"topology"})noReparse(root/folder);
    for(auto& kv:formalMembers)noReparse(root/wide(kv.second));
    noReparse(root/L"frozen_asset_manifest.json");
    auto manifest=load(root/L"frozen_asset_manifest.json");
    equal(manifest,"manifestVersion",Json::string(formalManifestVersion));equal(manifest,"freezeStatus",Json::string("FROZEN"));equal(manifest,"sourceBranch",Json::string(formalBranch));
    auto commit=field(manifest,"sourceCommitSha").scalar;need(digest(commit,40),"Invalid frozen commit");
    validateGeneration(field(manifest,"generation"));validateGenerator(load(root/L"settings/generator_settings.json"));
    auto actual=entries(root),declared=field(manifest,"bundleFiles");need(declared.kind==Json::Kind::Array&&declared.array.size()==3,"Expected three canonical bundle members");
    std::map<std::string,Json> byPath;
    for(auto e:declared.array){auto key=field(e,"path").scalar;need(byPath.emplace(key,e).second,"Duplicate frozen member");}
    for(const auto& e:actual.array){auto key=field(e,"path").scalar;need(byPath.count(key)==1,"Unexpected/missing frozen member");auto& d=byPath.at(key);equal(d,"sizeBytes",field(e,"sizeBytes"));need(lowercase(field(d,"sha256").scalar)==field(e,"sha256").scalar,"Frozen member hash mismatch");}
    need(lowercase(field(manifest,"bundleSha256").scalar)==sha256Bytes(dumpJson(actual)),"Frozen bundle hash mismatch");
    for(const auto& kv:formalMembers){equal(manifest,(kv.first+"Path").c_str(),Json::string(kv.second));need(lowercase(field(manifest,(kv.first+"Sha256").c_str()).scalar)==sha256File(root/wide(kv.second)),"Frozen member identity mismatch");}
    if(manifest.object.count("sourceAssetSizeBytes"))equal(manifest,"sourceAssetSizeBytes",field(actual.array[0],"sizeBytes"));
    return manifest;
}
void verifyWithViewer(const fs::path& bundle,const fs::path& viewer,const fs::path& logs){
    auto v=fs::canonical(viewer);auto hash=sha256File(v);auto manifest=sha256File(bundle/L"frozen_asset_manifest.json");
    execute(v,v.parent_path(),logs,{L"--validate-frozen-source",bundle.wstring()},600000);
    need(sha256File(v)==hash&&sha256File(bundle/L"frozen_asset_manifest.json")==manifest,"Frozen validation mutated input");
    (void)formalManifestBytes(bundle);
}
Json buildFormalManifest(Json model,const fs::path& root,const std::string& commit,const std::string& op,bool manual){
    if(!model.object.count("generation")){
        auto& d=field(model,"run_defaults");auto defaults=[&](const char* k,unsigned n){auto i=d.object.find(k);return i==d.object.end()?Json::number(n):i->second;};
        Json groups=Json::number(32);if(model.object.count("frozen_asset_contract")){auto& c=model.object.at("frozen_asset_contract");auto i=c.object.find("required_groups_per_block");if(i!=c.object.end())groups=i->second;}
        model=Json::record({{"assetName",Json::string("Novelty01 canonical 100k frozen asset")},{"generation",Json::record({{"displayStrandCount",defaults("display_strand_count",100000)},{"primaryGuideStrandCount",defaults("guide_strand_count",4000)},{"followersPerGuide",defaults("followers_per_guide",24)},{"particlesPerGuide",defaults("particles_per_guide",128)},{"solverIterations",defaults("solver_iterations",6)},{"groupsPerBlock",groups}})}});
    }
    validateGeneration(field(model,"generation"));auto a=entries(root);auto& m=model.object;
    const std::map<std::string,std::string> strings={{"manifestVersion",formalManifestVersion},{"freezeStatus","FROZEN"},{"generationMode",manual?"manual-canonical-input":"viewer-canonical-export"},{"generatorSettingsSchemaVersion","novelty01-generator-settings-v1"},{"frozenAtUtc",utcNow()},{"frozenBy",op},{"assetSourceCommitSha",commit},{"sourceCommitSha",commit},{"sourceBranch",formalBranch},{"sourceRefType","branch"},{"sourceCommitPolicy","exact-runtime-head-recorded"},{"assetInternalValidation","PASS"},{"topologyInternalValidation","PASS"},{"roundTripValidation","PASS"},{"freezeTool","HairSystemExperiment.exe"},{"freezeToolVersion","5.0-native-main-formal-100k"}};
    for(auto& kv:strings)m[kv.first]=Json::string(kv.second);
    m["assetFormatVersion"]=Json::number(1);m["topologyFormatVersion"]=Json::number(1);m["minimumCompatibleRuntimeVersion"]=Json::number(5);m["bundleFiles"]=a;m["bundleSha256"]=Json::string(sha256Bytes(dumpJson(a)));
    for(auto& kv:formalMembers){m[kv.first+"Path"]=Json::string(kv.second);m[kv.first+"Sha256"]=Json::string(sha256File(root/wide(kv.second)));}
    m["sourceAssetSizeBytes"]=field(a.array[0],"sizeBytes");
    auto& gate=m["evidenceGate"];if(gate.kind!=Json::Kind::Object)gate=Json::record({});
    gate.object["rejectWhenFreezeStatusIsNot"]=Json::string("FROZEN");
    for(auto k:{"rejectPlaceholderHashes","requireExactSha256Format","requireSameAssetHashAcrossAllMethodsAndSeeds","recordRuntimeCommitSeparately","requireCleanGitWorktreeAtFreeze","requireLocalFileHashVerification","requireViewerObservedAssetPathMatch","requirePreAndPostRunAssetHashMatch","rejectAbsoluteBundlePaths","rejectBundlePathTraversal","requireRoundTripValidation","requireMainBranchAtFreeze"})gate.object[k]=Json::boolean(true);
    gate.object["requireSourceCommitMatch"]=Json::boolean(false);return model;
}
}
void verifyFormalAsset(const fs::path& bundleInput,const fs::path& viewer){
    auto bundle=fs::absolute(bundleInput);(void)formalManifestBytes(bundle);if(viewer.empty())return;
    auto logs=scratch(L"HairFormalAssetVerify_");verifyWithViewer(bundle,viewer,logs/L"viewer");fs::remove_all(logs);
}
void freezeFormalAsset(const fs::path& model,const fs::path& destination,const fs::path& viewerInput,const fs::path& repoInput,const fs::path& gitInput,const std::string& operatorName,bool refreeze,const std::vector<fs::path>& manual){
    need(!trim(operatorName).empty()&&(manual.empty()||manual.size()==3),"Invalid frozen source inputs");
    auto repo=fs::canonical(repoInput),gitExe=fs::canonical(gitInput),viewer=fs::canonical(viewerInput),bundle=fs::weakly_canonical(fs::absolute(destination));
    need(bundle.has_filename()&&!bundle.parent_path().empty()&&bundle!=repo,"Invalid destination");
    auto logs=scratch(L"HairFormalAssetFreeze_");auto invokeGit=[&](const wchar_t* label,std::vector<std::wstring> a){return trim(execute(gitExe,repo,logs/label,std::move(a),30000));};
    need(invokeGit(L"branch",{L"branch",L"--show-current"})==formalBranch,"Formal freeze requires main");
    auto commit=lowercase(invokeGit(L"head",{L"rev-parse",L"HEAD"}));need(digest(commit,40),"Invalid Git HEAD");
    need(invokeGit(L"status",{L"status",L"--porcelain",L"--untracked-files=normal"}).empty(),"Formal freeze requires clean Git");
    auto templateBytes=load(model);auto hash=sha256File(viewer);
    fs::create_directories(bundle.parent_path());auto stage=bundle;stage+=L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());
    auto backup=bundle;backup+=L".previous";
    need(!fs::exists(backup)&&(!fs::exists(bundle)||refreeze),"Frozen bundle already exists; explicit refreeze required");
    if(fs::exists(bundle)){noReparse(bundle);need(fs::is_directory(bundle),"Bundle is not a directory");}
    need(fs::create_directory(stage),"Frozen staging directory exists");
    auto source=logs/L"source";
    if(manual.empty()){
        fs::create_directory(source);
        execute(viewer,viewer.parent_path(),logs/L"export",{L"--export-frozen-source",source.wstring()},600000);
        validateGenerator(load(source/L"generator_settings.json"));
        execute(viewer,viewer.parent_path(),logs/L"validate_source",{L"--validate-frozen-source",source.wstring()},600000);
    }
    auto copy=[&](std::size_t i,const wchar_t* sourceName,const wchar_t* target){auto p=manual.empty()?source/sourceName:manual.at(i);noReparse(p);copyMember(p,stage/target);};
    copy(0,L"novelty01_100k.hairbin",L"asset/novelty01_100k.hairbin");copy(1,L"novelty01_100k_topology.bin",L"topology/novelty01_100k_topology.bin");copy(2,L"generator_settings.json",L"settings/generator_settings.json");
    validateGenerator(load(stage/L"settings/generator_settings.json"));
    auto initialEntries=entries(stage);
    execute(viewer,viewer.parent_path(),logs/L"validate_staged",{L"--validate-frozen-source",stage.wstring()},600000);
    need(dumpJson(entries(stage))==dumpJson(initialEntries)&&sha256File(viewer)==hash,"Frozen source changed during validation");
    writeNewJson(stage/L"frozen_asset_manifest.json",buildFormalManifest(templateBytes,stage,commit,operatorName,!manual.empty()));
    (void)formalManifestBytes(stage);
    need(invokeGit(L"branch_after",{L"branch",L"--show-current"})==formalBranch&&lowercase(invokeGit(L"head_after",{L"rev-parse",L"HEAD"}))==commit&&invokeGit(L"status_after",{L"status",L"--porcelain",L"--untracked-files=normal"}).empty(),"Source changed during freeze");
    bool moved=false;
    if(fs::exists(bundle)){need(MoveFileExW(bundle.c_str(),backup.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Could not preserve old frozen bundle");moved=true;}
    try{
        need(MoveFileExW(stage.c_str(),bundle.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"Could not publish frozen bundle");
        verifyWithViewer(bundle,viewer,logs/L"verify_published");need(sha256File(viewer)==hash,"Viewer changed during freeze");
    }catch(...){
        // Keep failed bytes for investigation, restore prior bundle if it exists.
        if(fs::exists(bundle)&&!fs::exists(stage))MoveFileExW(bundle.c_str(),stage.c_str(),MOVEFILE_WRITE_THROUGH);
        if(moved&&!fs::exists(bundle))MoveFileExW(backup.c_str(),bundle.c_str(),MOVEFILE_WRITE_THROUGH);
        throw;
    }
    if(moved)fs::remove_all(backup);fs::remove_all(logs);
}
void formalAssetSelfTest(){
    auto root=scratch(L"HairFormalAssetFixture_");
    try{
        for(auto folder:{L"asset",L"settings",L"topology"})fs::create_directory(root/folder);
        writeNewFile(root/L"asset/novelty01_100k.hairbin","asset");writeNewFile(root/L"topology/novelty01_100k_topology.bin","topology");
        writeNewFile(root/L"settings/generator_settings.json",R"({"schemaVersion":"novelty01-generator-settings-v1","guideStrandCount":4000,"followersPerGuide":24,"displayStrandCount":100000,"particlesPerStrand":128,"solverIterations":6,"groupsPerBlock":32,"maskSourceMode":"Procedural","editStackApplied":false})");
        auto model=parseJson(R"({"run_defaults":{}})");
        auto manifest=buildFormalManifest(model,root,std::string(40,'a'),"fixture",false);
        writeNewJson(root/L"frozen_asset_manifest.json",manifest);(void)formalManifestBytes(root);
        fs::remove(root/L"asset/novelty01_100k.hairbin");writeNewFile(root/L"asset/novelty01_100k.hairbin","changed");
        bool rejected=false;try{(void)formalManifestBytes(root);}catch(...){rejected=true;}need(rejected,"Formal asset corruption accepted");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
Json nativeFormalHostSnapshot(const fs::path& repo,const fs::path& nvidia,const fs::path& evidence){
    need(fs::create_directory(evidence),"Host snapshot already exists");
    const GUID high={0x8c5e7fda,0xe8bf,0x4a96,{0x9a,0x85,0xa6,0xe2,0x3a,0x8c,0x63,0x5c}};
    GUID* active=nullptr;auto status=PowerGetActiveScheme(nullptr,&active);
    bool powerOk=status==ERROR_SUCCESS&&active&&IsEqualGUID(*active,high);if(active)LocalFree(active);
    SYSTEM_POWER_STATUS power{};bool ac=GetSystemPowerStatus(&power)&&power.ACLineStatus==1;
    DEVMODEW dm{};dm.dmSize=sizeof(dm);bool display=EnumDisplaySettingsW(nullptr,ENUM_CURRENT_SETTINGS,&dm)!=FALSE&&dm.dmPelsWidth==1920&&dm.dmPelsHeight==1080;
    auto disabled=[](const wchar_t* key,const wchar_t* value){DWORD d=0,size=sizeof(d);auto r=RegGetValueW(HKEY_CURRENT_USER,key,value,RRF_RT_REG_DWORD,nullptr,&d,&size);return r==ERROR_FILE_NOT_FOUND||(r==ERROR_SUCCESS&&d==0);};
    bool capture=disabled(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\GameDVR",L"AppCaptureEnabled")&&disabled(L"System\\GameConfigStore",L"GameDVR_Enabled");
    DWORD bytes=0;GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&bytes);need(bytes>0,"CPU topology unavailable");
    std::vector<unsigned char> buffer(bytes);need(GetLogicalProcessorInformationEx(RelationProcessorCore,reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()),&bytes)!=FALSE,"CPU query failed");
    unsigned cores=0;for(DWORD off=0;off<bytes;){auto* info=reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()+off);need(info->Size>0&&info->Size<=bytes-off,"Invalid CPU topology");++cores;off+=info->Size;}
    auto row=gpuRow(queryNvidia(nvidia,repo,evidence/L"gpu",{L"--query-gpu=name,memory.total,driver_version,temperature.gpu,uuid",L"--format=csv,noheader,nounits"}),5);
    auto vram=parseUInt(row[1]),temperature=parseUInt(row[3]);
    auto gpuName=trim(row[0]);need(gpuName=="NVIDIA GeForce RTX 4070 Ti SUPER"||gpuName=="GeForce RTX 4070 Ti SUPER","Formal host GPU name mismatch");
    need(temperature<=150&&vram>=15000&&vram<=17000&&cores>=6&&powerOk&&ac&&display&&capture&&!trim(row[2]).empty()&&!trim(row[4]).empty(),"Formal host contract mismatch");
    auto j=Json::record({{"schema",Json::string("hairsystem-native-host-snapshot-v1")},{"gpu",Json::string(trim(row[0]))},{"gpuDriver",Json::string(trim(row[2]))},{"gpuUuid",Json::string(trim(row[4]))},{"gpuVramMiB",Json::number(vram)},{"temperatureC",Json::number(temperature)},{"physicalCpuCores",Json::number(cores)},{"acPower",Json::boolean(ac)},{"highPerformancePowerPlan",Json::boolean(powerOk)},{"backgroundCaptureDisabled",Json::boolean(capture)},{"display1920x1080",Json::boolean(display)},{"capturedAtUtc",Json::string(utcNow())}});
    writeNewJson(evidence/L"host.json",j);return j;
}
void verifyDevelopmentHost(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& nvidia,const std::string& phase){
    need(phase=="qualification"||phase=="matrix","Invalid admission phase");
    const auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);
    need(nvidia.is_absolute()&&fs::is_regular_file(nvidia),"Explicit NVIDIA executable required");
    auto prep=load(session/L"preparation_result.json"),original=load(session/L"host_admission.json");
    equal(prep,"status",Json::string("DEVELOPMENT_ASSET_READY"));equal(prep,"formalEvidence",Json::boolean(false));equal(original,"status",Json::string("PASS"));
    auto dir=session/(L"host_admission_"+wide(phase));need(fs::create_directory(dir),"Host admission already exists; preserve evidence");
    PrepareSpec p;p.repo=repo;p.nvidia=nvidia;
    auto observed=hostAdmission(p,dir);
    for(auto k:{"gpu","vramMiB","gpuDriver","physicalCpuCores","displayResolution","acPower","powerPlan"})equal(observed,k,field(original,k));
    writeNewJson(dir/L"phase_admission.json",Json::record({{"phase",Json::string(phase)},{"status",Json::string("PASS")},{"formalEvidence",Json::boolean(false)},{"hostEvidenceSha256",Json::string(sha256File(dir/L"host_admission.json"))},{"preparationSha256",Json::string(sha256File(session/L"preparation_result.json"))}}));
}
void prepareDevelopment(const PrepareSpec& raw){
    auto p=raw;p.repo=fs::canonical(p.repo);p.outputRoot=fs::absolute(p.outputRoot);
    for(const auto& exe:{p.git,p.msbuild,p.nvidia,p.powershell})need(exe.is_absolute()&&fs::is_regular_file(exe),"Explicit absolute tool path required");
    need(p.signingThumbprint.size()==40&&p.signingThumbprint.find_first_not_of(L"0123456789abcdefABCDEF")==std::wstring::npos,"Explicit 40-hex certificate thumbprint required");
    createDevelopmentSession(p.outputRoot,p.id,p.repo,p.git,p.expectedCommit);
    auto session=p.outputRoot/p.id;
    auto state=Json::record({{"schema",Json::string("hairsystem-cpp-preparation-v1")},{"formalEvidence",Json::boolean(false)},
        {"sessionId",Json::string(utf8(p.id))},{"commit",Json::string(p.expectedCommit)},
        {"qualificationStatus",Json::string("NOT_RUN")},{"status",Json::string("RUNNING")}});
    writeNewJson(session/L"preparation_started.json",state);
    try{
        hostAdmission(p,session);
        execute(p.msbuild,p.repo,session/L"viewer_build",{(p.repo/L"HairSystem.vcxproj").wstring(),L"/m",L"/t:Rebuild",L"/p:Configuration=Release",L"/p:Platform=x64",L"/p:HairGpuFormalBuild=true",L"/p:HairGpuFormalSelfTest=false",L"/p:HairGpuStep0ProfileEnabled=false"},1800000);
        auto viewer=p.repo/L"bin"/L"Release"/L"HairSystem"/L"HairSystem.exe";
        need(fs::is_regular_file(viewer),"Release Viewer not produced");
        // The existing signing implementation is retained. No policy bypass,
        // trust store modification, or timestamp service request is performed here.
        auto sign=p.repo/L"tools"/L"signing"/L"Sign-HairSystemBuild.ps1";
        execute(p.powershell,p.repo,session/L"viewer_sign",{L"-NoProfile",L"-NonInteractive",L"-File",sign.wstring(),
            L"-BuildRoot",viewer.parent_path().wstring(),L"-Thumbprint",p.signingThumbprint,L"-StoreScope",L"CurrentUser",
            L"-EvidenceRoot",(session/L"signing_evidence").wstring()},900000);
        const auto signature=verifyViewerSignature(viewer,utf8(p.signingThumbprint));
        writeNewJson(session/L"viewer_signature.json",signature);
        auto viewerHash=sha256File(viewer);
        execute(viewer,viewer.parent_path(),session/L"viewer_native_test",{L"--native-self-test"},600000);
        execute(viewer,viewer.parent_path(),session/L"viewer_shader_test",{L"--shader-self-test"},600000);
        freezeDevelopmentAsset(p,session,viewer,viewerHash);
        checkGit(p,session);
        writeNewJson(session/L"qualification_plan.json",qualificationPlan());
        writeNewJson(session/L"qualification_matrix_max.json",experimentRunPlan(p.repo,true,3));
        writeNewJson(session/L"formal_matrix_plan.json",experimentRunPlan(p.repo,false));
        need(sha256File(viewer)==viewerHash,"Viewer changed after signing");
        state.object["viewerSignatureThumbprint"]=signature.object.at("thumbprint");
        state.object["viewerSignatureEvidenceSha256"]=Json::string(sha256File(session/L"viewer_signature.json"));
        state.object["viewerSha256"]=Json::string(viewerHash);
        state.object["shaderBundleSha256"]=Json::string(shaderTreeSha256(p.repo));
        state.object["contractSha256"]=Json::string(sha256File(p.repo/L"docs"/L"experiments"/L"NOVELTY01_FORMAL_CONTRACT_7032.json"));
        state.object["templateSha256"]=Json::string(sha256File(p.repo/L"docs"/L"sample_assets"/L"final_runtime_suite_template.json"));
        state.object["frozenParametersSha256"]=Json::string(sha256File(p.repo/L"docs"/L"sample_assets"/L"novelty01_frozen_parameters.json"));
        state.object["hardwareProfilesSha256"]=Json::string(sha256File(p.repo/L"benchmarks"/L"novelty01"/L"hardware_profiles.json"));
        state.object["assetManifestSha256"]=Json::string(sha256File(session/L"development_asset"/L"development_asset_manifest.json"));
        state.object["status"]=Json::string("DEVELOPMENT_ASSET_READY");
    }catch(...){
        state.object["status"]=Json::string("FAIL");
        try{writeNewJson(session/L"preparation_result.json",state);}catch(...){}
        throw;
    }
    writeNewJson(session/L"preparation_result.json",state);
}
void preparationSelfTest(){
    auto settings=parseJson(R"({"schemaVersion":"novelty01-generator-settings-v1","guideStrandCount":4000,"followersPerGuide":24,"displayStrandCount":100000,"particlesPerStrand":128,"solverIterations":6,"groupsPerBlock":32,"maskSourceMode":"Procedural","editStackApplied":false})");
    validateGenerator(settings);
    settings.object["guideStrandCount"]=Json::number(1);
    bool failed=false;try{validateGenerator(settings);}catch(const std::exception&){failed=true;}need(failed,"Generator contract accepted invalid guide count");
    auto gpu=gpuRow("Other GPU, 8000, 1\r\nNVIDIA GeForce RTX 4070 Ti SUPER, 16376, 580.1\r\n",3);
    need(parseUInt(gpu[1])==16376,"GPU parser");
    failed=false;try{gpuRow("Other GPU, 8000, 1\n",3);}catch(const std::exception&){failed=true;}need(failed,"GPU parser accepted wrong GPU");
    auto plan=qualificationPlan();equal(plan,"fixedRuns",Json::number(30));equal(plan,"formalEvidence",Json::boolean(false));
    unsigned count=0;for(const auto& ph:field(plan,"phases").array)if(ph.object.count("runCount"))count+=parseUInt(field(ph,"runCount").scalar);
    need(count==30,"Qualification plan count");
}
}
