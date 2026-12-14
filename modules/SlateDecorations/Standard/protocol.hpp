#pragma once
#include <windows.h>
#include <string>
#include <filesystem>
namespace StandardDecoration {
constexpr DWORD protocolVersion=1;
constexpr wchar_t fixtureClass[]=L"LiteStepStandardFrameFixture.1";
inline UINT commandMessage(){static UINT id=RegisterWindowMessageW(L"LiteStep.StandardFrame.Command.1");return id;}
inline ULONGLONG birth(HANDLE p){FILETIME c{},e{},k{},u{};return GetProcessTimes(p,&c,&e,&k,&u)?(ULONGLONG(c.dwHighDateTime)<<32)|c.dwLowDateTime:0;}
enum Operation:DWORD{Apply=1,Restore=2,Inspect=3};
enum Result:LONG{Pending=0,Applied=1,Restored=2,Native=3,Rejected=4,CleanupPending=5,Failed=6};
struct Request {
    DWORD version=protocolVersion,operation=0,pid=0,tid=0,controllerPid=0,failureStep=0;
    ULONGLONG window=0,targetBirth=0,controllerBirth=0;
    wchar_t themePath[MAX_PATH]{};
    volatile LONG result=Pending;
};
inline std::wstring mappingName(DWORD pid,DWORD tid,ULONG_PTR token){return L"Local\\LiteStep.StandardFrame.1."+std::to_wstring(pid)+L"."+std::to_wstring(tid)+L"."+std::to_wstring(token);}
inline std::filesystem::path directory(){wchar_t p[32768]{};GetModuleFileNameW(nullptr,p,32768);return std::filesystem::path(p).parent_path();}
// Explicit target only. No enumeration, global hook, remote thread or process write.
// The preview's compatibility profile is intentionally limited to its fixture.
inline Result request(HWND target,Operation operation,const std::filesystem::path& theme,HANDLE lease=nullptr,DWORD failureStep=0){
    DWORD pid=0,tid=GetWindowThreadProcessId(target,&pid);wchar_t cls[128]{};GetClassNameW(target,cls,128);
    if(!tid||wcscmp(cls,fixtureClass))return Rejected;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);if(!process)return Rejected;
    auto created=birth(process);CloseHandle(process);if(!created)return Rejected;
    static ULONG_PTR sequence=0;auto token=(ULONG_PTR(GetCurrentProcessId())<<32)|++sequence;
    auto name=mappingName(pid,tid,token);HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Request),name.c_str());
    if(!mapping||GetLastError()==ERROR_ALREADY_EXISTS){if(mapping)CloseHandle(mapping);return Failed;}
    auto data=(Request*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Request));if(!data){CloseHandle(mapping);return Failed;}
    *data=Request{};data->operation=operation;data->pid=pid;data->tid=tid;data->window=(ULONGLONG)target;data->targetBirth=created;data->failureStep=failureStep;
    HANDLE controller=lease?lease:GetCurrentProcess();data->controllerPid=GetProcessId(controller);data->controllerBirth=birth(controller);
    auto path=theme.wstring();if(path.size()>=MAX_PATH){UnmapViewOfFile(data);CloseHandle(mapping);return Rejected;}wcscpy_s(data->themePath,path.c_str());
    HMODULE library=LoadLibraryW((directory()/L"StandardFrameAdapter.dll").c_str());
    auto entry=library?(HOOKPROC)GetProcAddress(library,"StandardFrameHook"):nullptr;
    HHOOK hook=entry?SetWindowsHookExW(WH_CALLWNDPROC,entry,library,tid):nullptr;
    DWORD_PTR response=0;BOOL delivered=hook&&SendMessageTimeoutW(target,commandMessage(),token,0,SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,2000,&response);
    Result result=delivered?Result(InterlockedCompareExchange(&data->result,0,0)):CleanupPending;
    if(!hook)result=Failed;
    if(hook)UnhookWindowsHookEx(hook);if(library)FreeLibrary(library);UnmapViewOfFile(data);CloseHandle(mapping);return result;
}
}
