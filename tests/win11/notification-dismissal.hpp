#pragma once
#include <windows.h>

// UI-thread state. Only the coordinator knows whether Windows still shows the panel.
struct NotificationDismissal {
    bool shown=false, queued=false, desktopPress=false;
    static bool press(UINT message){
        switch(message){
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
        case WM_NCLBUTTONDOWN: case WM_NCRBUTTONDOWN: case WM_NCMBUTTONDOWN: case WM_NCXBUTTONDOWN:
        case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: case WM_POINTERDOWN:
            return true;
        default:return false;
        }
    }
    // WM_MOUSEACTIVATE and WM_PARENTNOTIFY are sent directly to the
    // surface, including when a child consumes the queued mouse message.
    static bool desktopMessage(UINT message,WPARAM w,LPARAM l){
        if(message==WM_MOUSEACTIVATE)return press(HIWORD(l));
        if(message==WM_PARENTNOTIFY)return press(LOWORD(w));
        return press(message);
    }
    static bool outside(const MSG& m,HWND button){
        if(m.hwnd==button || (button && IsChild(button,m.hwnd)))return false;
        return press(m.message);
    }
    bool clicked(bool pending,bool desktop=false){
        if(!pending&&!shown)return false;
        desktopPress=desktop;
        if(pending){queued=true;return false;}
        return shown;
    }
    bool finished(bool closing,HRESULT hr,bool visible){
        if(SUCCEEDED(hr))shown=visible;
        bool retry=queued && !closing && shown;
        if(!retry)desktopPress=false;
        queued=false;
        return retry;
    }
};
