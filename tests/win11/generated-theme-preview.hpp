// Generated component mode uses the existing pinned module host and observer lifecycle.
// It does not load nDesk, change Explorer, or substitute a hardcoded theme layout.
#pragma once
static std::wstring generatedMenu,generatedStop;
static HMODULE generatedApi=nullptr;
static bool generatedPrivate=false;
static int generatedResult=0;
static void generatedOpen(int x,int y){
    if(generatedMenu.empty())return;
    wchar_t position[64];swprintf_s(position,L"%d %d",x,y);
    SetForegroundWindow(host);if(!parseBang(host,generatedMenu.c_str(),position))generatedResult=121;
}
static void generatedStopAll(){
    if(generatedPrivate){PostMessageW(host,WM_CLOSE,0,0);return;}
    auto execute=reinterpret_cast<HINSTANCE(__cdecl*)(HWND,LPCWSTR,int)>(GetProcAddress(generatedApi,"LSExecuteW"));
    if(!execute||INT_PTR(execute(host,generatedStop.c_str(),SW_HIDE))<=32)
        MessageBoxW(host,L"Use Stop in the LiteStep launcher to close this preview.",L"LiteStep",MB_OK);
}
static LRESULT CALLBACK generatedProc(HWND window,UINT message,WPARAM w,LPARAM l){
    switch(message){
    case LM_REGISTERMESSAGE:registerModuleMessages(reinterpret_cast<HWND>(w),reinterpret_cast<const UINT*>(l));return 0;
    case LM_UNREGISTERMESSAGE:unregisterModuleMessages(reinterpret_cast<HWND>(w));return 0;
    case LM_SYSTRAYREADY:return reinterpret_cast<LRESULT>(trayNotifyWindow);
    case LM_SYSTRAYW:case LM_SYSTRAYA:case LM_SYSTRAYINFOEVENT:return trayDispatch(message,w,l);
    case previewTrayCallback:if(l==WM_LBUTTONUP||l==WM_RBUTTONUP)++trayClicks;return 0;
    case desktopClickMessage:if(observerShellPresent())generatedOpen(int(w),int(l));return 0;
    case WM_COMMAND:
        if(LOWORD(w)==100){RECT r;GetWindowRect(window,&r);generatedOpen(r.left+20,r.bottom+5);}
        if(LOWORD(w)==101)generatedStopAll();return 0;
    case WM_SYSCOMMAND:if((w&0xfff0)==SC_CLOSE){generatedStopAll();return 0;}break;
    case WM_CONTEXTMENU:if(l!=-1)generatedOpen(GET_X_LPARAM(l),GET_Y_LPARAM(l));return 0;
    case WM_TIMER:
        if(w==11){syncAudioMedia();return 0;}
        if(w==1&&!generatedPrivate&&!observerShellPresent()){generatedResult=122;PostMessageW(window,WM_CLOSE,0,0);}return 0;
    case WM_CLOSE:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(window,message,w,l);
}
static int runGeneratedPreview(const wchar_t* config,bool privateTest){
    generatedPrivate=privateTest;setvbuf(stdout,nullptr,_IONBF,0);
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t executable[MAX_PATH];GetModuleFileNameW(nullptr,executable,MAX_PATH);
    directory=executable;directory.resize(directory.find_last_of(L"\\")+1);
    if(privateTest?!isolatedDesktop():!beginObserver())return 123;
    if(FindWindowW(L"LSnCore",nullptr))return 124;
    if(FAILED(OleInitialize(nullptr)))return 125;
    auto api=LoadLibraryExW((directory+L"lsapi.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!api)return 126;generatedApi=api;
    if(!symbol<BOOL(__cdecl*)(LPCWSTR,LPCWSTR)>(api,"LSAPIInitialize")(directory.c_str(),config))return 127;
    auto integer=symbol<int(__cdecl*)(LPCWSTR,int)>(api,"GetRCIntW");
    auto boolean=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW");
    auto read=[&](const std::wstring& key){wchar_t text[4096]={};symbol<BOOL(__cdecl*)(LPCWSTR,LPWSTR,LPCWSTR,int)>(api,"GetRCStringW")(key.c_str(),text,L"",4096);return std::wstring(text);};
    if(integer(L"GeneratedPreviewSchema",0)!=1)return 128;
    generatedMenu=read(L"GeneratedMenu");
    wchar_t stop[4096]={};symbol<BOOL(__cdecl*)(LPCWSTR,LPWSTR,UINT,LPCWSTR)>(api,"GetRCLineW")(L"GeneratedStopCommand",stop,4096,L"");generatedStop=stop;
    if(generatedStop.find(L" -Action ReturnToExplorer")==std::wstring::npos)return 141;
    if(!generatedMenu.empty()&&(generatedMenu.size()<=10||generatedMenu.find(L"!ThemeMenu")!=0||generatedMenu.find_first_not_of(L"0123456789",10)!=std::wstring::npos))return 129;
    bool labels=boolean(L"GeneratedLabels",FALSE)!=FALSE,clock=boolean(L"GeneratedClock",FALSE)!=FALSE;
    trayEnabled=boolean(L"GeneratedTray",FALSE)!=FALSE;
    std::vector<std::pair<const wchar_t*,const char*>> names={{L"nCore-0.7.dll","BD212E20A3E944C1562BB75CA8F570350AB10D89EAA083B383EA7C4881E2EA78"}};
    if(!generatedMenu.empty())names.push_back({L"nPopup-compat.dll",PREVIEW_NPOPUP_COMPAT_SHA256});
    if(labels)names.push_back({L"nLabel-0.7.dll","C29CC39E4708848459DD35ACBC3EE6EFCB1AB94D3F5CAF02BA61929A2FAA0C72"});
    if(clock)names.push_back({L"nClock-0.7.dll","2522BD46179DCDE8D84A80C4AC13D7339A33164D6411B3270DDA8603D3D65B4A"});
    if(trayEnabled)names.push_back({L"nTray-compat.dll",PREVIEW_NTRAY_COMPAT_SHA256});
    for(auto name:names)if(!*name.second||!pinnedModule(directory+name.first,name.second))return 130;
    WNDCLASSW wc={};wc.lpfnWndProc=generatedProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepOriginalPopupTest";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    if(!RegisterClassW(&wc))return 131;
    host=CreateWindowW(wc.lpszClassName,L"LiteStep - generated component preview",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,80,180,610,190,nullptr,nullptr,wc.hInstance,nullptr);
    if(!host)return 132;
    status=CreateWindowW(L"STATIC",L"Partial theme preview. Explorer keeps the desktop and real tray icons.\nCtrl + right-click the desktop opens the selected menu.\nA sample tray icon is shown when the theme contains a supported tray.",WS_CHILD|WS_VISIBLE,16,12,570,70,host,nullptr,wc.hInstance,nullptr);
    CreateWindowW(L"BUTTON",L"Open menu",WS_CHILD|WS_VISIBLE|(generatedMenu.empty()?WS_DISABLED:0),16,95,165,32,host,reinterpret_cast<HMENU>(100),wc.hInstance,nullptr);
    CreateWindowW(L"BUTTON",L"Stop preview",WS_CHILD|WS_VISIBLE,200,95,165,32,host,reinterpret_cast<HMENU>(101),wc.hInstance,nullptr);
    trayNotifyWindow=CreateWindowW(L"STATIC",L"Generated preview notifications",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
    symbol<void(__cdecl*)(HWND)>(api,"LSAPISetLitestepWindow")(host);
    parseBang=symbol<ParseBang>(api,"ParseBangCommandW");
    audioMediaEnabled=boolean(L"GeneratedAudioMedia",FALSE)!=FALSE;
    if(audioMediaEnabled&&!symbol<AddBang>(api,"AddBangCommandW")(L"!DesktopAudioMedia",audioMediaCommand))return 142;
    std::vector<HMODULE> modules;
    for(auto name:names){
        auto m=LoadLibraryExW((directory+name.first).c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!m||symbol<int(__cdecl*)(HWND,HINSTANCE,LPCWSTR)>(m,"initModuleW")(nullptr,m,directory.c_str())){generatedResult=133;break;}
        modules.push_back(m);printf("Generated module loaded: %ls\n",name.first);
    }
    auto pump=[](){auto end=GetTickCount64()+250;MSG msg;do{while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}Sleep(5);}while(GetTickCount64()<end);};
    pump();
    int frames=integer(L"GeneratedFrames",0);
    std::vector<HWND> frameWindows;
    EnumThreadWindows(GetCurrentThreadId(),[](HWND h,LPARAM p)->BOOL{if(sameClass(h,L"LSnLabelDrawable"))reinterpret_cast<std::vector<HWND>*>(p)->push_back(h);return TRUE;},reinterpret_cast<LPARAM>(&frameWindows));
    if(frameWindows.size()!=size_t(frames))generatedResult=134;
    for(int i=1;!generatedResult&&i<=frames;++i){
        auto p=read(L"GeneratedFrame"+std::to_wstring(i));bool matched=false;
        for(auto window:frameWindows){RECT r;GetWindowRect(window,&r);if(r.left==integer((p+L"X").c_str(),-999)&&r.top==integer((p+L"Y").c_str(),-999)&&r.right-r.left==integer((p+L"Width").c_str(),0)&&r.bottom-r.top==integer((p+L"Height").c_str(),0))matched=true;}
        if(!matched)generatedResult=135;
    }
    if(!generatedResult&&trayEnabled){
        trayOverflowCheck=privateTest;addPreviewTrayIcon(host);pump();
        SYSTRAYINFOEVENT q={};q.cbSize=sizeof(q);q.dwEvent=TRAYEVENT_GETICONSIZE;q.hWnd=host;q.uID=1;LRESULT size=0;
        int expected=integer(L"SampleTrayIconSize",0);
        if(!trayDispatch(LM_SYSTRAYINFOEVENT,reinterpret_cast<WPARAM>(&q),reinterpret_cast<LPARAM>(&size))||LOWORD(size)!=expected||HIWORD(size)!=expected)generatedResult=136;
    }
    if(!generatedResult&&!privateTest&&!generatedMenu.empty()&&!startDesktopMouse(host))generatedResult=137;
    if(!generatedResult){
        if(audioMediaEnabled){audioMedia.start();SetTimer(host,11,250,nullptr);SetPropW(host,L"LiteStep.AudioMediaReady",reinterpret_cast<HANDLE>(1));}
        SetPropW(host,L"LiteStepGeneratedPreview",reinterpret_cast<HANDLE>(1));
        if(boolean(L"GeneratedTaskbar",FALSE))SetPropW(host,L"LiteStepGeneratedTaskbar",reinterpret_cast<HANDLE>(1));
        SetPropW(host,L"LiteStepPreviewReady",reinterpret_cast<HANDLE>(1));
        printf("Generated preview ready: frames=%d, menu=%ls, tray=%d, audio-media=%d\n",frames,generatedMenu.c_str(),trayEnabled,audioMediaEnabled);
        if(privateTest){
            generatedOpen(200,250);pump();
            if(!generatedMenu.empty()&&popups().empty())generatedResult=138;
            for(auto popup:popups())SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
            pump();puts("PASS combined generated configuration, module set, frame geometry, selected menu and sample tray service");
        }else{
            ShowWindow(host,SW_SHOWNORMAL);ShowWindow(host,SW_SHOW);SetTimer(host,1,1000,nullptr);
            MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
    }
    KillTimer(host,11);audioMedia.stop();audioMediaEnabled=false;
    stopDesktopMouse();if(trayEnabled)removePreviewTrayIcon();
    for(auto it=modules.rbegin();it!=modules.rend();++it)symbol<void(__cdecl*)(HINSTANCE)>(*it,"quitModule")(*it);
    symbol<void(__cdecl*)(HWND)>(api,"LSAPISetLitestepWindow")(nullptr);DestroyWindow(trayNotifyWindow);DestroyWindow(host);
    OleUninitialize();if(!privateTest&&!observerUnchanged()&&!generatedResult)generatedResult=139;
    printf("Generated preview completed: %d\n",generatedResult);return generatedResult;
}
