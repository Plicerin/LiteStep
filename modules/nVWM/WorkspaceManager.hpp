// New LiteStep x64 VWM foundation. GPL-2.0-or-later, like the containing project.
#pragma once
#include <windows.h>
#include <algorithm>
#include <memory>
#include <vector>
#include "IWorkspaceManager.hpp"

namespace nVWM {
// The first build deliberately accepts only explicitly enrolled windows on the
// host UI thread. No application enumeration, shell hooks or foreign-window writes.
class WorkspaceManager:public IWorkspaceManager {
    struct Entry {
        HWND window;
        int desktop;
        bool sticky=false, hiddenByUs=false;
        UINT showCommand=SW_SHOWNORMAL;
    };
    static constexpr LPCWSTR property=L"LiteStep.nVWM.Enrollment.1";
    std::vector<std::unique_ptr<Entry>> entries;
    DWORD thread=GetCurrentThreadId();
    int count, current;
    bool onThread() const {return thread==GetCurrentThreadId();}
    bool live(const Entry& e) const {
        DWORD pid=0;
        return GetWindowThreadProcessId(e.window,&pid)==thread && pid==GetCurrentProcessId()
            && GetPropW(e.window,property)==reinterpret_cast<HANDLE>(const_cast<Entry*>(&e));
    }
    void prune() {
        entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& e){return !live(*e);}),entries.end());
    }
    Entry* find(HWND window) {
        prune();for(auto& e:entries)if(e->window==window)return e.get();return nullptr;
    }
    void show(Entry& e) {
        if(!e.hiddenByUs)return;
        ShowWindow(e.window,e.showCommand==SW_SHOWMINIMIZED?SW_SHOWMINNOACTIVE:SW_SHOWNA);
        e.hiddenByUs=false;
    }
    void apply(Entry& e) {
        if(e.sticky||e.desktop==current){show(e);return;}
        if(e.hiddenByUs||!IsWindowVisible(e.window))return;
        WINDOWPLACEMENT p={sizeof(p)};
        if(!GetWindowPlacement(e.window,&p))return;
        e.showCommand=p.showCmd;e.hiddenByUs=true;ShowWindow(e.window,SW_HIDE);
    }
public:
    WorkspaceManager(int desktops,int initial):count(desktops),current(initial){}
    ~WorkspaceManager(){release();}
    bool validDesktop(int desktop) const {return desktop>=1&&desktop<=count;}
    int active() const {return current;}
    int desktops() const {return count;}
    bool enroll(HWND window,int desktop) {
        if(!onThread()||!validDesktop(desktop))return false;
        DWORD pid=0;
        if(!window||GetWindowThreadProcessId(window,&pid)!=thread||pid!=GetCurrentProcessId()
            ||GetAncestor(window,GA_ROOT)!=window||GetWindow(window,GW_OWNER)
            ||(GetWindowLongPtrW(window,GWL_STYLE)&WS_CHILD)||!IsWindowVisible(window))return false;
        if(auto e=find(window))return move(window,desktop);
        if(GetPropW(window,property))return false;
        auto e=std::make_unique<Entry>();e->window=window;e->desktop=desktop;
        if(!SetPropW(window,property,reinterpret_cast<HANDLE>(e.get())))return false;
        entries.push_back(std::move(e));apply(*entries.back());return true;
    }
    bool switchTo(int desktop) {
        if(!onThread()||!validDesktop(desktop))return false;
        current=desktop;prune();for(auto& e:entries)apply(*e);return true;
    }
    bool move(HWND window,int desktop) {
        if(!onThread()||!validDesktop(desktop))return false;
        auto e=find(window);if(!e)return false;e->desktop=desktop;apply(*e);return true;
    }
    bool pin(HWND window,bool sticky) {
        if(!onThread())return false;auto e=find(window);if(!e)return false;
        e->sticky=sticky;apply(*e);return true;
    }
    int assigned(HWND window){if(!onThread())return 0;auto e=find(window);return e?e->desktop:0;}
    bool pinned(HWND window){if(!onThread())return false;auto e=find(window);return e&&e->sticky;}
    void gather() {
        if(!onThread())return;prune();for(auto& e:entries){e->desktop=current;show(*e);}
    }
    void release() {
        if(!onThread())return;
        for(auto& e:entries)if(live(*e)){show(*e);RemovePropW(e->window,property);}
        entries.clear();
    }
};
}
