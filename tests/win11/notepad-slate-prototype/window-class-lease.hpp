#pragma once
#include <windows.h>
#include <mutex>

namespace SlatePreview {
// Each folder has its own UI thread and windows, but the backing window
// classes belong to the process. Hold a reference through Create/DestroyWindow.
template<class Tag> class WindowClassLease {
    inline static std::mutex gate;
    inline static unsigned owners=0;
    inline static WNDCLASSW registered{};
    bool held=false;
public:
    WindowClassLease()=default;
    WindowClassLease(const WindowClassLease&)=delete;
    WindowClassLease& operator=(const WindowClassLease&)=delete;
    bool acquire(const WNDCLASSW& wc){
        std::lock_guard<std::mutex> lock(gate);
        if(owners){
            if(wc.lpfnWndProc!=registered.lpfnWndProc||wc.hInstance!=registered.hInstance||
               wcscmp(wc.lpszClassName,registered.lpszClassName)!=0){
                SetLastError(ERROR_CLASS_ALREADY_EXISTS);return false;
            }
        }else{
            if(!RegisterClassW(&wc)){
                WNDCLASSW old{};
                if(GetLastError()!=ERROR_CLASS_ALREADY_EXISTS||
                   !GetClassInfoW(wc.hInstance,wc.lpszClassName,&old)||old.lpfnWndProc!=wc.lpfnWndProc)return false;
            }
            registered=wc;
        }
        if(!held){++owners;held=true;}
        return true;
    }
    bool release(){
        std::lock_guard<std::mutex> lock(gate);
        if(!held)return true;
        held=false;
        return --owners!=0||UnregisterClassW(registered.lpszClassName,registered.hInstance);
    }
    ~WindowClassLease(){if(held)release();}
};
}
