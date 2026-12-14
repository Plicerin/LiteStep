#pragma once
#include <windows.h>
// Register the task-window role only after Explorer has released the desktop.
// This is the same RSH_TASKMAN registration used by LiteStep's normal shell mode.
// A separate hidden window keeps the module controls a normal taskbar task.
class SessionTaskWindow {
    using Register=BOOL(WINAPI*)(HWND,int);
    using GetTaskman=HWND(WINAPI*)();
    HMODULE shell=nullptr;Register registerShell=nullptr;HWND window=nullptr;
public:
    bool start() {
        if(window)return true;
        auto get=reinterpret_cast<GetTaskman>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetTaskmanWindow"));
        if(GetShellWindow()||!get||get())return false;
        shell=LoadLibraryW(L"shell32.dll");
        registerShell=shell?reinterpret_cast<Register>(GetProcAddress(shell,MAKEINTRESOURCEA(181))):nullptr;
        if(!registerShell){stop();return false;}
        window=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"LiteStep session task window",WS_POPUP,
            0,0,0,0,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window||!registerShell(window,3)||get()!=window){stop();return false;}
        return true;
    }
    void stop() {
        if(window){if(registerShell)registerShell(window,0);DestroyWindow(window);window=nullptr;}
        if(shell){FreeLibrary(shell);shell=nullptr;}registerShell=nullptr;
    }
    ~SessionTaskWindow(){stop();}
};
