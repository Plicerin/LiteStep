#pragma once
#include <commctrl.h>
static bool labelEnabled=false;
static bool fiveSimpleLeftPanel=false;
static bool labelFollowTaskbar=false;
static HWND labelWindow=nullptr,labelMessageWindow=nullptr;
static int labelConfirmCount=0,labelMenuCount=0;
static LRESULT CALLBACK applicationsButtonProc(HWND window,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    // Deliver the click without activating the button's original workspace.
    // The menu itself handles activation and keyboard navigation when shown.
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(window,applicationsButtonProc,id);
    return DefSubclassProc(window,msg,w,l);
}
static bool findLabel(bool checkGeometry) {
    labelWindow=FindWindowW(L"LSnLabelDrawable",nullptr);
    labelMessageWindow=FindWindowW(L"LSnLabelMessageHandler",nullptr);
    DWORD owner=0,messageOwner=0;
    GetWindowThreadProcessId(labelWindow,&owner);GetWindowThreadProcessId(labelMessageWindow,&messageOwner);
    RECT client={},bounds={};GetClientRect(labelWindow,&client);GetWindowRect(labelWindow,&bounds);
    bool ok=labelWindow&&labelMessageWindow&&owner==GetCurrentProcessId()&&messageOwner==owner
        &&IsWindowVisible(labelWindow)&&client.right>0&&client.bottom>0
        &&(!checkGeometry||(client.right==300&&client.bottom==64&&bounds.left==680&&bounds.top==330));
    printf("Original label owned/visible/configured-geometry=%d (%ld,%ld %ld x %ld)\n",ok,bounds.left,bounds.top,client.right,client.bottom);
    if(ok&&labelFollowTaskbar)
        ok=SetWindowSubclass(labelWindow,applicationsButtonProc,1,0)!=FALSE;
    return ok;
}
static bool labelSnapshot(const std::wstring& path,unsigned expectedBackground) {
    // Only this process's verified label HWND is captured, never the desktop.
    constexpr int width=300,height=64;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return false;}
    HGDIOBJ previous=SelectObject(dc,bitmap);memset(pixels,0,width*height*4);
    BOOL rendered=PrintWindow(labelWindow,dc,2);GdiFlush();
    auto data=static_cast<unsigned*>(pixels);unsigned background=0,glyphs=0;
    for(int i=0;i<width*height;++i) {
        unsigned color=data[i]&0xffffff;
        if(color==expectedBackground)++background;
        if(color==0xF1F5F9)++glyphs;
    }
    FILE* output=nullptr;
    if(rendered&&!_wfopen_s(&output,path.c_str(),L"wb")) {
        BITMAPFILEHEADER header={};header.bfType=0x4D42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+width*height*4;
        fwrite(&header,sizeof(header),1,output);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,output);fwrite(pixels,width*height*4,1,output);fclose(output);
    }
    SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
    printf("Label frame rendered=%d expected-background=%06X pixels=%u text-pixels=%u\n",rendered,expectedBackground,background,glyphs);
    return rendered&&background>1000&&glyphs>20;
}
