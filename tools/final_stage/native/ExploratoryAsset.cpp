#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <stdexcept>
namespace experiment {
namespace {
using U=std::uint64_t;
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
const Json& field(const Json& j,const char* k){return j.object.at(k);}
U n(const Json& j){U v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);need(j.kind==Json::Kind::Number&&r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size(),"Expected unsigned workload integer");return v;}
const char* keys[]={"primaryGuideStrandCount","followersPerGuide","particlesPerGuide","referenceLengthMm","shape","characters"};
Json generation(const Json& args){
    need(args.kind==Json::Kind::Array&&args.array.size()==6,"Expected six workload arguments");U g=n(args.array[0]),f=n(args.array[1]),p=n(args.array[2]),l=n(args.array[3]),s=n(args.array[4]),c=n(args.array[5]);
    need(g>=1&&g<=4000&&f>=1&&f<=64&&p>=8&&p<=128&&g*(f+1)<=100000&&l>=50&&l<=1500&&s<=4&&(s!=3||p>=32)&&(c==1||c==2)&&g%c==0&&(s!=4||c==1),"workload outside exploratory resource bounds");
    std::map<std::string,Json> result;for(unsigned i=0;i<6;++i)result[keys[i]]=args.array[i];result["displayStrandCount"]=Json::number(g*(f+1));result["solverIterations"]=Json::number(6);result["groupsPerBlock"]=Json::number(32);return Json::record(result);
}
Json validate(const Json& j){std::vector<Json> a;for(auto k:keys)a.push_back(field(j,k));auto g=generation(Json::list(a));for(auto& kv:g.object)need(dumpJson(j.object.at(kv.first))==dumpJson(kv.second),"exploratory generation mismatch");return g;}
Json settings(const Json& j){auto g=validate(j);return Json::record({{"schemaVersion",Json::string("sgapt-exploratory-generator-v1")},{"guideStrandCount",field(g,keys[0])},{"followersPerGuide",field(g,keys[1])},{"displayStrandCount",field(g,"displayStrandCount")},{"particlesPerStrand",field(g,keys[2])},{"referenceLengthMm",field(g,keys[3])},{"shape",field(g,keys[4])},{"characters",field(g,keys[5])},{"solverIterations",Json::number(6)},{"groupsPerBlock",Json::number(32)}});}
Json exportAsset(const Json& in){
    auto g=validate(field(in,"generation"));auto viewer=fs::canonical(fs::path(wide(field(in,"viewer").scalar))),repo=fs::canonical(fs::path(wide(field(in,"repo").scalar))),git=fs::canonical(fs::path(wide(field(in,"git").scalar)));
    auto root=fs::weakly_canonical(fs::absolute(fs::path(wide(field(in,"root").scalar))));need(!fs::exists(root),"Exploratory asset exists");
    fs::create_directories(root.parent_path());auto log=root;log+=L".native_logs";need(fs::create_directory(log),"Exploratory logs exist");
    auto invoke=[&](const wchar_t* name,const fs::path& exe,const fs::path& cwd,std::vector<std::wstring> a,unsigned timeout){auto dir=log/name;auto r=runProcess({exe,cwd,dir,std::move(a),timeout});need(r.exitCode==0&&!r.timedOut,"Exploratory subprocess failed");auto s=readFile(dir/L"stdout.log");while(!s.empty()&&(s.back()=='\r'||s.back()=='\n'))s.pop_back();return s;};
    auto branch=invoke(L"branch",git,repo,{L"branch",L"--show-current"},30000),head=invoke(L"head",git,repo,{L"rev-parse",L"HEAD"},30000);
    need(!branch.empty()&&head.size()==40,"Invalid exploratory source identity");need(invoke(L"status",git,repo,{L"status",L"--porcelain",L"--untracked-files=no"},30000).empty(),"Dirty tracked source");
    auto hash=sha256File(viewer);for(auto cmd:{L"--export-exploratory-source",L"--validate-exploratory-source"}){std::vector<std::wstring> a={cmd,root.wstring()};for(auto k:keys)a.push_back(wide(field(g,k).scalar));invoke(cmd+2,viewer,viewer.parent_path(),std::move(a),600000);}
    need(sha256File(viewer)==hash,"Viewer changed during export");need(invoke(L"head_after",git,repo,{L"rev-parse",L"HEAD"},30000)==head&&invoke(L"status_after",git,repo,{L"status",L"--porcelain",L"--untracked-files=no"},30000).empty(),"Source changed during export");
    need(dumpJson(parseJson(readFile(root/L"generator_settings.json")))==dumpJson(settings(g)),"native generator settings mismatch");
    auto manifest=Json::record({{"manifestVersion",Json::string("sgapt-exploratory-v1")},{"freezeStatus",Json::string("FROZEN")},{"generation",g},{"sourceCommitSha",Json::string(head)},{"sourceBranch",Json::string(branch)},{"minimumCompatibleRuntimeVersion",Json::number(5)},{"generationMode",Json::string("exploratory-native-export")},{"viewerSha256",Json::string(hash)}});
    std::vector<Json> files;for(const auto& kv:std::map<std::string,std::string>{{"sourceAsset","exploratory.hairbin"},{"generatedTopology","exploratory_topology.bin"},{"generatorSettings","generator_settings.json"}}){auto path=root/wide(kv.second);need(fs::is_regular_file(path),"Missing exploratory member");auto size=Json::number(fs::file_size(path)),digest=Json::string(sha256File(path));files.push_back(Json::record({{"path",Json::string(kv.second)},{"sizeBytes",size},{"sha256",digest}}));manifest.object[kv.first+"Path"]=Json::string(kv.second);manifest.object[kv.first+"Sha256"]=digest;if(kv.first=="sourceAsset")manifest.object["sourceAssetSizeBytes"]=size;}
    std::sort(files.begin(),files.end(),[](const Json& a,const Json& b){return field(a,"path").scalar<field(b,"path").scalar;});manifest.object["bundleFiles"]=Json::list(files);manifest.object["bundleSha256"]=Json::string(sha256Bytes(dumpJson(manifest.object["bundleFiles"])));
    auto path=root/L"frozen_asset_manifest.json";writeNewJson(path,manifest);return Json::string(utf8(path.wstring()));
}
}
void exploratorySelfTest(){
    auto g=generation(parseJson("[1000,24,64,500,3,1]"));need(n(field(g,"displayStrandCount"))==25000&&dumpJson(validate(g))==dumpJson(g)&&n(field(settings(g),"shape"))==3,"Exploratory layout");
    auto bad=g;bad.object["displayStrandCount"]=Json::number(1);bool rejected=false;try{validate(bad);}catch(...){rejected=true;}need(rejected,"Exploratory mismatch accepted");
    for(auto s:{"[4001,24,128,500,0,1]","[4000,25,128,500,0,1]","[1000,24,8,500,3,1]"}){rejected=false;try{generation(parseJson(s));}catch(...){rejected=true;}need(rejected,"Exploratory bounds accepted");}
    for(auto s:{"[1000,24,128,500,0,1]","[2000,24,128,500,0,1]","[4000,24,128,500,0,1]","[4000,24,32,500,0,1]","[4000,24,64,500,0,1]","[1000,24,64,300,4,1]","[2000,24,64,300,4,1]","[4000,24,128,500,0,2]","[2000,24,128,100,0,1]","[2000,24,128,1000,0,1]","[2000,24,128,500,1,1]","[2000,24,128,500,2,1]","[2000,24,128,500,3,1]"}){auto item=generation(parseJson(s));need(dumpJson(validate(item))==dumpJson(item),"Exploratory plan validation");}
}
Json exploratoryOperation(const std::string& operation,const Json& in){if(operation=="generation")return generation(in);if(operation=="validate")return validate(in);if(operation=="settings")return settings(in);if(operation=="export")return exportAsset(in);throw std::runtime_error("Unknown exploratory operation");}
}
