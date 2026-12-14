#pragma once
#include "programs-library.hpp"
#include <propkey.h>

namespace WindowsRecent {
using ProgramsMenu::Entry;
using ProgramsMenu::Library;

inline std::wstring processAppId(DWORD pid){
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return {};
    wchar_t id[130]={};
    UINT32 length=ARRAYSIZE(id);
    typedef LONG (WINAPI *QueryId)(HANDLE,UINT32*,PWSTR);
    static auto query=reinterpret_cast<QueryId>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetApplicationUserModelId"));
    bool found=query&&query(process,&length,id)==ERROR_SUCCESS;
    CloseHandle(process);
    return found?id:L"";
}

struct HostedApp {DWORD host;std::wstring id;};
inline BOOL CALLBACK findHostedApp(HWND child,LPARAM data){
    auto app=reinterpret_cast<HostedApp*>(data);
    DWORD pid=0;GetWindowThreadProcessId(child,&pid);
    if(pid!=app->host)app->id=processAppId(pid);
    return app->id.empty();
}

inline Entry identify(HWND window){
    Entry app;
    if(!window||!IsWindowVisible(window)||window==GetShellWindow())return app;
    window=GetAncestor(window,GA_ROOTOWNER);
    if(!window||(GetWindowLongPtrW(window,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)))return app;
    wchar_t cls[128]={};
    GetClassNameW(window,cls,ARRAYSIZE(cls));
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(!pid||pid==GetCurrentProcessId())return app;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return app;
    wchar_t path[32768];DWORD size=ARRAYSIZE(path);
    bool ok=QueryFullProcessImageNameW(process,0,path,&size)!=FALSE;
    CloseHandle(process);
    if(!ok)return app;
    std::wstring image(path,size);
    auto base=image.substr(image.find_last_of(L"\\/")+1);
    for(auto internal:{L"litestep.exe",L"popup-module-host.exe",L"tray-session.exe",L"native-shell-helper.exe",
        L"ShellExperienceHost.exe",L"StartMenuExperienceHost.exe",L"SearchHost.exe",L"TextInputHost.exe",
        L"conhost.exe",L"OpenConsole.exe",L"RuntimeBroker.exe",L"rundll32.exe",L"dllhost.exe",L"SystemShellHost.exe"})
        if(ProgramsMenu::same(base,internal))return app;
    if(ProgramsMenu::same(base,L"explorer.exe")&&wcscmp(cls,L"CabinetWClass")&&wcscmp(cls,L"ExploreWClass"))return app;

    std::wstring id=processAppId(pid);
    if(ProgramsMenu::same(base,L"ApplicationFrameHost.exe")){
        HostedApp hosted{pid,{}};
        EnumChildWindows(window,findHostedApp,reinterpret_cast<LPARAM>(&hosted));
        id=hosted.id;
        if(id.empty())return app;
    }
    bool packaged=ProgramsMenu::packageTarget(L"appid:"+id);
    app.path=packaged?L"appid:"+id:image;
    auto itemPath=packaged?L"shell:AppsFolder\\"+id:image;
    IShellItem2* item=nullptr;
    if(SUCCEEDED(SHCreateItemFromParsingName(itemPath.c_str(),nullptr,IID_PPV_ARGS(&item)))){
        PWSTR name=nullptr;
        if(!packaged)item->GetString(PKEY_FileDescription,&name);
        if(!name)item->GetDisplayName(SIGDN_NORMALDISPLAY,&name);
        if(name){app.name=name;CoTaskMemFree(name);}
        item->Release();
    }
    if(app.name.empty())app.name=packaged?id.substr(id.find(L'!')+1):base;
    if(app.name.size()>4&&ProgramsMenu::same(app.name.substr(app.name.size()-4),L".exe"))app.name.resize(app.name.size()-4);
    return app;
}

struct Monitor {
    HANDLE stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    std::shared_ptr<Library> history;
    HMODULE module=nullptr;
    explicit Monitor(const std::wstring& file):history(std::make_shared<Library>(file,true)){}
    ~Monitor(){if(stop)CloseHandle(stop);}
};
inline std::shared_ptr<Monitor>& slot(){static std::shared_ptr<Monitor> state;return state;}
inline Monitor*& observing(){static thread_local Monitor* state=nullptr;return state;}

inline void observe(HWND window){
    auto state=observing();
    if(!state||WaitForSingleObject(state->stop,0)!=WAIT_TIMEOUT)return;
    auto epoch=state->history->historyEpoch();
    auto app=identify(window);
    if(!app.path.empty()&&WaitForSingleObject(state->stop,0)==WAIT_TIMEOUT)
        state->history->launched(app,S_OK,epoch);
}
inline void CALLBACK foreground(HWINEVENTHOOK,DWORD,HWND window,LONG,LONG,DWORD,DWORD){
    try{observe(window);}catch(...){}
}
inline DWORD WINAPI worker(void* data){
    HMODULE module=nullptr;
    {
        std::unique_ptr<std::shared_ptr<Monitor>> ref(static_cast<std::shared_ptr<Monitor>*>(data));
        auto state=*ref;module=state->module;
        auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        observing()=state.get();
        HWINEVENTHOOK hook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,
            foreground,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
        if(hook){
            foreground(hook,EVENT_SYSTEM_FOREGROUND,GetForegroundWindow(),0,0,0,0);
            while(MsgWaitForMultipleObjects(1,&state->stop,FALSE,INFINITE,QS_ALLINPUT)==WAIT_OBJECT_0+1){
                MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
            }
            UnhookWinEvent(hook);
        }
        observing()=nullptr;if(SUCCEEDED(com))CoUninitialize();
    }
    FreeLibraryAndExitThread(module,0);return 0;
}
inline void start(const std::wstring& file){
    if(slot())return;
    auto state=std::make_shared<Monitor>(file);
    slot()=state;
    if(!state->stop||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&worker),&state->module))return;
    auto ref=new std::shared_ptr<Monitor>(state);
    HANDLE thread=CreateThread(nullptr,0,worker,ref,0,nullptr);
    if(thread)CloseHandle(thread);else{delete ref;FreeLibrary(state->module);}
}
inline void start(){
    if(slot())return;
    PWSTR local=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DONT_VERIFY,nullptr,&local)))return;
    std::wstring dir=std::wstring(local)+L"\\LiteStep";CoTaskMemFree(local);
    CreateDirectoryW(dir.c_str(),nullptr);start(dir+L"\\recent-apps.dat");
}
inline void stop(){if(slot()){SetEvent(slot()->stop);slot().reset();}}
}
