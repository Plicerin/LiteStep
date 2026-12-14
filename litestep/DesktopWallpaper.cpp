//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
//
// This is a part of the Litestep Shell source code.
//
// Copyright (C) 1998 (e)
// Copyright (C) 1997-2015  LiteStep Development Team
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//
//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
#include "../utility/common.h"
#include "DesktopWallpaper.h"
#include <Shlwapi.h>
#include "../utility/shellhlp.h"
#include <WinCrypt.h>
#include "../utility/wallpaper-state.hpp"

//
// Wrapper around SHCreateShellItemArrayFromIDLists.
// Until we drop XP support.
//
static HRESULT LSCreateShellItemArrayFromIDLists(UINT cidl, PCIDLIST_ABSOLUTE_ARRAY rgpidl,
                                          IShellItemArray **ppsiItemArray)
{
    typedef HRESULT (WINAPI* PROCTYPE)(UINT cidl, PCIDLIST_ABSOLUTE_ARRAY rgpidl,
                                       IShellItemArray **ppsiItemArray);
    static PROCTYPE proc = nullptr;

    if (proc == nullptr)
    {
        proc = (PROCTYPE)GetProcAddress(GetModuleHandle(_T("Shell32.dll")),
            "SHCreateShellItemArrayFromIDLists");
    }

    if (proc == nullptr)
    {
        return E_FAIL;
    }

    return proc(cidl, rgpidl, ppsiItemArray);
}


//
// Wrapper around SHGetValue to avoid having to declare extra variables.
//
static LSTATUS GetRegValue(HKEY key, LPCWSTR pszSubKey, LPCWSTR pszValue, DWORD dwType,
                           LPVOID pvData, DWORD cbData)
{
    return SHGetValue(key, pszSubKey, pszValue, &dwType, pvData, &cbData);
}


//
// DesktopWallpaper
//
DesktopWallpaper::DesktopWallpaper()
{
    m_uRefCount = 1;
    for (const auto& monitor : WallpaperState::monitors()) {
        MonitorData data = {};
        data.rRect = monitor.rect;
        data.uNumber = static_cast<UINT>(m_vMonitors.size()+1);
        StringCchCopyW(data.wzDeviceString, _countof(data.wzDeviceString), monitor.id.c_str());
        m_vMonitors.push_back(data);
    }
}


//
// ~DesktopWallpaper
//
DesktopWallpaper::~DesktopWallpaper()
{
}


//
// IUnknown::AddRef
// Increments the reference count for an interface on an object.
//
ULONG DesktopWallpaper::AddRef()
{
    return InterlockedIncrement(&m_uRefCount);
}


//
// IUnknown::Release
// Decrements the reference count for an interface on an object.
//
ULONG DesktopWallpaper::Release()
{
    if (InterlockedDecrement(&m_uRefCount) == 0)
    {
        delete this;
        return 0;
    }

    return m_uRefCount;
}


//
// IUnknown::QueryInterface
// Retrieves pointers to the supported interfaces on an object.
//
HRESULT DesktopWallpaper::QueryInterface(REFIID riid, void **ppvObject)
{
    if (ppvObject == nullptr)
    {
        return E_POINTER;
    }

    if (riid == IID_IUnknown)
    {
        *ppvObject = (IUnknown*)this;
    }
    else if (riid == IID_IDesktopWallpaper)
    {
        *ppvObject = (IDesktopWallpaper*)this;
    }
    else if (riid == IID_IDesktopWallpaperPrivate)
    {
        *ppvObject = (IDesktopWallpaperPrivate*)this;
    }
    else
    {
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    AddRef();
    return S_OK;
}


//
// IDesktopWallpaper::SetWallpaper
// Sets the desktop wallpaper for the specified monitor.
//
HRESULT DesktopWallpaper::SetWallpaper(LPCWSTR monitorID, LPCWSTR path)
{
    if (!path || !WallpaperState::safe(path)) return E_INVALIDARG;
    if (*path) { DWORD a=GetFileAttributesW(path); if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_DIRECTORY))return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND); }
    if(monitorID){UINT n=0;if(FAILED(GetMonitorNumber(monitorID,&n)))return E_INVALIDARG;}
    return WallpaperState::update([&](WallpaperState::State& state)->HRESULT {
        state.enabled=true;state.slideshow=false;
        if(!monitorID || WallpaperState::monitors().size()==1){
            if(!SystemParametersInfoW(SPI_SETDESKWALLPAPER,0,const_cast<LPWSTR>(path),SPIF_UPDATEINIFILE|SPIF_SENDCHANGE))return HRESULT_FROM_WIN32(GetLastError());
            state.pictures.clear();
        }else state.pictures[monitorID]=path;
        return WallpaperState::setWindowsMode(0);
    });
}


