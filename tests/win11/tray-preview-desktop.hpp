// Interactive fixture for the production notification receiver. No Explorer takeover.
static HWND previewStatus=nullptr;
static bool iconsPresent=false;
static int leftClicks=0, rightClicks=0, menuChoices=0, previewPhase=0;
static HWND control(HWND parent,const wchar_t* kind,const wchar_t* title,int id,int x,int y,int width,int height) {
    HWND h=CreateWindowW(kind,title,WS_CHILD|WS_VISIBLE|(!wcscmp(kind,L"BUTTON")?WS_TABSTOP:0),x,y,width,height,parent,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);return h;
}
static void makePreviewHostControls(HWND window) {
    control(window,L"STATIC",thirdPartyVlc?L"Starting the separate VLC copy. Its cone may take a few seconds to appear.":L"Isolated notification tray. Automatic return after two minutes.",102,16,12,600,22);
    control(window,L"BUTTON",L"Return to my desktop",100,16,46,220,32);
    control(window,L"BUTTON",L"Replay registered icons",101,252,46,220,32);
}
static void refreshPreviewStatus(const wchar_t* action) {
    std::wstring text=std::wstring(action)+L"\r\nLeft clicks: "+std::to_wstring(leftClicks)+L"   Right clicks: "+std::to_wstring(rightClicks)+L"   Menu selections: "+std::to_wstring(menuChoices);
    SetWindowTextW(previewStatus,text.c_str());
}
static void addApplicationIcons(HWND window) {
    if(iconsPresent)return;
    for(int i=0;i<2;++i) {
        auto &n=notifications[i];n={};n.cbSize=sizeof(n);n.hWnd=window;n.uID=17;
        n.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|(i?NIF_GUID:0);n.uCallbackMessage=WM_APP+1+i;
        n.hIcon=LoadIconW(nullptr,i?IDI_WARNING:IDI_INFORMATION);
        wcscpy_s(n.szTip,i?L"GUID icon: click or right-click me":L"Legacy icon: click or right-click me");
        if(i)n.guidItem={0x38bc6d10,0xc519,0x4930,{0xac,0x04,0x71,0x7b,0x22,0x33,0x44,0x55}};
        notify(NIM_ADD,i);
    }
    notifications[1].uVersion=NOTIFYICON_VERSION_4;notify(NIM_SETVERSION,1);
    iconsPresent=true;refreshPreviewStatus(L"Two icons added through Shell_NotifyIcon.");
}
static void removeApplicationIcons() {
    if(!iconsPresent)return;
    for(int i=0;i<2;++i)notify(NIM_DELETE,i);
    iconsPresent=false;refreshPreviewStatus(L"Icons removed. Add icons brings them back.");
}
static void makePreviewAppControls(HWND window) {
    SetWindowPos(window,nullptr,80,340,640,240,SWP_NOZORDER);
    control(window,L"STATIC",L"Notification test application - hover and click the two icons above.",0,16,12,600,24);
    control(window,L"BUTTON",L"Add icons",201,16,48,160,32);
    control(window,L"BUTTON",L"Change icons / tooltips",202,190,48,220,32);
    control(window,L"BUTTON",L"Remove icons",203,424,48,180,32);
    previewStatus=control(window,L"STATIC",L"Starting...",0,16,96,588,68);
    ShowWindow(window,SW_SHOWNORMAL);UpdateWindow(window);addApplicationIcons(window);
    if(interactiveSmoke)SetTimer(window,20,500,nullptr);
}
static LRESULT previewAppProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_COMMAND) {
        if(LOWORD(w)==201)addApplicationIcons(window);
        if(LOWORD(w)==203)removeApplicationIcons();
        if(LOWORD(w)==202 && iconsPresent) {
            for(int i=0;i<2;++i) {notifications[i].uFlags=NIF_ICON|NIF_TIP|(i?NIF_GUID:0);notifications[i].hIcon=LoadIconW(nullptr,IDI_ERROR);wcscpy_s(notifications[i].szTip,L"Updated tooltip from application");notify(NIM_MODIFY,i);}
            refreshPreviewStatus(L"Both icons and tooltips updated.");
        }
        return 0;
    }
    if(message==WM_APP+1||message==WM_APP+2) {
        UINT event=message==WM_APP+2?LOWORD(l):static_cast<UINT>(l);
        if(event==WM_LBUTTONUP||event==NIN_SELECT) {++leftClicks;refreshPreviewStatus(L"Application received a left click.");}
        if(event==WM_RBUTTONUP||event==WM_CONTEXTMENU) {
            ++rightClicks;refreshPreviewStatus(L"Application received a right click.");
            HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,1,L"Record menu selection");AppendMenuW(menu,MF_STRING,2,L"Remove test icons");
            POINT p;GetCursorPos(&p);SetForegroundWindow(window);
            if(interactiveSmoke)SetTimer(window,9,150,nullptr);
            UINT selected=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,window,nullptr);
            KillTimer(window,9);DestroyMenu(menu);PostMessageW(window,WM_NULL,0,0);
            if(selected==1){++menuChoices;refreshPreviewStatus(L"Application handled the menu selection.");}
            if(selected==2)removeApplicationIcons();
        }
        return 0;
    }
    if(message==WM_TIMER&&w==9) {GUITHREADINFO info={sizeof(info)};menuObserved=menuObserved||(GetGUIThreadInfo(GetCurrentThreadId(),&info)&&(info.flags&GUI_INMENUMODE));EndMenu();return 0;}
    if(message==WM_TIMER&&w==20) {
        switch(previewPhase++) {
        case 0:
            for(int i=0;i<2;++i) {NOTIFYICONIDENTIFIER id={sizeof(id)};id.hWnd=window;id.uID=17;if(i)id.guidItem=notifications[i].guidItem;RECT r={};appOK=appOK&&SUCCEEDED(Shell_NotifyIconGetRect(&id,&r))&&r.right-r.left==28&&r.bottom-r.top==28;}
            SendMessageW(window,WM_COMMAND,202,0);break;
        case 1: appOK=appOK&&SendMessageW(testHost,WM_APP+50,0,1);break;
        case 2: appOK=appOK&&SendMessageW(testHost,WM_APP+50,1,1);break;
        case 3: SendMessageW(window,WM_COMMAND,203,0);break;
        case 4: SendMessageW(window,WM_COMMAND,201,0);break;
        case 5:
            SendMessageW(testHost,WM_COMMAND,101,0);break;
        case 6:
            printf("Preview controls: api=%d left=%d right=%d menu=%d readded=%d\n",appOK,leftClicks,rightClicks,menuObserved,iconsPresent);
            appOK=appOK&&leftClicks==2&&rightClicks==2&&menuObserved&&iconsPresent;
            removeApplicationIcons();PostQuitMessage(appOK?0:61);break;
        }
        return 0;
    }
    if(message==WM_CLOSE) {removeApplicationIcons();PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,w,l);
}

