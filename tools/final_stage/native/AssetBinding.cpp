#include "Foundation.h"
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
void need(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
std::wstring validate(const Json& m,const char* key,const fs::path& path){
    need(path.is_absolute()&&fs::is_regular_file(path),"Asset member must be an existing absolute file");
    auto attr=GetFileAttributesW(path.c_str());need(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),"Asset member is a reparse path");
    auto& j=m.object.at(key);need(j.kind==Json::Kind::String&&j.scalar.size()==64&&j.scalar.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos,"Invalid asset identity SHA-256");
    auto hash=j.scalar;for(auto& c:hash)if(c>='A'&&c<='F')c=static_cast<char>(c-'A'+'a');
    need(sha256File(path)==hash,"Asset member SHA-256 mismatch");return wide(hash);
}
}
std::map<std::wstring,std::wstring> checkedAssetBinding(const Json& m,const fs::path& a,const fs::path& t,const fs::path& s){
    auto ah=validate(m,"sourceAssetSha256",a),th=validate(m,"generatedTopologySha256",t),sh=validate(m,"generatorSettingsSha256",s);
    return {{L"HAIRGPU_FORMAL_ASSET_PATH",a.wstring()},{L"HAIRGPU_FORMAL_ASSET_SHA256",ah},{L"HAIRGPU_FORMAL_TOPOLOGY_SHA256",th},{L"HAIRGPU_GENERATOR_SETTINGS_SHA256",sh}};
}
void assetBindingSelfTest(){
    auto root=fs::temp_directory_path()/(L"HairAssetBinding_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Binding fixture exists");
    try{
        auto a=root/L"a.hairbin",t=root/L"t.bin",s=root/L"s.json";writeNewFile(a,"asset");writeNewFile(t,"topology");writeNewFile(s,"{}");
        auto m=Json::record({{"sourceAssetSha256",Json::string(sha256File(a))},{"generatedTopologySha256",Json::string(sha256File(t))},{"generatorSettingsSha256",Json::string(sha256File(s))}});
        auto env=checkedAssetBinding(m,a,t,s);need(env.size()==4&&env.at(L"HAIRGPU_FORMAL_ASSET_PATH")==a.wstring()&&env.at(L"HAIRGPU_FORMAL_ASSET_SHA256")==wide(sha256File(a))&&env.at(L"HAIRGPU_FORMAL_TOPOLOGY_SHA256")==wide(sha256File(t))&&env.at(L"HAIRGPU_GENERATOR_SETTINGS_SHA256")==wide(sha256File(s)),"Asset binding fields");
        auto rejects=[&](const Json& v,const fs::path& p){bool rejected=false;try{checkedAssetBinding(v,p,t,s);}catch(...){rejected=true;}need(rejected,"Invalid asset binding accepted");};
        rejects(m,root/L"missing.hairbin");auto bad=m;bad.object["sourceAssetSha256"]=Json::string("invalid");rejects(bad,a);bad.object["sourceAssetSha256"]=Json::string(std::string(64,'a'));rejects(bad,a);
    }catch(...){std::error_code e;fs::remove_all(root,e);throw;}fs::remove_all(root);
}
}
