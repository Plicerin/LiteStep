#include "Protocol.hpp"
#include <shellapi.h>
#include <shobjidl.h>
#include <knownfolders.h>
#include <propkey.h>
#include <propvarutil.h>
#include <appmodel.h>
#include <string>
#include <cstdio>

static bool bitmap(HBITMAP image,TaskIcons::Payload& out){
    BITMAP bm{};if(!image||!GetObject(image,sizeof(bm),&bm)||bm.bmWidth<=0||bm.bmHeight<=0||bm.bmWidth>32||bm.bmHeight>32)return false;
    DWORD pixels[32*32]{};BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=bm.bmWidth;info.bmiHeader.biHeight=-bm.bmHeight;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=GetDC(nullptr);bool ok=GetDIBits(dc,image,0,bm.bmHeight,pixels,&info,DIB_RGB_COLORS)==UINT(bm.bmHeight);ReleaseDC(nullptr,dc);if(!ok)return false;
    int x=(32-bm.bmWidth)/2,y=(32-bm.bmHeight)/2;bool visible=false;
    for(int row=0;row<bm.bmHeight;++row)for(int col=0;col<bm.bmWidth;++col){DWORD p=pixels[row*bm.bmWidth+col];out.pixels[(row+y)*32+col+x]=p;visible|=(p>>24)!=0;}
    return visible;
}
static bool shellIcon(IShellItemImageFactory* factory,TaskIcons::Payload& out){
    HBITMAP image=nullptr;HRESULT hr=factory->GetImage({32,32},SIIGBF_ICONONLY,&image);
    bool ok=SUCCEEDED(hr)&&bitmap(image,out);if(image)DeleteObject(image);return ok;
}
static bool resolve(TaskIcons::Payload& out){
    HWND window=reinterpret_cast<HWND>(out.window);
    if(out.magic!=TaskIcons::Magic||!TaskIcons::identity(window,out.pid,out.tid))return false;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,out.pid);if(!process)return false;
    if(TaskIcons::birth(process)!=out.birth){CloseHandle(process);return false;}
    std::wstring id;IPropertyStore* props=nullptr;
    if(SUCCEEDED(SHGetPropertyStoreForWindow(window,IID_PPV_ARGS(&props)))){
        PROPVARIANT value{};if(SUCCEEDED(props->GetValue(PKEY_AppUserModel_ID,&value))&&value.vt==VT_LPWSTR&&value.pwszVal)id=value.pwszVal;
        PropVariantClear(&value);props->Release();
    }
    if(id.empty()){
        UINT32 n=0;if(GetApplicationUserModelId(process,&n,nullptr)==ERROR_INSUFFICIENT_BUFFER&&n<=32768){
            std::wstring text(n,L'\0');if(GetApplicationUserModelId(process,&n,&text[0])==ERROR_SUCCESS)id=text.c_str();
        }
    }
    IShellItemImageFactory* factory=nullptr;bool ok=false;
    if(!id.empty()&&SUCCEEDED(SHCreateItemInKnownFolder(FOLDERID_AppsFolder,0,id.c_str(),IID_PPV_ARGS(&factory)))){
        ok=shellIcon(factory,out);factory->Release();if(ok)out.source=1;
    }
    if(!ok){
        wchar_t path[32768]{};DWORD n=_countof(path);
        if(QueryFullProcessImageNameW(process,0,path,&n)&&SUCCEEDED(SHCreateItemFromParsingName(path,nullptr,IID_PPV_ARGS(&factory)))){
            ZeroMemory(out.pixels,sizeof(out.pixels));ok=shellIcon(factory,out);factory->Release();if(ok)out.source=2;
        }
    }
    CloseHandle(process);return ok&&TaskIcons::identity(window,out.pid,out.tid);
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    HANDLE map=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,argv[1]);if(!map)return 3;
    auto data=static_cast<TaskIcons::Payload*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(TaskIcons::Payload)));if(!data){CloseHandle(map);return 4;}
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);bool ok=false;
    if(SUCCEEDED(hr)){try{ok=resolve(*data);}catch(...){ok=false;}CoUninitialize();}
    if(!ok)data->source=0;UnmapViewOfFile(data);CloseHandle(map);return ok?0:5;
}