//
// IDesktopWallpaper::GetWallpaper
// Retrives the current wallpaper at the specified monitor
//
HRESULT DesktopWallpaper::GetWallpaper(LPCWSTR monitorID, LPWSTR* path)
{
    if(!path)return E_POINTER;*path=nullptr;
    if(monitorID){UINT n=0;if(FAILED(GetMonitorNumber(monitorID,&n)))return E_INVALIDARG;}
    const auto state=WallpaperState::current();auto fallback=WallpaperState::windowsPicture();
    bool different=false;std::wstring result;
    if(monitorID) {
        result=WallpaperState::picture(state,monitorID,fallback);
        if(state.enabled&&state.slideshow){auto images=WallpaperState::sequence(WallpaperState::images(state.sources),state);UINT number=1;GetMonitorNumber(monitorID,&number);result=images.empty()?L"":images[WallpaperState::slideIndex(images.size(),WallpaperState::slideStep(state,monitorID,number-1))];}
    }
    else {
        auto displays=WallpaperState::monitors();
        if(!displays.empty())result=WallpaperState::picture(state,displays[0].id,fallback);
        for(auto& display:displays)if(WallpaperState::picture(state,display.id,fallback)!=result)different=true;
        if(different||(state.enabled&&state.slideshow))result.clear();
    }
    HRESULT hr=SHStrDupW(result.c_str(),path);
    return FAILED(hr)?hr:(!monitorID&&(different||(state.enabled&&state.slideshow)))?S_FALSE:S_OK;
}


//
// IDesktopWallpaper::GetMonitorDevicePathAt
// Retrives a string which uniquely identifies the specified monitor.
//
HRESULT DesktopWallpaper::GetMonitorDevicePathAt(UINT index, LPWSTR* id)
{
    if(!id)return E_POINTER;*id=nullptr;auto displays=WallpaperState::monitors();
    return index>=displays.size()?E_INVALIDARG:SHStrDupW(displays[index].id.c_str(),id);
}


//
// IDesktopWallpaper::GetMonitorDevicePathCount
// Retrives the number of monitors.
//
HRESULT DesktopWallpaper::GetMonitorDevicePathCount(LPUINT count)
{
    if(!count)return E_POINTER;*count=static_cast<UINT>(WallpaperState::monitors().size());return S_OK;
}


//
// IDesktopWallpaper::GetMonitorRECT
// Retrives the rectangle of a particular monitor.
//
HRESULT DesktopWallpaper::GetMonitorRECT(LPCWSTR id, tagRECT* rect)
{
    if(!rect)return E_POINTER;if(!id)return E_INVALIDARG;
    for(auto& m:WallpaperState::monitors())if(!_wcsicmp(m.id.c_str(),id)){*rect=m.rect;return S_OK;}return E_INVALIDARG;
}


//
// IDesktopWallpaper::SetBackgroundColor
// Sets the desktop background color.
//
HRESULT DesktopWallpaper::SetBackgroundColor(ULONG uColor)
{
    WCHAR wzColor[64] = {};
    StringCchPrintfW(wzColor, _countof(wzColor), L"%d %d %d", uColor & 0xFF, (uColor >> 8) & 0xFF, (uColor >> 16) & 0xFF);
    SHSetValue(HKEY_CURRENT_USER, L"Control Panel\\Colors", L"Background", REG_SZ,
        wzColor, (DWORD)(wcslen(wzColor)+1)*sizeof(wzColor[0]));
    int index = COLOR_DESKTOP;
    COLORREF color = uColor;
    if (!SetSysColors(1, &index, &color)) return HRESULT_FROM_WIN32(GetLastError());
    PostMessage(GetLitestepWnd(), LM_WALLPAPERCHANGE, NULL, NULL);
    return S_OK;
}


