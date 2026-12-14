#pragma once
#include <windows.h>
#include <powrprof.h>
#include <reason.h>
#include <functional>
#include <string>
#include <utility>
#pragma comment(lib,"powrprof.lib")
#pragma comment(lib,"advapi32.lib")
namespace SessionAction {
enum class Action:UINT {None,Lock,Sleep,SignOut,Restart,ShutDown};
inline Action parse(const wchar_t* value){
    if(!value)return Action::None;
    for(auto pair:{std::pair<const wchar_t*,Action>{L"Lock",Action::Lock},{L"Sleep",Action::Sleep},{L"SignOut",Action::SignOut},{L"Restart",Action::Restart},{L"ShutDown",Action::ShutDown}})if(!_wcsicmp(value,pair.first))return pair.second;
    return Action::None;
}
inline const wchar_t* argument(Action a){switch(a){case Action::Lock:return L"Lock";case Action::Sleep:return L"Sleep";case Action::SignOut:return L"SignOut";case Action::Restart:return L"Restart";case Action::ShutDown:return L"ShutDown";default:return L"";}}
inline const wchar_t* label(Action a){switch(a){case Action::Lock:return L"Lock";case Action::Sleep:return L"Sleep";case Action::SignOut:return L"Sign out";case Action::Restart:return L"Restart Windows";case Action::ShutDown:return L"Shut down";default:return L"Session";}}
inline bool valid(Action a){return a>=Action::Lock&&a<=Action::ShutDown;}
inline bool canSleep(){SYSTEM_POWER_CAPABILITIES caps={};return GetPwrCapabilities(&caps)&&(caps.SystemS1||caps.SystemS2||caps.SystemS3||caps.AoAc);}
struct Calls {
    std::function<HRESULT()> privilege,lock,sleep;
    std::function<HRESULT(UINT,DWORD)> exit;
    std::function<bool()> sleepAvailable;
};
// Kept separate from the OS calls so tests can prove exact action/flag routing
// without issuing a power request, changing token privileges or locking the PC.
inline HRESULT dispatch(Action a,const Calls& calls){
    if(!valid(a))return E_INVALIDARG;
    if(a==Action::Lock)return calls.lock();
    if(a==Action::Sleep&&!calls.sleepAvailable())return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    if(a!=Action::SignOut){auto hr=calls.privilege();if(FAILED(hr))return hr;}
    if(a==Action::Sleep)return calls.sleep();
    UINT flags=a==Action::SignOut?EWX_LOGOFF:a==Action::Restart?EWX_REBOOT:EWX_POWEROFF;
    return calls.exit(flags,SHTDN_REASON_MAJOR_OTHER|SHTDN_REASON_MINOR_OTHER|SHTDN_REASON_FLAG_PLANNED);
}
inline HRESULT lastError(){DWORD error=GetLastError();return HRESULT_FROM_WIN32(error?error:ERROR_GEN_FAILURE);}
// Runs only in the disposable native helper, after explicit UI confirmation.
#ifndef LITESTEP_SESSION_ACTION_TEST
inline HRESULT execute(Action action){
    HANDLE token=nullptr;TOKEN_PRIVILEGES previous={};DWORD previousBytes=sizeof(previous);bool changed=false;
    Calls calls;
    calls.privilege=[&](){
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY,&token))return lastError();
        TOKEN_PRIVILEGES requested={};requested.PrivilegeCount=1;requested.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
        if(!LookupPrivilegeValueW(nullptr,SE_SHUTDOWN_NAME,&requested.Privileges[0].Luid))return lastError();
        SetLastError(ERROR_SUCCESS);if(!AdjustTokenPrivileges(token,FALSE,&requested,sizeof(previous),&previous,&previousBytes))return lastError();
        DWORD error=GetLastError();changed=error==ERROR_SUCCESS;return error==ERROR_SUCCESS?S_OK:HRESULT_FROM_WIN32(error);
    };
    calls.lock=[](){return LockWorkStation()?S_OK:lastError();};
    calls.sleep=[](){return SetSuspendState(FALSE,FALSE,FALSE)?S_OK:lastError();};
    calls.sleepAvailable=canSleep;
    calls.exit=[](UINT flags,DWORD reason){return ExitWindowsEx(flags,reason)?S_OK:lastError();};
    HRESULT result=dispatch(action,calls);if(changed)AdjustTokenPrivileges(token,FALSE,&previous,0,nullptr,nullptr);if(token)CloseHandle(token);return result;
}
#endif
}
