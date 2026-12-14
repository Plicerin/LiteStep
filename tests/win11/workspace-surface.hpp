#pragma once
// The real-session supervisor supplies a Windows desktop GUID. Paths are read
// only from the corresponding local profile, never interpreted as commands.
namespace WorkspaceSurface {
constexpr ULONG_PTR Packet = 0x4C535750; // LSWP
static std::wstring currentId, wallpaper, iconFolder, source, wallpaperFit;

inline bool available(const std::wstring& path,bool folder){
    if(path.empty() || (folder && !_wcsicmp(path.c_str(),L"Desktop")))return true;
    if(path.size()>=MAX_PATH || PathIsRelativeW(path.c_str()))return false;
    DWORD attributes=GetFileAttributesW(path.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES && bool(attributes & FILE_ATTRIBUTE_DIRECTORY)==folder;
}

inline LRESULT apply(const COPYDATASTRUCT* packet){
    if(!packet || packet->dwData!=Packet || packet->cbData!=sizeof(GUID) || !packet->lpData)return 0;
    if(!nativeShellApi || (!traySession && !isolatedDesktop()))return 0;
    GUID id;memcpy(&id,packet->lpData,sizeof(id));
    wchar_t guid[40]={};
    if(IsEqualGUID(id,GUID_NULL)||!StringFromGUID2(id,guid,_countof(guid)))return 0;
    const std::wstring key(guid+1,36);
    std::wstring path=directory+L"..\\workspace-profiles\\"+key+L".rc";
    std::wstring text;
    if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES){
        try{text=DesktopSettings::read(path);}catch(...){return 0;}
    }else{
        DWORD error=GetLastError();
        if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PATH_NOT_FOUND)return 0;
    }
    auto image=DesktopSettings::unquote(DesktopSettings::value(text,L"Wallpaper"));
    auto folder=DesktopSettings::unquote(DesktopSettings::value(text,L"IconFolder"));
    auto mode=DesktopSettings::unquote(DesktopSettings::value(text,L"WallpaperSource",image.empty()?L"Default":L"Picture"));
    auto fit=DesktopSettings::unquote(DesktopSettings::value(text,L"WallpaperFit",L"10"));
    if(mode!=L"Default"&&mode!=L"Windows"&&mode!=L"Picture")return 0;
    if(fit!=L"0"&&fit!=L"2"&&fit!=L"6"&&fit!=L"10"&&fit!=L"22")return 0;
    if(mode!=L"Picture")image.clear();
    bool unavailable=false;
    if(!available(image,false)){image.clear();unavailable=true;}
    if(!available(folder,true)){folder.clear();unavailable=true;}
    if(currentId==key&&wallpaper==image&&iconFolder==folder&&source==mode&&wallpaperFit==fit)return unavailable?2:1;

    if(iconEnabled && (currentId!=key||folder!=iconFolder)){
        auto applyIcons=reinterpret_cast<BOOL(__cdecl*)(LPCWSTR,LPCWSTR)>(GetProcAddress(GetModuleHandleW(L"nIcon-compat.dll"),"ApplyIconWorkspaceW"));
        if(!applyIcons || !applyIcons(key.c_str(),folder.c_str()))return 0;
    }
    if(!currentId.empty())RemovePropW(host,(L"LiteStep.Workspace."+currentId).c_str());
    currentId=key;wallpaper=image;iconFolder=folder;source=mode;wallpaperFit=fit;
    wchar_t base[MAX_PATH]={};
    shellSymbol<NativeRun::Theme::ReadString>(nativeShellApi,"GetRCStringW")(L"DesktopPreviewWallpaper",base,L"",MAX_PATH);
    desktopWallpaper=mode==L"Windows"?L"":image.empty()?std::wstring(base):image;
    if(!image.empty())desktopWallpaperStyle=fit;
    else{shellSymbol<NativeRun::Theme::ReadString>(nativeShellApi,"GetRCStringW")(L"DesktopPreviewWallpaperStyle",base,L"10",MAX_PATH);desktopWallpaperStyle=base;}
    if(deskWindow&&(desktopSurfaceEnabled||workspaceWallpaperFixture))SendMessageW(deskWindow,WM_SETTINGCHANGE,SPI_SETDESKWALLPAPER,0);
    SetPropW(host,(L"LiteStep.Workspace."+key).c_str(),reinterpret_cast<HANDLE>(1));
    return unavailable?2:1;
}
}
