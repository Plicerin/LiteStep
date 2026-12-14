#pragma once
#include <shlobj.h>
#include <shlwapi.h>
#pragma comment(lib,"shlwapi.lib")
#include "native-windows-settings.hpp"
namespace DockActions {
inline HRESULT launch(const wchar_t* file,const wchar_t* args=nullptr){SHELLEXECUTEINFOW s={sizeof(s)};s.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;s.lpFile=file;s.lpParameters=args;s.nShow=SW_SHOWNORMAL;return ShellExecuteExW(&s)?S_OK:HRESULT_FROM_WIN32(GetLastError());}
inline HRESULT folder(REFKNOWNFOLDERID id){PWSTR path=nullptr;auto hr=SHGetKnownFolderPath(id,0,nullptr,&path);if(SUCCEEDED(hr)){hr=launch(path);CoTaskMemFree(path);}return hr;}
inline HRESULT media(){
    wchar_t player[32768]={};DWORD count=_countof(player);
    if(SUCCEEDED(AssocQueryStringW(ASSOCF_NONE,ASSOCSTR_EXECUTABLE,L".mp3",L"open",player,&count))&&GetFileAttributesW(player)!=INVALID_FILE_ATTRIBUTES){auto hr=launch(player);if(SUCCEEDED(hr))return hr;}
    IApplicationActivationManager* manager=nullptr;auto hr=CoCreateInstance(CLSID_ApplicationActivationManager,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&manager));
    if(SUCCEEDED(hr)){DWORD pid=0;hr=manager->ActivateApplication(L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic",L"",AO_NOERRORUI,&pid);manager->Release();if(SUCCEEDED(hr))return hr;}
    wchar_t program[MAX_PATH]={};ExpandEnvironmentStringsW(L"%ProgramFiles%\\Windows Media Player\\wmplayer.exe",program,MAX_PATH);return launch(program);
}
inline bool valid(const std::wstring& action){return action==L"home"||action==L"web"||action==L"files"||action==L"documents"||action==L"music"||action==L"media"||action==L"settings"||action==L"notes"||action==L"recycle"||action==L"background"||action==L"sound"||action==L"network";}
inline HRESULT run(const std::wstring& action){
    if(action==L"home")return folder(FOLDERID_Profile);
    if(action==L"documents")return folder(FOLDERID_Documents);
    if(action==L"music")return folder(FOLDERID_Music);
    if(action==L"files")return launch(L"explorer.exe",L"shell:MyComputerFolder");
    if(action==L"recycle")return launch(L"explorer.exe",L"shell:RecycleBinFolder");
    if(action==L"web")return launch(L"https://www.bing.com");
    if(action==L"notes")return launch(L"notepad.exe");
    if(action==L"media")return media();
    if(action==L"settings")return WindowsSettings::open();
    if(action==L"background")return WindowsSettings::openPage(L"ms-settings:personalization-background");
    if(action==L"sound")return WindowsSettings::openPage(L"ms-settings:sound");
    if(action==L"network")return WindowsSettings::openPage(L"ms-settings:network-status");
    return E_INVALIDARG;
}
}
