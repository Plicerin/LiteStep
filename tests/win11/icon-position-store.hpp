#pragma once
#include <windows.h>
#include <shlobj.h>
#include <string>
#include <cwctype>

// Per installation, icon group and shell folder. Never touches Explorer's layout.
class IconPositionStore {
    std::wstring file;
    static std::wstring Key(const std::wstring& value) {
        unsigned long long hash=14695981039346656037ULL;
        for (wchar_t c:value) { hash^=static_cast<unsigned>(towlower(c)); hash*=1099511628211ULL; }
        wchar_t text[32]; swprintf_s(text,L"%016llx",hash); return text;
    }
public:
    void Open(const std::wstring& group,const std::wstring& folder,const std::wstring& workspace=L"") {
        file.clear(); wchar_t local[MAX_PATH]={},exe[MAX_PATH]={};
        if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local))) return;
        if (!GetModuleFileNameW(nullptr,exe,MAX_PATH)) return;
        std::wstring dir=std::wstring(local)+L"\\LiteStepPreview";
        if (!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS) return;
        const auto identity=std::wstring(exe)+L"|"+group+L"|"+folder;
        const auto legacy=dir+L"\\icons-"+Key(identity)+L".ini";
        file=legacy;
        if(!workspace.empty()){
            file=dir+L"\\icons-"+Key(identity+L"|workspace:"+workspace)+L".ini";
            // Seed once from the pre-workspace layout. Never overwrite a saved workspace.
            if(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES)
                CopyFileW(legacy.c_str(),file.c_str(),TRUE);
        }
    }
    bool Read(const std::wstring& item,UINT dpi,POINT& point) const {
        if (file.empty()||item.empty()) return false;
        wchar_t value[96]={},tail=0; int x=0,y=0;
        GetPrivateProfileStringW(L"Positions",Key(item).c_str(),L"",value,_countof(value),file.c_str());
        if (swscanf_s(value,L"%d %d %c",&x,&y,&tail,1)!=2 || x<0 || y<0 || x>100000 || y>100000) return false;
        point={MulDiv(x,dpi?dpi:96,96),MulDiv(y,dpi?dpi:96,96)}; return true;
    }
    bool Save(const std::wstring& item,UINT dpi,POINT point) const {
        if (file.empty()||item.empty()) return false;
        wchar_t value[96]; swprintf_s(value,L"%d %d",MulDiv(point.x,96,dpi?dpi:96),MulDiv(point.y,96,dpi?dpi:96));
        return WritePrivateProfileStringW(L"Positions",Key(item).c_str(),value,file.c_str())!=FALSE;
    }
    void Remove(const std::wstring& item) const {
        if (!file.empty()&&!item.empty()) WritePrivateProfileStringW(L"Positions",Key(item).c_str(),nullptr,file.c_str());
    }
};
