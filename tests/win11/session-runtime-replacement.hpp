#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <cstdio>
#pragma comment(lib,"advapi32.lib")

namespace SessionRuntimeReplacement {
struct Handle {
    HANDLE value=nullptr;
    explicit Handle(HANDLE h):value(h){}
    Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    ~Handle(){if(value)CloseHandle(value);}
    HANDLE release(){auto h=value;value=nullptr;return h;}
};
inline ULONGLONG born(HANDLE process){FILETIME c{},e{},k{},u{};return GetProcessTimes(process,&c,&e,&k,&u)?(ULONGLONG(c.dwHighDateTime)<<32)|c.dwLowDateTime:0;}
inline std::wstring systemImage(){wchar_t path[MAX_PATH]{};return GetSystemDirectoryW(path,MAX_PATH)?std::wstring(path)+L"\\ShellAppRuntime.exe":L"";}
struct Identity {
    DWORD pid=0,session=0;ULONGLONG created=0;LUID logon{};std::wstring image;std::vector<BYTE> sid;
};
inline bool read(HANDLE process,Identity& value){
    Identity next;next.pid=GetProcessId(process);next.created=born(process);
    wchar_t path[32768]{};DWORD size=_countof(path);
    if(!next.pid||!next.created||!ProcessIdToSessionId(next.pid,&next.session)||!QueryFullProcessImageNameW(process,0,path,&size))return false;
    next.image=path;HANDLE token=nullptr;if(!OpenProcessToken(process,TOKEN_QUERY,&token))return false;Handle tokenOwner(token);
    TOKEN_STATISTICS stats{};DWORD needed=0;bool ok=GetTokenInformation(token,TokenStatistics,&stats,sizeof(stats),&needed)!=FALSE;
    needed=0;GetTokenInformation(token,TokenUser,nullptr,0,&needed);std::vector<BYTE> buffer(needed);
    ok=ok&&needed&&GetTokenInformation(token,TokenUser,buffer.data(),needed,&needed);
    if(ok){auto user=reinterpret_cast<TOKEN_USER*>(buffer.data());if(!IsValidSid(user->User.Sid))ok=false;else{next.sid.resize(GetLengthSid(user->User.Sid));ok=CopySid(static_cast<DWORD>(next.sid.size()),next.sid.data(),user->User.Sid)!=FALSE;next.logon=stats.AuthenticationId;}}
    if(ok)value=std::move(next);return ok;
}
inline bool compatible(const Identity& old,const Identity& next){
    return old.pid&&next.pid&&old.pid!=next.pid&&next.created>old.created&&old.session==next.session&&
        old.logon.HighPart==next.logon.HighPart&&old.logon.LowPart==next.logon.LowPart&&
        !old.image.empty()&&!_wcsicmp(old.image.c_str(),next.image.c_str())&&!old.sid.empty()&&old.sid==next.sid;
}
inline bool windowOwned(HWND window,HANDLE process){DWORD pid=0;wchar_t cls[80]{};return window&&GetWindowThreadProcessId(window,&pid)&&pid==GetProcessId(process)&&GetClassNameW(window,cls,80)&&!wcscmp(cls,L"Progman");}
// Retain the process object, not a recyclable PID. Only a previously observed
// runtime authorizes considering a successor; a random foreign shell never does.
class Lease {
    HANDLE process_=nullptr;Identity identity_;
public:
    Lease()=default;Lease(const Lease&)=delete;Lease& operator=(const Lease&)=delete;
    ~Lease(){clear();}
    void clear(){if(process_)CloseHandle(process_);process_=nullptr;identity_={};}
    DWORD pid()const{return identity_.pid;}
    bool capture(HANDLE process,const std::wstring& expected){
        Identity next;HANDLE copy=nullptr;
        if(expected.empty()||WaitForSingleObject(process,0)!=WAIT_TIMEOUT||!read(process,next)||_wcsicmp(next.image.c_str(),expected.c_str()))return false;
        if(process_&&next.pid==identity_.pid&&next.created==identity_.created)return true;
        if(!DuplicateHandle(GetCurrentProcess(),process,GetCurrentProcess(),&copy,SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,0))return false;
        clear();process_=copy;identity_=std::move(next);return true;
    }
    HANDLE successor(HWND shell,DWORD access,HWND (*currentShell)()=GetShellWindow)const{
        if(!process_||WaitForSingleObject(process_,0)!=WAIT_OBJECT_0||!shell||currentShell()!=shell)return nullptr;
        DWORD pid=0;GetWindowThreadProcessId(shell,&pid);if(!pid||pid==identity_.pid)return nullptr;
        HANDLE next=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION|access,FALSE,pid);if(!next)return nullptr;Handle owner(next);
        Identity identity;bool valid=WaitForSingleObject(next,0)==WAIT_TIMEOUT&&read(next,identity)&&compatible(identity_,identity)&&
            windowOwned(shell,next)&&currentShell()==shell;
        return valid?owner.release():nullptr;
    }
};
// Used only after session children have stopped. At most two successive
// verified replacements may be retired before reporting recovery failure.
class Recovery {
    Lease lease;unsigned retired=0;
public:
    void clear(){lease.clear();retired=0;}
    bool remember(HANDLE runtime,const std::wstring& expected=systemImage()){return lease.capture(runtime,expected);}
    DWORD pid()const{return lease.pid();}
    bool retire(HWND (*currentShell)()=GetShellWindow,HWND (*currentTray)()=nullptr) noexcept {
      try{
        if(retired>=2)return false;
        HWND tray=currentTray?currentTray():FindWindowW(L"Shell_TrayWnd",nullptr);if(tray)return false;
        HWND shell=currentShell();HANDLE next=lease.successor(shell,PROCESS_TERMINATE,currentShell);if(!next)return false;Handle owner(next);
        Identity identity;bool ok=read(next,identity)&&currentShell()==shell&&!(currentTray?currentTray():FindWindowW(L"Shell_TrayWnd",nullptr));
        // Retain the candidate's identity before terminating it, for a bounded
        // second Windows restart. Failure to retain it must not close anything.
        if(ok)ok=lease.capture(next,identity.image);
        if(ok&&currentShell()==shell&&!(currentTray?currentTray():FindWindowW(L"Shell_TrayWnd",nullptr))){++retired;ok=TerminateProcess(next,0)&&WaitForSingleObject(next,5000)==WAIT_OBJECT_0;
            printf("Runtime replacement recovery pid=%lu retired=%d attempt=%u\n",identity.pid,ok,retired);fflush(stdout);
        }else ok=false;
        return ok;
      }catch(...){puts("Runtime replacement verification failed; no further replacement recovery attempted");retired=2;return false;}
    }
};
}
