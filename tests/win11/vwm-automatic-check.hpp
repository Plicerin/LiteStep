#pragma once
#include "../../modules/nVWM/ApplicationManager.hpp"
static void automaticCheck(){
    require(!previewOnly&&!automatic,"Automatic test requires the host's manual configuration");
    Fixture a(L"automatic existing A"),b(L"automatic existing B"),delayed(L"automatic delayed");
    ShowWindowAsync(delayed.root,SW_HIDE);
    until([&]{return !IsWindowVisible(delayed.root);},"Delayed fixture did not hide itself");
    // Exercise the production manager with enumeration restricted to our own
    // disposable processes. The check must never enroll the user's applications.
    std::vector<DWORD> pids{a.process.dwProcessId,b.process.dwProcessId,delayed.process.dwProcessId};
    auto enumerate=[&]{
        std::vector<HWND> result{control,GetShellWindow()};
        for(HWND w:nVWM::topWindows()){
            DWORD pid=0;GetWindowThreadProcessId(w,&pid);
            if(std::find(pids.begin(),pids.end(),pid)!=pids.end())result.push_back(w);
        }
        return result;
    };
    nVWM::ApplicationManager automaticManager(2,1,true,directory,true,enumerate);
    auto wait=[&](const std::function<bool()>& predicate,const char* message){until([&]{automaticManager.tick();return predicate();},message);};
    require(automaticManager.healthy(),"Automatic recovery helper missing");
    require(automaticManager.assigned(a.root)==1&&automaticManager.assigned(b.root)==1,"Existing windows not automatically assigned");
    require(!automaticManager.assigned(control)&&!automaticManager.assigned(GetShellWindow()),"Automatic mode captured host or shell");
    require(!automaticManager.assigned(delayed.root),"Initially hidden window was captured");
    automaticManager.switchTo(2);
    wait([&]{return !IsWindowVisible(a.root)&&!IsWindowVisible(b.root);},"Existing windows remained on empty workspace");
    Fixture fresh(L"automatic new process");pids.push_back(fresh.process.dwProcessId);
    wait([&]{return automaticManager.assigned(fresh.root)==2&&IsWindowVisible(fresh.root);},"New process window did not join active workspace");
    ShowWindowAsync(delayed.root,SW_SHOWNOACTIVATE);
    wait([&]{return automaticManager.assigned(delayed.root)==2;},"First-show window did not join active workspace");
    automaticManager.switchTo(1);
    wait([&]{return IsWindowVisible(a.root)&&IsWindowVisible(b.root)&&!IsWindowVisible(fresh.root)&&!IsWindowVisible(delayed.root);},"Automatic workspace separation failed");
    puts("PASS: existing apps assigned without selection; new processes and initially hidden windows join current workspace; shell and host excluded");
    PostMessageW(a.root,WM_APP+1,0,0);HWND dialog=nullptr;
    wait([&]{dialog=a.find(a.title+L" dialog");return dialog&&automaticManager.assigned(dialog)==1;},"Automatic owned dialog not grouped");
    automaticManager.switchTo(2);
    wait([&]{return !IsWindowVisible(a.root)&&!IsWindowVisible(dialog);},"Automatic owned dialog did not follow root");
    automaticManager.pin(a.root,true);
    wait([&]{return IsWindowVisible(a.root)&&IsWindowVisible(dialog);},"Automatic sticky group failed");
    automaticManager.pin(a.root,false);
    wait([&]{return !IsWindowVisible(a.root)&&!IsWindowVisible(dialog);},"Automatic unpin failed");
    require(automaticManager.releaseOne(b.root),"Automatic individual release failed");
    wait([&]{return IsWindowVisible(b.root);},"Released window not restored");
    for(int i=0;i<4;++i){automaticManager.switchTo(i%2+1);automaticManager.tick();}
    require(!automaticManager.assigned(b.root)&&IsWindowVisible(b.root),"Automatic mode recaptured a released window");
    require(automaticManager.enroll(b.root,1),"Explicit re-enrollment failed");
    wait([&]{return !IsWindowVisible(b.root);},"Re-enrolled window not moved");
    DWORD helper=automaticManager.helperPid();HANDLE watch=OpenProcess(SYNCHRONIZE,FALSE,helper);
    automaticManager.release();
    until([&]{return IsWindowVisible(a.root)&&IsWindowVisible(dialog)&&IsWindowVisible(b.root)&&IsWindowVisible(fresh.root)&&IsWindowVisible(delayed.root);},"Automatic unload did not restore windows");
    require(!GetPropW(a.root,nVWM::managedProperty)&&!GetPropW(b.root,nVWM::managedProperty),"Automatic unload left window markers");
    require(watch&&WaitForSingleObject(watch,1000)==WAIT_OBJECT_0,"Automatic helper leaked");CloseHandle(watch);
    puts("PASS: automatic owned dialogs, sticky/unpin, persistent release, explicit re-enrollment and clean unload recovery");
    nVWM::ApplicationManager restart(2,1,true,directory,true,enumerate);
    restart.switchTo(2);
    until([&]{return !IsWindowVisible(a.root)&&!IsWindowVisible(fresh.root);},"Automatic restart did not separate windows");
    HANDLE recoveryProcess=OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,restart.helperPid());
    require(recoveryProcess!=nullptr,"Automatic recovery process missing");
    TerminateProcess(recoveryProcess,91);WaitForSingleObject(recoveryProcess,2000);CloseHandle(recoveryProcess);
    restart.tick();
    until([&]{return IsWindowVisible(a.root)&&IsWindowVisible(b.root)&&IsWindowVisible(fresh.root);},"Automatic helper failure did not restore windows");
    require(!restart.healthy(),"Automatic management continued after recovery failure");
    puts("PASS: automatic restart and helper failure restore managed applications");
}
