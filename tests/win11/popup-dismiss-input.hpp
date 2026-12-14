#pragma once
#include <windows.h>

inline UINT ApplicationsDismissMessage(){
    static const UINT message=RegisterWindowMessageW(L"LiteStep.Applications.Dismiss.1");
    return message;
}

inline bool applicationsOwnsWindow(HWND root,HWND hit){
    if(!hit)return false;
    HWND top=GetAncestor(hit,GA_ROOT);
    if(top==root || GetPropW(top,L"LiteStep.Applications.Root")==root)return true;
    // A program's shortcut context menu has its own system menu window.
    wchar_t cls[16]={};
    return GetWindowThreadProcessId(top,nullptr)==GetWindowThreadProcessId(root,nullptr)
        && GetClassNameW(top,cls,16) && !wcscmp(cls,L"#32768");
}

inline bool applicationsPress(WPARAM message){
    return message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN || message==WM_MBUTTONDOWN || message==WM_XBUTTONDOWN;
}

inline void routeApplicationsPress(HWND root,HWND hit,WPARAM message){
    auto generation=reinterpret_cast<UINT_PTR>(GetPropW(root,L"LiteStep.Applications.Opening"));
    if(!generation || !applicationsPress(message) || applicationsOwnsWindow(root,hit))return;
    HWND button=static_cast<HWND>(GetPropW(root,L"LiteStep.Applications.Button"));
    if(message==WM_LBUTTONDOWN && button && (button==hit||IsChild(button,hit)))return;
    PostMessageW(root,ApplicationsDismissMessage(),generation,0);
}
