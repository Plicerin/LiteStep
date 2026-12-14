#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <initializer_list>
#pragma comment(lib,"dwmapi.lib")

// Shared by nCore discovery and nTask interaction. Window ownership, not process
// identity, determines a task: two independent documents keep separate buttons.
namespace TaskWindows {
struct Identity {
  HWND window; DWORD process,thread;
  explicit Identity(HWND w=nullptr):window(w),process(0),thread(GetWindowThreadProcessId(w,&process)){}
  bool alive()const{DWORD pid=0;return window&&thread&&IsWindow(window)&&GetWindowThreadProcessId(window,&pid)==thread&&pid==process;}
};
inline bool cloaked(HWND w){DWORD value=0;return SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&value,sizeof(value)))&&value!=0;}
inline bool eligible(HWND w){
  if(!IsWindow(w)||!IsWindowVisible(w)||cloaked(w))return false;
  LONG_PTR style=GetWindowLongPtrW(w,GWL_STYLE),ex=GetWindowLongPtrW(w,GWL_EXSTYLE);
  if(style&WS_CHILD)return false;
  wchar_t name[128]={};GetClassNameW(w,name,128);
  for(auto shell:{L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd"})if(!lstrcmpW(name,shell))return false;
  if(ex&WS_EX_APPWINDOW)return true;
  return !(ex&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE))&&!GetWindow(w,GW_OWNER);
}
inline HWND representative(HWND w){
  w=GetAncestor(w,GA_ROOT);
  for(int i=0;w&&i<64;++i){if(eligible(w))return w;HWND owner=GetWindow(w,GW_OWNER);if(owner==w)break;w=owner;}
  return nullptr;
}
inline bool ownedBy(HWND w,HWND root){
  for(int i=0;w&&i<64;++i){if(w==root)return true;HWND next=GetWindow(w,GW_OWNER);if(next==w)break;w=next;}return false;
}
inline HWND activationTarget(HWND root){
  HWND current=root;
  for(int i=0;i<64;++i){HWND next=GetLastActivePopup(current);if(!next||next==current||!ownedBy(next,root))break;
    if(IsWindowVisible(next)&&!cloaked(next)){current=next;if(IsWindowEnabled(current))return current;}else break;
  }
  return current;
}
inline bool active(HWND root,HWND foreground){return representative(foreground)==root;}
inline bool allowed(HWND root,UINT command){
  if(!IsWindow(root))return false;
  HWND target=activationTarget(root);LONG_PTR style=GetWindowLongPtrW(root,GWL_STYLE);
  if(command==SC_CLOSE){HMENU menu=GetSystemMenu(target,FALSE);UINT state=menu?GetMenuState(menu,SC_CLOSE,MF_BYCOMMAND):0;
    return IsWindowEnabled(target)&&(style&WS_SYSMENU)&&state!=UINT(-1)&&!(state&(MF_DISABLED|MF_GRAYED));}
  if(command==SC_RESTORE)return IsIconic(root)||IsZoomed(root);
  if(!IsWindowEnabled(root))return false;
  if(command==SC_MINIMIZE)return (style&WS_MINIMIZEBOX)&&!IsIconic(root);
  if(command==SC_MAXIMIZE)return (style&WS_MAXIMIZEBOX)&&!IsZoomed(root);
  return false;
}
inline void activate(HWND root){
  if(!IsWindow(root))return;
  if(IsIconic(root))ShowWindowAsync(root,SW_RESTORE);
  HWND target=activationTarget(root);if(IsIconic(target))ShowWindowAsync(target,SW_RESTORE);
  SetForegroundWindow(target);
}
inline bool command(const Identity& identity,UINT value){
  if(!identity.alive()||!allowed(identity.window,value))return false;
  HWND root=identity.window;
  if(value==SC_RESTORE){ShowWindowAsync(root,SW_RESTORE);activate(root);return true;}
  HWND target=value==SC_CLOSE?activationTarget(root):root;
  return PostMessageW(target,WM_SYSCOMMAND,value,0)!=FALSE;
}
inline bool shouldMinimize(HWND root,HWND foreground){
  return !IsIconic(root)&&active(root,foreground)&&allowed(root,SC_MINIMIZE);
}
// A shell click can temporarily clear the foreground window even after
// MA_NOACTIVATE. Preserve its identity before activation, not a shell-hook cache.
class ClickActivation {
  Identity previous;
  ULONGLONG captured=0;
public:
  void clear(){previous=Identity();captured=0;}
  void begin(HWND foreground){previous=Identity(foreground);captured=GetTickCount64();}
  void press(HWND foreground,HWND taskbar=nullptr){if(foreground&&foreground!=taskbar)begin(foreground);}
  HWND take(HWND foreground,HWND taskbar){
    HWND result=foreground;
    if((!foreground||foreground==taskbar)&&captured&&GetTickCount64()-captured<=15000&&previous.alive())result=previous.window;
    clear();return result;
  }
};
inline void select(HWND root,HWND foreground=GetForegroundWindow()){
  Identity identity(root);if(!identity.alive())return;
  if(shouldMinimize(root,foreground))command(identity,SC_MINIMIZE);
  else activate(root);
}
}
