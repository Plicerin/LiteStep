#pragma once
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
static bool switchEnabled=false,switchTestMode=false;
static HWND switchWindow=nullptr,switchMessageWindow=nullptr,switchTargets[2]={};
static unsigned switchBlockedHotkeys=0,switchBlockedUnregisters=0,switchThumbnails=0,switchThumbnailFailures=0,switchReleased=0;
static unsigned switchForegroundPending=0;
static BOOL WINAPI switchRegisterHotKey(HWND,int,UINT,UINT) {
    ++switchBlockedHotkeys;SetLastError(ERROR_ACCESS_DENIED);return FALSE;
}
static BOOL WINAPI switchUnregisterHotKey(HWND,int) {++switchBlockedUnregisters;return TRUE;}
static BOOL WINAPI switchEnumDesktop(HDESK desktop,WNDENUMPROC callback,LPARAM parameter) {
    if(!switchTestMode)return EnumDesktopWindows(desktop,callback,parameter);
    // Only controlled test windows enter automatic selection/activation or captures.
    for(HWND target:switchTargets)if(IsWindow(target)&&!callback(target,parameter))return FALSE;
    return TRUE;
}
static HWND WINAPI switchFindWindow(LPCWSTR cls,LPCWSTR title) {
    // The preview's contained nDesk background is not a usable switching target.
    if(reinterpret_cast<ULONG_PTR>(cls)>0xffff&&!wcscmp(cls,L"DesktopBackgroundClass"))return nullptr;
    return FindWindowW(cls,title);
}
static HRESULT WINAPI switchRegisterThumbnail(HWND destination,HWND source,PHTHUMBNAIL thumbnail) {
    HRESULT hr=DwmRegisterThumbnail(destination,source,thumbnail);
    if(switchTestMode){if(SUCCEEDED(hr))++switchThumbnails;else ++switchThumbnailFailures;printf("Switcher DWM registration: %08lX\n",hr);}
    return hr;
}
static HRESULT WINAPI switchUnregisterThumbnail(HTHUMBNAIL thumbnail) {
    HRESULT hr=DwmUnregisterThumbnail(thumbnail);
    if(switchTestMode&&SUCCEEDED(hr))++switchReleased;
    return hr;
}
static bool guardSwitchImports(HMODULE module) {
    // Preview-local import guards; the original archived DLL is unchanged on disk.
    auto base=reinterpret_cast<BYTE*>(module);
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    auto imports=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    unsigned found=0;
    for(auto item=imports;item->Name;++item) {
        if(!item->OriginalFirstThunk)continue;
        auto names=reinterpret_cast<IMAGE_THUNK_DATA*>(base+item->OriginalFirstThunk);
        auto slots=reinterpret_cast<IMAGE_THUNK_DATA*>(base+item->FirstThunk);
        for(;names->u1.AddressOfData;++names,++slots) {
            if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;
            const char* name=reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+names->u1.AddressOfData)->Name);
            ULONG_PTR replacement=0;unsigned flag=0;
            if(!strcmp(name,"RegisterHotKey")){replacement=reinterpret_cast<ULONG_PTR>(switchRegisterHotKey);flag=1;}
            if(!strcmp(name,"UnregisterHotKey")){replacement=reinterpret_cast<ULONG_PTR>(switchUnregisterHotKey);flag=2;}
            if(!strcmp(name,"EnumDesktopWindows")){replacement=reinterpret_cast<ULONG_PTR>(switchEnumDesktop);flag=4;}
            if(!strcmp(name,"FindWindowW")){replacement=reinterpret_cast<ULONG_PTR>(switchFindWindow);flag=8;}
            if(!strcmp(name,"DwmRegisterThumbnail")){replacement=reinterpret_cast<ULONG_PTR>(switchRegisterThumbnail);flag=16;}
            if(!strcmp(name,"DwmUnregisterThumbnail")){replacement=reinterpret_cast<ULONG_PTR>(switchUnregisterThumbnail);flag=32;}
            if(!replacement)continue;
            DWORD old=0,ignored=0;
            if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),PAGE_READWRITE,&old))return false;
            slots->u1.Function=replacement;
            if(!VirtualProtect(&slots->u1.Function,sizeof(slots->u1.Function),old,&ignored))return false;
            found|=flag;
        }
    }
    printf("Switcher preview import guards=%u (required 63)\n",found);return found==63;
}
static bool findSwitcher() {
    switchMessageWindow=FindWindowW(L"LSnTaskSwitchMessageHandler",nullptr);
    switchWindow=nullptr;
    EnumThreadWindows(GetCurrentThreadId(),[](HWND window,LPARAM)->BOOL {
        wchar_t cls[128]={};GetClassNameW(window,cls,128);RECT r={};GetClientRect(window,&r);
        if(!wcscmp(cls,L"LSnTaskSwitchDrawable")&&r.right>32)switchWindow=window;
        return TRUE;
    },0);
    DWORD owner=0;GetWindowThreadProcessId(switchMessageWindow,&owner);
    bool ok=switchWindow&&switchMessageWindow&&owner==GetCurrentProcessId()&&switchBlockedHotkeys==2;
    printf("Original switcher owned/ready=%d; Alt+Tab registrations blocked=%u\n",ok,switchBlockedHotkeys);return ok;
}
static bool createSwitchTargets() {
    WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepSwitchTestTarget";
    wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
    wc.lpfnWndProc=[](HWND window,UINT message,WPARAM w,LPARAM l)->LRESULT {
        if(message==WM_CLOSE){ShowWindow(window,SW_HIDE);return 0;}
        return DefWindowProcW(window,message,w,l);
    };
    RegisterClassW(&wc);
    for(int i=0;i<2;++i) {
        switchTargets[i]=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,i?L"Switcher test B":L"Switcher test A",WS_OVERLAPPEDWINDOW,
            1280+i*60,160+i*80,360,180,nullptr,nullptr,wc.hInstance,nullptr);
        if(!switchTargets[i])return false;
        CreateWindowW(L"STATIC",i?L"Test window B - switching target":L"Test window A - switching target",WS_CHILD|WS_VISIBLE,18,25,320,50,switchTargets[i],nullptr,wc.hInstance,nullptr);
        ShowWindow(switchTargets[i],SW_SHOWNOACTIVATE);UpdateWindow(switchTargets[i]);
    }
    return true;
}
static void openSwitcher(bool reverse=false) {
    SendMessageW(switchMessageWindow,WM_HOTKEY,reverse?2:1,MAKELPARAM(reverse?(MOD_ALT|MOD_SHIFT):MOD_ALT,VK_TAB));
}
static bool switchSelected(int target,bool observer) {
    bool ok=!IsWindowVisible(switchWindow)&&GetActiveWindow()==switchTargets[target]&&!IsIconic(switchTargets[target]);
    if(observer&&GetForegroundWindow()!=switchTargets[target]) {
        ++switchForegroundPending;
        puts("MANUAL CHECK PENDING: target is internally active; background test did not obtain foreground activation");
    }
    printf("Switcher selected test %c=%d (hidden=%d active=%d foreground=%d restored=%d); thumbnails registered=%u released=%u failures=%u\n",'A'+target,ok,!IsWindowVisible(switchWindow),GetActiveWindow()==switchTargets[target],GetForegroundWindow()==switchTargets[target],!IsIconic(switchTargets[target]),switchThumbnails,switchReleased,switchThumbnailFailures);
    return ok&&(!observer||(!switchThumbnailFailures&&switchThumbnails==switchReleased));
}
static bool switchSnapshot(const std::wstring& path) {
    // Test mode enumerates only our own two fixture windows, not user applications.
    if(!switchTestMode||!IsWindowVisible(switchWindow))return false;
    RECT r={};GetClientRect(switchWindow,&r);int width=r.right,height=r.bottom;
    if(width!=800||height<=0||height>2048)return false;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return false;}
    HGDIOBJ old=SelectObject(dc,bitmap);memset(pixels,0,width*height*4);
    BOOL rendered=PrintWindow(switchWindow,dc,2);GdiFlush();
    unsigned background=0,selection=0,text=0;auto data=static_cast<unsigned*>(pixels);
    for(int i=0;i<width*height;++i) {
        unsigned c=data[i]&0xffffff;
        if(c==0x182231)++background;if(c==0xFFA24A)++selection;
        // The original default is a thin font: caption strokes need not contain
        // any fully opaque pixels. Count light pixels only in the title strip.
        if(i/width>=10&&i/width<36&&(c>>16)>=180&&((c>>8)&255)>=180&&(c&255)>=180)++text;
    }
    FILE* output=nullptr;
    if(rendered&&!_wfopen_s(&output,path.c_str(),L"wb")) {
        BITMAPFILEHEADER header={};header.bfType=0x4D42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+width*height*4;
        fwrite(&header,sizeof(header),1,output);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,output);fwrite(pixels,width*height*4,1,output);fclose(output);
    }
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
    printf("Switcher frame rendered=%d background=%u selection=%u caption=%u\n",rendered,background,selection,text);
    return rendered&&background>1000&&selection>100&&text>10;
}
