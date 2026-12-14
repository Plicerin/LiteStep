#pragma once
#include "../nShared/IPainter.hpp"
#include "../nShared/Settings.hpp"
#include "fluent-menu-drawing.hpp"
#include <algorithm>
#include <cmath>
#include <string>

// One painter per explicitly selected command icon. Geometry is device-independent;
// brushes follow the popup render target lifetime. No HICON/atom/window allocations.
class PopupFluentIcon : public IPainter {
    int id=-1;
    float size=20,x=4;
    D2D1_RECT_F area={};
    D2D1_COLOR_F color=D2D1::ColorF(0xF1F5FA);
    ID2D1PathGeometry* shape=nullptr;
    ID2D1SolidColorBrush* brush=nullptr;
public:
    ~PopupFluentIcon(){DiscardDeviceResources();if(shape)shape->Release();}
    bool Select(LPCWSTR name,Settings* settings){
        id=FluentMenu::find(name);if(id<0)return false;
        if(shape){shape->Release();shape=nullptr;}
        size=(std::max)(8.f,(std::min)(64.f,settings->GetFloat(L"FluentIconSize",20)));
        x=(std::max)(0.f,settings->GetFloat(L"IconX",4));
        wchar_t value[32]={};settings->GetString(L"FontColor",value,32,L"#FFF1F5FA");
        auto argb=wcstoul(value+(value[0]==L'#'),nullptr,16);
        color=D2D1::ColorF(argb&0xFFFFFF,1.f);return true;
    }
    void DiscardDeviceResources() override {if(brush)brush->Release();brush=nullptr;}
    HRESULT ReCreateDeviceResources(ID2D1RenderTarget* target) override {
        DiscardDeviceResources();if(!target||id<0)return S_OK;
        if(!shape){ID2D1Factory* factory=nullptr;target->GetFactory(&factory);auto hr=FluentMenu::geometry(factory,id,&shape);factory->Release();if(FAILED(hr))return hr;}
        return target->CreateSolidColorBrush(color,&brush);
    }
    void UpdatePosition(D2D1_RECT_F position) override {area=position;}
    bool UpdateDWMColor(ARGB,ID2D1RenderTarget*) override {return false;}
    void Paint(ID2D1RenderTarget* target) override {
        FluentMenu::draw(target,shape,brush,area,size,x);
    }
};

inline LPCWSTR PopupFluentAction(LPCWSTR title,LPCWSTR command){
    if(!title||!command||!_wcsicmp(command,L"!None"))return nullptr;
    // Shared menu labels are authored here, not arbitrary executable basenames.
    // Explicit .icon= assets always take precedence over these defaults.
    std::wstring name(title);auto end=name.find_last_not_of(L" >");name.resize(end==std::wstring::npos?0:end+1);
    struct Entry{LPCWSTR label;LPCWSTR icon;};
    static const Entry entries[]={
        {L"Programs",L"apps"},{L"Recently used apps",L"history"},{L"Places",L"folder"},
        {L"Media",L"music_note_2"},{L"Run...",L"window_console"},{L"Capture area",L"screenshot"},
        {L"Calendar",L"calendar_ltr"},{L"Windows settings",L"settings"},{L"Desktop settings",L"paint_brush"},
        {L"Display settings",L"desktop"},{L"Desktop controls",L"settings"},{L"Workspaces",L"window_multiple"},
        {L"Session",L"power"},{L"Lock...",L"lock_closed"},{L"Sleep...",L"weather_moon"},
        {L"Sign out...",L"sign_out"},{L"Restart Windows...",L"arrow_clockwise"},{L"Shut down...",L"power"},
        {L"Reload desktop modules",L"arrow_clockwise"},{L"Restart LiteStep",L"arrow_clockwise"},
        {L"Return to Explorer",L"desktop"},{L"Arrange icons by name",L"arrow_sort"},
        {L"Notifications",L"alert"},{L"Glass Metrics",L"glass_metrics"},{L"Task Manager",L"chart_multiple"},
        {L"File Explorer",L"folder"},{L"Desktop folder",L"desktop"},{L"Documents",L"document"},
        {L"Downloads",L"arrow_download"},{L"Pictures",L"image"},{L"Notepad",L"document"},
        {L"Play / pause",L"play"},{L"Previous track",L"previous"},{L"Next track",L"next"},
        {L"Stop",L"stop"},{L"Volume up",L"speaker_2"},{L"Volume down",L"speaker_1"},{L"Mute",L"speaker_mute"}
    };
    for(auto& item:entries)if(!_wcsicmp(name.c_str(),item.label))return item.icon;
    return nullptr;
}
