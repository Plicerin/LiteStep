#pragma once
#include "native-shell-dialog.hpp"
#include "../../utility/wallpaper-state.hpp"
#include <functional>
#include <commdlg.h>
#pragma comment(lib,"comdlg32.lib")
namespace BackgroundSettings {
class Dialog : public ShellUI::Dialog {
    enum {Monitor=801,Mode,Path,Fit,Color,Interval,Shuffle,Browse,Status,Source,Follow};
    std::vector<WallpaperState::Monitor> monitors;
    std::function<bool()> follow;std::wstring source;
    static std::wstring text(HWND h){int n=GetWindowTextLengthW(h);std::vector<wchar_t> b(n+1);GetWindowTextW(h,b.data(),n+1);return b.data();}
    int selected(int id){return static_cast<int>(SendDlgItemMessageW(window,id,CB_GETCURSEL,0,0));}
    std::wstring monitor(){int i=selected(Monitor);return i>0&&i<=int(monitors.size())?monitors[i-1].id:L"";}
    void load(){
        auto s=WallpaperState::load();auto id=monitor();auto path=WallpaperState::picture(s,id,WallpaperState::windowsPicture());
        int mode=!s.enabled||(!s.slideshow&&path.empty())?1:s.slideshow?2:0;
        SendDlgItemMessageW(window,Mode,CB_SETCURSEL,mode,0);
        SetDlgItemTextW(window,Path,(mode==2&&!s.sources.empty()?s.sources[0]:path).c_str());
        SendDlgItemMessageW(window,Fit,CB_SETCURSEL,WallpaperState::fit(s,id,WallpaperState::windowsFit()),0);
        wchar_t color[16];auto c=WallpaperState::windowsColor();swprintf_s(color,L"#%02X%02X%02X",GetRValue(c),GetGValue(c),GetBValue(c));SetDlgItemTextW(window,Color,color);
        SetDlgItemTextW(window,Interval,std::to_wstring(s.interval/1000).c_str());SendDlgItemMessageW(window,Shuffle,CB_SETCURSEL,s.shuffle?1:0,0);enable();
    }
    void enable(){int mode=selected(Mode);EnableWindow(GetDlgItem(window,Path),mode!=1);EnableWindow(GetDlgItem(window,Browse),mode!=1);EnableWindow(GetDlgItem(window,Interval),mode==2);EnableWindow(GetDlgItem(window,Shuffle),mode==2);EnableWindow(GetDlgItem(window,Fit),mode!=1);}
    void initialize()override{
        monitors=WallpaperState::monitors();std::vector<std::wstring> displays{L"All monitors"};for(size_t i=0;i<monitors.size();++i){auto& r=monitors[i].rect;displays.push_back(L"Monitor "+std::to_wstring(i+1)+L" - "+std::to_wstring(r.right-r.left)+L" x "+std::to_wstring(r.bottom-r.top));}
        combo(L"Monitor",Monitor,displays);combo(L"Background",Mode,{L"Picture",L"Solid color",L"Slideshow"});
        control(L"EDIT",L"",Path,WS_TABSTOP|ES_AUTOHSCROLL|WS_BORDER);control(L"BUTTON",L"Browse...",Browse,WS_TABSTOP);
        combo(L"Fit",Fit,{L"Center",L"Tile",L"Stretch",L"Fit",L"Fill",L"Span all monitors"});
        control(L"EDIT",L"",Color,WS_TABSTOP|ES_AUTOHSCROLL|WS_BORDER);control(L"EDIT",L"60",Interval,WS_TABSTOP|ES_NUMBER|WS_BORDER);combo(L"Order",Shuffle,{L"Alphabetical",L"Shuffle"});
        control(L"STATIC",source.c_str(),Source);control(L"BUTTON",L"Use Windows background here",Follow,WS_TABSTOP);
        const wchar_t* labels[]={L"Display",L"Background",L"Image or folder",L"Picture fit",L"Color (#RRGGBB)",L"Interval (seconds)",L"Slide order"};for(int i=0;i<7;++i)control(L"STATIC",labels[i],830+i);
        control(L"STATIC",L"Slideshow and background color apply to all monitors. Per-monitor pictures and fit are saved independently.",Status);
        control(L"BUTTON",L"Apply",IDOK,WS_TABSTOP|BS_DEFPUSHBUTTON);control(L"BUTTON",L"Close",IDCANCEL,WS_TABSTOP);load();
    }
    void layout()override{
        place(Source,20,16,590,44);place(Follow,190,64,300,32);
        const int ids[]={Monitor,Mode,Path,Fit,Color,Interval,Shuffle};for(int i=0;i<7;++i){place(830+i,20,115+i*42,160,28);place(ids[i],190,110+i*42,i==2?310:420,(i==0||i==1||i==3||i==6)?240:30);}
        place(Browse,510,194,100,30);place(Status,20,414,590,56);place(IDOK,380,484,110,34);place(IDCANCEL,500,484,110,34);size(630,538);
    }
    void browse(){
        if(selected(Mode)==2){IFileOpenDialog* d=nullptr;if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d)))){DWORD flags=0;d->GetOptions(&flags);d->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM);if(SUCCEEDED(d->Show(window))){IShellItem* item=nullptr;if(SUCCEEDED(d->GetResult(&item))){LPWSTR path=nullptr;if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){SetDlgItemTextW(window,Path,path);CoTaskMemFree(path);}item->Release();}}d->Release();}}
        else{wchar_t path[32768]={};OPENFILENAMEW f={sizeof(f)};f.hwndOwner=window;f.lpstrFilter=L"Images\0*.jpg;*.jpeg;*.png;*.bmp;*.tif;*.tiff\0\0";f.lpstrFile=path;f.nMaxFile=32768;f.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(GetOpenFileNameW(&f))SetDlgItemTextW(window,Path,path);}
    }
    bool command(int id,int notification)override{
        if(id==Monitor&&notification==CBN_SELCHANGE){load();return true;}
        if(id==Mode&&notification==CBN_SELCHANGE){enable();return true;}
        if(id==Browse){browse();return true;}
        if(id==Follow){bool ok=follow&&follow();if(ok){source=L"This workspace follows the Windows background.";SetDlgItemTextW(window,Source,source.c_str());}SetDlgItemTextW(window,Status,ok?L"Windows background is now visible here.":L"Could not save the workspace preference.");return true;}
        if(id!=IDOK)return false;
        int mode=selected(Mode),fit=selected(Fit);auto path=text(GetDlgItem(window,Path)),idMonitor=monitor(),color=text(GetDlgItem(window,Color)),interval=text(GetDlgItem(window,Interval));
        wchar_t* end=nullptr;unsigned long rgb=wcstoul(color.size()?color.c_str()+1:L"",&end,16);long seconds=wcstol(interval.c_str(),nullptr,10);
        if(color.size()!=7||color[0]!=L'#'||!end||*end||rgb>0xffffff||seconds<1||seconds>86400||fit<0||fit>5){SetDlgItemTextW(window,Status,L"Use #RRGGBB and an interval from 1 to 86400 seconds.");return true;}
        if(mode!=0&&!idMonitor.empty()){SetDlgItemTextW(window,Status,L"Select All monitors to change solid color or slideshow.");return true;}
        if(fit==5&&!idMonitor.empty()){SetDlgItemTextW(window,Status,L"Select All monitors for a spanning image.");return true;}
        DWORD attributes=GetFileAttributesW(path.c_str());if(mode!=1&&(attributes==INVALID_FILE_ATTRIBUTES||!WallpaperState::safe(path)||bool(attributes&FILE_ATTRIBUTE_DIRECTORY)!=(mode==2))){SetDlgItemTextW(window,Status,L"Choose an existing image, or a folder for the slideshow.");return true;}
        IDesktopWallpaper* service=nullptr;HRESULT hr=CoCreateInstance(__uuidof(DesktopWallpaper),nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&service));
        if(SUCCEEDED(hr)){
            if(mode==0)hr=service->SetWallpaper(idMonitor.empty()?nullptr:idMonitor.c_str(),path.c_str());
            if(mode==1)hr=service->Enable(FALSE);
            if(mode==2){IShellItem* item=nullptr;IShellItemArray* items=nullptr;hr=SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item));if(SUCCEEDED(hr)){hr=SHCreateShellItemArrayFromShellItem(item,IID_PPV_ARGS(&items));item->Release();}if(SUCCEEDED(hr)){hr=service->SetSlideshow(items);items->Release();}if(SUCCEEDED(hr))hr=service->SetSlideshowOptions(static_cast<DESKTOP_SLIDESHOW_OPTIONS>(selected(Shuffle)?DSO_SHUFFLEIMAGES:0),seconds*1000);}
            if(SUCCEEDED(hr))hr=service->SetBackgroundColor(RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255));
            if(SUCCEEDED(hr)&&mode!=1){if(idMonitor.empty())hr=service->SetPosition(static_cast<DESKTOP_WALLPAPER_POSITION>(fit));else hr=WallpaperState::update([&](WallpaperState::State& s)->HRESULT{s.fits[idMonitor]=fit;return S_OK;});}
            service->Release();
        }
        if(SUCCEEDED(hr))SetDlgItemTextW(window,Status,L"Saved. The background updates without restarting. Workspace overrides are kept until you choose Use Windows background here.");
        else{wchar_t message[160];swprintf_s(message,L"Background settings could not be applied (0x%08X).",static_cast<unsigned>(hr));SetDlgItemTextW(window,Status,message);}return true;
    }
public:
    bool open(const std::wstring& description,std::function<bool()> useWindows){if(!handle()){source=description;follow=useWindows;}return show(L"Background - LiteStep");}
};
}
