#include "../../modules/WindowStateProperty.hpp"
#pragma once
#include <map>
#include "taskbar-companion.hpp"
#include "taskbar-anchor.hpp"
#include "tray-surface.hpp"
#include "system-monitor.hpp"
#include "notification-button.hpp"
#include "native-workspace-selector.hpp"
static Notifications::Button notificationButton;
static Notifications::Button volumeButton;
static Notifications::Button workspaceButton;
static WorkspaceUI::State workspaceSelector;
static WorkspaceUI::Dropdown workspaceDropdown;
static SystemMonitor::Panel systemMonitor;
static bool trayEnabled=false,trayAdded=false,trayVerified=false;
static HWND trayNotifyWindow=nullptr,trayDrawable=nullptr;
static LSNOTIFYICONDATAW previewTrayIcon={};
static unsigned trayClicks=0;
static int previewTrayIconSize=28;
static bool trayFollowTaskbar=false;
static bool companionTaskbarAlwaysOnTop=true;
static bool trayOverflowCheck=false;
static bool clockFollowTaskbar=false;
static bool clockInTrayHeader=false;
static std::wstring suiteTaskbarExecutable;
static void syncPreviewTrayVisibility() {
    if(!trayFollowTaskbar||!IsWindow(trayDrawable))return;
    static HWND pane=nullptr;
    pane=findTaskbarAnchor(suiteTaskbarExecutable,MonitorFromWindow(trayDrawable,MONITOR_DEFAULTTONEAREST),pane);
    // Rewrite nCore lowers its taskbar during fullscreen applications. The legacy
    // tray and docked clock must follow it; only change our own module windows.
    bool visible=taskbarCompanionsVisible(pane,companionTaskbarAlwaysOnTop);
    syncTaskbarCompanion(trayDrawable,pane,visible,companionTaskbarAlwaysOnTop);
    if(fiveSimpleLeftPanel||labelFollowTaskbar)syncTaskbarCompanion(labelWindow,pane,visible,companionTaskbarAlwaysOnTop);
    bool monitorVisible=systemMonitor.sync(pane,visible);
    syncTaskbarCompanion(systemMonitor.handle(),pane,monitorVisible,companionTaskbarAlwaysOnTop);
    if(clockFollowTaskbar)syncTaskbarCompanion(clockWindow,pane,visible,companionTaskbarAlwaysOnTop);
    bool notificationsVisible=notificationButton.sync(clockWindow,visible&&clockFollowTaskbar,volumeButton.enabled()||workspaceButton.enabled()?nullptr:trayDrawable,previewTrayIconSize);
    bool volumeVisible=volumeButton.sync(notificationsVisible?notificationButton.handle():clockWindow,visible&&clockFollowTaskbar);
    auto workspaceLabel=workspaceSelector.label();
    workspaceButton.identity(L"Workspaces",L"\xE7C4",workspaceSelector.available()?workspaceLabel+L"\nSwitch Windows desktop":L"Windows workspaces unavailable. Try again shortly.");
    bool workspaceVisible=workspaceButton.sync(volumeVisible?volumeButton.handle():notificationsVisible?notificationButton.handle():clockWindow,visible&&clockFollowTaskbar);
    syncTaskbarCompanion(workspaceButton.handle(),trayDrawable,workspaceVisible,companionTaskbarAlwaysOnTop);
    LiteStepWindowState::set(workspaceButton.handle(),L"LiteStep.CompanionLayer",reinterpret_cast<HANDLE>(INT_PTR(companionTaskbarAlwaysOnTop?2:1)));
    if(!workspaceVisible&&workspaceDropdown.handle())workspaceDropdown.close();
    syncTaskbarCompanion(volumeButton.handle(),trayDrawable,volumeVisible,companionTaskbarAlwaysOnTop);
    LiteStepWindowState::set(volumeButton.handle(),L"LiteStep.CompanionLayer",reinterpret_cast<HANDLE>(INT_PTR(companionTaskbarAlwaysOnTop?2:1)));
    // Centering may overlap unused tray padding. Anchor above the actual
    // top-level tray surface; Rewrite's taskbar pane may be a child window,
    // which cannot establish the new native button's top-level z-order.
    syncTaskbarCompanion(notificationButton.handle(),trayDrawable,notificationsVisible,companionTaskbarAlwaysOnTop);
    LiteStepWindowState::set(notificationButton.handle(),L"LiteStep.CompanionLayer",reinterpret_cast<HANDLE>(INT_PTR(companionTaskbarAlwaysOnTop?2:1)));
    if(clockInTrayHeader){
        alignTrayHeader(clockWindow,trayDrawable);
        syncTaskbarCompanion(clockWindow,trayDrawable,visible,companionTaskbarAlwaysOnTop);
    }
}
static std::map<UINT,std::vector<HWND>> moduleListeners;
static constexpr UINT previewTrayCallback=WM_APP+42;
static void registerModuleMessages(HWND target,const UINT* messages) {
    for(int i=0;messages&&i<128&&messages[i];++i) {
        auto& targets=moduleListeners[messages[i]];
        if(std::find(targets.begin(),targets.end(),target)==targets.end())targets.push_back(target);
    }
}
static void unregisterModuleMessages(HWND target) {
    for(auto& entry:moduleListeners) {
        auto& targets=entry.second;targets.erase(std::remove(targets.begin(),targets.end(),target),targets.end());
    }
}
static LRESULT trayDispatch(UINT message,WPARAM w,LPARAM l) {
    LRESULT result=0;auto targets=moduleListeners[message];
    for(HWND target:targets)if(IsWindow(target))result=SendMessageW(target,message,w,l);
    return result;
}
static void addPreviewTrayIcon(HWND owner) {
    previewTrayIcon.cbSize=sizeof(previewTrayIcon);previewTrayIcon.hWnd=owner;previewTrayIcon.uID=1;
    previewTrayIcon.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;previewTrayIcon.uCallbackMessage=previewTrayCallback;
    previewTrayIcon.hIcon=LoadIconW(nullptr,IDI_INFORMATION);
    wcscpy_s(previewTrayIcon.szTip,L"LiteStep test tray icon - Explorer owns application notifications");
    trayDispatch(LM_SYSTRAYW,NIM_ADD,reinterpret_cast<LPARAM>(&previewTrayIcon));trayAdded=true;
    if(trayOverflowCheck){
        for(UINT id=2;id<=21;++id){auto extra=previewTrayIcon;extra.uID=id;extra.hIcon=LoadIconW(nullptr,IDI_WARNING);trayDispatch(LM_SYSTRAYW,NIM_ADD,reinterpret_cast<LPARAM>(&extra));}
    }
}
static bool verifyPreviewTray(HWND owner) {
    SYSTRAYINFOEVENT request={};request.cbSize=sizeof(request);request.dwEvent=TRAYEVENT_GETICONSIZE;request.hWnd=owner;request.uID=1;
    LRESULT size=0;auto accepted=trayDispatch(LM_SYSTRAYINFOEVENT,reinterpret_cast<WPARAM>(&request),reinterpret_cast<LPARAM>(&size));
    trayDrawable=findOwnedTraySurface();DWORD pid=0;GetWindowThreadProcessId(trayDrawable,&pid);
    trayVerified=accepted&&LOWORD(size)==previewTrayIconSize&&HIWORD(size)==previewTrayIconSize&&pid==GetCurrentProcessId()&&IsWindowVisible(trayDrawable);
    printf("Integrated tray ready=%d; sample icon=%u x %u\n",trayVerified,LOWORD(size),HIWORD(size));return trayVerified;
}
static void removePreviewTrayIcon() {
    if(trayAdded)trayDispatch(LM_SYSTRAYW,NIM_DELETE,reinterpret_cast<LPARAM>(&previewTrayIcon));
    if(trayAdded&&trayOverflowCheck){for(UINT id=2;id<=21;++id){auto extra=previewTrayIcon;extra.uID=id;trayDispatch(LM_SYSTRAYW,NIM_DELETE,reinterpret_cast<LPARAM>(&extra));}}
    trayAdded=false;
}
