#pragma once
#include <commctrl.h>
// Adapt the original module windows; nCore remains responsible for moving and painting them.
static bool floatingPanels=false;
static bool floatingPanelControls=false;
static std::wstring floatingPanelState;
struct FloatingPanel { HWND window=nullptr; const wchar_t* name=nullptr; bool dragging=false,hidePressed=false; POINT grip={}; };
static FloatingPanel floatingTray,floatingClock;
static RECT floatingHideRect(HWND window) {
    RECT r={};GetClientRect(window,&r);int dpi=GetDpiForWindow(window);
    // Original NoOS LSBox shortcut: width - 22, 4, size 15 x 15 (DIP).
    r.left=r.right-MulDiv(22,dpi,96);r.top=MulDiv(4,dpi,96);
    r.right=r.left+MulDiv(15,dpi,96);r.bottom=r.top+MulDiv(15,dpi,96);return r;
}
static bool floatingHideHit(HWND window,LPARAM l) {
    RECT r=floatingHideRect(window);POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
    return floatingPanelControls&&PtInRect(&r,p);
}
static void moveFloatingPanel(FloatingPanel& panel,int x,int y) {
    RECT r={};GetWindowRect(panel.window,&r);
    RECT proposed={x,y,x+r.right-r.left,y+r.bottom-r.top};
    MONITORINFO monitor={sizeof(monitor)};
    if(GetMonitorInfoW(MonitorFromRect(&proposed,MONITOR_DEFAULTTONEAREST),&monitor)){
        x=(std::max)(monitor.rcWork.left,(std::min)(LONG(x),monitor.rcWork.right-(r.right-r.left)));
        y=(std::max)(monitor.rcWork.top,(std::min)(LONG(y),monitor.rcWork.bottom-(r.bottom-r.top)));
    }
    wchar_t args[160];swprintf_s(args,L"%s %d %d",panel.name,x,y);
    parseBang(host,L"!nMove",args);
}
static void saveFloatingPanel(FloatingPanel& panel) {
    RECT r={};if(!GetWindowRect(panel.window,&r))return;
    wchar_t value[80];swprintf_s(value,L"%ld %ld",r.left,r.top);
    if(!WritePrivateProfileStringW(L"NoOS",panel.name,value,floatingPanelState.c_str()))
        printf("Could not save floating panel position: %lu\n",GetLastError());
}
static LRESULT CALLBACK floatingPanelProc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data) {
    auto& panel=*reinterpret_cast<FloatingPanel*>(data);
    if(message==WM_NCDESTROY){panel.dragging=panel.hidePressed=false;RemovePropW(window,L"LiteStepFloatingPanel");RemoveWindowSubclass(window,floatingPanelProc,1);panel.window=nullptr;}
    if(message==WM_KEYDOWN&&w==VK_ESCAPE&&panel.hidePressed){panel.hidePressed=false;ReleaseCapture();return 0;}
    if(message==WM_LBUTTONDOWN){
        RECT r={};GetClientRect(window,&r);
        int dpi=GetDpiForWindow(window),x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);
        if(floatingHideHit(window,l)){panel.hidePressed=true;SetCapture(window);return 0;}
        // Only the title strip starts a drag. Content retains the original module callbacks.
        if(x>=0&&x<r.right&&y>=0&&y<MulDiv(23,dpi,96)){
            panel.grip={x,y};panel.dragging=true;SetCapture(window);return 0;
        }
    }
    if(message==WM_MOUSEMOVE&&panel.hidePressed)return 0;
    if(message==WM_LBUTTONUP&&panel.hidePressed){
        bool hide=floatingHideHit(window,l);panel.hidePressed=false;ReleaseCapture();
        if(hide)parseBang(host,L"!nHide",panel.name);
        return 0;
    }
    if(message==WM_MOUSEMOVE&&panel.dragging){
        POINT point={GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(window,&point);
        moveFloatingPanel(panel,point.x-panel.grip.x,point.y-panel.grip.y);return 0;
    }
    if(message==WM_LBUTTONUP&&panel.dragging){panel.dragging=false;ReleaseCapture();saveFloatingPanel(panel);return 0;}
    // A canceled title click must not fall through to the clock's calendar action.
    if(message==WM_LBUTTONUP&&GET_Y_LPARAM(l)>=0&&GET_Y_LPARAM(l)<MulDiv(23,GetDpiForWindow(window),96))return 0;
    if((message==WM_CAPTURECHANGED||message==WM_CANCELMODE)&&panel.dragging){panel.dragging=false;saveFloatingPanel(panel);}
    if(message==WM_CAPTURECHANGED||message==WM_CANCELMODE)panel.hidePressed=false;
    if(message==WM_DISPLAYCHANGE){RECT r={};GetWindowRect(window,&r);moveFloatingPanel(panel,r.left,r.top);}
    return DefSubclassProc(window,message,w,l);
}
static bool attachFloatingPanel(FloatingPanel& panel,HWND window,const wchar_t* name) {
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(!window||pid!=GetCurrentProcessId())return false;
    panel.window=window;panel.name=name;
    if(!SetWindowSubclass(window,floatingPanelProc,1,reinterpret_cast<DWORD_PTR>(&panel)))return false;
    wchar_t saved[80]={};int x=0,y=0;
    GetPrivateProfileStringW(L"NoOS",name,L"",saved,_countof(saved),floatingPanelState.c_str());
    if(swscanf_s(saved,L"%d %d",&x,&y)==2)moveFloatingPanel(panel,x,y);
    SetPropW(window,L"LiteStepFloatingPanel",reinterpret_cast<HANDLE>(1));
    return true;
}
static bool startFloatingPanels() {
    if(!floatingPanels)return true;
    // User state belongs in LocalAppData, outside protected Documents folders.
    // Key by installation path so disposable test suites cannot overwrite live positions.
    wchar_t local[MAX_PATH]={};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local)))return false;
    std::wstring folder=std::wstring(local)+L"\\LiteStepPreview";
    if(!CreateDirectoryW(folder.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    unsigned long long hash=14695981039346656037ULL;
    for(wchar_t c:directory){hash^=static_cast<unsigned>(towlower(c));hash*=1099511628211ULL;}
    wchar_t name[80];swprintf_s(name,L"\\NoOS-panels-%016llx.ini",hash);
    floatingPanelState=folder+name;
    return (!trayEnabled||attachFloatingPanel(floatingTray,FindWindowW(L"LSnTrayDrawable",nullptr),L"SampleTray"))
        &&(!clockEnabled||attachFloatingPanel(floatingClock,clockWindow,L"PreviewClock"));
}