// Independent process, outside the test job, retains access to the original desktop.
// It returns there even if the controller crashes or the fixture hangs.
static int returnWatchdog(DWORD parentPid,const wchar_t* originalName,const wchar_t* readyName,const wchar_t* stopName) {
    HDESK original=OpenDesktopW(originalName,0,FALSE,DESKTOP_SWITCHDESKTOP);
    HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,parentPid);
    HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,readyName),stop=OpenEventW(SYNCHRONIZE,FALSE,stopName);
    if(!original||!parent||!ready||!stop)return 70;
    SetEvent(ready);HANDLE waits[]={parent,stop};WaitForMultipleObjects(2,waits,FALSE,125000);
    bool restored=false;
    for(int i=0;i<30&&!restored;++i){restored=SwitchDesktop(original)!=FALSE;if(!restored)Sleep(1000);}
    CloseHandle(parent);CloseHandle(ready);CloseHandle(stop);CloseDesktop(original);
    printf("Independent return watchdog: restored=%d\n",restored);return restored?0:71;
}
static HDESK previewDesktop=nullptr,originalDesktop=nullptr;
static HANDLE previewJob=nullptr,previewChild=nullptr,previewReady=nullptr,watchReady=nullptr,watchStop=nullptr,watchProcess=nullptr;
static HWND supervisorStatus=nullptr,enterButton=nullptr,vlcButton=nullptr,multiButton=nullptr;
static bool vlcAvailable=false;
static ULONGLONG previewStarted=0;
static bool entered=false,smokeMode=false;
static int previewResult=0;
static HWND savedShell=nullptr,savedTray=nullptr;
static RECT savedWorkArea={};
static bool endPreview() {
    // Restore first; do not destroy a desktop still receiving user input.
    if(entered&&!SwitchDesktop(originalDesktop)) {SetWindowTextW(supervisorStatus,L"Waiting to return to your desktop...");return false;}
    entered=false;
    if(watchStop)SetEvent(watchStop);
    if(watchProcess)WaitForSingleObject(watchProcess,2000);
    if(previewJob) {TerminateJobObject(previewJob,0);CloseHandle(previewJob);previewJob=nullptr;}
    HANDLE* handles[]={&previewChild,&previewReady,&watchReady,&watchStop,&watchProcess};
    for(auto h:handles)if(*h){CloseHandle(*h);*h=nullptr;}
    if(previewDesktop){CloseDesktop(previewDesktop);previewDesktop=nullptr;}
    if(originalDesktop){CloseDesktop(originalDesktop);originalDesktop=nullptr;}
    RECT area={};SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    bool unchanged=savedShell==GetShellWindow()&&savedTray==FindWindowW(L"Shell_TrayWnd",nullptr)&&EqualRect(&area,&savedWorkArea);
    printf("Preview ended: original shell/tray/work-area unchanged=%d\n",unchanged);
    if(!unchanged)previewResult=72;
    EnableWindow(enterButton,TRUE);
    EnableWindow(vlcButton,vlcAvailable);EnableWindow(multiButton,vlcAvailable);
    SetWindowTextW(supervisorStatus,previewResult?L"Test ended with an error. See preview.log in the tray test folder.":L"Returned. Your original desktop and notification routing are unchanged.");
    return true;
}
static bool beginPreview() {
    previewResult=0;entered=false;
    savedShell=GetShellWindow();savedTray=FindWindowW(L"Shell_TrayWnd",nullptr);SystemParametersInfoW(SPI_GETWORKAREA,0,&savedWorkArea,0);
    originalDesktop=OpenInputDesktop(0,FALSE,DESKTOP_SWITCHDESKTOP|DESKTOP_READOBJECTS);
    wchar_t originalName[256]={};DWORD needed=0;
    if(!originalDesktop||!GetUserObjectInformationW(originalDesktop,UOI_NAME,originalName,sizeof(originalName),&needed))return false;
    // Never enter a fixture from a non-input desktop (including a background sandbox).
    if(!smokeMode&&desktopName()!=originalName)return false;
    std::wstring prefix=L"LiteStepTrayPreview-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    previewDesktop=CreateDesktopW(prefix.c_str(),nullptr,nullptr,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE|DESKTOP_SWITCHDESKTOP,nullptr);
    previewJob=CreateJobObjectW(nullptr,nullptr);JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!previewDesktop||!previewJob||!SetInformationJobObject(previewJob,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))return false;
    std::wstring readyName=L"Local\\"+prefix+L"-ready",watchName=L"Local\\"+prefix+L"-watch",stopName=L"Local\\"+prefix+L"-stop";
    previewReady=CreateEventW(nullptr,TRUE,FALSE,readyName.c_str());watchReady=CreateEventW(nullptr,TRUE,FALSE,watchName.c_str());watchStop=CreateEventW(nullptr,TRUE,FALSE,stopName.c_str());
    if(!previewReady||!watchReady||!watchStop)return false;
    std::wstring exe=L"\""+rootDirectory+L"tray-service-integration.exe\"";
    auto child=launch(exe+(smokeMode?L" --preview-host-smoke ":L" --preview-host ")+readyName+(thirdPartyVlc?L" --vlc":L"")+(compatibilityTray?L" --compat":L"")+(multiTest?L" --multi":L""),prefix,CREATE_SUSPENDED);
    if(!child.hProcess)return false;
    previewChild=child.hProcess;
    if(!AssignProcessToJobObject(previewJob,previewChild)){TerminateProcess(previewChild,73);CloseHandle(child.hThread);return false;}
    ResumeThread(child.hThread);CloseHandle(child.hThread);
    if(!smokeMode) {
        auto guard=launch(exe+L" --return-watchdog "+std::to_wstring(GetCurrentProcessId())+L" \""+originalName+L"\" "+watchName+L" "+stopName,originalName,CREATE_NO_WINDOW);
        if(!guard.hProcess)return false;watchProcess=guard.hProcess;CloseHandle(guard.hThread);
    }
    previewStarted=GetTickCount64();EnableWindow(enterButton,FALSE);EnableWindow(vlcButton,FALSE);EnableWindow(multiButton,FALSE);SetWindowTextW(supervisorStatus,L"Starting the isolated tray and test application...");return true;
}
static LRESULT CALLBACK supervisorProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_COMMAND&&(LOWORD(w)==301||LOWORD(w)==302||LOWORD(w)==303)) {if(previewJob)return 0;thirdPartyVlc=LOWORD(w)==302;multiTest=LOWORD(w)==303;compatibilityTray=multiTest;if((thirdPartyVlc||multiTest)&&!vlcAvailable)return 0;if(!beginPreview()){previewResult=73;endPreview();}return 0;}
    if(message==WM_TIMER&&previewChild) {
        ULONGLONG elapsed=GetTickCount64()-previewStarted;
        bool finished=WaitForSingleObject(previewChild,0)==WAIT_OBJECT_0;
        bool guardFailed=watchProcess&&WaitForSingleObject(watchProcess,0)==WAIT_OBJECT_0;
        if(finished||guardFailed||elapsed>120000||(!entered&&elapsed>((thirdPartyVlc||multiTest)&&smokeMode?60000:10000))) {
            if(finished){DWORD code=99;GetExitCodeProcess(previewChild,&code);previewResult=static_cast<int>(code);}
            else if(!entered||guardFailed)previewResult=74;
            if(endPreview()&&smokeMode)PostQuitMessage(previewResult);return 0;
        }
        if(!entered&&!smokeMode&&WaitForSingleObject(previewReady,0)==WAIT_OBJECT_0&&WaitForSingleObject(watchReady,0)==WAIT_OBJECT_0) {
            if(!SwitchDesktop(previewDesktop)){previewResult=75;endPreview();}
            else {entered=true;printf("Entered isolated desktop; return deadline 120 seconds\n");}
        }
        return 0;
    }
    if(message==WM_CLOSE) {if(!previewJob||endPreview()){DestroyWindow(window);PostQuitMessage(0);}return 0;}
    return DefWindowProcW(window,message,w,l);
}
static int previewMain(bool smoke) {
    smokeMode=smoke;wchar_t exe[MAX_PATH];GetModuleFileNameW(nullptr,exe,MAX_PATH);rootDirectory=exe;rootDirectory.resize(rootDirectory.find_last_of(L"\\")+1);
    HANDLE singleton=smoke?nullptr:CreateMutexW(nullptr,FALSE,L"Local\\LiteStepSeparateTrayPreviewController");
    if(!smoke&&(!singleton||GetLastError()==ERROR_ALREADY_EXISTS)) {HWND existing=FindWindowW(L"LiteStepTrayPreviewController",nullptr);if(existing){ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);}if(singleton)CloseHandle(singleton);return 0;}
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=supervisorProc;wc.lpszClassName=L"LiteStepTrayPreviewController";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    if(!RegisterClassW(&wc))return 76;
    HWND window=CreateWindowW(wc.lpszClassName,L"LiteStep - separate tray test",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,640,315,nullptr,nullptr,wc.hInstance,nullptr);
    if(!window)return 77;
    control(window,L"STATIC",L"Test the native notification tray on a separate desktop.\r\nYour current applications stay on your normal desktop.\r\nUse Return to my desktop, or wait two minutes to return automatically.",0,20,18,590,70);
    enterButton=control(window,L"BUTTON",L"Enter tray test desktop",301,20,105,270,36);
    vlcButton=control(window,L"BUTTON",L"Test VLC tray",302,310,105,270,36);
    multiButton=control(window,L"BUTTON",L"Test multiple tray apps",303,20,153,560,36);
    vlcAvailable=GetFileAttributesW((rootDirectory+L"third-party\\VLC\\vlc.exe").c_str())!=INVALID_FILE_ATTRIBUTES && GetFileAttributesW((rootDirectory+L"third-party\\VLC\\portable").c_str())!=INVALID_FILE_ATTRIBUTES && GetFileAttributesW((rootDirectory+L"nTray-compat.dll").c_str())!=INVALID_FILE_ATTRIBUTES;
    EnableWindow(vlcButton,vlcAvailable);EnableWindow(multiButton,vlcAvailable);
    supervisorStatus=control(window,L"STATIC",L"Ready. Explorer continues handling your current application's icons.",0,20,210,590,44);
    SetTimer(window,1,100,nullptr);
    if(smoke){if(!beginPreview()){previewResult=73;endPreview();DestroyWindow(window);return previewResult;}}
    else {ShowWindow(window,SW_SHOWNORMAL);ShowWindow(window,SW_SHOW);UpdateWindow(window);SetForegroundWindow(window);}
    MSG msg={};while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    if(previewJob)endPreview();if(singleton)CloseHandle(singleton);return previewResult;
}
