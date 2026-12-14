#pragma once
#include "IWorkspaceManager.hpp"
#include "RecoveryClient.hpp"
#include <algorithm>
#include <set>
#include <map>
#include <functional>
#include <dwmapi.h>
namespace nVWM {
inline std::vector<HWND> topWindows(){
    std::vector<HWND> result;
    EnumWindows([](HWND w,LPARAM p)->BOOL{reinterpret_cast<std::vector<HWND>*>(p)->push_back(w);return TRUE;},reinterpret_cast<LPARAM>(&result));return result;
}
inline bool applicationWindow(HWND window){
    DWORD pid=0,shellPid=0;GetWindowThreadProcessId(window,&pid);GetWindowThreadProcessId(GetShellWindow(),&shellPid);
    if(!pid||pid==GetCurrentProcessId()||pid==shellPid||!IsWindowVisible(window)||GetWindow(window,GW_OWNER)
        ||(GetWindowLongPtrW(window,GWL_STYLE)&WS_CHILD)||(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)
        ||!GetWindowTextLengthW(window))return false;
    wchar_t cls[128]={};GetClassNameW(window,cls,128);
    if(!wcsncmp(cls,L"LiteStep",8)||!wcsncmp(cls,L"LSn",3)||!wcscmp(cls,L"TApplication")
        ||!wcscmp(cls,L"ConsoleWindowClass")||!wcscmp(cls,L"Progman")||!wcscmp(cls,L"WorkerW")
        ||!wcscmp(cls,L"Shell_TrayWnd")||!wcscmp(cls,L"DesktopBackgroundClass"))return false;
    DWORD cloaked=0;if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return false;
    // Also excludes the PowerShell launcher without relying on window titles.
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return false;
    wchar_t path[32768]={};DWORD length=_countof(path);bool known=QueryFullProcessImageNameW(process,0,path,&length)!=FALSE;CloseHandle(process);
    if(!known)return false;auto base=wcsrchr(path,L'\\');base=base?base+1:path;
    for(auto excluded:{L"powershell.exe",L"pwsh.exe",L"litestep.exe",L"popup-module-host.exe",L"vwm-test-host.exe",L"vwm-recovery.exe"})if(!_wcsicmp(base,excluded))return false;
    return true;
}
class ApplicationManager:public IWorkspaceManager {
    struct Group {HWND root;DWORD pid;ULONGLONG birth;int desktop;bool sticky=false;std::vector<HWND> members;HWND focus=nullptr;};
    RecoveryClient recovery;
    std::vector<Group> groups;
    std::set<HWND> seen;
    struct Released {DWORD pid,thread;ULONGLONG birth;};
    std::map<HWND,Released> released;
    std::function<std::vector<HWND>()> enumerate;
    DWORD thread=GetCurrentThreadId();
    int count,current;
    bool autoNew,autoManage,stopped=false,syncing=false;
    bool excluded(HWND window){
        auto found=released.find(window);if(found==released.end())return false;
        DWORD pid=0;DWORD ownerThread=GetWindowThreadProcessId(window,&pid);
        if(pid==found->second.pid&&ownerThread==found->second.thread&&processBirth(pid)==found->second.birth)return true;
        released.erase(found);return false;
    }
    bool onThread()const{return GetCurrentThreadId()==thread;}
    Group* group(HWND window){for(auto& g:groups)if(g.root==window||std::find(g.members.begin(),g.members.end(),window)!=g.members.end())return &g;return nullptr;}
    Group* ownerGroup(HWND window){
        // GA_ROOTOWNER uses GetParent semantics and can miss owners of overlapped
        // windows. Follow GW_OWNER explicitly, including nested dialogs.
        std::set<HWND> visited;
        for(HWND owner=GetWindow(window,GW_OWNER);owner&&visited.insert(owner).second;owner=GetWindow(owner,GW_OWNER)){
            if(auto found=group(owner))return found;
        }
        return nullptr;
    }
    void prune(){
        for(auto& g:groups){
            g.members.erase(std::remove_if(g.members.begin(),g.members.end(),[&](HWND w){if(recovery.live(w))return false;recovery.forget(w);return true;}),g.members.end());
        }
        // If a root disappears, recover surviving dialogs instead of orphaning them.
        groups.erase(std::remove_if(groups.begin(),groups.end(),[&](Group& g){if(recovery.live(g.root))return false;for(HWND w:g.members)recovery.forget(w);return true;}),groups.end());
    }
    bool append(HWND window,int desktop){
        if(!applicationWindow(window)||!recovery.enroll(window))return false;
        DWORD pid=0;GetWindowThreadProcessId(window,&pid);groups.push_back({window,pid,processBirth(pid),desktop,false,{window},nullptr});return true;
    }
    void apply(Group& g){
        bool visible=g.sticky||g.desktop==current;
        // Hide owned dialogs before the root, so implicit owner hiding cannot erase
        // their prior visibility. Restore the root first when returning.
        if(visible){for(HWND w:g.members)if(recovery.live(w))recovery.show(w);}
        else {for(auto it=g.members.rbegin();it!=g.members.rend();++it)if(recovery.live(*it))recovery.hide(*it);}
    }
    bool check(){
        if(!onThread()||stopped)return false;
        if(!recovery.alive()){recovery.fail();groups.clear();stopped=true;return false;}return true;
    }
public:
    ApplicationManager(int desktops,int initial,bool newWindows,const std::wstring& directory,bool automatic=false,
        std::function<std::vector<HWND>()> windows=topWindows):recovery(directory),enumerate(std::move(windows)),count(desktops),current(initial),autoNew(newWindows),autoManage(automatic){
        auto initialWindows=enumerate();seen.insert(initialWindows.begin(),initialWindows.end());
        if(autoManage)tick();
    }
    ~ApplicationManager(){release();}
    bool healthy()const override{return !stopped&&recovery.alive();}
    DWORD helperPid()const override{return recovery.helperPid();}
    bool validDesktop(int desktop)const override{return desktop>=1&&desktop<=count;}
    int active()const override{return current;}
    int desktops()const override{return count;}
    bool enroll(HWND window,int desktop)override{
        if(!check()||!validDesktop(desktop))return false;
        if(group(window))return move(window,desktop);
        if(!append(window,desktop))return false;released.erase(window);tick();return true;
    }
    void tick()override{
        if(!check()||syncing)return;syncing=true;prune();auto windows=enumerate();
        for(auto it=released.begin();it!=released.end();){if(!IsWindow(it->first))it=released.erase(it);else ++it;}
        for(HWND w:windows){
            if(recovery.contains(w)||!IsWindowVisible(w))continue;
            DWORD pid=0;GetWindowThreadProcessId(w,&pid);
            auto parent=ownerGroup(w);
            if(parent&&pid==parent->pid&&!(GetWindowLongPtrW(w,GWL_STYLE)&WS_CHILD)){
                if(recovery.enroll(w))parent->members.push_back(w);
            } else if(autoManage&&!excluded(w)&&applicationWindow(w)){
                // Include existing apps at startup and retry initially hidden windows
                // when they first become visible. Each root joins the active workspace.
                append(w,current);
            } else if(!autoManage&&autoNew&&!seen.count(w)&&applicationWindow(w)){
                bool tracked=false;for(const auto& g:groups)if(g.pid==pid&&g.birth==processBirth(pid)){tracked=true;break;}
                if(tracked)append(w,current);
            }
        }
        // A create event can arrive before ShowWindow. Do not mark new hidden
        // windows as observed, or manual AutoNewWindows misses their first show.
        for(auto it=seen.begin();it!=seen.end();){if(!IsWindow(*it))it=seen.erase(it);else ++it;}
        for(HWND w:windows)if(IsWindowVisible(w))seen.insert(w);
        for(auto& g:groups)apply(g);
        syncing=false;check();
    }
    bool switchTo(int desktop)override{
        if(!check()||!validDesktop(desktop))return false;
        HWND foreground=GetForegroundWindow();auto previous=group(foreground);
        bool restoreFocus=previous!=nullptr;
        if(previous)previous->focus=foreground;
        // Discover visible dialogs before hiding their roots.
        tick();current=desktop;for(auto& g:groups)apply(g);
        if(restoreFocus){for(auto& g:groups)if(g.desktop==current&&g.focus&&recovery.live(g.focus)){SetForegroundWindow(g.focus);break;}}
        return check();
    }
    bool move(HWND window,int desktop)override{
        if(!check()||!validDesktop(desktop))return false;tick();auto g=group(window);if(!g)return false;g->desktop=desktop;apply(*g);return check();
    }
    bool pin(HWND window,bool value)override{if(!check())return false;tick();auto g=group(window);if(!g)return false;g->sticky=value;apply(*g);return check();}
    int assigned(HWND window)override{if(!check())return 0;prune();auto g=group(window);return g?g->desktop:0;}
    bool pinned(HWND window)override{if(!check())return false;auto g=group(window);return g&&g->sticky;}
    bool releaseOne(HWND window)override{
        if(!check())return false;auto g=group(window);if(!g)return false;HWND root=g->root;
        DWORD pid=0;DWORD ownerThread=GetWindowThreadProcessId(root,&pid);
        released[root]={pid,ownerThread,processBirth(pid)};
        for(HWND w:g->members)recovery.forget(w);
        groups.erase(std::remove_if(groups.begin(),groups.end(),[&](const Group& item){return item.root==root;}),groups.end());return true;
    }
    void gather()override{if(!check())return;tick();for(auto& g:groups){g.desktop=current;for(HWND w:g.members)recovery.show(w);}}
    void release()override{if(!onThread())return;recovery.finish();groups.clear();stopped=true;}
};
}
