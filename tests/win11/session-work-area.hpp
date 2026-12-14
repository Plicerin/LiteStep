#pragma once
#include <windows.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdio>
namespace SessionWorkArea {
// A display/unlock transition must not tear down a healthy shell on its first
// transient failure. No sleeping: the controller keeps checking process health
// and sending watchdog heartbeats between attempts.
class UpdateRetry {
    bool pending=false;ULONGLONG since=0,next=0;unsigned count=0;
public:
    enum Result {Applied,Retry,Expired};
    static constexpr ULONGLONG BudgetMs=15000,IntervalMs=1000;
    bool ready(ULONGLONG now)const{return !pending||now>=next||now-since>=BudgetMs;}
    unsigned attempts()const{return count;}
    ULONGLONG age(ULONGLONG now)const{return pending?now-since:0;}
    Result completed(bool ok,ULONGLONG now){
        if(ok){reset();return Applied;}
        if(!pending){pending=true;since=now;}
        ++count;
        if(now-since>=BudgetMs)return Expired;
        next=now+IntervalMs;return Retry;
    }
    void reset(){pending=false;since=next=0;count=0;}
};
struct Failure {
    const char* operation=nullptr;DWORD error=ERROR_SUCCESS;
    HWND taskbar=nullptr;RECT bar={},desired={};std::wstring device;
};
inline void logFailure(const Failure& f,unsigned attempt,ULONGLONG age){
    SYSTEMTIME utc{};GetSystemTime(&utc);
    printf("Work-area failure UTC=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ operation=%s error=%lu attempt=%u elapsedMs=%llu taskbar=%p monitor=%ls bar=%ld,%ld,%ld,%ld desired=%ld,%ld,%ld,%ld\n",
        utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds,
        f.operation?f.operation:"unknown",f.error,attempt,age,f.taskbar,f.device.c_str(),
        f.bar.left,f.bar.top,f.bar.right,f.bar.bottom,f.desired.left,f.desired.top,f.desired.right,f.desired.bottom);
}
// nTask briefly removes its pane during !Refresh. This grace never masks a
// process exit (the session checks those before consulting it).
class PaneRefreshGrace {
    ULONGLONG since=0;bool waiting=false;
public:
    bool allow(bool present,ULONGLONG now){
        if(present){waiting=false;return true;}
        if(!waiting){waiting=true;since=now;}
        return now-since<5000;
    }
};
// Remove only the reservation whose boundary matches Explorer's actual bar.
inline RECT releaseExplorerBar(RECT monitor,RECT work,RECT bar) {
    if(bar.right<=bar.left||bar.bottom<=bar.top)return work;
    if(bar.right-bar.left>=bar.bottom-bar.top){
        if(bar.top==work.bottom&&bar.bottom>=monitor.bottom)work.bottom=monitor.bottom;
        else if(bar.bottom==work.top&&bar.top<=monitor.top)work.top=monitor.top;
    }else{
        if(bar.left==work.right&&bar.right>=monitor.right)work.right=monitor.right;
        else if(bar.right==work.left&&bar.left<=monitor.left)work.left=monitor.left;
    }
    return work;
}
inline RECT reserveTaskbar(RECT monitor,RECT base,RECT bar) {
    RECT overlap={};if(!IntersectRect(&overlap,&monitor,&bar))return base;
    // A floating panel must not reserve an entire edge of the desktop.
    if(bar.left<=monitor.left&&bar.right>=monitor.right){
        if(bar.top==monitor.top)base.top=(std::max)(base.top,bar.bottom);
        else if(bar.bottom==monitor.bottom)base.bottom=(std::min)(base.bottom,bar.top);
    }
    return base;
}
inline RECT reserveDock(RECT monitor,RECT base,RECT dock){
    if(dock.right>dock.left&&dock.bottom>dock.top&&dock.left>=monitor.left&&dock.right<=monitor.right&&dock.bottom==base.bottom&&dock.top>base.top)
        base.bottom=dock.top;
    return base;
}
struct Monitor {std::wstring device;RECT bounds={},original={},base={},last={};bool applied=false;};
inline bool valid(RECT r){return r.right>r.left&&r.bottom>r.top;}
inline bool write(RECT area) {
    // Session-only: no SPIF_UPDATEINIFILE and no persistent display setting.
    if(!SystemParametersInfoW(SPI_SETWORKAREA,0,&area,0))return false;
    SendNotifyMessageW(HWND_BROADCAST,WM_SETTINGCHANGE,SPI_SETWORKAREA,0);
    return true;
}
class Manager {
    std::vector<Monitor> saved;
    Failure failure;
    bool fail(const char* operation,DWORD error,RECT bar={},RECT desired={},const std::wstring& device=L""){
        if(!failure.operation){failure.operation=operation;failure.error=error;failure.bar=bar;failure.desired=desired;failure.device=device;}
        return false;
    }
    static std::vector<Monitor> monitors(){
        std::vector<Monitor> result;
        SetLastError(ERROR_SUCCESS);
        BOOL ok=EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR h,HDC,LPRECT,LPARAM p)->BOOL{
            MONITORINFOEXW info={};info.cbSize=sizeof(info);
            if(GetMonitorInfoW(h,&info)){
                Monitor item;item.device=info.szDevice;item.bounds=info.rcMonitor;
                item.original=item.base=info.rcWork;
                reinterpret_cast<std::vector<Monitor>*>(p)->push_back(item);
            }else return FALSE;
            return TRUE;
        },reinterpret_cast<LPARAM>(&result));if(!ok)result.clear();return result;
    }
    using Read=std::vector<Monitor>(*)();using Write=bool(*)(RECT);
    Read read;Write set;
