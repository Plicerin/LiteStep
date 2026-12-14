#pragma once
#include "native-shell-dialog.hpp"
#include "native-session-action.hpp"
namespace SessionAction {
class Dialog:public ShellUI::Dialog {
    Action action=Action::None;bool busy=false;UINT_PTR generation=0;
    std::function<void(Action,UINT_PTR)> request;
    bool sleepAvailable=true;
    const wchar_t* description()const{
        switch(action){
        case Action::Lock:return L"Lock this PC? Your applications will stay open. Sign in again to continue.";
        case Action::Sleep:return L"Put this PC to sleep? Your applications will stay open. Windows will use the sleep mode supported by this PC.";
        case Action::SignOut:return L"Sign out of Windows? Save your work first. Windows will ask applications to close.";
        case Action::Restart:return L"Restart Windows? Save your work first. This restarts the PC, including all open applications.";
        case Action::ShutDown:return L"Shut down this PC? Save your work first. Windows will close applications and turn off the PC.";
        default:return L"";
        }
    }
protected:
    void initialize()override{control(L"STATIC",L"",101);control(L"STATIC",L"",102);control(L"BUTTON",L"Cancel",IDCANCEL,WS_TABSTOP|BS_DEFPUSHBUTTON);control(L"BUTTON",L"",IDOK,WS_TABSTOP|BS_PUSHBUTTON);}
    void layout()override{size(484,208);place(101,20,20,444,66);place(102,20,94,444,48);place(IDCANCEL,204,156,110,34);place(IDOK,326,156,138,34);}
    bool command(int id,int)override{
        if(id!=IDOK)return false;if(busy||!valid(action)||(action==Action::Sleep&&!sleepAvailable))return true;
        if(!request){SetDlgItemTextW(window,102,L"Session controls are unavailable. LiteStep is still running.");return true;}
        busy=true;EnableWindow(GetDlgItem(window,IDOK),FALSE);SetDlgItemTextW(window,IDCANCEL,L"Close");SetDlgItemTextW(window,102,L"Requesting this action from Windows\u2026");request(action,generation);return true;
    }
public:
    void setRequest(std::function<void(Action,UINT_PTR)> callback){request=std::move(callback);}
    bool open(Action value,bool supportedSleep){
        if(!valid(value))return false;
        if(window&&busy){show((std::wstring(label(action))+L" \u2014 LightStep").c_str());return true;}
        close();action=value;sleepAvailable=supportedSleep;busy=false;++generation;
        if(!show((std::wstring(label(action))+L" \u2014 LightStep").c_str()))return false;
        SetDlgItemTextW(window,101,description());SetDlgItemTextW(window,IDOK,label(action));
        if(action==Action::Sleep&&!sleepAvailable){EnableWindow(GetDlgItem(window,IDOK),FALSE);SetDlgItemTextW(window,102,L"Sleep is not available on this PC. No power settings have been changed.");}
        else SetDlgItemTextW(window,102,L"Cancel leaves your session unchanged.");
        SendMessageW(window,DM_SETDEFID,IDCANCEL,0);SetFocus(GetDlgItem(window,IDCANCEL));return true;
    }
    void completed(UINT_PTR token,HRESULT result){
        if(token!=generation)return;busy=false;if(!window)return;
        if(SUCCEEDED(result)){close();return;}
        EnableWindow(GetDlgItem(window,IDOK),action!=Action::Sleep||sleepAvailable);SetDlgItemTextW(window,IDCANCEL,L"Cancel");
        SetDlgItemTextW(window,102,result==HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)||result==HRESULT_FROM_WIN32(ERROR_PRIVILEGE_NOT_HELD)||result==HRESULT_FROM_WIN32(ERROR_NOT_ALL_ASSIGNED)?L"Windows did not allow this action for your account. LiteStep is still running.":L"Windows could not complete the request. LiteStep is still running; you can retry or cancel.");
        SendMessageW(window,DM_SETDEFID,IDCANCEL,0);SetFocus(GetDlgItem(window,IDCANCEL));
    }
    UINT_PTR token()const{return generation;}
};
}
