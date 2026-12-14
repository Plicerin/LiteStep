#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <cwchar>

namespace CaptureEditor {
// Private, inherited IPC: no named endpoint and no user-controlled command line.
struct Request { DWORD length; HRESULT result; wchar_t file[32768]; };
inline void release(HANDLE& h){if(h){CloseHandle(h);h=nullptr;}}
template<class Open> int serve(HANDLE mapping,HANDLE request,HANDLE complete,Open open){
    auto data=static_cast<Request*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Request)));
    if(!data)return 2;
    while(WaitForSingleObject(request,INFINITE)==WAIT_OBJECT_0){
        auto length=data->length;
        data->result=length>0&&length<32768&&data->file[length]==0&&wcslen(data->file)==length
            ?open(std::wstring(data->file,length)):E_INVALIDARG;
        if(!SetEvent(complete))break;
    }
    UnmapViewOfFile(data);return 0;
}
class Broker {
    std::mutex mutex;
    bool closed=false;
    HANDLE job=nullptr,process=nullptr,mapping=nullptr,request=nullptr,complete=nullptr;
    Request* data=nullptr;
    void stop(){
        release(job); // Contains only our broker; launched apps break away.
        if(process)WaitForSingleObject(process,5000);
        release(process);if(data){UnmapViewOfFile(data);data=nullptr;}
        release(mapping);release(request);release(complete);
    }
    HRESULT start(const std::wstring& path){
        if(process&&WaitForSingleObject(process,0)==WAIT_TIMEOUT)return S_OK;
        stop();
        SECURITY_ATTRIBUTES security={sizeof(security),nullptr,TRUE};
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,&security,PAGE_READWRITE,0,sizeof(Request),nullptr);
        request=CreateEventW(&security,FALSE,FALSE,nullptr);complete=CreateEventW(&security,FALSE,FALSE,nullptr);
        if(!mapping||!request||!complete){auto hr=HRESULT_FROM_WIN32(GetLastError());stop();return hr;}
        data=static_cast<Request*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Request)));
        if(!data){auto hr=HRESULT_FROM_WIN32(GetLastError());stop();return hr;}
        job=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        if(!job||!SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){auto hr=HRESULT_FROM_WIN32(GetLastError());stop();return hr;}
        SIZE_T bytes=0;InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        std::vector<BYTE> attributes(bytes);auto list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        if(!InitializeProcThreadAttributeList(list,1,0,&bytes)){auto hr=HRESULT_FROM_WIN32(GetLastError());stop();return hr;}
        HANDLE inherited[]={mapping,request,complete};
        if(!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited,sizeof(inherited),nullptr,nullptr)){
            auto hr=HRESULT_FROM_WIN32(GetLastError());DeleteProcThreadAttributeList(list);stop();return hr;
        }
        auto command=L"\""+path+L"\" --capture-broker "+std::to_wstring(reinterpret_cast<UINT_PTR>(mapping))+L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(request))+L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(complete));
        std::vector<wchar_t> buffer(command.begin(),command.end());buffer.push_back(0);
        STARTUPINFOEXW startup={};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=list;
        PROCESS_INFORMATION child={};
        BOOL created=CreateProcessW(path.c_str(),buffer.data(),nullptr,nullptr,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&startup.StartupInfo,&child);
        auto error=GetLastError();DeleteProcThreadAttributeList(list);
        for(auto handle:inherited)SetHandleInformation(handle,HANDLE_FLAG_INHERIT,0);
        if(!created){stop();return HRESULT_FROM_WIN32(error);}
        process=child.hProcess;
        if(!AssignProcessToJobObject(job,process)||ResumeThread(child.hThread)==DWORD(-1)){
            error=GetLastError();TerminateProcess(process,1);CloseHandle(child.hThread);stop();return HRESULT_FROM_WIN32(error);
        }
        CloseHandle(child.hThread);return S_OK;
    }
public:
    Broker()=default;Broker(const Broker&)=delete;Broker& operator=(const Broker&)=delete;
    ~Broker(){stop();}
    void close(){std::lock_guard<std::mutex> lock(mutex);closed=true;stop();}
    DWORD id(){std::lock_guard<std::mutex> lock(mutex);return process?GetProcessId(process):0;}
    HRESULT open(const std::wstring& helper,const std::wstring& file,DWORD timeout=15000){
        if(file.empty()||file.size()>=32768||file.find(L'\0')!=std::wstring::npos)return E_INVALIDARG;
        std::lock_guard<std::mutex> lock(mutex);if(closed)return HRESULT_FROM_WIN32(ERROR_CANCELLED);auto hr=start(helper);if(FAILED(hr))return hr;
        data->length=static_cast<DWORD>(file.size());memcpy(data->file,file.c_str(),(file.size()+1)*sizeof(wchar_t));data->result=E_PENDING;
        ResetEvent(complete);
        if(!SetEvent(request)){hr=HRESULT_FROM_WIN32(GetLastError());stop();return hr;}
        HANDLE waiting[]={complete,process};auto state=WaitForMultipleObjects(2,waiting,FALSE,timeout);
        if(state==WAIT_OBJECT_0)return data->result;
        hr=HRESULT_FROM_WIN32(state==WAIT_TIMEOUT?ERROR_TIMEOUT:state==WAIT_OBJECT_0+1?ERROR_PROCESS_ABORTED:GetLastError());
        stop();return hr;
    }
};
}