//
// IDesktopWallpaper::GetBackgroundColor
// Retrives the desktop background color.
//
HRESULT DesktopWallpaper::GetBackgroundColor(PULONG puColor)
{
    if (puColor == nullptr)
    {
        return E_POINTER;
    }

    WCHAR wzColor[64] = L"0 0 0";
    GetRegValue(HKEY_CURRENT_USER, L"Control Panel\\Colors", L"Background", REG_SZ, wzColor,
        sizeof(wzColor));

    ULONG uRed, uGreen, uBlue;
    LPWSTR pEndPtr;
    uRed = wcstoul(wzColor, &pEndPtr, 10);
    uGreen = wcstoul(pEndPtr, &pEndPtr, 10);
    uBlue = wcstoul(pEndPtr, &pEndPtr, 10);

    *puColor = (uBlue << 16) | (uGreen << 8) | uRed;
    return S_OK;
}


//
// IDesktopWallpaper::SetPosition
// Sets the wallpapers style and tiling options.
//
HRESULT DesktopWallpaper::SetPosition(DESKTOP_WALLPAPER_POSITION position)
{
    LPCWSTR pwzStyle = L"0";
    LPCWSTR pwzTile = L"0";

    switch (position)
    {
    case DWPOS_CENTER:
        {
        }
        break;

    case DWPOS_FILL:
        {
            pwzStyle = L"10";
        }
        break;

    case DWPOS_FIT:
        {
            pwzStyle = L"6";
        }
        break;

    case DWPOS_SPAN:
        {
            pwzStyle = L"22";
        }
        break;

    case DWPOS_STRETCH:
        {
            pwzStyle = L"2";
        }
        break;

    case DWPOS_TILE:
        {
            pwzTile = L"1";
        }
        break;

    default:
        {
        }
        return E_INVALIDARG;
    }

    SHSetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallpaperStyle", REG_SZ,
        pwzStyle, (DWORD)(wcslen(pwzStyle)+1)*sizeof(pwzStyle[0]));
    SHSetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"TileWallpaper", REG_SZ,
        pwzTile, (DWORD)(wcslen(pwzTile)+1)*sizeof(pwzTile[0]));
    WCHAR wallpaper[MAX_PATH] = {};
    if (!SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wallpaper, 0) ||
        !SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, wallpaper, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE))
        return HRESULT_FROM_WIN32(GetLastError());
    PostMessage(GetLitestepWnd(), LM_WALLPAPERCHANGE, NULL, NULL);
    return WallpaperState::update([](WallpaperState::State& state)->HRESULT{state.fits.clear();return S_OK;});
}


//
// IDesktopWallpaper::GetPosition
// Gets the current wallpaper style and tiling mode.
//
HRESULT DesktopWallpaper::GetPosition(DESKTOP_WALLPAPER_POSITION* pPosition)
{
    if (pPosition == nullptr)
    {
        return E_POINTER;
    }

    WCHAR wzStyle[64] = L"0", wzTiling[64] = L"0";
    GetRegValue(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallpaperStyle", REG_SZ, wzStyle,
        sizeof(wzStyle));
    GetRegValue(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"TileWallpaper", REG_SZ, wzTiling,
        sizeof(wzTiling));

    if (*wzTiling == L'1')
    {
        *pPosition = DWPOS_TILE;
    }
    else if (_wcsicmp(wzStyle, L"0") == 0)
    {
        *pPosition = DWPOS_CENTER;
    }
    else if (_wcsicmp(wzStyle, L"2") == 0)
    {
        *pPosition = DWPOS_STRETCH;
    }
    else if (_wcsicmp(wzStyle, L"6") == 0)
    {
        *pPosition = DWPOS_FIT;
    }
    else if (_wcsicmp(wzStyle, L"10") == 0)
    {
        *pPosition = DWPOS_FILL;
    }
    else if (_wcsicmp(wzStyle, L"22") == 0)
    {
        *pPosition = DWPOS_SPAN;
    }
    else
    {
        *pPosition = DWPOS_CENTER;
    }

    return S_OK;
}


