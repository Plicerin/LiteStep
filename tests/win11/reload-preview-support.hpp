#pragma once
#include <cerrno>
static bool reloadRequested=false,reloadStartup=false;
static bool spawnReload(HWND control,const std::wstring& folder) {
    if(reloadRequested)return true;
    wchar_t executable[MAX_PATH]={};GetModuleFileNameW(nullptr,executable,MAX_PATH);
    HANDLE predecessor=nullptr;
    if(!DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&predecessor,
        SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0))return false;
    // Inherit only the predecessor handle, not module/file/clipboard resources.
    SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);
    std::vector<BYTE> storage(size);auto attributes=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    bool initialized=InitializeProcThreadAttributeList(attributes,1,0,&size)!=FALSE;
    bool ready=initialized&&UpdateProcThreadAttribute(attributes,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        &predecessor,sizeof(predecessor),nullptr,nullptr)!=FALSE;
    STARTUPINFOEXW startup={};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=attributes;
    startup.StartupInfo.dwFlags=STARTF_USESHOWWINDOW;startup.StartupInfo.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION child={};
    std::wstring command=L"\""+std::wstring(executable)+L"\" --reload-after "+std::to_wstring(reinterpret_cast<ULONG_PTR>(predecessor));
    BOOL created=ready&&CreateProcessW(executable,&command[0],nullptr,nullptr,TRUE,
        EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,nullptr,folder.c_str(),&startup.StartupInfo,&child);
    DWORD error=created?0:GetLastError();
    if(initialized)DeleteProcThreadAttributeList(attributes);
    CloseHandle(predecessor);
    if(!created){SetLastError(error);return false;}
    reloadRequested=true;EnableWindow(GetDlgItem(control,102),FALSE);
    printf("Reload requested; replacement PID=%lu waits for clean shutdown\n",child.dwProcessId);
    CloseHandle(child.hThread);CloseHandle(child.hProcess);
    PostMessageW(control,WM_CLOSE,0,0);return true;
}
static bool awaitReloadPredecessor(LPCWSTR value,LPCWSTR executable) {
    wchar_t* end=nullptr;errno=0;
    auto number=_wcstoui64(value,&end,10);
    if(errno||!number||!end||*end)return false;
    HANDLE predecessor=reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(number));
    DWORD flags=0,length=MAX_PATH;wchar_t path[MAX_PATH]={};
    if(!GetHandleInformation(predecessor,&flags))return false;
    bool ours=GetProcessId(predecessor)!=GetCurrentProcessId()
        &&QueryFullProcessImageNameW(predecessor,0,path,&length)&&!_wcsicmp(path,executable);
    DWORD exitCode=1;
    bool clean=ours&&WaitForSingleObject(predecessor,15000)==WAIT_OBJECT_0
        &&GetExitCodeProcess(predecessor,&exitCode)&&exitCode==0;
    CloseHandle(predecessor);return clean;
}
