#pragma once
// Plain data crosses the worker/UI boundary; no shell interfaces or UI objects do.
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <map>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <algorithm>
namespace ProgramsMenu {
struct Less { bool operator()(const std::wstring& a,const std::wstring& b)const{return _wcsicmp(a.c_str(),b.c_str())<0;} };
struct Icon { HICON value; explicit Icon(HICON h):value(h){} ~Icon(){if(value)DestroyIcon(value);} };
struct Entry {std::wstring name,path,stamp;bool folder=false;std::shared_ptr<Icon> icon;};
struct Snapshot {
    unsigned long long version=0;unsigned errors=0;
    std::vector<std::wstring> programs,startMenu;
    std::map<std::wstring,std::vector<Entry>,Less> folders;
    std::vector<Entry> alphabetical;
    std::wstring signature;
};
inline bool same(const std::wstring& a,const std::wstring& b){return !Less()(a,b)&&!Less()(b,a);}
inline bool beneath(const std::wstring& path,const std::wstring& root){return path.size()>root.size()&&path[root.size()]==L'\\'&&!_wcsnicmp(path.c_str(),root.c_str(),root.size());}
inline std::vector<Entry> catalog(const Snapshot& snapshot){
    std::map<std::wstring,Entry,Less> unique;
    for(const auto& folder:snapshot.folders){
        bool included=false;for(const auto& root:snapshot.programs)if(same(folder.first,root)||beneath(folder.first,root)){included=true;break;}
        if(included)for(const auto& e:folder.second)if(!e.folder)unique.emplace(e.path,e);
    }
    std::vector<Entry> result;for(auto& pair:unique)result.push_back(pair.second);
    std::sort(result.begin(),result.end(),[](const Entry&a,const Entry&b){return same(a.name,b.name)?Less()(a.path,b.path):Less()(a.name,b.name);});return result;
}
class Cache {
    struct State {
        HANDLE stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        HANDLE refresh=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        HANDLE done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        std::mutex mutex;std::shared_ptr<const Snapshot> snapshot;
        std::vector<std::wstring> roots;bool icons=true;
        ~State(){CloseHandle(stop);CloseHandle(refresh);CloseHandle(done);}
    };
    struct Context {std::shared_ptr<State> state;HMODULE module;};
    std::shared_ptr<State> state;
    static bool stopped(const std::shared_ptr<State>& s){return WaitForSingleObject(s->stop,0)==WAIT_OBJECT_0;}
    static std::wstring known(REFKNOWNFOLDERID id){PWSTR p=nullptr;std::wstring r;if(SUCCEEDED(SHGetKnownFolderPath(id,KF_FLAG_DONT_VERIFY,nullptr,&p))){r=p;CoTaskMemFree(p);}return r;}
    static void scan(const std::wstring& path,Snapshot& out,const std::shared_ptr<State>& s,unsigned depth){
        if(stopped(s)||depth>32||out.folders.size()>10000||out.folders.count(path))return;
        WIN32_FIND_DATAW data={};HANDLE find=FindFirstFileW((path+L"\\*").c_str(),&data);
        auto& entries=out.folders[path];
        if(find==INVALID_HANDLE_VALUE){if(GetLastError()!=ERROR_FILE_NOT_FOUND)++out.errors;return;}
        do{
            if(stopped(s))break;
            if(data.cFileName[0]==L'.'&&(!data.cFileName[1]||(data.cFileName[1]==L'.'&&!data.cFileName[2])))continue;
            if(data.dwFileAttributes&(FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM))continue;
            Entry e;e.path=path+L"\\"+data.cFileName;e.name=data.cFileName;
            // Junctions are launchable entries; never follow loops or external trees.
            e.folder=(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(data.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT);
            if(!e.folder){auto dot=e.name.find_last_of(L'.');if(dot!=std::wstring::npos){auto ext=e.name.substr(dot);if(!_wcsicmp(ext.c_str(),L".lnk")||!_wcsicmp(ext.c_str(),L".url")||!_wcsicmp(ext.c_str(),L".appref-ms"))e.name.resize(dot);}}
            e.stamp=std::to_wstring(data.ftLastWriteTime.dwHighDateTime)+L":"+std::to_wstring(data.ftLastWriteTime.dwLowDateTime)+L":"+std::to_wstring(data.nFileSizeLow)+L":"+std::to_wstring(data.nFileSizeHigh)+L":"+std::to_wstring(data.dwFileAttributes);
            entries.push_back(e);
        }while(FindNextFileW(find,&data));
        FindClose(find);
        std::sort(entries.begin(),entries.end(),[](const Entry&a,const Entry&b){return a.folder!=b.folder?a.folder:Less()(a.name,b.name);});
        for(const auto& e:entries)if(e.folder)scan(e.path,out,s,depth+1);
        // Prune from the leaves up so a chain of empty folders also disappears.
        entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const Entry& e){
            auto child=out.folders.find(e.path);
            return e.folder&&child!=out.folders.end()&&child->second.empty();
        }),entries.end());
    }
    static void publish(const std::shared_ptr<State>& s,std::shared_ptr<Snapshot> next){
        next->alphabetical=catalog(*next);
        std::lock_guard<std::mutex> lock(s->mutex);
        next->version=s->snapshot?s->snapshot->version+1:1;s->snapshot=next;
    }
    static void failed(const std::shared_ptr<State>& s){
        std::lock_guard<std::mutex> lock(s->mutex);
        if(!s->snapshot){auto empty=std::make_shared<Snapshot>();empty->version=1;empty->errors=1;s->snapshot=empty;}
    }
    static void run(const std::shared_ptr<State>& s){
        HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        auto roots=s->roots;
        std::vector<std::wstring> programs,start;
        if(roots.empty()){
            for(auto id:{&FOLDERID_Programs,&FOLDERID_CommonPrograms}){auto p=known(*id);if(!p.empty())programs.push_back(p);}
            for(auto id:{&FOLDERID_StartMenu,&FOLDERID_CommonStartMenu}){auto p=known(*id);if(!p.empty())start.push_back(p);}
            roots=start;for(auto& p:programs)if(std::find(roots.begin(),roots.end(),p)==roots.end())roots.push_back(p);
        }else{programs=roots;start=roots;}
        std::vector<HANDLE> changes;
        for(const auto& root:roots){HANDLE h=FindFirstChangeNotificationW(root.c_str(),TRUE,FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_LAST_WRITE|FILE_NOTIFY_CHANGE_SIZE);if(h!=INVALID_HANDLE_VALUE)changes.push_back(h);}
        std::shared_ptr<const Snapshot> previous;
        while(!stopped(s)){
            auto next=std::make_shared<Snapshot>();next->programs=programs;next->startMenu=start;
            for(const auto& root:roots)scan(root,*next,s,0);
            if(stopped(s))break;
            for(const auto& dir:next->folders){next->signature+=dir.first+L"\n";for(const auto& e:dir.second)next->signature+=e.path+L"|"+e.stamp+L"\n";}
            next->signature+=L"errors="+std::to_wstring(next->errors);
            if(!previous||previous->signature!=next->signature){
                std::map<std::wstring,Entry,Less> old;
                if(previous)for(const auto& dir:previous->folders)for(const auto& e:dir.second)old[e.path]=e;
                for(auto& dir:next->folders)for(auto& e:dir.second){auto it=old.find(e.path);if(it!=old.end()&&it->second.stamp==e.stamp){e.icon=it->second.icon;e.name=it->second.name;}}
                // Names/launch paths are available before slow icon handlers run.
                publish(s,next);previous=next;
                if(s->icons){
                    auto decorated=std::make_shared<Snapshot>(*next);bool changed=false;
                    for(auto& dir:decorated->folders){for(auto& e:dir.second){
                        if(stopped(s))break;
                        if(!e.icon){SHFILEINFOW info={};if(SHGetFileInfoW(e.path.c_str(),0,&info,sizeof(info),SHGFI_ICON|SHGFI_SMALLICON|SHGFI_DISPLAYNAME)){
                            if(info.hIcon){e.icon=std::make_shared<Icon>(info.hIcon);changed=true;}
                            if(info.szDisplayName[0]&&e.name!=info.szDisplayName){e.name=info.szDisplayName;changed=true;}
                        }}
                    }if(stopped(s))break;}
                    if(changed&&!stopped(s)){publish(s,decorated);previous=decorated;}
                }
            }
            std::vector<HANDLE> waits={s->stop,s->refresh};waits.insert(waits.end(),changes.begin(),changes.end());
            DWORD result=WaitForMultipleObjects(static_cast<DWORD>(waits.size()),waits.data(),FALSE,30000);
            if(result==WAIT_OBJECT_0)break;
            if(result>=WAIT_OBJECT_0+2&&result<WAIT_OBJECT_0+waits.size()){
                // Coalesce installer bursts, then acknowledge all signaled watches.
                if(WaitForSingleObject(s->stop,250)==WAIT_OBJECT_0)break;
                for(HANDLE h:changes)if(WaitForSingleObject(h,0)==WAIT_OBJECT_0)FindNextChangeNotification(h);
            }
        }
        for(HANDLE h:changes)FindCloseChangeNotification(h);
        if(SUCCEEDED(com))CoUninitialize();
    }
    static DWORD WINAPI worker(void* value){
        HMODULE module=nullptr;
        {std::unique_ptr<Context> context(static_cast<Context*>(value));module=context->module;
         try{run(context->state);}catch(...){failed(context->state);}
         SetEvent(context->state->done);}
        // A stalled shell icon handler must not block desktop Stop or run in an
        // unloaded DLL. The worker owns this module reference until it returns.
        if(module)FreeLibraryAndExitThread(module,0);return 0;
    }
public:
    explicit Cache(const std::vector<std::wstring>& roots={},bool icons=true):state(std::make_shared<State>()){
        state->roots=roots;state->icons=icons;HMODULE module=nullptr;
        if(!state->stop||!state->refresh||!state->done||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&worker),&module)){failed(state);return;}
        auto context=new Context{state,module};HANDLE thread=CreateThread(nullptr,0,worker,context,0,nullptr);
        if(thread)CloseHandle(thread);else{delete context;FreeLibrary(module);failed(state);SetEvent(state->done);}
    }
    ~Cache(){SetEvent(state->stop);}
    std::shared_ptr<const Snapshot> peek(){std::lock_guard<std::mutex> lock(state->mutex);return state->snapshot;}
    void refresh(){SetEvent(state->refresh);}
    bool stopAndWait(DWORD milliseconds){SetEvent(state->stop);return WaitForSingleObject(state->done,milliseconds)==WAIT_OBJECT_0;}
};
inline std::shared_ptr<Cache>& shared(){static std::shared_ptr<Cache> cache;return cache;}
inline std::shared_ptr<Cache> acquire(){if(!shared())shared()=std::make_shared<Cache>();return shared();}
inline void shutdown(){shared().reset();}
}
