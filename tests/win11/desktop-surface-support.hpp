#pragma once
// Visible preview desktop: only our windows are positioned or parented.
// Explorer's windows, wallpaper setting and work areas remain untouched.
#include "notification-dismissal.hpp"
static void (*onDesktopPress)()=nullptr;
static WNDPROC desktopSurfaceOriginalProc=nullptr;
static HWND surfaceShellAnchor(){
    HWND result=nullptr;
    EnumWindows([](HWND w,LPARAM p)->BOOL{
        DWORD pid=0;GetWindowThreadProcessId(w,&pid);
        if(pid==observerExplorerPid&&FindWindowExW(w,nullptr,L"SHELLDLL_DefView",nullptr)){
            *reinterpret_cast<HWND*>(p)=w;return FALSE;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    return result?result:observerShell;
}
static HWND surfaceInsertAfter(){
    if(traySession)return HWND_BOTTOM;
    HWND previous=GetWindow(surfaceShellAnchor(),GW_HWNDPREV);
    if(previous==deskContainer)previous=GetWindow(previous,GW_HWNDPREV);
    return previous?previous:HWND_TOP;
}
static void positionDesktopSurface(){
    SetWindowPos(deskContainer,surfaceInsertAfter(),GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),
        GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),SWP_NOACTIVATE);
    if(deskWindow)SetWindowPos(deskWindow,HWND_BOTTOM,0,0,GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),SWP_NOACTIVATE|SWP_NOSENDCHANGING);
}
static LRESULT CALLBACK surfaceWindowProc(HWND w,UINT m,WPARAM a,LPARAM b){
    if(onDesktopPress&&NotificationDismissal::desktopMessage(m,a,b))onDesktopPress();
    if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(m==WM_WINDOWPOSCHANGING){auto pos=reinterpret_cast<WINDOWPOS*>(b);pos->hwndInsertAfter=surfaceInsertAfter();pos->flags|=SWP_NOACTIVATE;return 0;}
    if(m==WM_DISPLAYCHANGE){positionDesktopSurface();return 0;}
    // Windows broadcasts target top-level windows; nDesk is contained below
    // this surface and otherwise never sees a wallpaper or background change.
    if(m==WM_SETTINGCHANGE||m==WM_SYSCOLORCHANGE){
        if(deskWindow){
            if(m==WM_SYSCOLORCHANGE)SendMessageW(deskWindow,WM_SETTINGCHANGE,SPI_SETDESKWALLPAPER,0);
            else SendMessageW(deskWindow,m,a,b);
        }
        return 0;
    }
    if(m==WM_CLOSE){PostMessageW(host,WM_CLOSE,0,0);return 0;}
    return DefWindowProcW(w,m,a,b);
}
static LRESULT CALLBACK surfaceDeskProc(HWND w,UINT m,WPARAM a,LPARAM b){
    if(onDesktopPress&&NotificationDismissal::desktopMessage(m,a,b))onDesktopPress();
    if(m==WM_RBUTTONUP){desktopMenuPoint={GET_X_LPARAM(b),GET_Y_LPARAM(b)};ClientToScreen(w,&desktopMenuPoint);}
    if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    return CallWindowProcW(desktopSurfaceOriginalProc,w,m,a,b);
}
static bool createDesktopSurface(HINSTANCE instance){
    WNDCLASSW wc={};wc.lpfnWndProc=surfaceWindowProc;wc.hInstance=instance;wc.lpszClassName=L"LiteStepDesktopSurface";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_DESKTOP+1);
    if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){printf("Desktop surface RegisterClass failed: %lu\n",GetLastError());return false;}
    deskContainer=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"LiteStep desktop",WS_POPUP|WS_CLIPCHILDREN,
        GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),nullptr,nullptr,instance,nullptr);
    // Recognized by LiteStep's fullscreen detector across process boundaries.
    // Set before showing the wallpaper so startup enumeration also excludes it.
    if(!deskContainer){printf("Desktop surface CreateWindow failed: %lu\n",GetLastError());return false;}
    if(!SetPropW(deskContainer,L"LiteStep.DesktopSurface.1",deskContainer)){printf("Desktop surface identity property failed: %lu\n",GetLastError());return false;}
    return true;
}
static bool showDesktopSurface(){
    if(!deskWindow||GetParent(deskWindow)!=deskContainer)return false;
    desktopSurfaceOriginalProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(deskWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(surfaceDeskProc)));
    if(!desktopSurfaceOriginalProc)return false;
    ShowWindow(deskContainer,SW_SHOWNOACTIVATE);positionDesktopSurface();
    InvalidateRect(deskWindow,nullptr,FALSE);UpdateWindow(deskWindow);
    SetPropW(host,L"LiteStep.DesktopSurface.1",deskContainer);
    SetPropW(host,L"LiteStep.DesktopIcons.1",deskWindow);
    return IsWindowVisible(deskWindow)!=FALSE;
}
static void stopDesktopSurface(){
    if(desktopSurfaceOriginalProc&&IsWindow(deskWindow))SetWindowLongPtrW(deskWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(desktopSurfaceOriginalProc));
    desktopSurfaceOriginalProc=nullptr;
    if(desktopSurfaceEnabled&&deskContainer)ShowWindow(deskContainer,SW_HIDE);
}
