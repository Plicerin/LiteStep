#include "../../modules/WindowStateProperty.hpp"
// Standalone host for the unmodified original nCore/nPopup 0.7 modules.
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include "lsapi.h"
#include "desktop-test-support.hpp"
#include "desktop-observer.hpp"
#include "session-tray-support.hpp"
#include "clock-test-support.hpp"
#include "label-test-support.hpp"
#include "icon-test-support.hpp"
#include "switch-test-support.hpp"
#include "reload-preview-support.hpp"
#include "tray-preview-support.hpp"
#include "popup-skin-support.hpp"
using ParseBang=BOOL(__cdecl*)(HWND,LPCWSTR,LPCWSTR);
using AddBang=BOOL(__cdecl*)(LPCWSTR,void(__cdecl*)(HWND,LPCWSTR));
static HWND host=nullptr,status=nullptr,rootPopup=nullptr;
static ParseBang parseBang=nullptr;
static std::wstring directory;
#include "floating-panels.hpp"
#include "audio-media-controls.hpp"
static bool checkOnly=false,confirmed=false,passed=false;
static bool deskCheck=false;
static bool deskObserver=false;
#ifndef PREVIEW_NTRAY_COMPAT_SHA256
#define PREVIEW_NTRAY_COMPAT_SHA256 ""
#endif
static const wchar_t* trayModuleName=L"nTray-0.7.dll";
static const wchar_t* popupModuleName=L"nPopup-0.7.dll";
#ifndef PREVIEW_NCLOCK_COMPAT_SHA256
#define PREVIEW_NCLOCK_COMPAT_SHA256 ""
#endif
static const wchar_t* clockModuleName=L"nClock-0.7.dll";
#ifndef PREVIEW_NICON_COMPAT_SHA256
#define PREVIEW_NICON_COMPAT_SHA256 ""
#endif
static const wchar_t* iconModuleName=L"nIcon-0.7.dll";
#ifndef PREVIEW_NPOPUP_COMPAT_SHA256
#define PREVIEW_NPOPUP_COMPAT_SHA256 ""
#endif
static HWND deskWindow=nullptr;
static POINT desktopMenuPoint={120,290};
static bool keyboardEnabled=false;
static HWND keyboardWindow=nullptr;
static int keyboardConfirmCount=0,keyboardMenuCount=0;
static int phase=0;
#include "desktop-surface-support.hpp"
#include "wallpaper-renderer.hpp"
static WallpaperRender::Composer wallpaperComposer;
static unsigned wallpaperGeneration=0;
static void syncWallpaper(){
    if(!traySession||!desktopSurfaceEnabled||isolatedDesktop())return;
    int fit=desktopWallpaperStyle==L"6"?3:desktopWallpaperStyle==L"2"?2:desktopWallpaperStyle==L"0"?0:desktopWallpaperStyle==L"22"?5:4;
    wallpaperComposer.tick(desktopWallpaper,fit,directory+L"wallpaper-cache",true);
    if(!wallpaperComposer.image.empty()&&wallpaperComposer.generation!=wallpaperGeneration){wallpaperGeneration=wallpaperComposer.generation;composedWallpaper=wallpaperComposer.image;if(deskWindow)SendMessageW(deskWindow,WM_SETTINGCHANGE,SPI_SETDESKWALLPAPER,0);LiteStepWindowState::set(host,L"LiteStep.BackgroundGeneration",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(wallpaperGeneration)));}
}
#include "desktop-calendar.hpp"
#include "native-run.hpp"
static NativeRun::Dialog nativeRun;
static void __cdecl showNativeRun(HWND,LPCWSTR){PostMessageW(host,NativeRun::OpenMessage,0,0);}
#include "native-shell-services.hpp"
#include "session-device-tray.hpp"
static void dismissNotifications(bool desktop){
    if(notificationClosing)return;
    const bool opening=nativeShellBusy[4]||(nativeSettingsPending&&nativePendingAction==4);
    if(notificationDismissal.clicked(opening,desktop))startNativeShell(4,L"dismiss",0);
}
static void desktopNotificationPress(){dismissNotifications(true);}
static bool notificationDesktopTarget(HWND target){
    return target && (target==deskWindow||target==deskContainer||
           (deskContainer&&IsChild(deskContainer,target))||target==iconWindow);
}
static void notificationActivation(UINT message,WPARAM code,LPARAM data){
    // Reuse the shell activation events already registered for media keys.
    // Never close the flyout on activation of its own shell surface.
    static const UINT shellEvent=RegisterWindowMessageW(L"SHELLHOOK");
    if(!shellEvent||message!=shellEvent||(code!=HSHELL_WINDOWACTIVATED&&code!=HSHELL_RUDEAPPACTIVATED))return;
    HWND active=reinterpret_cast<HWND>(data);
    if(!active||active==notificationButton.handle()||active!=GetForegroundWindow())return;
    if(!(GetKeyState(VK_LBUTTON)&0x8000)&&!(GetKeyState(VK_RBUTTON)&0x8000))return;
    wchar_t cls[128]={};
    if(!GetClassNameW(active,cls,128)||!wcscmp(cls,L"Windows.UI.Core.CoreWindow")||
        !wcscmp(cls,L"XamlExplorerHostIslandWindow")||!wcscmp(cls,L"Shell_TrayWnd"))return;
    dismissNotifications(false);
}
static std::vector<HWND> popups() {
    std::vector<HWND> found;
    EnumThreadWindows(GetCurrentThreadId(),[](HWND h,LPARAM arg)->BOOL {
        wchar_t cls[128]={};GetClassNameW(h,cls,128);
        if(!wcscmp(cls,L"LSnPopupDrawable")&&IsWindowVisible(h))reinterpret_cast<std::vector<HWND>*>(arg)->push_back(h);
        return TRUE;
    },reinterpret_cast<LPARAM>(&found));
    return found;
}
static void fail(const char* message) {printf("FAIL: %s\n",message);KillTimer(host,1);PostMessageW(host,WM_CLOSE,0,0);}
#include "clock-interaction-check.hpp"
#include "icon-position-check.hpp"
static void openPopup(int x=120,int y=290) {
    if(deskCheck || deskObserver) {
        desktopMenuPoint={x,y};
        const int localX=x-GetSystemMetrics(SM_XVIRTUALSCREEN),localY=y-GetSystemMetrics(SM_YVIRTUALSCREEN);
        // Exercise the original nDesk click handler and its RC action, not ParseBang directly.
        SendMessageW(deskWindow,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(localX,localY));
        SendMessageW(deskWindow,WM_RBUTTONUP,0,MAKELPARAM(localX,localY));
        puts("Right-click sent to original nDesk window");return;
    }
    wchar_t position[64];swprintf_s(position,L"%d %d",x,y);
    BOOL ok=parseBang(host,L"!OriginalPopup",position);
    printf("Open original popup: %d\n",ok);
    if(!ok && checkOnly)fail("Popup bang not registered");
}
static HWND submenu() {
    for(HWND h:popups())if(h!=rootPopup)return h;
    return nullptr;
}
static void mouseRow(HWND window,int row,bool click) {
    int y=6+row*34+16;
    SendMessageW(window,WM_MOUSEMOVE,0,MAKELPARAM(30,y));
    if(click)SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,y));
}
#include "panel-controls-check.hpp"
#include "popup-navigation-check.hpp"
#include "popup-brand-check.hpp"
#include "programs-menu-check.hpp"
#include "native-run-check.hpp"
static void __cdecl confirmCommand(HWND,LPCWSTR) {
    confirmed=true;puts("PASS: configured command callback received");
    SetWindowTextW(status,L"Menu command received. Right-click here to reopen the menu.");
}
static void __cdecl closeCommand(HWND,LPCWSTR) {puts("Module close requested by !PopupTestClose");PostMessageW(host,WM_CLOSE,0,0);}
static void __cdecl showControls(HWND,LPCWSTR){
    const std::wstring launcher=directory+L"..\\Open LiteStep.vbs";
    if(traySession && GetFileAttributesW(launcher.c_str())!=INVALID_FILE_ATTRIBUTES){
        const std::wstring args=L"\""+launcher+L"\"";
        ShellExecuteW(host,L"open",L"wscript.exe",args.c_str(),directory.c_str(),SW_HIDE);
        return;
    }
    ShowWindow(host,SW_RESTORE);SetForegroundWindow(host);
}
static void __cdecl reloadDesktop(HWND,LPCWSTR){if(traySession){if(sessionTrayReplay)sessionTrayReplay();DeviceTray::request(host);return;}if(!spawnReload(host,directory))SetWindowTextW(status,L"Reload failed. The current desktop is still running.");}
static void __cdecl desktopMenuCommand(HWND,LPCWSTR) {
    wchar_t position[64];swprintf_s(position,L"%ld %ld",desktopMenuPoint.x,desktopMenuPoint.y);
    parseBang(host,L"!OriginalPopup",position);
    puts("nDesk action delivered to the desktop menu bridge");
}
static void __cdecl keyboardConfirm(HWND,LPCWSTR) {
    ++keyboardConfirmCount;
    printf("Keyboard bang received: %d\n",keyboardConfirmCount);
    SetWindowTextW(status,L"Keyboard shortcut received. Ctrl + Alt + Shift + M opens the menu.\nClose this preview window to release both shortcuts.");
}
static void __cdecl keyboardMenu(HWND,LPCWSTR) {
    ++keyboardMenuCount;
    POINT point={120,290};if(!checkOnly)GetCursorPos(&point);
    wchar_t location[64];swprintf_s(location,L"%ld %ld",point.x,point.y);
    if(!traySession)SetForegroundWindow(host);
    parseBang(host,L"!OriginalPopup",location);
    puts("Keyboard bang opened the original popup");
}
static void __cdecl labelConfirm(HWND,LPCWSTR) {
    ++labelConfirmCount;printf("Label click received: %d\n",labelConfirmCount);
    SetWindowTextW(status,L"Label click received. Right-click the label to open the menu.\nClose this preview window to stop all modules.");
}
static void __cdecl labelMenu(HWND,LPCWSTR) {
    if(labelFollowTaskbar&&IsWindow(labelWindow)){
        RECT rect={};GetWindowRect(labelWindow,&rect);wchar_t location[128];
        swprintf_s(location,L"anchor %ld %ld %ld %ld",rect.left,rect.top,rect.right,rect.bottom);
        // The minimized control window can belong to another Windows desktop.
        // Let the popup take focus on the desktop where the button was clicked.
        ++labelMenuCount;
        parseBang(labelWindow,L"!OriginalPopup",location);return;
    }
    ++labelMenuCount;POINT point={120,290};if(!checkOnly)GetCursorPos(&point);
    wchar_t location[64];swprintf_s(location,L"%ld %ld",point.x,point.y);
    if(!traySession)SetForegroundWindow(host);
    parseBang(labelWindow,L"!OriginalPopup",location);
    puts("Label click opened the original popup");
}
static bool checkKeyboardAvailability(bool expectedFree) {
    bool ok=true;
    const UINT keys[]={static_cast<UINT>(VkKeyScanW(L'K')&0xff),static_cast<UINT>(VkKeyScanW(L'M')&0xff)};
    for(int i=0;i<2;++i) {
        SetLastError(0);
        BOOL registered=RegisterHotKey(host,0x6000+i,MOD_CONTROL|MOD_ALT|MOD_SHIFT,keys[i]);
        DWORD error=registered?0:GetLastError();
        if(registered)UnregisterHotKey(host,0x6000+i);
        printf("Shortcut %c available=%d error=%lu expected-free=%d\n",i?'M':'K',registered,error,expectedFree);
        ok=ok&&(expectedFree?registered!=FALSE:(!registered&&error==ERROR_HOTKEY_ALREADY_REGISTERED));
    }
    return ok;
}
static void sendKeyboardMessage(int id,UINT key) {
    // Deliberately test module dispatch without sending keystrokes to other applications.
    SendMessageW(keyboardWindow,WM_HOTKEY,id,MAKELPARAM(MOD_CONTROL|MOD_ALT|MOD_SHIFT,key));
}
static LRESULT CALLBACK windowProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_NCDESTROY)RemovePropW(window,L"LiteStep.DisplayGeneration");
    if(traySession&&(message==WM_DISPLAYCHANGE||message==WM_DPICHANGED||
                     (message==WM_SETTINGCHANGE&&w!=SPI_SETWORKAREA))){
        auto generation=reinterpret_cast<UINT_PTR>(GetPropW(window,L"LiteStep.DisplayGeneration"));
        LiteStepWindowState::set(window,L"LiteStep.DisplayGeneration",reinterpret_cast<HANDLE>(generation+1));
    }
    if(notificationDismissal.shown&&!notificationClosing)notificationActivation(message,w,l);
    if(hardwareMediaKeys.handle(message,w,l,[](DesktopAudioMedia::Action action){return audioMedia.submit(action);}))return TRUE;
    switch(message) {
    case WM_COPYDATA:{
        auto packet=reinterpret_cast<const COPYDATASTRUCT*>(l);
        if(packet&&packet->dwData==WorkspaceSurface::Packet)return WorkspaceSurface::apply(packet);
        if(packet&&packet->dwData==WorkspaceUI::Packet)return workspaceSelector.apply(packet);
        return DefWindowProcW(window,message,w,l);
    }
    case WM_POWERBROADCAST:
        if(w==PBT_APMRESUMEAUTOMATIC||w==PBT_APMRESUMESUSPEND)requestDesktopResume();
        return TRUE;
    case WM_TIMECHANGE:requestDesktopResume();return 0;
    case LM_REGISTERMESSAGE: registerModuleMessages(reinterpret_cast<HWND>(w),reinterpret_cast<const UINT*>(l));return 0;
    case desktopSettingsMessage:return openNativeDesktopSettings()?1:0;
    case sessionDialogMessage:return sessionDialog.open(static_cast<SessionAction::Action>(w),SessionAction::canSleep())?1:0;
    case sessionResultMessage:{std::unique_ptr<SessionActionResult> result(reinterpret_cast<SessionActionResult*>(l));sessionActionBusy=false;sessionDialog.completed(result->token,result->result);return 0;}
    case screenCaptureMessage:if(nativeShellCheck&&isolatedDesktop()){++nativeCaptureRequests;return 0;}if(!screenCapture.open())MessageBoxW(host,L"The screen selection could not start.",L"LightStep capture",MB_OK|MB_ICONERROR);return 0;
    case appearanceMessage:return refreshNativeAppearance()?1:0;
    case shellOpenMessage:startNativeShell(static_cast<UINT>(w));return 0;
    case shellResultMessage:{std::unique_ptr<NativeShellResult> result(reinterpret_cast<NativeShellResult*>(l));nativeShellBusy[result->action]=false;if(result->action==4){
        notificationClosing=false;
        printf("Notification panel %s: hr=0x%08X visible=%d\n",
            result->dismissOnly?(notificationDismissal.desktopPress?"desktop dismiss":"outside dismiss"):"toggle",
            static_cast<unsigned>(result->result),result->shown);
        if(notificationDismissal.finished(result->dismissOnly,result->result,result->shown))startNativeShell(4,L"dismiss",0);
        if(result->dismissOnly)return 0;
        LiteStepWindowState::set(host,L"LiteStep.NotificationResult",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(static_cast<unsigned>(result->result))));auto generation=reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.NotificationRequests"));LiteStepWindowState::set(host,L"LiteStep.NotificationRequests",reinterpret_cast<HANDLE>(generation+1));}if(result->action==3){screenCapture.editorFinished(result->token,result->result);return 0;}if(FAILED(result->result)){wchar_t message[350];swprintf_s(message,L"%s could not open (0x%08X). LiteStep is still running.",result->action==1?L"File Explorer":(result->action==4?L"Windows notification center":L"Windows Settings"),static_cast<unsigned>(result->result));if(result->action==2&&result->result==HRESULT_FROM_WIN32(ERROR_TIMEOUT))wcscpy_s(message,L"Windows Settings did not respond. Try opening it again. LiteStep is still running.");MessageBoxW(nullptr,message,L"LiteStep",MB_OK|MB_ICONERROR);}return 0;}
    case NativeRun::OpenMessage: {
        wchar_t root[32768]={};GetFullPathNameW((directory+L"..\\").c_str(),32768,root,nullptr);
        if(!nativeRun.show(root))MessageBoxW(host,L"The Run dialog could not be opened.",L"LiteStep",MB_OK|MB_ICONERROR);
        return 0;
    }
    case LM_UNREGISTERMESSAGE: unregisterModuleMessages(reinterpret_cast<HWND>(w));return 0;
    case DeviceTray::callback:if(traySession)DeviceTray::activate(window,w,l);return 0;
    case LM_SYSTRAYREADY: return reinterpret_cast<LRESULT>(traySession&&sessionTrayReplay?sessionTrayReplay():trayNotifyWindow);
    case LM_SYSTRAYW: case LM_SYSTRAYA: case LM_SYSTRAYINFOEVENT: return trayDispatch(message,w,l);
    case previewTrayCallback:
        if(l==WM_LBUTTONUP||l==WM_RBUTTONUP) {
            ++trayClicks;printf("Integrated tray click received: %u\n",trayClicks);
            SetWindowTextW(status,L"Tray test icon clicked. Explorer owns application notifications.\nUse the launcher to start, reload or stop the whole preview.");
        }
        return 0;
    case desktopClickMessage:
        if(deskObserver && observerShellPresent()) {
            if(!traySession)SetForegroundWindow(host);
            openPopup(static_cast<int>(w),static_cast<int>(l));
        }
        return 0;
    case WM_COMMAND:
        if(LOWORD(w)==102&&traySession){if(sessionTrayReplay)sessionTrayReplay();DeviceTray::request(host);return 0;}
        if(LOWORD(w)==102&&deskObserver&&!checkOnly) {
            if(!spawnReload(window,directory)) {
                printf("Reload launch failed: %lu\n",GetLastError());
                MessageBoxW(window,L"The preview could not restart. Your current modules are still running.",L"LiteStep preview",MB_OK|MB_ICONERROR);
            }
            return 0;
        }
        if(LOWORD(w)==101&&switchEnabled){openSwitcher();return 0;}
        if(LOWORD(w)==100) {RECT r;GetWindowRect(window,&r);openPopup(r.left+24,r.bottom+8);}return 0;
    case WM_CONTEXTMENU: {
        int x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);
        if(x==-1 && y==-1){RECT r;GetWindowRect(window,&r);x=r.left+24;y=r.bottom+8;}
        openPopup(x,y);return 0;
    }
    case WM_TIMER:
        if(traySession&&w==DeviceTray::refreshTimer){
            KillTimer(window,w);DeviceTray::request(window);return 0;
        }
        if(traySession&&w==DeviceTray::reportTimer){
            KillTimer(window,w);
            printf("Session tray: pages=%llu bluetooth=%d hardware=%d\n",
                reinterpret_cast<UINT_PTR>(GetPropW(trayDrawable,L"LiteStep.TrayPages")),
                DeviceTray::items[0].hIcon!=nullptr,DeviceTray::items[1].hIcon!=nullptr);
            return 0;
        }
        if(w==1&&clockInteractionCheck){clockInteractionTick();return 0;}
        if(w==16){syncWallpaper();return 0;}
        if(w==14){repairDesktopResume();return 0;}
        if(w==1&&nativeRunCheck){nativeRunTick();return 0;}
        if(w==1&&programsMenuCheck){programsMenuTick();return 0;}
        if(w==1&&popupNavigationCheck){popupNavigationTick();return 0;}
        if(w==1&&popupBrandCheck){popupBrandTick();return 0;}
        if(w==11){syncAudioMedia();return 0;}
        if(w==1&&panelControlsCheck){panelControlsTick();return 0;}
        if(w==1&&iconLayoutCheck){iconLayoutTick();return 0;}
        if(w==10){if(!sessionTrayAlive(window))PostMessageW(window,WM_CLOSE,0,0);return 0;}
        if(w==13){
            auto startup=sessionAppRuntime.startup(GetShellWindow(),GetTickCount64()-sessionRuntimeStarted);
            if(startup==SessionAppRuntime::Startup::Waiting)return 0;
            KillTimer(window,13);
            if(startup==SessionAppRuntime::Startup::Ready){
                SetTimer(window,DeviceTray::refreshTimer,3500,nullptr);
                printf("Session shell runtime owns desktop: PID=%lu\n",sessionAppRuntime.id());
                LiteStepWindowState::set(window,L"LiteStepPreviewReady",reinterpret_cast<HANDLE>(1));
            }else{
                printf("Session shell runtime startup failed: reason=%d\n",static_cast<int>(startup));
                PostMessageW(window,WM_CLOSE,0,0);
            }
            return 0;
        }
        if(w==12){continueNativeSettings();return 0;}
        if(w==9){syncPopupSkinWindows();return 0;}
        if(w==8){syncPreviewTrayVisibility();return 0;}
        if(w==6){KillTimer(window,6);addPreviewTrayIcon(window);SetTimer(window,7,300,nullptr);return 0;}
        if(w==7){KillTimer(window,7);if(!verifyPreviewTray(window))fail("Integrated tray initialization failed");else {LiteStepWindowState::set(window,L"LiteStepPreviewReady",reinterpret_cast<HANDLE>(1));if(trayFollowTaskbar){syncPreviewTrayVisibility();SetTimer(window,8,250,nullptr);}}return 0;}
        if(w==4) {
            if(!observerShellPresent() || (desktopSurfaceEnabled?(!IsWindowVisible(deskWindow)||GetParent(deskWindow)!=deskContainer):IsWindowVisible(deskWindow))){puts("Observer stopped: Explorer or window containment changed");PostMessageW(window,WM_CLOSE,0,0);}
            else if(desktopSurfaceEnabled){positionDesktopSurface();syncWallpaper();}
            return 0;
        }
        if(w==2){puts("Preview duration ended");PostMessageW(window,WM_CLOSE,0,0);return 0;}
        if(w!=1)return 0;
        switch(phase++) {
        case 0:
            if(deskObserver)PostMessageW(window,desktopClickMessage,120+GetSystemMetrics(SM_XVIRTUALSCREEN),290+GetSystemMetrics(SM_YVIRTUALSCREEN));
            else openPopup();
            break;
        case 1: {
            auto visible=popups();printf("Root popup windows: %zu\n",visible.size());
            if(visible.size()!=1){fail("Root did not appear");break;}
            rootPopup=visible[0];mouseRow(rootPopup,1,false);break;
        }
        case 2:
            printf("Root plus submenu windows: %zu\n",popups().size());
            if(popups().size()!=2 || !submenu()){fail("Submenu did not appear");break;}
            mouseRow(submenu(),0,true);break;
        case 3: break; // Allow the launched process to create its proof window/file.
        case 4:
            if(!popups().empty()){fail("Menu remained after application command");break;}
            if(GetFileAttributesW((directory+L"popup-launch-proof.txt").c_str())==INVALID_FILE_ATTRIBUTES){fail("Application launch proof missing");break;}
            // The launched app owns focus until its short preview closes. Reopening before
            // that close races its focus handoff and can legitimately dismiss the menu.
            if(FindWindowW(L"LiteStepPopupLaunchProof",nullptr)){--phase;break;}
            SetActiveWindow(host);
            puts("PASS: menu command launched a separate application");openPopup();break;
        case 5:
            printf("Reopened popup windows: %zu\n",popups().size());
            if(popups().size()!=1){fail("Menu did not reopen");break;}
            rootPopup=popups()[0];mouseRow(rootPopup,1,false);break;
        case 6:
            if(!submenu()){fail("Submenu did not reopen");break;}
            mouseRow(submenu(),1,true);break;
        case 7:
            if(!confirmed || !popups().empty()){fail("Command callback or command dismissal failed");break;}
            openPopup();break;
        case 8:
            if(popups().size()!=1){fail("Dismissal test root missing");break;}
            rootPopup=popups()[0];
            SendMessageW(rootPopup,WM_MOUSELEAVE,0,0);
            SetActiveWindow(host);
            break;
        case 9:
            if(!popups().empty()){fail("Popup did not dismiss on focus loss");break;}
            puts("PASS: open, submenu, application launch, bang command, reopen, focus-loss dismissal");
            if(!keyboardEnabled) {
                if(clockEnabled)phase=15;
                else if(labelEnabled)phase=20;
                else if(iconEnabled)phase=26;
                else if(switchEnabled)phase=33;
                else {passed=true;PostMessageW(window,WM_CLOSE,0,0);}
            }
            break;
        case 10:
            if(!checkKeyboardAvailability(false)){fail("nKey did not own the configured shortcuts");break;}
            sendKeyboardMessage(0,'K');
            if(keyboardConfirmCount!=1){fail("nKey confirmation shortcut failed");break;}
            sendKeyboardMessage(0x6000,'K');
            if(keyboardConfirmCount!=1){fail("Unknown shortcut ID was not ignored");break;}
            sendKeyboardMessage(1,'M');break;
        case 11:
            if(keyboardMenuCount!=1 || popups().size()!=1){fail("nKey menu shortcut failed");break;}
            rootPopup=popups()[0];SendMessageW(rootPopup,WM_MOUSELEAVE,0,0);SetActiveWindow(host);break;
        case 12:
            if(!popups().empty()){fail("Keyboard menu did not dismiss");break;}
            SendMessageW(keyboardWindow,LM_REFRESH,0,0);
            if(!checkKeyboardAvailability(false)){fail("Shortcut registration after refresh failed");break;}
            // Original nKey increments IDs across refresh rather than resetting them.
            sendKeyboardMessage(0,'K');
            if(keyboardConfirmCount!=1){fail("Old shortcut ID survived refresh");break;}
            sendKeyboardMessage(2,'K');sendKeyboardMessage(3,'M');break;
        case 13:
            if(keyboardConfirmCount!=2 || keyboardMenuCount!=2 || popups().size()!=1){fail("Refreshed nKey mappings failed");break;}
            rootPopup=popups()[0];SendMessageW(rootPopup,WM_MOUSELEAVE,0,0);SetActiveWindow(host);break;
        case 14:
            if(!popups().empty()){fail("Refreshed keyboard menu did not dismiss");break;}
            puts("PASS: nKey registration, bang dispatch, ignored unknown ID, refresh and menu shortcuts");
            if(!clockEnabled){if(labelEnabled)phase=20;else if(iconEnabled)phase=26;else if(switchEnabled)phase=33;else {passed=true;PostMessageW(window,WM_CLOSE,0,0);}}break;
        case 15:
            clockInitialTimers=clockTimers;
            if(deskObserver) {
                clockFirstHash=clockSnapshot(directory+L"clock-first.bmp");
                if(!clockFirstHash){fail("Clock did not produce a readable rendered frame");break;}
            }
            break;
        case 16: break;
        case 17: {
            printf("Clock natural timer events=%u (+%u), paints=%u\n",clockTimers,clockTimers-clockInitialTimers,clockPaints);
            if(clockTimers<=clockInitialTimers || !clockPaints){fail("Clock did not keep updating and painting");break;}
            if(deskObserver) {
                auto second=clockSnapshot(directory+L"clock-second.bmp");
                if(!second || second==clockFirstHash){fail("Clock rendered pixels did not change");break;}
            }
            stopClockTrace();SendMessageW(clockMessageWindow,LM_REFRESH,0,0);
            if(!findClock(true)){fail("Clock did not recreate after refresh");break;}
            break;
        }
        case 18: break;
        case 19:
            if(!clockTimers || !clockPaints){fail("Refreshed clock timer/painting stopped");break;}
            puts("PASS: original clock geometry, natural timer/paint updates and refresh");
            if(!labelEnabled){if(iconEnabled)phase=26;else if(switchEnabled)phase=33;else {passed=true;PostMessageW(window,WM_CLOSE,0,0);}}break;
        case 20:
            SendMessageW(labelWindow,WM_MOUSELEAVE,0,0);
            if(deskObserver&&!labelSnapshot(directory+L"label-normal.bmp",0x203247)){fail("Label normal rendering failed");break;}
            break;
        case 21:
            // Sample synchronously: the real cursor is elsewhere, so Windows can
            // legitimately deliver WM_MOUSELEAVE between test timer ticks.
            SendMessageW(labelWindow,WM_MOUSEMOVE,0,MAKELPARAM(150,32));
            if(deskObserver&&!labelSnapshot(directory+L"label-hover.bmp",0x345678)){fail("Label hover rendering failed");break;}
            break;
        case 22:
            SendMessageW(labelWindow,WM_MOUSEMOVE,0,MAKELPARAM(150,32));
            SendMessageW(labelWindow,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(150,32));
            if(deskObserver&&!labelSnapshot(directory+L"label-pressed.bmp",0x122238)){fail("Label pressed rendering failed");break;}
            SendMessageW(labelWindow,WM_LBUTTONUP,0,MAKELPARAM(150,32));
            if(labelConfirmCount!=1){fail("Label left click action failed");break;}
            SendMessageW(labelWindow,WM_MOUSELEAVE,0,0);break;
        case 23:
            if(deskObserver&&!labelSnapshot(directory+L"label-restored.bmp",0x203247)){fail("Label did not restore normal state");break;}
            SendMessageW(labelWindow,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(150,32));
            SendMessageW(labelWindow,WM_RBUTTONUP,0,MAKELPARAM(150,32));break;
        case 24:
            if(labelMenuCount!=1||popups().size()!=1){fail("Label menu action failed");break;}
            rootPopup=popups()[0];SendMessageW(rootPopup,WM_MOUSELEAVE,0,0);SetActiveWindow(host);break;
        case 25:
            if(!popups().empty()){fail("Label menu did not dismiss");break;}
            SendMessageW(labelMessageWindow,LM_REFRESH,0,0);
            if(!findLabel(true)){fail("Label did not recreate after refresh");break;}
            SendMessageW(labelWindow,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(150,32));
            SendMessageW(labelWindow,WM_LBUTTONUP,0,MAKELPARAM(150,32));
            if(labelConfirmCount!=2){fail("Refreshed label action failed");break;}
            puts("PASS: original label geometry, mouse actions, popup integration and refresh");
            if(!iconEnabled){if(switchEnabled)phase=33;else {passed=true;PostMessageW(window,WM_CLOSE,0,0);}}break;
        case 26:
            SendMessageW(iconWindow,WM_MOUSELEAVE,0,0);
            if(deskObserver&&!iconSnapshot(directory+L"icon-normal.bmp")){fail("Icon image or caption missing");break;}
            SendMessageW(iconWindow,WM_MOUSEMOVE,0,MAKELPARAM(90,34));
            if(deskObserver&&!iconSnapshot(directory+L"icon-hover.bmp",0x345678)){fail("Icon hover rendering failed");break;}
            SendMessageW(iconWindow,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(90,34));
            SendMessageW(iconWindow,WM_LBUTTONUP,0,MAKELPARAM(90,34));
            if(deskObserver&&!iconSnapshot(directory+L"icon-selected.bmp",0x224466)){fail("Icon selection rendering failed");break;}
            DeleteFileW((directory+L"popup-launch-proof.txt").c_str());
            SendMessageW(iconWindow,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(90,34));break;
        case 27:
            // Shell launch and its short-lived proof application complete asynchronously.
            if(GetFileAttributesW((directory+L"popup-launch-proof.txt").c_str())==INVALID_FILE_ATTRIBUTES
                || FindWindowW(L"LiteStepPopupLaunchProof",nullptr)){--phase;break;}
            puts("PASS: original nIcon double-click launched the shortcut target");break;
        case 28:
            // Shell context menus run a nested message loop; do not advance test phases inside it.
            KillTimer(host,1);SetActiveWindow(host);
            SendMessageW(iconWindow,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(90,34));
            SendMessageW(iconWindow,WM_RBUTTONUP,0,MAKELPARAM(90,34));
            printf("Icon shell context menus=%u items=%u\n",iconMenus,iconMenuItems);
            if(!iconMenus||!iconMenuItems){fail("Icon shell context menu missing");break;}
            SetTimer(host,1,500,nullptr);break;
        case 29:
            stopIconTrace();SendMessageW(iconMessageWindow,LM_REFRESH,0,0);
            if(!findIcon(true)){fail("Icon group did not recreate after refresh");break;}
            break;
        case 30: break;
        case 31:
            if(deskObserver&&!iconSnapshot(directory+L"icon-refreshed.bmp")){fail("Refreshed icon rendering missing");break;}
            DeleteFileW((directory+L"popup-launch-proof.txt").c_str());
            SendMessageW(iconWindow,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(90,34));break;
        case 32:
            if(GetFileAttributesW((directory+L"popup-launch-proof.txt").c_str())==INVALID_FILE_ATTRIBUTES
                || FindWindowW(L"LiteStepPopupLaunchProof",nullptr)){--phase;break;}
            puts("PASS: original icon geometry, shortcut launch, shell context menu and refresh");
            if(!switchEnabled){passed=true;PostMessageW(window,WM_CLOSE,0,0);}break;
        case 33:
            if(!createSwitchTargets()){fail("Switcher fixture windows missing");break;}
            ShowWindow(switchTargets[1],SW_SHOWMINNOACTIVE);break;
        case 34:
            openSwitcher();
            if(!IsWindowVisible(switchWindow)){fail("Task switcher did not open");break;}
            break;
        case 35:
            if(deskObserver&&!switchSnapshot(directory+L"switcher-selection.bmp")){fail("Switcher caption/selection rendering failed");break;}
            SendMessageW(switchWindow,WM_KEYUP,VK_MENU,0);
            if(!switchSelected(1,deskObserver)){fail("Switcher did not activate/restore selected B");break;}
            break;
        case 36:
            openSwitcher();openSwitcher(true);
            SendMessageW(switchWindow,WM_KEYUP,VK_MENU,0);
            if(!switchSelected(0,deskObserver)){fail("Reverse switching failed");break;}
            break;
        case 37:
            openSwitcher();openSwitcher();
            SendMessageW(switchWindow,WM_KEYUP,VK_MENU,0);
            if(!switchSelected(0,deskObserver)){fail("Forward wraparound failed");break;}
            break;
        case 38:
            openSwitcher();
            SendMessageW(switchWindow,WM_MOUSEMOVE,0,MAKELPARAM(110,90));
            SendMessageW(switchWindow,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(110,90));
            if(!switchSelected(0,deskObserver)){fail("Thumbnail mouse selection failed");break;}
            puts("PASS: switcher internal selection, minimized restore, reverse, wraparound, mouse selection and reopening");
            printf("Switcher foreground checks still requiring user interaction: %u\n",switchForegroundPending);
            passed=true;PostMessageW(window,WM_CLOSE,0,0);break;
        }
        return 0;
    case WM_CLOSE: puts("Module host received WM_CLOSE");PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(window,message,w,l);
}
template<class T> static T symbol(HMODULE module,const char* name) {
    auto result=reinterpret_cast<T>(GetProcAddress(module,name));
    if(!result){printf("Missing export: %s\n",name);ExitProcess(20);}return result;
}
static int launchedApplication(unsigned duration=1800) {
    std::wstring file=directory+L"popup-launch-proof.txt";
    FILE* proof=nullptr;_wfopen_s(&proof,file.c_str(),L"w");
    if(!proof)return 40;
    fprintf(proof,"Separate application launched; PID=%lu\n",GetCurrentProcessId());fclose(proof);
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepPopupLaunchProof";
    wc.lpfnWndProc=[](HWND w,UINT m,WPARAM a,LPARAM b)->LRESULT {
        if(m==WM_TIMER||m==WM_CLOSE){PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);
    };
    wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);RegisterClassW(&wc);
    HWND window=CreateWindowW(wc.lpszClassName,L"Application launched from nPopup",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,660,180,430,130,nullptr,nullptr,wc.hInstance,nullptr);
    CreateWindowW(L"STATIC",L"The original menu launched this application.\nThis test window closes automatically.",WS_CHILD|WS_VISIBLE,16,16,390,65,window,nullptr,wc.hInstance,nullptr);
    ShowWindow(window,SW_SHOWNORMAL);ShowWindow(window,SW_SHOW);SetTimer(window,1,duration,nullptr);
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}DestroyWindow(window);return 0;
}
#include "session-resource-check.hpp"
static int runPreview(int argc,wchar_t** argv) {
    setvbuf(stdout,nullptr,_IONBF,0);SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    wchar_t executable[MAX_PATH];GetModuleFileNameW(nullptr,executable,MAX_PATH);
    directory=executable;directory.resize(directory.find_last_of(L"\\")+1);
    if(argc==2&&!wcscmp(argv[1],L"--create-icon-shortcut")){
        HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);if(FAILED(init))return 110;
        IShellLinkW* link=nullptr;IPersistFile* file=nullptr;
        HRESULT hr=CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link));
        if(SUCCEEDED(hr))hr=link->SetPath(executable);
        printf("Shortcut target HRESULT=0x%08lX\n",static_cast<unsigned long>(hr));
        if(SUCCEEDED(hr))hr=link->SetArguments(L"--launched");
        if(SUCCEEDED(hr))hr=link->SetWorkingDirectory(directory.c_str());
        wchar_t system[MAX_PATH]={};GetSystemDirectoryW(system,MAX_PATH);
        if(SUCCEEDED(hr))hr=link->SetIconLocation((std::wstring(system)+L"\\shell32.dll").c_str(),2);
        if(SUCCEEDED(hr))hr=link->QueryInterface(IID_PPV_ARGS(&file));
        printf("Shortcut properties HRESULT=0x%08lX\n",static_cast<unsigned long>(hr));
        printf("Fixture folder attributes=%lu length=%zu\n",GetFileAttributesW((directory+L"icon-shortcuts").c_str()),directory.size());
        if(SUCCEEDED(hr))hr=file->Save((directory+L"icon-shortcuts\\Launch test.lnk").c_str(),TRUE);
        if(file)file->Release();if(link)link->Release();CoUninitialize();
        printf("Native shortcut fixture HRESULT=0x%08lX\n",static_cast<unsigned long>(hr));return SUCCEEDED(hr)?0:111;
    }
    if(argc>1 && !wcscmp(argv[1],L"--launched"))return launchedApplication();
    if(argc>1 && !wcscmp(argv[1],L"--surface-fixture"))return launchedApplication(30000);
    if(argc>1 && !wcscmp(argv[1],L"--check-desktop"))return runDesktopCheck(executable);
    if(argc>1 && !wcscmp(argv[1],L"--check-clock-states"))return runDesktopCheck(executable,L"--clock-states-check");
    clockInteractionCheck=argc>1&&!wcscmp(argv[1],L"--clock-states-check");
    if(argc>1 && !wcscmp(argv[1],L"--check-popup-navigation"))return runDesktopCheck(executable,L"--popup-navigation-check");
    if(argc>1 && !wcscmp(argv[1],L"--check-popup-properties"))return runDesktopCheck(executable,L"--popup-properties-check");
    popupPropertyCheck=argc>1&&!wcscmp(argv[1],L"--popup-properties-check");
    popupNavigationCheck=popupPropertyCheck||(argc>1&&!wcscmp(argv[1],L"--popup-navigation-check"));
    if(argc>1&&!wcscmp(argv[1],L"--check-popup-brand"))return runDesktopCheck(executable,L"--popup-brand-check");
    popupBrandCheck=argc>1&&!wcscmp(argv[1],L"--popup-brand-check");
    if(argc>1&&!wcscmp(argv[1],L"--check-programs-menu"))return runDesktopCheck(executable,L"--programs-menu-check");
    programsMenuCheck=argc>1&&!wcscmp(argv[1],L"--programs-menu-check");
    if(argc>1&&!wcscmp(argv[1],L"--check-native-run"))return runDesktopCheck(executable,L"--native-run-check");
    if(argc>1&&!wcscmp(argv[1],L"--check-native-shell"))return runDesktopCheck(executable,L"--native-shell-check");
    nativeShellCheck=argc>1&&!wcscmp(argv[1],L"--native-shell-check");
    nativeRunCheck=nativeShellCheck||(argc>1&&!wcscmp(argv[1],L"--native-run-check"));
    if(argc>1 && !wcscmp(argv[1],L"--check-panel-controls"))return runDesktopCheck(executable,L"--panel-controls-check");
    if(argc>1 && !wcscmp(argv[1],L"--check-icon-layout"))return runDesktopCheck(executable,L"--icon-layout-check");
    if(argc>1 && !wcscmp(argv[1],L"--check-workspace-layout"))return runDesktopCheck(executable,L"--workspace-layout");
    if(argc>1 && !wcscmp(argv[1],L"--check-workspace-restart"))return runDesktopCheck(executable,L"--workspace-restart");
    if(argc>1 && !wcscmp(argv[1],L"--check-icon-restore"))return runDesktopCheck(executable,L"--icon-layout-restore");
    if(argc>1 && !wcscmp(argv[1],L"--check-icon-multiple"))return runDesktopCheck(executable,L"--icon-layout-multiple");
    if(argc>1 && !wcscmp(argv[1],L"--check-icon-arranged-restore"))return runDesktopCheck(executable,L"--icon-arranged-restore");
    if(argc>1 && !wcscmp(argv[1],L"--check-icon-empty"))return runDesktopCheck(executable,L"--icon-empty-check");
    traySession=argc==3&&!wcscmp(argv[1],L"--tray-session");
    trayOverflowCheck=argc==3&&!wcscmp(argv[1],L"--preview-desktop")&&!wcscmp(argv[2],L"--tray-overflow-check");
    trayOverflowCheck=trayOverflowCheck||nativeShellCheck;
    if(traySession){
        trayRecovery=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,wcstoul(argv[2],nullptr,10));
        wchar_t recoveryPath[MAX_PATH]={};DWORD length=MAX_PATH;BOOL inJob=FALSE;
        std::wstring expected=directory+L"..\\tray-session.exe";wchar_t full[MAX_PATH]={};GetFullPathNameW(expected.c_str(),MAX_PATH,full,nullptr);
        if(!trayRecovery||!QueryFullProcessImageNameW(trayRecovery,0,recoveryPath,&length)||_wcsicmp(full,recoveryPath)
            ||!IsProcessInJob(GetCurrentProcess(),nullptr,&inJob)||!inJob||GetShellWindow()||FindWindowW(L"Shell_TrayWnd",nullptr))return 106;
    }
    iconLayoutRestore=argc>1&&!wcscmp(argv[1],L"--icon-layout-restore");
    iconLayoutMultiple=argc>1&&!wcscmp(argv[1],L"--icon-layout-multiple");
    iconArrangeRestore=argc>1&&!wcscmp(argv[1],L"--icon-arranged-restore");
    iconEmptyCheck=argc>1&&!wcscmp(argv[1],L"--icon-empty-check");
    workspaceCheck=argc>1&&!wcscmp(argv[1],L"--workspace-layout");
    workspaceRestart=argc>1&&!wcscmp(argv[1],L"--workspace-restart");
    workspaceWallpaperFixture=(workspaceCheck||workspaceRestart)&&isolatedDesktop();
    iconLayoutCheck=iconArrangeRestore||workspaceCheck||workspaceRestart||iconEmptyCheck||iconLayoutRestore||iconLayoutMultiple||(argc>1&&!wcscmp(argv[1],L"--icon-layout-check"));
    panelControlsCheck=argc>1&&!wcscmp(argv[1],L"--panel-controls-check");
    deskCheck=clockInteractionCheck||popupBrandCheck||nativeRunCheck||programsMenuCheck||popupNavigationCheck||panelControlsCheck||iconLayoutCheck||(argc>1 && !wcscmp(argv[1],L"--desk-check"));
    bool switchOnly=argc>1&&!wcscmp(argv[1],L"--check-observer-switch");
    deskObserver=traySession || switchOnly || (argc>1 && (!wcscmp(argv[1],L"--preview-desktop") || !wcscmp(argv[1],L"--check-observer-desktop")));
    // Low-level mouse coordinates and monitor geometry must use the same physical pixels.
    if(popupBrandCheck||deskObserver||iconLayoutCheck||panelControlsCheck||popupNavigationCheck||programsMenuCheck||nativeRunCheck)SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(argc>1 && !wcscmp(argv[1],L"--preview-desktop")) {
        HWND existing=FindWindowW(L"LiteStepOriginalPopupTest",L"LiteStep - desktop menu preview");
        DWORD pid=0;GetWindowThreadProcessId(existing,&pid);
        HANDLE process=pid?OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid):nullptr;
        wchar_t path[MAX_PATH]={};DWORD length=MAX_PATH;
        bool ours=process && QueryFullProcessImageNameW(process,0,path,&length) && !_wcsicmp(path,executable);
        if(process)CloseHandle(process);
        if(ours){ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);return 0;}
    }
    if(deskObserver && ((!traySession&&!beginObserver()) || !pinObserverModules(directory))) {
        puts("REFUSED: desktop preview requires Explorer and the pinned original modules");return 71;
    }
    if(deskCheck && !isolatedDesktop()){puts("REFUSED: nDesk requires the private non-input test desktop");return 67;}
    checkOnly=switchOnly || deskCheck || (argc>1 && (!wcscmp(argv[1],L"--check")||!wcscmp(argv[1],L"--check-observer-desktop")));
    if(FindWindowW(L"LSnCore",nullptr)){puts("Another original nCore is running. Close its module test first.");return 21;}
    if(FAILED(OleInitialize(nullptr)))return 22;
    auto api=LoadLibraryExW((directory+L"lsapi.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!api){printf("LSAPI load failed: %lu\n",GetLastError());return 23;}
    using InitAPI=BOOL(__cdecl*)(LPCWSTR,LPCWSTR);using SetHost=void(__cdecl*)(HWND);
    if(!symbol<InitAPI>(api,"LSAPIInitialize")(directory.c_str(),(directory+(traySession?L"tray-session.rc":L"step.rc")).c_str()))return 24;
    nativeShellApi=api;loadNativeShellTheme();
    popupSkinEnabled=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewPopupSkin",FALSE)!=FALSE;
    if(popupSkinEnabled||PREVIEW_NPOPUP_COMPAT_SHA256[0]){
        if(!PREVIEW_NPOPUP_COMPAT_SHA256[0]||!pinnedModule(directory+L"nPopup-compat.dll",PREVIEW_NPOPUP_COMPAT_SHA256)){puts("REFUSED: popup skin requires the pinned compatibility module");return 105;}
        popupModuleName=L"nPopup-compat.dll";
    }
    desktopSurfaceEnabled=deskObserver&&!checkOnly&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewSurface",FALSE)!=FALSE;
    if(desktopSurfaceEnabled){
        using Read=BOOL(__cdecl*)(LPCWSTR,LPWSTR,LPCWSTR,int);auto read=symbol<Read>(api,"GetRCStringW");
        wchar_t value[MAX_PATH]={};read(L"DesktopPreviewWallpaper",value,L"",MAX_PATH);desktopWallpaper=value;
        if(!desktopWallpaper.empty()&&GetFileAttributesW(desktopWallpaper.c_str())==INVALID_FILE_ATTRIBUTES){puts("Wallpaper file is missing");return 101;}
        read(L"DesktopPreviewWallpaperStyle",value,L"10",MAX_PATH);desktopWallpaperStyle=value;
        if(desktopWallpaperStyle!=L"0"&&desktopWallpaperStyle!=L"2"&&desktopWallpaperStyle!=L"6"&&desktopWallpaperStyle!=L"10"){puts("Unsupported wallpaper fit");return 101;}
        read(L"PreviewIconsParent",value,L"",MAX_PATH);if(wcscmp(value,L"nDesk")){puts("Surface icons must use PreviewIconsParent nDesk");return 101;}
        read(L"PreviewIconsFolder",value,L"Desktop",MAX_PATH);
        DWORD folderAttributes=GetFileAttributesW(value);
        if(_wcsicmp(value,L"Desktop")&&(folderAttributes==INVALID_FILE_ATTRIBUTES||!(folderAttributes&FILE_ATTRIBUTE_DIRECTORY))){puts("Icon folder is missing");return 101;}
    }
    bool skipWallpaper=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"nDeskDontRenderWallpaper",FALSE)!=FALSE;
    if(deskObserver && (desktopSurfaceEnabled?skipWallpaper:!skipWallpaper)) {
        puts("REFUSED: nDesk wallpaper mode does not match the selected preview mode");return 72;
    }
    keyboardEnabled=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewKeyboard",FALSE)!=FALSE;
    if(keyboardEnabled && (!(deskCheck||deskObserver) || !pinnedModule(directory+L"nKey-0.7.dll","BA0951A16650696C2A5704E28EBA9C50EB787E9AB31CE9EAB1BB5D177B9A0516"))) {
        puts("REFUSED: keyboard preview requires desktop mode and the pinned original nKey module");return 76;
    }
    bool surfaceLabels=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewSurfaces",FALSE)!=FALSE;
    bool surfaceClock=surfaceLabels&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewSurfaceClock",FALSE)!=FALSE;
    clockEnabled=!surfaceClock&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewClock",FALSE)!=FALSE;
    clockNativeStates=PREVIEW_NCLOCK_COMPAT_SHA256[0]!=0;
    if(clockNativeStates)clockModuleName=L"nClock-compat.dll";
    const char* clockHash=PREVIEW_NCLOCK_COMPAT_SHA256[0]?PREVIEW_NCLOCK_COMPAT_SHA256:"2522BD46179DCDE8D84A80C4AC13D7339A33164D6411B3270DDA8603D3D65B4A";
    if((clockEnabled||surfaceClock) && (!(deskCheck||deskObserver) || !pinnedModule(directory+clockModuleName,clockHash))) {
        puts("REFUSED: clock preview requires desktop mode and the pinned clock module");return 80;
    }
    parseBang=symbol<ParseBang>(api,"ParseBangCommandW");
    labelEnabled=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewLabel",FALSE)!=FALSE;
    labelFollowTaskbar=labelEnabled&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewLabelFollowTaskbar",FALSE)!=FALSE;
    fiveSimpleLeftPanel=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreview5impleLeftPanel",FALSE)!=FALSE;
    audioMediaEnabled=traySession||fiveSimpleLeftPanel||symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewAudioMedia",FALSE)!=FALSE;
    labelEnabled=fiveSimpleLeftPanel || (labelEnabled && symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewApplicationsButton",TRUE)!=FALSE);
    if((labelEnabled||surfaceLabels) && (!(deskCheck||deskObserver) || !pinnedModule(directory+L"nLabel-0.7.dll","C29CC39E4708848459DD35ACBC3EE6EFCB1AB94D3F5CAF02BA61929A2FAA0C72"))) {
        puts("REFUSED: label preview requires desktop mode and the pinned original nLabel module");return 83;
    }
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=windowProc;wc.lpszClassName=L"LiteStepOriginalPopupTest";
    iconEnabled=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewIcon",FALSE)!=FALSE;
    bool iconCompat=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewIconCompatibility",FALSE)!=FALSE;
    if(iconCompat)iconModuleName=L"nIcon-compat.dll";
    const char* iconHash=iconCompat?PREVIEW_NICON_COMPAT_SHA256:"E3E571D4D3C226C2118E12263E1F0CD19C671304C2E693CDDA146F9FE13E083C";
    if(iconEnabled && (!(deskCheck||deskObserver) || !*iconHash || !pinnedModule(directory+iconModuleName,iconHash))) {
        puts("REFUSED: icon preview requires desktop mode and the pinned original nIcon module");return 86;
    }
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);RegisterClassW(&wc);
    switchEnabled=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewTaskSwitch",FALSE)!=FALSE;
    switchTestMode=checkOnly;
    trayEnabled=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewTray",FALSE)!=FALSE;
    bool trayCompat=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewTrayCompatibility",FALSE)!=FALSE;
    trayFollowTaskbar=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewTrayFollowTaskbar",FALSE)!=FALSE;
    companionTaskbarAlwaysOnTop=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewTaskbarAlwaysOnTop",TRUE)!=FALSE;
    clockFollowTaskbar=clockEnabled&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewClockFollowTaskbar",FALSE)!=FALSE;
    clockInTrayHeader=clockFollowTaskbar&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewClockInTrayHeader",FALSE)!=FALSE;
    floatingPanels=symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewFloatingPanels",FALSE)!=FALSE;
    floatingPanelControls=floatingPanels&&symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreviewFloatingPanelControls",FALSE)!=FALSE;
    if(trayFollowTaskbar){suiteTaskbarExecutable=directory;suiteTaskbarExecutable.pop_back();suiteTaskbarExecutable.resize(suiteTaskbarExecutable.find_last_of(L"\\")+1);suiteTaskbarExecutable+=L"litestep.exe";}
    if(trayCompat)trayModuleName=L"nTray-compat.dll";
    const char* trayHash=trayCompat?PREVIEW_NTRAY_COMPAT_SHA256:"D34FD35A22A5C98BE22621F6A3CE39A055E716788342617C8751A522803CE359";
    previewTrayIconSize=symbol<int(__cdecl*)(LPCWSTR,int)>(api,"GetRCIntW")(L"SampleTrayIconSize",28);
    if(trayEnabled&&(!(deskCheck||deskObserver)||!trayHash[0]||!pinnedModule(directory+trayModuleName,trayHash))) {
        puts("REFUSED: tray requires desktop mode and the pinned original module");return 95;
    }
    if(switchOnly&&!switchEnabled){puts("REFUSED: focused switch check requires DesktopPreviewTaskSwitch");return 93;}
    if(switchEnabled && (!(deskCheck||deskObserver) || !pinnedModule(directory+L"nTaskSwitch-0.7.dll","2719D66FB2AC934604FC06C11DD32CEB11AF36C8B5A2918997FBE76050892A3A"))) {
        puts("REFUSED: task switching requires desktop mode and the pinned original module");return 89;
    }
    host=CreateWindowExW(deskObserver&&!checkOnly?WS_EX_TOPMOST:0,wc.lpszClassName,L"LiteStep - original nPopup 0.7",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|(deskObserver?WS_MINIMIZEBOX:0),80,110,545,180,nullptr,nullptr,wc.hInstance,nullptr);
    if(!host)return 25;
    if(trayEnabled) {
        trayNotifyWindow=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"LiteStep test tray notification window",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
        if(!trayNotifyWindow)return 96;
    }
    if(deskObserver) {
        SetWindowTextW(host,L"LiteStep - desktop menu preview");
        if(desktopSurfaceEnabled){if(!createDesktopSurface(wc.hInstance))return 73;}
        else deskContainer=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"LiteStep hidden nDesk container",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
        if(!deskContainer)return 73;
    }
    status=CreateWindowW(L"STATIC",L"Right-click in this window, or choose Open menu.\nTry Tools for a submenu. Click outside the menu to dismiss it.",WS_CHILD|WS_VISIBLE,18,18,490,52,host,nullptr,wc.hInstance,nullptr);
    HWND button=CreateWindowW(L"BUTTON",L"Open menu",WS_CHILD|WS_VISIBLE|WS_TABSTOP,18,84,160,34,host,reinterpret_cast<HMENU>(100),wc.hInstance,nullptr);
    SendMessageW(status,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    SendMessageW(button,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    if(switchEnabled) {
        HWND switchButton=CreateWindowW(L"BUTTON",L"Switch windows",WS_CHILD|WS_VISIBLE|WS_TABSTOP,195,84,170,34,host,reinterpret_cast<HMENU>(101),wc.hInstance,nullptr);
        SendMessageW(switchButton,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    }
    if(deskObserver&&!checkOnly) {
        HWND reloadButton=CreateWindowW(L"BUTTON",traySession?L"Refresh tray icons":L"Reload modules",WS_CHILD|WS_VISIBLE|WS_TABSTOP,380,84,132,34,host,reinterpret_cast<HMENU>(102),wc.hInstance,nullptr);
        SendMessageW(reloadButton,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    }
    if(deskObserver)SetWindowTextW(status,L"Ctrl + right-click on the desktop opens LiteStep's menu.\nOrdinary right-click stays with Explorer. Close this window to stop.");
    if(keyboardEnabled)SetWindowTextW(status,L"Ctrl + right-click desktop, or Ctrl + Alt + Shift + M: menu.\nCtrl + Alt + Shift + K: test shortcut. Close this window to stop.");
    symbol<SetHost>(api,"LSAPISetLitestepWindow")(host);
    if(traySession&&!beginSessionTray(directory))return 107;
    auto addBang=symbol<AddBang>(api,"AddBangCommandW");
    if(!addBang(L"!DesktopRun",showNativeRun))return 143;
    if(!addBang(L"!DesktopCapture",showNativeCapture))return 146;
    if(!addBang(L"!DesktopSession",showNativeSessionAction))return 147;
    if(!addBang(L"!DesktopNotifications",openNativeNotifications)||!addBang(L"!DesktopNotificationSettings",openNativeNotificationSettings))return 148;
    if(!addBang(L"!DesktopSettings",showNativeDesktopSettings)||!addBang(L"!DesktopOpenExplorer",openNativeExplorer)||!addBang(L"!DesktopWindowsSettings",openNativeWindowsSettings)||!addBang(L"!DesktopApplyAppearance",reloadNativeAppearance))return 145;
    LiteStepWindowState::set(host,L"LiteStep.NativeRunReady",reinterpret_cast<HANDLE>(1));
    LiteStepWindowState::set(host,L"LiteStep.NativeShellReady",reinterpret_cast<HANDLE>(1));LiteStepWindowState::set(host,L"LiteStep.LiveAppearanceReady",reinterpret_cast<HANDLE>(1));
    addBang(L"!PopupTestConfirm",confirmCommand);addBang(L"!PopupTestClose",closeCommand);
    if(deskObserver||deskCheck)addBang(L"!DesktopPreviewMenu",desktopMenuCommand);
    if(deskObserver){addBang(L"!DesktopPreviewControls",showControls);addBang(L"!DesktopPreviewReload",reloadDesktop);addBang(L"!DesktopPreviewCalendar",showDesktopCalendar);}
    if(clockInteractionCheck)addBang(L"!DesktopPreviewCalendar",showDesktopCalendar);
    if(keyboardEnabled){addBang(L"!KeyboardPreviewConfirm",keyboardConfirm);addBang(L"!KeyboardPreviewMenu",keyboardMenu);}
    using Init=int(__cdecl*)(HWND,HINSTANCE,LPCWSTR);using Quit=void(__cdecl*)(HINSTANCE);
    if(labelEnabled){addBang(L"!LabelPreviewConfirm",labelConfirm);addBang(L"!LabelPreviewMenu",labelMenu);}
    if(audioMediaEnabled&&!addBang(L"!DesktopAudioMedia",audioMediaCommand))return 142;
    DWORD resourceError=sessionResourceCheck();
    if(resourceError){printf("Module startup refused: window property error=%lu\n",resourceError);if(traySession&&sessionTrayStop)sessionTrayStop();return 152;}
    HMODULE modules[9]={};std::vector<const wchar_t*> names={L"nCore-0.7.dll"};int initialized=0,result=0;
    // Clock stress measures only its resources; Programs preloads hundreds of
    // cached shell icons asynchronously and would contaminate that baseline.
    if(!clockInteractionCheck)names.push_back(popupModuleName);
    if(deskCheck||deskObserver)names.push_back(L"nDesk-0.7.dll");
    if(keyboardEnabled)names.push_back(L"nKey-0.7.dll");
    if(surfaceLabels)names.push_back(L"nLabel-0.7.dll");
    if(clockEnabled||surfaceClock)names.push_back(clockModuleName);
    if(labelEnabled&&!surfaceLabels)names.push_back(L"nLabel-0.7.dll");
    if(iconEnabled)names.push_back(iconModuleName);
    if(switchEnabled)names.push_back(L"nTaskSwitch-0.7.dll");
    if(trayEnabled)names.push_back(trayModuleName);
    const int count=static_cast<int>(names.size());
    for(int i=0;i<count;++i){
        if(!wcscmp(names[i],L"nKey-0.7.dll") && checkOnly && !nativeRunCheck && !checkKeyboardAvailability(true)){puts("REFUSED: test shortcuts are already occupied");result=77;break;}
        modules[i]=LoadLibraryExW((directory+names[i]).c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!modules[i]){printf("Module %d load failed: %lu\n",i,GetLastError());result=26;break;}
        if(nativeRunCheck&&!wcscmp(names[i],L"nKey-0.7.dll")&&!guardRunTestHotkeys(modules[i])){result=144;break;}
        if(!wcscmp(names[i],L"nDesk-0.7.dll") && !guardDeskImports(modules[i])){puts("REFUSED: nDesk guard unavailable");result=68;break;}
        if(!wcscmp(names[i],L"nTaskSwitch-0.7.dll")&&!guardSwitchImports(modules[i])){puts("REFUSED: task switcher guards unavailable");result=90;break;}
        int code=symbol<Init>(modules[i],"initModuleW")(nullptr,modules[i],directory.c_str());
        printf("Module %ls initModuleW: %d\n",names[i],code);if(code){result=27;break;}++initialized;
    }
    if(initialized==count && keyboardEnabled) {
        keyboardWindow=FindWindowW(L"LSnKeyMessageHandler",nullptr);
        DWORD owner=0;GetWindowThreadProcessId(keyboardWindow,&owner);
        if(!keyboardWindow || owner!=GetCurrentProcessId()){puts("nKey message window missing");result=78;}
    }
    if(initialized==count && clockEnabled && !findClock(checkOnly&&!panelControlsCheck))result=81;
    if(initialized==count && labelEnabled && !findLabel(checkOnly))result=84;
    if(initialized==count && iconEnabled && !desktopSurfaceEnabled && !iconLayoutCheck && !findIcon(checkOnly))result=87;
    if(initialized==count && switchEnabled && !findSwitcher())result=91;
    if(initialized==count && (deskCheck||deskObserver)) {
        deskWindow=FindWindowExW(deskObserver?deskContainer:GetDesktopWindow(),nullptr,L"DesktopBackgroundClass",nullptr);
        DWORD owner=0;GetWindowThreadProcessId(deskWindow,&owner);
        RECT bounds={};GetWindowRect(deskWindow,&bounds);
        bool visibility=deskObserver?(!IsWindowVisible(deskWindow)&&GetParent(deskWindow)==deskContainer):IsWindowVisible(deskWindow)!=FALSE;
        bool valid=deskWindow && owner==GetCurrentProcessId() && visibility
            && bounds.right-bounds.left==GetSystemMetrics(SM_CXVIRTUALSCREEN)
            && bounds.bottom-bounds.top==GetSystemMetrics(SM_CYVIRTUALSCREEN);
        printf("Original nDesk desktop window: owned/%s/full-size=%d (%ld x %ld)\n",deskObserver?"contained-hidden":"visible",valid,bounds.right-bounds.left,bounds.bottom-bounds.top);
        if(!valid)printf("Desktop fixture detail: window=%p owner=%lu self=%lu visibility=%d expected=%d x %d\n",deskWindow,owner,GetCurrentProcessId(),visibility,GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN));
        if(!valid)result=69;
    }
    if(iconLayoutCheck){iconWindow=deskWindow;iconMessageWindow=FindWindowW(L"LSnIconMessageHandler",nullptr);}
    if(initialized==count && !result && desktopSurfaceEnabled){
        iconWindow=deskWindow;iconMessageWindow=FindWindowW(L"LSnIconMessageHandler",nullptr);
        DWORD iconOwner=0;GetWindowThreadProcessId(iconMessageWindow,&iconOwner);
        if(!iconEnabled||iconOwner!=GetCurrentProcessId()||!showDesktopSurface()){puts("Desktop surface startup failed");result=102;}
        else {SetWindowTextW(status,L"Wallpaper and desktop icons are active. Double-click an icon to open it.\nRight-click the background for the menu. Stop restores Explorer's desktop.");if(traySession){auto timer=SetTimer(host,16,1000,nullptr);if(timer)LiteStepWindowState::set(host,L"LiteStep.BackgroundRenderer",reinterpret_cast<HANDLE>(timer));printf("Background renderer timer ready=%d\n",timer!=0);}}
    }
    if(initialized==count && !result && deskObserver&&!traySession) {
        if(!observerUnchanged() || !startDesktopMouse(host)){puts("Desktop observer startup failed");result=74;}
        else {puts("Desktop Ctrl+right-click observer installed");SetTimer(host,4,1000,nullptr);}
    }
    if(initialized==count && !result && !startFloatingPanels())result=109;
    if(initialized==count && !result && fiveSimpleLeftPanel &&
        symbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(api,"GetRCBoolDefW")(L"DesktopPreview5impleSystemMonitor",FALSE)){
        // Artwork lives beside the original taskbar skin, outside the legacy DLL directory.
        if(!systemMonitor.start((directory+L"..\\skins\\5imple\\ram2.png").c_str(),(directory+L"..\\skins\\5imple\\hd2.png").c_str())){
            puts("System monitor startup failed");result=110;
        }
    }
    if(initialized==count && !result){
        if(audioMediaEnabled){audioMedia.start();SetTimer(host,11,250,nullptr);LiteStepWindowState::set(host,L"LiteStep.AudioMediaReady",reinterpret_cast<HANDLE>(1));}
        if(!hardwareMediaKeys.start(host,traySession)){
            puts("Hardware media shell registration failed");result=151;goto cleanupModules;
        }
        if(reloadStartup)SetWindowTextW(status,L"Reload complete. Saved step.rc settings are active.\nClose this preview window to stop all modules.");
        if(traySession)ShowWindow(host,SW_HIDE);
        else if(desktopSurfaceEnabled)ShowWindow(host,SW_SHOWMINNOACTIVE);
        else {ShowWindow(host,SW_SHOWNORMAL);ShowWindow(host,SW_SHOW);UpdateWindow(host);}
        printf("Preview ready: PID=%lu; modules=%d; reloaded=%d\n",GetCurrentProcessId(),count,reloadStartup);
        if(trayEnabled&&!traySession)SetTimer(host,6,200,nullptr);
        if(traySession){
            trayDrawable=findOwnedTraySurface();DWORD pid=0;GetWindowThreadProcessId(trayDrawable,&pid);
            trayVerified=trayDrawable&&pid==GetCurrentProcessId();
            if(!trayVerified){puts("Session tray surface discovery failed");result=108;goto cleanupModules;}
            // A real session must claim the vacant Windows shell role at startup,
            // not only when Settings is first opened. Otherwise Explorer can
            // recreate its taskbar during idle and force notification recovery.
            // Private notification fixtures use their own desktop, never the OS runtime.
            sessionRuntimeRequired=!privateSessionFixture();
            if(sessionRuntimeRequired){
                HRESULT started=sessionAppRuntime.start();
                if(FAILED(started)){printf("Session shell runtime launch failed: 0x%08lX\n",started);result=150;goto cleanupModules;}
                sessionRuntimeStarted=GetTickCount64();
                LiteStepWindowState::set(host,L"LiteStep.AppRuntimePid",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(sessionAppRuntime.id())));
                printf("Starting session shell runtime: PID=%lu\n",sessionAppRuntime.id());
                SetTimer(host,13,100,nullptr);
            }else LiteStepWindowState::set(host,L"LiteStepPreviewReady",reinterpret_cast<HANDLE>(1));
            SetTimer(host,8,250,nullptr);SetTimer(host,10,500,nullptr);
            if(sessionRuntimeRequired)DeviceTray::request(host);
            else SendNotifyMessageW(HWND_BROADCAST,RegisterWindowMessageW(L"TaskbarCreated"),0,0);
            puts("Session tray ready: requesting application notification icons");
        }
        if(popupSkinEnabled)SetTimer(host,9,100,nullptr);
        else if(!traySession)LiteStepWindowState::set(host,L"LiteStepPreviewReady",reinterpret_cast<HANDLE>(1));
        if(checkOnly){if(switchOnly)phase=33;DeleteFileW((directory+L"popup-launch-proof.txt").c_str());SetTimer(host,1,panelControlsCheck?1000:500,nullptr);}
        if(checkOnly || !deskObserver)SetTimer(host,2,popupNavigationCheck?30000:(checkOnly?((switchEnabled||iconEnabled)?40000:(labelEnabled?28000:(clockEnabled?24000:(keyboardEnabled?18000:10000)))):600000),nullptr);
        onDesktopPress=desktopNotificationPress;
        MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){
            // Also cover tray, taskbar companions and other queued module input.
            if(NotificationDismissal::press(msg.message)&&NotificationDismissal::outside(msg,notificationButton.handle()))
                dismissNotifications(notificationDesktopTarget(msg.hwnd));
            if(!workspaceDropdown.filter(msg)&&!volumeDialog.filter(msg)&&!nativeRun.filter(msg)&&!nativeCalendar.filter(msg)&&!desktopSettings.filter(msg)&&!backgroundSettings.filter(msg)&&!screenCapture.filter(msg)&&!sessionDialog.filter(msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
        if(checkOnly&&!passed)result=28;
    }
cleanupModules:
    workspaceDropdown.close();volumeDialog.close();hardwareMediaKeys.stop();KillTimer(host,11);audioMedia.stop();
    sessionDialog.close();screenCapture.shutdown();nativeRun.close();RemovePropW(host,L"LiteStep.NativeRunReady");
    backgroundSettings.close();desktopSettings.close();nativeCalendar.close();RemovePropW(host,L"LiteStep.NativeShellReady");RemovePropW(host,L"LiteStep.LiveAppearanceReady");captureEditorBroker.close();
    systemMonitor.stop();
    KillTimer(host,12);KillTimer(host,13);sessionAppRuntime.stop();RemovePropW(host,L"LiteStep.AppRuntimePid");RemovePropW(host,L"LiteStep.AppRuntimeReady");RemovePropW(host,L"LiteStep.AppRuntimeError");
    sessionTaskWindow.stop();
    if(traySession)DeviceTray::stop(host);
    if(traySession&&sessionTrayStop)sessionTrayStop();
    puts("Closing desktop calendar");
    if(IsWindow(desktopCalendar))DestroyWindow(desktopCalendar);
    puts("Stopping desktop input");
    onDesktopPress=nullptr;
    stopDesktopMouse();
    puts("Stopping desktop surface");
    stopDesktopSurface();
    puts("Stopping module traces");
    stopClockTrace();
    stopIconTrace();
    if(trayEnabled){removePreviewTrayIcon();if(!trayVerified&&!result)result=97;}
    for(int i=initialized-1;i>=0;--i){symbol<Quit>(modules[i],"quitModule")(modules[i]);printf("Module %ls quitModule complete\n",names[i]);}
    if(switchEnabled && !result) {
        bool destroyed=!IsWindow(switchWindow)&&!IsWindow(switchMessageWindow);
        printf("Switcher windows destroyed=%d; hotkey unregisters suppressed=%u\n",destroyed,switchBlockedUnregisters);
        if(!destroyed||switchBlockedUnregisters!=2)result=92;
    }
    for(HWND target:switchTargets)if(IsWindow(target))DestroyWindow(target);
    if(trayEnabled&&!result&&IsWindow(trayDrawable))result=98;
    if(iconEnabled && !result) {
        bool destroyed=!IsWindow(iconWindow)&&!IsWindow(iconMessageWindow);
        printf("Icon drawable and message window destroyed=%d\n",destroyed);
        if(!destroyed)result=88;
    }
    if(labelEnabled && !result) {
        bool destroyed=!IsWindow(labelWindow)&&!IsWindow(labelMessageWindow);
        printf("Label drawable and message window destroyed=%d\n",destroyed);
        if(!destroyed)result=85;
    }
    if(clockEnabled && !result) {
        bool destroyed=!IsWindow(clockWindow)&&!IsWindow(clockMessageWindow);
        printf("Clock drawable and message window destroyed=%d\n",destroyed);
        if(!destroyed)result=82;
    }
    if(keyboardEnabled && checkOnly && !nativeRunCheck && !result && !checkKeyboardAvailability(true))result=79;
    if((deskCheck||deskObserver) && !result) {
        printf("nDesk work-area writes prevented: %u; desktop window destroyed=%d\n",blockedWorkAreaChanges,!IsWindow(deskWindow));
        if(blockedWorkAreaChanges<2 || IsWindow(deskWindow))result=70;
    }
    symbol<SetHost>(api,"LSAPISetLitestepWindow")(nullptr);DestroyWindow(host);
    if(deskContainer){DestroyWindow(deskContainer);deskContainer=nullptr;}
    if(trayNotifyWindow)DestroyWindow(trayNotifyWindow);
    // Original nCore 0.7 starts detached folder/thumbnail workers and exposes no
    // join operation. Its quitModule destroys the message window but does not
    // wait for those workers. Keep DLL code mapped until process termination;
    // explicit FreeLibrary here caused execute-after-unload with real folders.
    // All modules still receive quitModule above. Reload already uses a fresh
    // process, so there is no accumulating library lifetime across reloads.
    OleUninitialize();
    if(deskObserver && !traySession && !observerUnchanged() && !result)result=75;
    printf("Completed: %d\n",result);return result;
}
#include "generated-theme-preview.hpp"
int wmain(int argc,wchar_t** argv) {
    if(argc==3&&!wcscmp(argv[1],L"--generated-preview"))return runGeneratedPreview(argv[2],false);
    if(argc==3&&!wcscmp(argv[1],L"--generated-private"))return runGeneratedPreview(argv[2],true);
    if(argc==3&&!wcscmp(argv[1],L"--check-generated")){
        if(wcschr(argv[2],L'"'))return 140;
        wchar_t executable[MAX_PATH];GetModuleFileNameW(nullptr,executable,MAX_PATH);
        return runDesktopCheck(executable,(L"--generated-private \""+std::wstring(argv[2])+L"\"").c_str());
    }
    if(argc>1&&!wcscmp(argv[1],L"--reload-after")) {
        wchar_t executable[MAX_PATH]={};GetModuleFileNameW(nullptr,executable,MAX_PATH);
        if(argc!=3||!awaitReloadPredecessor(argv[2],executable)) {
            MessageBoxW(nullptr,L"Reload stopped because the previous preview did not exit cleanly. Explorer remains available.",L"LiteStep preview",MB_OK|MB_ICONERROR);
            return 94;
        }
        std::wstring folder=executable;folder.resize(folder.find_last_of(L"\\")+1);
        FILE* log=nullptr;_wfreopen_s(&log,(folder+L"reload.log").c_str(),L"a",stdout);
        FILE* errors=nullptr;_wfreopen_s(&errors,(folder+L"reload-error.log").c_str(),L"a",stderr);
        reloadStartup=true;
        wchar_t mode[]=L"--preview-desktop";wchar_t* arguments[]={executable,mode};
        int result=runPreview(2,arguments);
        if(result) {
            wchar_t message[256];swprintf_s(message,L"The preview could not reload (code %d). Check step.rc and reload.log, then reopen the preview.",result);
            MessageBoxW(nullptr,message,L"LiteStep preview",MB_OK|MB_ICONERROR);
        }
        return result;
    }
    return runPreview(argc,argv);
}
