#pragma once
#include <appmodel.h>
#include <UIAutomation.h>
#include <winrt/base.h>
#include <string>

namespace MicrosoftMediaPlayer {
inline constexpr wchar_t appId[]=L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic";

inline bool ownsProcess(DWORD pid){
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return false;
    wchar_t id[130]={};UINT32 length=ARRAYSIZE(id);
    LONG status=GetApplicationUserModelId(process,&length,id);
    CloseHandle(process);
    return status==ERROR_SUCCESS && !_wcsicmp(id,appId);
}
struct Window { HWND frame=nullptr; DWORD pid=0; };
inline BOOL CALLBACK findPlayer(HWND window,LPARAM data){
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(!ownsProcess(pid))return TRUE;
    auto& found=*reinterpret_cast<Window*>(data);
    found.frame=GetAncestor(window,GA_ROOT);found.pid=pid;return FALSE;
}
inline BOOL CALLBACK findFrame(HWND window,LPARAM data){
    if(GetWindow(window,GW_OWNER))return TRUE;
    if(!findPlayer(window,data))return FALSE;
    wchar_t cls[64]={};
    if(GetClassNameW(window,cls,ARRAYSIZE(cls))&&!wcscmp(cls,L"ApplicationFrameWindow"))
        EnumChildWindows(window,findPlayer,data);
    return reinterpret_cast<Window*>(data)->frame==nullptr;
}

enum class ButtonResult { Unavailable, Disabled, Invoked, Failed };
inline ButtonResult trackButton(bool next){
    Window target;EnumWindows(findFrame,reinterpret_cast<LPARAM>(&target));
    if(!target.frame)return ButtonResult::Unavailable;
    auto automation=winrt::create_instance<IUIAutomation2>(CLSID_CUIAutomation8);
    winrt::check_hresult(automation->put_ConnectionTimeout(900));
    winrt::check_hresult(automation->put_TransactionTimeout(900));
    winrt::com_ptr<IUIAutomationElement> frame,button;
    if(FAILED(automation->ElementFromHandle(target.frame,frame.put())))return ButtonResult::Unavailable;
    VARIANT id{};id.vt=VT_BSTR;id.bstrVal=SysAllocString(next?L"MTCNextTrackButton":L"MTCPreviousTrackButton");
    winrt::com_ptr<IUIAutomationCondition> condition;
    HRESULT hr=automation->CreatePropertyCondition(UIA_AutomationIdPropertyId,id,condition.put());
    VariantClear(&id);
    if(FAILED(hr)||FAILED(frame->FindFirst(TreeScope_Descendants,condition.get(),button.put()))||!button)return ButtonResult::Unavailable;
    int owner=0;BOOL enabled=FALSE;
    if(FAILED(button->get_CurrentProcessId(&owner))||DWORD(owner)!=target.pid||
       FAILED(button->get_CurrentIsEnabled(&enabled)))return ButtonResult::Unavailable;
    if(!enabled)return ButtonResult::Disabled;
    winrt::com_ptr<IUIAutomationInvokePattern> invoke;
    if(FAILED(button->GetCurrentPatternAs(UIA_InvokePatternId,__uuidof(IUIAutomationInvokePattern),invoke.put_void())))return ButtonResult::Unavailable;
    // Never retry an invoke failure via another mechanism: the app may have
    // changed tracks before its response timed out.
    return SUCCEEDED(invoke->Invoke())?ButtonResult::Invoked:ButtonResult::Failed;
}
}
