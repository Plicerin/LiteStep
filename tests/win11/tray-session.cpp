#include "../../modules/WindowStateProperty.hpp"
// User-controlled same-desktop tray session. Never changes shell registry/startup.
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <string>
#include <vector>
#include <share.h>
#include <io.h>
#include "session-diagnostics.hpp"
#include "session-hang-capture.hpp"
#include "session-watchdog.hpp"
#include "session-owned-window.hpp"
static SessionOwnedWindow::Cache ownedWindows;
static SessionDiagnostics::Trace diagnostics;
using DiagnosticStage=SessionDiagnostics::Stage;
#include "session-work-area.hpp"
#include "slate-dock.hpp"
static SlateDock::Manager slateDock;
#include "session-minimized-windows.hpp"
#include "session-runtime-handoff.hpp"
#include "session-runtime-replacement.hpp"
#include "orphaned-shell-records.hpp"
#include "session-component-recovery.hpp"
static SessionComponentRecovery componentRecovery;
static bool recoveryTaskFixture=false;
static SessionWorkArea::Manager workAreas;
static SessionWorkArea::UpdateRetry workAreaRetry;
static SessionMinimizedWindows::Manager minimizedWindows;
static std::wstring root,exe;
static HWND window=nullptr,status=nullptr,startButton=nullptr;
static HANDLE job=nullptr,stopEvent=nullptr,readyEvent=nullptr,watch=nullptr,task=nullptr,modules=nullptr;
static HANDLE heartbeat=nullptr,originalExplorer=nullptr;
static DWORD watchPid=0;
static ULONGLONG began=0,phaseTime=0;
static int phase=0;
static bool returning=false;
static bool quietStartup=false;
static bool returnHotkey=false;
static std::wstring quote(const std::wstring& s){return L"\""+s+L"\"";}
static void closeHandle(HANDLE& h){if(h){CloseHandle(h);h=nullptr;}}
static std::wstring desktopName(HDESK d){wchar_t text[256]={};DWORD needed=0;return GetUserObjectInformationW(d,UOI_NAME,text,sizeof(text),&needed)?text:L"";}
static bool privateDesktop(){HDESK d=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);if(!d)return false;bool ok=desktopName(d)!=desktopName(GetThreadDesktop(GetCurrentThreadId()));CloseDesktop(d);return ok;}
static bool explorerWindow(HWND w){
    DWORD pid=0;GetWindowThreadProcessId(w,&pid);HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    wchar_t path[MAX_PATH]={},dir[MAX_PATH]={};DWORD n=MAX_PATH;GetWindowsDirectoryW(dir,MAX_PATH);
    bool ok=p&&QueryFullProcessImageNameW(p,0,path,&n)&&!_wcsicmp(path,(std::wstring(dir)+L"\\explorer.exe").c_str());if(p)CloseHandle(p);return ok;
}
static bool explorerReady(){
    HWND shell=GetShellWindow(),tray=FindWindowW(L"Shell_TrayWnd",nullptr);
    if(!explorerWindow(shell)||!explorerWindow(tray))return false;
    // A shell HWND can exist while the taskbar thread is hung or still starting.
    DWORD_PTR result=0;
    return !IsHungAppWindow(tray)&&
        SendMessageTimeoutW(shell,WM_NULL,0,0,SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,250,&result)&&
        SendMessageTimeoutW(tray,WM_NULL,0,0,SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,250,&result);
}
static HWND ownedWindow(HANDLE process,const wchar_t* cls){
    return ownedWindows.find(process,cls);
}
static PROCESS_INFORMATION launch(const std::wstring& path,const std::wstring& args,const std::wstring& cwd,bool inherit=false,HANDLE targetJob=nullptr,const wchar_t* desktop=nullptr){
    STARTUPINFOW si={sizeof(si)};si.lpDesktop=const_cast<wchar_t*>(desktop);si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;
    wchar_t temp[MAX_PATH]={};GetTempPathW(MAX_PATH,temp);
    std::wstring logPath=std::wstring(temp)+L"LiteStep-TraySession-"+std::to_wstring(GetCurrentProcessId())+L".log";
    SECURITY_ATTRIBUTES sa={sizeof(sa),nullptr,TRUE};
    HANDLE log=CreateFileW(logPath.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
    if(log!=INVALID_HANDLE_VALUE&&input!=INVALID_HANDLE_VALUE){si.dwFlags|=STARTF_USESTDHANDLES;si.hStdOutput=si.hStdError=log;si.hStdInput=input;inherit=true;}
    PROCESS_INFORMATION p={};std::wstring command=quote(path)+L" "+args;std::vector<wchar_t> buffer(command.begin(),command.end());buffer.push_back(0);
    BOOL created=CreateProcessW(path.c_str(),buffer.data(),nullptr,nullptr,inherit,CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,cwd.c_str(),&si,&p);
    if(log!=INVALID_HANDLE_VALUE)CloseHandle(log);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);
    if(!created)return {};
    if(targetJob&&!AssignProcessToJobObject(targetJob,p.hProcess)){TerminateProcess(p.hProcess,1);CloseHandle(p.hThread);CloseHandle(p.hProcess);return {};}
    ResumeThread(p.hThread);CloseHandle(p.hThread);p.hThread=nullptr;return p;
}
static bool restore(HANDLE group,bool test,HANDLE previousExplorer=nullptr,SessionRuntimeReplacement::Recovery* runtimeRecovery=nullptr){
    OrphanedShellRecords::JobOwners sharedRecords(group);
    TerminateJobObject(group,0);
    for(int i=0;i<100;++i){JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info={};if(QueryInformationJobObject(group,JobObjectBasicAccountingInformation,&info,sizeof(info),nullptr)&&!info.ActiveProcesses)break;Sleep(50);}
    unsigned released=sharedRecords.releaseExited();
    if(released)printf("Released abandoned shell records from exited session children: %u\n",released);
    if(test)return true;
    if(!minimizedWindows.restore())puts("Minimized-window setting restore failed");
    if(!workAreas.restore())puts("Work-area restore failed; Explorer recovery will recalculate its reservation");
    // Restore our temporary desktop settings, but do not relaunch Explorer in
    // the middle of an OS sign-out/restart. If Windows cancels the operation,
    // its session-ending metric clears and normal shell recovery continues.
    while(GetSystemMetrics(SM_SHUTTINGDOWN))Sleep(250);
    if(runtimeRecovery&&!explorerReady())runtimeRecovery->retire();
    // A graceful shell exit can leave Explorer alive without shell windows.
    // Retain the original process handle across handoff; never infer identity from a reused PID.
    if(previousExplorer&&WaitForSingleObject(previousExplorer,0)==WAIT_TIMEOUT){
        DWORD owner=0;GetWindowThreadProcessId(GetShellWindow(),&owner);
        if(owner==GetProcessId(previousExplorer)&&explorerReady())return true; // Aborted before handoff.
        if(!TerminateProcess(previousExplorer,0)||WaitForSingleObject(previousExplorer,5000)!=WAIT_OBJECT_0)return false;
        // Winlogon may restart this shell itself. Give that recovery a chance
        // before launching another Explorer and competing for its COM services.
        ULONGLONG until=GetTickCount64()+5000;
        do{if(explorerReady())return true;Sleep(100);}while(GetTickCount64()<until);
    }
    wchar_t dir[MAX_PATH]={};GetWindowsDirectoryW(dir,MAX_PATH);std::wstring path=std::wstring(dir)+L"\\explorer.exe";
    for(int attempt=0;attempt<3;++attempt){
        if(explorerReady())return true;
        if(runtimeRecovery)runtimeRecovery->retire();
        // The trial job has stopped. Do not replace or terminate any unrelated process.
        if(!GetShellWindow()&&!FindWindowW(L"Shell_TrayWnd",nullptr)){auto p=launch(path,L"",dir);if(p.hProcess)CloseHandle(p.hProcess);}
        ULONGLONG until=GetTickCount64()+10000;
        do{if(explorerReady())return true;Sleep(100);}while(GetTickCount64()<until);
    }
    return false;
}
static int watchdog(int argc,wchar_t** argv,bool test,bool timeoutTest=false){
    if(argc!=8||(test&&!privateDesktop()))return 2;
    HANDLE parent=reinterpret_cast<HANDLE>(_wcstoui64(argv[2],nullptr,10));
    HANDLE group=reinterpret_cast<HANDLE>(_wcstoui64(argv[3],nullptr,10));
    HANDLE ready=reinterpret_cast<HANDLE>(_wcstoui64(argv[4],nullptr,10));
    HANDLE stop=reinterpret_cast<HANDLE>(_wcstoui64(argv[5],nullptr,10));
    HANDLE pulse=reinterpret_cast<HANDLE>(_wcstoui64(argv[6],nullptr,10));
    HANDLE previousExplorer=reinterpret_cast<HANDLE>(_wcstoui64(argv[7],nullptr,10));
    // Hold a read-only mapping from startup so evidence survives controller death.
    SessionDiagnostics::Reader diagnosticReader(GetProcessId(parent));
    SessionRuntimeReplacement::Recovery runtimeRecovery;
    SessionOwnedWindow::Cache runtimeWindows;
    // Observe only a host assigned to our session job. Its published runtime
    // must own this desktop's shell and match the Windows runtime executable.
    // Retain the process handle while healthy, so PID reuse and unrelated
    // shells cannot later authorize termination during recovery.
    auto observeRuntime=[&]{
        if(test)return;
        SessionDiagnostics::Record latest{};if(!diagnosticReader.get(diagnosticReader.latest(),latest)||!latest.modules)return;
        HANDLE host=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,latest.modules);if(!host)return;
        SessionRuntimeReplacement::Handle hostOwner(host);
        BOOL member=FALSE;HWND window=nullptr;
        if(WaitForSingleObject(host,0)==WAIT_TIMEOUT&&IsProcessInJob(host,group,&member)&&member)window=runtimeWindows.find(host,L"LiteStepOriginalPopupTest");
        DWORD requested=window?static_cast<DWORD>(reinterpret_cast<UINT_PTR>(GetPropW(window,L"LiteStep.AppRuntimePid"))):0;
        if(requested&&requested!=runtimeRecovery.pid()){
            HANDLE runtime=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,requested);
            SessionRuntimeReplacement::Handle runtimeOwner(runtime);
            if(runtime){if(SessionRuntimeReplacement::windowOwned(GetShellWindow(),runtime)&&runtimeRecovery.remember(runtime)){
                printf("Recovery retained runtime identity pid=%lu hostPid=%lu\n",requested,latest.modules);fflush(stdout);
            }}
        }
    };
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info={};
    // Capture independently before acknowledging recovery readiness, so a dead
    // controller cannot strand its taskbar reservation on the user's desktop.
    if(!GetProcessId(parent)||!QueryInformationJobObject(group,JobObjectBasicAccountingInformation,&info,sizeof(info),nullptr)||
       (!test&&(!workAreas.capture()||!minimizedWindows.capture()))||!SetEvent(ready))return 3;
    DWORD cause=SessionWatchdog::monitor(parent,stop,pulse,timeoutTest?6000:15000,
        [&](DWORD reason,ULONGLONG age){SessionDiagnostics::snapshot(diagnosticReader,GetProcessId(parent),reason,age);},
        [&]{
            SessionDiagnostics::Record latest{};diagnosticReader.get(diagnosticReader.latest(),latest);
            try{SessionHangCapture::capture(exe,root,parent,latest.thread);}catch(...){puts("Hang capture failed unexpectedly; continuing recovery");}
        },observeRuntime);
    bool ok=restore(group,test,previousExplorer,&runtimeRecovery);
    // Preserve the outcome even if the user has not dismissed the error notice.
    printf("Recovery cause=%lu restored=%d\n",cause,ok);fflush(stdout);
    if(!ok)MessageBoxW(nullptr,L"Automatic Explorer recovery did not finish. Press Ctrl+Shift+Esc, choose Run new task, and enter explorer.exe.",L"LiteStep recovery",MB_OK|MB_ICONERROR|MB_TOPMOST);
    CloseHandle(parent);CloseHandle(group);CloseHandle(ready);CloseHandle(stop);CloseHandle(pulse);if(previousExplorer)CloseHandle(previousExplorer);return ok?0:4;
}
static bool armRecovery(bool test,HANDLE parent=nullptr,bool timeoutTest=false){
    if(!diagnostics.start(parent?GetProcessId(parent):GetCurrentProcessId()))puts("Controller diagnostics unavailable; recovery protection remains active");
    SECURITY_ATTRIBUTES sa={sizeof(sa),nullptr,TRUE};job=CreateJobObjectW(&sa,nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};
    // Only explicitly assigned suite processes belong to the recovery job.
    // Applications opened from a menu must survive Return to Explorer.
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
    readyEvent=CreateEventW(&sa,TRUE,FALSE,nullptr);stopEvent=CreateEventW(&sa,TRUE,FALSE,nullptr);heartbeat=CreateEventW(&sa,FALSE,FALSE,nullptr);
    HANDLE parentCopy=nullptr;
    if(!job||!readyEvent||!stopEvent||!heartbeat||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))||
       !DuplicateHandle(GetCurrentProcess(),parent?parent:GetCurrentProcess(),GetCurrentProcess(),&parentCopy,SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0))return false;
    auto number=[](HANDLE h){return std::to_wstring(reinterpret_cast<ULONG_PTR>(h));};
    auto p=launch(exe,(timeoutTest?L"--watchdog-timeout ":test?L"--watchdog-test ":L"--watchdog ")+number(parentCopy)+L" "+number(job)+L" "+number(readyEvent)+L" "+number(stopEvent)+L" "+number(heartbeat)+L" "+number(originalExplorer),root,true);
    CloseHandle(parentCopy);SetHandleInformation(job,HANDLE_FLAG_INHERIT,0);SetHandleInformation(readyEvent,HANDLE_FLAG_INHERIT,0);SetHandleInformation(stopEvent,HANDLE_FLAG_INHERIT,0);
    SetHandleInformation(heartbeat,HANDLE_FLAG_INHERIT,0);if(originalExplorer)SetHandleInformation(originalExplorer,HANDLE_FLAG_INHERIT,0);
    watch=p.hProcess;watchPid=p.dwProcessId;
    return watch&&WaitForSingleObject(readyEvent,5000)==WAIT_OBJECT_0;
}
static void cleanup(){ownedWindows.clear();slateDock.release();OrphanedShellRecords::releaseExitedProcess(task);OrphanedShellRecords::releaseExitedProcess(modules);closeHandle(task);closeHandle(modules);closeHandle(watch);closeHandle(readyEvent);closeHandle(stopEvent);closeHandle(heartbeat);closeHandle(originalExplorer);closeHandle(job);diagnostics.close();phase=0;}
static bool stopPreviewWindow(const wchar_t* cls,const std::wstring& path,UINT message,WPARAM w){
    HWND found=nullptr;
    struct Search{const wchar_t* cls;const std::wstring* path;HWND* found;};Search search={cls,&path,&found};
    EnumWindows([](HWND h,LPARAM p)->BOOL{
        auto s=reinterpret_cast<Search*>(p);wchar_t name[128]={};GetClassNameW(h,name,128);if(wcscmp(name,s->cls))return TRUE;
        DWORD pid=0;GetWindowThreadProcessId(h,&pid);HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);wchar_t path[MAX_PATH]={};DWORD n=MAX_PATH;
        bool match=process&&QueryFullProcessImageNameW(process,0,path,&n)&&!_wcsicmp(path,s->path->c_str());if(process)CloseHandle(process);if(match){*s->found=h;return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&search));
    if(!found)return true;
    DWORD pid=0;GetWindowThreadProcessId(found,&pid);HANDLE p=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!p)return false;
    PostMessageW(found,message,w,0);DWORD code=1;
    bool ok=WaitForSingleObject(p,10000)==WAIT_OBJECT_0&&GetExitCodeProcess(p,&code)&&code==0;CloseHandle(p);return ok;
}
static void returnNow(){
    diagnostics.mark(DiagnosticStage::ReturnRequested);
    if(returning)return;returning=true;
    slateDock.release();
    RemovePropW(window,L"LiteStepRealTrayReady");
    SetWindowTextW(status,L"Returning to Explorer...");
    if(modules){HWND h=ownedWindow(modules,L"LiteStepOriginalPopupTest");if(h)PostMessageW(h,WM_CLOSE,0,0);}
    if(watch&&stopEvent)SetEvent(stopEvent);else {if(job)restore(job,false,originalExplorer);cleanup();PostQuitMessage(0);}
}
static bool processExited(HANDLE process){return process&&WaitForSingleObject(process,0)==WAIT_OBJECT_0;}
static bool beginComponentRecovery(){
    DWORD taskCode=STILL_ACTIVE,moduleCode=STILL_ACTIVE;
    bool taskExited=processExited(task),moduleExited=processExited(modules);
    if(task)GetExitCodeProcess(task,&taskCode);if(modules)GetExitCodeProcess(modules,&moduleCode);
    if(!componentRecovery.begin(taskExited,taskCode,moduleExited,moduleCode,GetTickCount64()))return false;
    printf("Recovering only %s: task=%lu modules=%lu\n",taskExited?"taskbar":"desktop modules",taskCode,moduleCode);
    OrphanedShellRecords::releaseExitedProcess(taskExited?task:modules);
    closeHandle(taskExited?task:modules);
    return true;
}
// 0 waiting, 1 recovered, -1 failed. Recovery never closes a healthy component.
static int pollComponentRecovery(){
    using Part=SessionComponentRecovery::Part;
    auto part=componentRecovery.part;if(part==Part::None)return -1;
    HANDLE healthy=part==Part::Taskbar?modules:task;
    if(!healthy||processExited(healthy)||componentRecovery.expired(GetTickCount64()))return -1;
    HANDLE& replacement=part==Part::Taskbar?task:modules;
    if(componentRecovery.canStart(GetTickCount64())){
        // A crashed host's private job also stops ShellAppRuntime. Wait for its
        // shell and notification windows to be released before starting another.
        if(part==Part::Modules&&(GetShellWindow()||FindWindowW(L"Shell_TrayWnd",nullptr)))return 0;
        if(part==Part::Taskbar){
            auto p=recoveryTaskFixture?launch(exe,L"--task-fixture",root,false,job):launch(root+L"litestep.exe",L"-nostartup "+quote(root+L"tray-taskbar.rc"),root,false,job);
            replacement=p.hProcess;
        }else replacement=launch(root+L"desktop-menu-preview\\popup-module-host.exe",L"--tray-session "+std::to_wstring(watchPid),root+L"desktop-menu-preview",false,job).hProcess;
        componentRecovery.started=true;
        if(!replacement)return -1;
    }
    if(!componentRecovery.started)return 0;
    if(processExited(replacement))return -1;
    HWND surface=ownedWindow(replacement,part==Part::Taskbar?L"LSnPane":L"LiteStepOriginalPopupTest");
    bool ready=surface&&(part==Part::Taskbar?IsWindowVisible(surface):GetPropW(surface,L"LiteStepPreviewReady")!=nullptr);
    if(!ready)return 0;
    printf("Component recovery succeeded: %s PID=%lu; other component preserved\n",part==Part::Taskbar?"taskbar":"modules",GetProcessId(replacement));
    componentRecovery.complete();return 1;
}
static DWORD startupResourceError=0;
#include "session-resource-check.hpp"
static bool begin(){
    startupResourceError=sessionResourceCheck();
    if(startupResourceError){printf("Session resource preflight failed: window property error=%lu; Explorer retained\n",startupResourceError);return false;}
    HANDLE token=nullptr;TOKEN_ELEVATION elevation={};DWORD bytes=0;
    bool ordinary=OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token)&&GetTokenInformation(token,TokenElevation,&elevation,sizeof(elevation),&bytes)&&!elevation.TokenIsElevated;if(token)CloseHandle(token);
    if(!ordinary||!explorerReady())return false;
    DWORD shellPid=0,trayPid=0;GetWindowThreadProcessId(GetShellWindow(),&shellPid);GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&trayPid);
    if(!shellPid||shellPid!=trayPid)return false;
    originalExplorer=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_TERMINATE,TRUE,shellPid);
    if(!originalExplorer)return false;
    printf("Handoff tracking original Explorer PID=%lu\n",shellPid);
    if(!stopPreviewWindow(L"LiteStepOriginalPopupTest",root+L"desktop-menu-preview\\popup-module-host.exe",WM_CLOSE,0)||
       !stopPreviewWindow(L"TApplication",root+L"litestep.exe",9260,2)||FindWindowW(L"LSnCore",nullptr))return false;
    auto preflight=launch(root+L"litestep.exe",L"-previewcheck -nostartup "+quote(root+L"tray-taskbar.rc"),root);
    DWORD code=1;
    if(preflight.hProcess){if(WaitForSingleObject(preflight.hProcess,10000)==WAIT_OBJECT_0)GetExitCodeProcess(preflight.hProcess,&code);else TerminateProcess(preflight.hProcess,1);CloseHandle(preflight.hProcess);}
    if(code)return false;
    if(!workAreas.capture(shellPid)||!minimizedWindows.capture()||!armRecovery(false))return false;
    // Start the observer taskbar while Explorer is still present. RC disables
    // shell services, Explorer closure and startup applications.
    auto p=launch(root+L"litestep.exe",L"-nostartup "+quote(root+L"tray-taskbar.rc"),root,false,job);
    task=p.hProcess;if(!task)return false;
    began=phaseTime=GetTickCount64();phase=1;LiteStepWindowState::set(window,L"LiteStepTraySessionActive",reinterpret_cast<HANDLE>(1));EnableWindow(startButton,FALSE);return true;
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_COMMAND&&LOWORD(w)==1){if(!begin()){
        if(startupResourceError){SetWindowTextW(status,L"Windows could not allocate required window resources. Explorer remains running. Startup was stopped; details are in the session log.");if(quietStartup)PostQuitMessage(152);return 0;}
        puts("Session start failed; requesting recovery");SetWindowTextW(status,L"Session could not start. Returning to Explorer.");returnNow();}return 0;}
    if(m==WM_CLOSE||m==WM_HOTKEY||(m==WM_COMMAND&&LOWORD(w)==2)){printf("User return request: message=%u command=%llu\n",m,static_cast<unsigned long long>(w));if(!phase&&!watch)PostQuitMessage(0);else returnNow();return 0;}
    if(m==WM_TIMER){
        diagnostics.context(phase,task?GetProcessId(task):0,modules?GetProcessId(modules):0);
        SessionDiagnostics::Scope diagnosticTick(diagnostics,DiagnosticStage::ControllerTick);
        if(heartbeat)SetEvent(heartbeat);
        if(watch&&WaitForSingleObject(watch,0)==WAIT_OBJECT_0){DWORD exit=1;GetExitCodeProcess(watch,&exit);if(exit&&restore(job,false,originalExplorer))exit=0;cleanup();PostQuitMessage(exit);return 0;}
        if(returning)return 0;
        if(phase==5){
            diagnostics.mark(DiagnosticStage::ComponentRecovery);
            int result=pollComponentRecovery();
            if(result<0){puts("Component recovery exhausted; requesting Explorer recovery");returnNow();}
            else if(result>0){phase=4;LiteStepWindowState::set(window,L"LiteStepRealTrayReady",reinterpret_cast<HANDLE>(1));}
            return 0;
        }
        diagnostics.mark(DiagnosticStage::ProcessCheck);
        if(phase&&(processExited(task)||processExited(modules))){
            if(phase==4&&beginComponentRecovery()){
                RemovePropW(window,L"LiteStepRealTrayReady");SetWindowTextW(status,L"Restoring the failed desktop component...");phase=5;return 0;
            }
            DWORD a=0,b=0;if(task)GetExitCodeProcess(task,&a);if(modules)GetExitCodeProcess(modules,&b);printf("Suite process exit: task=%lu modules=%lu\n",a,b);
            if(phase==4)puts("Component recovery exhausted or component closed normally");returnNow();return 0;
        }
        if(phase==1){
            diagnostics.mark(DiagnosticStage::Startup);
            HWND pane=ownedWindow(task,L"LSnPane");
            if(pane&&IsWindowVisible(pane)){
                printf("Handoff taskbar visible: PID=%lu window=%p\n",GetProcessId(task),pane);
                HWND tray=FindWindowW(L"Shell_TrayWnd",nullptr);
                if(!explorerWindow(tray)){puts("Handoff failed: Explorer notification window missing or replaced before release request");returnNow();return 0;}
                // Existing LiteStep graceful Explorer-exit request; no force kill.
                BOOL sent=PostMessageW(tray,0x5B4,0,0);printf("Handoff Explorer release request sent=%d error=%lu\n",sent,sent?0:GetLastError());phase=2;phaseTime=GetTickCount64();SetWindowTextW(status,L"Waiting for Explorer to release notification routing...");
            }else if(GetTickCount64()-phaseTime>10000){printf("Handoff timed out: taskbar not visible, window=%p\n",pane);returnNow();}
        }else if(phase==2){
            diagnostics.mark(DiagnosticStage::Startup);
            if(!GetShellWindow()&&!FindWindowW(L"Shell_TrayWnd",nullptr)){
                // Keep the exited shell's remaining process until recovery.
                // Killing it here asks Winlogon to start Explorer over our receiver.
                printf("Original Explorer PID=%lu released shell/tray windows; tracked until Stop\n",GetProcessId(originalExplorer));
                if(!minimizedWindows.enable()){puts("Minimized-window setup failed");returnNow();return 0;}
                auto p=launch(root+L"desktop-menu-preview\\popup-module-host.exe",L"--tray-session "+std::to_wstring(watchPid),root+L"desktop-menu-preview",false,job);
                modules=p.hProcess;if(!modules)returnNow();else{phase=3;phaseTime=GetTickCount64();}
            }else if(GetTickCount64()-phaseTime>10000){HWND shell=GetShellWindow(),tray=FindWindowW(L"Shell_TrayWnd",nullptr);DWORD sp=0,tp=0;GetWindowThreadProcessId(shell,&sp);GetWindowThreadProcessId(tray,&tp);printf("Handoff timed out: Explorer release shell=%p PID=%lu tray=%p PID=%lu\n",shell,sp,tray,tp);returnNow();}
        }else if(phase==3){
            diagnostics.mark(DiagnosticStage::Startup);
            HWND host=ownedWindow(modules,L"LiteStepOriginalPopupTest");
            if(host&&GetPropW(host,L"LiteStepPreviewReady")){
                if(!workAreas.sync(ownedWindow(task,L"LSnPane"))){SessionWorkArea::logFailure(workAreas.lastFailure(),1,0);puts("Session work-area setup failed");returnNow();return 0;}
                workAreaRetry.reset();
                phase=4;
                puts("Real tray ready; no session time limit");LiteStepWindowState::set(window,L"LiteStepRealTrayReady",reinterpret_cast<HANDLE>(1));SetForegroundWindow(window);
            }
            else if(GetTickCount64()-phaseTime>15000){puts("Handoff timed out: module host did not become ready");returnNow();}
        }else if(phase==4){
            diagnostics.mark(DiagnosticStage::RuntimeHandoff);
            SessionRuntimeHandoff::prepare(ownedWindow(modules,L"LiteStepOriginalPopupTest"),originalExplorer);
            diagnostics.mark(DiagnosticStage::WallpaperDiscovery);
            HWND wallpaperCore=ownedWindow(task,L"TApplication");
            HWND wallpaperHost=ownedWindow(modules,L"LiteStepOriginalPopupTest");
            if(wallpaperCore&&GetPropW(wallpaperHost,L"LiteStep.AppRuntimeReady")&&!GetPropW(wallpaperCore,L"LiteStep.WallpaperService.1")){
                DWORD_PTR result=0;
                diagnostics.mark(DiagnosticStage::WallpaperStart);
                SendMessageTimeoutW(wallpaperCore,RegisterWindowMessageW(L"LiteStep.WallpaperService.Start.1"),
                    reinterpret_cast<WPARAM>(wallpaperHost),0,SMTO_ABORTIFHUNG,2000,&result);
            }
            // !Refresh recreates the pane while its process remains alive. Keep
            // the last work area during this bounded transition; process exits
            // are still recovered immediately by the check above.
            static SessionWorkArea::PaneRefreshGrace paneGrace;
            diagnostics.mark(DiagnosticStage::PaneDiscovery);
            HWND pane=ownedWindow(task,L"LSnPane");
            if(!paneGrace.allow(pane!=nullptr,GetTickCount64())){
                puts("Session taskbar window did not return");returnNow();return 0;
            }
            if(!pane)return 0;
            diagnostics.mark(DiagnosticStage::DockSync);
            RECT dockArea={};bool dockActive=slateDock.sync(pane,root,dockArea);
            LiteStepWindowState::set(window,L"LiteStep.DockActive",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(dockActive)));
            diagnostics.mark(DiagnosticStage::WorkAreaSync);
            ULONGLONG updateTick=GetTickCount64();
            if(workAreaRetry.ready(updateTick)){
                bool updated=workAreas.sync(pane,dockActive?dockArea:RECT{});
                unsigned previousAttempts=workAreaRetry.attempts();
                auto result=workAreaRetry.completed(updated,updateTick);
                if(!updated)SessionWorkArea::logFailure(workAreas.lastFailure(),workAreaRetry.attempts(),workAreaRetry.age(updateTick));
                else if(previousAttempts)printf("Session work-area update recovered after %u failed attempts; desktop retained\n",previousAttempts);
                if(result==SessionWorkArea::UpdateRetry::Expired){
                    puts("Session work-area update failed persistently; retry budget exhausted; requesting Explorer recovery");
                    SessionDiagnostics::Reader reader(GetCurrentProcessId());
                    SessionDiagnostics::snapshot(reader,GetCurrentProcessId(),WAIT_FAILED,0);
                    returnNow();return 0;
                }
            }
            std::wstring text=L"Real application notifications are active in SysTRAY.\r\nThey stay active until you choose Stop and return to Explorer.";
            if(returnHotkey)text+=L" Ctrl+Alt+Shift+F12 also returns.";
            diagnostics.mark(DiagnosticStage::StatusUpdate);
            SetWindowTextW(status,text.c_str());
        }
        return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
