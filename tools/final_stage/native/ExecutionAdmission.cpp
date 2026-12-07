#include "ExecutionAdmission.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winevt.h>
#include <algorithm>
#include <cctype>
#include <cwctype>
#include <stdexcept>

namespace experiment {
AdmissionFailure classifyAdmission(bool started,std::uint32_t nativeError,bool timedOut,std::uint32_t exitCode,bool processError) {
    if(!started) return nativeError==4551||nativeError==1260 ? AdmissionFailure::PolicyBlocked : AdmissionFailure::StartFailed;
    if(timedOut) return AdmissionFailure::Timeout;
    if(exitCode) return AdmissionFailure::NonzeroExit;
    if(processError) return AdmissionFailure::ProcessError;
    return AdmissionFailure::None;
}
const char* admissionFailureName(AdmissionFailure failure) {
    switch(failure) {
    case AdmissionFailure::None:return "NONE";
    case AdmissionFailure::PolicyBlocked:return "EXECUTION_POLICY_BLOCKED";
    case AdmissionFailure::StartFailed:return "PROCESS_START_FAILED";
    case AdmissionFailure::Timeout:return "TIMEOUT";
    case AdmissionFailure::NonzeroExit:return "NONZERO_EXIT";
    case AdmissionFailure::ProcessError:return "PROCESS_IO_FAILED";
    }
    return "UNKNOWN";
}
bool validSigningThumbprint(std::string_view value) {
    return value.size()==40&&value.find_first_not_of("0123456789abcdefABCDEF")==std::string_view::npos;
}
bool signingIdentityMatches(std::string_view expected,std::string_view actual) {
    if(!validSigningThumbprint(expected)||!validSigningThumbprint(actual))return false;
    return std::equal(expected.begin(),expected.end(),actual.begin(),[](char a,char b){
        return std::toupper(static_cast<unsigned char>(a))==std::toupper(static_cast<unsigned char>(b));
    });
}
bool certificateEligible(bool present,bool privateKey,bool timeValid,bool codeSigningEku) {
    return present&&privateKey&&timeValid&&codeSigningEku;
}
bool admissionAccepted(bool signatureValid,bool signerMatches,bool hashMatches,AdmissionFailure failure) {
    return signatureValid&&signerMatches&&hashMatches&&failure==AdmissionFailure::None;
}
bool relevantIntegrityEvent(unsigned id,std::wstring_view message,std::wstring_view executableName) {
    if((id!=3033&&id!=3077&&id!=3089)||executableName.empty())return false;
    auto lower=[](std::wstring_view value){
        std::wstring copy(value);
        for(auto& ch:copy)ch=static_cast<wchar_t>(std::towlower(ch));
        return copy;
    };
    return lower(message).find(lower(executableName))!=std::wstring::npos;
}
Json executionIntegrityEvents(const fs::path& executable) {
    // Read-only, bounded local event lookup. Correlation by basename and recent
    // time is diagnostic only, not proof of the active policy or its decision.
    Json out=Json::record({{"status",Json::string("UNAVAILABLE_OR_EMPTY")},{"events",Json::list({})},{"formalEvidence",Json::boolean(false)}});
    struct EventHandle { EVT_HANDLE value=nullptr; ~EventHandle(){if(value)EvtClose(value);} };
    const wchar_t* channel=L"Microsoft-Windows-CodeIntegrity/Operational";
    const wchar_t* query=L"*[System[(EventID=3033 or EventID=3077 or EventID=3089) and TimeCreated[timediff(@SystemTime) <= 60000]]]";
    EventHandle result{EvtQuery(nullptr,channel,query,EvtQueryChannelPath|EvtQueryReverseDirection)};
    if(!result.value){out.object["winError"]=Json::number(GetLastError());return out;}
    std::vector<Json> events;
    for(unsigned i=0;i<100;++i){
        EVT_HANDLE event=nullptr;DWORD returned=0;
        if(!EvtNext(result.value,1,&event,100,0,&returned)){
            auto error=GetLastError();
            if(error!=ERROR_NO_MORE_ITEMS)out.object["winError"]=Json::number(error);
            break;
        }
        EventHandle guard{event};
        DWORD bytes=0,properties=0;
        EvtRender(nullptr,event,EvtRenderEventXml,0,nullptr,&bytes,&properties);
        if(GetLastError()!=ERROR_INSUFFICIENT_BUFFER||!bytes||bytes>1024*1024)continue;
        std::vector<wchar_t> xml((bytes+sizeof(wchar_t)-1)/sizeof(wchar_t));
        if(!EvtRender(nullptr,event,EvtRenderEventXml,bytes,xml.data(),&bytes,&properties))continue;
        std::wstring body(xml.data());unsigned id=0;
        for(unsigned candidate:{3033u,3077u,3089u}){
            if(body.find(L"<EventID>"+std::to_wstring(candidate)+L"</EventID>")!=std::wstring::npos){id=candidate;break;}
        }
        if(relevantIntegrityEvent(id,body,executable.filename().wstring()))
            events.push_back(Json::record({{"id",Json::number(id)},{"xml",Json::string(utf8(body))}}));
    }
    out.object["status"]=Json::string(events.empty()?"NO_MATCHING_EVENTS":"MATCHING_EVENTS");
    out.object["events"]=Json::list(std::move(events));
    return out;
}
bool approvedHashMatches(std::string_view expected,std::string_view actual) {
    auto valid=[](std::string_view s){return s.size()==64&&s.find_first_not_of("0123456789abcdefABCDEF")==std::string_view::npos;};
    return valid(expected)&&valid(actual)&&std::equal(expected.begin(),expected.end(),actual.begin(),[](char a,char b){
        return std::toupper(static_cast<unsigned char>(a))==std::toupper(static_cast<unsigned char>(b));
    });
}
Json verifyExecutionAdmissionSignature(const fs::path& executable,const std::string& thumbprint,const std::string& expectedSha256) {
    if(!validSigningThumbprint(thumbprint))throw std::runtime_error("Invalid execution admission signer thumbprint");
    // Reuse the existing cache-only WinVerifyTrust, signer-chain thumbprint
    // and SHA-256 validation. This does not assert Windows launch permission.
    if(!expectedSha256.empty()&&!approvedHashMatches(expectedSha256,sha256File(executable)))throw std::runtime_error("Approved artifact SHA-256 mismatch before signature check");
    auto result=verifyViewerSignature(executable,thumbprint);
    if(!expectedSha256.empty()&&!approvedHashMatches(expectedSha256,result.object.at("viewerSha256").scalar))throw std::runtime_error("Approved artifact SHA-256 mismatch after signature check");
    result.object["approvedHashVerified"]=Json::boolean(!expectedSha256.empty());
    result.object["executionPermission"]=Json::string("NOT_TESTED_BY_SIGNATURE_CHECK");
    return result;
}
}
