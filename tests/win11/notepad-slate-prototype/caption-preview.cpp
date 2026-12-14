// Target-only companion for the Notepad preview. Uses the tested raised SLATE
// renderer; native caption buttons continue to receive their original input.
#include "common.hpp"
#include "../../../modules/WindowDecorations/skin.hpp"
#include <fstream>
#include <cstdio>

int wmain(int argc,wchar_t** argv) {
    setvbuf(stdout,nullptr,_IONBF,0);
    const bool diagnose=argc==3&&!wcscmp(argv[1],L"--diagnose");
    if(argc!=3||(!diagnose&&wcscmp(argv[1],L"--attach-window")))return 1;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto target=reinterpret_cast<HWND>(_wcstoui64(argv[2],nullptr,10));
    DWORD pid=0;auto tid=GetWindowThreadProcessId(target,&pid);
    if(diagnose){
        RECT frame{},outer{};GetWindowRect(target,&outer);
        auto hr=DwmGetWindowAttribute(target,DWMWA_EXTENDED_FRAME_BOUNDS,&frame,sizeof(frame));
        TITLEBARINFOEX info{sizeof(info)};DWORD_PTR reply=0;SetLastError(0);
        auto got=SendMessageTimeoutW(target,WM_GETTITLEBARINFOEX,0,reinterpret_cast<LPARAM>(&info),SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&reply);
        printf("pid=%lu tid=%lu app=%d dpi=%u hr=%08lx titleInfo=%lld error=%lu\n",pid,tid,Decorations::tabbedCaptionApp(target),GetDpiForWindow(target),hr,static_cast<long long>(got),GetLastError());
        printf("frame=%ld,%ld..%ld,%ld outer=%ld,%ld..%ld,%ld\n",frame.left,frame.top,frame.right,frame.bottom,outer.left,outer.top,outer.right,outer.bottom);
        for(int i:{2,3,5}){auto r=info.rgrect[i];printf("button%d=%ld,%ld..%ld,%ld state=%lx\n",i,r.left,r.top,r.right,r.bottom,info.rgstate[i]);}
        Decorations::TabbedCaption caption;printf("geometryAccepted=%d\n",caption.assign(frame,info,GetDpiForWindow(target)));return 0;
    }
    wchar_t title[256]{};GetWindowTextW(target,title,256);
    bool scopedTap=false;
    for(HWND w=nullptr;(w=FindWindowExW(HWND_MESSAGE,w,L"LiteStep.Notepad.Slate.Prototype.13",nullptr))!=nullptr;){
        DWORD owner=0;
        if(GetWindowThreadProcessId(w,&owner)==tid&&owner==pid)scopedTap=true;
    }
    if(!tid||!Decorations::tabbedCaptionApp(target)||
       (!wcsstr(title,L"SLATE-Notepad-Prototype-B.txt")&&!scopedTap)){puts("Rejected: no verified preview title or scoped TAP.");return 4;}
    struct Scope{DWORD pid;HWND target;bool shared=false;} scope{pid,target};
    EnumWindows([](HWND w,LPARAM p)->BOOL{
        auto& s=*reinterpret_cast<Scope*>(p);DWORD owner=0;GetWindowThreadProcessId(w,&owner);
        wchar_t cls[100]{};GetClassNameW(w,cls,100);
        if(owner==s.pid&&w!=s.target&&!wcscmp(cls,L"Notepad"))s.shared=true;
        return TRUE;
    },reinterpret_cast<LPARAM>(&scope));
    if(scope.shared){puts("Rejected: another Notepad window shares the process.");return 11;}
    auto process=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!process)return 5;
    int result=0;
    try {
        Decorations::SkinEngine registrar(GetCurrentProcessId());
        std::unique_ptr<Decorations::SkinFrame> frame;
        Decorations::Palette palette;palette.skin=1;
        // Match the title-strip prototype's dark SLATE palette.
        palette.caption=RGB(52,73,94);palette.inactive=RGB(32,42,53);
        palette.border=RGB(80,105,128);
        bool running=true;
        ULONGLONG failureStart=0;
        puts("Scoped caption helper ready.");
        while(running&&WaitForSingleObject(process,0)==WAIT_TIMEOUT) {
            DWORD owner=0;
            if(GetWindowThreadProcessId(target,&owner)!=tid||owner!=pid)break;
            MSG message;while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
                if(message.message==WM_QUIT){running=false;break;}
                TranslateMessage(&message);DispatchMessageW(&message);
            }
            std::wifstream input(besideExe(L"command.txt"));std::wstring command;std::getline(input,command);
            if(command.rfind(L"stop",0)==0)break;
            DWORD cloaked=0;HIGHCONTRASTW hc{sizeof(hc)};
            bool visible=IsWindowVisible(target)&&!IsIconic(target)&&
                SUCCEEDED(DwmGetWindowAttribute(target,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&!cloaked;
            bool contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
            if(command.rfind(L"apply",0)!=0||!visible||contrast)frame.reset();
            else {
                bool firstFrame=!frame;
                if(!frame){frame=std::make_unique<Decorations::SkinFrame>();frame->target=target;frame->pid=pid;frame->tid=tid;frame->tabbed=true;}
                if(!frame->sync(palette)){
                    frame.reset();
                    if(!failureStart){failureStart=GetTickCount64();puts("Native caption geometry temporarily unavailable; waiting without drawing.");}
                    if(GetTickCount64()-failureStart>=5000){puts("Caption geometry unavailable for five seconds; stopped.");result=6;break;}
                }else{
                    if(failureStart)puts("Native geometry recovered.");
                    failureStart=0;
                    if(firstFrame)puts("Caption surfaces visible.");
                }
            }
            MsgWaitForMultipleObjects(1,&process,FALSE,50,QS_ALLINPUT);
        }
        frame.reset();
    }catch(...){puts("Caption helper initialization failed.");result=7;}
    printf("Caption helper exit=%d\n",result);
    CloseHandle(process);return result;
}
