#pragma once
#include "RecoveryProtocol.hpp"
#include <map>
#include <string>
#include <vector>
namespace nVWM {
class RecoveryClient {
    HANDLE process=nullptr;
    HWND receiver=nullptr,sender=nullptr;
    bool failed=false;
    UINT_PTR serial=static_cast<UINT_PTR>(GetTickCount64())^reinterpret_cast<UINT_PTR>(this);
    std::map<HWND,RecoveryRecord> journal;
    bool send(RecoveryOp op,const RecoveryRecord& record={}){
        if(!alive())return false;
        RecoveryRequest request{op,record};COPYDATASTRUCT data{protocol,sizeof(request),&request};DWORD_PTR result=0;
        if(!SendMessageTimeoutW(receiver,WM_COPYDATA,reinterpret_cast<WPARAM>(sender),reinterpret_cast<LPARAM>(&data),SMTO_ABORTIFHUNG|SMTO_BLOCK,1000,&result)){
            fail();return false;
        }
        return result!=0;
    }
public:
    explicit RecoveryClient(const std::wstring& directory){
        HANDLE watch=nullptr,read=nullptr,write=nullptr;
        SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
        if(!DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&watch,SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,0))return;
        if(!CreatePipe(&read,&write,&security,0)){CloseHandle(watch);return;}
        SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
        SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);std::vector<BYTE> buffer(size);
        auto attributes=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
        HANDLE inherited[]={watch,write};bool made=InitializeProcThreadAttributeList(attributes,1,0,&size)!=FALSE;
        STARTUPINFOEXW start={};start.StartupInfo.cb=sizeof(start);start.StartupInfo.dwFlags=STARTF_USESHOWWINDOW;start.StartupInfo.wShowWindow=SW_HIDE;start.lpAttributeList=attributes;
        PROCESS_INFORMATION info={};
        std::wstring path=directory+L"vwm-recovery.exe";
        std::wstring command=L"\""+path+L"\" "+std::to_wstring(reinterpret_cast<UINT_PTR>(watch))+L" "+std::to_wstring(reinterpret_cast<UINT_PTR>(write));
        if(made&&UpdateProcThreadAttribute(attributes,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited,sizeof(inherited),nullptr,nullptr)
            &&CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,nullptr,directory.c_str(),&start.StartupInfo,&info)){
            process=info.hProcess;CloseHandle(info.hThread);
        }
        if(made)DeleteProcThreadAttributeList(attributes);
        CloseHandle(watch);CloseHandle(write);
        if(process){
            ULONGLONG end=GetTickCount64()+3000;DWORD available=0;
            while(GetTickCount64()<end&&WaitForSingleObject(process,0)==WAIT_TIMEOUT){
                if(!PeekNamedPipe(read,nullptr,0,nullptr,&available,nullptr))break;
                if(available>=sizeof(receiver)){DWORD got=0;ReadFile(read,&receiver,sizeof(receiver),&got,nullptr);if(got!=sizeof(receiver))receiver=nullptr;break;}
                Sleep(10);
            }
            DWORD owner=0;GetWindowThreadProcessId(receiver,&owner);
            if(owner!=GetProcessId(process))receiver=nullptr;
        }
        CloseHandle(read);
        sender=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!receiver||!sender)fail();
    }
    ~RecoveryClient(){finish();if(sender)DestroyWindow(sender);if(process)CloseHandle(process);}
    bool alive()const{return !failed&&process&&receiver&&WaitForSingleObject(process,0)==WAIT_TIMEOUT;}
    DWORD helperPid()const{return process?GetProcessId(process):0;}
    void fail(){
        if(failed)return;failed=true;
        // End our helper before fallback recovery, so it cannot later hide a window.
        if(process&&WaitForSingleObject(process,0)==WAIT_TIMEOUT){TerminateProcess(process,1);WaitForSingleObject(process,2000);}
        for(auto& item:journal)restoreRecord(item.second);
        journal.clear();
    }
    bool enroll(HWND window){
        RecoveryRecord r;r.window=window;r.thread=GetWindowThreadProcessId(window,&r.pid);r.created=processBirth(r.pid);r.cookie=++serial;if(!r.cookie)r.cookie=++serial;
        if(!send(RecoveryOp::Enroll,r))return false;journal[window]=r;return true;
    }
    bool live(HWND window)const{auto it=journal.find(window);return it!=journal.end()&&sameWindow(it->second);}
    bool contains(HWND window)const{return journal.count(window)!=0;}
    bool hide(HWND window){
        auto it=journal.find(window);if(it==journal.end()||!sameWindow(it->second))return false;
        auto& r=it->second;
        if(!r.hidden){
            if(!IsWindowVisible(window))return true;
            WINDOWPLACEMENT p={sizeof(p)};if(!GetWindowPlacement(window,&p))return false;r.show=p.showCmd;
        }else if(!IsWindowVisible(window))return true;
        r.hidden=TRUE;return send(RecoveryOp::Hide,r);
    }
    bool show(HWND window){
        auto it=journal.find(window);if(it==journal.end())return false;
        if(!it->second.hidden)return true;
        if(!send(RecoveryOp::Show,it->second))return false;
        // send may trigger failure cleanup and erase the journal.
        it=journal.find(window);if(it!=journal.end())it->second.hidden=FALSE;return true;
    }
    void forget(HWND window){
        auto it=journal.find(window);if(it==journal.end())return;
        RecoveryRecord saved=it->second;
        if(!send(RecoveryOp::Forget,saved))restoreRecord(saved);
        journal.erase(window);
    }
    void finish(){
        if(alive()){
            if(send(RecoveryOp::Exit)&&WaitForSingleObject(process,3000)==WAIT_OBJECT_0){journal.clear();return;}
        }
        fail();
    }
};
}