//
// IDesktopWallpaper::SetSlideshow
//
//
HRESULT DesktopWallpaper::SetSlideshow(IShellItemArray* items)
{
    if(!items)return E_INVALIDARG;DWORD count=0;HRESULT hr=items->GetCount(&count);
    if(FAILED(hr))return hr;if(!count||count>4096)return E_INVALIDARG;
    std::vector<std::wstring> sources;std::wstring parent;
    for(DWORD i=0;i<count;++i){
        IShellItem* item=nullptr;hr=items->GetItemAt(i,&item);if(FAILED(hr))return hr;
        LPWSTR path=nullptr;hr=item->GetDisplayName(SIGDN_FILESYSPATH,&path);item->Release();if(FAILED(hr))return hr;
        std::wstring source(path);CoTaskMemFree(path);if(!WallpaperState::safe(source))return E_INVALIDARG;
        DWORD a=GetFileAttributesW(source.c_str());if(a==INVALID_FILE_ATTRIBUTES)return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
        if(a&FILE_ATTRIBUTE_DIRECTORY){if(count!=1)return E_INVALIDARG;}
        else{auto split=source.find_last_of(L"\\/");auto folder=source.substr(0,split);if(i&&_wcsicmp(parent.c_str(),folder.c_str()))return E_INVALIDARG;parent=folder;}
        sources.push_back(source);
    }
    return WallpaperState::update([&](WallpaperState::State& s)->HRESULT{s.sources=sources;s.slideshow=true;s.enabled=true;s.pictures.clear();s.slideOffsets.clear();s.advance=0;s.seed=GetTickCount();return WallpaperState::setWindowsMode(2);});
}


//
// IDesktopWallpaper::GetSlideshow
//
//
HRESULT DesktopWallpaper::GetSlideshow(IShellItemArray** items)
{
    if(!items)return E_POINTER;*items=nullptr;auto state=WallpaperState::load();
    // A successful HRESULT must provide an IShellItemArray. themeui releases
    // that object even for S_FALSE, so S_FALSE/null crashes Windows Settings.
    // Retain configured slideshow sources while picture/solid mode is active.
    if(state.sources.empty())return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    std::vector<PIDLIST_ABSOLUTE> ids;HRESULT hr=S_OK;
    for(auto& path:state.sources){PIDLIST_ABSOLUTE id=nullptr;hr=SHParseDisplayName(path.c_str(),nullptr,&id,0,nullptr);if(FAILED(hr))break;ids.push_back(id);}
    if(SUCCEEDED(hr))hr=LSCreateShellItemArrayFromIDLists(static_cast<UINT>(ids.size()),reinterpret_cast<PCIDLIST_ABSOLUTE_ARRAY>(ids.data()),items);
    for(auto id:ids)CoTaskMemFree(id);return hr;
}


//
// IDesktopWallpaper::SetSlideshowOptions
//
//
HRESULT DesktopWallpaper::SetSlideshowOptions(DESKTOP_SLIDESHOW_OPTIONS options, UINT interval)
{
    if((static_cast<UINT>(options)&~DSO_SHUFFLEIMAGES)||interval<1000||interval>86400000)return E_INVALIDARG;
    return WallpaperState::update([&](WallpaperState::State& s)->HRESULT{s.interval=interval;s.shuffle=(options&DSO_SHUFFLEIMAGES)!=0;return S_OK;});
}


//
// IDesktopWallpaper::GetSlideshowOptions
//
//
HRESULT DesktopWallpaper::GetSlideshowOptions(DESKTOP_SLIDESHOW_OPTIONS* options, LPUINT interval)
{
    if(!options||!interval)return E_POINTER;auto s=WallpaperState::load();*interval=s.interval;*options=static_cast<DESKTOP_SLIDESHOW_OPTIONS>(s.shuffle?DSO_SHUFFLEIMAGES:0);return S_OK;
}


