// Manual controller for the isolated Notepad experiment. It never closes or
// types into Notepad. Starting, applying and session restoration are explicit
// button actions; the original recovery session is kept separate throughout.
#include "common.hpp"
#include <tlhelp32.h>
#include <shellapi.h>
#include <fstream>
#include <vector>
#include <memory>
#include <stdexcept>
#include "preview-status.hpp"

static HWND mainWindow=nullptr,statusText=nullptr;
static HFONT uiFont=nullptr;
static bool busy=false,applied=false;
static HWND preview=nullptr;
static DWORD previewPid=0,previewTid=0;
static constexpr UINT Done=WM_APP+1;
static constexpr int Start=101,Apply=102,Stop=103,Recover=104;
struct Result {int action;bool ok;std::wstring message;HWND target=nullptr;DWORD pid=0,tid=0;};

static std::wstring config(const wchar_t* name){wchar_t value[32768]{};GetPrivateProfileStringW(L"Preview",name,L"",value,_countof(value),besideExe(L"preview.ini").c_str());return value;}
static std::wstring quote(const std::wstring& s){
    std::wstring result=L"\"";size_t slashes=0;
    for(auto c:s){if(c==L'\\'){++slashes;continue;}if(c==L'\"')result.append(slashes*2+1,L'\\');else result.append(slashes,L'\\');slashes=0;result+=c;}
    result.append(slashes*2,L'\\');return result+L"\"";
}
static bool exists(const std::wstring& path){return !path.empty()&&GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES;}
static std::string read(const std::wstring& path){std::ifstream input(path,std::ios::binary);return {std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};}
static std::string command(const char* action){
    auto request=std::string(action)+" manual-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
    if(!SlatePreviewStatus::replace(besideExe(L"command.txt"),request))throw std::runtime_error("Cannot write preview control file.");return request;
}
static bool notepadRunning(){
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return true;
    PROCESSENTRY32W entry{sizeof(entry)};bool found=false;
    if(Process32FirstW(snapshot,&entry))do{if(!_wcsicmp(entry.szExeFile,L"Notepad.exe")){found=true;break;}}while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);return found;
}
static HANDLE launch(const std::wstring& exe,const std::vector<std::wstring>& args,bool hidden,const wchar_t* logName=nullptr){
    std::wstring cmd=quote(exe);for(auto& arg:args)cmd+=L" "+quote(arg);
    STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
    HANDLE logFile=INVALID_HANDLE_VALUE,input=INVALID_HANDLE_VALUE;
    if(logName){
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        logFile=CreateFileW(besideExe(logName).c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
        if(logFile==INVALID_HANDLE_VALUE||input==INVALID_HANDLE_VALUE){if(logFile!=INVALID_HANDLE_VALUE)CloseHandle(logFile);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);throw std::runtime_error("Cannot create the preview log.");}
        si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=input;si.hStdOutput=si.hStdError=logFile;
    }
    BOOL ok=CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,logName!=nullptr,hidden?CREATE_NO_WINDOW:0,nullptr,nullptr,&si,&pi);
    if(logFile!=INVALID_HANDLE_VALUE)CloseHandle(logFile);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);
    if(!ok)throw std::runtime_error("Could not start the preview component.");
    CloseHandle(pi.hThread);return pi.hProcess;
}
static DWORD waitExit(HANDLE process,DWORD timeout){
    DWORD code=WAIT_TIMEOUT;if(WaitForSingleObject(process,timeout)==WAIT_OBJECT_0)GetExitCodeProcess(process,&code);
    CloseHandle(process);return code;
}
static HWND findPreview(){
    struct Match{HWND window=nullptr;unsigned count=0;} match;
    EnumWindows([](HWND w,LPARAM p)->BOOL{
        wchar_t cls[80]{},title[512]{};GetClassNameW(w,cls,80);GetWindowTextW(w,title,512);
        if(!wcscmp(cls,L"Notepad")){auto& m=*reinterpret_cast<Match*>(p);++m.count;if(wcsstr(title,L"SLATE-Notepad-Prototype-B.txt"))m.window=w;}return TRUE;
    },reinterpret_cast<LPARAM>(&match));
    return match.count==1?match.window:nullptr;
}
static bool sameTarget(HWND window,DWORD pid,DWORD tid){DWORD current=0;return GetWindowThreadProcessId(window,&current)==tid&&current==pid;}
static void setStatus(const std::wstring& text){SetWindowTextW(statusText,text.c_str());}
static void buttons(){
    const bool blocked=exists(besideExe(L"preview-blocked.txt"));
    EnableWindow(GetDlgItem(mainWindow,Start),!blocked&&!busy&&!applied);
    EnableWindow(GetDlgItem(mainWindow,Apply),!blocked&&!busy&&!applied&&preview!=nullptr);
    EnableWindow(GetDlgItem(mainWindow,Stop),!busy&&applied);
    EnableWindow(GetDlgItem(mainWindow,Recover),!busy&&!applied);
}
struct Work {int action;HWND target;DWORD pid,tid;};
static DWORD WINAPI work(void* context){
    std::unique_ptr<Work> job(static_cast<Work*>(context));
    auto result=std::make_unique<Result>();result->action=job->action;result->ok=false;
    try {
        const auto snapshot=config(L"SessionSnapshot");
        if(job->action==Start){
            if(notepadRunning())result->message=L"Close all Notepad windows first, then choose Start preview again. No window has been closed for you.";
            else if(read(snapshot+L"\\session-status.txt").find("isolated;")==std::string::npos)result->message=L"The original session is no longer isolated. Preview will not attach to your working session.";
            else {
                command("restore");
                {std::ofstream fresh(besideExe(L"visual-tree.log"),std::ios::trunc);if(!fresh)throw std::runtime_error("Cannot prepare a fresh preview log.");}
                auto exe=config(L"NotepadPath"),document=config(L"TestFile");
                if(!exists(exe)||!exists(document))throw std::runtime_error("Notepad or its disposable test file is missing.");
                auto process=launch(exe,{document},false);CloseHandle(process);
                for(int i=0;i<100&&!result->target;++i){Sleep(150);result->target=findPreview();}
                if(!result->target)result->message=L"Select the SLATE test tab and leave only one Notepad window open, then try again. Nothing was attached.";
                else {result->tid=GetWindowThreadProcessId(result->target,&result->pid);result->ok=true;result->message=L"Check Notepad: only the SLATE test file and empty test tabs should be open. Then select the SLATE test tab and click Apply skin.";}
            }
        }else if(job->action==Apply){
            if(IsZoomed(job->target)||IsIconic(job->target))throw std::runtime_error("Restore the test Notepad to a normal window before applying this preview.");
            if(!sameTarget(job->target,job->pid,job->tid))throw std::runtime_error("The test window changed. Close Notepad and start a fresh preview.");
            wchar_t title[512]{};GetWindowTextW(job->target,title,512);
            if(!wcsstr(title,L"SLATE-Notepad-Prototype-B.txt"))throw std::runtime_error("Select the SLATE test file tab in Notepad, then click Apply skin.");
            command("restore");
            auto handle=std::to_wstring(reinterpret_cast<ULONG_PTR>(job->target));
            auto code=waitExit(launch(besideExe(L"SlateNotepadPrototype.exe"),{L"--attach-window",handle},true,L"manual-attach.log"),30000);
            if(code!=0)throw std::runtime_error("The skin could not attach. Close Notepad before retrying. Details are in manual-attach.log.");
            auto request=command("apply");
            auto ready=SlatePreviewStatus::wait(besideExe(L"preview-status.txt"),request,"applied",60000,[&]{return sameTarget(job->target,job->pid,job->tid);});
            if(ready==SlatePreviewStatus::Result::Failed)throw std::runtime_error("The adapter rejected the skin and restored Notepad. See visual-tree.log; close the test Notepad before retrying.");
            if(ready==SlatePreviewStatus::Result::TargetGone)throw std::runtime_error("The test window closed during application. Close the preview before retrying.");
            if(ready!=SlatePreviewStatus::Result::Ready)throw std::runtime_error("Notepad did not acknowledge this apply request within 60 seconds. Cleanup was requested; close the test Notepad before retrying.");
            result->ok=true;result->message=L"Skin is applied and remains active. Please check the blue-grey tabs and raised steel, blue and brass buttons. If unchanged, leave both windows open and report it. Stop skin removes it.";
        }else if(job->action==Stop){
            auto request=command("stop");
            bool stopped=SlatePreviewStatus::wait(besideExe(L"preview-status.txt"),request,"stopped",60000,[]{return true;})==SlatePreviewStatus::Result::Ready;
            result->ok=stopped;
            result->message=stopped?L"Skin stopped. Close the test Notepad, then choose Restore my session. A new preview also requires closing Notepad first.":L"Stop requested, but detachment was not confirmed. Close the test Notepad before continuing.";
        }else if(job->action==Recover){
            if(notepadRunning())result->message=L"Close all Notepad windows first. Recovery files will not be moved while Notepad is running.";
            else if(read(snapshot+L"\\session-status.txt").find("restored;")!=std::string::npos){result->ok=true;result->message=L"Your original Notepad session is already restored. Open Notepad normally.";}
            else {
                wchar_t system[MAX_PATH]{};GetSystemDirectoryW(system,MAX_PATH);
                std::wstring powershell=std::wstring(system)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
                auto code=waitExit(launch(powershell,{L"-NoProfile",L"-NonInteractive",L"-ExecutionPolicy",L"Bypass",L"-File",besideExe(L"preserve-session.ps1"),L"-Mode",L"Restore",L"-Snapshot",snapshot},true,L"manual-session-restore.log"),30000);
                if(code!=0||read(snapshot+L"\\session-status.txt").find("restored;")==std::string::npos)throw std::runtime_error("Session restoration was not confirmed. Your preservation copy is retained. See manual-session-restore.log.");
                result->ok=true;result->message=L"Your original session is restored and its recovery files verified. Open Notepad normally. The disposable test session was archived separately.";
            }
        }
    }catch(std::exception const& e){
        if(job->action==Apply){try{command("stop");}catch(...){}}
        std::string text=e.what();result->message.assign(text.begin(),text.end());
    }
    if(PostMessageW(mainWindow,Done,0,reinterpret_cast<LPARAM>(result.get())))result.release();
    return 0;
}
static void begin(int action){
    if(busy)return;
    if((action==Start||action==Apply)&&exists(besideExe(L"preview-blocked.txt"))){setStatus(L"This preview is withdrawn after a rendering failure and Notepad crash. Session restoration remains available.");return;}
    if(action==Apply&&MessageBoxW(mainWindow,L"Continue only if Notepad contains the disposable SLATE file and empty test tabs. Do not include working documents.",L"Confirm test tabs",MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK)return;
    busy=true;buttons();setStatus(L"Working. No mouse or keyboard automation is used.");
    auto context=new Work{action,preview,previewPid,previewTid};
    HANDLE thread=CreateThread(nullptr,0,work,context,0,nullptr);
    if(thread)CloseHandle(thread);else{delete context;busy=false;buttons();setStatus(L"Could not start the preview operation.");}
}
static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
    if(m==WM_COMMAND){int id=LOWORD(a);if(id>=Start&&id<=Recover)begin(id);return 0;}
    if(m==Done){
        std::unique_ptr<Result> r(reinterpret_cast<Result*>(b));busy=false;
        if(r->action==Start&&r->ok){preview=r->target;previewPid=r->pid;previewTid=r->tid;}
        if(r->action==Apply)applied=r->ok;
        if(r->action==Stop||r->action==Recover){applied=false;preview=nullptr;}
        setStatus(r->message);buttons();return 0;
    }
    if(m==WM_TIMER&&!busy&&applied&&!sameTarget(preview,previewPid,previewTid)){
        applied=false;preview=nullptr;
        setStatus(L"The test window closed. Choose Restore my session when all Notepad processes have exited.");buttons();return 0;
    }
    if(m==WM_CLOSE){
        if(busy){setStatus(L"Please wait for the current operation to finish.");return 0;}
        if(applied){try{command("stop");}catch(...){} }
        DestroyWindow(w);return 0;
    }
    if(m==WM_DESTROY){if(uiFont)DeleteObject(uiFont);PostQuitMessage(0);return 0;}
    return DefWindowProcW(w,m,a,b);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int show){
    if(!wcscmp(args,L"--check-package")){
        return exists(besideExe(L"SlateNotepadPrototype.exe"))&&exists(besideExe(L"SlateNotepadTap.dll"))&&exists(besideExe(L"preserve-session.ps1"))&&exists(config(L"NotepadPath"))&&exists(config(L"TestFile"))&&exists(config(L"SessionSnapshot")+L"\\manifest.json")?0:2;
    }
    HANDLE single=CreateMutexW(nullptr,TRUE,L"Local\\LiteStep.Notepad.ManualPreview.Controller");
    if(!single||GetLastError()==ERROR_ALREADY_EXISTS){
        MessageBoxW(nullptr,L"Close the other Notepad skin preview controller, then open this preview again.",L"Notepad adapter preview",MB_OK|MB_ICONINFORMATION);
        if(single)CloseHandle(single);return 0;
    }
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);wc.lpszClassName=L"LiteStep.ManualNotepadPreview";
    if(!RegisterClassW(&wc))return 3;
    mainWindow=CreateWindowW(wc.lpszClassName,L"SLATE - Notepad adapter preview 9",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,600,400,nullptr,nullptr,instance,nullptr);
    if(!mainWindow)return 4;
    uiFont=CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto child=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int x,int y,int width,int height,int id){auto c=CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|style,x,y,width,height,mainWindow,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(uiFont),TRUE);return c;};
    child(L"STATIC",L"Integrated title bar and raised SLATE caption buttons",0,20,18,550,28,0);
    child(L"STATIC",L"Close Notepad first. Start opens the disposable test file.\r\nCheck its tabs, then choose Apply skin.",0,20,55,550,48,0);
    child(L"BUTTON",L"1. Start preview",WS_TABSTOP,20,118,260,38,Start);
    child(L"BUTTON",L"2. Apply skin",WS_TABSTOP,300,118,260,38,Apply);
    child(L"BUTTON",L"Stop skin",WS_TABSTOP,20,168,260,38,Stop);
    child(L"BUTTON",L"Restore my session",WS_TABSTOP,300,168,260,38,Recover);
    statusText=child(L"STATIC",L"Your original Notepad session is preserved separately. After testing, stop the skin, close Notepad, and choose Restore my session.",0,20,232,540,100,0);
    if(exists(besideExe(L"preview-blocked.txt")))setStatus(L"This preview is withdrawn after a rendering failure and Notepad crash. Do not retry it. Close Notepad before using Restore my session.");
    buttons();SetTimer(mainWindow,1,500,nullptr);ShowWindow(mainWindow,show);UpdateWindow(mainWindow);
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(mainWindow,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    CloseHandle(single);return 0;
}
