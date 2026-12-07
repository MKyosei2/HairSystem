#include "Foundation.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <utility>
#include <stdexcept>

namespace experiment {
namespace {
constexpr LONG width=1920,height=1080;
constexpr ULONGLONG acquisitionMs=20000,graceMs=2000;
bool lossExpired(ULONGLONG elapsed,ULONGLONG grace){return elapsed>=grace;}
Json sizeRecord(LONG w,LONG h) {
    return Json::record({{"width",Json::number(w>0?static_cast<unsigned>(w):0u)},
                         {"height",Json::number(h>0?static_cast<unsigned>(h):0u)}});
}
bool client(HWND hwnd,LONG& w,LONG& h){
    RECT r{};if(!GetClientRect(hwnd,&r))return false;
    w=r.right-r.left;h=r.bottom-r.top;return true;
}
struct FindWindowState { DWORD pid; HWND found=nullptr; };
BOOL CALLBACK findWindow(HWND hwnd,LPARAM param){
    auto& s=*reinterpret_cast<FindWindowState*>(param);
    DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
    LONG w=0,h=0;
    if(pid==s.pid&&IsWindowVisible(hwnd)&&client(hwnd,w,h)&&w==width&&h==height){s.found=hwnd;return FALSE;}
    return TRUE;
}
bool lockWindow(HWND hwnd){
    LONG w=0,h=0;
    if(!client(hwnd,w,h)||w!=width||h!=height)return false;
    SetLastError(0);auto style=GetWindowLongPtrW(hwnd,GWL_STYLE);
    if(!style&&GetLastError()!=0)return false;
    auto locked=style&~static_cast<LONG_PTR>(WS_THICKFRAME|WS_MAXIMIZEBOX);
    if(locked!=style){
        SetLastError(0);auto ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
        if(!ex&&GetLastError()!=0)return false;
        RECT outer{},target{0,0,width,height};
        if(!GetWindowRect(hwnd,&outer)||!AdjustWindowRectEx(&target,static_cast<DWORD>(locked),GetMenu(hwnd)!=nullptr,static_cast<DWORD>(ex)))return false;
        SetLastError(0);auto previous=SetWindowLongPtrW(hwnd,GWL_STYLE,locked);
        if(!previous&&GetLastError()!=0)return false;
        if(!SetWindowPos(hwnd,nullptr,outer.left,outer.top,target.right-target.left,target.bottom-target.top,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED))return false;
    }
    if(auto menu=GetSystemMenu(hwnd,FALSE)){
        EnableMenuItem(menu,SC_SIZE,MF_BYCOMMAND|MF_GRAYED);
        EnableMenuItem(menu,SC_MAXIMIZE,MF_BYCOMMAND|MF_GRAYED);
        DrawMenuBar(hwnd);
    }
    const auto observed=GetWindowLongPtrW(hwnd,GWL_STYLE);
    return !(observed&(WS_THICKFRAME|WS_MAXIMIZEBOX))&&client(hwnd,w,h)&&w==width&&h==height;
}
}
WindowGuard::WindowGuard(std::uint32_t pid,bool shutdownGrace):pid_(pid),started_(GetTickCount64()),graceMs_(shutdownGrace?graceMs:0),startedUtc_(utcNow()){}
void WindowGuard::fail(const std::string& kind,Json observed){
    if(!failure_.empty())return;
    failure_=kind;
    violations_.push_back(Json::record({{"kind",Json::string(kind)},{"observed",std::move(observed)},{"capturedAtUtc",Json::string(utcNow())}}));
}
void WindowGuard::observe(){
    if(finished_||!failure_.empty())return;
    const auto now=GetTickCount64();
    const auto pw=GetSystemMetrics(SM_CXSCREEN),ph=GetSystemMetrics(SM_CYSCREEN);
    if(pw!=width||ph!=height){fail("primary-display-changed",sizeRecord(pw,ph));return;}
    if(!locked_){
        if(now-started_>=acquisitionMs){fail("window-acquisition-timeout");return;}
        FindWindowState state{pid_};EnumWindows(findWindow,reinterpret_cast<LPARAM>(&state));
        if(!state.found)return;
        hwnd_=reinterpret_cast<std::uintptr_t>(state.found);
        LONG iw=0,ih=0; if(!client(state.found,iw,ih)){fail("window-client-unavailable");return;}
        initialClient_=sizeRecord(iw,ih);primaryAtLock_=sizeRecord(pw,ph);
        styleBefore_=Json::number(static_cast<std::uint32_t>(GetWindowLongPtrW(state.found,GWL_STYLE)));
        if(!lockWindow(state.found)){fail("window-lock-failed");return;}
        LONG lw=0,lh=0;if(!client(state.found,lw,lh)){fail("window-client-unavailable-after-lock");return;}
        lockedClient_=sizeRecord(lw,lh);styleAfter_=Json::number(static_cast<std::uint32_t>(GetWindowLongPtrW(state.found,GWL_STYLE)));
        locked_=true;return;
    }
    auto hwnd=reinterpret_cast<HWND>(hwnd_);
    DWORD owner=0;
    if(!IsWindow(hwnd)||!GetWindowThreadProcessId(hwnd,&owner)||owner!=pid_){
        if(!lost_){lost_=true;lostAt_=now;}
        if(lossExpired(now-lostAt_,graceMs_))fail("window-lost-before-process-exit");
        return;
    }
    if(lost_){fail("window-reappeared-after-loss");return;}
    LONG w=0,h=0;
    if(!client(hwnd,w,h)||w!=width||h!=height){fail("client-area-changed",sizeRecord(w,h));return;}
    if(GetWindowLongPtrW(hwnd,GWL_STYLE)&(WS_THICKFRAME|WS_MAXIMIZEBOX))fail("window-lock-style-changed");
}
void WindowGuard::finish(){
    if(finished_)return;
    finished_=true;
    if(!locked_)fail("window-not-locked-before-exit");
    else if(lost_&&lossExpired(GetTickCount64()-lostAt_,graceMs_))fail("window-lost-before-process-exit");
}
bool WindowGuard::passed()const{return finished_&&locked_&&failure_.empty();}
Json WindowGuard::evidence(std::uint32_t nativeExitCode)const{
    return Json::record({{"schema",Json::string("hairsystem-cpp-development-window-guard-v1")},
        {"referenceRevision",Json::string("fixed-client-window-guard-v2")},{"formalEvidence",Json::boolean(false)},
        {"status",Json::string(passed()?"PASS":"FAIL")},{"pid",Json::number(pid_)},
        {"locked",Json::boolean(locked_)},{"expectedClient",sizeRecord(width,height)},
        {"normalShutdownWindowGraceSeconds",Json::number(graceMs_/1000)},{"windowLost",Json::boolean(lost_)},
        {"nativeExitCode",Json::number(nativeExitCode)},{"effectiveExitCode",Json::number(guardedExitCode(nativeExitCode,passed()))},
        {"failureReason",Json::string(failure_)},{"violations",Json::list(violations_)}});
}
std::uint32_t guardedExitCode(std::uint32_t nativeExitCode,bool passed){return nativeExitCode?nativeExitCode:passed?0u:96u;}
Json WindowGuard::formalEvidence(std::uint32_t exitCode,const std::string& revision)const{
    if(revision!="70.31"&&revision!="70.32")throw std::runtime_error("Invalid formal window guard revision");
    const bool v2=revision=="70.32";
    auto result=evidence(exitCode);
    auto& j=result.object;
    j.erase("formalEvidence");j.erase("referenceRevision");
    j["schema"]=Json::string(v2?"hairgpu-formal-window-guard-v2-7032":"hairgpu-formal-window-guard-v1-7031");
    j["formalRevision"]=Json::string(revision);
    j["guardRevision"]=Json::string(v2?"fixed-client-window-guard-v2":"fixed-client-window-guard-v1");
    j["hwnd"]=Json::number(hwnd_);j["initialClient"]=initialClient_;j["lockedClient"]=lockedClient_;
    j["primaryDisplayAtLock"]=primaryAtLock_;j["styleBefore"]=styleBefore_;j["styleAfter"]=styleAfter_;
    j["resizeFrameDisabled"]=Json::boolean(locked_&&styleAfter_.kind==Json::Kind::Number&&!(std::stoull(styleAfter_.scalar)&WS_THICKFRAME));
    j["maximizeDisabled"]=Json::boolean(locked_&&styleAfter_.kind==Json::Kind::Number&&!(std::stoull(styleAfter_.scalar)&WS_MAXIMIZEBOX));
    j["viewerExit92RemainsFatal"]=Json::boolean(true);j["autoRecoveryAfterActualResize"]=Json::boolean(false);
    j["normalShutdownWindowLossIsViolation"]=Json::boolean(!v2);
    j["viewerExitCode"]=Json::number(exitCode);j["startedAtUtc"]=Json::string(startedUtc_);j["completedAtUtc"]=Json::string(utcNow());
    return result;
}
int monitorFormalWindow(std::uint32_t pid,const fs::path& expectedExe,const fs::path& output,const std::string& revision){
    if(!pid||(revision!="70.31"&&revision!="70.32")||!expectedExe.is_absolute()||!fs::is_regular_file(expectedExe)||fs::exists(output))throw std::runtime_error("Invalid formal monitor arguments");
    if(CompareStringOrdinal(expectedExe.filename().c_str(),-1,L"HairSystem.exe",-1,TRUE)!=CSTR_EQUAL)throw std::runtime_error("Formal guard requires HairSystem.exe");
    struct Process {HANDLE h;~Process(){if(h)CloseHandle(h);}} process{OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)};
    if(!process.h)throw std::runtime_error("Formal guard could not open Viewer process");
    std::wstring image(32768,L'\0');DWORD size=static_cast<DWORD>(image.size());
    if(!QueryFullProcessImageNameW(process.h,0,image.data(),&size))throw std::runtime_error("Cannot verify Viewer process image");
    image.resize(size);
    if(!fs::equivalent(expectedExe,fs::path(image)))throw std::runtime_error("Formal guard process image mismatch");
    WindowGuard guard(pid,revision=="70.32");
    for(;;){
        auto w=WaitForSingleObject(process.h,0);
        if(w==WAIT_OBJECT_0)break;
        if(w!=WAIT_TIMEOUT)throw std::runtime_error("Formal guard process wait failed");
        guard.observe();
        w=WaitForSingleObject(process.h,50);
        if(w==WAIT_OBJECT_0)break;
        if(w!=WAIT_TIMEOUT)throw std::runtime_error("Formal guard process wait failed");
    }
    DWORD code=0;if(!GetExitCodeProcess(process.h,&code))throw std::runtime_error("Formal guard could not read native exit");
    guard.finish();writeNewJson(output,guard.formalEvidence(code,revision));
    return 0; // The evidence owns guard status; the caller preserves the original Viewer exit.
}
void formalWindowGuardSelfTest(){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Formal window guard regression");};
    require(!lossExpired(0,2000)&&!lossExpired(1999,2000)&&lossExpired(2000,2000)&&lossExpired(0,0));
    require(guardedExitCode(92,false)==92&&guardedExitCode(7,false)==7&&guardedExitCode(0,false)==96&&guardedExitCode(0,true)==0);
    for(auto revision:{"70.31","70.32"}){
        WindowGuard guard(0,revision==std::string("70.32"));guard.finish();
        auto j=guard.formalEvidence(92,revision);
        require(j.object.at("status").scalar=="FAIL"&&j.object.at("effectiveExitCode").scalar=="92"&&j.object.at("formalRevision").scalar==revision);
        require(j.object.at("normalShutdownWindowGraceSeconds").scalar==(revision==std::string("70.32")?"2":"0"));
    }
}
}
