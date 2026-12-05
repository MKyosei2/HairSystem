#include "Foundation.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <utility>

namespace experiment {
namespace {
constexpr LONG width=1920,height=1080;
constexpr ULONGLONG acquisitionMs=20000,graceMs=2000;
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
WindowGuard::WindowGuard(std::uint32_t pid):pid_(pid),started_(GetTickCount64()){}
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
        if(!lockWindow(state.found)){fail("window-lock-failed");return;}
        locked_=true;return;
    }
    auto hwnd=reinterpret_cast<HWND>(hwnd_);
    DWORD owner=0;
    if(!IsWindow(hwnd)||!GetWindowThreadProcessId(hwnd,&owner)||owner!=pid_){
        if(!lost_){lost_=true;lostAt_=now;}
        if(now-lostAt_>=graceMs)fail("window-lost-before-process-exit");
        return;
    }
    if(lost_){fail("window-reappeared-after-loss");return;}
    LONG w=0,h=0;
    if(!client(hwnd,w,h)||w!=width||h!=height){fail("client-area-changed",sizeRecord(w,h));return;}
    if(GetWindowLongPtrW(hwnd,GWL_STYLE)&(WS_THICKFRAME|WS_MAXIMIZEBOX))fail("window-lock-style-changed");
}
void WindowGuard::finish(){
    finished_=true;
    if(!locked_)fail("window-not-locked-before-exit");
    else if(lost_&&GetTickCount64()-lostAt_>graceMs)fail("window-lost-before-process-exit");
}
bool WindowGuard::passed()const{return finished_&&locked_&&failure_.empty();}
Json WindowGuard::evidence(std::uint32_t nativeExitCode)const{
    return Json::record({{"schema",Json::string("hairsystem-cpp-development-window-guard-v1")},
        {"referenceRevision",Json::string("fixed-client-window-guard-v2")},{"formalEvidence",Json::boolean(false)},
        {"status",Json::string(passed()?"PASS":"FAIL")},{"pid",Json::number(pid_)},
        {"locked",Json::boolean(locked_)},{"expectedClient",sizeRecord(width,height)},
        {"normalShutdownWindowGraceSeconds",Json::number(2)},{"windowLost",Json::boolean(lost_)},
        {"nativeExitCode",Json::number(nativeExitCode)},{"effectiveExitCode",Json::number(guardedExitCode(nativeExitCode,passed()))},
        {"failureReason",Json::string(failure_)},{"violations",Json::list(violations_)}});
}
std::uint32_t guardedExitCode(std::uint32_t nativeExitCode,bool passed){return nativeExitCode?nativeExitCode:passed?0u:96u;}
}
