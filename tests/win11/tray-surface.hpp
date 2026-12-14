#pragma once
#include <windows.h>
// nTray uses LSnTrayDrawable for the tray, tooltip and notification balloon.
// Z-order and visibility cannot identify the actual tray, especially on refresh.
inline HWND findOwnedTraySurface(){
    HWND found=nullptr;
    EnumWindows([](HWND window,LPARAM context)->BOOL{
        DWORD owner=0;GetWindowThreadProcessId(window,&owner);
        if(owner!=GetCurrentProcessId()||!GetPropW(window,L"LiteStep.TraySurface"))return TRUE;
        wchar_t name[64]={};GetClassNameW(window,name,64);
        if(wcscmp(name,L"LSnTrayDrawable"))return TRUE;
        *reinterpret_cast<HWND*>(context)=window;return FALSE;
    },reinterpret_cast<LPARAM>(&found));
    return found;
}
