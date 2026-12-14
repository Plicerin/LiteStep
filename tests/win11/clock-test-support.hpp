#pragma once
static bool clockEnabled=false;
static bool clockInteractionCheck=false;
static bool clockNativeStates=false;
static HWND clockWindow=nullptr,clockMessageWindow=nullptr;
static WNDPROC clockOriginalProc=nullptr;
static unsigned clockTimers=0,clockPaints=0,clockInitialTimers=0;
static unsigned long long clockFirstHash=0;
static LRESULT CALLBACK clockTraceProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_TIMER)++clockTimers;
    if(message==WM_PAINT)++clockPaints;
    return CallWindowProcW(clockOriginalProc,window,message,w,l);
}
static bool findClock(bool trace) {
    clockWindow=FindWindowW(L"LSnClockDrawable",nullptr);
    clockMessageWindow=FindWindowW(L"LSnClockMessageHandler",nullptr);
    DWORD owner=0,messageOwner=0;
    GetWindowThreadProcessId(clockWindow,&owner);GetWindowThreadProcessId(clockMessageWindow,&messageOwner);
    RECT bounds={};GetClientRect(clockWindow,&bounds);
    bool ok=clockWindow&&clockMessageWindow&&owner==GetCurrentProcessId()&&messageOwner==owner
        &&IsWindowVisible(clockWindow)&&bounds.right>0&&bounds.bottom>0
        &&(!trace||clockInteractionCheck||(bounds.right==200&&bounds.bottom==200));
    printf("Original clock owned/visible/configured-size=%d (%ld x %ld)\n",ok,bounds.right,bounds.bottom);
    if(ok && trace) {
        clockTimers=clockPaints=0;
        clockOriginalProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(clockWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(clockTraceProc)));
        ok=clockOriginalProc!=nullptr;
    }
    return ok;
}
static void stopClockTrace() {
    if(clockOriginalProc && IsWindow(clockWindow))SetWindowLongPtrW(clockWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(clockOriginalProc));
    clockOriginalProc=nullptr;
}
static unsigned long long clockSnapshot(const std::wstring& path) {
    // Capture only this process's verified clock HWND, never the desktop or other apps.
    constexpr int width=200,height=200;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return 0;}
    HGDIOBJ previous=SelectObject(dc,bitmap);
    memset(pixels,0,width*height*4);
    BOOL rendered=TRUE;
    if(clockNativeStates)SendMessageW(clockWindow,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    else rendered=PrintWindow(clockWindow,dc,2);
    GdiFlush();
    auto data=static_cast<unsigned*>(pixels);unsigned distinct=0,background=0,seconds=0;
    unsigned long long hash=14695981039346656037ULL;
    for(int i=0;i<width*height;++i){
        unsigned color=data[i]&0x00ffffff;hash^=color;hash*=1099511628211ULL;
        if(color!=(data[0]&0xffffff))++distinct;
        if(color==0x182231)++background;
        if(color==0xFFA24A)++seconds;
    }
    FILE* output=nullptr;
    if(rendered&&distinct>100&&!_wfopen_s(&output,path.c_str(),L"wb")) {
        BITMAPFILEHEADER header={};header.bfType=0x4D42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+width*height*4;
        fwrite(&header,sizeof(header),1,output);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,output);fwrite(pixels,width*height*4,1,output);fclose(output);
    }
    SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
    printf("Clock frame rendered=%d varied pixels=%u configured-background=%u seconds-hand=%u hash=%llu\n",rendered,distinct,background,seconds,hash);
    return rendered&&distinct>100&&background>1000&&seconds>10?hash:0;
}
