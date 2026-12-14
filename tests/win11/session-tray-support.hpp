#pragma once
#include "session-task-window.hpp"
#include "session-app-runtime.hpp"
static SessionAppRuntime sessionAppRuntime;
static SessionTaskWindow sessionTaskWindow;
static bool traySession=false;
static bool sessionRuntimeRequired=false;
static ULONGLONG sessionRuntimeStarted=0;
static bool privateSessionFixture(){
    HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    wchar_t current[256]={},active[256]={};DWORD needed=0;
    bool read=input&&GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,current,sizeof(current),&needed)&&
        GetUserObjectInformationW(input,UOI_NAME,active,sizeof(active),&needed);
    if(input)CloseDesktop(input);
    return read&&std::wstring(current).find(L"LiteStepSuiteSessionCheck-")==0&&wcscmp(current,active)!=0;
}
static HANDLE trayRecovery=nullptr;
static HWND (__cdecl *sessionTrayReplay)()=nullptr;
static void (__cdecl *sessionTrayStop)()=nullptr;
static bool sessionTrayAlive(HWND host){
    DWORD recoveryState=trayRecovery?WaitForSingleObject(trayRecovery,0):WAIT_FAILED;
    HWND endpoint=FindWindowW(L"Shell_TrayWnd",nullptr);DWORD pid=0;
    GetWindowThreadProcessId(endpoint,&pid);
    HWND shell=GetShellWindow();
    if(recoveryState==WAIT_TIMEOUT&&sessionRuntimeRequired&&!sessionAppRuntime.alive()&&pid==GetCurrentProcessId()){
        auto repair=sessionAppRuntime.repair();
        if(repair==SessionAppRuntime::Repair::Waiting)return true;
        if(repair==SessionAppRuntime::Repair::Replaced){
            LiteStepWindowState::set(host,L"LiteStep.AppRuntimePid",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(sessionAppRuntime.id())));
            RemovePropW(host,L"LiteStep.AppRuntimeReady");RemovePropW(host,L"LiteStep.AppRuntimeError");shell=GetShellWindow();
        }
    }
    bool alive=recoveryState==WAIT_TIMEOUT&&(!sessionRuntimeRequired||sessionAppRuntime.alive())&&(!shell||sessionAppRuntime.ownsWindow(shell))&&pid==GetCurrentProcessId();
    if(!alive){
        DWORD shellPid=0;GetWindowThreadProcessId(shell,&shellPid);
        wchar_t image[32768]={};DWORD size=_countof(image);
        HANDLE process=shellPid?OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,shellPid):nullptr;
        if(process){QueryFullProcessImageNameW(process,0,image,&size);CloseHandle(process);}
        printf("Session health lost: watchdog=%lu shell=%p shellPid=%lu image=%ls tray=%p trayPid=%lu hostPid=%lu runtimePid=%lu\n",
            recoveryState,shell,shellPid,image,endpoint,pid,GetCurrentProcessId(),sessionAppRuntime.id());
    }
    return alive;
}
static bool beginSessionTray(const std::wstring& root){
    // Build pins the exact native receiver used by this host.
#ifndef PREVIEW_SESSION_TRAY_SHA256
#define PREVIEW_SESSION_TRAY_SHA256 ""
#endif
    if(!pinnedModule(root+L"session-tray-service.dll",PREVIEW_SESSION_TRAY_SHA256))return false;
    HMODULE dll=LoadLibraryExW((root+L"session-tray-service.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return false;
    auto start=reinterpret_cast<HRESULT(__cdecl*)(HANDLE)>(GetProcAddress(dll,"SessionTrayStart"));
    sessionTrayReplay=reinterpret_cast<HWND(__cdecl*)()>(GetProcAddress(dll,"SessionTrayReplay"));
    sessionTrayStop=reinterpret_cast<void(__cdecl*)()>(GetProcAddress(dll,"SessionTrayStop"));
    if(!start||!sessionTrayReplay||!sessionTrayStop||FAILED(start(trayRecovery)))return false;
    if(!sessionTaskWindow.start()){sessionTrayStop();return false;}
    return true;
}
