// Explorer coexistence preview. No hooks or writes inside Explorer's process.
#pragma once
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
static HWND observerShell=nullptr,observerTray=nullptr,observerHost=nullptr;
static DWORD observerExplorerPid=0;
static HHOOK desktopMouseHook=nullptr;
static bool capturedRight=false;
static POINT capturedPoint={};
static constexpr UINT desktopClickMessage=WM_APP+71;
static std::vector<DeskMonitorSnapshot> observerWorkAreas;
static wchar_t observerWallpaper[MAX_PATH]={};
static bool sameClass(HWND window,LPCWSTR expected) {
    wchar_t name[128]={};GetClassNameW(window,name,128);return !wcscmp(name,expected);
}
static bool explorerDesktopSurface(HWND window) {
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(!window || pid!=observerExplorerPid)return false;
    if(sameClass(window,L"SysListView32"))return sameClass(GetParent(window),L"SHELLDLL_DefView");
    if(sameClass(window,L"SHELLDLL_DefView"))return true;
    return window==GetAncestor(window,GA_ROOT) && (sameClass(window,L"Progman")||sameClass(window,L"WorkerW"));
}
static bool observerShellPresent() {
    DWORD shellPid=0,trayPid=0;
    GetWindowThreadProcessId(GetShellWindow(),&shellPid);
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&trayPid);
    return observerExplorerPid && shellPid==observerExplorerPid && trayPid==observerExplorerPid
        && GetShellWindow()==observerShell && FindWindowW(L"Shell_TrayWnd",nullptr)==observerTray;
}
static bool beginObserver() {
    observerShell=GetShellWindow();observerTray=FindWindowW(L"Shell_TrayWnd",nullptr);
    GetWindowThreadProcessId(observerShell,&observerExplorerPid);
    if(!observerShellPresent())return false;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,observerExplorerPid);
    wchar_t path[MAX_PATH]={},windows[MAX_PATH]={};DWORD length=MAX_PATH;
    bool identified=process && QueryFullProcessImageNameW(process,0,path,&length) && GetWindowsDirectoryW(windows,MAX_PATH);
    if(process)CloseHandle(process);
    if(!identified || _wcsicmp(path,(std::wstring(windows)+L"\\explorer.exe").c_str()))return false;
    observerWorkAreas=deskWorkAreas();
    return !observerWorkAreas.empty() && SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,observerWallpaper,0);
}
static bool observerUnchanged() {
    auto after=deskWorkAreas();wchar_t wallpaper[MAX_PATH]={};
    bool ok=observerShellPresent() && after.size()==observerWorkAreas.size()
        && SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,wallpaper,0) && !wcscmp(wallpaper,observerWallpaper);
    for(size_t i=0;ok&&i<after.size();++i)ok=after[i].monitor==observerWorkAreas[i].monitor && EqualRect(&after[i].work,&observerWorkAreas[i].work);
    printf("Observer Explorer PID=%lu; shell/tray/work areas/wallpaper unchanged=%d\n",observerExplorerPid,ok);
    return ok;
}
static bool pinnedModule(const std::wstring& path,const char* expected) {
    FILE* file=nullptr;_wfopen_s(&file,path.c_str(),L"rb");if(!file)return false;
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    bool ok=BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0
        && BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)>=0;
    BYTE buffer[8192];size_t size;
    while(ok && (size=fread(buffer,1,sizeof(buffer),file))!=0)ok=BCryptHashData(hash,buffer,static_cast<ULONG>(size),0)>=0;
    ok=ok&&!ferror(file);fclose(file);
    BYTE digest[32]={};if(ok)ok=BCryptFinishHash(hash,digest,sizeof(digest),0)>=0;
    if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);
    char text[65]={};for(int i=0;i<32;++i)sprintf_s(text+i*2,3,"%02X",digest[i]);
    return ok&&!strcmp(text,expected);
}
static bool pinObserverModules(const std::wstring& root) {
    return pinnedModule(root+L"nCore-0.7.dll","BD212E20A3E944C1562BB75CA8F570350AB10D89EAA083B383EA7C4881E2EA78")
#ifdef PREVIEW_NPOPUP_COMPAT_SHA256
        && (PREVIEW_NPOPUP_COMPAT_SHA256[0]
            ? pinnedModule(root+L"nPopup-compat.dll",PREVIEW_NPOPUP_COMPAT_SHA256)
            : pinnedModule(root+L"nPopup-0.7.dll","750ACAAB621D10EE70E208BE96CE4D76452EA8AA42F935FA4E75DB076DB74C61"))
#else
        && pinnedModule(root+L"nPopup-0.7.dll","750ACAAB621D10EE70E208BE96CE4D76452EA8AA42F935FA4E75DB076DB74C61")
#endif
        && pinnedModule(root+L"nDesk-0.7.dll","97942E8C407065E806DB90AA23E04345D65AB9444B4C5E753ACCE9535335C6E2");
}
// No COM, module calls, cross-process messages, disk I/O or waiting in this callback.
// Preserve normal right-clicks. Only consume a complete Ctrl+right-click pair on Explorer's desktop.
static LRESULT CALLBACK desktopMouseProc(int code,WPARAM message,LPARAM parameter) {
    if(code==HC_ACTION && (message==WM_RBUTTONDOWN || message==WM_RBUTTONUP)) {
        const auto& mouse=*reinterpret_cast<MSLLHOOKSTRUCT*>(parameter);
        if(message==WM_RBUTTONDOWN) {
            capturedRight=false;
            if(!(mouse.flags&LLMHF_INJECTED) && (GetAsyncKeyState(VK_CONTROL)&0x8000)
                && !(GetAsyncKeyState(VK_SHIFT)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000)
                && explorerDesktopSurface(WindowFromPoint(mouse.pt))) {
                capturedRight=true;capturedPoint=mouse.pt;return 1;
            }
        } else if(capturedRight) {
            capturedRight=false;
            if(abs(mouse.pt.x-capturedPoint.x)<=GetSystemMetrics(SM_CXDRAG)
                && abs(mouse.pt.y-capturedPoint.y)<=GetSystemMetrics(SM_CYDRAG)
                && explorerDesktopSurface(WindowFromPoint(mouse.pt)))
                PostMessageW(observerHost,desktopClickMessage,static_cast<WPARAM>(mouse.pt.x),static_cast<LPARAM>(mouse.pt.y));
            return 1;
        }
    }
    return CallNextHookEx(desktopMouseHook,code,message,parameter);
}
static bool startDesktopMouse(HWND target) {
    observerHost=target;
    desktopMouseHook=SetWindowsHookExW(WH_MOUSE_LL,desktopMouseProc,GetModuleHandleW(nullptr),0);
    return desktopMouseHook!=nullptr;
}
static void stopDesktopMouse() {
    if(desktopMouseHook)UnhookWindowsHookEx(desktopMouseHook);
    desktopMouseHook=nullptr;capturedRight=false;
}
