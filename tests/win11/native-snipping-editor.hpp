#pragma once
#include <windows.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <wrl/client.h>
#include <appmodel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <string>
#include <vector>
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"windowsapp.lib")
namespace SnippingEditor {
inline bool snippingProcess(DWORD pid){HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return false;wchar_t family[512]={};UINT32 length=512;LONG result=GetPackageFamilyName(process,&length,family);CloseHandle(process);return result==ERROR_SUCCESS&&!wcscmp(family,L"Microsoft.ScreenSketch_8wekyb3d8bbwe");}
inline HWND visibleWindow(DWORD pid){
    struct Find{DWORD pid;HWND found;} find={pid,nullptr};EnumWindows([](HWND h,LPARAM l)->BOOL{auto f=reinterpret_cast<Find*>(l);DWORD id=0,cloaked=0;GetWindowThreadProcessId(h,&id);if(!IsWindowVisible(h)||IsIconic(h)||(f->pid?id!=f->pid:!snippingProcess(id)))return TRUE;
        RECT r={};GetWindowRect(h,&r);if(r.right-r.left<100||r.bottom-r.top<100)return TRUE;
        if(SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return TRUE;f->found=h;return FALSE;
    },reinterpret_cast<LPARAM>(&find));return find.found;
}
class Session {
    // LaunchFileAsync acknowledges activation before the editor has consumed
    // its marshalled StorageFile. Retain both the COM apartment/process and
    // file references until the LiteStep session ends, including retries.
    std::vector<winrt::Windows::Storage::StorageFile> images;
public:
HRESULT open(const std::wstring& file){
    // Target the registered app through the modern file launcher. Direct
    // ActivateForFile rejects newer desktop-packaged Snipping Tool builds.
    if(file.size()<7||file[1]!=L':'||file[2]!=L'\\'||_wcsicmp(file.substr(file.size()-4).c_str(),L".png"))return E_INVALIDARG;
    DWORD attributes=GetFileAttributesW(file.c_str());if(attributes==INVALID_FILE_ATTRIBUTES)return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return E_INVALIDARG;
    try{auto image=winrt::Windows::Storage::StorageFile::GetFileFromPathAsync(file).get();winrt::Windows::System::LauncherOptions options;options.TargetApplicationPackageFamilyName(L"Microsoft.ScreenSketch_8wekyb3d8bbwe");
        images.push_back(image);
        if(!winrt::Windows::System::Launcher::LaunchFileAsync(image,options).get()){images.pop_back();return HRESULT_FROM_WIN32(ERROR_NO_ASSOCIATION);}
    }catch(const winrt::hresult_error& error){return error.code();}
    ULONGLONG until=GetTickCount64()+5000;do{if(auto h=visibleWindow(0)){SetForegroundWindow(h);return S_OK;}Sleep(100);}while(GetTickCount64()<until);
    return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}
};
}
