#include "protocol.hpp"
#include <windowsx.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <cstdio>
#include <stdexcept>
#include <io.h>
using namespace StandardDecoration;
constexpr UINT snapshotMessage=WM_APP+110;
constexpr UINT resourcesMessage=WM_APP+111;
static HWND editor=nullptr,controllerWindow=nullptr,statusLabel=nullptr,target=nullptr;
static HANDLE fixtureProcess=nullptr;static bool hiddenFixture=false;
static void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
static bool saveFrame(HWND w,int number){
    RECT r{};GetWindowRect(w,&r);int width=r.right-r.left,height=r.bottom-r.top;
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);if(!dc||!bitmap){if(dc)DeleteDC(dc);return false;}
    auto old=SelectObject(dc,bitmap);RECT whole{0,0,width,height};FillRect(dc,&whole,(HBRUSH)GetStockObject(BLACK_BRUSH));SendMessageW(w,WM_PRINT,(WPARAM)dc,PRF_NONCLIENT|PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput input;bool ok=false;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok){
        {Gdiplus::Bitmap image(bitmap,nullptr);CLSID encoder{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        ok=image.Save((directory()/(L"frame-"+std::to_wstring(number)+L".png")).c_str(),&encoder,nullptr)==Gdiplus::Ok;}
        Gdiplus::GdiplusShutdown(token);
    }
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);return ok;
}
static LRESULT CALLBACK fixtureProc(HWND w,UINT m,WPARAM a,LPARAM b){
    switch(m){
    case WM_CREATE:{
        DWMNCRENDERINGPOLICY policy=DWMNCRP_USEWINDOWSTYLE;DwmSetWindowAttribute(w,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
        editor=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"Disposable standard-window preview.\r\n\r\nTry the title-bar buttons, hover states, native menu, moving and resizing.\r\n\r\nType here to check that applying/restoring a design preserves client content.\r\nNo documents are opened or saved.",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL,0,0,1,1,w,(HMENU)101,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(editor,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0);return editor?0:-1;}
    case WM_SIZE:{RECT r{};GetClientRect(w,&r);SetWindowPos(editor,nullptr,12,12,(std::max)(1L,r.right-24),(std::max)(1L,r.bottom-24),SWP_NOZORDER|SWP_NOACTIVATE);return 0;}
    case WM_GETMINMAXINFO:((MINMAXINFO*)b)->ptMinTrackSize={460,220};return 0;
    case WM_COMMAND:
        if(LOWORD(a)==201){SetWindowTextW(editor,L"The native File menu works. This is still disposable text.");return 0;}
        if(LOWORD(a)==202){PostMessageW(w,WM_CLOSE,0,0);return 0;}
        if(LOWORD(a)==203){BOOL disabled=(GetWindowLongPtrW(w,GWL_STYLE)&WS_MAXIMIZEBOX)==0;auto style=GetWindowLongPtrW(w,GWL_STYLE);SetWindowLongPtrW(w,GWL_STYLE,disabled?style|WS_MAXIMIZEBOX:style&~WS_MAXIMIZEBOX);CheckMenuItem(GetMenu(w),203,MF_BYCOMMAND|(disabled?MF_UNCHECKED:MF_CHECKED));SetWindowPos(w,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);return 0;}break;
    case WM_DPICHANGED:{auto r=(RECT*)b;SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);return 0;}
    case snapshotMessage:return saveFrame(w,(int)a)?1:0;
    case resourcesMessage:{
        // Flush the queued native restoration paint, then sample on the owning
        // UI thread. An external poll can observe a temporary DC mid-paint.
        RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN|RDW_UPDATENOW);
        DWORD handles=0;GetProcessHandleCount(GetCurrentProcess(),&handles);
        return (LRESULT)((ULONGLONG(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS))<<40)|(ULONGLONG(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS))<<20)|handles);
    }
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }return DefWindowProcW(w,m,a,b);
}
static int fixture(HANDLE ready,bool hidden){
    hiddenFixture=hidden;WNDCLASSW wc{};wc.lpfnWndProc=fixtureProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=fixtureClass;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassW(&wc);
    HMENU menu=CreateMenu(),file=CreatePopupMenu(),view=CreatePopupMenu();AppendMenuW(file,MF_STRING,201,L"New sample text");AppendMenuW(file,MF_STRING,202,L"Close test window");AppendMenuW(view,MF_STRING,203,L"Disable maximize");AppendMenuW(menu,MF_POPUP,(UINT_PTR)file,L"File");AppendMenuW(menu,MF_POPUP,(UINT_PTR)view,L"View");
    auto w=CreateWindowExW(0,fixtureClass,L"Standard Win32 window — disposable decoration test",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,180,220,920,550,nullptr,menu,wc.hInstance,nullptr);if(!w)return 2;
    if(!hidden)ShowWindow(w,SW_SHOWNORMAL);SetEvent(ready);CloseHandle(ready);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return 0;
}
static HWND findFixture(DWORD pid){struct Find{DWORD pid;HWND result;} f{pid,nullptr};EnumWindows([](HWND w,LPARAM p)->BOOL{auto& f=*(Find*)p;DWORD pid=0;GetWindowThreadProcessId(w,&pid);if(pid!=f.pid)return TRUE;wchar_t cls[100]{};GetClassNameW(w,cls,100);if(!wcscmp(cls,fixtureClass)){f.result=w;return FALSE;}return TRUE;},(LPARAM)&f);return f.result;}
static bool launchFixture(bool hidden=false){
    if(fixtureProcess&&WaitForSingleObject(fixtureProcess,0)==WAIT_TIMEOUT){target=findFixture(GetProcessId(fixtureProcess));return target!=nullptr;}
    if(fixtureProcess){CloseHandle(fixtureProcess);fixtureProcess=nullptr;}
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE ready=CreateEventW(&sa,TRUE,FALSE,nullptr);if(!ready)return false;
    auto path=directory()/L"StandardFramePreview.exe";std::wstring command=L"\""+path.wstring()+L"\" --fixture "+std::to_wstring((ULONG_PTR)ready)+(hidden?L" hidden":L" visible");
    wchar_t desktop[256]{};DWORD needed=0;
    if(!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,desktop,sizeof(desktop),&needed)){CloseHandle(ready);return false;}
    STARTUPINFOW si{sizeof(si)};si.lpDesktop=desktop;PROCESS_INFORMATION p{};
    bool ok=CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,directory().c_str(),&si,&p)!=FALSE;
    if(ok){CloseHandle(p.hThread);fixtureProcess=p.hProcess;ok=WaitForSingleObject(ready,5000)==WAIT_OBJECT_0;target=findFixture(p.dwProcessId);ok=ok&&target;}
    CloseHandle(ready);return ok;
}
static void status(const wchar_t* text){if(statusLabel)SetWindowTextW(statusLabel,text);}
static void apply(const wchar_t* theme){
    if(!target||!IsWindow(target)){status(L"Open the disposable test window first.");return;}
    auto result=request(target,Restore,{});if(result!=Restored){status(L"Restoration is pending. Leave the test window open and try Restore again.");return;}
    result=request(target,Apply,directory()/L"Themes"/theme/L"decoration.ini");
    status(result==Applied?L"Applied. Test the frame and native menu; use Restore to return to Windows.":result==CleanupPending?L"Attachment is pending. Use Restore before trying another design.":L"The adapter declined this frame or could not attach. Its native appearance is retained.");
}
static LRESULT CALLBACK controllerProc(HWND w,UINT m,WPARAM a,LPARAM b){
    if(m==WM_CREATE){
        const wchar_t* labels[]={L"Open test window",L"Apply SLATE",L"Apply EMBER",L"Restore Windows frame"};
        for(int i=0;i<4;++i){auto button=CreateWindowW(L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP,20+i*165,60,155,34,w,(HMENU)(INT_PTR)(301+i),GetModuleHandleW(nullptr),nullptr);SendMessageW(button,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0);}
        auto title=CreateWindowW(L"STATIC",L"Standard window adapter — isolated manual preview",WS_CHILD|WS_VISIBLE,20,18,660,28,w,nullptr,GetModuleHandleW(nullptr),nullptr);SendMessageW(title,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0);
        statusLabel=CreateWindowW(L"STATIC",L"Only the disposable test application is eligible. LiteStep and your other windows are unchanged.",WS_CHILD|WS_VISIBLE,20,112,655,65,w,nullptr,GetModuleHandleW(nullptr),nullptr);SendMessageW(statusLabel,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),0);return 0;
    }
    if(m==WM_COMMAND){switch(LOWORD(a)){
        case 301:status(launchFixture()?L"Test window opened with its native Windows frame. Choose a design.":L"Could not open the disposable test window.");return 0;
        case 302:apply(L"SLATE");return 0;case 303:apply(L"EMBER");return 0;
        case 304:status(target&&request(target,Restore,{})==Restored?L"Native Windows frame restored. Test content is unchanged.":L"No active test window, or cleanup is still pending.");return 0;
    }}
    if(m==WM_CLOSE){if(target&&IsWindow(target)&&request(target,Restore,{})!=Restored){status(L"Cleanup is pending. Release any held caption button, then try Restore again.");return 0;}DestroyWindow(w);return 0;}
    if(m==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);
}
static RECT clientScreen(HWND w){RECT r{};GetClientRect(w,&r);MapWindowPoints(w,nullptr,(POINT*)&r,2);return r;}
static int tests(){
    FILE* log=nullptr;_wfopen_s(&log,(directory()/L"test.log").c_str(),L"w");
    if(log)SetHandleInformation((HANDLE)_get_osfhandle(_fileno(log)),HANDLE_FLAG_INHERIT,0);
    auto pass=[&](const char* text){if(log){fprintf(log,"PASS: %s\n",text);fflush(log);}};
    std::wstring name=L"LiteStepStandardFrameTest-"+std::to_wstring(GetCurrentProcessId());HDESK desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    try{
        check(desktop&&SetThreadDesktop(desktop),"private desktop");check(launchFixture(true),"launch fixture");
        auto before=clientScreen(target);auto style=GetWindowLongPtrW(target,GWL_STYLE),ex=GetWindowLongPtrW(target,GWL_EXSTYLE);auto menu=GetMenu(target);auto edit=FindWindowExW(target,nullptr,L"EDIT",nullptr);
        check(edit!=nullptr,"native edit exists");SendMessageW(edit,WM_SETTEXT,0,(LPARAM)L"Preserve this disposable text.");
        auto slate=directory()/L"Themes/SLATE/decoration.ini",ember=directory()/L"Themes/EMBER/decoration.ini";
        check(request(target,Apply,slate)==Applied,"cross-process SLATE apply");check(request(target,Inspect,{})==Applied,"subclass acknowledged");
        auto after=clientScreen(target);check(EqualRect(&before,&after)&&GetWindowLongPtrW(target,GWL_STYLE)==style&&GetWindowLongPtrW(target,GWL_EXSTYLE)==ex&&GetMenu(target)==menu,"client bounds/style/menu preserved");
        check(SendMessageW(target,snapshotMessage,1,0)==1,"SLATE render");
        check(request(target,Restore,{})==Restored&&request(target,Inspect,{})==Native,"restore acknowledged");
        check(request(target,Apply,ember)==Applied&&SendMessageW(target,snapshotMessage,2,0)==1,"EMBER shared adapter render");
        check(request(target,Restore,{})==Restored,"EMBER restore");pass("thread-scoped cross-process attachment, two designs, unchanged client bounds/styles/menu, restoration");
        // Exercise ordinary size notifications, never SC_MOVE/SC_SIZE, pointer
        // input, focus changes, or the interactive Windows move/resize loop.
        check(request(target,Apply,slate)==Applied,"resize apply");RECT bounds{};GetWindowRect(target,&bounds);
        for(int i=0;i<10;++i)check(SetWindowPos(target,nullptr,bounds.left,bounds.top,650+i*15,400+i*7,SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE,"programmatic layout");
        check(request(target,Inspect,{})==Applied,"adapter survives layout");check(request(target,Restore,{})==Restored,"post-layout cleanup");
        wchar_t text[100]{};SendMessageW(edit,WM_GETTEXT,100,(LPARAM)text);check(!wcscmp(text,L"Preserve this disposable text."),"edit content preserved");pass("size notifications preserve adapter and content; no interactive resize or input simulation");
        ULONGLONG baseline=0;
        for(int i=0;i<60;++i){check(request(target,Apply,i%2?slate:ember)==Applied,"repeat apply");check(request(target,Restore,{})==Restored,"repeat cleanup");if(i==9)baseline=(ULONGLONG)SendMessageW(target,resourcesMessage,0,0);}
        ULONGLONG final=(ULONGLONG)SendMessageW(target,resourcesMessage,0,0);
        if(log){fprintf(log,"Resources GDI %llu -> %llu; USER %llu -> %llu; handles %llu -> %llu\n",baseline>>40,final>>40,(baseline>>20)&0xfffff,(final>>20)&0xfffff,baseline&0xfffff,final&0xfffff);fflush(log);}
        check(baseline!=0&&baseline==final,"resource counts stable");pass("60 attach/restore cycles; stable target GDI, USER and handle counts");
        check(request(target,Apply,directory()/L"missing.ini")==Failed&&request(target,Inspect,{})==Native,"invalid theme rejected");
        check(request(edit,Apply,slate)==Rejected,"child/custom profile rejected");pass("invalid theme and unsupported window rejected without styling");
        for(DWORD failure:{1u,2u}){
            auto nativeClient=clientScreen(target);
            check(request(target,Apply,slate,nullptr,failure)==Rejected,"injected partial attachment failure");
            auto restoredClient=clientScreen(target);check(request(target,Inspect,{})==Native&&EqualRect(&nativeClient,&restoredClient),"partial attach rolled back");
            check(request(target,Apply,slate)==Applied&&request(target,Restore,{})==Restored,"attach succeeds after rollback");
        }pass("failure before subclass and after DWM policy change rolls back and allows reattachment");
        // Controller loss is tested with a disposable lease process only.
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE endLease=CreateEventW(&sa,TRUE,FALSE,nullptr);check(endLease!=nullptr,"lease event");
        auto path=directory()/L"StandardFramePreview.exe";auto cmd=L"\""+path.wstring()+L"\" --lease "+std::to_wstring((ULONG_PTR)endLease);STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION p{};
        check(CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&p)!=FALSE,"lease process");CloseHandle(p.hThread);
        check(request(target,Apply,slate,p.hProcess)==Applied,"leased apply");SetEvent(endLease);check(WaitForSingleObject(p.hProcess,5000)==WAIT_OBJECT_0,"lease exit");CloseHandle(p.hProcess);CloseHandle(endLease);
        bool native=false;for(int i=0;i<30&&!native;++i){Sleep(100);native=request(target,Inspect,{})==Native;}check(native,"UI timer restores after owner exit");pass("controller process exit restores frame without closing application");
        check(request(target,Apply,slate)==Applied,"destroy attached window");PostMessageW(target,WM_CLOSE,0,0);check(WaitForSingleObject(fixtureProcess,5000)==WAIT_OBJECT_0,"attached app exits cleanly");CloseHandle(fixtureProcess);fixtureProcess=nullptr;pass("window destruction cleans up without controller intervention");
        if(log)fclose(log);return 0;
    }catch(const std::exception& error){if(log){fprintf(log,"FAIL: %s (Windows error %lu)\n",error.what(),GetLastError());fclose(log);}if(target)PostMessageW(target,WM_CLOSE,0,0);if(fixtureProcess){if(WaitForSingleObject(fixtureProcess,5000)!=WAIT_OBJECT_0){TerminateProcess(fixtureProcess,99);WaitForSingleObject(fixtureProcess,3000);}CloseHandle(fixtureProcess);}return 1;}
}
int wmain(int argc,wchar_t** argv){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(argc==4&&!wcscmp(argv[1],L"--fixture"))return fixture((HANDLE)_wcstoui64(argv[2],nullptr,10),!wcscmp(argv[3],L"hidden"));
    if(argc==3&&!wcscmp(argv[1],L"--lease")){auto h=(HANDLE)_wcstoui64(argv[2],nullptr,10);WaitForSingleObject(h,20000);CloseHandle(h);return 0;}
    if(argc==2&&!wcscmp(argv[1],L"--self-test"))return tests();
    WNDCLASSW wc{};wc.lpfnWndProc=controllerProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepStandardFrameController.1";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassW(&wc);
    controllerWindow=CreateWindowW(wc.lpszClassName,L"LiteStep — standard window decoration preview",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,100,100,710,230,nullptr,nullptr,wc.hInstance,nullptr);if(!controllerWindow)return 2;
    ShowWindow(controllerWindow,SW_SHOWNORMAL);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(controllerWindow,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    if(fixtureProcess)CloseHandle(fixtureProcess);return 0;
}
