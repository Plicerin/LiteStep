// Probe runs on the SAME private desktop as the module and unmodified VLC.
static DWORD checkedVlcPid=0;
static HWND vlcWindow(bool menu) {
    struct Search {bool menu;HWND result;};Search search={menu,nullptr};
    EnumDesktopWindows(GetThreadDesktop(GetCurrentThreadId()),[](HWND h,LPARAM p)->BOOL {
        DWORD pid=0;GetWindowThreadProcessId(h,&pid);if(pid!=checkedVlcPid||!IsWindowVisible(h))return TRUE;
        auto s=reinterpret_cast<Search*>(p);wchar_t cls[256]={},title[256]={};GetClassNameW(h,cls,256);GetWindowTextW(h,title,256);
        bool match=s->menu?(!wcscmp(cls,L"#32768")||wcsstr(cls,L"Popup")!=nullptr):wcsstr(title,L"VLC media player")!=nullptr;
        if(match)s->result=h;return TRUE;
    },reinterpret_cast<LPARAM>(&search));return search.result;
}
template<class F> static bool awaitVlc(F condition,DWORD timeout=7000) {
    ULONGLONG end=GetTickCount64()+timeout;do {if(condition())return true;Sleep(100);}while(GetTickCount64()<end);return false;
}
static bool trayCommand(HWND h,int action) {
    DWORD_PTR result=0;bool sent=SendMessageTimeoutW(h,WM_APP+51,checkedVlcPid,action,SMTO_ABORTIFHUNG,3000,&result)!=0;
    if(!sent||!result)printf("VLC probe tray command failed: action=%d error=%lu result=%llu\n",action,GetLastError(),static_cast<unsigned long long>(result));return sent&&result;
}
static void dumpVlcWindows() {
    EnumDesktopWindows(GetThreadDesktop(GetCurrentThreadId()),[](HWND h,LPARAM)->BOOL {
        DWORD pid=0;GetWindowThreadProcessId(h,&pid);if(pid!=checkedVlcPid)return TRUE;wchar_t cls[256]={},title[256]={};GetClassNameW(h,cls,256);GetWindowTextW(h,title,256);
        printf("VLC probe window=%p class=%ls visible=%d title=%ls\n",h,cls,IsWindowVisible(h),title);return TRUE;
    },0);
}
static int checkVlc(DWORD pid) {
    checkedVlcPid=pid;HWND fixture=FindWindowW(L"LiteStepOriginalModuleTest",L"Original nTray 0.7 - test icon only");
    if(!fixture)return 80;
    HWND iconOwner=nullptr;
    if(!awaitVlc([&](){iconOwner=reinterpret_cast<HWND>(SendMessageW(fixture,WM_APP+52,pid,0));DWORD owner=0;GetWindowThreadProcessId(iconOwner,&owner);return owner==pid;},40000))return 81;
    // Wait for VLC to finish connecting tray signals after registering its icon.
    Sleep(1000);
    if(!trayCommand(fixture,0))return 82;
    if(!trayCommand(fixture,1)||!awaitVlc([](){return vlcWindow(false)!=nullptr;})){dumpVlcWindows();return 83;}
    puts("PASS VLC: tray left-click opened the real player window");
    if(!trayCommand(fixture,1)||!awaitVlc([](){return vlcWindow(false)==nullptr;}))return 84;
    puts("PASS VLC: second tray left-click hid the player window");
    if(!trayCommand(fixture,2)||!awaitVlc([](){return vlcWindow(true)!=nullptr;})){dumpVlcWindows();return 85;}
    puts("PASS VLC: right-click opened the application's context menu");
    HWND menu=vlcWindow(true);PostMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);PostMessageW(menu,WM_KEYUP,VK_ESCAPE,0);
    if(!awaitVlc([](){return vlcWindow(true)==nullptr;}))return 86;
    if(!trayCommand(fixture,1)||!awaitVlc([](){return vlcWindow(false)!=nullptr;}))return 87;
    HANDLE process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return 88;
    PostMessageW(vlcWindow(false),WM_CLOSE,0,0);
    bool exited=WaitForSingleObject(process,7000)==WAIT_OBJECT_0;DWORD code=99;GetExitCodeProcess(process,&code);CloseHandle(process);
    printf("VLC clean exit: ended=%d code=%lu\n",exited,code);
    if(!exited||code)return 89;
    puts("PASS VLC: native icon, callbacks, context menu and clean application exit");return 0;
}
