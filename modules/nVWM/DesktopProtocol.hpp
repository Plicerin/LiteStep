// Shared by native nVWM and the nTask patch. Values contain no pointers or shared memory.
#pragma once
#include <windows.h>
namespace VWMDesktop {
constexpr wchar_t endpointClass[]=L"LiteStepVWMEvents";
constexpr wchar_t readyProperty[]=L"LiteStep.nVWM.Ready.1";
constexpr wchar_t currentProperty[]=L"LiteStep.nVWM.Current.1";
constexpr wchar_t countProperty[]=L"LiteStep.nVWM.Count.1";
enum Command {Select=1,Next,Previous,MoveActive,MoveActiveNext,MoveActivePrevious};
inline UINT commandMessage(){return RegisterWindowMessageW(L"LiteStep.nVWM.Command.1");}
struct State {HWND endpoint=nullptr;int current=0,count=0;};
inline State read(const wchar_t* channel){
    State state;auto window=FindWindowExW(HWND_MESSAGE,nullptr,endpointClass,channel);
    if(!window||!GetPropW(window,readyProperty))return state;
    int count=static_cast<int>(reinterpret_cast<UINT_PTR>(GetPropW(window,countProperty)));
    int active=static_cast<int>(reinterpret_cast<UINT_PTR>(GetPropW(window,currentProperty)));
    if(count<2||count>32||active<1||active>count)return state;
    state.endpoint=window;state.current=active;state.count=count;return state;
}
inline bool post(const State& state,Command command,int desktop=0){
    return state.endpoint&&PostMessageW(state.endpoint,commandMessage(),command,desktop)!=FALSE;
}
}
