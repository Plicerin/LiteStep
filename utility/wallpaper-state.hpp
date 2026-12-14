#pragma once
// Shared by the shell's IDesktopWallpaper server and its desktop module host.
// One registry value is the atomic snapshot; the ordinary Windows picture,
// color and fit remain the fallback when no LiteStep overrides exist.
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>
#include <random>
#pragma comment(lib,"advapi32.lib")
namespace WallpaperState {
struct Monitor { std::wstring id,name; RECT rect; };
inline std::vector<Monitor> monitors(){
    std::vector<Monitor> out;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR h,HDC,LPRECT,LPARAM p)->BOOL{
        MONITORINFOEXW m={};m.cbSize=sizeof(m);if(!GetMonitorInfoW(h,&m))return TRUE;
        DISPLAY_DEVICEW d={};d.cb=sizeof(d);
        std::wstring id=m.szDevice;
        if(EnumDisplayDevicesW(m.szDevice,0,&d,EDD_GET_DEVICE_INTERFACE_NAME)&&*d.DeviceID)id=d.DeviceID;
        reinterpret_cast<std::vector<Monitor>*>(p)->push_back({id,m.szDevice,m.rcMonitor});return TRUE;
    },reinterpret_cast<LPARAM>(&out));return out;
}
inline std::wstring regString(const wchar_t* key,const wchar_t* name,const wchar_t* fallback=L""){
    DWORD bytes=0,type=0;if(SHGetValueW(HKEY_CURRENT_USER,key,name,&type,nullptr,&bytes)!=ERROR_SUCCESS||type!=REG_SZ||bytes>1024*1024)return fallback;
    std::vector<wchar_t> b(bytes/2+1,0);if(SHGetValueW(HKEY_CURRENT_USER,key,name,&type,b.data(),&bytes)!=ERROR_SUCCESS)return fallback;return b.data();
}
inline bool safe(const std::wstring& s){return s.size()<32760&&s.find_first_of(L"\r\n\t") == s.npos;}
struct State {
    bool enabled=true,slideshow=false,shuffle=false;
    UINT interval=60000; unsigned seed=1; long long advance=0;
    std::vector<std::wstring> sources;
    std::map<std::wstring,std::wstring> pictures;
    std::map<std::wstring,int> fits;
    std::map<std::wstring,long long> slideOffsets;
};
inline std::wstring encode(const State& s){
    std::wostringstream o;o<<L"1\n"<<s.enabled<<L' '<<s.slideshow<<L' '<<s.shuffle<<L' '<<s.interval<<L' '<<s.seed<<L' '<<s.advance<<L'\n';
    for(auto& p:s.sources)o<<L"S\t"<<p<<L'\n';
    for(auto& p:s.pictures)o<<L"P\t"<<p.first<<L'\t'<<p.second<<L'\n';
    for(auto& p:s.fits)o<<L"F\t"<<p.first<<L'\t'<<p.second<<L'\n';
    for(auto& p:s.slideOffsets)o<<L"A\t"<<p.first<<L'\t'<<p.second<<L'\n';return o.str();
}
inline State decode(const std::wstring& text){
    State s;std::wistringstream in(text);std::wstring line;
    if(!std::getline(in,line)||line!=L"1")return s;
    if(!std::getline(in,line))return State();std::wistringstream values(line);
    if(!(values>>s.enabled>>s.slideshow>>s.shuffle>>s.interval>>s.seed>>s.advance)||s.interval<1000||s.interval>86400000)return State();
    while(std::getline(in,line)){
        if(line.size()<2||line[1]!=L'\t')continue;auto split=line.find(L'\t',2);
        if(line[0]==L'S'&&safe(line.substr(2))&&s.sources.size()<4096)s.sources.push_back(line.substr(2));
        else if(split!=line.npos&&safe(line.substr(2,split-2))&&safe(line.substr(split+1))){
            auto key=line.substr(2,split-2);if(line[0]==L'P')s.pictures[key]=line.substr(split+1);
            if(line[0]==L'F'){int fit=_wtoi(line.substr(split+1).c_str());if(fit>=0&&fit<=5)s.fits[key]=fit;}
            if(line[0]==L'A')s.slideOffsets[key]=_wtoi64(line.substr(split+1).c_str());
        }
    }return s;
}
inline const wchar_t* storeKey(){return L"Software\\LiteStep\\Wallpaper";}
inline State load(const wchar_t* key=storeKey()){return decode(regString(key,L"State"));}
inline const wchar_t* windowsModeKey(){return L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Wallpapers";}
inline DWORD windowsMode(){
    DWORD mode=MAXDWORD,type=0,bytes=sizeof(mode);
    if(SHGetValueW(HKEY_CURRENT_USER,windowsModeKey(),L"BackgroundType",&type,&mode,&bytes)!=ERROR_SUCCESS||type!=REG_DWORD||bytes!=sizeof(mode))return MAXDWORD;
    return mode;
}
inline HRESULT setWindowsMode(DWORD mode){return HRESULT_FROM_WIN32(SHSetValueW(HKEY_CURRENT_USER,windowsModeKey(),L"BackgroundType",REG_DWORD,&mode,sizeof(mode)));}
inline State effective(State state,DWORD mode){
    // Windows remembers Wallpaper even when Solid color is selected. Keep that
    // path and slideshow preferences, but never paint them over the color.
    if(mode==1){state.enabled=false;state.slideshow=false;}
    else if(mode==0){state.enabled=true;state.slideshow=false;}
    else if(mode==2){state.enabled=true;state.slideshow=true;}
    return state;
}
inline State current(){return effective(load(),windowsMode());}
inline HRESULT save(const State& s,const wchar_t* key=storeKey()){
    auto text=encode(s);if(text.size()>500000)return E_INVALIDARG;
    return HRESULT_FROM_WIN32(SHSetValueW(HKEY_CURRENT_USER,key,L"State",REG_SZ,text.c_str(),static_cast<DWORD>((text.size()+1)*2)));
}
template<class F> inline HRESULT update(F fn){
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\LiteStepWallpaperState");if(!mutex)return HRESULT_FROM_WIN32(GetLastError());
    DWORD wait=WaitForSingleObject(mutex,3000);if(wait!=WAIT_OBJECT_0&&wait!=WAIT_ABANDONED){CloseHandle(mutex);return HRESULT_FROM_WIN32(ERROR_BUSY);}
    State s=load();HRESULT hr=fn(s);if(SUCCEEDED(hr))hr=save(s);ReleaseMutex(mutex);CloseHandle(mutex);
    if(SUCCEEDED(hr))SendNotifyMessageW(HWND_BROADCAST,WM_SETTINGCHANGE,SPI_SETDESKWALLPAPER,0);return hr;
}
inline std::wstring windowsPicture(){return regString(L"Control Panel\\Desktop",L"Wallpaper");}
inline int windowsFit(){auto tile=regString(L"Control Panel\\Desktop",L"TileWallpaper");if(tile==L"1")return 1;auto fit=regString(L"Control Panel\\Desktop",L"WallpaperStyle");return fit==L"2"?2:fit==L"6"?3:fit==L"10"?4:fit==L"22"?5:0;}
inline COLORREF windowsColor(){auto s=regString(L"Control Panel\\Colors",L"Background",L"0 0 0");unsigned r=0,g=0,b=0;std::wistringstream in(s);in>>r>>g>>b;return RGB(r,g,b);}
inline bool imageExtension(const std::wstring& path){auto ext=PathFindExtensionW(path.c_str());return !_wcsicmp(ext,L".jpg")||!_wcsicmp(ext,L".jpeg")||!_wcsicmp(ext,L".png")||!_wcsicmp(ext,L".bmp")||!_wcsicmp(ext,L".tif")||!_wcsicmp(ext,L".tiff");}
inline std::vector<std::wstring> images(const std::vector<std::wstring>& sources){
    std::vector<std::wstring> result;
    for(auto& p:sources){
        DWORD a=GetFileAttributesW(p.c_str());if(a==INVALID_FILE_ATTRIBUTES)continue;
        if(!(a&FILE_ATTRIBUTE_DIRECTORY)){if(imageExtension(p))result.push_back(p);continue;}
        WIN32_FIND_DATAW d={};HANDLE h=FindFirstFileW((p+L"\\*").c_str(),&d);if(h==INVALID_HANDLE_VALUE)continue;
        do{if(!(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&imageExtension(d.cFileName))result.push_back(p+L"\\"+d.cFileName);}while(result.size()<4096&&FindNextFileW(h,&d));FindClose(h);
        if(result.size()>=4096)break;
    }
    std::sort(result.begin(),result.end());result.erase(std::unique(result.begin(),result.end()),result.end());return result;
}
inline size_t slideIndex(size_t count,long long step){if(!count)return 0;auto n=static_cast<long long>(count);return static_cast<size_t>((step%n+n)%n);}
inline std::vector<std::wstring> sequence(std::vector<std::wstring> paths,const State& s){if(s.shuffle){std::mt19937 random(s.seed);std::shuffle(paths.begin(),paths.end(),random);}return paths;}
inline std::wstring picture(const State& s,const std::wstring& id,const std::wstring& fallback){auto i=s.pictures.find(id);return !s.enabled?L"":i==s.pictures.end()?fallback:i->second;}
inline int fit(const State& s,const std::wstring& id,int fallback){auto i=s.fits.find(id);return i==s.fits.end()?fallback:i->second;}
inline long long slideStep(const State& s,const std::wstring& id,size_t monitor){auto i=s.slideOffsets.find(id);return s.advance+static_cast<long long>(monitor)+(i==s.slideOffsets.end()?0:i->second);}
}
