#pragma once
#include <windows.h>
#include <array>
#include <cwchar>

namespace SessionOwnedWindow {
struct Statistics {unsigned enumerations=0,classQueries=0,cacheHits=0;};
class Cache {
    struct Entry {DWORD pid=0;FILETIME birth{};wchar_t cls[128]{};HWND window=nullptr;};
    std::array<Entry,8> entries{};size_t next=0;
    static bool matches(HWND window,DWORD wanted,const wchar_t* cls,Statistics* stats){
        DWORD pid=0;
        if(!GetWindowThreadProcessId(window,&pid)||pid!=wanted)return false;
        wchar_t name[128]{};if(stats)++stats->classQueries;
        return GetClassNameW(window,name,128)>0&&!wcscmp(name,cls);
    }
public:
    void clear(){entries={};next=0;}
    HWND find(HANDLE process,const wchar_t* cls,Statistics* stats=nullptr){
        // Validate the retained process object, not just a recyclable PID or HANDLE.
        if(!process||!cls||wcslen(cls)>=128||WaitForSingleObject(process,0)!=WAIT_TIMEOUT)return nullptr;
        DWORD pid=GetProcessId(process);FILETIME birth{},exit{},kernel{},user{};
        if(!pid||!GetProcessTimes(process,&birth,&exit,&kernel,&user))return nullptr;
        Entry* entry=nullptr;
        for(auto& e:entries)if(e.pid==pid&&CompareFileTime(&e.birth,&birth)==0&&!wcscmp(e.cls,cls)){entry=&e;break;}
        if(entry&&entry->window&&matches(entry->window,pid,cls,stats)){
            if(stats)++stats->cacheHits;return entry->window;
        }
        if(!entry){entry=&entries[next++%entries.size()];*entry={};entry->pid=pid;entry->birth=birth;wcscpy_s(entry->cls,cls);}
        entry->window=nullptr;
        struct Search {DWORD pid;const wchar_t* cls;HWND result;Statistics* stats;} search{pid,cls,nullptr,stats};
        if(stats)++stats->enumerations;
        EnumWindows([](HWND window,LPARAM parameter)->BOOL{
            auto& search=*reinterpret_cast<Search*>(parameter);
            // Do not query the class of unrelated applications on this desktop.
            if(matches(window,search.pid,search.cls,search.stats)){search.result=window;return FALSE;}
            return TRUE;
        },reinterpret_cast<LPARAM>(&search));
        entry->window=search.result;return search.result;
    }
};
}
