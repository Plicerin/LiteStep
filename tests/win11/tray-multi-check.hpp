// Two independent Shell_NotifyIcon clients, plus the locally prepared VLC copy.
// All processes inherit the private desktop's kill-on-close job.
static const int multiIconCount=6;
static NOTIFYICONDATAW multiIcons[multiIconCount]={};
static int multiLeft[multiIconCount]={},multiRight[multiIconCount]={};
static bool multiReady=false;
static HWND multiLabel=nullptr;
static GUID multiGuid(int client) {
    return {0x79c24010+static_cast<unsigned long>(client),0x7534,0x4217,{0xaf,0x81,0x91,0xd2,0xf6,0xa7,0x63,0x02}};
}
static LRESULT CALLBACK multiClientProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_APP+70)return multiReady;
    if(m>=WM_APP+80&&m<WM_APP+80+multiIconCount) {
        int i=m-WM_APP-80;return MAKELONG(multiLeft[i],multiRight[i]);
    }
    if(m>=WM_APP+100&&m<WM_APP+100+multiIconCount) {
        int i=m-WM_APP-100;UINT event=i%3==2?LOWORD(l):static_cast<UINT>(l);
        if(event==(i%3==0?WM_LBUTTONUP:NIN_SELECT))++multiLeft[i];
        if(event==(i%3==0?WM_RBUTTONUP:WM_CONTEXTMENU))++multiRight[i];
        std::wstring label=L"Icon "+std::to_wstring(i+1)+L": left "+std::to_wstring(multiLeft[i])+L", right "+std::to_wstring(multiRight[i]);
        SetWindowTextW(multiLabel,label.c_str());return 0;
    }
    if(m==WM_COMMAND&&LOWORD(w)==401) {
        bool ok=true;
        for(int i=0;i<multiIconCount;++i) {
            auto &n=multiIcons[i];n.uFlags=NIF_ICON|NIF_TIP|(i==multiIconCount-1?NIF_GUID:0);n.hIcon=LoadIconW(nullptr,IDI_ERROR);
            swprintf_s(n.szTip,L"Updated client %lu icon %d",GetCurrentProcessId(),i+1);
            ok=Shell_NotifyIconW(NIM_MODIFY,&n)&&ok;
        }
        SetWindowTextW(multiLabel,L"Icons and tooltips updated.");return ok;
    }
    if(m==WM_CLOSE) {
        for(auto &n:multiIcons)Shell_NotifyIconW(NIM_DELETE,&n);
        DestroyWindow(h);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
static int multiClientMain(int index) {
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=multiClientProc;wc.lpszClassName=L"LiteStepMultiTrayClient";wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);
    std::wstring title=L"Tray client "+std::to_wstring(index);
    HWND h=CreateWindowW(wc.lpszClassName,title.c_str(),WS_OVERLAPPED|WS_CAPTION,80+(index-1)*365,390,350,140,nullptr,nullptr,wc.hInstance,nullptr);
    if(!h)return 90;
    control(h,L"STATIC",L"Six icons: legacy, version 3, and version 4.",0,12,12,320,22);
    multiLabel=control(h,L"STATIC",L"Click an icon to see its callback count.",0,12,44,320,38);
    for(int i=0;i<multiIconCount;++i) {
        auto &n=multiIcons[i];n.cbSize=sizeof(n);n.hWnd=h;n.uID=i+1;n.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE|(i==multiIconCount-1?NIF_GUID:0);if(i==multiIconCount-1)n.guidItem=multiGuid(index);n.uCallbackMessage=WM_APP+100+i;
        n.hIcon=LoadIconW(nullptr,index==1?IDI_INFORMATION:IDI_WARNING);swprintf_s(n.szTip,L"Client %d icon %d",index,i+1);
        if(!Shell_NotifyIconW(NIM_ADD,&n))return 91;
        if(i%3) {n.uVersion=i%3==1?NOTIFYICON_VERSION:NOTIFYICON_VERSION_4;if(!Shell_NotifyIconW(NIM_SETVERSION,&n))return 92;}
    }
    multiReady=true;ShowWindow(h,SW_SHOWNORMAL);
    MSG msg={};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return static_cast<int>(msg.wParam);
}
static PROCESS_INFORMATION multiClients[2]={},multiVlc={};
static HWND multiWindows[2]={};
static HWND multiCoordinator=nullptr;
static std::wstring multiExe;
static bool startMultiClient(int index) {
    multiClients[index]=launch(multiExe+L" --multi-client "+std::to_wstring(index+1),desktopName());
    if(!multiClients[index].hProcess)return false;CloseHandle(multiClients[index].hThread);multiClients[index].hThread=nullptr;
    return awaitVlc([&](){
        std::wstring title=L"Tray client "+std::to_wstring(index+1);HWND h=FindWindowW(L"LiteStepMultiTrayClient",title.c_str());DWORD pid=0;GetWindowThreadProcessId(h,&pid);
        if(pid!=multiClients[index].dwProcessId)return false;
        DWORD_PTR ready=0;if(!SendMessageTimeoutW(h,WM_APP+70,0,0,SMTO_ABORTIFHUNG,1000,&ready)||!ready)return false;multiWindows[index]=h;return true;
    });
}
static bool stopMultiClient(int index) {
    if(!multiClients[index].hProcess)return true;
    PostMessageW(multiWindows[index],WM_CLOSE,0,0);
    if(WaitForSingleObject(multiClients[index].hProcess,5000)!=WAIT_OBJECT_0)return false;
    DWORD code=99;GetExitCodeProcess(multiClients[index].hProcess,&code);CloseHandle(multiClients[index].hProcess);multiClients[index]={};multiWindows[index]=nullptr;return code==0;
}
// Terminate only a process created and retained by this fixture. No NIM_DELETE
// runs in that process; deletion notifications must come from TrayService.
static bool crashMultiClient(HWND fixture,int index,bool awaitCleanup=true) {
    auto &client=multiClients[index];if(!client.hProcess)return false;
    HWND oldWindow=multiWindows[index];
    LRESULT before=SendMessageW(fixture,WM_APP+62,reinterpret_cast<WPARAM>(oldWindow),0);
    DWORD code=STILL_ACTIVE;
    if(WaitForSingleObject(client.hProcess,0)!=WAIT_TIMEOUT||!TerminateProcess(client.hProcess,0xE0000042)||WaitForSingleObject(client.hProcess,5000)!=WAIT_OBJECT_0)return false;
    GetExitCodeProcess(client.hProcess,&code);
    printf("Crash fixture: terminated owned client=%d pid=%lu code=%08lx without NIM_DELETE\n",index+1,client.dwProcessId,code);
    CloseHandle(client.hProcess);client={};multiWindows[index]=nullptr;
    if(code!=0xE0000042)return false;
    if(!awaitCleanup)return true;
    ULONGLONG started=GetTickCount64();
    if(!awaitVlc([&](){return SendMessageW(fixture,WM_APP+62,reinterpret_cast<WPARAM>(oldWindow),0)==before+multiIconCount;},5000)) {
        puts("FAIL Crash: service did not automatically remove all six stale icons");return false;
    }
    for(int i=0;i<multiIconCount;++i) {
        NOTIFYICONIDENTIFIER id={sizeof(id)};id.hWnd=oldWindow;id.uID=i+1;if(i==multiIconCount-1)id.guidItem=multiGuid(index+1);
        RECT r={};HRESULT hr=Shell_NotifyIconGetRect(&id,&r);
        if(SUCCEEDED(hr)&&!IsRectEmpty(&r)){puts("FAIL Crash: module still exposes a stale icon rectangle");return false;}
    }
    if(SendMessageW(fixture,WM_APP+61,0,0)!=260){puts("FAIL Crash: stale icons still occupy tray space");return false;}
    printf("PASS Crash: six stale icons removed automatically in %llu ms, including GUID; tray contracted\n",GetTickCount64()-started);
    if(WaitForSingleObject(multiClients[1-index].hProcess,0)!=WAIT_TIMEOUT||(multiVlc.hProcess&&WaitForSingleObject(multiVlc.hProcess,0)!=WAIT_TIMEOUT))return false;
    return true;
}
static bool verifyMultiIcons(HWND fixture) {
    std::vector<RECT> rectangles;
    for(int c=0;c<2;++c)for(int i=0;i<multiIconCount;++i) {
        NOTIFYICONIDENTIFIER id={sizeof(id)};id.hWnd=multiWindows[c];id.uID=i+1;if(i==multiIconCount-1)id.guidItem=multiGuid(c+1);RECT r={};HRESULT hr=Shell_NotifyIconGetRect(&id,&r);
        printf("Multi bounds: client=%d icon=%d hr=%08lx rect=%ld,%ld,%ld,%ld\n",c+1,i+1,hr,r.left,r.top,r.right,r.bottom);
        if(FAILED(hr)||r.right-r.left!=28||r.bottom-r.top!=28)return false;
        for(const auto &other:rectangles){RECT overlap;if(IntersectRect(&overlap,&r,&other)){puts("FAIL Multi: icon rectangles overlap");return false;}}
        rectangles.push_back(r);
        LRESULT before=SendMessageW(multiWindows[c],WM_APP+80+i,0,0);
        for(int action=1;action<=2;++action) {
            DWORD_PTR ok=0;if(!SendMessageTimeoutW(fixture,WM_APP+60,action,MAKELPARAM(r.left+5,r.top+5),SMTO_ABORTIFHUNG,3000,&ok)||!ok)return false;
        }
        if(!awaitVlc([&](){LRESULT after=SendMessageW(multiWindows[c],WM_APP+80+i,0,0);return LOWORD(after)==LOWORD(before)+1&&HIWORD(after)==HIWORD(before)+1;},2000)) {puts("FAIL Multi: callback went to the wrong icon or was missing");return false;}
    }
    bool expanded=false;for(const auto &r:rectangles)expanded=expanded||r.right>360;
    if(!expanded){puts("FAIL Multi: SizeRight did not extend past the configured tray width");return false;}
    puts("PASS Multi: 12 distinct icon bounds, per-icon left/right callbacks, SizeRight overflow");return true;
}
static int multiRunChecks(HWND fixture) {
    if(!verifyMultiIcons(fixture))return 95;
    for(auto h:multiWindows)if(!SendMessageW(h,WM_COMMAND,401,0))return 96;
    if(!verifyMultiIcons(fixture))return 96;
    puts("PASS Multi: independent icon and tooltip updates");
    DWORD oldPid=multiClients[0].dwProcessId;
    if(!stopMultiClient(0)||!startMultiClient(0)||multiClients[0].dwProcessId==oldPid||!verifyMultiIcons(fixture))return 97;
    puts("PASS Multi: application restart while the other client stays running");
    SendMessageW(fixture,WM_COMMAND,101,0);
    if(!verifyMultiIcons(fixture))return 98;
    puts("PASS Multi: replay preserves icon identity and callback routing");
    if(!crashMultiClient(fixture,0)||!startMultiClient(0)||!verifyMultiIcons(fixture))return 100;
    puts("PASS Crash: restarted client restored HWND and GUID icons; survivors still route callbacks");
    // Re-register before waiting for the periodic cleanup tick.
    if(!crashMultiClient(fixture,0,false)||!startMultiClient(0)||!verifyMultiIcons(fixture))return 101;
    puts("PASS Crash: immediate restart accepts the same GUID without stale duplicates");
    if(multiVlc.hProcess) {int result=checkVlc(multiVlc.dwProcessId);if(result)return result;}
    if(!stopMultiClient(0)||!stopMultiClient(1))return 99;
    if(!awaitVlc([&](){return SendMessageW(fixture,WM_APP+61,0,0)==260;})) {puts("FAIL Multi: tray did not contract after icon removal");return 99;}
    puts("PASS Multi: overflow contracts to configured width after removal");
    puts("PASS Multi: clean client shutdown");return 0;
}
static LRESULT CALLBACK multiCoordinatorProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_COMMAND) {
        if(LOWORD(w)==501)for(auto client:multiWindows)if(client)SendMessageW(client,WM_COMMAND,401,0);
        if(LOWORD(w)==502) {bool ok=stopMultiClient(0)&&startMultiClient(0);SetDlgItemTextW(h,504,ok?L"Client 1 restarted; client 2 and VLC stayed running.":L"Restart failed. Return and see the test log.");}
        if(LOWORD(w)==505) {
            SetDlgItemTextW(h,504,L"Stopping test client 1 abruptly; waiting for stale icons to disappear...");
            bool ok=crashMultiClient(FindWindowW(L"LiteStepOriginalModuleTest",nullptr),0);
            SetDlgItemTextW(h,504,ok?L"Six stale icons removed. Click Restart client 1 to restore them.":L"Crash cleanup failed, or client 1 is already stopped. See the test log.");
        }
        if(LOWORD(w)==503)PostMessageW(FindWindowW(L"LiteStepOriginalModuleTest",nullptr),WM_CLOSE,0,0);
        return 0;
    }
    if(m==WM_CLOSE){PostMessageW(FindWindowW(L"LiteStepOriginalModuleTest",nullptr),WM_CLOSE,0,0);return 0;}
    return DefWindowProcW(h,m,w,l);
}
static int multiMain(bool smoke) {
    wchar_t path[MAX_PATH];GetModuleFileNameW(nullptr,path,MAX_PATH);rootDirectory=path;rootDirectory.resize(rootDirectory.find_last_of(L"\\")+1);multiExe=L"\""+std::wstring(path)+L"\"";
    HWND fixture=FindWindowW(L"LiteStepOriginalModuleTest",nullptr);DWORD receiverPid=0,hostPid=0;GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&receiverPid);GetWindowThreadProcessId(fixture,&hostPid);
    if(!hostPid||receiverPid!=hostPid)return 93;
    if(!startMultiClient(0)||!startMultiClient(1))return 94;
    std::wstring vlc=rootDirectory+L"third-party\\VLC\\";
    if(GetFileAttributesW((vlc+L"portable").c_str())!=INVALID_FILE_ATTRIBUTES) {
        multiVlc=launch(L"\""+vlc+L"vlc.exe\" --ignore-config --no-one-instance --no-one-instance-when-started-from-file --intf=qt --qt-system-tray --qt-start-minimized --no-qt-privacy-ask --no-qt-updates-notif --no-media-library --no-qt-recentplay --no-qt-autoload-extensions",desktopName());
        if(!multiVlc.hProcess)return 94;CloseHandle(multiVlc.hThread);
        printf("Owned multi VLC: pid=%lu\n",multiVlc.dwProcessId);
        if(!awaitVlc([&](){return SendMessageW(fixture,WM_APP+52,multiVlc.dwProcessId,0)!=0;},40000))return 94;
        puts("Multi: VLC and two independent notification clients are running together");
    } else puts("Multi: no portable VLC; running the two-client regression only");
    if(smoke) {int result=multiRunChecks(fixture);if(multiVlc.hProcess)CloseHandle(multiVlc.hProcess);printf("Multi suite result=%d\n",result);return result;}
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=multiCoordinatorProc;wc.lpszClassName=L"LiteStepMultiTrayControls";wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);
    multiCoordinator=CreateWindowW(wc.lpszClassName,L"Multiple tray applications",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,80,550,740,210,nullptr,nullptr,wc.hInstance,nullptr);
    control(multiCoordinator,L"STATIC",L"Two test clients (12 icons) plus VLC. Hover or click any icon above.",504,12,12,700,36);
    control(multiCoordinator,L"BUTTON",L"Update icons / tooltips",501,12,60,340,36);
    control(multiCoordinator,L"BUTTON",L"Restart client 1",502,365,60,340,36);
    control(multiCoordinator,L"BUTTON",L"Return to my desktop",503,365,108,340,36);
    control(multiCoordinator,L"BUTTON",L"Crash client 1",505,12,108,340,36);
    ShowWindow(multiCoordinator,SW_SHOWNORMAL);
    MSG msg={};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return 0;
}
