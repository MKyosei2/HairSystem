#include "Foundation.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wintrust.h>
#include <softpub.h>
#include <wincrypt.h>
#include <algorithm>
#include <stdexcept>
namespace experiment {
namespace {
void need(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
std::string upper(std::string s){for(auto& c:s)if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');return s;}
const Json* find(const Json& j,const std::string& k){
    if(j.kind==Json::Kind::Object){
        auto i=j.object.find(k);if(i!=j.object.end())return &i->second;
        for(const auto& kv:j.object)if(auto v=find(kv.second,k))return v;
    }else if(j.kind==Json::Kind::Array){for(const auto& e:j.array)if(auto v=find(e,k))return v;}
    return nullptr;
}
}
Json verifyViewerSignature(const fs::path& viewer,const std::string& thumbprint){
    auto expected=upper(thumbprint);
    need(expected.size()==40&&expected.find_first_not_of("0123456789ABCDEF")==std::string::npos,"Invalid signer thumbprint");
    auto file=fs::canonical(viewer);auto before=sha256File(file);
    WINTRUST_FILE_INFO info{};info.cbStruct=sizeof(info);info.pcwszFilePath=file.c_str();
    WINTRUST_DATA data{};data.cbStruct=sizeof(data);data.dwUIChoice=WTD_UI_NONE;
    data.fdwRevocationChecks=WTD_REVOKE_NONE;data.dwUnionChoice=WTD_CHOICE_FILE;
    data.pFile=&info;data.dwStateAction=WTD_STATEACTION_VERIFY;
    // Cache-only URL retrieval: no external certificate lookup or network use.
    data.dwProvFlags=WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID action=WINTRUST_ACTION_GENERIC_VERIFY_V2;
    struct Close {GUID* action;WINTRUST_DATA* data;~Close(){data->dwStateAction=WTD_STATEACTION_CLOSE;WinVerifyTrust(nullptr,action,data);}} close{&action,&data};
    auto status=WinVerifyTrust(nullptr,&action,&data);
    need(status==ERROR_SUCCESS,"Viewer Authenticode trust validation failed");
    auto provider=WTHelperProvDataFromStateData(data.hWVTStateData);
    need(provider!=nullptr,"Signature provider evidence missing");
    auto signer=WTHelperGetProvSignerFromChain(provider,0,FALSE,0);
    need(signer&&signer->csCertChain>0&&signer->pasCertChain&&signer->pasCertChain[0].pCert,"Signer certificate missing");
    BYTE hash[20]{};DWORD size=sizeof(hash);
    need(CertGetCertificateContextProperty(signer->pasCertChain[0].pCert,CERT_SHA1_HASH_PROP_ID,hash,&size)&&size==sizeof(hash),"Cannot read signer thumbprint");
    const char* hex="0123456789ABCDEF";std::string actual;
    for(auto v:hash){actual+=hex[v>>4];actual+=hex[v&15];}
    need(actual==expected,"Unexpected Viewer signer");
    need(sha256File(file)==before,"Viewer changed during signature check");
    return Json::record({{"schema",Json::string("hairsystem-cpp-signature-evidence-v1")},{"formalEvidence",Json::boolean(false)},
        {"signatureStatus",Json::string("Valid")},{"thumbprint",Json::string(actual)},{"viewerSha256",Json::string(before)},
        {"hashRecordedAfterSigning",Json::boolean(true)},{"trustPolicy",Json::string("WinVerifyTrust cache-only; no online revocation lookup")},
        {"verifiedAtUtc",Json::string(utcNow())}});
}
void validateBaselineEvidence(const fs::path& directory,const Json& settings,const Json& summary){
    for(const auto& e:fs::recursive_directory_iterator(directory))if(e.is_regular_file()){
        auto name=e.path().filename().wstring();
        constexpr std::wstring_view suffix=L"_novelty01.csv";
        need(name.size()<suffix.size()||std::wstring_view(name).substr(name.size()-suffix.size())!=suffix,"B0 emitted SG-APT telemetry");
    }
    auto lookup=[&](const char* key){auto v=find(settings,key);return v?v:find(summary,key);};
    for(const auto* key:{"requestedMethodCode","appliedMethodCode","observedMethodCode"}){
        auto v=lookup(key);need(v&&v->kind==Json::Kind::String&&v->scalar=="B0","B0 method evidence missing or mismatched");
    }
    for(const auto* key:{"enableNoNoveltyBaseline","enableSegmentGroupIntegratedState","enableSegmentGroupSleep","enableStaticCache"}){
        auto v=lookup(key);need(v!=nullptr,"B0 flag evidence missing");
        const bool expected=std::string_view(key)=="enableNoNoveltyBaseline";
        need(expected?(v->scalar=="true"||v->scalar=="1"):(v->scalar=="false"||v->scalar=="0"),"B0 flag mismatch");
    }
    for(const auto* key:{"n01UsesSgaptRepresentation","n01PayloadActiveCount","n01PayloadAllocatedCount","n01PayloadRetiredCount","n01PayloadReusedCount"}){
        if(auto v=lookup(key))need(v->scalar=="0"||v->scalar=="false","B0 SG-APT contamination");
    }
}
}
