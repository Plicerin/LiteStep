#pragma once
#include "native-run.hpp"
#include "native-shell-dialog.hpp"
#include <functional>
#include <map>
#include <stdexcept>
namespace DesktopSettings {
inline std::wstring read(const std::wstring& path){
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(f==INVALID_HANDLE_VALUE)throw std::runtime_error("Settings file could not be read.");
    LARGE_INTEGER n={};DWORD done=0;std::string bytes;bool ok=GetFileSizeEx(f,&n)&&n.QuadPart>=0&&n.QuadPart<4*1024*1024;if(ok){bytes.resize(static_cast<size_t>(n.QuadPart));ok=ReadFile(f,bytes.data(),static_cast<DWORD>(bytes.size()),&done,nullptr)&&done==bytes.size();}CloseHandle(f);if(!ok)throw std::runtime_error("Settings file is invalid or too large.");
    if(bytes.compare(0,3,"\xEF\xBB\xBF")==0)bytes.erase(0,3);return winrt::to_hstring(bytes).c_str();
}
inline bool write(const std::wstring& path,const std::wstring& text){
    auto bytes=winrt::to_string(text);auto temp=path+L"."+std::to_wstring(GetCurrentProcessId())+L".settings.tmp";HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;
    DWORD n=0;bool ok=WriteFile(f,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(f);CloseHandle(f);if(ok)ok=MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;if(!ok)DeleteFileW(temp.c_str());return ok;
}
inline std::wstring value(const std::wstring& text,const std::wstring& key,const std::wstring& fallback=L""){
    for(size_t start=0;start<text.size();){auto end=text.find(L'\n',start);auto line=NativeRun::trim(text.substr(start,end==text.npos?text.size()-start:end-start));if(!line.empty()&&line.back()==L'\r')line.pop_back();auto split=line.find_first_of(L" \t");if(split!=line.npos&&!_wcsicmp(line.substr(0,split).c_str(),key.c_str()))return NativeRun::trim(line.substr(split));if(end==text.npos)break;start=end+1;}return fallback;
}
inline std::wstring set(const std::wstring& text,const std::wstring& key,const std::wstring& replacement){
    std::wstring out;bool found=false;for(size_t start=0;start<text.size();){auto end=text.find(L'\n',start);auto line=text.substr(start,end==text.npos?text.size()-start:end-start);if(!line.empty()&&line.back()==L'\r')line.pop_back();auto trimmed=NativeRun::trim(line);auto split=trimmed.find_first_of(L" \t");if(split!=trimmed.npos&&!_wcsicmp(trimmed.substr(0,split).c_str(),key.c_str())){if(!found)out+=key+L" "+replacement+L"\r\n";found=true;}else out+=line+L"\r\n";if(end==text.npos)break;start=end+1;}if(!found)out+=key+L" "+replacement+L"\r\n";return out;
}
inline std::wstring unquote(std::wstring s){if(s.size()>=2&&s.front()==L'"'&&s.back()==L'"')return s.substr(1,s.size()-2);return s;}
struct Draft {std::wstring wallpaper,folder=L"Desktop",fit=L"10";int visibility=0,icon=0,label=0,clock=0;};
inline Draft load(const std::wstring& text){Draft d;d.wallpaper=unquote(value(text,L"DesktopPreviewWallpaper"));d.folder=unquote(value(text,L"PreviewIconsFolder",L"Desktop"));d.fit=value(text,L"DesktopPreviewWallpaperStyle",L"10");return d;}
inline bool validate(const Draft& d,const std::wstring& text,std::wstring& error){
    auto safe=[](const std::wstring& s){return s.size()<32700&&s.find_first_of(std::wstring(L"\r\n\"\0",4))==s.npos;};
    if(!safe(d.wallpaper)||!safe(d.folder)){error=L"Paths cannot contain quotes or line breaks.";return false;}
    DWORD image=GetFileAttributesW(d.wallpaper.c_str()),folder=GetFileAttributesW(d.folder.c_str());
    if(!d.wallpaper.empty()&&(image==INVALID_FILE_ATTRIBUTES||(image&FILE_ATTRIBUTE_DIRECTORY))){error=L"Choose an existing wallpaper image.";return false;}
    if(d.folder!=L"Desktop"&&(folder==INVALID_FILE_ATTRIBUTES||!(folder&FILE_ATTRIBUTE_DIRECTORY))){error=L"Choose an existing icon folder, or use Desktop.";return false;}
    if(d.fit!=L"0"&&d.fit!=L"2"&&d.fit!=L"6"&&d.fit!=L"10"){error=L"Choose a wallpaper fit.";return false;}
    if(d.visibility<0||d.visibility>2||d.clock<0||d.clock>5||!(d.icon==0||d.icon==24||d.icon==32||d.icon==48||d.icon==64)||!(d.label==0||d.label==10||d.label==11||d.label==12||d.label==13||d.label==14||d.label==16||d.label==18)){error=L"Choose one of the available sizes or formats.";return false;}
    int icon=d.icon?d.icon:_wtoi(value(text,L"PreviewIconsIconSize",L"48").c_str());int label=d.label?d.label:_wtoi(value(text,L"PreviewIconsIconFontSize",L"13").c_str());
    int offset=d.icon?d.icon+8:_wtoi(value(text,L"PreviewIconsIconTextOffsetTop",L"56").c_str());
    if(_wtoi(value(text,L"PreviewIconsTileWidth",L"110").c_str())<icon+8||_wtoi(value(text,L"PreviewIconsTileHeight",L"110").c_str())<offset+label*2){error=L"Those sizes do not fit the icon tiles. Choose smaller sizes.";return false;}return true;
}
inline std::wstring apply(std::wstring text,const Draft& d){
    text=set(text,L"DesktopPreviewWallpaper",L"\""+d.wallpaper+L"\"");text=set(text,L"DesktopPreviewWallpaperStyle",d.fit);text=set(text,L"PreviewIconsFolder",L"\""+d.folder+L"\"");
    if(d.visibility){text=set(text,L"DesktopPreviewIcon",L"true");text=set(text,L"PreviewIconsHidden",d.visibility==2?L"true":L"false");}
    if(d.icon){text=set(text,L"PreviewIconsIconSize",std::to_wstring(d.icon));text=set(text,L"PreviewIconsIconTextOffsetTop",std::to_wstring(d.icon+8));}
    if(d.label)text=set(text,L"PreviewIconsIconFontSize",std::to_wstring(d.label));
    if(d.clock==5){text=set(text,L"PreviewClockText",value(text,L"DesktopThemeClockText",L"\"[Time('%I:%M %p')]   [Time('%a %d %b')]\""));text=set(text,L"DesktopClockFormat",L"0");}
    else if(d.clock){const wchar_t* formats[]={L"",L"\"[Time('%I:%M %p')]\"",L"\"[Time('%H:%M')]\"",L"\"[Time('%I:%M %p')]   [Time('%a %d %b')]\"",L"\"[Time('%H:%M')]   [Time('%a %d %b')]\""};text=set(text,L"PreviewClockText",formats[d.clock]);text=set(text,L"DesktopClockFormat",std::to_wstring(d.clock));}
    return text;
}
class Dialog : public ShellUI::Dialog {
    std::function<void()> background;
    Draft draft;std::wstring source;std::function<bool(const Draft&,std::wstring&)> save;
    enum {Wallpaper=301,Fit=302,Folder=303,ImageBrowse=304,FolderBrowse=305,Defaults=306,Visibility=307,Icon=308,Label=309,Clock=310,Status=311};
    static std::wstring text(HWND h){int n=GetWindowTextLengthW(h);std::vector<wchar_t> b(n+1);GetWindowTextW(h,b.data(),n+1);return b.data();}
    void initialize()override{
        auto edit=[&](int id,const std::wstring& value){auto h=control(L"EDIT",value.c_str(),id,WS_TABSTOP|ES_AUTOHSCROLL|WS_BORDER);SendMessageW(h,EM_SETLIMITTEXT,32700,0);};
        edit(Wallpaper,draft.wallpaper);edit(Folder,draft.folder);combo(L"Wallpaper fit",Fit,{L"Fill",L"Fit",L"Stretch",L"Center"});
        int fit=draft.fit==L"6"?1:draft.fit==L"2"?2:draft.fit==L"0"?3:0;SendDlgItemMessageW(window,Fit,CB_SETCURSEL,fit,0);
        control(L"BUTTON",L"Browse...",ImageBrowse,WS_TABSTOP);control(L"BUTTON",L"Browse...",FolderBrowse,WS_TABSTOP);control(L"BUTTON",L"Use Windows desktop and wallpaper",Defaults,WS_TABSTOP);
        combo(L"Desktop icons",Visibility,{L"Keep current",L"Shown",L"Hidden"});combo(L"Icon size",Icon,{L"Keep current",L"24",L"32",L"48",L"64"});combo(L"Label size",Label,{L"Keep current",L"10",L"11",L"12",L"13",L"14",L"16",L"18"});combo(L"Clock format",Clock,{L"Keep current",L"12-hour",L"24-hour",L"12-hour with date",L"24-hour with date",L"Skin default"});
        const wchar_t* labels[]={L"&Wallpaper",L"Wallpaper &fit",L"Icons &from",L"Desktop &icons",L"Icon &size (pixels)",L"&Label size (pixels)",L"Clock f&ormat"};for(int i=0;i<7;++i)control(L"STATIC",labels[i],320+i);
        control(L"STATIC",L"Changes apply without restarting LiteStep. Keep current preserves custom values.",Status);
        control(L"BUTTON",L"&Apply",IDOK,WS_TABSTOP|BS_DEFPUSHBUTTON);control(L"BUTTON",L"Close",IDCANCEL,WS_TABSTOP);SendMessageW(window,DM_SETDEFID,IDOK,0);SetPropW(window,L"LiteStep.DesktopSettings",reinterpret_cast<HANDLE>(1));
        control(L"BUTTON",L"Background...",340,WS_TABSTOP);
    }
    void layout()override{
        place(320,20,23,140,24);place(Wallpaper,165,20,340,30);place(ImageBrowse,515,20,105,30);
        place(321,20,65,140,24);place(Fit,165,62,220,220);place(322,20,107,140,24);place(Folder,165,104,340,30);place(FolderBrowse,515,104,105,30);place(Defaults,165,146,455,32);
        for(int i=0;i<4;++i){place(323+i,20,201+i*44,140,28);place(Visibility+i,165,196+i*44,455,280);}
        place(Status,20,382,600,48);place(IDOK,390,444,110,34);place(IDCANCEL,510,444,110,34);size(640,498);
        place(340,20,444,160,34);
    }
    void browse(bool folder){
        if(folder){IFileOpenDialog* dialog=nullptr;if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){DWORD flags;dialog->GetOptions(&flags);dialog->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM);if(SUCCEEDED(dialog->Show(window))){IShellItem* item=nullptr;if(SUCCEEDED(dialog->GetResult(&item))){PWSTR path=nullptr;if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){SetDlgItemTextW(window,Folder,path);CoTaskMemFree(path);}item->Release();}}dialog->Release();}}
        else {wchar_t path[32768]={};OPENFILENAMEW f={sizeof(f)};f.hwndOwner=window;f.lpstrFilter=L"Images\0*.jpg;*.jpeg;*.png;*.bmp;*.tif;*.tiff\0All files\0*.*\0\0";f.lpstrFile=path;f.nMaxFile=32768;f.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(GetOpenFileNameW(&f))SetDlgItemTextW(window,Wallpaper,path);}
    }
    bool command(int id,int)override{
        if(id==340){if(background)background();return true;}
        if(id==ImageBrowse||id==FolderBrowse){browse(id==FolderBrowse);return true;}
        if(id==Defaults){SetDlgItemTextW(window,Wallpaper,L"");SetDlgItemTextW(window,Folder,L"Desktop");SendDlgItemMessageW(window,Fit,CB_SETCURSEL,0,0);return true;}
        if(id!=IDOK)return false;
        Draft next;next.wallpaper=NativeRun::trim(text(GetDlgItem(window,Wallpaper)));next.folder=NativeRun::trim(text(GetDlgItem(window,Folder)));const wchar_t* fits[]={L"10",L"6",L"2",L"0"};int fit=static_cast<int>(SendDlgItemMessageW(window,Fit,CB_GETCURSEL,0,0));next.fit=fit>=0&&fit<4?fits[fit]:L"";
        next.visibility=static_cast<int>(SendDlgItemMessageW(window,Visibility,CB_GETCURSEL,0,0));next.icon=_wtoi(text(GetDlgItem(window,Icon)).c_str());next.label=_wtoi(text(GetDlgItem(window,Label)).c_str());next.clock=static_cast<int>(SendDlgItemMessageW(window,Clock,CB_GETCURSEL,0,0));
        std::wstring error;if(!validate(next,source,error)){SetDlgItemTextW(window,Status,error.c_str());return true;}
        EnableWindow(GetDlgItem(window,IDOK),FALSE);bool ok=save&&save(next,error);EnableWindow(GetDlgItem(window,IDOK),TRUE);if(ok){draft=next;source=DesktopSettings::apply(source,next);SetDlgItemTextW(window,Status,L"Applied. Your desktop is still running.");}else SetDlgItemTextW(window,Status,error.c_str());return true;
    }
public:
    void setBackground(std::function<void()> callback){background=callback;}
    bool open(const std::wstring& text,std::function<bool(const Draft&,std::wstring&)> callback){if(!handle()){source=text;draft=load(text);save=callback;}return show(L"Desktop settings - LiteStep");}
};
}
