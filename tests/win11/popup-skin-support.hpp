#pragma once
#include <commctrl.h>
static bool popupSkinEnabled=false;
static LRESULT CALLBACK popupSkinProc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(message==WM_NCDESTROY){RemoveWindowSubclass(window,popupSkinProc,1);return DefSubclassProc(window,message,w,l);}
    bool close=false; // Native nPopup handles Escape one submenu level at a time.
    if(message==WM_LBUTTONUP){
        RECT r={};GetClientRect(window,&r);int dpi=GetDpiForWindow(window);
        close=GET_X_LPARAM(l)>=r.right-MulDiv(24,dpi,96)&&GET_Y_LPARAM(l)>=MulDiv(5,dpi,96)&&GET_Y_LPARAM(l)<MulDiv(26,dpi,96);
    }
    if(close){
        // Use nPopup's normal focus-loss close path, including its open children.
        SendMessageW(window,WM_MOUSELEAVE,0,0);
        SendMessageW(window,WM_ACTIVATE,WA_INACTIVE,0);
        return 0;
    }
    return DefSubclassProc(window,message,w,l);
}
static void syncPopupSkinWindows(){
    if(!popupSkinEnabled)return;
    EnumWindows([](HWND w,LPARAM)->BOOL{
        DWORD pid=0;GetWindowThreadProcessId(w,&pid);
        if(pid!=GetCurrentProcessId())return TRUE;
        wchar_t cls[64]={};GetClassNameW(w,cls,64);
        if(!wcscmp(cls,L"LSnPopupDrawable"))SetWindowSubclass(w,popupSkinProc,1,0);
        return TRUE;
    },0);
}
