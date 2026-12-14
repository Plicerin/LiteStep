#pragma once
#include "Protocol.hpp"
#include <string>
namespace TaskIcons {
// One outstanding shell extraction per nCore. No thread executes DLL code
// after unload, and a stalled shell extension is killed after two seconds.
class Fallback {
    HANDLE map=nullptr,process=nullptr,job=nullptr;Payload* data=nullptr;ULONGLONG started=0;
public:
    HWND window=nullptr;ULONG_PTR token=0;
    DWORD exitCode=STILL_ACTIVE,source=0;
    ~Fallback(){stop();}
    bool busy()const{return process!=nullptr;}
    void stop(){
        if(process){if(WaitForSingleObject(process,0)==WAIT_TIMEOUT)TerminateProcess(process,1);CloseHandle(process);process=nullptr;}
        if(job){CloseHandle(job);job=nullptr;}
        if(data){UnmapViewOfFile(data);data=nullptr;}if(map){CloseHandle(map);map=nullptr;}
        window=nullptr;token=0;
    }
    bool start(const std::wstring& executable,HWND w,ULONG_PTR generation){
        stop();DWORD pid=0,tid=GetWindowThreadProcessId(w,&pid);
        HANDLE target=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!target)return false;
        ULONGLONG created=birth(target);CloseHandle(target);if(!created||!identity(w,pid,tid))return false;
        static unsigned serial=0;
        std::wstring name=L"Local\\LiteStep.TaskIcon."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L"."+std::to_wstring(++serial);
        map=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Payload),name.c_str());
        if(!map||GetLastError()==ERROR_ALREADY_EXISTS){stop();return false;}
        data=static_cast<Payload*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Payload)));if(!data){stop();return false;}
        *data={};data->magic=Magic;data->pid=pid;data->tid=tid;data->window=reinterpret_cast<ULONGLONG>(w);data->birth=created;
        job=CreateJobObjectW(nullptr,nullptr);JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){stop();return false;}
        std::wstring command=L"\""+executable+L"\" \""+name+L"\"";
        wchar_t desktop[256]{};DWORD needed=0;
        if(!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,desktop,sizeof(desktop),&needed)){stop();return false;}
        STARTUPINFOW si{sizeof(si)};si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;si.lpDesktop=desktop;PROCESS_INFORMATION child{};
        if(!CreateProcessW(executable.c_str(),&command[0],nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,nullptr,&si,&child)){stop();return false;}
        process=child.hProcess;
        bool ok=AssignProcessToJobObject(job,process)&&ResumeThread(child.hThread)!=DWORD(-1);CloseHandle(child.hThread);
        if(!ok){stop();return false;}window=w;token=generation;started=GetTickCount64();return true;
    }
    // Completion includes failure/timeout; caller schedules a bounded retry.
    bool poll(HICON& result){
        result=nullptr;if(!process)return false;
        DWORD wait=WaitForSingleObject(process,0);
        if(wait==WAIT_TIMEOUT&&GetTickCount64()-started<2000)return false;
        DWORD code=1;
        if(wait==WAIT_OBJECT_0)GetExitCodeProcess(process,&code);
        exitCode=code;source=data->source;
        if(wait==WAIT_OBJECT_0&&code==0&&identity(window,data->pid,data->tid))result=icon(*data);
        return true; // caller consumes window/token, then calls stop()
    }
};
}
