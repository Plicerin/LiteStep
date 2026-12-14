#include "protocol.hpp"
#include "frame.hpp"
#include <memory>
using namespace StandardDecoration;
static void execute(const CWPSTRUCT& message){
    DWORD pid=0,tid=GetWindowThreadProcessId(message.hwnd,&pid);
    if(pid!=GetCurrentProcessId()||tid!=GetCurrentThreadId())return;
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,mappingName(pid,tid,message.wParam).c_str());if(!mapping)return;
    auto r=(Request*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Request));if(!r){CloseHandle(mapping);return;}
    Result result=Rejected;HANDLE controller=nullptr;Frame* frame=nullptr;
    try{
        wchar_t cls[128]{};GetClassNameW(message.hwnd,cls,128);
        bool valid=r->version==protocolVersion&&r->pid==pid&&r->tid==tid&&r->window==(ULONGLONG)message.hwnd&&r->targetBirth==birth(GetCurrentProcess())&&!wcscmp(cls,fixtureClass)&&r->themePath[MAX_PATH-1]==0;
        controller=valid?OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,r->controllerPid):nullptr;
        valid=valid&&controller&&birth(controller)==r->controllerBirth&&WaitForSingleObject(controller,0)==WAIT_TIMEOUT;
        if(valid){
            frame=Frame::get(message.hwnd);
            if(r->operation==Inspect)result=frame?Applied:Native;
            else if(r->operation==Restore){if(!frame)result=Restored;else if(frame->detach()){delete frame;frame=nullptr;result=Restored;}else result=CleanupPending;}
            else if(r->operation==Apply&&!frame){
                auto design=DecorationTheme::load(r->themePath);
                // A subclass/timer callback must never point into an unloaded DLL.
                // Pin once per process; detach removes callbacks and all resources.
                // The small code image is released by Windows at application exit.
                HMODULE pin=nullptr;
                if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,(LPCWSTR)&execute,&pin)){
                    frame=new Frame;
                    if(frame->attach(message.hwnd,design,controller,DWMNCRP_USEWINDOWSTYLE,(int)r->failureStep))result=Applied;
                    else if(Frame::get(message.hwnd)==frame)result=CleanupPending;
                    else{delete frame;frame=nullptr;result=Rejected;}
                }else result=Failed;
            }
        }
    }catch(...){if(frame&&Frame::get(message.hwnd)==frame)result=CleanupPending;else{delete frame;frame=nullptr;result=Failed;}}
    if(controller)CloseHandle(controller);InterlockedExchange(&r->result,result);UnmapViewOfFile(r);CloseHandle(mapping);
}
extern "C" __declspec(dllexport) LRESULT CALLBACK StandardFrameHook(int code,WPARAM a,LPARAM b){
    if(code>=0){auto message=(CWPSTRUCT*)b;if(message&&message->message==commandMessage())execute(*message);}
    return CallNextHookEx(nullptr,code,a,b);
}