//
// IDesktopWallpaper::AdvanceSlideshow
//
//
HRESULT DesktopWallpaper::AdvanceSlideshow(LPCWSTR monitor, DESKTOP_SLIDESHOW_DIRECTION direction)
{
    if(direction!=DSD_FORWARD&&direction!=DSD_BACKWARD)return E_INVALIDARG;
    if(monitor){UINT n=0;if(FAILED(GetMonitorNumber(monitor,&n)))return E_INVALIDARG;}
    return WallpaperState::update([&](WallpaperState::State& s)->HRESULT{if(!s.slideshow)return E_UNEXPECTED;if(monitor)s.slideOffsets[monitor]+=(direction==DSD_FORWARD?1:-1);else s.advance+=(direction==DSD_FORWARD?1:-1);return S_OK;});
}


//
// IDesktopWallpaper::GetStatus
//
//
HRESULT DesktopWallpaper::GetStatus(DESKTOP_SLIDESHOW_STATE* status)
{
    if(!status)return E_POINTER;auto s=WallpaperState::current();*status=static_cast<DESKTOP_SLIDESHOW_STATE>((s.enabled?DSS_ENABLED:0)|(s.slideshow?DSS_SLIDESHOW:0));return S_OK;
}


//
// IDesktopWallpaper::Enable
//
//
HRESULT DesktopWallpaper::Enable(BOOL enabled)
{
    return WallpaperState::update([&](WallpaperState::State& s)->HRESULT{s.enabled=enabled!=FALSE;return WallpaperState::setWindowsMode(!s.enabled?1:s.slideshow?2:0);});
}


//
// IDesktopWallpaperPrivate::??
// Never seen anything call this.
// Experiments with explorer, makes this seem like an alias of SetWallpaper
//
HRESULT DesktopWallpaper::SetWallpaper2(LPCWSTR pwzMonitor, LPCWSTR pwzWallpaper)
{
    return SetWallpaper(pwzMonitor, pwzWallpaper);
}


//
// IDesktopWallpaperPrivate::??
// Likes to give me E_PENDING. Does not care about parameters, not sure it actually
// takes any.
//
HRESULT DesktopWallpaper::PrivateB(LPVOID)
{
    return E_NOTIMPL;
}


//
// IDesktopWallpaperPrivate::??
// Called by the Color and Appearance dialog when you select the automatic
// DWM color
//
HRESULT DesktopWallpaper::GetWallpaperColor(PULONG puColor)
{
    // TODO::We may need to actually compute the DWM colorization here...
    if (puColor == nullptr)
    {
        return E_POINTER;
    }

    DWORD dwColor = 0;
    GetRegValue(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"ImageColor", REG_DWORD, &dwColor,
        sizeof(DWORD));
    *puColor = dwColor;

    return S_OK;
}


//
// IDesktopWallpaperPrivate::??
// Seems to set the 2nd parameter to the monitor "#"
//
HRESULT DesktopWallpaper::GetMonitorNumber(LPCWSTR id, LPUINT number)
{
    if(!number)return E_POINTER;if(!id)return E_INVALIDARG;
    auto displays=WallpaperState::monitors();for(size_t i=0;i<displays.size();++i)if(!_wcsicmp(displays[i].id.c_str(),id)){*number=static_cast<UINT>(i+1);return S_OK;}return E_INVALIDARG;
}


//
// IDesktopWallpaperPrivate::??
// Called when you change themes.
// Explorer tends to return S_OK, in my own tests. Not really sure what it does.
// Can't decipher params. Might be bogus.
//
HRESULT DesktopWallpaper::PrivateE(LPVOID, LPVOID, LPVOID)
{
    return E_NOTIMPL;
}


//
// IDesktopWallpaperPrivate::??
// This function might exist.
//
HRESULT DesktopWallpaper::PrivateF(LPVOID)
{
    return E_NOTIMPL;
}


//
// IDesktopWallpaperPrivate::??
// Pretty sure this does not actually exist
//
HRESULT DesktopWallpaper::PrivateG(LPVOID)
{
    return E_NOTIMPL;
}


//
// IDesktopWallpaperPrivate::??
// Pretty sure this doesn't exist either
//
HRESULT DesktopWallpaper::PrivateH(LPVOID)
{
    return E_NOTIMPL;
}
