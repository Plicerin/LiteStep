#pragma once
#include "CommandItem.hpp"
#include "Popup.hpp"
#include "programs-actions.hpp"
#include "windows-recent-apps.hpp"
#include <functional>
#include <windowsx.h>
class ProgramActionItem:public CommandItem {
    std::function<void()> action;
public:
    ProgramActionItem(Popup* parent,const std::wstring& title,std::function<void()> callback):CommandItem(parent,title.c_str(),L"!None"),action(std::move(callback)){}
    LRESULT WINAPI HandleMessage(HWND window,UINT msg,WPARAM w,LPARAM l,LPVOID extra)override{
        if(msg==WM_LBUTTONDOWN){auto callback=action;callback();return 0;}return CommandItem::HandleMessage(window,msg,w,l,extra);
    }
};
class ProgramItem:public CommandItem {
    ProgramsMenu::Entry entry;std::shared_ptr<ProgramsMenu::Library> preferences;bool available;
    void run(ProgramsMenu::Action action){
        auto parent=static_cast<Popup*>(mParent);auto window=parent->GetWindow()->GetWindowHandle();
        if(action==ProgramsMenu::Action::Pin){
            auto hr=preferences->pin(entry);
            if(FAILED(hr))MessageBoxW(window,hr==HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES)?L"You can pin up to 24 programs. Unpin one before adding another.":L"The pinned list could not be saved. Your existing pins are unchanged.",L"LiteStep Programs",MB_OK|MB_ICONERROR);
            else PostMessageW(window,ProgramsMenu::refreshMessage(),0,0);return;
        }
        if(!available){MessageBoxW(window,L"This program is no longer in the program catalog. You can unpin it from its context menu.",L"LiteStep Programs",MB_OK|MB_ICONINFORMATION);return;}
        if(ProgramsMenu::launch(entry,action,nullptr))parent->Close();else MessageBoxW(window,L"The program could not be started. Try again.",L"LiteStep Programs",MB_OK|MB_ICONERROR);
    }
public:
    ProgramItem(Popup* parent,const ProgramsMenu::Entry& value,bool exists=true,const std::wstring& caption=L""):CommandItem(parent,((caption.empty()?value.name:caption)+(exists?L"":L" [unavailable]")).c_str(),L"!None"),entry(value),preferences(ProgramsMenu::library()),available(exists){if(!parent->noIcons&&entry.icon)SetCachedIcon(entry.icon->value);}
    LRESULT WINAPI HandleMessage(HWND window,UINT msg,WPARAM w,LPARAM l,LPVOID extra)override{
        if(msg==WM_LBUTTONDOWN){run(ProgramsMenu::Action::Open);return 0;}
        if(msg==WM_RBUTTONUP)return 0; // The menu was already handled on button down.
        if(msg==WM_RBUTTONDOWN||msg==WM_CONTEXTMENU){
            POINT point={};if(msg==WM_CONTEXTMENU&&l!=-1){point.x=GET_X_LPARAM(l);point.y=GET_Y_LPARAM(l);}else if(msg==WM_RBUTTONDOWN)GetCursorPos(&point);else{RECT r={};mWindow->GetScreenRect(&r);point={r.left,r.bottom};}
            auto parent=static_cast<Popup*>(mParent);auto owner=parent->GetWindow()->GetWindowHandle();parent->SetKeyboardItem(this);
            HMENU menu=ProgramsMenu::contextMenu(entry,preferences->pinned(entry.path),available);if(!menu)return 0;
            UINT selected=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,owner,nullptr);DestroyMenu(menu);
            if(selected)run(static_cast<ProgramsMenu::Action>(selected));return 0;
        }
        return CommandItem::HandleMessage(window,msg,w,l,extra);
    }
};
