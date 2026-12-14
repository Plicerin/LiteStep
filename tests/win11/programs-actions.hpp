#pragma once
#include "programs-library.hpp"
namespace ProgramsMenu {
enum class Action:UINT {Open=1,Administrator,Location,Pin};
inline bool canElevate(const Entry& e){auto dot=e.path.find_last_of(L'.');if(dot==e.path.npos)return false;auto ext=e.path.substr(dot);return !_wcsicmp(ext.c_str(),L".lnk")||!_wcsicmp(ext.c_str(),L".exe");}
inline UINT refreshMessage(){static UINT message=RegisterWindowMessageW(L"LiteStep.ProgramsMenu.Refresh.1");return message;}
inline HMENU contextMenu(const Entry& e,bool pinned,bool available){
    HMENU menu=CreatePopupMenu();if(!menu)return nullptr;UINT normal=MF_STRING|(available?MF_ENABLED:MF_GRAYED);
    AppendMenuW(menu,normal,UINT(Action::Open),L"&Open");
    AppendMenuW(menu,MF_STRING|(available&&canElevate(e)?MF_ENABLED:MF_GRAYED),UINT(Action::Administrator),L"Run as &administrator");
    AppendMenuW(menu,normal,UINT(Action::Location),L"Open file &location");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,UINT(Action::Pin),pinned?L"&Unpin":L"&Pin to Programs");return menu;
}
inline HRESULT invoke(const Entry& e,Action action){
    if(action!=Action::Open&&action!=Action::Administrator&&action!=Action::Location)return E_INVALIDARG;
    if(packageTarget(e.path)){
        if(action!=Action::Open)return E_INVALIDARG;
        IApplicationActivationManager* manager=nullptr;
        HRESULT hr=CoCreateInstance(CLSID_ApplicationActivationManager,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&manager));
        if(SUCCEEDED(hr)){DWORD pid=0;hr=manager->ActivateApplication(e.path.c_str()+6,nullptr,AO_NONE,&pid);manager->Release();}
        return hr;
    }
    auto attributes=GetFileAttributesW(e.path.c_str());if(attributes==INVALID_FILE_ATTRIBUTES)return HRESULT_FROM_WIN32(GetLastError());
    if(action==Action::Administrator&&!canElevate(e))return E_INVALIDARG;
    if(action==Action::Location){PIDLIST_ABSOLUTE item=nullptr;auto hr=SHParseDisplayName(e.path.c_str(),nullptr,&item,0,nullptr);if(SUCCEEDED(hr)){hr=SHOpenFolderAndSelectItems(item,0,nullptr,0);CoTaskMemFree(item);}return hr;}
    SHELLEXECUTEINFOW info={sizeof(info)};info.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;
    info.lpVerb=action==Action::Administrator?L"runas":L"open";info.lpFile=e.path.c_str();info.nShow=SW_SHOWNORMAL;
    return ShellExecuteExW(&info)?S_OK:HRESULT_FROM_WIN32(GetLastError());
}
struct Launch {Entry entry;Action action;std::shared_ptr<Library> preferences;unsigned long long epoch;HMODULE module;};
inline DWORD WINAPI launchWorker(void* value){
    HMODULE module=nullptr;
    {std::unique_ptr<Launch> request(static_cast<Launch*>(value));module=request->module;
     auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
     HRESULT hr=FAILED(com)?com:invoke(request->entry,request->action);
     if(SUCCEEDED(hr)&&request->preferences&&request->action!=Action::Location)request->preferences->launched(request->entry,hr,request->epoch);
     if(FAILED(hr)&&hr!=HRESULT_FROM_WIN32(ERROR_CANCELLED)){wchar_t text[400];swprintf_s(text,L"Could not open %s (0x%08X). The shortcut may be unavailable or may not support this action.",request->entry.name.substr(0,160).c_str(),unsigned(hr));MessageBoxW(nullptr,text,L"LiteStep Programs",MB_OK|MB_ICONERROR);}
     if(SUCCEEDED(com))CoUninitialize();}
    if(module)FreeLibraryAndExitThread(module,0);return 0;
}
inline bool launch(const Entry& e,Action action,const std::shared_ptr<Library>& prefs){
    HMODULE module=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&launchWorker),&module))return false;
    auto request=new Launch{e,action,prefs,prefs?prefs->historyEpoch():0,module};HANDLE thread=CreateThread(nullptr,0,launchWorker,request,0,nullptr);
    if(!thread){delete request;FreeLibrary(module);return false;}AllowSetForegroundWindow(GetCurrentProcessId());CloseHandle(thread);return true;
}
}
