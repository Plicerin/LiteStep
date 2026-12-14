Popup* Popup::watchedRoot=nullptr;
HHOOK Popup::outsideHook=nullptr;
UINT_PTR Popup::opening=0;

void Popup::ShowAnchored(RECT button, HWND invoker){
    if(mWindow->IsVisible()){Close();return;}
    applicationsButton=invoker;
    buttonAnchored=true;
    buttonAnchor=button;
    Show(&button);
    buttonAnchored=false;
}

void Popup::WatchOutsideClicks(){
    if(watchedRoot)watchedRoot->StopWatching();
    watchedRoot=this;
    ++opening;
    HWND root=mWindow->GetWindowHandle();
    HMODULE module=nullptr;
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&OutsideClick),&module))
        outsideHook=SetWindowsHookExW(WH_MOUSE_LL,OutsideClick,module,0);
    if(outsideHook)SetPropW(root,L"LiteStep.Applications.Opening",reinterpret_cast<HANDLE>(opening));
    if(applicationsButton)SetPropW(root,L"LiteStep.Applications.Button",applicationsButton);
}

void Popup::StopWatching(){
    HWND window=mWindow->GetWindowHandle();
    RemovePropW(window,L"LiteStep.Applications.Root");
    applicationsButton=nullptr;
    if(watchedRoot!=this)return;
    watchedRoot=nullptr;
    RemovePropW(window,L"LiteStep.Applications.Opening");
    RemovePropW(window,L"LiteStep.Applications.Button");
    if(outsideHook){UnhookWindowsHookEx(outsideHook);outsideHook=nullptr;}
}

LRESULT CALLBACK Popup::OutsideClick(int code, WPARAM message, LPARAM data){
    if(code==HC_ACTION && watchedRoot && applicationsPress(message)){
        HWND hit=WindowFromPoint(reinterpret_cast<const MSLLHOOKSTRUCT*>(data)->pt);
        routeApplicationsPress(watchedRoot->mWindow->GetWindowHandle(),hit,message);
    }
    return CallNextHookEx(nullptr,code,message,data);
}
