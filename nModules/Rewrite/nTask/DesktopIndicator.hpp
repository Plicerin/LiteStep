#pragma once
#include "DesktopProtocol.hpp"
#include "../nCoreApi/Core.h"
#include "../nCoreApi/IStringMap.hpp"
#include <string>
#include <strsafe.h>

// Skin typography is the fallback; the indicator has no icon and centers its label.
class DesktopTextDefaults:public IStringMap {
  const ISettingsReader* button;
public:
  explicit DesktopTextDefaults(const ISettingsReader* source):button(source){}
  bool APICALL Get(LPCWSTR key,LPWSTR buffer,size_t size)const override {
    LPCWSTR value=nullptr;
    if(!_wcsicmp(key,L"TextAlign"))value=L"center";
    else if(!_wcsicmp(key,L"TextOffsetLeft")||!_wcsicmp(key,L"TextOffsetRight"))value=L"4dip";
    if(value)return SUCCEEDED(StringCchCopyW(buffer,size,value));
    return button->GetString(key,buffer,size,L"");
  }
};
class DesktopIndicator:public IMessageHandler {
  IPane* pane=nullptr;
  IDiscardablePainter* text=nullptr;
  VWMDesktop::State state;
  wchar_t channel[128]={};
  bool enabled;
public:
  NLENGTH width;
  DesktopIndicator(IPane* parent,IDiscardablePainter* background,const ISettingsReader* reader,
      const ISettingsReader* button,LPCWSTR prefix):enabled(reader->GetBool(L"DesktopIndicator",true)) {
    reader->GetString(L"VWMChannel",channel,_countof(channel),L"LiteStep");
    width=reader->GetLength(L"DesktopWidth",NLENGTH(0,0,76));
    DesktopTextDefaults defaults(button);
    auto settings=nCore::CreateSettingsReader((std::wstring(prefix)+L"Desktop").c_str(),&defaults);
    text=nCore::CreateTextPainter(settings,gButtonStates,gNumButtonStates);settings->Discard();
    PaneInitData init={};init.cbSize=sizeof(init);init.messageHandler=this;
    IPainter* painters[]={background,text};init.painters=painters;init.numPainters=2;
    init.states=gButtonStates;init.numStates=gNumButtonStates;
    pane=parent->CreateChild(&init);pane->Hide();
  }
  ~DesktopIndicator(){pane->Discard();text->Discard();}
  bool visible()const{return enabled&&state.endpoint;}
  int current()const{return visible()?state.current:0;}
  bool refresh(){
    bool was=visible();auto next=enabled?VWMDesktop::read(channel):VWMDesktop::State();
    bool changed=state.current!=next.current||state.count!=next.count||state.endpoint!=next.endpoint;
    state=next;
    if(changed){
      if(visible()){
        auto label=std::to_wstring(state.current)+L" / "+std::to_wstring(state.count);
        pane->SetText(label.c_str());pane->Show();
      }else pane->Hide();
    }
    return was!=visible();
  }
  void position(const NRECT& rect){pane->Position(&rect);}
  LRESULT APICALL HandleMessage(HWND,UINT msg,WPARAM,LPARAM,NPARAM)override {
    if(msg==WM_MOUSEMOVE)pane->ActivateState(5);
    else if(msg==WM_MOUSELEAVE)pane->ClearState(5);
    else if(msg==WM_LBUTTONUP)VWMDesktop::post(state,VWMDesktop::Next);
    else if(msg==WM_RBUTTONUP)VWMDesktop::post(state,VWMDesktop::Previous);
    return 0;
  }
};
