#pragma once
static bool popupNavigationCheck=false;
static bool popupPropertyCheck=false;
static int popupNavigationPhase=0;
static int popupLaunchWait=0;
static void popupNavigationTick(){
    auto key=[](HWND h,WPARAM k){SendMessageW(h,WM_KEYDOWN,k,0);SendMessageW(h,WM_KEYUP,k,0);};
    auto selected=[](HWND h){return reinterpret_cast<INT_PTR>(GetPropW(h,L"LiteStep.PopupSelection.1"));};
    auto require=[](bool ok,const char* message){if(!ok)fail(message);return ok;};
    MONITORINFO info={sizeof(info)};GetMonitorInfoW(MonitorFromWindow(host,MONITOR_DEFAULTTOPRIMARY),&info);
    auto inside=[&](HWND h){RECT r={};GetWindowRect(h,&r);return r.left>=info.rcWork.left&&r.top>=info.rcWork.top&&r.right<=info.rcWork.right&&r.bottom<=info.rcWork.bottom;};
    int step=popupNavigationPhase++;
    if(popupPropertyCheck){
        if(!step){openPopup();return;}
        if(!require(popups().size()==1,"property regression root missing"))return;
        HWND root=popups()[0];key(root,VK_HOME);
        using Query=LONG(NTAPI*)(USHORT,ULONG,PVOID,ULONG,PULONG);
        auto query=reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationAtom"));
        ATOM atom=GlobalFindAtomW(L"LiteStep.PopupSelection.1");
        auto references=[&](){struct Info{USHORT refs,flags,len;wchar_t name[256];}i={};ULONG bytes=0;return query&&atom&&query(atom,0,&i,sizeof(i),&bytes)>=0&&!(i.flags&1)?int(i.refs):-1;};
        int before=references();if(!require(before>=1,"property reference baseline unavailable"))return;
        for(int n=0;n<1000;++n){key(root,VK_END);if(!require(selected(root)==4,"End property update failed"))return;key(root,VK_HOME);if(!require(selected(root)==1,"Home property update failed"))return;}
        int after=references();printf("Popup selection references: before=%d after=%d; 2000 changing selections\n",before,after);
        if(!require(before==after,"popup selection leaked atom references"))return;
        key(root,VK_ESCAPE);
        if(!require(popups().empty(),"property regression menu failed to dismiss"))return;
        puts("PASS: rebuilt popup selection updates are balanced and Escape dismisses root.");
        passed=true;PostMessageW(host,WM_CLOSE,0,0);return;
    }
    if(step<8){
        int corner=step/2;
        if(!(step%2)){
            openPopup(corner&1?info.rcWork.right-2:info.rcWork.left+2,corner&2?info.rcWork.bottom-2:info.rcWork.top+2);
        }else{
            if(!require(popups().size()==1,"edge menu missing"))return;
            rootPopup=popups()[0];if(!require(inside(rootPopup),"root menu exceeds monitor work area"))return;
            auto rcInt=reinterpret_cast<int(__cdecl*)(LPCWSTR,int)>(GetProcAddress(GetModuleHandleW(L"lsapi.dll"),"GetRCIntW"));
            int y=rcInt(L"nPopupPaddingTop",6)+rcInt(L"nPopupItemHeight",32)+rcInt(L"nPopupItemSpacing",2)+rcInt(L"nPopupFolderItemHeight",32)/2;
            SendMessageW(rootPopup,WM_MOUSEMOVE,0,MAKELPARAM(30,y));
            if(!require(submenu()!=nullptr&&inside(submenu()),"mouse submenu exceeds monitor work area"))return;
            key(submenu(),VK_ESCAPE);
            if(popups().size()!=1){printf("Escape detail: corner=%d visible=%zu rootVisible=%d root=%p\n",corner,popups().size(),IsWindowVisible(rootPopup),rootPopup);}
            if(!require(popups().size()==1,"Escape should close only the submenu"))return;
            key(rootPopup,VK_ESCAPE);
            if(!require(popups().empty(),"Escape should close root menu"))return;
        }
        return;
    }
    switch(step){
    case 8:openPopup();break;
    case 9:
        if(!require(popups().size()==1,"keyboard root missing"))return;
        rootPopup=popups()[0];key(rootPopup,VK_HOME);
        if(!require(selected(rootPopup)==1,"Home selects first command"))return;
        key(rootPopup,VK_NEXT);if(!require(selected(rootPopup)==4,"Page Down clamps at last selectable item"))return;
        key(rootPopup,VK_PRIOR);if(!require(selected(rootPopup)==1,"Page Up clamps at first selectable item"))return;
        SendMessageW(rootPopup,WM_CHAR,L'c',0);if(!require(selected(rootPopup)==4&&popups().size()==1,"Typing selects without executing command"))return;
        SendMessageW(rootPopup,WM_CHAR,L't',0);SendMessageW(rootPopup,WM_CHAR,L'o',0);
        if(!require(selected(rootPopup)==2&&popups().size()==1,"Incremental menu prefix selects folder without opening"))return;
        key(rootPopup,VK_HOME);
        key(rootPopup,VK_DOWN);if(!require(selected(rootPopup)==2&&popups().size()==1,"Down selects folder without opening"))return;
        key(rootPopup,VK_DOWN);if(!require(selected(rootPopup)==4,"Down skips separator"))return;
        key(rootPopup,VK_DOWN);if(!require(selected(rootPopup)==1,"Down wraps"))return;
        key(rootPopup,VK_UP);if(!require(selected(rootPopup)==4,"Up wraps"))return;
        key(rootPopup,VK_HOME);key(rootPopup,VK_END);if(!require(selected(rootPopup)==4,"End selects last command"))return;
        key(rootPopup,VK_UP);key(rootPopup,VK_RIGHT);
        if(!require(submenu()!=nullptr&&selected(submenu())==1&&GetFocus()==submenu(),"Right opens child with keyboard focus and first item selected"))return;
        key(submenu(),VK_LEFT);if(!require(popups().size()==1&&selected(rootPopup)==2&&GetFocus()==rootPopup,"Left returns to parent selection and focus"))return;
        key(rootPopup,VK_RETURN);
        if(!require(submenu()!=nullptr,"Enter opens folder"))return;
        key(submenu(),VK_DOWN);key(submenu(),VK_RETURN);
        if(!require(confirmed&&popups().empty(),"Enter dispatches original bang and dismisses menu"))return;
        break;
    case 10:openPopup();break;
    case 11:
        rootPopup=popups().empty()?nullptr:popups()[0];if(!require(rootPopup!=nullptr,"launch menu missing"))return;
        key(rootPopup,VK_HOME);key(rootPopup,VK_DOWN);key(rootPopup,VK_RIGHT);
        if(!require(submenu()!=nullptr,"launch submenu missing"))return;
        key(submenu(),VK_RETURN);break;
    case 12:
        if(GetFileAttributesW((directory+L"popup-launch-proof.txt").c_str())==INVALID_FILE_ATTRIBUTES||FindWindowW(L"LiteStepPopupLaunchProof",nullptr)){
            if(++popupLaunchWait<16){--popupNavigationPhase;return;}
            fail("keyboard app launch failed or did not finish");return;
        }
        if(!require(popups().empty(),"application launch left menu open"))return;
        openPopup();break;
    case 13:
        if(!require(popups().size()==1,"focus-dismiss menu missing"))return;
        rootPopup=popups()[0];SendMessageW(rootPopup,WM_MOUSELEAVE,0,0);SetActiveWindow(host);break;
    case 14:
        if(!require(popups().empty(),"focus loss leaves root open"))return;
        puts("PASS: nDesk right click, mouse submenus at four edges, arrows/Home/End, separator skipping, Enter bang/application launch, Escape/Left and focus dismissal.");
        passed=true;PostMessageW(host,WM_CLOSE,0,0);break;
    }
}
