#pragma once
// Only our clock on the private, never activated test desktop receives messages.
static unsigned long long clockStateFrame(const wchar_t* filename=nullptr) {
    DWORD owner=0;GetWindowThreadProcessId(clockWindow,&owner);
    if(!isolatedDesktop()||owner!=GetCurrentProcessId())return 0;
    RECT r={};GetClientRect(clockWindow,&r);int width=r.right,height=r.bottom;
    if(width<40||height<20)return 0;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
    HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!dc||!bmp){if(bmp)DeleteObject(bmp);if(dc)DeleteDC(dc);return 0;}
    auto old=SelectObject(dc,bmp);memset(pixels,0,width*height*4);
    SendMessageW(clockWindow,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    BOOL rendered=TRUE;GdiFlush();auto data=static_cast<unsigned*>(pixels);
    unsigned long long hash=14695981039346656037ULL;unsigned nonzero=0;
    // Above the native text: state art only, independent of clock ticks.
    for(int y=4;y<9;++y)for(int x=12;x<width-12;++x){unsigned c=data[y*width+x]&0xffffff;hash^=c;hash*=1099511628211ULL;if(c)++nonzero;}
    if(rendered&&filename){FILE* file=nullptr;if(!_wfopen_s(&file,(directory+filename).c_str(),L"wb")){
        BITMAPFILEHEADER head={};head.bfType=0x4D42;head.bfOffBits=sizeof(head)+sizeof(info.bmiHeader);head.bfSize=head.bfOffBits+width*height*4;
        fwrite(&head,sizeof(head),1,file);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,file);fwrite(pixels,width*height*4,1,file);fclose(file);
    }}
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    return rendered&&nonzero?hash:0;
}
static void clockInteractionTick() {
    static int step=0,cycles=0;static DWORD gdi=0,user=0;static unsigned timers=0;
    static unsigned long long normal=0,hover=0,pressed=0;
    auto send=[](UINT msg,WPARAM w=0){SendMessageW(clockWindow,msg,w,MAKELPARAM(28,22));};
    switch(step++){
    case 0:
        if(!clockEnabled||!PREVIEW_NCLOCK_COMPAT_SHA256[0]||!isolatedDesktop()){fail("Clock state test requires native compatibility fixture");return;}
        send(WM_MOUSELEAVE);normal=clockStateFrame(L"clock-normal.bmp");
        send(WM_MOUSEMOVE);hover=clockStateFrame(L"clock-hover.bmp");
        send(WM_LBUTTONDOWN,MK_LBUTTON);pressed=clockStateFrame(L"clock-pressed.bmp");
        if(!normal||!hover||!pressed||normal==hover||normal==pressed||hover==pressed){fail("Clock states did not render three distinct images");return;}
        send(WM_LBUTTONUP);
        if(!IsWindowVisible(nativeCalendar.handle())||clockStateFrame()!=hover){fail("Clock release lost hover or calendar command");return;}
        send(WM_LBUTTONDOWN,MK_LBUTTON);send(WM_LBUTTONUP);
        if(IsWindowVisible(nativeCalendar.handle())){fail("Second clock click did not close calendar");return;}
        for(UINT cancel:{WM_MOUSELEAVE,WM_CANCELMODE,WM_CAPTURECHANGED}){
            send(WM_LBUTTONDOWN,MK_LBUTTON);send(cancel);
            if(clockStateFrame()!=normal){fail("Clock cancelled press stuck");return;}
        }
        send(WM_LBUTTONDOWN,MK_LBUTTON);send(WM_MOUSEMOVE);
        if(clockStateFrame()!=hover){fail("Clock missed-release recovery failed");return;}
        send(WM_MOUSELEAVE);timers=clockTimers;
        puts("PASS: distinct normal/hover/pressed pixels, release, leave/cancel, missed release and calendar toggle");
        break;
    case 1:
        // Warm caches before measuring stable resource usage.
        for(int i=0;i<100;++i){send(WM_MOUSEMOVE);send(WM_LBUTTONDOWN,MK_LBUTTON);send(WM_MOUSELEAVE);}
        gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);break;
    case 2:
        for(int i=0;i<100;++i){send(WM_MOUSEMOVE);send(WM_LBUTTONDOWN,MK_LBUTTON);send(WM_MOUSELEAVE);}
        cycles+=100;if(cycles<1000)--step;
        break;
    case 3: {
        DWORD g=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),u=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
        printf("Clock stress cycles=%d GDI=%lu -> %lu USER=%lu -> %lu timers=%u -> %u\n",cycles,gdi,g,user,u,timers,clockTimers);
        if(g>gdi||u>user){
            EnumWindows([](HWND h,LPARAM)->BOOL {
                DWORD pid=0;GetWindowThreadProcessId(h,&pid);if(pid!=GetCurrentProcessId())return TRUE;
                wchar_t cls[128]={},title[256]={};GetClassNameW(h,cls,128);GetWindowTextW(h,title,256);
                wprintf(L"Owned test window: %s %s\n",cls,title);
                if(!wcscmp(cls,L"#32770"))EnumChildWindows(h,[](HWND c,LPARAM)->BOOL{wchar_t s[512]={};GetWindowTextW(c,s,512);wprintf(L"  %s\n",s);return TRUE;},0);
                return TRUE;
            },0);
        }
        if(g>gdi||u>user||clockStateFrame()!=normal||clockTimers<=timers){fail("Clock stress resource/state/timer regression");return;}
        stopClockTrace();SendMessageW(clockMessageWindow,LM_REFRESH,0,0);
        if(!findClock(true)){fail("Clock refresh did not recreate drawable");return;}
        break;
    }
    case 4:
        send(WM_MOUSEMOVE);if(clockStateFrame()!=hover){fail("Hover lost after refresh");return;}
        send(WM_LBUTTONDOWN,MK_LBUTTON);if(clockStateFrame()!=pressed){fail("Press lost after refresh");return;}
        send(WM_MOUSELEAVE);if(clockStateFrame()!=normal){fail("Normal lost after refresh");return;}
        puts("PASS: 1,000 interaction cycles, stable GDI/USER counts, ticking clock and native refresh");
        passed=true;PostMessageW(host,WM_CLOSE,0,0);break;
    }
}
