#include "Foundation.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wintrust.h>
#include <softpub.h>
#include <wincrypt.h>
#include <algorithm>
#include <set>
#include <charconv>
#include <cmath>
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
Json validateProposalTelemetry(const fs::path& path){
    const auto rows=parseCsv(readFile(path));
    need(rows.size()>=2,"Novelty01 telemetry has no rows");
    std::set<std::string> required={"schema_version","frame","source_frame","variant","feature_mask","proposal_ms_ewma","full_dynamic_ms_ewma","used_full_dynamic","ground_truth_samples","false_static_samples","false_dynamic_samples","position_rmse_mm","position_max_mm","follower_error_mm","render_error_mm"};
    for(unsigned i=0;i<64;++i)required.insert("counter_"+std::to_string(i));
    std::map<std::string,std::size_t> columns;
    for(std::size_t i=0;i<rows.front().size();++i)need(columns.emplace(rows.front()[i],i).second,"Duplicate novelty header");
    for(const auto& name:required)if(!columns.count(name))throw std::runtime_error("Missing novelty telemetry field: "+name);
    const std::vector<std::string> metrics={"ground_truth_samples","false_static_samples","false_dynamic_samples","position_rmse_mm","position_max_mm","follower_error_mm","render_error_mm"};
    std::map<std::string,std::vector<double>> samples;
    for(std::size_t i=1;i<rows.size();++i){
        need(rows[i].size()==columns.size(),"Novelty telemetry row width mismatch");
        for(const auto& metric:metrics){
            const auto& s=rows[i][columns.at(metric)];double d=0;
            auto r=std::from_chars(s.data(),s.data()+s.size(),d,std::chars_format::general);
            if(r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&std::isfinite(d)&&d>=0)samples[metric].push_back(d);
        }
    }
    auto real=[](double d){char buf[96];auto r=std::to_chars(buf,buf+sizeof(buf),d,std::chars_format::general);need(r.ec==std::errc{},"Novelty statistic formatting");return parseJson(std::string_view(buf,r.ptr-buf));};
    std::map<std::string,Json> evidence;
    for(const auto& metric:metrics){
        auto s=summarize(samples[metric],0);
        evidence[metric]=Json::record({{"count",Json::number(s.count)},{"mean",s.count?real(s.mean):Json{}},{"p95",s.count?real(s.p95):Json{}},{"maximum",s.count?real(s.maximum):Json{}}});
    }
    return Json::record({{"formalEvidence",Json::boolean(false)},{"status",Json::string("STRUCTURE_VALID")},{"rowCount",Json::number(rows.size()-1)},{"sha256",Json::string(sha256File(path))},{"metrics",Json::record(evidence)}});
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
