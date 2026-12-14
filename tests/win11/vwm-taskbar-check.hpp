#pragma once
#include "../../modules/nVWM/DesktopProtocol.hpp"
#include "../../modules/nVWM/Hotkeys.hpp"
static void taskbarCheck(DWORD taskbarPid){
    require(!previewOnly&&healthy(),"VWM application mode not ready");
    HWND pane=nullptr;
    struct Find {DWORD pid;HWND* result;} search{taskbarPid,&pane};
    EnumWindows([](HWND w,LPARAM p)->BOOL{
        auto& search=*reinterpret_cast<Find*>(p);DWORD pid=0;GetWindowThreadProcessId(w,&pid);
        if(pid==search.pid&&GetPropW(w,L"LiteStep.nTask.Control.1")){*search.result=w;return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&search));
    require(pane!=nullptr,"Patched taskbar pane not found");
    HWND taskControl=static_cast<HWND>(GetPropW(pane,L"LiteStep.nTask.Control.1"));
    DWORD owner=0;GetWindowThreadProcessId(taskControl,&owner);require(owner==taskbarPid,"Taskbar control belongs to another process");
    auto hasButton=[&](HWND target){DWORD_PTR value=0;require(SendMessageTimeoutW(taskControl,RegisterWindowMessageW(L"LiteStep.nTask.HasButton.1"),reinterpret_cast<WPARAM>(target),0,SMTO_ABORTIFHUNG|SMTO_BLOCK,1000,&value)!=0,"Taskbar query timed out");return value!=0;};
    auto indicator=[&]{return static_cast<int>(reinterpret_cast<UINT_PTR>(GetPropW(pane,L"LiteStep.nTask.Desktop.1")));};
    auto endpoint=VWMDesktop::read(L"LiteStepIntegration");require(endpoint.endpoint!=nullptr,"Named VWM endpoint missing");
    nVWM::KeyBinding key;
    require(nVWM::parseHotkey(L"CTRL ALT WIN F17",key)&&key.key==VK_F17,"Hotkey parser failed");
    require(!nVWM::parseHotkey(L"CTRL CTRL LEFT",key)&&!nVWM::parseHotkey(L"LEFT",key)&&!nVWM::parseHotkey(L"CTRL F25",key),"Invalid shortcuts accepted");
    require(!RegisterHotKey(control,99,MOD_CONTROL|MOD_ALT|MOD_WIN,VK_F17),"Configured next shortcut was not registered");
    Fixture a(L"integration A"),b(L"integration B"),untouched(L"integration untouched");
    require(enroll(a.root,1)&&enroll(b.root,2),"Integration enrollment failed");
    until([&]{return hasButton(a.root)&&!hasButton(b.root)&&hasButton(untouched.root)&&indicator()==1;},"Initial taskbar filter/indicator incorrect");
    // Exercise the actual indicator's mouse dispatch through its owning taskbar window.
    LPARAM point=MAKELPARAM(25,25);
    SendMessageW(pane,WM_MOUSEMOVE,0,point);SendMessageW(pane,WM_LBUTTONDOWN,MK_LBUTTON,point);SendMessageW(pane,WM_LBUTTONUP,0,point);
    until([&]{return current()==2&&!hasButton(a.root)&&hasButton(b.root)&&indicator()==2;},"Indicator next click failed");
    pin(a.root,true);until([&]{return hasButton(a.root);},"Sticky task missing from other desktop");
    SendMessageW(pane,WM_RBUTTONUP,0,point);
    until([&]{return current()==1&&hasButton(a.root)&&!hasButton(b.root)&&indicator()==1;},"Indicator previous click failed");
    pin(a.root,false);
    // WM_HOTKEY is delivered to the same receiver as Windows' registered shortcut.
    PostMessageW(endpoint.endpoint,WM_HOTKEY,GlobalFindAtomW(nVWM::hotkeyAtomName(1).c_str()),MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_WIN,VK_F17));
    until([&]{return current()==2&&!hasButton(a.root)&&hasButton(b.root)&&indicator()==2;},"Configured next hotkey dispatch failed");
    PostMessageW(endpoint.endpoint,WM_HOTKEY,GlobalFindAtomW(nVWM::hotkeyAtomName(2).c_str()),MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_WIN,VK_F18));
    until([&]{return current()==1;},"Previous hotkey dispatch failed");
    ShowWindowAsync(a.root,SW_RESTORE);SetForegroundWindow(a.root);
    until([&]{return GetForegroundWindow()==a.root;},"Could not focus the disposable application for move shortcut test");
    PostMessageW(endpoint.endpoint,WM_HOTKEY,GlobalFindAtomW(nVWM::hotkeyAtomName(3).c_str()),MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_WIN,VK_F19));
    until([&]{return assigned(a.root)==2&&!hasButton(a.root)&&indicator()==1;},"Move-focused hotkey did not update the taskbar");
    require(IsWindowVisible(untouched.root)&&assigned(untouched.root)==0,"Shortcut changed an unselected window");
    puts("PASS: skinned indicator next/previous clicks, live desktop label, taskbar filtering, sticky and unassigned windows");
    puts("PASS: configured hotkeys registered, invalid syntax rejected, next/previous/move-focused dispatch changes real windows");
    // Reject conflicts without leaking bindings or leaving a partial module running.
    quitModule(module);initialized=false;
    until([&]{return hasButton(a.root)&&hasButton(b.root)&&indicator()==0;},"Module unload did not restore taskbar buttons/remove indicator");
    require(RegisterHotKey(control,99,MOD_CONTROL|MOD_ALT|MOD_WIN,VK_F17)!=FALSE,"Unload leaked a hotkey");
    int result=initModule(control,module,directory.c_str());
    UnregisterHotKey(control,99);require(result==9,"Conflicting shortcut was not rejected");
    require(!VWMDesktop::read(L"LiteStepIntegration").endpoint,"Failed initialization left a usable endpoint");
    startModule();require(enroll(b.root,2)!=FALSE,"Restart failed");
    until([&]{return !hasButton(b.root)&&indicator()==1;},"Restarted taskbar integration failed");
    HANDLE helper=OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,recoveryPid());require(helper!=nullptr,"Recovery helper missing");
    TerminateProcess(helper,91);WaitForSingleObject(helper,2000);CloseHandle(helper);
    until([&]{return !healthy()&&hasButton(b.root)&&indicator()==0;},"Recovery did not restore taskbar button and remove desktop indicator");
    require(RegisterHotKey(control,99,MOD_CONTROL|MOD_ALT|MOD_WIN,VK_F17)!=FALSE,"Recovery failure left shortcut registered");UnregisterHotKey(control,99);
    puts("PASS: unload/restart, hotkey conflict cleanup, recovery restores buttons and disables indicator/hotkeys");
}
