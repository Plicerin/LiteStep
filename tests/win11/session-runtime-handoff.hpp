#pragma once
#include <windows.h>
#include <string>
#include <cstdio>
namespace SessionRuntimeHandoff {
inline bool hasUserWindows(DWORD process){
    struct State{DWORD process;bool found;} state={process,false};
    bool enumerated=EnumWindows([](HWND w,LPARAM value)->BOOL{
        auto s=reinterpret_cast<State*>(value);DWORD pid=0;GetWindowThreadProcessId(w,&pid);
        if(pid!=s->process||!IsWindowVisible(w))return TRUE;
        wchar_t cls[128]={};RECT r={};GetClassNameW(w,cls,128);GetWindowRect(w,&r);
        // Explorer leaves this non-interactive one-pixel helper after handoff.
        if(!wcscmp(cls,L"ThumbnailDeviceHelperWnd")&&r.right-r.left<=1&&r.bottom-r.top<=1)return TRUE;
        s->found=true;return FALSE;
    },reinterpret_cast<LPARAM>(&state))!=FALSE;
    return state.found||!enumerated;
}
inline void prepare(HWND host,HANDLE originalExplorer){
    DWORD requested=static_cast<DWORD>(reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.AppRuntimePid")));
    if(!requested||GetPropW(host,L"LiteStep.AppRuntimeReady")==reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(requested)))return;
    DWORD shellPid=0;HWND shell=GetShellWindow();GetWindowThreadProcessId(shell,&shellPid);if(shellPid!=requested)return;
    HANDLE runtime=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,requested);if(!runtime)return;
    wchar_t path[32768]={},system[MAX_PATH]={};DWORD length=32768;GetSystemDirectoryW(system,MAX_PATH);
    bool valid=WaitForSingleObject(runtime,0)==WAIT_TIMEOUT&&QueryFullProcessImageNameW(runtime,0,path,&length)&&!_wcsicmp(path,(std::wstring(system)+L"\\ShellAppRuntime.exe").c_str());
    if(valid&&shell==GetShellWindow()){
        if(!originalExplorer||WaitForSingleObject(originalExplorer,0)==WAIT_OBJECT_0){
            RemovePropW(host,L"LiteStep.AppRuntimeError");SetPropW(host,L"LiteStep.AppRuntimeReady",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(requested)));
        }else if(hasUserWindows(GetProcessId(originalExplorer))){SetPropW(host,L"LiteStep.AppRuntimeError",reinterpret_cast<HANDLE>(ERROR_BUSY));}
        else if(TerminateProcess(originalExplorer,0)){
            // The retained handle identifies only the original, already released
            // Explorer shell. The runtime must own Progman before this step so
            // Winlogon's shell restart cannot reclaim LiteStep's desktop.
            printf("App runtime ready; retired original Explorer PID=%lu\n",GetProcessId(originalExplorer));
        }else SetPropW(host,L"LiteStep.AppRuntimeError",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(GetLastError())));
    }
    CloseHandle(runtime);
}
}
