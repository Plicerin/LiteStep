// Test/preview-only isolation for original nDesk. Never linked into LiteStep or its modules.
#pragma once
#include <shlwapi.h>
static bool desktopSurfaceEnabled=false;
static bool workspaceWallpaperFixture=false;
static unsigned workspaceWallpaperReads=0;
static std::wstring desktopWallpaper;
static std::wstring composedWallpaper;
static std::wstring desktopWallpaperStyle=L"10";
static LSTATUS WINAPI containedWallpaper(HKEY key,LPCWSTR subkey,LPCWSTR value,LPDWORD type,PVOID data,LPDWORD size){
    if((desktopSurfaceEnabled||workspaceWallpaperFixture)&&(!desktopWallpaper.empty()||!composedWallpaper.empty())&&key==HKEY_CURRENT_USER&&subkey&&value&&size
        &&!_wcsicmp(subkey,L"Control Panel\\Desktop")){
        const wchar_t* replacement=!_wcsicmp(value,L"Wallpaper")?(composedWallpaper.empty()?desktopWallpaper.c_str():composedWallpaper.c_str()):
            !_wcsicmp(value,L"WallpaperStyle")?(composedWallpaper.empty()?desktopWallpaperStyle.c_str():L"22"):!_wcsicmp(value,L"TileWallpaper")?L"0":nullptr;
        if(replacement){DWORD needed=static_cast<DWORD>((wcslen(replacement)+1)*sizeof(wchar_t));DWORD capacity=*size;*size=needed;if(type)*type=REG_SZ;
            if(!data)return ERROR_SUCCESS;if(capacity<needed)return ERROR_MORE_DATA;memcpy(data,replacement,needed);
            if(workspaceWallpaperFixture&&!_wcsicmp(value,L"Wallpaper"))++workspaceWallpaperReads;
            return ERROR_SUCCESS;}
    }
    return SHGetValueW(key,subkey,value,type,data,size);
}
static unsigned blockedWorkAreaChanges=0;
static HWND deskContainer=nullptr;
static ATOM containedDeskClass=0;
static ATOM WINAPI containedRegister(const WNDCLASSEXW* wc) {
    ATOM atom=RegisterClassExW(wc);
    if(atom && !wcscmp(wc->lpszClassName,L"DesktopBackgroundClass"))containedDeskClass=atom;
    return atom;
}
static HWND WINAPI containedCreate(DWORD ex,LPCWSTR cls,LPCWSTR name,DWORD style,int x,int y,int width,int height,HWND parent,HMENU menu,HINSTANCE instance,LPVOID data) {
    if(containedDeskClass && reinterpret_cast<ULONG_PTR>(cls)==containedDeskClass) {
        parent=deskContainer;style=(style&~(WS_POPUP|WS_VISIBLE))|WS_CHILD;
        if(desktopSurfaceEnabled){x=0;y=0;}
    }
    return CreateWindowExW(ex,cls,name,style,x,y,width,height,parent,menu,instance,data);
}
static HWND WINAPI containedParent(HWND window,HWND parent) {
    wchar_t cls[128]={};GetClassNameW(window,cls,128);
    if(!wcscmp(cls,L"DesktopBackgroundClass"))parent=deskContainer;
    return SetParent(window,parent);
}
static std::wstring desktopName(HDESK desktop) {
    wchar_t name[256]={};DWORD needed=0;
    if(!desktop || !GetUserObjectInformationW(desktop,UOI_NAME,name,sizeof(name),&needed))return L"";
    return name;
}
static bool isolatedDesktop() {
    HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    const auto current=desktopName(GetThreadDesktop(GetCurrentThreadId()));
    const auto active=desktopName(input);
    if(input)CloseDesktop(input);
    return !active.empty() && current.find(L"LiteStepDeskTest-")==0 && current!=active
        && !GetShellWindow() && !FindWindowW(L"Shell_TrayWnd",nullptr);
}
static BOOL WINAPI guardedParameters(UINT action,UINT parameter,PVOID value,UINT flags) {
    if(action==SPI_SETWORKAREA) {
        ++blockedWorkAreaChanges;
        puts("TEST GUARD: blocked nDesk work-area write");
        SetLastError(ERROR_ACCESS_DENIED);return FALSE;
    }
    return SystemParametersInfoW(action,parameter,value,flags);
}
static BOOL WINAPI guardedNotify(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(window==HWND_BROADCAST && message==WM_SETTINGCHANGE && w==SPI_SETWORKAREA)return TRUE;
    return SendNotifyMessageW(window,message,w,l);
}
static bool guardDeskImports(HMODULE module) {
    // Modify only this test process's IAT, before initModuleW. Disk DLL stays original.
    auto base=reinterpret_cast<BYTE*>(module);
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    auto imports=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    bool parameters=false,notify=false,registration=false,creation=false,parenting=false,wallpaper=false;
    for(auto item=imports;item->Name;++item) {
        if(!item->OriginalFirstThunk)continue;
        auto names=reinterpret_cast<IMAGE_THUNK_DATA*>(base+item->OriginalFirstThunk);
        auto slots=reinterpret_cast<IMAGE_THUNK_DATA*>(base+item->FirstThunk);
        for(;names->u1.AddressOfData;++names,++slots) {
            if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
            auto name=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+names->u1.AddressOfData)->Name;
            ULONG_PTR replacement=0;
            if(!strcmp(reinterpret_cast<char*>(name),"SystemParametersInfoW"))replacement=reinterpret_cast<ULONG_PTR>(guardedParameters);
            if(!strcmp(reinterpret_cast<char*>(name),"SendNotifyMessageW"))replacement=reinterpret_cast<ULONG_PTR>(guardedNotify);
            if(deskContainer) {
                if(!strcmp(reinterpret_cast<char*>(name),"RegisterClassExW"))replacement=reinterpret_cast<ULONG_PTR>(containedRegister);
                if(!strcmp(reinterpret_cast<char*>(name),"CreateWindowExW"))replacement=reinterpret_cast<ULONG_PTR>(containedCreate);
                if(!strcmp(reinterpret_cast<char*>(name),"SetParent"))replacement=reinterpret_cast<ULONG_PTR>(containedParent);
            }
            if((desktopSurfaceEnabled||workspaceWallpaperFixture)&&!strcmp(reinterpret_cast<char*>(name),"SHGetValueW"))replacement=reinterpret_cast<ULONG_PTR>(containedWallpaper);
            if(!replacement)continue;
            DWORD previous=0,ignored=0;
            if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),PAGE_READWRITE,&previous))return false;
            slots->u1.Function=replacement;
            if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),previous,&ignored))return false;
            wallpaper=wallpaper||replacement==reinterpret_cast<ULONG_PTR>(containedWallpaper);
            parameters=parameters||replacement==reinterpret_cast<ULONG_PTR>(guardedParameters);
            notify=notify||replacement==reinterpret_cast<ULONG_PTR>(guardedNotify);
            registration=registration||replacement==reinterpret_cast<ULONG_PTR>(containedRegister);
            creation=creation||replacement==reinterpret_cast<ULONG_PTR>(containedCreate);
            parenting=parenting||replacement==reinterpret_cast<ULONG_PTR>(containedParent);
        }
    }
    printf("nDesk work-area guards installed: parameters=%d broadcasts=%d\n",parameters,notify);
    if(deskContainer)printf("nDesk hidden-window guards: class=%d creation=%d parent=%d\n",registration,creation,parenting);
    return parameters&&notify&&(!deskContainer||(registration&&creation&&parenting))&&(!desktopSurfaceEnabled||desktopWallpaper.empty()||wallpaper);
}
struct DeskMonitorSnapshot { HMONITOR monitor;RECT work; };
static std::vector<DeskMonitorSnapshot> deskWorkAreas() {
    std::vector<DeskMonitorSnapshot> result;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR monitor,HDC,LPRECT,LPARAM parameter)->BOOL {
        MONITORINFO info={sizeof(info)};
        if(GetMonitorInfoW(monitor,&info))reinterpret_cast<std::vector<DeskMonitorSnapshot>*>(parameter)->push_back({monitor,info.rcWork});
        return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    return result;
}
static int runDesktopCheck(const wchar_t* executable,const wchar_t* arguments=L"--desk-check") {
    HWND shell=GetShellWindow(),tray=FindWindowW(L"Shell_TrayWnd",nullptr);
    DWORD shellPid=0,trayPid=0;GetWindowThreadProcessId(shell,&shellPid);GetWindowThreadProcessId(tray,&trayPid);
    auto before=deskWorkAreas();
    wchar_t wallpaperBefore[MAX_PATH]={};
    if(before.empty()||!SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,wallpaperBefore,0))return 60;
    std::wstring name=L"LiteStepDeskTest-"+std::to_wstring(GetCurrentProcessId());
    HDESK desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS|DESKTOP_ENUMERATE,nullptr);
    if(!desktop){printf("CreateDesktop failed: %lu\n",GetLastError());return 61;}
    HANDLE job=CreateJobObjectW(nullptr,nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))) {
        if(job)CloseHandle(job);CloseDesktop(desktop);return 62;
    }
    std::wstring command=L"\""+std::wstring(executable)+L"\" "+arguments;
    STARTUPINFOW startup={sizeof(startup)};startup.lpDesktop=&name[0];
    startup.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
    startup.hStdInput=GetStdHandle(STD_INPUT_HANDLE);startup.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);startup.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION child={};DWORD code=63;
    if(CreateProcessW(executable,&command[0],nullptr,nullptr,TRUE,CREATE_SUSPENDED,nullptr,nullptr,&startup,&child)) {
        if(AssignProcessToJobObject(job,child.hProcess)) {
            ResumeThread(child.hThread);
            if(WaitForSingleObject(child.hProcess,45000)==WAIT_OBJECT_0)GetExitCodeProcess(child.hProcess,&code);
            else {puts("Desktop test timeout");TerminateJobObject(job,64);code=64;}
        } else TerminateProcess(child.hProcess,65);
        WaitForSingleObject(child.hProcess,3000);
        CloseHandle(child.hThread);CloseHandle(child.hProcess);
    } else printf("CreateProcess failed: %lu\n",GetLastError());
    CloseHandle(job);CloseDesktop(desktop);
    auto after=deskWorkAreas();wchar_t wallpaperAfter[MAX_PATH]={};
    DWORD afterShellPid=0,afterTrayPid=0;
    GetWindowThreadProcessId(GetShellWindow(),&afterShellPid);GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&afterTrayPid);
    bool unchanged=GetShellWindow()==shell && FindWindowW(L"Shell_TrayWnd",nullptr)==tray && shellPid==afterShellPid && trayPid==afterTrayPid && before.size()==after.size()
        && SystemParametersInfoW(SPI_GETDESKWALLPAPER,MAX_PATH,wallpaperAfter,0) && !wcscmp(wallpaperBefore,wallpaperAfter);
    for(size_t i=0;unchanged && i<before.size();++i)unchanged=before[i].monitor==after[i].monitor && EqualRect(&before[i].work,&after[i].work);
    printf("Desktop integration exit=%lu; Explorer shell PID=%lu tray PID=%lu; shell/tray/all work areas/wallpaper unchanged=%d\n",code,shellPid,trayPid,unchanged);
    return unchanged?static_cast<int>(code):66;
}