// Real notification client used only by the private-desktop integration check.
static NOTIFYICONDATAW nid={};static int clientPhase=0,callbacks=0;
#include "tray-frame-check.hpp"
static HWND clientTraySurface(){
    struct Match{DWORD process;HWND window;} match={};GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&match.process);
    EnumWindows([](HWND w,LPARAM value)->BOOL{auto m=reinterpret_cast<Match*>(value);DWORD pid=0;GetWindowThreadProcessId(w,&pid);if(pid==m->process&&GetPropW(w,L"LiteStep.TraySurface")){m->window=w;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&match));return match.window;
}
static LRESULT CALLBACK clientProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_APP+1&&LOWORD(l)==NIN_SELECT)++callbacks;
    if(m==WM_TIMER){
        if(clientPhase==0){nid.cbSize=sizeof(nid);nid.hWnd=h;nid.uID=91;nid.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;nid.uCallbackMessage=WM_APP+1;nid.hIcon=LoadIconW(nullptr,IDI_INFORMATION);wcscpy_s(nid.szTip,L"Suite receiver integration check");if(!Shell_NotifyIconW(NIM_ADD,&nid)){PostQuitMessage(21);return 0;}nid.uVersion=NOTIFYICON_VERSION_4;if(!Shell_NotifyIconW(NIM_SETVERSION,&nid)){PostQuitMessage(22);return 0;}}
        if(clientPhase==1){NOTIFYICONIDENTIFIER id={sizeof(id)};id.hWnd=h;id.uID=91;RECT r={};if(FAILED(Shell_NotifyIconGetRect(&id,&r))||r.right<=r.left){PostQuitMessage(23);return 0;}HWND tray=clientTraySurface();POINT p={(r.left+r.right)/2,(r.top+r.bottom)/2};if(!checkTrayFrame(tray)){PostQuitMessage(25);return 0;} if(FAILED(Shell_NotifyIconGetRect(&id,&r))){PostQuitMessage(26);return 0;}p={(r.left+r.right)/2,(r.top+r.bottom)/2};ScreenToClient(tray,&p);SendMessageW(tray,WM_MOUSEMOVE,0,MAKELPARAM(p.x,p.y));SendMessageW(tray,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(p.x,p.y));SendMessageW(tray,WM_LBUTTONUP,0,MAKELPARAM(p.x,p.y));}
        if(clientPhase++==2){Shell_NotifyIconW(NIM_DELETE,&nid);auto app=launch(exe,L"--survivor-test",root);bool launched=app.hProcess!=nullptr;if(app.hProcess)CloseHandle(app.hProcess);PostQuitMessage(callbacks==1+trayPageTestCallbacks&&launched?0:24);}return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
static int client(){
    if(!privateDesktop())return 30;SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc={};wc.lpfnWndProc=clientProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepSessionClient";RegisterClassW(&wc);
    HWND h=CreateWindowW(wc.lpszClassName,L"",0,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);SetTimer(h,1,300,nullptr);
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);DestroyWindow(h);return int(msg.wParam);
}
static LRESULT CALLBACK survivorProc(HWND h,UINT m,WPARAM w,LPARAM l){if(m==WM_CLOSE||m==WM_TIMER){PostQuitMessage(0);return 0;}return DefWindowProcW(h,m,w,l);}
static int survivor(){
    if(!privateDesktop())return 43;
    WNDCLASSW wc={};wc.lpfnWndProc=survivorProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepSessionSurvivorTest";RegisterClassW(&wc);
    HWND h=CreateWindowW(wc.lpszClassName,L"Disposable application",0,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);SetTimer(h,1,15000,nullptr);
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);DestroyWindow(h);return 0;
}
static int checkWorker(int mode){
    if(!privateDesktop())return 31;
    // For the crash case, the independent watchdog observes a disposable
    // supervisor process dying, not a mocked success flag.
    HANDLE dummy=nullptr;if(mode==1)dummy=launch(exe,L"--idle-test",root).hProcess;
    if(mode==1&&!dummy)return 32;
    if(!armRecovery(true,dummy,mode==2||mode==3))return 32;
    modules=launch(root+L"desktop-menu-preview\\popup-module-host.exe",L"--tray-session "+std::to_wstring(watchPid),root+L"desktop-menu-preview",false,job).hProcess;
    bool ready=false;for(int i=0;modules&&i<150;++i){HWND h=ownedWindow(modules,L"LiteStepOriginalPopupTest");if(h&&GetPropW(h,L"LiteStepPreviewReady")){ready=true;break;}if(WaitForSingleObject(modules,0)!=WAIT_TIMEOUT)break;Sleep(100);}
    DWORD moduleCode=99;if(modules)GetExitCodeProcess(modules,&moduleCode);printf("Module host status=%lu ready=%d\n",moduleCode,ready);
    if(mode==3&&ready){
        // More than twice the test watchdog interval: a healthy controller must
        // keep the session alive, while the timeout test omits these pulses.
        ULONGLONG until=GetTickCount64()+13000;
        while(GetTickCount64()<until){SetEvent(heartbeat);if(WaitForSingleObject(watch,0)!=WAIT_TIMEOUT){ready=false;break;}Sleep(100);}
        printf("Healthy heartbeat preserved session beyond recovery timeout=%d\n",ready);
    }
    DWORD code=33;if(ready){auto c=launch(exe,L"--client",root,false,job);if(c.hProcess){if(WaitForSingleObject(c.hProcess,10000)==WAIT_OBJECT_0)GetExitCodeProcess(c.hProcess,&code);CloseHandle(c.hProcess);}}
    HWND survivorWindow=nullptr;for(int i=0;i<30&&!survivorWindow;++i){survivorWindow=FindWindowW(L"LiteStepSessionSurvivorTest",nullptr);if(!survivorWindow)Sleep(50);}
    DWORD survivorPid=0;GetWindowThreadProcessId(survivorWindow,&survivorPid);HANDLE survivorProcess=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,survivorPid);
    if(mode==1&&dummy){TerminateProcess(dummy,17);CloseHandle(dummy);}else if(mode==0||mode==3)SetEvent(stopEvent);
    diagnostics.context(mode,0,modules?GetProcessId(modules):0);
    if(mode==2)diagnostics.mark(DiagnosticStage::FixtureStall);
    bool recovered=WaitForSingleObject(watch,10000)==WAIT_OBJECT_0;DWORD result=99;if(recovered)GetExitCodeProcess(watch,&result);
    bool stopped=modules&&WaitForSingleObject(modules,1000)==WAIT_OBJECT_0&&!FindWindowW(L"Shell_TrayWnd",nullptr);
    BOOL member=TRUE;bool survived=survivorProcess&&IsProcessInJob(survivorProcess,job,&member)&&!member&&WaitForSingleObject(survivorProcess,0)==WAIT_TIMEOUT;
    if(survivorWindow)PostMessageW(survivorWindow,WM_CLOSE,0,0);if(survivorProcess){WaitForSingleObject(survivorProcess,3000);CloseHandle(survivorProcess);}
    printf("Suite session: ready=%d real-notification-client=%lu recovery=%d stopped=%d mode=%d\n",ready,code,recovered&&result==0,stopped,mode);
    printf("Application launched from suite survives recovery=%d\n",survived);
    cleanup();return ready&&code==0&&recovered&&result==0&&stopped&&survived?0:34;
}
static int taskFixture(){
    if(!privateDesktop())return 44;
    WNDCLASSW wc={};wc.lpfnWndProc=survivorProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LSnPane";RegisterClassW(&wc);
    HWND h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"Disposable taskbar",WS_POPUP,0,0,300,40,nullptr,nullptr,wc.hInstance,nullptr);
    if(!h)return 45;ShowWindow(h,SW_SHOWNOACTIVATE);SetTimer(h,1,45000,nullptr);
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);DestroyWindow(h);return 0;
}
static int checkComponents(){
    if(!privateDesktop())return 46;
    recoveryTaskFixture=true;
    if(!armRecovery(true))return 47;
    task=launch(exe,L"--task-fixture",root,false,job).hProcess;
    modules=launch(root+L"desktop-menu-preview\\popup-module-host.exe",L"--tray-session "+std::to_wstring(watchPid),root+L"desktop-menu-preview",false,job).hProcess;
    auto waitReady=[](){
        auto until=GetTickCount64()+15000;
        do{SetEvent(heartbeat);HWND h=ownedWindow(modules,L"LiteStepOriginalPopupTest");if(h&&GetPropW(h,L"LiteStepPreviewReady")&&ownedWindow(task,L"LSnPane"))return true;Sleep(50);}while(GetTickCount64()<until);
        return false;
    };
    auto recover=[](){
        if(!beginComponentRecovery())return false;
        int result=0;while(result==0){SetEvent(heartbeat);result=pollComponentRecovery();if(!result)Sleep(50);}return result==1;
    };
    bool ok=task&&modules&&waitReady();DWORD taskId=GetProcessId(task),moduleId=GetProcessId(modules);
    if(ok){TerminateProcess(modules,17);ok=WaitForSingleObject(modules,3000)==WAIT_OBJECT_0&&recover()&&GetProcessId(task)==taskId&&GetProcessId(modules)!=moduleId;}
    if(ok){
        auto client=launch(exe,L"--client",root,false,job);DWORD code=99;
        if(client.hProcess){for(int i=0;i<100&&WaitForSingleObject(client.hProcess,0)==WAIT_TIMEOUT;++i){SetEvent(heartbeat);Sleep(50);}GetExitCodeProcess(client.hProcess,&code);CloseHandle(client.hProcess);}ok=code==0;
    }
    moduleId=GetProcessId(modules);
    if(ok){TerminateProcess(task,17);ok=WaitForSingleObject(task,3000)==WAIT_OBJECT_0&&recover()&&GetProcessId(modules)==moduleId&&GetProcessId(task)!=taskId;}
    if(ok){TerminateProcess(task,18);ok=WaitForSingleObject(task,3000)==WAIT_OBJECT_0&&!beginComponentRecovery();}
    SetEvent(stopEvent);bool restored=WaitForSingleObject(watch,10000)==WAIT_OBJECT_0;
    printf("Component recovery: host crash preserves taskbar, notification callbacks restored, taskbar crash preserves host, repeated crash refused=%d; cleanup=%d\n",ok,restored);
    cleanup();return ok&&restored?0:48;
}
static int selfTest(){
    HWND shell=GetShellWindow(),tray=FindWindowW(L"Shell_TrayWnd",nullptr);RECT before={};SystemParametersInfoW(SPI_GETWORKAREA,0,&before,0);
    for(int crash=0;crash<5;++crash){
        std::wstring name=L"LiteStepSuiteSessionCheck-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(crash);
        HDESK d=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);if(!d)return 35;
        auto p=launch(exe,crash==4?L"--check-components":crash==3?L"--check-heartbeat":crash==2?L"--check-timeout":crash==1?L"--check-crash":L"--check-return",root,false,nullptr,name.c_str());DWORD code=99;
        if(p.hProcess){if(WaitForSingleObject(p.hProcess,40000)==WAIT_OBJECT_0)GetExitCodeProcess(p.hProcess,&code);else TerminateProcess(p.hProcess,36);CloseHandle(p.hProcess);}CloseDesktop(d);
        if(code)return code;
    }
    RECT after={};SystemParametersInfoW(SPI_GETWORKAREA,0,&after,0);
    return shell==GetShellWindow()&&tray==FindWindowW(L"Shell_TrayWnd",nullptr)&&EqualRect(&before,&after)?0:37;
}
int wmain(int argc,wchar_t** argv){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout,nullptr,_IONBF,0);wchar_t path[MAX_PATH]={};GetModuleFileNameW(nullptr,path,MAX_PATH);exe=path;root=exe.substr(0,exe.find_last_of(L"\\")+1);
    if(argc==6&&!wcscmp(argv[1],L"--capture-hang"))return SessionHangCapture::write(wcstoul(argv[2],nullptr,10),_wcstoui64(argv[3],nullptr,10),wcstoul(argv[4],nullptr,10),argv[5]);
    bool quiet=argc==2&&!wcscmp(argv[1],L"--start-quiet");
    quietStartup=quiet;
    bool autoStart=quiet||(argc==2&&!wcscmp(argv[1],L"--start"));
    if(argc==1||autoStart||(argc==2&&!wcscmp(argv[1],L"--control"))){
        wchar_t temp[MAX_PATH]={};GetTempPathW(MAX_PATH,temp);FILE* output=nullptr;
        std::wstring log=std::wstring(temp)+L"LiteStep-TrayController-"+std::to_wstring(GetCurrentProcessId())+L".log";
        _wfreopen_s(&output,L"NUL",L"w",stdout); // GUI processes may start with no CRT stdout descriptor.
        output=_wfsopen(log.c_str(),L"a",_SH_DENYNO);
        if(output){_dup2(_fileno(output),_fileno(stdout));fclose(output);SetHandleInformation(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stdout))),HANDLE_FLAG_INHERIT,0);}
        setvbuf(stdout,nullptr,_IONBF,0);
    }
    if(argc>1&&!autoStart&&wcscmp(argv[1],L"--control")){
        if(!wcscmp(argv[1],L"--watchdog"))return watchdog(argc,argv,false);
        if(!wcscmp(argv[1],L"--watchdog-test"))return watchdog(argc,argv,true);
        if(!wcscmp(argv[1],L"--watchdog-timeout"))return watchdog(argc,argv,true,true);
        if(!wcscmp(argv[1],L"--client"))return client();
        if(!wcscmp(argv[1],L"--survivor-test"))return survivor();
        if(!wcscmp(argv[1],L"--self-test"))return selfTest();
        if(!wcscmp(argv[1],L"--check-return"))return checkWorker(0);
        if(!wcscmp(argv[1],L"--check-crash"))return checkWorker(1);
        if(!wcscmp(argv[1],L"--check-timeout"))return checkWorker(2);
        if(!wcscmp(argv[1],L"--check-heartbeat"))return checkWorker(3);
        if(!wcscmp(argv[1],L"--check-components"))return checkComponents();
        if(!wcscmp(argv[1],L"--task-fixture"))return taskFixture();
        if(!wcscmp(argv[1],L"--guard-check")){
            HWND shell=GetShellWindow(),tray=FindWindowW(L"Shell_TrayWnd",nullptr);if(!shell||!tray)return 41;
            HMODULE dll=LoadLibraryExW((root+L"desktop-menu-preview\\session-tray-service.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto start=dll?reinterpret_cast<HRESULT(__cdecl*)(HANDLE)>(GetProcAddress(dll,"SessionTrayStart")):nullptr;
            return start&&start(GetCurrentProcess())==E_ACCESSDENIED&&shell==GetShellWindow()&&tray==FindWindowW(L"Shell_TrayWnd",nullptr)?0:42;
        }
        if(!wcscmp(argv[1],L"--idle-test")){if(!privateDesktop())return 38;Sleep(45000);return 0;}
        return 39;
    }
    HANDLE singleton=CreateMutexW(nullptr,FALSE,L"Local\\LiteStepTemporaryTraySession");if(GetLastError()==ERROR_ALREADY_EXISTS)return 40;
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.lpszClassName=L"LiteStepTraySessionControl";wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&wc);
    window=CreateWindowExW(0,wc.lpszClassName,L"LiteStep \u2014 real tray session",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,120,120,620,220,nullptr,nullptr,wc.hInstance,nullptr);
    status=CreateWindowW(L"STATIC",L"Use real application notifications until you choose Stop.\r\nExplorer's shell will exit; its folder windows may close.\r\nYour other apps stay open. Stop restores Explorer.",WS_CHILD|WS_VISIBLE,18,16,570,86,window,nullptr,wc.hInstance,nullptr);
    startButton=CreateWindowW(L"BUTTON",L"Start real tray",WS_CHILD|WS_VISIBLE|WS_TABSTOP,18,115,220,38,window,reinterpret_cast<HMENU>(1),wc.hInstance,nullptr);
    HWND back=CreateWindowW(L"BUTTON",L"Stop and return to Explorer",WS_CHILD|WS_VISIBLE|WS_TABSTOP,258,115,300,38,window,reinterpret_cast<HMENU>(2),wc.hInstance,nullptr);
    for(HWND h:{status,startButton,back})SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    returnHotkey=RegisterHotKey(window,1,MOD_CONTROL|MOD_ALT|MOD_SHIFT|MOD_NOREPEAT,VK_F12)!=FALSE;SetTimer(window,1,250,nullptr);if(!quiet){ShowWindow(window,SW_SHOWNORMAL);ShowWindow(window,SW_SHOW);}
    if(quiet)ShowWindow(window,SW_HIDE);
    if(autoStart)PostMessageW(window,WM_COMMAND,1,0);
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}UnregisterHotKey(window,1);DestroyWindow(window);CloseHandle(singleton);return int(msg.wParam);
}
