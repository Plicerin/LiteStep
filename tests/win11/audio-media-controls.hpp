#pragma once
#include "desktop-audio-media.hpp"
#include "hardware-media-keys.hpp"
#include "native-volume.hpp"
static DesktopAudioMedia::Worker audioMedia;
static VolumeUI::Dialog volumeDialog;
static HardwareMediaKeys::Receiver hardwareMediaKeys;
static bool audioMediaEnabled=false;
static void __cdecl audioMediaCommand(HWND,LPCWSTR args) {
    if(!audioMediaEnabled)return;
    using DesktopAudioMedia::Action;
    struct Command {LPCWSTR name;Action action;};
    const Command commands[]={{L"VolumeUp",Action::VolumeUp},{L"VolumeDown",Action::VolumeDown},{L"Mute",Action::Mute},
        {L"Previous",Action::Previous},{L"Stop",Action::Stop},{L"Pause",Action::Pause},{L"Play",Action::Play},{L"Next",Action::Next},{L"TogglePause",Action::TogglePause}};
    for(auto command:commands)if(args&&!_wcsicmp(args,command.name)){audioMedia.submit(command.action);return;}
}
static void syncAudioMedia() {
    auto state=audioMedia.state();static int lastVolume=-2;static bool lastMuted=false;static unsigned completed=0;
    volumeButton.identity(L"Volume",state.volume<0||state.muted?L"\xE74F":L"\xE767",state.volume<0?L"Volume: no audio output":L"Volume: "+std::to_wstring(state.volume)+L"%"+(state.muted?L" (muted)":L"")+L"\n"+state.output+L"\nRight-click for output and mixer");
    if(volumeDialog.handle()&&!IsWindowVisible(volumeButton.handle()))volumeDialog.close();
    if(fiveSimpleLeftPanel&&(state.volume!=lastVolume||state.muted!=lastMuted)){
        wchar_t text[96];
        if(state.volume<0)swprintf_s(text,L"FiveSimpleVolumeText \"--\"");
        else if(state.muted)swprintf_s(text,L"FiveSimpleVolumeText \"Mute\"");
        else swprintf_s(text,L"FiveSimpleVolumeText \"%d %%\"",state.volume);
        parseBang(host,L"!nSetText",text);lastVolume=state.volume;lastMuted=state.muted;
        SetPropW(labelWindow,L"LiteStep.VolumePercent",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(state.volume+1)));
    }
    if(state.completed!=completed){
        printf("Audio/media action completed=%u accepted=%d\n",state.completed,state.succeeded);
        completed=state.completed;
    }
}
