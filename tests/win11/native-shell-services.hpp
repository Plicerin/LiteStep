#pragma once
#include "native-desktop-settings.hpp"
#include "native-background-settings.hpp"
#include "native-screen-capture.hpp"
#include "native-helper-process.hpp"
#include "capture-editor-broker.hpp"
#include "native-session-dialog.hpp"
#include "native-notifications.hpp"
#include <memory>
#include "desktop-resume.hpp"
static DesktopResumeRepair desktopResumeRepair;
template<class T> static T shellSymbol(HMODULE module,const char* name){return reinterpret_cast<T>(GetProcAddress(module,name));}
static HMODULE nativeShellApi=nullptr;
static DesktopSettings::Dialog desktopSettings;
static BackgroundSettings::Dialog backgroundSettings;
static ScreenCapture::Selector screenCapture;
static CaptureEditor::Broker captureEditorBroker;
static SessionAction::Dialog sessionDialog;
static constexpr UINT sessionDialogMessage=WM_APP+100,sessionResultMessage=WM_APP+101;
static bool sessionActionBusy=false;
struct SessionActionRequest {HWND owner;DWORD process;SessionAction::Action action;UINT_PTR token;std::wstring helper;};
struct SessionActionResult {HRESULT result;UINT_PTR token;};
static DWORD WINAPI sessionActionWorker(void* context){
    std::unique_ptr<SessionActionRequest> request(static_cast<SessionActionRequest*>(context));
    auto hr=NativeHelper::run(request->helper,std::wstring(L"--session-action ")+SessionAction::argument(request->action));DWORD pid=0;GetWindowThreadProcessId(request->owner,&pid);
    if(pid==request->process&&GetPropW(request->owner,L"LiteStep.NativeShellReady")){auto done=new SessionActionResult{hr,request->token};if(!PostMessageW(request->owner,sessionResultMessage,0,reinterpret_cast<LPARAM>(done)))delete done;}return 0;
}
static void requestSessionAction(SessionAction::Action action,UINT_PTR token){
    if(!SessionAction::valid(action)||sessionActionBusy){sessionDialog.completed(token,HRESULT_FROM_WIN32(ERROR_BUSY));return;}
    auto request=new SessionActionRequest{host,GetCurrentProcessId(),action,token,directory+L"native-shell-helper.exe"};
    HANDLE thread=CreateThread(nullptr,0,sessionActionWorker,request,0,nullptr);if(thread){sessionActionBusy=true;CloseHandle(thread);}else{auto error=SessionAction::lastError();delete request;sessionDialog.completed(token,error);}
}
static void __cdecl showNativeSessionAction(HWND,LPCWSTR value){auto action=SessionAction::parse(value);if(SessionAction::valid(action))PostMessageW(host,sessionDialogMessage,static_cast<WPARAM>(action),0);}
static unsigned nativeCaptureRequests=0;
static constexpr UINT screenCaptureMessage=WM_APP+98;
static void __cdecl showNativeCapture(HWND,LPCWSTR){PostMessageW(host,screenCaptureMessage,0,0);}
static constexpr UINT desktopSettingsMessage=WM_APP+94,shellOpenMessage=WM_APP+95,appearanceMessage=WM_APP+96,shellResultMessage=WM_APP+97;
static void __cdecl showNativeDesktopSettings(HWND,LPCWSTR){PostMessageW(host,desktopSettingsMessage,0,0);}
static void __cdecl openNativeExplorer(HWND,LPCWSTR){PostMessageW(host,shellOpenMessage,1,0);}
static void __cdecl openNativeWindowsSettings(HWND,LPCWSTR){PostMessageW(host,shellOpenMessage,2,0);}
static void __cdecl openNativeNotifications(HWND,LPCWSTR){PostMessageW(host,shellOpenMessage,4,0);}
static void __cdecl openNativeNotificationSettings(HWND,LPCWSTR){PostMessageW(host,shellOpenMessage,5,0);}
static void __cdecl reloadNativeAppearance(HWND,LPCWSTR){PostMessageW(host,appearanceMessage,0,0);}
static void startNativeShell(UINT action,const std::wstring& file={},UINT_PTR token=0);
static void requestNotificationButton(HWND,bool settings){PostMessageW(host,shellOpenMessage,settings?5:4,0);}
static void requestVolumeButton(HWND button,bool menu){if(menu)volumeDialog.menu(button);else volumeDialog.toggle(button);}
static void requestWorkspaceButton(HWND button,bool){workspaceDropdown.toggle(button);}
static void loadNativeShellTheme(){
    NativeRun::Theme theme;theme.load(shellSymbol<NativeRun::Theme::ReadString>(nativeShellApi,"GetRCStringW"),shellSymbol<NativeRun::Theme::ReadInt>(nativeShellApi,"GetRCIntW"));
    nativeRun.setTheme(theme);nativeCalendar.setTheme(theme);desktopSettings.setTheme(theme);backgroundSettings.setTheme(theme);screenCapture.setTheme(theme);
    screenCapture.setEditor([](const std::wstring& file,UINT_PTR token){startNativeShell(3,file,token);});
    sessionDialog.setTheme(theme);sessionDialog.setRequest(requestSessionAction);
    notificationButton.configure(theme,shellSymbol<NativeRun::Theme::ReadInt>(nativeShellApi,"GetRCIntW")(L"DesktopNotificationButtonWidth",0),requestNotificationButton);
    volumeButton.identity(L"Volume",L"\xE767",L"Volume\nRight-click for output and mixer");
    volumeButton.configure(theme,shellSymbol<NativeRun::Theme::ReadInt>(nativeShellApi,"GetRCIntW")(L"DesktopVolumeButtonWidth",0),requestVolumeButton);
    volumeDialog.setTheme(theme);
    workspaceButton.configure(theme,shellSymbol<NativeRun::Theme::ReadInt>(nativeShellApi,"GetRCIntW")(L"DesktopWorkspaceButtonWidth",0),requestWorkspaceButton);
    workspaceDropdown.setTheme(theme);workspaceDropdown.bind(workspaceSelector,WorkspaceUI::wakeSupervisor);
    volumeDialog.bind([]{return audioMedia.state();},[](int value){return audioMedia.setVolume(value);},[]{audioMedia.submit(DesktopAudioMedia::Action::Mute);},[](const wchar_t* page){startNativeShell(2,page);});
    previewTrayIconSize=shellSymbol<NativeRun::Theme::ReadInt>(nativeShellApi,"GetRCIntW")(L"SampleTrayIconSize",28);
}
#include "workspace-surface.hpp"
static bool followWindowsBackground(){
    if(WorkspaceSurface::currentId.empty())return false;
    struct Lock {HANDLE handle=nullptr;bool acquired=false;~Lock(){if(acquired)ReleaseMutex(handle);if(handle)CloseHandle(handle);}} lock;
    auto key=WorkspaceSurface::currentId;key.erase(std::remove(key.begin(),key.end(),L'-'),key.end());
    lock.handle=CreateMutexW(nullptr,FALSE,(L"Local\\LiteStepWorkspaceProfile-"+key).c_str());if(!lock.handle)return false;
    DWORD wait=WaitForSingleObject(lock.handle,3000);lock.acquired=wait==WAIT_OBJECT_0||wait==WAIT_ABANDONED;if(!lock.acquired)return false;
    try{
        auto folder=directory+L"..\\workspace-profiles";CreateDirectoryW(folder.c_str(),nullptr);
        auto path=folder+L"\\"+WorkspaceSurface::currentId+L".rc";
        auto text=GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES?L"":DesktopSettings::read(path);
        text=DesktopSettings::set(text,L"WallpaperSource",L"\"Windows\"");
        if(!DesktopSettings::write(path,text))return false;
        GUID guid={};auto id=L"{"+WorkspaceSurface::currentId+L"}";if(FAILED(CLSIDFromString(id.c_str(),&guid)))return false;
        COPYDATASTRUCT packet={WorkspaceSurface::Packet,sizeof(guid),&guid};return WorkspaceSurface::apply(&packet)!=0;
    }catch(...){return false;}
}
static void openBackgroundSettings(){
    if(!traySession){MessageBoxW(host,L"Start the real LiteStep desktop to change the Windows background.",L"Background",MB_OK);return;}
    startNativeShell(2,L"background");
}
static bool refreshNativeAppearance(){
    if(!nativeShellApi)return false;
    shellSymbol<void(__cdecl*)()>(nativeShellApi,"LSAPIReloadSettings")();
    auto read=shellSymbol<NativeRun::Theme::ReadString>(nativeShellApi,"GetRCStringW");
    wchar_t value[32768]={};read(L"DesktopPreviewWallpaper",value,L"",32768);desktopWallpaper=value;read(L"DesktopPreviewWallpaperStyle",value,L"10",32768);desktopWallpaperStyle=value;
    if(WorkspaceSurface::source==L"Windows")desktopWallpaper.clear();
    else if(!WorkspaceSurface::wallpaper.empty()){desktopWallpaper=WorkspaceSurface::wallpaper;desktopWallpaperStyle=WorkspaceSurface::wallpaperFit;}
    // Keep the desktop, hooks, tray service and keyboard registration alive.
    // Only visual module windows are refreshed through their existing contract.
    stopClockTrace();stopIconTrace();
    for(const wchar_t* cls:{L"LSnPopupMessageHandler",L"LSnLabelMessageHandler",L"LSnClockMessageHandler",L"LSnIconMessageHandler",L"LSnTrayMessageHandler"}){
        HWND target=FindWindowW(cls,nullptr);DWORD pid=0;GetWindowThreadProcessId(target,&pid);if(pid==GetCurrentProcessId())SendMessageW(target,LM_REFRESH,0,0);
    }
    if(deskWindow&&desktopSurfaceEnabled)SendMessageW(deskWindow,WM_SETTINGCHANGE,SPI_SETDESKWALLPAPER,0);
    bool ok=true;if(clockEnabled)ok=findClock(false)&&ok;if(labelEnabled)ok=findLabel(false)&&ok;
    if(trayEnabled){trayDrawable=findOwnedTraySurface();DWORD pid=0;GetWindowThreadProcessId(trayDrawable,&pid);ok=pid==GetCurrentProcessId()&&ok;}
    companionTaskbarAlwaysOnTop=shellSymbol<BOOL(__cdecl*)(LPCWSTR,BOOL)>(nativeShellApi,"GetRCBoolDefW")(L"DesktopPreviewTaskbarAlwaysOnTop",FALSE)!=FALSE;
    loadNativeShellTheme();syncPreviewTrayVisibility();
    auto generation=reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.AppearanceGeneration"));SetPropW(host,L"LiteStep.AppearanceGeneration",reinterpret_cast<HANDLE>(generation+1));
    return ok;
}
static void requestDesktopResume(){
    desktopResumeRepair.request(GetTickCount64());SetTimer(host,14,250,nullptr);
}
static void repairDesktopResume(){
    if(!desktopResumeRepair.ready(GetTickCount64()))return;
    bool ok=refreshNativeAppearance();
    if(ok&&keyboardEnabled){
        DWORD pid=0;GetWindowThreadProcessId(keyboardWindow,&pid);
        ok=pid==GetCurrentProcessId();
        if(ok)SendMessageW(keyboardWindow,LM_REFRESH,0,0);
    }
    if(ok){
        if(traySession&&sessionTrayReplay)sessionTrayReplay();
        syncAudioMedia();syncPreviewTrayVisibility();
        auto generation=reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.ResumeGeneration"));
        SetPropW(host,L"LiteStep.ResumeGeneration",reinterpret_cast<HANDLE>(generation+1));
        RemovePropW(host,L"LiteStep.ResumeRepairFailed");
        puts("Desktop wake repair completed; modules and shortcuts stayed in this session");
    }
    desktopResumeRepair.completed(ok,GetTickCount64());
    if(!desktopResumeRepair.pending){KillTimer(host,14);if(!ok){SetPropW(host,L"LiteStep.ResumeRepairFailed",reinterpret_cast<HANDLE>(1));puts("Desktop wake repair failed after three attempts");}}
}
static bool saveNativeDesktopSettings(const DesktopSettings::Draft& draft,std::wstring& error){
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\LiteStepAppearanceUpdate");if(!mutex){error=L"Settings are busy. Try again.";return false;}DWORD wait=WaitForSingleObject(mutex,0);if(wait!=WAIT_OBJECT_0&&wait!=WAIT_ABANDONED){CloseHandle(mutex);error=L"Another appearance update is running.";return false;}
    std::map<std::wstring,std::wstring> before;bool changed=false,ok=false;
    try{
        auto path=directory+L"step.rc";before[path]=DesktopSettings::read(path);if(traySession)before[directory+L"tray-session.rc"]=DesktopSettings::read(directory+L"tray-session.rc");
        for(auto& file:before)if(!DesktopSettings::validate(draft,file.second,error))throw std::runtime_error("validation");
        for(auto& file:before){CopyFileW(file.first.c_str(),(file.first+L".before-desktop-settings").c_str(),FALSE);changed=true;if(!DesktopSettings::write(file.first,DesktopSettings::apply(file.second,draft)))throw std::runtime_error("Could not save desktop settings.");}
        if(!refreshNativeAppearance())throw std::runtime_error("A desktop component did not refresh.");ok=true;
    }catch(const std::exception& e){if(error.empty())error=winrt::to_hstring(e.what()).c_str();if(changed){bool restored=true;for(auto& file:before)restored=DesktopSettings::write(file.first,file.second)&&restored;refreshNativeAppearance();error+=restored?L" Previous settings were restored.":L" Settings recovery was incomplete; use the saved backups.";}}
    ReleaseMutex(mutex);CloseHandle(mutex);return ok;
}
static bool openNativeDesktopSettings(){
    desktopSettings.setBackground(openBackgroundSettings);
    try{return desktopSettings.open(DesktopSettings::read(directory+L"step.rc"),saveNativeDesktopSettings);}catch(const std::exception& e){auto error=winrt::to_hstring(e.what());MessageBoxW(host,error.c_str(),L"Desktop settings",MB_OK|MB_ICONERROR);return false;}
}
// Run shell activation away from the module UI thread: Windows may wait for an
// application server. No scripts, console, shell replacement or session stop.
#include "notification-dismissal.hpp"
static NotificationDismissal notificationDismissal;
static bool notificationClosing=false;
struct NativeShellRequest {HWND owner;DWORD process;UINT action;std::wstring file;UINT_PTR token;HWND invoker;};
struct NativeShellResult {UINT action;HRESULT result;UINT_PTR token;bool shown=false,dismissOnly=false;};
static bool nativeShellBusy[6]={};
static bool nativeShellCheck=false;
static unsigned nativeShellActionCount[6]={};
static bool nativeSettingsPending=false;
static ULONGLONG nativeSettingsDeadline=0;
static UINT nativePendingAction=2;static std::wstring nativePendingFile;static UINT_PTR nativePendingToken=0;
static DWORD WINAPI nativeShellWorker(void* context){
    std::unique_ptr<NativeShellRequest> request(static_cast<NativeShellRequest*>(context));HRESULT apartment=CoInitializeEx(nullptr,request->action==4?COINIT_MULTITHREADED:COINIT_APARTMENTTHREADED);HRESULT result=E_FAIL;
    bool shown=false, dismissOnly=request->action==4&&request->file==L"dismiss";
    if(request->action==1){wchar_t windows[MAX_PATH];GetWindowsDirectoryW(windows,MAX_PATH);std::wstring exe=std::wstring(windows)+L"\\explorer.exe";SHELLEXECUTEINFOW info={sizeof(info)};info.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;info.lpFile=exe.c_str();info.lpParameters=L"shell:MyComputerFolder";info.nShow=SW_SHOWNORMAL;result=ShellExecuteExW(&info)?S_OK:HRESULT_FROM_WIN32(GetLastError());}
    else if(request->action==3)result=captureEditorBroker.open(directory+L"native-shell-helper.exe",request->file);
    else if(request->action==4)result=FAILED(apartment)?apartment:NativeNotifications::toggle(request->invoker,dismissOnly,&shown);
    else if(request->action==5)result=NativeHelper::run(directory+L"native-shell-helper.exe",L"--settings-notifications");
    else result=NativeHelper::run(directory+L"native-shell-helper.exe",request->file==L"bluetooth"?L"--settings-bluetooth":request->file==L"background"?L"--settings-background":request->file==L"sound"?L"--settings-sound":request->file==L"mixer"?L"--settings-mixer":L"--settings");
    if(SUCCEEDED(apartment))CoUninitialize();DWORD pid=0;GetWindowThreadProcessId(request->owner,&pid);
    if(pid==request->process&&GetPropW(request->owner,L"LiteStep.NativeShellReady")){auto done=new NativeShellResult{request->action,result,request->token,shown,dismissOnly};if(!PostMessageW(request->owner,shellResultMessage,0,reinterpret_cast<LPARAM>(done)))delete done;}return 0;
}
static void startNativeShell(UINT action,const std::wstring& file,UINT_PTR token){
    if(nativeShellCheck&&isolatedDesktop()&&(action==1||action==2||action==4||action==5)){++nativeShellActionCount[action];return;}
    if(action<1||action>5)return;
    const bool dismissOnly=action==4&&file==L"dismiss";
    if(nativeShellBusy[action]||(action>=2&&nativeSettingsPending&&!dismissOnly)){if(action==3)screenCapture.editorFinished(token,HRESULT_FROM_WIN32(ERROR_BUSY));return;}
    if(traySession&&action>=2&&!dismissOnly){
        auto result=sessionAppRuntime.start();
        if(FAILED(result)){if(action==3){screenCapture.editorFinished(token,result);return;}wchar_t message[240];swprintf_s(message,L"Windows app support could not start (0x%08X). LiteStep is still running.",static_cast<unsigned>(result));MessageBoxW(nullptr,message,L"LiteStep",MB_OK|MB_ICONERROR);return;}
        SetPropW(host,L"LiteStep.AppRuntimePid",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(sessionAppRuntime.id())));
        if(GetPropW(host,L"LiteStep.AppRuntimeReady")!=reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(sessionAppRuntime.id()))){
            nativeSettingsPending=true;nativePendingAction=action;nativePendingFile=file;nativePendingToken=token;nativeSettingsDeadline=GetTickCount64()+10000;SetTimer(host,12,100,nullptr);return;
        }
    }
    HWND invoker=notificationButton.handle();if(!IsWindowVisible(invoker))invoker=labelWindow;
    if(action==4&&IsWindowVisible(invoker)){
        // The wallpaper returns MA_NOACTIVATE. On an intentional desktop
        // press use the same focus handoff as the working bell. Never take
        // foreground back from an external window the user just selected.
        if(!dismissOnly||notificationDismissal.desktopPress)SetForegroundWindow(invoker);
    }
    auto request=new NativeShellRequest{host,GetCurrentProcessId(),action,file,token,invoker};HANDLE thread=CreateThread(nullptr,0,nativeShellWorker,request,0,nullptr);if(thread){if(action==4)notificationClosing=dismissOnly;nativeShellBusy[action]=true;CloseHandle(thread);}else{auto error=HRESULT_FROM_WIN32(GetLastError());delete request;if(dismissOnly)return;if(action==3)screenCapture.editorFinished(token,error);else MessageBoxW(host,L"Windows could not start the requested action.",L"LiteStep",MB_OK|MB_ICONERROR);}
}
static void continueNativeSettings(){
    if(!nativeSettingsPending){KillTimer(host,12);return;}
    auto expected=reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(sessionAppRuntime.id()));
    if(expected&&GetPropW(host,L"LiteStep.AppRuntimeReady")==expected){nativeSettingsPending=false;KillTimer(host,12);startNativeShell(nativePendingAction,nativePendingFile,nativePendingToken);return;}
    auto error=reinterpret_cast<UINT_PTR>(GetPropW(host,L"LiteStep.AppRuntimeError"));
    if(error||GetTickCount64()>=nativeSettingsDeadline||!sessionAppRuntime.alive()){
        nativeSettingsPending=false;KillTimer(host,12);RemovePropW(host,L"LiteStep.AppRuntimeError");
        if(nativePendingAction==3){screenCapture.editorFinished(nativePendingToken,HRESULT_FROM_WIN32(error?DWORD(error):ERROR_TIMEOUT));return;}
        MessageBoxW(nullptr,error==ERROR_BUSY?L"Close File Explorer windows from the previous desktop, then try Windows Settings again. LiteStep is still running.":L"Windows app support did not become ready. Try opening Settings again. LiteStep is still running.",L"LiteStep",MB_OK|MB_ICONERROR);
    }
}
