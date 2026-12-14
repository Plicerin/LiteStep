#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "orphaned-shell-records.hpp"
#include "session-runtime-replacement.hpp"

// Windows supplies Universal App activation for custom shells through
// ShellAppRuntime.exe. It owns a Progman window, but not Explorer's taskbar.
// Keep a live process handle: a class name or a remembered PID is not ownership.
class SessionAppRuntime {
    HANDLE job_=nullptr,process_=nullptr;
    SessionRuntimeReplacement::Lease replacementLease;
    unsigned replacements_=0;ULONGLONG lostAt_=0;std::wstring expectedImage_;
public:
    SessionAppRuntime()=default;
    SessionAppRuntime(const SessionAppRuntime&)=delete;
    SessionAppRuntime& operator=(const SessionAppRuntime&)=delete;
    ~SessionAppRuntime(){stop();}
    bool alive()const{return process_&&WaitForSingleObject(process_,0)==WAIT_TIMEOUT;}
    DWORD id()const{return alive()?GetProcessId(process_):0;}
    enum class Repair { Healthy, Waiting, Replaced, Failed };
    Repair repair(HWND (*currentShell)()=GetShellWindow) noexcept {
      try{
        if(alive()){lostAt_=0;return Repair::Healthy;}
        if(!process_||!job_||replacements_>=1)return Repair::Failed;
        if(!lostAt_)lostAt_=GetTickCount64();
        HWND shell=currentShell();
        if(!shell)return GetTickCount64()-lostAt_<2000?Repair::Waiting:Repair::Failed;
        HANDLE next=replacementLease.successor(shell,PROCESS_SET_QUOTA|PROCESS_TERMINATE,currentShell);
        if(!next)return Repair::Failed;
        SessionRuntimeReplacement::Handle owner(next);
        bool accepted=currentShell()==shell&&replacementLease.capture(next,expectedImage_)&&AssignProcessToJobObject(job_,next);
        if(!accepted){printf("Session runtime replacement adoption failed: pid=%lu error=%lu\n",GetProcessId(next),GetLastError());fflush(stdout);return Repair::Failed;}
        auto previous=GetProcessId(process_);OrphanedShellRecords::releaseExitedProcess(process_);CloseHandle(process_);process_=owner.release();++replacements_;lostAt_=0;
        printf("Session runtime replacement accepted: oldPid=%lu newPid=%lu; existing desktop retained\n",previous,id());fflush(stdout);
        return Repair::Replaced;
      }catch(...){puts("Session runtime replacement verification failed; requesting normal recovery");return Repair::Failed;}
    }
    bool ownsWindow(HWND window)const{DWORD owner=0;return window&&alive()&&GetWindowThreadProcessId(window,&owner)&&owner==GetProcessId(process_);}
    enum class Startup { Waiting, Ready, Exited, ForeignShell, Timeout };
    Startup startup(HWND shell,ULONGLONG elapsed)const{
        if(!alive())return Startup::Exited;
        if(ownsWindow(shell))return Startup::Ready;
        if(shell)return Startup::ForeignShell;
        return elapsed>=10000?Startup::Timeout:Startup::Waiting;
    }
    void stop(){
        // Job handles are not inherited. A host crash also closes this final
        // handle and removes the runtime before Explorer recovery takes over.
        if(job_){CloseHandle(job_);job_=nullptr;}
        if(process_){
            if(WaitForSingleObject(process_,5000)==WAIT_OBJECT_0)
                OrphanedShellRecords::releaseExitedProcess(process_);
            CloseHandle(process_);process_=nullptr;
        }
        replacementLease.clear();replacements_=0;lostAt_=0;expectedImage_.clear();
    }
    // Separate process-lifetime primitive so tests can use a harmless fixture,
    // never start a Windows shell runtime on the user's desktop.
    HRESULT startExecutable(const std::wstring& path,const std::wstring& arguments=L"",const wchar_t* desktop=nullptr){
        if(alive())return S_FALSE;
        stop();job_=CreateJobObjectW(nullptr,nullptr);if(!job_)return HRESULT_FROM_WIN32(GetLastError());
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        if(!SetInformationJobObject(job_,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){auto error=GetLastError();stop();return HRESULT_FROM_WIN32(error);}
        std::wstring command=L"\""+path+L"\" "+arguments;std::vector<wchar_t> buffer(command.begin(),command.end());buffer.push_back(0);
        STARTUPINFOW startup={sizeof(startup)};startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;startup.lpDesktop=const_cast<wchar_t*>(desktop);PROCESS_INFORMATION p={};
        if(!CreateProcessW(path.c_str(),buffer.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,nullptr,&startup,&p)){auto error=GetLastError();stop();return HRESULT_FROM_WIN32(error);}
        process_=p.hProcess;
        if(!AssignProcessToJobObject(job_,process_)||ResumeThread(p.hThread)==DWORD(-1)){auto error=GetLastError();TerminateProcess(process_,1);CloseHandle(p.hThread);stop();return HRESULT_FROM_WIN32(error);}
        CloseHandle(p.hThread);expectedImage_=path;
        if(!replacementLease.capture(process_,expectedImage_)){stop();return E_ACCESSDENIED;}
        return S_OK;
    }
    HRESULT start(){
        if(alive())return S_FALSE;
        if(GetShellWindow())return HRESULT_FROM_WIN32(ERROR_BUSY);
        wchar_t system[MAX_PATH]={};if(!GetSystemDirectoryW(system,MAX_PATH))return HRESULT_FROM_WIN32(GetLastError());
        return startExecutable(std::wstring(system)+L"\\ShellAppRuntime.exe");
    }
};
