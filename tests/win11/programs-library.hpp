#pragma once
#include "programs-cache.hpp"
#include <set>
#include <cwctype>
namespace ProgramsMenu {
enum class BrowseGroup { Index, Pinned, AD, EH, IL, MP, QT, UZ, Other };
inline BrowseGroup groupFor(const std::wstring& name){
    wchar_t first=name.empty()?0:name.front();
    if(first>=L'a'&&first<=L'z')first-=L'a'-L'A';
    if(first<L'A'||first>L'Z')return BrowseGroup::Other;
    if(first<=L'D')return BrowseGroup::AD;
    if(first<=L'H')return BrowseGroup::EH;
    if(first<=L'L')return BrowseGroup::IL;
    if(first<=L'P')return BrowseGroup::MP;
    if(first<=L'T')return BrowseGroup::QT;
    return BrowseGroup::UZ;
}
inline const wchar_t* groupTitle(BrowseGroup group){
    switch(group){
    case BrowseGroup::Pinned:return L"Pinned apps";
    case BrowseGroup::AD:return L"A - D";
    case BrowseGroup::EH:return L"E - H";
    case BrowseGroup::IL:return L"I - L";
    case BrowseGroup::MP:return L"M - P";
    case BrowseGroup::QT:return L"Q - T";
    case BrowseGroup::UZ:return L"U - Z";
    case BrowseGroup::Other:return L"Numbers and other characters";
    default:return L"Programs";
    }
}
inline bool contains(const std::wstring& value,const std::wstring& term){
    return term.empty()||FindNLSStringEx(LOCALE_NAME_INVARIANT,FIND_FROMSTART|NORM_IGNORECASE,value.c_str(),int(value.size()),term.c_str(),int(term.size()),nullptr,nullptr,nullptr,0)>=0;
}
inline std::vector<Entry> search(const std::vector<Entry>& entries,const std::wstring& query){
    std::vector<std::wstring> words;std::wstring word;for(auto c:query){if(iswspace(c)){if(!word.empty()){words.push_back(word);word.clear();}}else word+=c;}if(!word.empty())words.push_back(word);
    std::vector<Entry> result;for(const auto& e:entries){bool match=true;for(const auto& term:words)if(!contains(e.name,term)&&!contains(e.path,term)){match=false;break;}if(match)result.push_back(e);}return result;
}
struct Saved {std::wstring name,path;};
struct Preferences {std::vector<Saved> pins,recent;};
inline bool packageTarget(const std::wstring& path){
    if(path.compare(0,6,L"appid:")!=0 || path.size()>134)return false;
    auto separator=path.find(L'!',6);
    return separator!=path.npos && separator>6 && separator+1<path.size() &&
        path.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-!",6)==path.npos;
}
class Library {
    bool allowPackages;
    std::wstring file;std::mutex mutex;Preferences prefs;unsigned long long revision=1,epoch=0;
    static void number(std::vector<BYTE>& out,DWORD value){auto p=reinterpret_cast<BYTE*>(&value);out.insert(out.end(),p,p+sizeof(value));}
    static void string(std::vector<BYTE>& out,const std::wstring& value){number(out,DWORD(value.size()));auto p=reinterpret_cast<const BYTE*>(value.data());out.insert(out.end(),p,p+value.size()*sizeof(wchar_t));}
    static bool readNumber(const std::vector<BYTE>& in,size_t& at,DWORD& value){if(at+4>in.size())return false;memcpy(&value,in.data()+at,4);at+=4;return true;}
    static bool readString(const std::vector<BYTE>& in,size_t& at,std::wstring& value,DWORD max){DWORD count=0;if(!readNumber(in,at,count)||!count||count>max||at+count*sizeof(wchar_t)>in.size())return false;value.resize(count);memcpy(&value[0],in.data()+at,count*sizeof(wchar_t));at+=count*sizeof(wchar_t);return value.find(L'\0')==value.npos;}
    static bool absolute(const std::wstring& p){return p.size()>3&&((iswalpha(p[0])&&p[1]==L':'&&p[2]==L'\\')||(p[0]==L'\\'&&p[1]==L'\\'));}
    bool validTarget(const std::wstring& path)const{return absolute(path)||(allowPackages&&packageTarget(path));}
    void load(){
        HANDLE h=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(h==INVALID_HANDLE_VALUE)return;
        LARGE_INTEGER size={};DWORD read=0;std::vector<BYTE> bytes;
        if(GetFileSizeEx(h,&size)&&size.QuadPart>=16&&size.QuadPart<=1024*1024){bytes.resize(size_t(size.QuadPart));if(!ReadFile(h,bytes.data(),DWORD(bytes.size()),&read,nullptr)||read!=bytes.size())bytes.clear();}CloseHandle(h);
        size_t at=0;DWORD magic=0,version=0;Preferences next;
        if(!readNumber(bytes,at,magic)||magic!=0x5041534C||!readNumber(bytes,at,version)||version!=1)return;
        for(auto list:{&next.pins,&next.recent}){DWORD count=0;if(!readNumber(bytes,at,count)||count>(list==&next.pins?24u:10u))return;std::set<std::wstring,Less> seen;
            for(DWORD i=0;i<count;++i){Saved s;if(!readString(bytes,at,s.name,1024)||!readString(bytes,at,s.path,32767)||!validTarget(s.path)||!seen.insert(s.path).second)return;list->push_back(s);}}
        if(at==bytes.size())prefs=std::move(next);
    }
    HRESULT save(const Preferences& next){
        std::vector<BYTE> bytes;number(bytes,0x5041534C);number(bytes,1);
        for(const auto* list:{&next.pins,&next.recent}){number(bytes,DWORD(list->size()));for(const auto& s:*list){string(bytes,s.name);string(bytes,s.path);}}
        auto temp=file+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
        HANDLE h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
        DWORD written=0;bool ok=WriteFile(h,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size()&&FlushFileBuffers(h);DWORD error=ok?0:GetLastError();CloseHandle(h);
        if(ok&&!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){ok=false;error=GetLastError();}if(!ok){DeleteFileW(temp.c_str());return HRESULT_FROM_WIN32(error?error:ERROR_WRITE_FAULT);}
        prefs=next;++revision;return S_OK;
    }
public:
    explicit Library(const std::wstring& path,bool packages=false):allowPackages(packages),file(path){load();}
    Preferences snapshot(){std::lock_guard<std::mutex> lock(mutex);return prefs;}
    unsigned long long version(){std::lock_guard<std::mutex> lock(mutex);return revision;}
    unsigned long long historyEpoch(){std::lock_guard<std::mutex> lock(mutex);return epoch;}
    bool pinned(const std::wstring& path){std::lock_guard<std::mutex> lock(mutex);for(const auto& p:prefs.pins)if(same(p.path,path))return true;return false;}
    HRESULT pin(const Entry& entry){
        if(entry.folder||entry.name.empty()||entry.name.size()>1024||!absolute(entry.path)||entry.path.size()>32767)return E_INVALIDARG;
        std::lock_guard<std::mutex> lock(mutex);auto next=prefs;auto at=std::find_if(next.pins.begin(),next.pins.end(),[&](const Saved& s){return same(s.path,entry.path);});
        if(at!=next.pins.end())next.pins.erase(at);else{if(next.pins.size()>=24)return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);next.pins.push_back({entry.name,entry.path});}return save(next);
    }
    HRESULT launched(const Entry& entry,HRESULT result,unsigned long long started){
        if(FAILED(result))return result;
        std::lock_guard<std::mutex> lock(mutex);if(started!=epoch)return S_FALSE;
        if(entry.folder||entry.name.empty()||entry.name.size()>1024||!validTarget(entry.path)||entry.path.size()>32767)return E_INVALIDARG;
        if(!prefs.recent.empty()&&same(prefs.recent.front().path,entry.path)&&prefs.recent.front().name==entry.name)return S_OK;
        auto next=prefs;next.recent.erase(std::remove_if(next.recent.begin(),next.recent.end(),[&](const Saved& s){return same(s.path,entry.path);}),next.recent.end());
        next.recent.insert(next.recent.begin(),{entry.name,entry.path});if(next.recent.size()>10)next.recent.resize(10);return save(next);
    }
    HRESULT clear(){std::lock_guard<std::mutex> lock(mutex);auto next=prefs;next.recent.clear();auto hr=save(next);if(SUCCEEDED(hr))++epoch;return hr;}
};
inline std::shared_ptr<Library>& librarySlot(){static std::shared_ptr<Library> value;return value;}
inline std::shared_ptr<Library> library(){
    if(!librarySlot()){
        PWSTR local=nullptr;std::wstring file;
        if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DONT_VERIFY,nullptr,&local))){file=std::wstring(local)+L"\\LiteStep";CoTaskMemFree(local);CreateDirectoryW(file.c_str(),nullptr);file+=L"\\programs-menu.dat";}
        // Failure remains visible on Save; never fall back to the working directory.
        if(file.empty())file=L"?:\\LiteStep\\programs-menu.dat";
        librarySlot()=std::make_shared<Library>(file);
    }return librarySlot();
}
}
