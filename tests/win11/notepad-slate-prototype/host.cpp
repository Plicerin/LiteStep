#include "common.hpp"
#include <tlhelp32.h>
#include <cstdio>
#include <fstream>
#ifdef SLATE_MANAGED
#include "../../../modules/SlateDecorations/controller-lease.hpp"
#include "../../../modules/SlateDecorations/theme.hpp"
#endif
using Init=HRESULT(WINAPI*)(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,CLSID,LPCWSTR);
int wmain(int argc,wchar_t**argv){
#ifdef SLATE_FIXTURE
 FILE* report=nullptr;_wfreopen_s(&report,besideExe(L"fixture-attach.log").c_str(),L"w",stdout);setvbuf(stdout,nullptr,_IONBF,0);
#endif

#ifndef SLATE_FIXTURE
 if(GetFileAttributesW(besideExe(L"preview-blocked.txt").c_str())!=INVALID_FILE_ATTRIBUTES){puts("This preview was withdrawn after a real Notepad rendering failure and crash. Do not retry it.");return 12;}
#endif
 std::wstring sessionDirectory=besideExe(L"");
#ifdef SLATE_AUTOMATIC
 if(argc!=5||wcscmp(argv[1],L"--attach-window")||wcscmp(argv[3],L"--session"))return 1;
 sessionDirectory=argv[4];if(sessionDirectory.empty())return 1;if(sessionDirectory.back()!=L'\\')sessionDirectory+=L'\\';
#else
 if(argc!=3||wcscmp(argv[1],L"--attach-window"))return 1;
#endif
 HWND target=reinterpret_cast<HWND>(_wcstoui64(argv[2],nullptr,10));DWORD pid=0;DWORD tid=GetWindowThreadProcessId(target,&pid);
#ifdef SLATE_MANAGED
 try{DecorationTheme::load(sessionDirectory+L"decoration.ini");}catch(const std::exception& e){printf("Theme rejected before attachment: %s\n",e.what());return 14;}
#ifndef SLATE_EXPLORER
 SlateManaged::Lease lease;if(!lease.read(sessionDirectory,target)){puts("Rejected: decoration controller or target identity changed.");return 13;}
#endif
#endif
 wchar_t title[256]={},cls[100]={};GetWindowTextW(target,title,256);GetClassNameW(target,cls,100);
 if(!tid||wcscmp(cls,TargetClass))return 4;
#ifndef SLATE_AUTOMATIC
 if(!wcsstr(title,L"SLATE-Notepad-Prototype-B.txt")){puts("Refusing: select the disposable B document window.");return 4;}
#endif
 // A UI-thread boundary does not contain a process crash. Do not attach to
 // the user's shared Notepad process, even if the chosen window is disposable.
 struct Scope{DWORD pid;HWND target;bool shared=false;} scope{pid,target};
 EnumWindows([](HWND w,LPARAM context)->BOOL{auto& s=*reinterpret_cast<Scope*>(context);DWORD owner=0;GetWindowThreadProcessId(w,&owner);wchar_t c[100]={};GetClassNameW(w,c,100);if(owner==s.pid&&w!=s.target&&!wcscmp(c,TargetClass))s.shared=true;return TRUE;},reinterpret_cast<LPARAM>(&scope));
 if(scope.shared){puts("Refusing: other Notepad windows share this process. Use an isolated disposable test session.");return 11;}
 HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);if(!process)return 5;
 wchar_t path[32768];DWORD length=_countof(path);BOOL got=QueryFullProcessImageNameW(process,0,path,&length);bool valid=WaitForSingleObject(process,0)==WAIT_TIMEOUT&&got&&wcsrchr(path,L'\\')&&_wcsicmp(wcsrchr(path,L'\\')+1,TargetExe)==0;CloseHandle(process);if(!valid)return 6;
 HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);MODULEENTRY32W entry={sizeof(entry)};std::wstring framework;
 if(snap!=INVALID_HANDLE_VALUE){if(Module32FirstW(snap,&entry))do{if(!_wcsicmp(entry.szModule,L"Microsoft.Internal.FrameworkUdk.dll"))framework=entry.szExePath;}while(Module32NextW(snap,&entry));CloseHandle(snap);}
 if(framework.empty()){puts("Notepad WinUI framework not ready");return 7;}
 HMODULE module=LoadLibraryExW(framework.c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);if(!module){printf("framework load error=%lu\n",GetLastError());return 8;}
 auto init=reinterpret_cast<Init>(GetProcAddress(module,"InitializeXamlDiagnosticsEx"));if(!init)return 9;
 CoInitializeEx(nullptr,COINIT_MULTITHREADED);HRESULT hr=E_FAIL;auto dll=besideExe(TapFile),log=sessionDirectory+L"visual-tree.log";
 std::wstring data=std::to_wstring(reinterpret_cast<ULONG_PTR>(target))+L"|"+std::to_wstring(tid)+L"|"+log;
 // WinUI uses process-wide diagnostics, but callbacks are scoped to this
 // independently verified test-window UI thread. No other window is styled.
 for(int i=1;i<=256;++i){wchar_t endpoint[64];swprintf_s(endpoint,L"WinUIVisualDiagConnection%d",i);hr=init(endpoint,pid,L"",dll.c_str(),SlatePrototypeClsid,data.c_str());if(hr!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND)){printf("endpoint=%d hr=%08lx pid=%lu thread=%lu\n",i,hr,pid,tid);break;}}
 CoUninitialize();FreeLibrary(module);return FAILED(hr)?10:0;
}
