// GPL-2.0-or-later. Shared only by the native module and its recovery helper.
#pragma once
#include <windows.h>
#include <cstdint>
namespace nVWM {
constexpr wchar_t managedProperty[]=L"LiteStep.nVWM.External.2";
constexpr ULONG_PTR protocol=0x564d5732;
enum class RecoveryOp:DWORD {Enroll=1,Hide,Show,Forget,Exit};
struct RecoveryRecord {
    HWND window=nullptr;
    DWORD pid=0,thread=0;
    ULONGLONG created=0;
    UINT_PTR cookie=0;
    UINT show=SW_SHOWNORMAL;
    BOOL hidden=FALSE;
};
struct RecoveryRequest {RecoveryOp op;RecoveryRecord record;};
inline ULONGLONG processBirth(DWORD pid){
    HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!p)return 0;FILETIME a={},b={},c={},d={};
    bool ok=GetProcessTimes(p,&a,&b,&c,&d)!=FALSE;CloseHandle(p);
    return ok?(static_cast<ULONGLONG>(a.dwHighDateTime)<<32)|a.dwLowDateTime:0;
}
inline bool sameWindow(const RecoveryRecord& r,bool marked=true){
    DWORD pid=0;DWORD thread=GetWindowThreadProcessId(r.window,&pid);
    return thread&&thread==r.thread&&pid==r.pid&&processBirth(pid)==r.created
        &&(!marked||GetPropW(r.window,managedProperty)==reinterpret_cast<HANDLE>(r.cookie));
}
inline bool queueVisibility(const RecoveryRecord& r,bool visible){
    return ShowWindowAsync(r.window,visible?(r.show==SW_SHOWMINIMIZED?SW_SHOWMINNOACTIVE:SW_SHOWNA):SW_HIDE)!=FALSE;
}
inline void restoreRecord(const RecoveryRecord& r){
    if(!sameWindow(r))return;
    if(r.hidden)queueVisibility(r,true);
    RemovePropW(r.window,managedProperty);
}
}
