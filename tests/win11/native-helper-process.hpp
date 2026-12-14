#pragma once
#include <windows.h>
#include <string>
#include <vector>
namespace NativeHelper {
// Bound potentially stalled Windows COM activation in a disposable native
// helper. The job contains only the helper, never the Settings application.
inline HRESULT run(const std::wstring& path,const std::wstring& arguments,DWORD timeout=15000){
    HANDLE job=CreateJobObjectW(nullptr,nullptr);if(!job)return HRESULT_FROM_WIN32(GetLastError());
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
    if(!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){auto error=GetLastError();CloseHandle(job);return HRESULT_FROM_WIN32(error);}
    std::wstring command=L"\""+path+L"\" "+arguments;std::vector<wchar_t> buffer(command.begin(),command.end());buffer.push_back(0);STARTUPINFOW startup={sizeof(startup)};PROCESS_INFORMATION process={};
    if(!CreateProcessW(path.c_str(),buffer.data(),nullptr,nullptr,FALSE,CREATE_SUSPENDED|CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)){auto error=GetLastError();CloseHandle(job);return HRESULT_FROM_WIN32(error);}
    HRESULT result=E_FAIL;
    if(AssignProcessToJobObject(job,process.hProcess)&&ResumeThread(process.hThread)!=DWORD(-1)){
        if(WaitForSingleObject(process.hProcess,timeout)==WAIT_OBJECT_0){DWORD code=0;result=GetExitCodeProcess(process.hProcess,&code)?static_cast<HRESULT>(code):E_FAIL;}
        else result=HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }else{result=HRESULT_FROM_WIN32(GetLastError());TerminateProcess(process.hProcess,1);}
    CloseHandle(job);WaitForSingleObject(process.hProcess,5000);CloseHandle(process.hThread);CloseHandle(process.hProcess);return result;
}
}