public:
    Manager(Read reader=monitors,Write writer=write):read(reader),set(writer){}
    const Failure& lastFailure()const{return failure;}
    bool capture(DWORD explorerPid=0){
        saved=read();if(saved.empty())return false;
        struct Search {DWORD pid;std::vector<Monitor>* monitors;};Search search={explorerPid,&saved};
        if(explorerPid)EnumWindows([](HWND h,LPARAM p)->BOOL{
            auto& search=*reinterpret_cast<Search*>(p);DWORD pid=0;GetWindowThreadProcessId(h,&pid);
            if(pid!=search.pid)return TRUE;
            wchar_t cls[64]={};GetClassNameW(h,cls,64);
            if(wcscmp(cls,L"Shell_TrayWnd")&&wcscmp(cls,L"Shell_SecondaryTrayWnd"))return TRUE;
            RECT bar={};if(!GetWindowRect(h,&bar))return TRUE;
            for(auto& item:*search.monitors){RECT overlap={};if(IntersectRect(&overlap,&item.bounds,&bar))item.base=releaseExplorerBar(item.bounds,item.base,bar);}
            return TRUE;
        },reinterpret_cast<LPARAM>(&search));return true;
    }
    bool sync(HWND taskbar,RECT dock={}){
        failure={};failure.taskbar=taskbar;RECT bar={};
        if(!IsWindow(taskbar))return fail("IsWindow",ERROR_INVALID_WINDOW_HANDLE);
        SetLastError(ERROR_SUCCESS);
        if(!GetWindowRect(taskbar,&bar))return fail("GetWindowRect",GetLastError());
        bool ok=syncBounds(bar,dock);failure.taskbar=taskbar;return ok;
    }
    bool syncBounds(RECT bar,RECT dock={}){
        failure={};
        if(!valid(bar))return fail("validate-taskbar-bounds",ERROR_INVALID_DATA,bar);
        SetLastError(ERROR_SUCCESS);auto current=read();DWORD readError=GetLastError();
        if(current.empty())return fail("enumerate-monitors",readError,bar);
        bool ok=true;
        for(auto& item:saved)for(const auto& now:current){
            // Never apply stale coordinates after a monitor is removed or resized.
            if(item.device!=now.device||!EqualRect(&item.bounds,&now.bounds))continue;
            RECT desired=reserveDock(item.bounds,reserveTaskbar(item.bounds,item.base,bar),dock);
            if(!valid(desired)){fail("validate-work-area",ERROR_INVALID_DATA,bar,desired,item.device);ok=false;continue;}
            // Check actual Windows state too: unlock/resume can reset it even
            // though our desired rectangle has not changed.
            if(item.applied&&EqualRect(&desired,&item.last)&&EqualRect(&desired,&now.original))continue;
            if(!EqualRect(&desired,&now.original)){
                SetLastError(ERROR_SUCCESS);
                if(!set(desired)){DWORD error=GetLastError();fail("SPI_SETWORKAREA",error,bar,desired,item.device);ok=false;continue;}
            }
            item.last=desired;item.applied=true;
        }
        return ok;
    }
    bool restore(){
        auto current=read();bool ok=true;
        for(const auto& item:saved)for(const auto& now:current){
            if(item.device==now.device&&EqualRect(&item.bounds,&now.bounds)&&!EqualRect(&item.original,&now.original))
                ok=set(item.original)&&ok;
        }
        saved.clear();return ok;
    }
};
}
