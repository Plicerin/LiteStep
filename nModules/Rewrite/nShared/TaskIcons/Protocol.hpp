#pragma once
#include <windows.h>
#pragma comment(lib,"gdi32.lib")
namespace TaskIcons {
constexpr DWORD Magic=0x54494331,Size=32;
struct Payload {DWORD magic,pid,tid;ULONGLONG window,birth;DWORD source;DWORD pixels[Size*Size];};
inline ULONGLONG birth(HANDLE p){FILETIME c{},e{},k{},u{};return GetProcessTimes(p,&c,&e,&k,&u)?(ULONGLONG(c.dwHighDateTime)<<32)|c.dwLowDateTime:0;}
inline bool identity(HWND w,DWORD pid,DWORD tid){DWORD actual=0;return IsWindow(w)&&GetWindowThreadProcessId(w,&actual)==tid&&actual==pid;}
inline HICON icon(const Payload& data){
    if(data.magic!=Magic||!data.source)return nullptr;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=Size;info.bmiHeader.biHeight=-LONG(Size);info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    void* bits=nullptr;HBITMAP color=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!color)return nullptr;CopyMemory(bits,data.pixels,sizeof(data.pixels));
    BYTE maskBits[Size*Size/8]{};HBITMAP mask=CreateBitmap(Size,Size,1,1,maskBits);
    ICONINFO ii{};ii.fIcon=TRUE;ii.hbmColor=color;ii.hbmMask=mask;
    HICON result=mask?CreateIconIndirect(&ii):nullptr;DeleteObject(color);if(mask)DeleteObject(mask);return result;
}
}
