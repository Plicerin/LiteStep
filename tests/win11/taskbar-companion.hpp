#pragma once
#include <windows.h>
#include <commctrl.h>
#pragma comment(lib,"comctl32.lib")
static bool companionAbove(HWND first,HWND second) {
    for(HWND h=GetWindow(second,GW_HWNDPREV);h;h=GetWindow(h,GW_HWNDPREV))if(h==first)return true;
    return false;
}
static bool taskbarCompanionsVisible(HWND taskbar,bool topmost) {
    return IsWindow(taskbar)&&IsWindowVisible(taskbar)&&(!topmost||
        (!GetPropW(taskbar,L"LiteStep.FullscreenCovered.1")&&(GetWindowLongPtrW(taskbar,GWL_EXSTYLE)&WS_EX_TOPMOST)));
}
static LRESULT CALLBACK taskbarCompanionProc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR anchor) {
    if(message==WM_NCDESTROY)RemoveWindowSubclass(window,taskbarCompanionProc,1);
    // Run after nCore: its WM_WINDOWPOSCHANGING handler forces HWND_TOPMOST.
    LRESULT result=DefSubclassProc(window,message,w,l);
    if(message!=WM_WINDOWPOSCHANGING)return result;
    auto& position=*reinterpret_cast<WINDOWPOS*>(l);
    if(position.flags&SWP_NOZORDER)return result;
    if(IsWindow(reinterpret_cast<HWND>(anchor))){
        // Normal-layer companions stay immediately above their bar, beneath
        // application windows covering it, even after a legacy module raises.
        HWND previous=GetWindow(reinterpret_cast<HWND>(anchor),GW_HWNDPREV);
        if(previous==window)previous=GetWindow(window,GW_HWNDPREV);
        position.hwndInsertAfter=(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST)?HWND_NOTOPMOST:
            (previous&&!(GetWindowLongPtrW(previous,GWL_EXSTYLE)&WS_EX_TOPMOST)?previous:HWND_TOP);
        return result;
    }
    HWND after=position.hwndInsertAfter;
    bool raising=after==HWND_TOPMOST || (after==HWND_TOP&&(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST))
        || (IsWindow(after)&&(GetWindowLongPtrW(after,GWL_EXSTYLE)&WS_EX_TOPMOST));
    if(!raising)return result;
    HWND lowestMenu=nullptr;
    EnumWindows([](HWND h,LPARAM p)->BOOL {
        DWORD pid=0;GetWindowThreadProcessId(h,&pid);
        if(pid!=GetCurrentProcessId()||!IsWindowVisible(h)||!(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST))return TRUE;
        wchar_t name[64]={};GetClassNameW(h,name,64);
        if(!wcscmp(name,L"LSnPopupDrawable"))*reinterpret_cast<HWND*>(p)=h;
        return TRUE;
    },reinterpret_cast<LPARAM>(&lowestMenu));
    // Preserve menu/submenu ordering and focus; only constrain our own panel.
    if(lowestMenu&&(after==HWND_TOPMOST||after==HWND_TOP||companionAbove(after,lowestMenu)))
        position.hwndInsertAfter=lowestMenu;
    return result;
}
static void alignTrayHeader(HWND clock,HWND tray) {
    if(!IsWindow(clock)||!IsWindow(tray))return;
    RECT panel={},header={};GetWindowRect(tray,&panel);GetWindowRect(clock,&header);
    if(panel.left!=header.left||panel.top!=header.top)
        SetWindowPos(clock,nullptr,panel.left,panel.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}
// A group may have several peers immediately above the same anchor, e.g.
// the tray, clock and Start button plus the volume controls above the tray.
// Accept only our own linked group. An unrelated window splitting the group
// still needs repair. Bound both walks in case a window disappears mid-scan.
static bool companionInPlace(HWND window,HWND anchor){
    HWND peer=anchor;
    for(int i=0;i<16;++i){
        peer=GetWindow(peer,GW_HWNDPREV);
        if(peer==window)return true;
        if(!peer)return false;
        HWND parent=peer;
        for(int depth=0;depth<2&&parent!=anchor;++depth){
            DWORD_PTR link=0;
            if(GetWindowThreadProcessId(parent,nullptr)!=GetCurrentThreadId()||
               !GetWindowSubclass(parent,taskbarCompanionProc,1,&link)||!link)return false;
            parent=reinterpret_cast<HWND>(link);
        }
        if(parent!=anchor)return false;
    }
    return false;
}
static void syncTaskbarCompanion(HWND window,HWND taskbar,bool visible,bool topmost=true) {
    if(!IsWindow(window))return;
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(pid==GetCurrentProcessId()){
        DWORD_PTR current=0,desired=topmost?0:reinterpret_cast<DWORD_PTR>(taskbar);
        if(!GetWindowSubclass(window,taskbarCompanionProc,1,&current)||current!=desired)
            SetWindowSubclass(window,taskbarCompanionProc,1,desired);
    }
    if(!visible){if(IsWindowVisible(window))ShowWindow(window,SW_HIDE);return;}
    if(!IsWindowVisible(window))ShowWindow(window,SW_SHOWNOACTIVATE);
    if(!topmost&&IsWindow(taskbar)){
        if(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST)
            SetWindowPos(window,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        if(!companionInPlace(window,taskbar))
            SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        return;
    }
    // Fullscreen exit can raise the taskbar over separate legacy windows while
    // their WS_VISIBLE bits stay set. Repair only that relative ordering.
    for(HWND above=GetWindow(window,GW_HWNDPREV);above;above=GetWindow(above,GW_HWNDPREV)) {
        if(above==taskbar){
            SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            break;
        }
    }
}
