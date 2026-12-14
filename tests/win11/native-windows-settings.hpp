#pragma once
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
#include <string>
namespace WindowsSettings {
inline bool settingsProcess(HWND window){
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return false;
    wchar_t path[32768]={},windows[MAX_PATH]={};DWORD length=32768;bool read=QueryFullProcessImageNameW(process,0,path,&length)!=FALSE;CloseHandle(process);GetWindowsDirectoryW(windows,MAX_PATH);
    return read&&!_wcsicmp(path,(std::wstring(windows)+L"\\ImmersiveControlPanel\\SystemSettings.exe").c_str());
}
inline HWND visibleWindow(){
    HWND found=nullptr;EnumWindows([](HWND root,LPARAM data)->BOOL{
        if(!IsWindowVisible(root)||IsIconic(root))return TRUE;
        // Suspended Settings can retain a WS_VISIBLE CoreWindow which DWM
        // deliberately cloaks. It is not a successful, displayed application.
        DWORD cloaked=0;if(SUCCEEDED(DwmGetWindowAttribute(root,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return TRUE;
        if(settingsProcess(root)){*reinterpret_cast<HWND*>(data)=root;return FALSE;}
        struct Children{HWND root;HWND* found;} children={root,reinterpret_cast<HWND*>(data)};
        EnumChildWindows(root,[](HWND child,LPARAM value)->BOOL{auto c=reinterpret_cast<Children*>(value);if(IsWindowVisible(child)&&settingsProcess(child)){*c->found=c->root;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&children));
        return *reinterpret_cast<HWND*>(data)==nullptr;
    },reinterpret_cast<LPARAM>(&found));return found;
}
inline bool waitForWindow(DWORD milliseconds){auto until=GetTickCount64()+milliseconds;do{if(visibleWindow())return true;Sleep(200);}while(GetTickCount64()<until);return false;}
inline HRESULT open(){
    IApplicationActivationManager* manager=nullptr;HRESULT result=CoCreateInstance(CLSID_ApplicationActivationManager,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&manager));
    if(SUCCEEDED(result)){DWORD pid=0;CoAllowSetForegroundWindow(manager,nullptr);result=manager->ActivateApplication(L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel",L"",AO_NOERRORUI,&pid);manager->Release();}
    if(SUCCEEDED(result)&&waitForWindow(5000))return S_OK;
    SHELLEXECUTEINFOW info={sizeof(info)};info.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;info.lpFile=L"ms-settings:";info.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&info))return HRESULT_FROM_WIN32(GetLastError());
    return waitForWindow(5000)?S_OK:HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
inline HRESULT openPage(const wchar_t* uri){
    // ShellExecute alone can report success without displaying Settings when
    // Explorer is not the shell. Deliver the protocol to Settings directly.
    IApplicationActivationManager* manager=nullptr;IShellItem* item=nullptr;IShellItemArray* items=nullptr;
    HRESULT result=CoCreateInstance(CLSID_ApplicationActivationManager,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&manager));
    if(SUCCEEDED(result))result=SHCreateItemFromParsingName(uri,nullptr,IID_PPV_ARGS(&item));
    if(SUCCEEDED(result))result=SHCreateShellItemArrayFromShellItem(item,IID_PPV_ARGS(&items));
    if(SUCCEEDED(result)){DWORD pid=0;CoAllowSetForegroundWindow(manager,nullptr);result=manager->ActivateForProtocol(L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel",items,&pid);}
    if(items)items->Release();if(item)item->Release();if(manager)manager->Release();
    if(SUCCEEDED(result)&&waitForWindow(5000))return S_OK;
    SHELLEXECUTEINFOW info={sizeof(info)};info.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;
    info.lpFile=uri;info.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&info))return HRESULT_FROM_WIN32(GetLastError());
    return waitForWindow(5000)?S_OK:HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
inline HRESULT openBackground(){return openPage(L"ms-settings:personalization-background");}
}
