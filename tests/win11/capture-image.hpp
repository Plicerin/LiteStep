#pragma once
#include <windows.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <vector>
#include <string>
#include <cstring>
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"shlwapi.lib")
namespace CaptureImage {
using Microsoft::WRL::ComPtr;
inline bool valid(const std::vector<BYTE>& data){
    if(data.size()<sizeof(BITMAPINFOHEADER))return false;auto h=reinterpret_cast<const BITMAPINFOHEADER*>(data.data());
    return h->biSize==sizeof(*h)&&h->biWidth>0&&h->biHeight<0&&h->biHeight!=LONG_MIN&&h->biPlanes==1&&h->biBitCount==32&&h->biCompression==BI_RGB
        &&UINT64(h->biWidth)*UINT64(-INT64(h->biHeight))*4<=512ull*1024*1024&&data.size()==sizeof(*h)+UINT64(h->biWidth)*UINT64(-INT64(h->biHeight))*4;
}
inline std::vector<BYTE> read(HGLOBAL dib){
    std::vector<BYTE> data;SIZE_T size=GlobalSize(dib);if(size<sizeof(BITMAPINFOHEADER)||size>512ull*1024*1024+sizeof(BITMAPINFOHEADER))return data;
    auto memory=static_cast<const BYTE*>(GlobalLock(dib));if(!memory)return data;
    // GlobalAlloc can round up. Copy only the exact header and pixel payload.
    auto h=reinterpret_cast<const BITMAPINFOHEADER*>(memory);if(h->biWidth>0&&h->biHeight<0){UINT64 bytes=sizeof(*h)+UINT64(h->biWidth)*UINT64(-INT64(h->biHeight))*4;if(bytes<=size)data.assign(memory,memory+bytes);}
    GlobalUnlock(dib);if(!valid(data))data.clear();return data;
}
inline bool copy(HWND owner,const std::vector<BYTE>& data){
    if(!valid(data))return false;HGLOBAL dib=GlobalAlloc(GMEM_MOVEABLE,data.size());if(!dib)return false;auto p=GlobalLock(dib);if(!p){GlobalFree(dib);return false;}memcpy(p,data.data(),data.size());GlobalUnlock(dib);
    bool ok=false;if(OpenClipboard(owner)){if(EmptyClipboard()&&SetClipboardData(CF_DIB,dib)){ok=true;dib=nullptr;}CloseClipboard();}if(dib)GlobalFree(dib);return ok;
}
inline HRESULT savePng(const std::vector<BYTE>& data,const std::wstring& path){
    if(!valid(data))return E_INVALIDARG;ComPtr<IWICImagingFactory> factory;HRESULT hr=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));if(FAILED(hr))return hr;
    ComPtr<IStream> stream;hr=SHCreateStreamOnFileEx(path.c_str(),STGM_WRITE|STGM_SHARE_EXCLUSIVE|STGM_CREATE,FILE_ATTRIBUTE_NORMAL,TRUE,nullptr,&stream);if(FAILED(hr))return hr;
    ComPtr<IWICBitmapEncoder> encoder;ComPtr<IWICBitmapFrameEncode> frame;ComPtr<IPropertyBag2> properties;
    if(SUCCEEDED(hr))hr=factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder);
    if(SUCCEEDED(hr))hr=encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache);
    if(SUCCEEDED(hr))hr=encoder->CreateNewFrame(&frame,&properties);if(SUCCEEDED(hr))hr=frame->Initialize(properties.Get());
    auto h=reinterpret_cast<const BITMAPINFOHEADER*>(data.data());UINT width=h->biWidth,height=-h->biHeight;
    if(SUCCEEDED(hr))hr=frame->SetSize(width,height);WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;
    if(SUCCEEDED(hr))hr=frame->SetPixelFormat(&format);if(SUCCEEDED(hr)&&format!=GUID_WICPixelFormat24bppBGR)hr=E_FAIL;
    // CF_DIB's unused alpha byte is zero. Encode opaque RGB, not transparent PNG.
    std::vector<BYTE> row(width*3);auto source=data.data()+sizeof(*h);
    for(UINT y=0;SUCCEEDED(hr)&&y<height;++y){for(UINT x=0;x<width;++x)memcpy(row.data()+x*3,source+(SIZE_T(y)*width+x)*4,3);hr=frame->WritePixels(1,width*3,width*3,row.data());}
    if(SUCCEEDED(hr))hr=frame->Commit();if(SUCCEEDED(hr))hr=encoder->Commit();return hr;
}
inline std::wstring temporaryPath(){
    wchar_t temp[MAX_PATH]={};DWORD n=GetTempPathW(MAX_PATH,temp);if(!n||n>=MAX_PATH)return {};
    std::wstring folder=std::wstring(temp)+L"LiteStep-Captures";if(!CreateDirectoryW(folder.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};
    DWORD attributes=GetFileAttributesW(folder.c_str());if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_REPARSE_POINT))return {};
    // Only our own GUID-named temporary PNGs expire; saved copies are untouched.
    WIN32_FIND_DATAW item={};HANDLE find=FindFirstFileW((folder+L"\\capture-*.png").c_str(),&item);FILETIME now;GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER current={};current.LowPart=now.dwLowDateTime;current.HighPart=now.dwHighDateTime;
    if(find!=INVALID_HANDLE_VALUE){do{std::wstring name=item.cFileName;GUID parsed={};
        if(name.size()!=50||name.substr(0,8)!=L"capture-"||name.substr(46)!=L".png"||FAILED(CLSIDFromString(name.substr(8,38).c_str(),&parsed))||(item.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))continue;
        ULARGE_INTEGER written={};written.LowPart=item.ftLastWriteTime.dwLowDateTime;written.HighPart=item.ftLastWriteTime.dwHighDateTime;
        if(current.QuadPart>written.QuadPart&&current.QuadPart-written.QuadPart>7ull*24*60*60*10000000)DeleteFileW((folder+L"\\"+name).c_str());
    }while(FindNextFileW(find,&item));FindClose(find);}
    GUID id={};if(FAILED(CoCreateGuid(&id)))return {};wchar_t value[40];StringFromGUID2(id,value,40);return folder+L"\\capture-"+value+L".png";
}
}
