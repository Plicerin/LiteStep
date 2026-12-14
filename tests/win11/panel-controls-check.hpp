#pragma once
static bool panelControlsCheck=false;
static RECT panelBefore[2];
static HWND panelMenu=nullptr,panelSubmenu=nullptr;
static void panelTestMouse(HWND h,UINT message,int x,int y) {
    SendMessageW(h,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,MAKELPARAM(x,y));
}
static void panelMenuRow(HWND h,int row,bool click=false) {
    int dpi=GetDpiForWindow(h),y=MulDiv(30,dpi,96)+row*MulDiv(20,dpi,96)+MulDiv(10,dpi,96);
    panelTestMouse(h,WM_MOUSEMOVE,MulDiv(45,dpi,96),y);
    if(click)panelTestMouse(h,WM_LBUTTONDOWN,MulDiv(45,dpi,96),y);
}
static void panelControlsTick() {
    HWND windows[]={floatingTray.window,floatingClock.window};
    switch(phase++) {
    case 0:
        if(!trayVerified||!floatingPanelControls){fail("Panel fixture not ready");return;}
        for(int i=0;i<2;++i){
            HWND h=windows[i];RECT button=floatingHideRect(h);int x=button.left+3,y=button.top+3;
            GetWindowRect(h,&panelBefore[i]);
            panelTestMouse(h,WM_LBUTTONDOWN,x,y);panelTestMouse(h,WM_LBUTTONUP,20,10);
            if(!IsWindowVisible(h)){fail("Release outside hide button should cancel");return;}
            panelTestMouse(h,WM_LBUTTONDOWN,x,y);ReleaseCapture();panelTestMouse(h,WM_LBUTTONUP,x,y);
            if(!IsWindowVisible(h)){fail("Capture loss should cancel hide");return;}
            panelTestMouse(h,WM_LBUTTONDOWN,x,y);SendMessageW(h,WM_KEYDOWN,VK_ESCAPE,0);panelTestMouse(h,WM_LBUTTONUP,x,y);
            if(!IsWindowVisible(h)){fail("Escape should cancel hide");return;}
            panelTestMouse(h,WM_LBUTTONDOWN,x,y);panelTestMouse(h,WM_LBUTTONUP,x,y);
            if(IsWindowVisible(h)||!IsWindow(h)){fail("Hide must retain module window");return;}
        }
        puts("PASS: both title buttons hide; outside release, capture loss and Escape cancel");
        parseBang(host,L"!OriginalPopup",L"120 200");break;
    case 1:
        if(popups().size()!=1){fail("Panel menu root missing");return;}
        rootPopup=popups()[0];panelMenuRow(rootPopup,0);break;
    case 2:
        panelMenu=submenu();if(!panelMenu){fail("NoOS panels submenu missing");return;}
        panelMenuRow(panelMenu,0);break;
    case 3:
        for(HWND h:popups())if(h!=rootPopup&&h!=panelMenu)panelSubmenu=h;
        if(!panelSubmenu){fail("SysTRAY controls submenu missing");return;}
        panelMenuRow(panelSubmenu,0,true);break;
    case 4:
        if(!IsWindowVisible(windows[0])||IsWindowVisible(windows[1])||!popups().empty()){fail("Menu Show did not restore only SysTRAY");return;}
        parseBang(host,L"!nShow",L"PreviewClock");
        for(int i=0;i<2;++i){
            RECT r={};GetWindowRect(windows[i],&r);
            if(!IsWindowVisible(windows[i])||!EqualRect(&r,&panelBefore[i])){fail("Show changed panel position or size");return;}
            const wchar_t* name=i?L"PreviewClock":L"SampleTray";std::wstring args=name;
            parseBang(host,L"!nSetAlwaysOnTop",(args+L" false").c_str());
            if(GetWindowLongPtrW(windows[i],GWL_EXSTYLE)&WS_EX_TOPMOST){fail("Normal stacking failed");return;}
            parseBang(host,L"!nSetAlwaysOnTop",(args+L" true").c_str());
            if(!(GetWindowLongPtrW(windows[i],GWL_EXSTYLE)&WS_EX_TOPMOST)){fail("Always on top failed");return;}
        }
        puts("PASS: actual skinned popup Show action, retained geometry, normal/topmost stacking");
        passed=true;KillTimer(host,1);PostMessageW(host,WM_CLOSE,0,0);break;
    }
}
