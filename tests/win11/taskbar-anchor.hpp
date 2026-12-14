#pragma once
#include <windows.h>
#include <string>
// Window properties can fail to allocate even when the taskbar itself works.
// Prefer the explicit marker, but accept one unambiguous pane belonging to the
// exact configured executable. Never attach companions to an arbitrary LSnPane.
static bool taskbarMatches(HWND w,const std::wstring& executable,HMONITOR monitor){
    wchar_t cls[64]={};
    if(!GetClassNameW(w,cls,64)||wcscmp(cls,L"LSnPane")||(GetWindowLongPtrW(w,GWL_STYLE)&WS_CHILD))return false;
    if(monitor&&MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST)!=monitor)return false;
    DWORD pid=0;GetWindowThreadProcessId(w,&pid);
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return false;
    wchar_t path[32768];DWORD size=_countof(path);
    BOOL read=QueryFullProcessImageNameW(process,0,path,&size);CloseHandle(process);
    return read&&!_wcsicmp(path,executable.c_str());
}
static HWND findTaskbarAnchor(const std::wstring& executable,HMONITOR monitor=nullptr,HWND previous=nullptr){
    if(executable.empty())return nullptr;
    // Only the explicitly marked pane can skip a desktop-wide search. Recheck
    // its identity on every poll, including after a taskbar or display change.
    if(previous&&GetPropW(previous,L"LiteStep.nTask.Control.1")&&taskbarMatches(previous,executable,monitor))return previous;
    struct Search{const std::wstring& executable;HMONITOR monitor;HWND marked=nullptr,fallback=nullptr;unsigned count=0;}search{executable,monitor};
    EnumWindows([](HWND w,LPARAM arg)->BOOL{
        auto& s=*reinterpret_cast<Search*>(arg);
        if(!taskbarMatches(w,s.executable,s.monitor))return TRUE;
        if(GetPropW(w,L"LiteStep.nTask.Control.1")){s.marked=w;return FALSE;}
        s.fallback=w;++s.count;return TRUE;
    },reinterpret_cast<LPARAM>(&search));
    return search.marked?search.marked:search.count==1?search.fallback:nullptr;
}
