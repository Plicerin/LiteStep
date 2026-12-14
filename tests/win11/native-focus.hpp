#pragma once
#include <windows.h>
namespace ShellUI {
inline void keepOnScreen(HWND window){
    RECT r={};if(!GetWindowRect(window,&r))return;MONITORINFO m={sizeof(m)};
    if(!GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&m))return;
    LONG x=r.left,y=r.top;if(x+(r.right-r.left)>m.rcWork.right)x=m.rcWork.right-(r.right-r.left);if(y+(r.bottom-r.top)>m.rcWork.bottom)y=m.rcWork.bottom-(r.bottom-r.top);
    if(x<m.rcWork.left)x=m.rcWork.left;if(y<m.rcWork.top)y=m.rcWork.top;
    if(x!=r.left||y!=r.top)SetWindowPos(window,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
}
class ReturnFocus {
    HWND previous=nullptr;DWORD thread=0,process=0;
public:
    void remember(){previous=GetForegroundWindow();if(!previous)previous=GetActiveWindow();thread=GetWindowThreadProcessId(previous,&process);}
    void close(HWND closing){
        HWND currentFocus=GetForegroundWindow();if(!currentFocus)currentFocus=GetActiveWindow();
        bool restore=currentFocus==closing;
        DestroyWindow(closing);
        if(!restore||!IsWindow(previous)||!IsWindowVisible(previous)||IsIconic(previous))return;
        DWORD current=0;auto owner=GetWindowThreadProcessId(previous,&current);
        if(owner==thread&&current==process&&previous!=closing){if(!GetForegroundWindow()&&thread==GetCurrentThreadId())SetActiveWindow(previous);else SetForegroundWindow(previous);}
    }
};
}
