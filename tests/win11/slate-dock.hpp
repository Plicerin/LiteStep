#pragma once
#include <windows.h>
#include <string>
#include <fstream>
#include <ctime>
namespace SlateDock {
inline bool light(COLORREF c){return 299*GetRValue(c)+587*GetGValue(c)+114*GetBValue(c)>=128000;}
inline RECT placement(RECT screen,RECT bar,int width,int height){
    LONG bottom=screen.bottom;
    if(bar.bottom==screen.bottom&&bar.left<=screen.left&&bar.right>=screen.right)bottom=bar.top;
    LONG x=screen.left+(screen.right-screen.left-width)/2;
    return {x,bottom-height,x+width,bottom};
}
inline bool message(HWND target,ULONG_PTR type,const std::wstring& value,DWORD_PTR& result){
    COPYDATASTRUCT data={type,static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)),const_cast<wchar_t*>(value.c_str())};
    return target&&SendMessageTimeoutW(target,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&data),SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&result)!=0;
}
inline HWND find(){DWORD_PTR result=0;return message(FindWindowW(L"RainmeterTrayClass",nullptr),5101,L"ObsidianGlassDock",result)?reinterpret_cast<HWND>(result):nullptr;}
inline bool bang(const std::wstring& text){DWORD_PTR result=0;return message(FindWindowW(L"DummyRainWClass",nullptr),1,text,result);}
inline std::wstring command(const wchar_t* name,const std::wstring& args=L""){return L"["+std::wstring(name)+L" "+args+L" \"ObsidianGlassDock\"]";}
class Manager {
    HWND dock=nullptr;bool hidden=false;ULONGLONG heartbeat=0;FILETIME stamp={};bool isLight=false;
    void palette(const std::wstring& file){
        WIN32_FILE_ATTRIBUTE_DATA data={};if(!GetFileAttributesExW(file.c_str(),GetFileExInfoStandard,&data)||CompareFileTime(&stamp,&data.ftLastWriteTime)==0)return;
        stamp=data.ftLastWriteTime;std::wifstream input(file);std::wstring line;
        while(std::getline(input,line))if(line.find(L"RunColor ")==0||line.find(L"RunColor\t")==0){auto p=line.find(L'#');if(p!=line.npos){auto rgb=wcstoul(line.c_str()+p+1,nullptr,16);isLight=light(RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255));}break;}
    }
public:
    ~Manager(){release();}
    void release(){
        if(IsWindow(dock))bang(command(L"!SetVariable",L"LiteStepLease 0")+command(L"!CommandMeasure",L"Motion LeaveLiteStep()"));
        dock=nullptr;hidden=false;heartbeat=0;
    }
    bool sync(HWND pane,const std::wstring& root,RECT& reserved){
        if(GetFileAttributesW((root+L"\\dock\\slate-integration.enabled").c_str())==INVALID_FILE_ATTRIBUTES){release();return false;}
        HWND next=find();if(!IsWindow(next)){dock=nullptr;hidden=false;heartbeat=0;return false;}
        if(dock!=next){dock=next;hidden=false;heartbeat=0;}
        RECT bar={},actual={};MONITORINFO info={sizeof(info)};
        if(!GetWindowRect(pane,&bar)||!GetWindowRect(dock,&actual)||!GetMonitorInfoW(MonitorFromWindow(pane,MONITOR_DEFAULTTOPRIMARY),&info))return false;
        int width=actual.right-actual.left,height=actual.bottom-actual.top;
        if(width<=0||height<=0||width>info.rcMonitor.right-info.rcMonitor.left||height>(info.rcMonitor.bottom-info.rcMonitor.top)/4)return false;
        // A user-hidden skin stays hidden; only restore visibility we suppressed.
        if(!hidden&&!IsWindowVisible(dock))return false;
        bool covered=GetPropW(pane,L"LiteStep.FullscreenCovered.1")!=nullptr||!IsWindowVisible(pane);
        auto desired=placement(info.rcMonitor,bar,width,height);auto now=GetTickCount64();
        palette(root+L"\\desktop-menu-preview\\tray-session.rc");
        std::wstring commands;
        if(now>=heartbeat){
            heartbeat=now+1000;
            commands+=command(L"!SetVariable",L"LiteStepLease "+std::to_wstring(std::time(nullptr)+4));
            commands+=command(L"!SetVariable",std::wstring(L"LiteStepHidden ")+(covered?L"1":L"0"));
            // Rainmeter's own work-area clamp would move the dock above its
            // reservation. Our controller owns placement for this short lease.
            commands+=command(L"!KeepOnScreen",L"0");
            commands+=command(L"!SetVariable",std::wstring(L"Theme ")+(isLight?L"GlassLight":L"GlassDark"));
            commands+=command(L"!UpdateMeter",L"*")+command(L"!Redraw");
        }
        if(!EqualRect(&actual,&desired)){
            POINT position={desired.left,desired.top};
            // Rainmeter may be DPI-unaware while this controller is PMv2.
            // Bang coordinates use the receiving window's logical units.
            PhysicalToLogicalPointForPerMonitorDPI(dock,&position);
            commands+=command(L"!Move",std::to_wstring(position.x)+L" "+std::to_wstring(position.y));
        }
        if(covered!=hidden||(covered&&IsWindowVisible(dock))){commands+=command(L"!SetVariable",std::wstring(L"LiteStepHidden ")+(covered?L"1":L"0"));commands+=command(covered?L"!Hide":L"!Show");}
        if(!commands.empty()&&!bang(commands)){heartbeat=0;return false;}
        hidden=covered;reserved=desired;return true;
    }
};
}
