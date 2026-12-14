#pragma once
// LiteStep-owned shortcuts, independent of connected devices. Ejection stays with Windows.
namespace DeviceTray {
constexpr UINT callback=WM_APP+500,bluetooth=0xB101,hardware=0xB102;
constexpr UINT_PTR refreshTimer=71, reportTimer=72;
static LSNOTIFYICONDATAW items[2]={};
static ULONGLONG lastRequest=0;
inline std::wstring systemFile(const wchar_t* name){
    wchar_t dir[MAX_PATH]={};
    UINT n=GetSystemDirectoryW(dir,MAX_PATH);
    return n&&n<MAX_PATH?std::wstring(dir)+L"\\"+name:L"";
}
// A negative index selects a named RT_GROUP_ICON number. Index zero in
// bthprops.cpl is the warning triangle, even on a healthy Bluetooth adapter.
inline HICON artwork(const wchar_t* file,int resource,int size){
    const auto path=systemFile(file);
    HICON icon=nullptr;
    if(!path.empty() && PrivateExtractIconsW(path.c_str(),-resource,size,size,&icon,nullptr,1,0)==1)
        return icon;
    return nullptr;
}
inline HICON deviceIcon(UINT id,int size){
    if(id==hardware)return artwork(L"hotplug.dll",100,size);
    if(id!=bluetooth)return nullptr;
    if(auto icon=artwork(L"bthprops.cpl",151,size))return icon;
    return artwork(L"fsquirt.exe",107,size);
}
inline void add(LSNOTIFYICONDATAW& n,HWND owner,UINT id,const wchar_t* tip){
    if(n.hIcon)return;
    n.cbSize=sizeof(n);n.hWnd=owner;n.uID=id;
    n.uFlags=NIF_MESSAGE|NIF_TIP|NIF_ICON;n.uCallbackMessage=callback;
    wcscpy_s(n.szTip,tip);
    n.hIcon=deviceIcon(id,previewTrayIconSize);
    if(n.hIcon)
        trayDispatch(LM_SYSTRAYW,NIM_ADD,reinterpret_cast<LPARAM>(&n));
    else {n.hIcon=nullptr;printf("Device tray artwork unavailable: id=%u\n",id);}
}
inline void request(HWND owner){
    DWORD pid=0;
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&pid);
    if(pid!=GetCurrentProcessId()||privateSessionFixture())return;
    const auto now=GetTickCount64();
    if(lastRequest&&now-lastRequest<2500)return;
    lastRequest=now;
    add(items[0],owner,bluetooth,L"Bluetooth settings");
    add(items[1],owner,hardware,L"Safely Remove Hardware (USB)");
    if(UINT message=RegisterWindowMessageW(L"TaskbarCreated"))
        SendNotifyMessageW(HWND_BROADCAST,message,0,0);
    SetTimer(owner,reportTimer,2000,nullptr);
}
inline void stop(HWND owner){
    KillTimer(owner,refreshTimer);KillTimer(owner,reportTimer);
    for(auto& n:items)if(n.hIcon){
        trayDispatch(LM_SYSTRAYW,NIM_DELETE,reinterpret_cast<LPARAM>(&n));
        DestroyIcon(n.hIcon);n={};
    }
    lastRequest=0;
}
inline bool showHardware(){
    auto exe=systemFile(L"rundll32.exe"),dll=systemFile(L"hotplug.dll");
    if(exe.empty()||dll.empty()||GetFileAttributesW(dll.c_str())==INVALID_FILE_ATTRIBUTES)return false;
    auto cmd=L"\""+exe+L"\" shell32.dll,Control_RunDLL \""+dll+L"\"";
    STARTUPINFOW startup={sizeof(startup)};PROCESS_INFORMATION child={};
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&child))return false;
    CloseHandle(child.hThread);CloseHandle(child.hProcess);return true;
}
inline void activate(HWND owner,WPARAM id,LPARAM event){
    if(event!=WM_LBUTTONUP&&event!=WM_RBUTTONUP)return;
    if(id==bluetooth&&items[0].hIcon)startNativeShell(2,L"bluetooth",0);
    if(id==hardware&&items[1].hIcon&&!showHardware())
        MessageBoxW(owner,L"Windows could not open Safely Remove Hardware.",L"LiteStep",MB_OK|MB_ICONERROR);
}
}
