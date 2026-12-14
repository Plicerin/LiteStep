#include "Api.h"
#include "Displays.hpp"
#include "Messages.h"
#include "WindowMonitor.h"
#include "../nShared/TaskWindows.hpp"
#include "../nShared/TaskIcons/Fallback.hpp"

#include "../Headers/lsapi.h"
#include "../Headers/Macros.h"

#include <algorithm>
#include <assert.h>
#include <thread>
#include <unordered_map>

extern HWND gWindow;

// How often icons are allowed to be updated, in milliseconds.
#define MAX_UPDATE_FREQUENCY 100

// The messages that the Window Manager wants from the LS core
static const UINT sWMMessages[] = {
  LM_WINDOWCREATED, LM_WINDOWDESTROYED, LM_WINDOWREPLACED, LM_WINDOWREPLACING, LM_REDRAW, 0
};

static HICON sDefaultIcon;
static std::thread sInitThread;
static TaskIcons::Fallback sIconFallback;
static std::wstring sIconResolver;
static ULONG_PTR sIconSerial=0;


struct WindowData {
  HICON largeIcon=nullptr,smallIcon=nullptr,resolvedIcon=nullptr;
  ULONGLONG lastUpdateTime=0,retryAt=0;
  ULONG_PTR lifetime=++sIconSerial,request=0;
  DWORD pid=0,tid=0;
  unsigned retries=0,fallbackAttempts=0;
  bool updateDuringMaintenance=false,pending=false;
  WindowData()=default;
  WindowData(const WindowData&)=delete;
  ~WindowData(){if(largeIcon)DestroyIcon(largeIcon);if(smallIcon)DestroyIcon(smallIcon);if(resolvedIcon)DestroyIcon(resolvedIcon);}
  bool native()const{return largeIcon||smallIcon;}
};

typedef std::unordered_map<HWND, WindowData> WindowMap;

static WindowMap sWindowData;


static WindowData* Current(HWND window,ULONG_PTR request){
  auto it=sWindowData.find(window);
  if(it==sWindowData.end()||!it->second.pending||it->second.request!=request||!TaskIcons::identity(window,it->second.pid,it->second.tid))return nullptr;
  return &it->second;
}
static void CopyOwned(HICON& dest,HICON source){
  if(!source||source==sDefaultIcon)return;
  HICON copy=CopyIcon(source);if(!copy)return;
  if(dest)DestroyIcon(dest);dest=copy;
}
static void FinishIcons(HWND window,ULONG_PTR request){
  auto data=Current(window,request);if(!data)return;
  if(!data->largeIcon)CopyOwned(data->largeIcon,(HICON)GetClassLongPtr(window,GCLP_HICON));
  if(!data->smallIcon)CopyOwned(data->smallIcon,(HICON)GetClassLongPtr(window,GCLP_HICONSM));
  data->pending=false;
  if(!data->native()&&!data->fallbackAttempts)data->retryAt=GetTickCount64();
  SendMessage(gWindow,NCORE_WINDOW_ICON_CHANGED,(WPARAM)window,0);
}
static void CALLBACK Small2Callback(HWND w,UINT,ULONG_PTR token,LRESULT value){
  auto data=Current(w,token);if(!data)return;CopyOwned(data->smallIcon,(HICON)value);FinishIcons(w,token);
}
static void CALLBACK SmallCallback(HWND w,UINT,ULONG_PTR token,LRESULT value){
  auto data=Current(w,token);if(!data)return;
  if(value){CopyOwned(data->smallIcon,(HICON)value);FinishIcons(w,token);}
  else if(!SendMessageCallback(w,WM_GETICON,ICON_SMALL2,0,Small2Callback,token))FinishIcons(w,token);
}
static void CALLBACK BigCallback(HWND w,UINT,ULONG_PTR token,LRESULT value){
  auto data=Current(w,token);if(!data)return;CopyOwned(data->largeIcon,(HICON)value);
  if(!SendMessageCallback(w,WM_GETICON,ICON_SMALL,0,SmallCallback,token))FinishIcons(w,token);
}


static void UpdateWindowData(HWND window) {
  ULONGLONG time = GetTickCount64();
  WindowData &data = sWindowData[window];
  if(!data.tid)data.tid=GetWindowThreadProcessId(window,&data.pid);
  if (data.pending||time - data.lastUpdateTime < MAX_UPDATE_FREQUENCY) {
    data.updateDuringMaintenance = true;
    return;
  }
  data.lastUpdateTime = time;
  data.updateDuringMaintenance = false;
  data.pending=true;data.request=++sIconSerial;
  if(!SendMessageCallback(window,WM_GETICON,ICON_BIG,0,BigCallback,data.request))FinishIcons(window,data.request);
}


