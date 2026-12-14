#pragma once
#include <functional>
#include "native-shell-dialog.hpp"
#include "desktop-audio-media.hpp"
namespace VolumeUI {
class Dialog:public ShellUI::Dialog {
    enum {Output=201,Level,Slider,Mute,Devices,Mixer,Status};
    HWND anchor_=nullptr;int requested_=-1;ULONGLONG requestedAt_=0;
    std::function<DesktopAudioMedia::State()> read_;
    std::function<bool(int)> volume_;
    std::function<void()> mute_;
    std::function<void(const wchar_t*)> settings_;
    void text(int id,const std::wstring& value){wchar_t old[512]={};GetDlgItemTextW(window,id,old,512);if(value!=old)SetDlgItemTextW(window,id,value.c_str());}
    void update(){
        if(!window||!read_)return;auto state=read_();bool available=state.volume>=0;
        text(Output,state.output.empty()?L"Audio output":state.output);
        EnableWindow(GetDlgItem(window,Slider),available);EnableWindow(GetDlgItem(window,Mute),available);
        if(!available)requested_=-1;
        if(requested_>=0&&(state.volume==requested_||GetTickCount64()-requestedAt_>1500))requested_=-1;
        int level=requested_>=0?requested_:state.volume;
        text(Level,available?(std::to_wstring(level)+L"%"+(state.muted?L" \u00b7 Muted":L"")):L"Unavailable");
        text(Mute,state.muted?L"Unmute":L"Mute");
        if(GetCapture()!=GetDlgItem(window,Slider)&&requested_<0)SendDlgItemMessageW(window,Slider,TBM_SETPOS,TRUE,(std::max)(0,level));
    }
    void requestVolume(){
        int value=static_cast<int>(SendDlgItemMessageW(window,Slider,TBM_GETPOS,0,0));
        if(volume_&&volume_(value)){requested_=value;requestedAt_=GetTickCount64();text(Status,L"");text(Level,std::to_wstring(value)+L"%");}
        else text(Status,L"Volume control is unavailable. Try Sound settings.");
    }
protected:
    DWORD windowStyle()const override{return WS_POPUP|WS_BORDER|WS_CLIPCHILDREN;}
    DWORD extendedStyle()const override{return WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT;}
    void initialize()override{
        control(L"STATIC",L"Audio output",Output,SS_NOPREFIX|SS_ENDELLIPSIS);
        control(L"STATIC",L"",Level,SS_NOPREFIX);
        control(TRACKBAR_CLASSW,L"Output volume",Slider,WS_TABSTOP|TBS_HORZ|TBS_NOTICKS);
        SendDlgItemMessageW(window,Slider,TBM_SETRANGE,TRUE,MAKELPARAM(0,100));
        SendDlgItemMessageW(window,Slider,TBM_SETPAGESIZE,0,5);
        control(L"BUTTON",L"Mute",Mute,WS_TABSTOP);
        control(L"BUTTON",L"Choose output\u2026",Devices,WS_TABSTOP);
        control(L"BUTTON",L"Volume mixer",Mixer,WS_TABSTOP);
        control(L"STATIC",L"",Status,SS_NOPREFIX);
        SetTimer(window,1,250,nullptr);update();
    }
    void layout()override{size(360,200);place(Output,18,16,324,24);place(Level,18,48,220,24);place(Mute,262,43,80,32);place(Slider,14,83,332,32);place(Devices,18,126,157,34);place(Mixer,185,126,157,34);place(Status,18,170,324,24);}
    bool command(int id,int)override{
        if(id==Mute){if(mute_)mute_();return true;}
        if(id==Devices||id==Mixer){close();if(settings_)settings_(id==Mixer?L"mixer":L"sound");return true;}
        return false;
    }
    INT_PTR message(UINT message,WPARAM w,LPARAM l)override{
        if(message==WM_TIMER&&w==1){update();return TRUE;}
        if(message==WM_HSCROLL&&reinterpret_cast<HWND>(l)==GetDlgItem(window,Slider)){requestVolume();return TRUE;}
        // The speaker keeps the popup alive until its click handler toggles it.
        // Other activation changes dismiss without activating a work window.
        if(message==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE&&reinterpret_cast<HWND>(l)!=anchor_){close();return TRUE;}
        return FALSE;
    }
public:
    void bind(std::function<DesktopAudioMedia::State()> read,std::function<bool(int)> volume,std::function<void()> mute,std::function<void(const wchar_t*)> settings){read_=std::move(read);volume_=std::move(volume);mute_=std::move(mute);settings_=std::move(settings);}
    void toggle(HWND anchor){if(window){close();return;}anchor_=anchor;requested_=-1;RECT r={};GetWindowRect(anchor,&r);show(L"Volume \u2014 LiteStep",&r);}
    void menu(HWND anchor){
        close();HMENU menu=CreatePopupMenu();if(!menu)return;
        auto state=read_?read_():DesktopAudioMedia::State{};
        AppendMenuW(menu,MF_STRING|(state.volume<0?MF_GRAYED:0),1,state.muted?L"Unmute":L"Mute");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,2,L"Choose output device\u2026");
        AppendMenuW(menu,MF_STRING,3,L"Open volume mixer");
        AppendMenuW(menu,MF_STRING,4,L"Sound settings");
        RECT r={};GetWindowRect(anchor,&r);SetForegroundWindow(anchor);
        TPMPARAMS params={sizeof(params),r};
        UINT selected=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_RIGHTALIGN,r.right,r.bottom,anchor,&params);
        DestroyMenu(menu);PostMessageW(anchor,WM_NULL,0,0);
        if(selected==1){if(mute_)mute_();}else if(selected&&settings_)settings_(selected==3?L"mixer":L"sound");
    }
};
}
