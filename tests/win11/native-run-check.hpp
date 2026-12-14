#pragma once
static bool nativeRunCheck=false;
static int nativeRunPhase=0;
static HWND nativeRunFirst=nullptr;
static bool nativeRunRegistered=false;
static int nativeRunLastId=0;
static unsigned nativeHotkeyRegistrations=0;
static BOOL WINAPI recordRunHotkey(HWND,int id,UINT modifiers,UINT key){
    bool known=modifiers==(MOD_WIN|MOD_NOREPEAT)&&(key=='R'||(nativeShellCheck&&(key=='E'||key=='I')));
    known=known||(nativeShellCheck&&key=='S'&&modifiers==(MOD_WIN|MOD_SHIFT|MOD_NOREPEAT));
    known=known||(nativeShellCheck&&key==VK_F1&&modifiers==(MOD_ALT|MOD_NOREPEAT));
    if(known){++nativeHotkeyRegistrations;if(key=='R')nativeRunLastId=id;}
    nativeRunRegistered=nativeRunRegistered||(known&&key=='R');return known;
}
static BOOL WINAPI releaseRunHotkey(HWND,int){return TRUE;}
static bool guardRunTestHotkeys(HMODULE module){
    // Only on the private non-input test desktop. Exercise nKey's mapping without
    // taking the live desktop's Win+R registration. The DLL on disk is untouched.
    if(!isolatedDesktop())return false;
    auto base=reinterpret_cast<BYTE*>(module);auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    auto imports=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    int found=0;
    for(auto item=imports;item->Name;++item){if(!item->OriginalFirstThunk)continue;
        auto names=reinterpret_cast<IMAGE_THUNK_DATA*>(base+item->OriginalFirstThunk);auto slots=reinterpret_cast<IMAGE_THUNK_DATA*>(base+item->FirstThunk);
        for(;names->u1.AddressOfData;++names,++slots){if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
            auto name=reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+names->u1.AddressOfData)->Name);ULONG_PTR replacement=0;
            if(!strcmp(name,"RegisterHotKey"))replacement=reinterpret_cast<ULONG_PTR>(recordRunHotkey);
            if(!strcmp(name,"UnregisterHotKey"))replacement=reinterpret_cast<ULONG_PTR>(releaseRunHotkey);
            if(!replacement)continue;DWORD old=0,ignored=0;if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),PAGE_READWRITE,&old))return false;
            slots->u1.Function=replacement;if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),old,&ignored))return false;++found;
        }
    }
    return found==2;
}
static void nativeRunTick(){
    auto valid=[](){HWND w=nativeRun.handle();DWORD pid=0;GetWindowThreadProcessId(w,&pid);return w&&IsWindowVisible(w)&&!IsIconic(w)&&pid==GetCurrentProcessId()&&!GetWindow(w,GW_OWNER);};
    switch(nativeRunPhase++){
    case 0:
        if(!keyboardWindow||!nativeRunRegistered){fail("Run hotkey module/mapping missing");return;}
        SendMessageW(keyboardWindow,WM_HOTKEY,0,MAKELPARAM(MOD_WIN|MOD_NOREPEAT,'R'));break;
    case 1:
        if(!valid()){fail("nKey Win+R did not open native Run");return;}
        nativeRunFirst=nativeRun.handle();SetDlgItemTextW(nativeRunFirst,101,L"preserved input");
        ShowWindow(host,SW_MINIMIZE);break;
    case 2:
        if(!valid()){fail("minimized host hid or minimized Run");return;}
        ShowWindow(nativeRunFirst,SW_MINIMIZE);
        SendMessageW(keyboardWindow,WM_HOTKEY,0,MAKELPARAM(MOD_WIN|MOD_NOREPEAT,'R'));break;
    case 3:{
        wchar_t text[64]={};GetDlgItemTextW(nativeRun.handle(),101,text,64);
        if(!valid()||nativeRun.handle()!=nativeRunFirst||wcscmp(text,L"preserved input")){fail("repeat Win+R lost the dialog or its input");return;}
        nativeRun.close();ShowWindow(host,SW_RESTORE);openPopup();break;
    }
    case 4:
        if(popups().empty()){fail("Run menu missing");return;}
        rootPopup=popups()[0];SendMessageW(rootPopup,WM_KEYDOWN,VK_HOME,0);SendMessageW(rootPopup,WM_KEYDOWN,VK_RETURN,0);break;
    case 5:
        if(!valid()||!popups().empty()){fail("menu Run failed to stay open after menu dismissal");return;}
        puts("PASS: original nKey Win+R and menu route directly to native in-process Run; repeat restores same dialog; host minimize does not hide it.");
        nativeRun.close();if(!nativeShellCheck){passed=true;PostMessageW(host,WM_CLOSE,0,0);}break;
    case 6:
        SendMessageW(keyboardWindow,WM_HOTKEY,1,MAKELPARAM(MOD_WIN|MOD_NOREPEAT,'E'));
        SendMessageW(keyboardWindow,WM_HOTKEY,2,MAKELPARAM(MOD_WIN|MOD_NOREPEAT,'I'));
        SendMessageW(keyboardWindow,WM_HOTKEY,3,MAKELPARAM(MOD_WIN|MOD_SHIFT|MOD_NOREPEAT,'S'));
        SendMessageW(keyboardWindow,WM_HOTKEY,4,MAKELPARAM(MOD_ALT|MOD_NOREPEAT,VK_F1));
        if(labelMenuCount!=1||popups().empty()){fail("Alt+F1 Applications route failed");return;}
        for(HWND menu:popups())SendMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);
        parseBang(host,L"!DesktopNotifications",L"");parseBang(host,L"!DesktopNotificationSettings",L"");
        parseBang(host,L"!DesktopSettings",L"");break;
    case 7:{
        if(nativeShellActionCount[4]!=1||nativeShellActionCount[5]!=1){fail("Notification commands did not reach native dispatch");return;}
        {ShellUI::Theme theme;notificationButton.configure(theme,32,requestNotificationButton);
         if(!notificationButton.sync(clockWindow,true)){fail("Notification button creation failed");return;}
         HWND bell=notificationButton.handle();RECT clock={},button={};GetWindowRect(clockWindow,&clock);GetWindowRect(bell,&button);
         if(button.right!=clock.left||button.right-button.left!=32||button.top!=clock.top||button.bottom!=clock.bottom){fail("Notification button overlaps clock or leaves a gap");return;}
         ShowWindow(bell,SW_SHOWNOACTIVATE);UpdateWindow(bell);
         SendMessageW(bell,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(16,10));SendMessageW(bell,WM_LBUTTONUP,0,MAKELPARAM(16,10));
         SendMessageW(bell,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(bell),MAKELPARAM(-1,-1));
         notificationButton.sync(clockWindow,false);if(IsWindowVisible(bell)){fail("Notification button did not hide with its taskbar");return;}}
        if(nativeShellActionCount[1]!=1||nativeShellActionCount[2]!=1||nativeCaptureRequests!=1||!IsWindowVisible(desktopSettings.handle())){fail("Native E/I/capture/settings routing failed");return;}
        auto count=reinterpret_cast<UINT_PTR>(GetPropW(trayDrawable,L"LiteStep.TrayIconCount"));if(count!=21){fail("Overflow fixture did not create 21 icons");return;}
        auto text=DesktopSettings::read(directory+L"step.rc");text=DesktopSettings::set(text,L"PreviewClockColor",L"#FF123456");text=DesktopSettings::set(text,L"PreviewLabelColor",L"#FF123456");text=DesktopSettings::set(text,L"SampleTrayColor",L"#FF123456");
        if(!DesktopSettings::write(directory+L"step.rc",text)||!refreshNativeAppearance()){fail("Appearance refresh failed");return;}
        if(!IsWindowVisible(desktopSettings.handle())||reinterpret_cast<UINT_PTR>(GetPropW(trayDrawable,L"LiteStep.TrayIconCount"))!=21){fail("Refresh lost tray icons or settings dialog");return;}
        HWND auxiliary=FindWindowW(L"LSnTrayDrawable",L"SampleTrayTooltip");if(!auxiliary){fail("Tray tooltip regression fixture missing");return;}
        SetWindowPos(auxiliary,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        if(findOwnedTraySurface()!=trayDrawable||!GetPropW(trayDrawable,L"LiteStep.TraySurface")){fail("Tray rediscovery selected an auxiliary window");return;}
        SetDlgItemTextW(desktopSettings.handle(),303,(directory+L"icon-shortcuts").c_str());SendDlgItemMessageW(desktopSettings.handle(),310,CB_SETCURSEL,2,0);SendMessageW(desktopSettings.handle(),WM_COMMAND,IDOK,0);break;
    }
    case 8:{
        if(nativeShellActionCount[4]!=2||nativeShellActionCount[5]!=2){fail("Notification button click or settings click lost");return;}
        auto text=DesktopSettings::read(directory+L"step.rc");if(DesktopSettings::value(text,L"DesktopClockFormat")!=L"2"||reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.AppearanceGeneration"))<2){fail("Native settings did not persist and refresh");return;}
        SYSTRAYINFOEVENT request={};request.cbSize=sizeof(request);request.dwEvent=TRAYEVENT_GETICONPOS;request.hWnd=host;request.uID=1;LRESULT position=0;auto result=trayDispatch(LM_SYSTRAYINFOEVENT,reinterpret_cast<WPARAM>(&request),reinterpret_cast<LPARAM>(&position));
        if(!result||!position){fail("Tray identity/position missing after refresh");return;}
        POINT p={GET_X_LPARAM(position)+14,GET_Y_LPARAM(position)+14};ScreenToClient(trayDrawable,&p);SendMessageW(trayDrawable,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(p.x,p.y));SendMessageW(trayDrawable,WM_LBUTTONUP,0,MAKELPARAM(p.x,p.y));break;
    }
    case 9:
        if(!trayClicks){fail("Notification callback lost after refresh");return;}
        {DesktopSettings::Draft d=DesktopSettings::load(DesktopSettings::read(directory+L"step.rc"));d.visibility=2;std::wstring error;if(!saveNativeDesktopSettings(d,error)){fail("Hide icons apply failed");return;}
        HWND icons=FindWindowW(L"LSnIconDrawable",nullptr);if(!icons||IsWindowVisible(icons)||!IsWindowVisible(deskWindow)){fail("Icon visibility affected wallpaper or did not apply");return;}}
        break;
    case 10:
        {DesktopSettings::Draft d=DesktopSettings::load(DesktopSettings::read(directory+L"step.rc"));d.visibility=1;std::wstring error;if(!saveNativeDesktopSettings(d,error)||!IsWindowVisible(FindWindowW(L"LSnIconDrawable",nullptr))){fail("Show icons apply failed");return;}}
        puts("PASS: native E/I dispatch (activation stub), settings Apply, visual module refresh, open-dialog survival, 21 notification identities and real callback delivery without process restart.");
        desktopSettings.close();
        SendMessageW(host,WM_POWERBROADCAST,PBT_APMRESUMEAUTOMATIC,0);SendMessageW(host,WM_POWERBROADCAST,PBT_APMRESUMESUSPEND,0);break;
    case 11:{
        static int waits=0;
        if(!GetPropW(host,L"LiteStep.ResumeGeneration")){if(++waits<24){--nativeRunPhase;return;}fail("Wake repair did not complete");return;}
        if(reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.ResumeGeneration"))!=1||nativeHotkeyRegistrations!=10||reinterpret_cast<UINT_PTR>(GetPropW(trayDrawable,L"LiteStep.TrayIconCount"))!=21){fail("Wake repair duplicated, lost shortcuts or tray identities");return;}
        SendMessageW(keyboardWindow,WM_HOTKEY,nativeRunLastId,MAKELPARAM(MOD_WIN|MOD_NOREPEAT,'R'));break;
    }
    case 12:
        if(!valid()){fail("Run shortcut did not work after wake repair");return;}
        puts("PASS: paired resume notifications coalesced, visual resources refreshed, 21 tray identities preserved and refreshed nKey Run dispatch works.");
        nativeRun.close();passed=true;PostMessageW(host,WM_CLOSE,0,0);break;
    }
}