LRESULT WindowMonitor::HandleMessage(UINT message, WPARAM wParam, LPARAM) {
  switch (message) {
  case LM_REDRAW:
    UpdateWindowData((HWND)wParam);
    return 0;

  case LM_WINDOWCREATED:
    UpdateWindowData((HWND)wParam);
    return 0;

  case LM_WINDOWDESTROYED:
    sWindowData.erase((HWND)wParam);
    return 0;

  case LM_WINDOWREPLACED:
    UpdateWindowData((HWND)wParam);
    return 0;

  case LM_WINDOWREPLACING:
    sWindowData.erase((HWND)wParam);
    return 0;

  default:
    assert(false); // We should handle every message sent to us.
    return 0;
  }
}


void WindowMonitor::Start() {
  sDefaultIcon = LoadIcon(nullptr, IDI_APPLICATION);
  wchar_t modulePath[32768]{};HMODULE module=nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&sIconSerial),&module);
  GetModuleFileNameW(module,modulePath,_countof(modulePath));sIconResolver=modulePath;
  sIconResolver=sIconResolver.substr(0,sIconResolver.find_last_of(L"\\")+1)+L"task-icon-resolver.exe";
  SendMessage(GetLitestepWnd(), LM_REGISTERMESSAGE, (WPARAM)gWindow, (LPARAM)sWMMessages);
  SetTimer(gWindow, NCORE_TIMER_WINDOW_MAINTENANCE, 250, nullptr);

  HDESK desktop=GetThreadDesktop(GetCurrentThreadId());
  sInitThread = std::thread([desktop] () -> void {
    if(!SetThreadDesktop(desktop))return;
    EnumDesktopWindows(nullptr, (WNDENUMPROC) [] (HWND window, LPARAM) -> BOOL {
      if (IsTaskbarWindow(window)) {
        PostMessage(gWindow, LM_WINDOWCREATED, (WPARAM)window, 0);
      }
      return TRUE;
    }, 0);
  });
}


void WindowMonitor::Stop() {
  sInitThread.join();
  SendMessage(GetLitestepWnd(), LM_UNREGISTERMESSAGE, (WPARAM)gWindow, (LPARAM)sWMMessages);
  KillTimer(gWindow, NCORE_TIMER_WINDOW_MAINTENANCE);
  sIconFallback.stop();
  sWindowData.clear();
  // LoadIcon returns a shared system handle; only copied icons are owned.
  sDefaultIcon = nullptr;
}


void WindowMonitor::RunWindowMaintenance() {
  HICON resolved=nullptr;
  if(sIconFallback.poll(resolved)){
    auto it=sWindowData.find(sIconFallback.window);
    if(it!=sWindowData.end()&&it->second.lifetime==sIconFallback.token){
      if(resolved){if(it->second.resolvedIcon)DestroyIcon(it->second.resolvedIcon);it->second.resolvedIcon=resolved;resolved=nullptr;SendMessage(gWindow,NCORE_WINDOW_ICON_CHANGED,(WPARAM)it->first,0);}
      it->second.retryAt=GetTickCount64()+5000;
    }
    if(resolved)DestroyIcon(resolved);sIconFallback.stop();
  }
  for (WindowMap::iterator iter = sWindowData.begin(); iter != sWindowData.end();) {
    if (!IsTaskbarWindow(iter->first)||!TaskIcons::identity(iter->first,iter->second.pid,iter->second.tid)) {
      if(sIconFallback.window==iter->first)sIconFallback.stop();
      iter = sWindowData.erase(iter);
      continue;
    }

    auto& data=iter->second;ULONGLONG now=GetTickCount64();
    if(data.pending&&now-data.lastUpdateTime>=1000)FinishIcons(iter->first,data.request);
    if ((data.updateDuringMaintenance&&!data.pending) || (!data.native()&&!data.pending&&data.retries<3&&now-data.lastUpdateTime>=2000)) {
      iter->second.updateDuringMaintenance = false;
      ++data.retries;
      UpdateWindowData(iter->first);
    }
    if(!sIconFallback.busy()&&!data.native()&&!data.resolvedIcon&&!data.pending&&data.fallbackAttempts<3&&now>=data.retryAt){
      ++data.fallbackAttempts;data.retryAt=now+5000;
      sIconFallback.start(sIconResolver,iter->first,data.lifetime);
    }

    ++iter;
  }
}


EXPORT_CDECL(bool) IsTaskbarWindow(HWND window) {
  return TaskWindows::eligible(window);
}


EXPORT_CDECL(HICON) GetWindowIcon(HWND window, UINT32 size) {
  WindowMap::iterator iter = sWindowData.find(window);
  if (iter == sWindowData.end()) {
    if (IsTaskbarWindow(window)) {
      UpdateWindowData(window);
    }
    iter=sWindowData.find(window);
    if(iter==sWindowData.end())return sDefaultIcon;
  }
  if (size > 20 && iter->second.largeIcon != nullptr) {
    return iter->second.largeIcon;
  }
  if(iter->second.smallIcon)return iter->second.smallIcon;
  if(iter->second.largeIcon)return iter->second.largeIcon;
  return iter->second.resolvedIcon?iter->second.resolvedIcon:sDefaultIcon;
}
