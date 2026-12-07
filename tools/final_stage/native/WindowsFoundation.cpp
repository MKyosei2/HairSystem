#include "Foundation.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <tlhelp32.h>
#include <cmath>
#include <limits>
#include <memory>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <climits>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace experiment {
namespace {
[[noreturn]] void winFail(const char* what, DWORD code=GetLastError()) { throw std::system_error(static_cast<int>(code),std::system_category(),what); }
void require(bool v,const char* message) { if(!v)throw std::runtime_error(message); }
struct Handle {
    HANDLE h=nullptr;
    explicit Handle(HANDLE v=nullptr):h(v) {}
    ~Handle(){ if(valid())CloseHandle(h); }
    Handle(const Handle&)=delete; Handle& operator=(const Handle&)=delete;
    bool valid()const{return h&&h!=INVALID_HANDLE_VALUE;}
};
struct Attributes {
    LPPROC_THREAD_ATTRIBUTE_LIST p=nullptr;
    explicit Attributes(HANDLE* handles,std::size_t count) {
        SIZE_T bytes=0; InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        if(!bytes)winFail("attribute size");
        p=static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(),0,bytes));
        if(!p)throw std::bad_alloc();
        if(!InitializeProcThreadAttributeList(p,1,0,&bytes)){auto e=GetLastError();HeapFree(GetProcessHeap(),0,p);p=nullptr;winFail("InitializeProcThreadAttributeList",e);}
        if(!UpdateProcThreadAttribute(p,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,count*sizeof(HANDLE),nullptr,nullptr)){
            auto e=GetLastError();DeleteProcThreadAttributeList(p);HeapFree(GetProcessHeap(),0,p);p=nullptr;winFail("UpdateProcThreadAttribute",e);
        }
    }
    ~Attributes(){if(p){DeleteProcThreadAttributeList(p);HeapFree(GetProcessHeap(),0,p);}}
    Attributes(const Attributes&)=delete; Attributes& operator=(const Attributes&)=delete;
};
std::wstring uniqueId() {
    GUID g{}; if(FAILED(CoCreateGuid(&g)))throw std::runtime_error("CoCreateGuid failed");
    wchar_t s[40]{}; if(!StringFromGUID2(g,s,40))throw std::runtime_error("StringFromGUID2 failed");
    return std::wstring(s).substr(1,36);
}
struct Hash {
    BCRYPT_ALG_HANDLE alg=nullptr; BCRYPT_HASH_HANDLE hash=nullptr;
    std::vector<unsigned char> object;
    static void check(NTSTATUS status) { if(status<0)throw std::runtime_error("BCrypt SHA-256 failed: "+std::to_string(status)); }
    Hash() {
        try {
            check(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0));
            DWORD n=0,got=0;
            check(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&n),sizeof(n),&got,0));
            require(got==sizeof(n)&&n>0,"Invalid hash object size");
            object.resize(n);check(BCryptCreateHash(alg,&hash,object.data(),n,nullptr,0,0));
        } catch(...) { if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);throw; }
    }
    ~Hash(){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
    void add(std::string_view bytes) {
        while(!bytes.empty()) {
            auto n=static_cast<ULONG>(std::min<std::size_t>(bytes.size(),1024*1024));
            check(BCryptHashData(hash,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),n,0));
            bytes.remove_prefix(n);
        }
    }
    std::string finish() {
        std::array<unsigned char,32> digest{};
        check(BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0));
        const char* h="0123456789abcdef";std::string result;
        for(auto c:digest){result+=h[c>>4];result+=h[c&15];}return result;
    }
};
bool sha(const std::string& s) { return s.size()==40&&s.find_first_not_of("0123456789abcdef")==std::string::npos; }
std::string safeMessage(const char* s) {
    // std::system_error messages may be localized ANSI, not UTF-8.
    try { (void)wide(s); return s; } catch(...) {}
    const int n=MultiByteToWideChar(CP_ACP,0,s,-1,nullptr,0);
    if(n<=0)return "Non-UTF8 native error";
    std::wstring w(static_cast<std::size_t>(n),L'\0');
    if(!MultiByteToWideChar(CP_ACP,0,s,-1,w.data(),n))return "Non-UTF8 native error";
    w.pop_back();
    return utf8(w);
}
bool pathInsideOrEqual(const fs::path& child,const fs::path& parent) {
    auto it=child.begin();
    for(auto p=parent.begin();p!=parent.end();++p,++it) {
        if(it==child.end())return false;
        const auto a=it->wstring(),b=p->wstring();
        if(CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)!=CSTR_EQUAL)return false;
    }
    return true;
}
std::string stripEol(std::string s) { while(!s.empty()&&(s.back()=='\r'||s.back()=='\n'))s.pop_back();return s; }
}
std::string utf8(std::wstring_view s) {
    if(s.empty())return {};
    require(s.size()<=INT_MAX,"UTF-16 length exceeds API limit");
    const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
    if(!n)winFail("UTF-16 to UTF-8");
    std::string result(n,'\0');
    if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),result.data(),n,nullptr,nullptr)!=n)winFail("UTF-16 to UTF-8");
    return result;
}
std::wstring wide(std::string_view s) {
    if(s.empty())return {};
    require(s.size()<=INT_MAX,"UTF-8 length exceeds API limit");
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(!n)winFail("UTF-8 to UTF-16");
    std::wstring result(n,L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),result.data(),n)!=n)winFail("UTF-8 to UTF-16");
    return result;
}
std::string utcNow() {
    SYSTEMTIME st{};GetSystemTime(&st);std::ostringstream o;o<<std::setfill('0')<<std::setw(4)<<st.wYear<<"-"<<std::setw(2)<<st.wMonth<<"-"<<std::setw(2)<<st.wDay<<"T"<<std::setw(2)<<st.wHour<<":"<<std::setw(2)<<st.wMinute<<":"<<std::setw(2)<<st.wSecond<<"."<<std::setw(3)<<st.wMilliseconds<<"Z";return o.str();
}
std::string readFile(const fs::path& path) {
    std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot open input: "+utf8(path.wstring()));
    std::string bytes;std::array<char,65536> buffer{};
    while(f){f.read(buffer.data(),buffer.size());bytes.append(buffer.data(),static_cast<std::size_t>(f.gcount()));}
    if(!f.eof()||f.bad())throw std::runtime_error("Input read failed: "+utf8(path.wstring()));return bytes;
}
void writeNewFile(const fs::path& path,std::string_view bytes) {
    // Same-directory temporary, then no-replace atomic rename. Never overwrite evidence.
    const fs::path tmp=path.parent_path()/(path.filename().wstring()+L".tmp."+uniqueId());
    bool created=false;
    try {
        {
            Handle f(CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
            if(!f.valid())winFail("Create evidence temporary");
            created=true;
            while(!bytes.empty()) {
                DWORD done=0;DWORD n=static_cast<DWORD>(std::min<std::size_t>(bytes.size(),1024*1024));
                if(!WriteFile(f.h,bytes.data(),n,&done,nullptr))winFail("Write evidence");
                require(done>0,"Zero-byte evidence write");bytes.remove_prefix(done);
            }
            if(!FlushFileBuffers(f.h))winFail("Flush evidence");
        }
        if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH))winFail("Publish immutable evidence");
    }catch(...){if(created)DeleteFileW(tmp.c_str());throw;}
}
void writeNewJson(const fs::path& path,const Json& v){writeNewFile(path,dumpJson(v)+"\n");}
std::string sha256Bytes(std::string_view bytes){Hash h;h.add(bytes);return h.finish();}
std::string sha256File(const fs::path& path) {
    std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot open SHA-256 input");
    Hash h;std::array<char,65536> b{};
    while(f){f.read(b.data(),b.size());h.add(std::string_view(b.data(),static_cast<std::size_t>(f.gcount())));}
    if(!f.eof()||f.bad())throw std::runtime_error("SHA-256 input read failed");return h.finish();
}
std::string shaderTreeSha256(const fs::path& repo){
    const auto root=fs::canonical(repo);
    const auto shaders=root/L"apps"/L"dx11_viewer"/L"shaders";
    require(fs::is_directory(shaders)&&!fs::is_symlink(shaders),"Shader directory missing or symlink");
    std::vector<std::pair<std::string,fs::path>> members;
    for(const auto& item:fs::recursive_directory_iterator(shaders)){
        require(!item.is_symlink(),"Unexpected shader symlink");
        if(item.is_regular_file())members.emplace_back(utf8(item.path().lexically_relative(root).generic_wstring()),item.path());
    }
    require(!members.empty(),"Shader bundle empty");
    auto lower=[](std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;};
    for(const auto& p:members)for(unsigned char c:p.first)require(c<128,"Non-ASCII shader path requires parity review");
    std::sort(members.begin(),members.end(),[&](const auto& a,const auto& b){return lower(a.first)<lower(b.first);});
    Hash h;
    for(std::size_t i=0;i<members.size();++i){
        if(i)require(lower(members[i-1].first)!=lower(members[i].first),"Ambiguous shader path");
        h.add(members[i].first);h.add(std::string_view("\0",1));
        std::ifstream f(members[i].second,std::ios::binary);require(bool(f),"Shader read failed");
        std::array<char,65536> buf{};
        while(f){f.read(buf.data(),buf.size());h.add(std::string_view(buf.data(),static_cast<std::size_t>(f.gcount())));}
        require(f.eof()&&!f.bad(),"Shader read failed");h.add(std::string_view("\0",1));
    }
    return h.finish();
}
std::wstring quoteWindowsArgument(std::wstring_view v) {
    require(v.find(L'\0')==std::wstring_view::npos,"Embedded NUL in command argument");
    std::wstring out=L"\"";std::size_t slashes=0;
    for(wchar_t c:v){if(c==L'\\'){++slashes;continue;}if(c==L'"')out.append(slashes*2+1,L'\\');else out.append(slashes,L'\\');slashes=0;out+=c;}
    out.append(slashes*2,L'\\');out+=L'"';return out;
}
namespace {
// GPU process counters are local Win32 PDH queries. Missing counters are
// represented by null, never fabricated zero usage.
struct GpuMemoryProbe {
    PDH_HQUERY query=nullptr;
    PDH_HCOUNTER dedicated=nullptr,shared=nullptr;
    GpuMemoryProbe(){
        if(PdhOpenQueryW(nullptr,0,&query)!=ERROR_SUCCESS){query=nullptr;return;}
        if(PdhAddEnglishCounterW(query,L"\\GPU Process Memory(*)\\Dedicated Usage",0,&dedicated)!=ERROR_SUCCESS)dedicated=nullptr;
        if(PdhAddEnglishCounterW(query,L"\\GPU Process Memory(*)\\Shared Usage",0,&shared)!=ERROR_SUCCESS)shared=nullptr;
    }
    ~GpuMemoryProbe(){if(query)PdhCloseQuery(query);}
    GpuMemoryProbe(const GpuMemoryProbe&)=delete;GpuMemoryProbe& operator=(const GpuMemoryProbe&)=delete;
    static Json bytes(PDH_HCOUNTER counter,DWORD pid){
        if(!counter)return {};
        DWORD size=0,count=0;
        if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&count,nullptr)!=PDH_MORE_DATA||!size||size>32*1024*1024)return {};
        std::vector<std::uint64_t> buffer((static_cast<std::size_t>(size)+7)/8);
        auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
        if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_DOUBLE,&size,&count,items)!=ERROR_SUCCESS)return {};
        const auto prefix=L"pid_"+std::to_wstring(pid)+L"_";
        long double total=0;bool found=false;
        for(DWORD i=0;i<count;++i){
            if(!items[i].szName||std::wstring_view(items[i].szName).substr(0,prefix.size())!=prefix)continue;
            const auto& v=items[i].FmtValue;
            if((v.CStatus!=PDH_CSTATUS_VALID_DATA&&v.CStatus!=PDH_CSTATUS_NEW_DATA)||!std::isfinite(v.doubleValue)||v.doubleValue<0)return {};
            total+=v.doubleValue;found=true;
        }
        if(!found||total>=static_cast<long double>(std::numeric_limits<std::uint64_t>::max()))return {};
        return Json::number(static_cast<std::uint64_t>(total));
    }
    void sample(Json& row,DWORD pid){
        row.object["dedicatedGpuBytes"]={};row.object["sharedGpuBytes"]={};
        if(query&&PdhCollectQueryData(query)==ERROR_SUCCESS){
            row.object["dedicatedGpuBytes"]=bytes(dedicated,pid);row.object["sharedGpuBytes"]=bytes(shared,pid);
        }
        row.object["gpuMemoryProbe"]=Json::string(row.object["dedicatedGpuBytes"].kind==Json::Kind::Number?"windows_pdh_gpu_process_memory":"unavailable");
    }
};
// Use the installed NVIDIA driver's NVML DLL only. No PATH lookup or download.
// The small ABI subset is resolved dynamically; absence is explicit evidence.
struct NvmlProbe {
    using Device=void*;
    using Init=int(*)();
    using Count=int(*)(unsigned*);
    using DeviceAt=int(*)(unsigned,Device*);
    using Name=int(*)(Device,char*,unsigned);
    using TypedValue=int(*)(Device,unsigned,unsigned*);
    using Value=int(*)(Device,unsigned*);
    struct Utilization{unsigned gpu,memory;};
    using Util=int(*)(Device,Utilization*);
    HMODULE dll=nullptr;Device device=nullptr;Init shutdown=nullptr;
    TypedValue temperature=nullptr,clock=nullptr;Value pstate=nullptr,power=nullptr,limit=nullptr;Util utilization=nullptr;
    template<class T>T load(const char* name){return reinterpret_cast<T>(GetProcAddress(dll,name));}
    NvmlProbe(){
        dll=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!dll)return;
        auto init=load<Init>("nvmlInit_v2");auto stop=load<Init>("nvmlShutdown");
        if(!init||!stop||init()!=0)return;shutdown=stop;
        auto count=load<Count>("nvmlDeviceGetCount_v2");auto at=load<DeviceAt>("nvmlDeviceGetHandleByIndex_v2");auto name=load<Name>("nvmlDeviceGetName");
        unsigned n=0;if(!count||!at||!name||count(&n)!=0)return;
        for(unsigned i=0;i<n;++i){
            Device d=nullptr;char label[128]{};
            if(at(i,&d)!=0||name(d,label,sizeof(label))!=0)continue;
            std::string_view s(label);
            if(s=="NVIDIA GeForce RTX 4070 Ti SUPER"||s=="GeForce RTX 4070 Ti SUPER"){
                if(device){device=nullptr;return;}device=d;
            }
        }
        temperature=load<TypedValue>("nvmlDeviceGetTemperature");clock=load<TypedValue>("nvmlDeviceGetClockInfo");
        pstate=load<Value>("nvmlDeviceGetPerformanceState");power=load<Value>("nvmlDeviceGetPowerUsage");
        limit=load<Value>("nvmlDeviceGetPowerManagementLimit");utilization=load<Util>("nvmlDeviceGetUtilizationRates");
    }
    ~NvmlProbe(){if(shutdown)shutdown();if(dll)FreeLibrary(dll);}
    NvmlProbe(const NvmlProbe&)=delete;NvmlProbe& operator=(const NvmlProbe&)=delete;
    void sample(Json& row){
        auto typed=[&](TypedValue fn,unsigned kind){unsigned v=0;return device&&fn&&fn(device,kind,&v)==0?Json::number(v):Json{};};
        auto plain=[&](Value fn){unsigned v=0;return device&&fn&&fn(device,&v)==0?Json::number(v):Json{};};
        row.object["gpuTemperatureC"]=typed(temperature,0);row.object["gpuGraphicsClockMHz"]=typed(clock,0);
        row.object["gpuPState"]=plain(pstate);row.object["gpuPowerMilliwatts"]=plain(power);row.object["gpuPowerLimitMilliwatts"]=plain(limit);
        Utilization u{};row.object["gpuUtilizationPercent"]=device&&utilization&&utilization(device,&u)==0&&u.gpu<=100?Json::number(u.gpu):Json{};
        row.object["gpuHealthProbe"]=Json::string(device?"nvml":"unavailable");
    }
};
struct EnvironmentLess {
    bool operator()(const std::wstring& a,const std::wstring& b) const {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    }
};
bool startsHairGpu(std::wstring_view s) {
    return s.size()>=8&&CompareStringOrdinal(s.data(),8,L"HAIRGPU_",8,TRUE)==CSTR_EQUAL;
}
std::vector<wchar_t> environmentBlock(const ProcessSpec& spec) {
    if(spec.environment.empty()&&!spec.isolateHairGpuEnvironment)return {};
    struct Env {
        LPWCH p=GetEnvironmentStringsW();
        ~Env(){if(p)FreeEnvironmentStringsW(p);}
    } env;
    if(!env.p)winFail("GetEnvironmentStringsW");
    std::map<std::wstring,std::wstring,EnvironmentLess> values;
    for(const wchar_t* p=env.p;*p;){
        std::wstring row(p);p+=row.size()+1;
        const auto pos=row.find(L'=',row[0]==L'='?1:0);
        if(pos==std::wstring::npos)continue;
        auto key=row.substr(0,pos);
        if(spec.isolateHairGpuEnvironment&&startsHairGpu(key))continue;
        values[key]=row.substr(pos+1);
    }
    for(const auto& kv:spec.environment){
        require(!kv.first.empty()&&kv.first.find(L'=')==std::wstring::npos&&
                kv.first.find(L'\0')==std::wstring::npos&&kv.second.find(L'\0')==std::wstring::npos,
                "Invalid environment override");
        values[kv.first]=kv.second;
    }
    std::vector<wchar_t> block;
    for(const auto& kv:values){
        auto row=kv.first+L"="+kv.second;
        block.insert(block.end(),row.begin(),row.end());block.push_back(L'\0');
    }
    if(block.empty())block.push_back(L'\0');
    block.push_back(L'\0');return block;
}
}
ProcessResult runProcess(const ProcessSpec& spec) {
    require(spec.executable.is_absolute()&&fs::is_regular_file(spec.executable),"Process executable must be an existing absolute file");
    require(spec.workingDirectory.is_absolute()&&fs::is_directory(spec.workingDirectory),"Process cwd must be an existing absolute directory");
    require(fs::create_directory(spec.evidenceDirectory),"Process evidence directory already exists");
    auto dir=fs::absolute(spec.evidenceDirectory);
    auto record=Json::record({
        {"schema",Json::string("hairsystem-native-process-cpp-v1")},{"status",Json::string("RUNNING")},
        {"executable",Json::string(utf8(spec.executable.wstring()))},{"workingDirectory",Json::string(utf8(spec.workingDirectory.wstring()))},
        {"startedAtUtc",Json::string(utcNow())},{"timeoutMs",Json::number(spec.timeoutMs)},
        {"stdout",Json::string("stdout.log")},{"stderr",Json::string("stderr.log")}
    });
    std::vector<Json> args;std::wstring command=quoteWindowsArgument(spec.executable.wstring());
    for(const auto& arg:spec.arguments){args.push_back(Json::string(utf8(arg)));command+=L" "+quoteWindowsArgument(arg);}
    record.object["arguments"]=Json::list(std::move(args));
    record.object["isolateHairGpuEnvironment"]=Json::boolean(spec.isolateHairGpuEnvironment);
    record.object["guardWindow"]=Json::boolean(spec.guardWindow);
    std::vector<Json> envKeys;
    for(const auto& kv:spec.environment)envKeys.push_back(Json::string(utf8(kv.first)));
    record.object["environmentOverrideKeys"]=Json::list(std::move(envKeys));
    writeNewJson(dir/L"process_started.json",record);
    ProcessResult result;bool haveExit=false;
    try {
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        Handle out(CreateFileW((dir/L"stdout.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(!out.valid())winFail("Open stdout");
        Handle err(CreateFileW((dir/L"stderr.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(!err.valid())winFail("Open stderr");
        Handle in(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(!in.valid())winFail("Open stdin");
        Handle job(CreateJobObjectW(nullptr,nullptr));if(!job.valid())winFail("Create job");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))winFail("Set job limits");
        HANDLE inherited[]={in.h,out.h,err.h};Attributes attributes(inherited,3);
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput=in.h;si.StartupInfo.hStdOutput=out.h;si.StartupInfo.hStdError=err.h;si.lpAttributeList=attributes.p;
        auto environment=environmentBlock(spec);
        PROCESS_INFORMATION pi{};
        if(!CreateProcessW(spec.executable.c_str(),command.data(),nullptr,nullptr,TRUE,
           CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT,environment.empty()?nullptr:environment.data(),spec.workingDirectory.c_str(),&si.StartupInfo,&pi))winFail("CreateProcessW");
        Handle process(pi.hProcess),thread(pi.hThread);
        if(!AssignProcessToJobObject(job.h,process.h)){auto e=GetLastError();TerminateProcess(process.h,125);WaitForSingleObject(process.h,10000);winFail("AssignProcessToJobObject",e);}
        record.object["pid"]=Json::number(pi.dwProcessId);
        if(ResumeThread(thread.h)==static_cast<DWORD>(-1))winFail("ResumeThread");
        DWORD wait=WAIT_TIMEOUT;
        WindowGuard guard(pi.dwProcessId,spec.formalWindowRevision!="70.31");
        std::vector<Json> samples;
        // Probe only for measured Viewer processes, never for Git/build children.
        std::unique_ptr<GpuMemoryProbe> gpuMemory;
        std::unique_ptr<NvmlProbe> gpuHealth;
        if(spec.sampleProcess){gpuMemory=std::make_unique<GpuMemoryProbe>();gpuHealth=std::make_unique<NvmlProbe>();}
        ULONGLONG sampleDuration=0;
        if(!spec.guardWindow&&!spec.sampleProcess)wait=WaitForSingleObject(process.h,spec.timeoutMs?spec.timeoutMs:INFINITE);
        else {
            const auto start=GetTickCount64();
            ULONGLONG nextSample=0;
            for(;;){
                wait=WaitForSingleObject(process.h,0);
                if(wait!=WAIT_TIMEOUT)break;
                if(spec.guardWindow)guard.observe();
                const auto elapsed=GetTickCount64()-start;
                if(spec.sampleProcess&&elapsed>=nextSample){
                    PROCESS_MEMORY_COUNTERS_EX mem{};mem.cb=sizeof(mem);
                    FILETIME creation{},exited{},kernel{},user{};
                    const bool memoryOk=GetProcessMemoryInfo(process.h,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem))!=FALSE;
                    const bool cpuOk=GetProcessTimes(process.h,&creation,&exited,&kernel,&user)!=FALSE;
                    auto ticks=[](FILETIME t){return (static_cast<std::uint64_t>(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
                    auto row=Json::record({{"elapsedMs",Json::number(elapsed)},{"capturedAtUtc",Json::string(utcNow())},{"pid",Json::number(pi.dwProcessId)},
                        {"privateBytes",memoryOk?Json::number(mem.PrivateUsage):Json{}},{"workingSetBytes",memoryOk?Json::number(mem.WorkingSetSize):Json{}},
                        {"cpuKernel100ns",cpuOk?Json::number(ticks(kernel)):Json{}},{"cpuUser100ns",cpuOk?Json::number(ticks(user)):Json{}}});
                    DWORD handles=0;row.object["handleCount"]=GetProcessHandleCount(process.h,&handles)?Json::number(handles):Json{};
                    row.object["gdiObjectCount"]=Json::number(GetGuiResources(process.h,GR_GDIOBJECTS));
                    row.object["userObjectCount"]=Json::number(GetGuiResources(process.h,GR_USEROBJECTS));
                    gpuMemory->sample(row,pi.dwProcessId);gpuHealth->sample(row);
                    if(WaitForSingleObject(process.h,0)==WAIT_TIMEOUT)samples.push_back(std::move(row));
                    const auto period=std::max<std::uint32_t>(100,spec.sampleIntervalMs);
                    nextSample=(elapsed/period+1)*period;
                }
                if(spec.timeoutMs&&elapsed>=spec.timeoutMs)break;
                // 50 ms samples cover startup, shutdown and client-area changes.
                // Continue until native exit to preserve authoritative native failures.
                const auto interval=spec.timeoutMs?static_cast<DWORD>(std::min<ULONGLONG>(50,spec.timeoutMs-elapsed)):50u;
                wait=WaitForSingleObject(process.h,interval);
                if(wait!=WAIT_TIMEOUT)break;
            }
            sampleDuration=GetTickCount64()-start;
        }
        if(wait==WAIT_TIMEOUT){result.timedOut=true;if(!TerminateJobObject(job.h,124))winFail("Terminate timed-out job");wait=WaitForSingleObject(process.h,10000);}
        if(wait!=WAIT_OBJECT_0)winFail("Wait for child",wait==WAIT_FAILED?GetLastError():ERROR_TIMEOUT);
        DWORD exitCode=0;if(!GetExitCodeProcess(process.h,&exitCode))winFail("GetExitCodeProcess");
        result.nativeExitCode=exitCode;
        result.exitCode=exitCode;haveExit=true;
        if(spec.guardWindow)guard.finish();
        if(spec.sampleProcess){
            record.object["samplingDurationMs"]=Json::number(sampleDuration);
            record.object["samplingIntervalMs"]=Json::number(std::max<std::uint32_t>(100,spec.sampleIntervalMs));
            record.object["samplingCount"]=Json::number(samples.size());
            std::string lines;for(const auto& sample:samples)lines+=dumpJson(sample)+"\n";
            writeNewFile(dir/L"development_process_samples.jsonl",lines);
        }
        if(spec.guardWindow){
            result.guardPassed=guard.passed();
            writeNewJson(dir/L"development_window_guard.json",guard.evidence(exitCode));
            if(!spec.formalWindowRevision.empty()){
                require(!spec.formalWindowEvidence.empty(),"Formal window evidence path required");
                writeNewJson(spec.formalWindowEvidence,guard.formalEvidence(exitCode,spec.formalWindowRevision));
            }
            result.exitCode=guardedExitCode(exitCode,result.guardPassed);
        }
        // Finish remaining descendants; this runner does not support detached workers.
        if(!TerminateJobObject(job.h,124))winFail("Close process tree");
        const ULONGLONG stopDeadline=GetTickCount64()+10000;
        for(;;) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
            if(!QueryInformationJobObject(job.h,JobObjectBasicAccountingInformation,&accounting,sizeof(accounting),nullptr))winFail("Query job accounting");
            if(accounting.ActiveProcesses==0)break;
            if(GetTickCount64()>=stopDeadline)throw std::runtime_error("Process tree did not terminate");
            Sleep(10);
        }
        if(!FlushFileBuffers(out.h)||!FlushFileBuffers(err.h))winFail("Flush process logs");
        record.object["status"]=Json::string(result.timedOut?"TIMEOUT":result.exitCode?"FAIL":"PASS");
    }catch(const std::exception& e){
        record.object["status"]=Json::string("ERROR");record.object["message"]=Json::string(safeMessage(e.what()));
        record.object["exitCode"]=haveExit?Json::number(result.exitCode):Json{};
        record.object["nativeExitCode"]=haveExit?Json::number(result.nativeExitCode):Json{};
        record.object["timedOut"]=Json::boolean(result.timedOut);record.object["finishedAtUtc"]=Json::string(utcNow());
        try{writeNewJson(dir/L"process.json",record);}catch(...){/* started marker remains; original exception preserved */}
        throw;
    }
    record.object["nativeExitCode"]=Json::number(result.nativeExitCode);
    record.object["guardPassed"]=spec.guardWindow?Json::boolean(result.guardPassed):Json{};
    record.object["exitCode"]=Json::number(result.exitCode);record.object["timedOut"]=Json::boolean(result.timedOut);
    record.object["finishedAtUtc"]=Json::string(utcNow());writeNewJson(dir/L"process.json",record);
    return result;
}
void createDevelopmentSession(const fs::path& outputRoot,const std::wstring& id,const fs::path& repo,const fs::path& git,const std::string& expectedCommit) {
    require(!id.empty()&&id.size()<=100&&id.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::wstring::npos,"Invalid session ID");
    require(sha(expectedCommit),"Expected full lowercase commit SHA");
    auto root=fs::weakly_canonical(fs::absolute(outputRoot)), repository=fs::canonical(repo);
    // Reject outputs inside the repository; prevent dirty worktree and evidence mixing.
    require(!pathInsideOrEqual(root,repository),"Session output must be outside the repository");
    require(git.is_absolute()&&fs::is_regular_file(git),"Git executable must be an existing absolute file");
    fs::create_directories(root);
    auto session=root/id;require(fs::create_directory(session),"Session already exists");
    auto record=Json::record({{"schema",Json::string("hairsystem-cpp-development-session-v1")},
        {"sessionId",Json::string(utf8(id))},{"formalEvidence",Json::boolean(false)},
        {"expectedCommit",Json::string(expectedCommit)},{"status",Json::string("INITIALIZING")},{"startedAtUtc",Json::string(utcNow())}});
    writeNewJson(session/L"session_started.json",record);
    try {
        auto invoke=[&](const wchar_t* name,std::vector<std::wstring> args){
            auto evidence=session/name;auto result=runProcess({fs::absolute(git),repository,evidence,std::move(args),30000});
            require(!result.timedOut&&result.exitCode==0,"Git identity command failed");return stripEol(readFile(evidence/L"stdout.log"));
        };
        auto branch=invoke(L"git_branch",{L"branch",L"--show-current"});
        require(branch=="cpp-experiment-migration","Development session requires cpp-experiment-migration");
        auto head=invoke(L"git_head",{L"rev-parse",L"HEAD"});
        auto tree=invoke(L"git_tree",{L"rev-parse",L"HEAD^{tree}"});
        require(head==expectedCommit&&sha(tree),"Git commit/tree mismatch");
        require(invoke(L"git_status",{L"status",L"--porcelain=v1",L"--untracked-files=all"}).empty(),"Dirty repository");
        record.object["branch"]=Json::string(branch);record.object["commit"]=Json::string(head);record.object["tree"]=Json::string(tree);
        record.object["status"]=Json::string("DEVELOPMENT_SESSION_CREATED");
    }catch(const std::exception& e){
        record.object["status"]=Json::string("FAIL");record.object["message"]=Json::string(safeMessage(e.what()));
        writeNewJson(session/L"session.json",record);throw;
    }
    writeNewJson(session/L"session.json",record);
}
}
