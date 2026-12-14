#pragma once
#include <windows.h>
#include <psapi.h>
#include <cstdio>
#include <string>
#pragma comment(lib,"psapi.lib")

namespace SessionDiagnostics {
enum class Stage : LONG { Idle, ControllerTick, ProcessCheck, ComponentRecovery,
    Startup, RuntimeHandoff, WallpaperDiscovery, WallpaperStart, PaneDiscovery,
    DockSync, WorkAreaSync, StatusUpdate, ReturnRequested, FixtureStall };
inline const char* name(Stage s){
    switch(s){
    case Stage::Idle:return "idle/message-loop";case Stage::ControllerTick:return "controller-tick";
    case Stage::ProcessCheck:return "process-health-check";case Stage::ComponentRecovery:return "component-recovery";
    case Stage::Startup:return "startup/handoff";case Stage::RuntimeHandoff:return "runtime-handoff";
    case Stage::WallpaperDiscovery:return "wallpaper-window-discovery";case Stage::WallpaperStart:return "wallpaper-start-message";
    case Stage::PaneDiscovery:return "taskbar-window-discovery";case Stage::DockSync:return "dock-sync";
    case Stage::WorkAreaSync:return "work-area-sync";case Stage::StatusUpdate:return "status-update";
    case Stage::ReturnRequested:return "return-to-explorer";case Stage::FixtureStall:return "fixture-controller-stall";
    }return "unknown";
}
constexpr LONG Capacity=128;
struct Record {ULONGLONG tick,utc;LONG stage,phase;DWORD thread,task,modules;};
struct Slot {volatile LONG sequence;Record record;};
struct Shared {DWORD version,controller;volatile LONG published;Slot slots[Capacity];};
inline std::wstring mappingName(DWORD pid){return L"Local\\LiteStep.SessionDiagnostics.1."+std::to_wstring(pid);}
class Trace {
    HANDLE mapping=nullptr;Shared* data=nullptr;LONG sequence=0;Stage current=Stage::Idle;
    LONG phase=0;DWORD task=0,modules=0;
public:
    ~Trace(){close();}
    void close(){if(data)UnmapViewOfFile(data);if(mapping)CloseHandle(mapping);data=nullptr;mapping=nullptr;sequence=0;current=Stage::Idle;}
    bool start(DWORD key=GetCurrentProcessId()){
        close();mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),mappingName(key).c_str());
        if(!mapping)return false;
        if(GetLastError()==ERROR_ALREADY_EXISTS){close();return false;}
        data=static_cast<Shared*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(Shared)));
        if(!data){close();return false;}ZeroMemory(data,sizeof(*data));data->version=1;data->controller=GetCurrentProcessId();mark(Stage::Idle);return true;
    }
    Stage stage()const{return current;}
    void context(LONG p,DWORD t,DWORD m){phase=p;task=t;modules=m;}
    void mark(Stage stage,ULONGLONG tick=GetTickCount64()){
        current=stage;if(!data)return;
        // One UI-thread writer. Fixed storage, no allocations, file writes,
        // window properties or cross-process messages in the timer path.
        LONG n=sequence=(sequence==MAXLONG?1:sequence+1);auto& slot=data->slots[(n-1)%Capacity];InterlockedExchange(&slot.sequence,-n);
        FILETIME utc={};GetSystemTimeAsFileTime(&utc);
        slot.record={tick,(ULONGLONG(utc.dwHighDateTime)<<32)|utc.dwLowDateTime,LONG(stage),phase,GetCurrentThreadId(),task,modules};
        InterlockedExchange(&slot.sequence,n);InterlockedExchange(&data->published,n);
    }
};
class Scope {
    Trace& trace;Stage previous;
public:Scope(Trace& t,Stage s):trace(t),previous(t.stage()){trace.mark(s);}~Scope(){trace.mark(previous);}
};
class Reader {
    HANDLE mapping=nullptr;const Shared* data=nullptr;
public:
    explicit Reader(DWORD pid){mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,mappingName(pid).c_str());if(mapping)data=static_cast<const Shared*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(Shared)));}
    ~Reader(){if(data)UnmapViewOfFile(data);if(mapping)CloseHandle(mapping);}
    LONG latest()const{return data&&data->version==1?data->published:0;}
    bool get(LONG n,Record& r)const{
        if(!data||n<=0)return false;const auto& slot=data->slots[(n-1)%Capacity];
        LONG before=slot.sequence;MemoryBarrier();if(before!=n)return false;
        r=slot.record;MemoryBarrier();return slot.sequence==before;
    }
};
inline void processSnapshot(const char* role,DWORD pid){
    HANDLE p=pid?OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid):nullptr;
    if(!p){printf("Diagnostic process role=%s pid=%lu unavailable=%lu\n",role,pid,GetLastError());return;}
    DWORD exit=0,handles=0;GetExitCodeProcess(p,&exit);GetProcessHandleCount(p,&handles);
    PROCESS_MEMORY_COUNTERS_EX memory={};memory.cb=sizeof(memory);BOOL haveMemory=GetProcessMemoryInfo(p,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory));
    printf("Diagnostic process role=%s pid=%lu exit=%lu handles=%lu gdi=%lu user=%lu memoryAvailable=%d workingSet=%llu privateBytes=%llu\n",
        role,pid,exit,handles,GetGuiResources(p,GR_GDIOBJECTS),GetGuiResources(p,GR_USEROBJECTS),haveMemory,
        static_cast<unsigned long long>(memory.WorkingSetSize),static_cast<unsigned long long>(memory.PrivateUsage));CloseHandle(p);
}
inline void snapshot(const Reader& reader,DWORD controller,DWORD cause,ULONGLONG pulseAge){
    FILETIME ft={};GetSystemTimeAsFileTime(&ft);SYSTEMTIME utc={};FileTimeToSystemTime(&ft,&utc);
    printf("SESSION DIAGNOSTIC UTC=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ controller=%lu recoveryCause=%lu lastPulseAgeMs=%llu\n",
        utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds,controller,cause,pulseAge);
    LONG last=reader.latest();Record latest={};ULONGLONG now=GetTickCount64();
    if(reader.get(last,latest))printf("Controller last stage=%s phase=%ld thread=%lu stageAgeMs=%llu\n",name(Stage(latest.stage)),latest.phase,latest.thread,now-latest.tick);
    else printf("Controller last stage unavailable (missing or interrupted diagnostic write)\n");
    for(LONG n=(last>Capacity?last-Capacity+1:1);n<=last;++n){Record r={};if(reader.get(n,r))
        printf("Diagnostic breadcrumb seq=%ld tick=%llu utcFileTime=%llu stage=%s phase=%ld thread=%lu task=%lu modules=%lu\n",n,r.tick,r.utc,name(Stage(r.stage)),r.phase,r.thread,r.task,r.modules);}
    MEMORYSTATUSEX mem={sizeof(mem)};if(GlobalMemoryStatusEx(&mem))printf("Diagnostic system memoryLoad=%lu availablePhysical=%llu availableCommit=%llu\n",mem.dwMemoryLoad,mem.ullAvailPhys,mem.ullAvailPageFile);
    processSnapshot("controller",controller);if(latest.task)processSnapshot("taskbar",latest.task);if(latest.modules)processSnapshot("modules",latest.modules);
    puts("END SESSION DIAGNOSTIC");fflush(stdout);
}
}
