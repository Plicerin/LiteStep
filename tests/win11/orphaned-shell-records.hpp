#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Diagnostic recovery for the x64 SHCore shared-memory atom format verified on
// this Windows build with SHAllocShared to a disposable child process. Do not
// use this as a general atom sweeper. Unknown formats and live owners are kept.
namespace OrphanedShellRecords {
struct Record { uint64_t marker, handle, owner; };
inline bool decode(const wchar_t* name, Record& record) {
    if (!name || wcslen(name)!=32) return false;
    unsigned char bytes[24]={}; unsigned bits=0, count=0, offset=0;
    for(unsigned i=0;i<32;++i) {
        unsigned c=name[i]; if(c<33 || c>96)return false;
        bits|=((c-32)&63)<<count; count+=6;
        if(count>=8){bytes[offset++]=(unsigned char)bits;bits>>=8;count-=8;}
    }
    memcpy(&record,bytes,sizeof(record));
    return record.marker==0x4352414d && record.handle && !(record.handle&3)
        && record.handle<=0xffffffffULL && record.owner && record.owner<=0xffffffffULL;
}
inline bool absent(DWORD pid) {
    SetLastError(0);HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    if(process){bool exited=WaitForSingleObject(process,0)==WAIT_OBJECT_0;CloseHandle(process);return exited;}
    // Access denied and resource failures are not evidence of exit. A live
    // reused PID also fails closed; signaled retained objects are confirmed dead.
    return GetLastError()==ERROR_INVALID_PARAMETER;
}
struct Basic { USHORT refs,flags,length; wchar_t name[256]; };
using Query=LONG(NTAPI*)(USHORT,ULONG,PVOID,ULONG,PULONG);
inline bool query(ATOM atom,Basic& b) {
    // Establish the calling thread's USER/window-station connection before
    // the native query; otherwise it can return STATUS_ACCESS_DENIED.
    wchar_t connected[256];if(!GlobalGetAtomNameW(atom,connected,256))return false;
    static auto fn=(Query)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationAtom");
    b={};ULONG size=0;return fn&&fn(atom,0,&b,sizeof(b),&size)>=0&&b.length<sizeof(b.name);
}
inline bool candidate(ATOM atom,Basic& basic,Record& record) {
    return query(atom,basic)&&basic.flags==2&&basic.refs==1&&basic.length==64
        &&decode(basic.name,record)&&absent((DWORD)record.owner);
}
inline bool release(ATOM atom,const Basic& expected,const Record& record) {
    // Retain the exited process object too, so even a rapidly reused numeric
    // PID cannot redirect SHFreeShared toward a new process during cleanup.
    HANDLE owner=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,(DWORD)record.owner);
    if(!owner)return false;
    struct HeldProcess { HANDLE value; ~HeldProcess(){CloseHandle(value);} } heldOwner={owner};
    if(WaitForSingleObject(owner,0)!=WAIT_OBJECT_0)return false;
    Basic current={};Record decoded={};
    if(!candidate(atom,current,decoded)||wcscmp(current.name,expected.name)!=0)return false;
    // Hold an extra reference while validating: the numeric atom cannot be
    // recycled underneath SHFreeShared. Balance only our own reference on bail.
    ATOM held=GlobalAddAtomW(expected.name);if(!held)return false;
    bool released=false;
    if(held==atom&&query(atom,current)&&current.refs==2&&current.flags==2
        &&wcscmp(current.name,expected.name)==0&&absent((DWORD)record.owner)) {
        HMODULE lib=LoadLibraryExW(L"shlwapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto freeShared=lib?(BOOL(WINAPI*)(HANDLE,DWORD))GetProcAddress(lib,MAKEINTRESOURCEA(10)):nullptr;
        if(freeShared)released=freeShared((HANDLE)(ULONG_PTR)atom,(DWORD)record.owner)!=FALSE;
        if(lib)FreeLibrary(lib);
    }
    GlobalDeleteAtom(held);return released;
}
// Production callers supply retained handles to their own children. No global
// orphan sweep: process identity remains pinned throughout exit and cleanup.
inline unsigned releaseExitedProcess(HANDLE process) {
    if(!process||WaitForSingleObject(process,0)!=WAIT_OBJECT_0)return 0;
    DWORD pid=GetProcessId(process);if(!pid)return 0;unsigned released=0;
    for(unsigned a=0xc000;a<=0xffff;++a){Basic b={};Record r={};
        if(query((ATOM)a,b)&&decode(b.name,r)&&r.owner==pid
            &&candidate((ATOM)a,b,r)&&release((ATOM)a,b,r))++released;
    }
    return released;
}
class JobOwners {
    std::vector<HANDLE> processes_;
public:
    explicit JobOwners(HANDLE job) {
        // Session jobs are small. Fail closed if the bounded snapshot cannot fit.
        struct List { DWORD assigned,count; ULONG_PTR ids[256]; } list={};
        if(!QueryInformationJobObject(job,JobObjectBasicProcessIdList,&list,sizeof(list),nullptr)||list.count>256)return;
        for(DWORD i=0;i<list.count;++i){
            HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,(DWORD)list.ids[i]);BOOL owned=FALSE;
            if(p&&IsProcessInJob(p,job,&owned)&&owned)processes_.push_back(p);else if(p)CloseHandle(p);
        }
    }
    JobOwners(const JobOwners&)=delete;JobOwners& operator=(const JobOwners&)=delete;
    unsigned releaseExited(){unsigned count=0;for(auto p:processes_)count+=releaseExitedProcess(p);return count;}
    ~JobOwners(){for(auto p:processes_)CloseHandle(p);}
};
}
