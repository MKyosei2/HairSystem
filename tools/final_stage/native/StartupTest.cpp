#include "Foundation.h"
#include <algorithm>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Handle{HANDLE h=nullptr;~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
struct Find{DWORD pid;HWND hwnd=nullptr;};
BOOL CALLBACK findWindow(HWND h,LPARAM value){auto& f=*reinterpret_cast<Find*>(value);DWORD pid=0;GetWindowThreadProcessId(h,&pid);if(pid==f.pid&&!GetWindow(h,GW_OWNER)){f.hwnd=h;return FALSE;}return TRUE;}
void atomicReport(const fs::path& path,const Json& j){
    auto tmp=path;tmp+=L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());writeNewJson(tmp,j);
    if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::error_code ec;fs::remove(tmp,ec);throw std::runtime_error("Startup report publish failed");}
}
Json repetition(const fs::path& viewer,unsigned index,unsigned startup,unsigned run,unsigned shutdown){
    auto r=Json::record({{"repetition",Json::number(index)},{"startedAtUtc",Json::string(utcNow())},{"windowCreated",Json::boolean(false)},{"gracefulClosePosted",Json::boolean(false)},{"exitCode",Json{}},{"passed",Json::boolean(false)},{"error",Json::string("")}});
    Handle job{CreateJobObjectW(nullptr,nullptr)},process,thread;
    try{
        need(job.h!=nullptr,"Create startup job failed");JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim{};lim.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        need(SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&lim,sizeof(lim))!=FALSE,"Set startup job failed");
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        auto cmd=quoteWindowsArgument(viewer.wstring());
        need(CreateProcessW(viewer.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED|CREATE_NEW_PROCESS_GROUP,nullptr,viewer.parent_path().c_str(),&si,&pi)!=FALSE,"Viewer launch failed");
        process.h=pi.hProcess;thread.h=pi.hThread;r.object["processId"]=Json::number(pi.dwProcessId);
        if(!AssignProcessToJobObject(job.h,process.h)){TerminateProcess(process.h,125);throw std::runtime_error("Startup job assignment failed");}
        need(ResumeThread(thread.h)!=DWORD(-1),"Viewer resume failed");
        Find f{pi.dwProcessId};auto start=GetTickCount64();
        do{need(WaitForSingleObject(process.h,0)==WAIT_TIMEOUT,"Viewer exited before window creation");EnumWindows(findWindow,reinterpret_cast<LPARAM>(&f));if(f.hwnd)break;Sleep(50);}while(GetTickCount64()-start<startup);
        need(f.hwnd!=nullptr,"Timed out waiting for Viewer window");
        r.object["windowCreated"]=Json::boolean(true);r.object["windowHandle"]=Json::number(reinterpret_cast<std::uintptr_t>(f.hwnd));
        SetWindowPos(f.hwnd,HWND_BOTTOM,-32000,-32000,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        need(WaitForSingleObject(process.h,run)==WAIT_TIMEOUT,"Viewer exited during observation interval");
        DWORD pid=0;GetWindowThreadProcessId(f.hwnd,&pid);need(pid==pi.dwProcessId&&PostMessageW(f.hwnd,WM_CLOSE,0,0)!=FALSE,"Graceful close failed");
        r.object["gracefulClosePosted"]=Json::boolean(true);
        need(WaitForSingleObject(process.h,shutdown)==WAIT_OBJECT_0,"Viewer did not terminate after WM_CLOSE");
        DWORD code=0;need(GetExitCodeProcess(process.h,&code)!=FALSE,"Viewer exit query failed");r.object["exitCode"]=Json::number(code);need(code==0,"Viewer nonzero exit");r.object["passed"]=Json::boolean(true);
    }catch(const std::exception& e){
        r.object["error"]=Json::string(e.what());
        if(process.h){if(WaitForSingleObject(process.h,0)==WAIT_TIMEOUT){if(job.h)TerminateJobObject(job.h,125);TerminateProcess(process.h,125);WaitForSingleObject(process.h,10000);}DWORD code=0;if(GetExitCodeProcess(process.h,&code)&&code!=STILL_ACTIVE)r.object["exitCode"]=Json::number(code);}
    }
    r.object["finishedAtUtc"]=Json::string(utcNow());return r;
}
}
int startupTest(const fs::path& input,const fs::path& report,unsigned repetitions,unsigned startup,unsigned run,unsigned shutdown){
    need(repetitions>0&&repetitions<=1000&&startup&&run&&shutdown,"Invalid startup settings");
    auto viewer=fs::canonical(input);need(fs::is_regular_file(viewer),"Viewer missing");
    if(!report.parent_path().empty())fs::create_directories(report.parent_path());
    need(!fs::exists(report),"Startup report already exists");
    auto hash=sha256File(viewer);
    auto j=Json::record({{"schemaVersion",Json::string("hairgpu-startup-self-test-v1")},{"startedAtUtc",Json::string(utcNow())},{"viewer",Json::string(utf8(viewer.wstring()))},{"viewerSha256",Json::string(hash)},{"requestedRepetitions",Json::number(repetitions)},{"completedRepetitions",Json::number(0)},{"runSecondsPerRepetition",parseJson(std::to_string(run/1000.0))},{"passed",Json::boolean(false)},{"runs",Json::list({})}});
    for(unsigned i=1;i<=repetitions;++i){
        need(sha256File(viewer)==hash,"Viewer changed before startup repetition");auto r=repetition(viewer,i,startup,run,shutdown);
        j.object["runs"].array.push_back(r);j.object["completedRepetitions"]=Json::number(i);
        if(r.object.at("passed").scalar!="true"||sha256File(viewer)!=hash){
            j.object["error"]=Json::string("Startup repetition failed or Viewer changed");j.object["finishedAtUtc"]=Json::string(utcNow());atomicReport(report,j);return static_cast<int>(10+i);
        }
        atomicReport(report,j);
    }
    j.object["passed"]=Json::boolean(true);j.object["finishedAtUtc"]=Json::string(utcNow());atomicReport(report,j);return 0;
}
}
