#pragma once
#include <windows.h>
#include <inspectable.h>
#include <roapi.h>
#include <winrt/Windows.Foundation.h>
#include <chrono>

namespace NativeNotifications {
// Narrow ABI declarations from WindowsUdk.winmd. This is an internal Windows
// shell contract, not a public SDK guarantee. Query the exact interfaces and
// fail explicitly when unavailable; never fall back to injecting Win+N.
struct __declspec(uuid("BB8446E1-05D0-5510-80DD-96E9EBD9E006")) Factory : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateInstance(INT32 view,IInspectable** result)=0;
};
struct __declspec(uuid("BC6FD3A4-3561-5629-ABDD-170AB289EF2F")) Coordinator : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE add_ShowRequested(IUnknown*,INT64*)=0;
    virtual HRESULT STDMETHODCALLTYPE remove_ShowRequested(INT64)=0;
    virtual HRESULT STDMETHODCALLTYPE add_DismissRequested(IUnknown*,INT64*)=0;
    virtual HRESULT STDMETHODCALLTYPE remove_DismissRequested(INT64)=0;
    virtual HRESULT STDMETHODCALLTYPE ReportVisibility(INT32)=0;
    virtual HRESULT STDMETHODCALLTYPE TryShowAsync(IInspectable*,void**)=0;
    virtual HRESULT STDMETHODCALLTYPE TryDismissAsync(IInspectable*,void**)=0;
    virtual HRESULT STDMETHODCALLTYPE add_VisibilityChanged(IUnknown*,INT64*)=0;
    virtual HRESULT STDMETHODCALLTYPE remove_VisibilityChanged(INT64)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Visibility(INT32*)=0;
};
struct __declspec(uuid("8F3C6994-B3E4-52A3-975C-AF266B6C6D8A")) Options : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_InvokerWindowId(UINT64*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_InvokerWindowId(UINT64)=0;
    virtual HRESULT STDMETHODCALLTYPE get_InvocationPoint(winrt::Windows::Foundation::Point*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_InvocationPoint(winrt::Windows::Foundation::Point)=0;
    virtual HRESULT STDMETHODCALLTYPE get_PreferredPlacement(INT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_PreferredPlacement(INT32)=0;
    virtual HRESULT STDMETHODCALLTYPE get_InputDeviceKind(INT32*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_InputDeviceKind(INT32)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Context(HSTRING*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Context(HSTRING)=0;
    virtual HRESULT STDMETHODCALLTYPE get_TelemetryId(HSTRING*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_TelemetryId(HSTRING)=0;
};
struct __declspec(uuid("8F7ADDF0-77E6-5A32-A9CE-E8D9905AAFD0")) ForegroundOptions : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_TransferForegroundRights(bool*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_TransferForegroundRights(bool)=0;
};
inline winrt::com_ptr<IInspectable> activate(const wchar_t* name){
    winrt::com_ptr<IInspectable> result;winrt::hstring text{name};
    winrt::check_hresult(RoActivateInstance(static_cast<HSTRING>(winrt::get_abi(text)),result.put()));return result;
}
inline winrt::com_ptr<Coordinator> coordinator(){
    winrt::com_ptr<Factory> factory;winrt::hstring name{L"WindowsUdk.UI.Shell.ShellViewCoordinator"};
    winrt::check_hresult(RoGetActivationFactory(static_cast<HSTRING>(winrt::get_abi(name)),__uuidof(Factory),factory.put_void()));
    winrt::com_ptr<IInspectable> result;winrt::check_hresult(factory->CreateInstance(0,result.put())); // ActionCenter: Windows 11 notification/calendar panel.
    return result.as<Coordinator>();
}
// Called on a COM MTA worker, never the module UI thread. Reading Visibility
// does not read notification content or require notification-listener access.
inline HRESULT toggle(HWND invoker,bool dismissOnly=false,bool* shown=nullptr) noexcept {
    if(shown)*shown=false;
    DWORD owner=0;if(!dismissOnly&&(!IsWindow(invoker)||!IsWindowVisible(invoker)||!GetWindowThreadProcessId(invoker,&owner)||owner!=GetCurrentProcessId()))return E_INVALIDARG;
    try{
        auto view=coordinator();INT32 before=1;winrt::check_hresult(view->get_Visibility(&before));
        void* raw=nullptr;bool dismiss=before==0;
        // A pending show can race with visibility publication. A close
        // request must only ever issue TryDismiss, even on a stale read.
        if(dismissOnly)dismiss=true;
        if(dismiss){auto options=activate(L"WindowsUdk.UI.Shell.DismissShellViewOptions");winrt::check_hresult(view->TryDismissAsync(options.get(),&raw));}
        else{
            auto options=activate(L"WindowsUdk.UI.Shell.ShowShellViewOptions").as<Options>();
            RECT r={};GetWindowRect(invoker,&r);
            winrt::check_hresult(options->put_InvokerWindowId(reinterpret_cast<UINT64>(invoker)));
            winrt::check_hresult(options->put_InvocationPoint({float(r.left+r.right)/2,float(r.top+r.bottom)/2}));
            winrt::check_hresult(options->put_InputDeviceKind(2)); // Mouse; keyboard entry uses the same anchored button.
            if(auto foreground=options.try_as<ForegroundOptions>())winrt::check_hresult(foreground->put_TransferForegroundRights(true));
            winrt::check_hresult(view->TryShowAsync(options.get(),&raw));
        }
        winrt::Windows::Foundation::IAsyncOperation<bool> operation{raw,winrt::take_ownership_from_abi};
        auto status=operation.wait_for(std::chrono::seconds(8));
        if(status!=winrt::Windows::Foundation::AsyncStatus::Completed)return status==winrt::Windows::Foundation::AsyncStatus::Error?operation.ErrorCode():HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        if(!operation.GetResults()){
            INT32 current=0;
            if(dismissOnly&&SUCCEEDED(view->get_Visibility(&current))&&current==1)return S_OK;
            return HRESULT_FROM_WIN32(ERROR_NOT_READY);
        }
        const INT32 expected=dismiss?1:0;auto until=GetTickCount64()+4000;
        do{INT32 visible=1;winrt::check_hresult(view->get_Visibility(&visible));if(visible==expected){if(shown)*shown=!dismiss;return S_OK;}Sleep(50);}while(GetTickCount64()<until);
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }catch(winrt::hresult_error const& error){return error.code();}catch(...){return E_FAIL;}
}
}
