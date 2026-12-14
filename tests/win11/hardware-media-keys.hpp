#pragma once
#include <windows.h>
#include <windowsx.h>
#include "desktop-audio-media.hpp"

namespace HardwareMediaKeys {
using DesktopAudioMedia::Action;
inline bool actionFor(LPARAM data,Action& action) {
    switch(GET_APPCOMMAND_LPARAM(data)){
    case APPCOMMAND_VOLUME_UP:action=Action::VolumeUp;return true;
    case APPCOMMAND_VOLUME_DOWN:action=Action::VolumeDown;return true;
    case APPCOMMAND_VOLUME_MUTE:action=Action::Mute;return true;
    case APPCOMMAND_MEDIA_NEXTTRACK:action=Action::Next;return true;
    case APPCOMMAND_MEDIA_PREVIOUSTRACK:action=Action::Previous;return true;
    case APPCOMMAND_MEDIA_STOP:action=Action::Stop;return true;
    case APPCOMMAND_MEDIA_PLAY_PAUSE:action=Action::TogglePause;return true;
    case APPCOMMAND_MEDIA_PLAY:action=Action::Play;return true;
    case APPCOMMAND_MEDIA_PAUSE:action=Action::Pause;return true;
    default:return false;
    }
}
// Receive the shell's unhandled application commands, after the foreground
// application has had its turn. Do not register competing media hotkeys or
// listen to raw input as well: either would double-dispatch or steal app input.
// The real desktop owns this registration; Explorer previews never register.
class Receiver {
    HWND window=nullptr;
    UINT shellMessage=0;
public:
    Receiver()=default;
    Receiver(const Receiver&)=delete;
    Receiver& operator=(const Receiver&)=delete;
    ~Receiver(){stop();}
    bool start(HWND owner,bool realDesktop) {
        stop();
        if(!realDesktop)return true;
        shellMessage=RegisterWindowMessageW(L"SHELLHOOK");
        if(!owner||!shellMessage||!RegisterShellHookWindow(owner))return false;
        window=owner;
        SetPropW(window,L"LiteStep.HardwareMediaKeysReady",reinterpret_cast<HANDLE>(1));
        return true;
    }
    void stop(){
        if(window){DeregisterShellHookWindow(window);RemovePropW(window,L"LiteStep.HardwareMediaKeysReady");window=nullptr;}
    }
    template<class Submit> bool handle(UINT message,WPARAM code,LPARAM data,Submit submit)const{
        if(!window)return false;
        if(message!=WM_APPCOMMAND && !(message==shellMessage && code==HSHELL_APPCOMMAND))return false;
        Action action;
        return actionFor(data,action)&&submit(action);
    }
};
}
