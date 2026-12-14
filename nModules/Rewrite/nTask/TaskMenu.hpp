#pragma once
#include "../nShared/TaskWindows.hpp"
#include <atomic>
#include <memory>
#include <thread>

// Own the menu rather than borrowing/mutating another application's HMENU.
// The worker captures only identity/state, never a TaskButton pointer.
class TaskMenu {
  struct State {
    TaskWindows::Identity target;
    std::atomic<bool> cancelled{false};
    std::atomic<HWND> owner{nullptr};
    explicit State(HWND w):target(w){}
  };
  std::shared_ptr<State> state;
  std::thread worker;
  static void CALLBACK tick(HWND owner,UINT,UINT_PTR,DWORD){
    auto s=reinterpret_cast<State*>(GetWindowLongPtrW(owner,GWLP_USERDATA));
    if(s&&(s->cancelled.load()||!s->target.alive()))EndMenu();
  }
public:
  static HMENU create(HWND target){
    HMENU menu=CreatePopupMenu();if(!menu)return nullptr;
    for(auto item:{std::pair<UINT,const wchar_t*>{SC_RESTORE,L"Restore"},{SC_MINIMIZE,L"Minimize"},{SC_MAXIMIZE,L"Maximize"},{SC_CLOSE,L"Close"}}){
      if(item.first==SC_CLOSE)AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
      AppendMenuW(menu,MF_STRING|(TaskWindows::allowed(target,item.first)?MF_ENABLED:MF_GRAYED),item.first,item.second);
    }
    return menu;
  }
  ~TaskMenu(){cancel();}
  void cancel(){
    if(state){state->cancelled=true;HWND owner=state->owner.load();if(owner)PostMessageW(owner,WM_CANCELMODE,0,0);}
    if(worker.joinable())worker.join();state.reset();
  }
  void show(HWND target,POINT point){
    cancel();state=std::make_shared<State>(target);auto s=state;
    HDESK desktop=GetThreadDesktop(GetCurrentThreadId());
    worker=std::thread([s,point,desktop](){
      if(!SetThreadDesktop(desktop))return;
      if(!s->target.alive()||s->cancelled)return;
      HMENU menu=create(s->target.window);if(!menu)return;
      HWND previous=GetForegroundWindow();
      HWND owner=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"LiteStep task actions",WS_POPUP,point.x,point.y,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
      if(owner){
        SetWindowLongPtrW(owner,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s.get()));s->owner=owner;
        SetPropW(owner,L"LiteStep.TaskMenu.Target",targetFrom(s));
        if(!s->cancelled&&s->target.alive()){
          SetTimer(owner,1,100,tick);SetForegroundWindow(owner);
          UINT action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,point.x,point.y,0,owner,nullptr);
          KillTimer(owner,1);
          if(action&&!s->cancelled)TaskWindows::command(s->target,action);
          if(!action&&GetForegroundWindow()==owner&&IsWindow(previous))SetForegroundWindow(previous);
        }
        s->owner=nullptr;RemovePropW(owner,L"LiteStep.TaskMenu.Target");DestroyWindow(owner);
      }
      DestroyMenu(menu);
    });
  }
private:
  static HWND targetFrom(const std::shared_ptr<State>& s){return s->target.window;}
};
