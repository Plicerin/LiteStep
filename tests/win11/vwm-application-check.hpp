#pragma once
#include <functional>
static void pump(){MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}}
static void until(const std::function<bool()>& predicate,const char* failure){
    ULONGLONG end=GetTickCount64()+5000;
    while(GetTickCount64()<end){pump();if(predicate())return;Sleep(10);}throw std::runtime_error(failure);
}
struct Fixture {
    PROCESS_INFORMATION process={};HWND root=nullptr;std::wstring title;
    HWND find(const std::wstring& caption){
        struct Search{DWORD pid;const std::wstring* title;HWND found;};Search search{process.dwProcessId,&caption,nullptr};
        EnumWindows([](HWND w,LPARAM p)->BOOL{auto& s=*reinterpret_cast<Search*>(p);DWORD pid=0;GetWindowThreadProcessId(w,&pid);if(pid==s.pid){wchar_t text[256]={};GetWindowTextW(w,text,256);if(text==*s.title){s.found=w;return FALSE;}}return TRUE;},reinterpret_cast<LPARAM>(&search));return search.found;
    }
    explicit Fixture(const wchar_t* name){
        title=std::wstring(L"VWM isolated app ")+name+L" "+std::to_wstring(GetCurrentProcessId());
        auto path=directory+L"vwm-application-fixture.exe";auto command=L"\""+path+L"\" \""+title+L"\"";
        STARTUPINFOW start={sizeof(start)};start.dwFlags=STARTF_USESHOWWINDOW;start.wShowWindow=SW_SHOWNOACTIVATE;
        require(CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,directory.c_str(),&start,&process)!=FALSE,"Fixture process launch failed");
        CloseHandle(process.hThread);
        until([&]{root=find(title);return root&&IsWindowVisible(root);},"Fixture not ready");
    }
    ~Fixture(){
        if(IsWindow(root))PostMessageW(root,WM_CLOSE,0,0);
        if(WaitForSingleObject(process.hProcess,3000)!=WAIT_OBJECT_0){TerminateProcess(process.hProcess,2);WaitForSingleObject(process.hProcess,1000);}
        CloseHandle(process.hProcess);
    }
};
static void applicationCheck(){
    require(!previewOnly&&healthy(),"Application mode/recovery not ready");
    Fixture a(L"A"),b(L"B"),untouched(L"untouched");
    require(eligible(a.root)&&eligible(b.root),"External fixtures not eligible");
    require(!enroll(GetShellWindow(),1)&&!enroll(control,1),"Shell/host eligibility protection failed");
    RECT before={};GetWindowRect(a.root,&before);
    require(enroll(a.root,1)&&enroll(b.root,2),"External enrollment failed");
    until([&]{return IsWindowVisible(a.root)&&!IsWindowVisible(b.root);},"Initial external visibility failed");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(a.root)&&IsWindowVisible(b.root);},"External switching failed");
    move(a.root,2);until([&]{return IsWindowVisible(a.root);},"External move failed");
    pin(b.root,true);bang(L"!nVWMDesktop",L"1");until([&]{return !IsWindowVisible(a.root)&&IsWindowVisible(b.root);},"External sticky failed");
    pin(b.root,false);until([&]{return !IsWindowVisible(b.root);},"External unpin failed");
    bang(L"!nVWMGather");until([&]{return IsWindowVisible(a.root)&&IsWindowVisible(b.root);},"External gather failed");
    require(IsWindowVisible(untouched.root)&&assigned(untouched.root)==0,"Unselected app was changed");
    RECT after={};GetWindowRect(a.root,&after);require(EqualRect(&before,&after)!=FALSE,"External geometry changed");
    puts("PASS: separate-process applications switch, move, pin, gather; geometry and unselected app preserved");
    PostMessageW(a.root,WM_APP+1,0,0);HWND dialog=nullptr;
    try {until([&]{dialog=a.find(a.title+L" dialog");return dialog&&assigned(dialog)==1;},"Owned dialog was not discovered");}
    catch(...) {
        fprintf(stderr,"Dialog diagnostic: exists=%d visible=%d ownerMatches=%d rootOwnerMatches=%d assigned=%d healthy=%d rootAssigned=%d marker=%p\n",
            IsWindow(dialog),IsWindowVisible(dialog),GetWindow(dialog,GW_OWNER)==a.root,GetAncestor(dialog,GA_ROOTOWNER)==a.root,
            assigned(dialog),healthy(),assigned(a.root),GetPropW(dialog,nVWM::managedProperty));
        throw;
    }
    require(!IsWindowEnabled(a.root),"Modal fixture did not disable owner");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(a.root)&&!IsWindowVisible(dialog);},"Dialog did not follow hidden owner");
    PostMessageW(a.root,WM_APP+2,0,0);HWND newWindow=nullptr;
    until([&]{newWindow=a.find(a.title+L" second");return newWindow&&assigned(newWindow)==2&&IsWindowVisible(newWindow);},"New application window did not join active desktop");
    bang(L"!nVWMDesktop",L"1");until([&]{return IsWindowVisible(a.root)&&IsWindowVisible(dialog)&&!IsWindowVisible(newWindow);},"Dialog restore or new-window assignment failed");
    require(!IsWindowEnabled(a.root),"Manager changed the modal owner enabled state");
    PostMessageW(dialog,WM_CLOSE,0,0);until([&]{return !IsWindow(dialog)&&IsWindowEnabled(a.root);},"Application could not close its dialog");
    puts("PASS: owned modal dialog follows root; new independent window joins active desktop; app retains modal behavior");
    PostMessageW(b.root,WM_APP+3,0,0);until([&]{return IsIconic(b.root)!=FALSE;},"Fixture did not minimize");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(b.root);},"Minimized window did not hide");
    bang(L"!nVWMDesktop",L"1");until([&]{return IsWindowVisible(b.root)&&IsIconic(b.root);},"External minimized state lost");
    PostMessageW(b.root,WM_APP+4,0,0);until([&]{return IsZoomed(b.root)!=FALSE;},"Fixture did not maximize");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(b.root);},"Maximized window did not hide");
    bang(L"!nVWMDesktop",L"1");until([&]{return IsWindowVisible(b.root)&&IsZoomed(b.root);},"External maximized state lost");
    PostMessageW(b.root,WM_APP+5,0,0);
    move(a.root,2);until([&]{return !IsWindowVisible(a.root);},"Release fixture did not hide");
    require(releaseWindow(a.root)!=FALSE,"Individual release failed");until([&]{return IsWindowVisible(a.root)&&!GetPropW(a.root,nVWM::managedProperty);},"Individual release did not restore app");
    puts("PASS: external minimized/maximized state and individual Stop managing recovery");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(b.root);},"Helper crash fixture not hidden");
    HANDLE helper=OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,recoveryPid());require(helper!=nullptr,"Recovery process missing");
    TerminateProcess(helper,91);WaitForSingleObject(helper,2000);CloseHandle(helper);
    tick();until([&]{return IsWindowVisible(b.root)&&IsWindowVisible(newWindow);},"Module fallback did not restore windows after helper failure");
    require(!healthy()&&!enroll(untouched.root,2),"Management continued without recovery");
    puts("PASS: recovery-helper termination restores windows through module fallback and disables further hiding");
    quitModule(module);initialized=false;startModule();
    require(enroll(b.root,2)!=FALSE,"Reinitialization after recovery failure failed");until([&]{return !IsWindowVisible(b.root);},"Clean unload fixture not hidden");
    DWORD helperId=recoveryPid();HANDLE watch=OpenProcess(SYNCHRONIZE,FALSE,helperId);
    quitModule(module);initialized=false;
    until([&]{return IsWindowVisible(b.root)&&!GetPropW(b.root,nVWM::managedProperty);},"Clean unload did not restore external app");
    require(watch&&WaitForSingleObject(watch,1000)==WAIT_OBJECT_0,"Recovery helper leaked after unload");if(watch)CloseHandle(watch);
    puts("PASS: reinitialization, clean external recovery, property removal and recovery-process cleanup");
}
// Alternative integration check uses unchanged Windows applications. It does not
// execute or rebuild the custom fixture when endpoint security quarantines it.
struct WindowsTestApp {
    PROCESS_INFORMATION process={};HWND root=nullptr;
    explicit WindowsTestApp(const wchar_t* executable){
        wchar_t system[MAX_PATH]={};GetSystemDirectoryW(system,MAX_PATH);std::wstring path=std::wstring(system)+L"\\"+executable;
        std::wstring command=L"\""+path+L"\"";STARTUPINFOW start={sizeof(start)};start.dwFlags=STARTF_USESHOWWINDOW;start.wShowWindow=SW_SHOWNOACTIVATE;
        require(CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,directory.c_str(),&start,&process)!=FALSE,"Windows test app launch failed");CloseHandle(process.hThread);
        until([&]{EnumWindows([](HWND w,LPARAM data)->BOOL{auto& app=*reinterpret_cast<WindowsTestApp*>(data);DWORD pid=0;GetWindowThreadProcessId(w,&pid);if(pid==app.process.dwProcessId&&IsWindowVisible(w)&&!GetWindow(w,GW_OWNER)){app.root=w;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(this));return root!=nullptr;},"Windows test app did not create its own window");
    }
    ~WindowsTestApp(){if(IsWindow(root))PostMessageW(root,WM_CLOSE,0,0);WaitForSingleObject(process.hProcess,3000);CloseHandle(process.hProcess);}
};
static void windowsApplicationCheck(){
    require(!previewOnly&&healthy(),"Application mode/recovery not ready");
    WindowsTestApp a(L"charmap.exe"),b(L"winver.exe");
    require(eligible(a.root)&&eligible(b.root),"Windows applications not eligible");
    require(!enroll(GetShellWindow(),1)&&!enroll(control,1),"Shell/host protection failed");
    RECT before={};GetWindowRect(a.root,&before);
    require(enroll(a.root,1)&&enroll(b.root,2),"Windows application enrollment failed");
    until([&]{return IsWindowVisible(a.root)&&!IsWindowVisible(b.root);},"Initial app visibility failed");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(a.root)&&IsWindowVisible(b.root);},"Windows app switching failed");
    move(a.root,2);until([&]{return IsWindowVisible(a.root);},"Windows app move failed");
    pin(b.root,true);bang(L"!nVWMDesktop",L"1");until([&]{return !IsWindowVisible(a.root)&&IsWindowVisible(b.root);},"Windows app sticky failed");
    pin(b.root,false);until([&]{return !IsWindowVisible(b.root);},"Windows app unpin failed");
    bang(L"!nVWMGather");until([&]{return IsWindowVisible(a.root)&&IsWindowVisible(b.root);},"Windows app gather failed");
    RECT after={};GetWindowRect(a.root,&after);require(EqualRect(&before,&after)!=FALSE,"Windows app position changed");
    ShowWindowAsync(a.root,SW_SHOWMINNOACTIVE);until([&]{return IsIconic(a.root)!=FALSE;},"Character Map did not minimize");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(a.root);},"Minimized app not hidden");
    bang(L"!nVWMDesktop",L"1");until([&]{return IsWindowVisible(a.root)&&IsIconic(a.root);},"Minimized app state lost");ShowWindowAsync(a.root,SW_RESTORE);
    move(a.root,2);until([&]{return !IsWindowVisible(a.root);},"Release fixture not hidden");
    require(releaseWindow(a.root)!=FALSE,"Stop managing failed");until([&]{return IsWindowVisible(a.root)&&!GetPropW(a.root,nVWM::managedProperty);},"Stop managing did not recover app");
    puts("PASS: Character Map and About Windows: switching, moving, sticky/unpin, gather, geometry, minimized state and Stop managing");
    bang(L"!nVWMDesktop",L"2");until([&]{return !IsWindowVisible(b.root);},"Recovery test app not hidden");
    HANDLE helper=OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,recoveryPid());require(helper!=nullptr,"Recovery helper missing");TerminateProcess(helper,91);WaitForSingleObject(helper,2000);CloseHandle(helper);
    tick();until([&]{return IsWindowVisible(b.root);},"Helper-crash fallback failed");require(!healthy()&&!enroll(a.root,2),"Management continued after helper failure");
    puts("PASS: helper termination triggers fallback recovery and prevents further hiding");
    quitModule(module);initialized=false;startModule();require(enroll(b.root,2)!=FALSE,"Restart after recovery failed");until([&]{return !IsWindowVisible(b.root);},"Unload fixture not hidden");
    HANDLE watch=OpenProcess(SYNCHRONIZE,FALSE,recoveryPid());quitModule(module);initialized=false;
    until([&]{return IsWindowVisible(b.root)&&!GetPropW(b.root,nVWM::managedProperty);},"Clean unload left app hidden");
    require(watch&&WaitForSingleObject(watch,1000)==WAIT_OBJECT_0,"Recovery helper leaked");if(watch)CloseHandle(watch);
    puts("PASS: restart, clean unload restores real application and exits recovery helper");
}
