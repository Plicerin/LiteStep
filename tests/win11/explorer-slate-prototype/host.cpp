#define SLATE_EXPLORER
#include "../notepad-slate-prototype/common.hpp"
#include "scope.hpp"
#ifdef SLATE_MANAGED
#include "../../../modules/SlateDecorations/theme.hpp"
#endif
#include <tlhelp32.h>
#include <exdisp.h>
#include <shlwapi.h>
#include <wrl.h>
#include <cstdio>
using Microsoft::WRL::ComPtr;
using Init=HRESULT(WINAPI*)(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,CLSID,LPCWSTR);
static bool exactFolder(HWND target,const std::wstring& folder){
 ComPtr<IShellWindows> windows;HRESULT create=CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows));if(FAILED(create)){printf("ShellWindows query failed: %08lx\n",create);return false;}
 long count=0;if(FAILED(windows->get_Count(&count)))return false;
 for(long i=0;i<count;++i){VARIANT index{};index.vt=VT_I4;index.lVal=i;ComPtr<IDispatch> item;ComPtr<IWebBrowser2> browser;
  if(FAILED(windows->Item(index,&item))||!item||FAILED(item.As(&browser)))continue;
  SHANDLE_PTR hwnd=0;if(FAILED(browser->get_HWND(&hwnd))||reinterpret_cast<HWND>(hwnd)!=target)continue;
  BSTR url=nullptr;if(FAILED(browser->get_LocationURL(&url))||!url)return false;
  wchar_t path[32768]{};DWORD size=_countof(path);HRESULT hr=PathCreateFromUrlW(url,path,&size,0);SysFreeString(url);
  return SUCCEEDED(hr)&&!_wcsicmp(path,folder.c_str());
 }return false;
}
int wmain(int argc,wchar_t**argv){
 setvbuf(stdout,nullptr,_IONBF,0);
 if(argc==4&&!wcscmp(argv[1],L"--check-folder")){
  if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 3;
  bool ok=exactFolder(reinterpret_cast<HWND>(_wcstoui64(argv[2],nullptr,10)),argv[3]);printf("Read-only exact folder check: %s\n",ok?"PASS":"REJECTED");CoUninitialize();return ok?0:4;
 }
 std::wstring sessionDirectory=besideExe(L"");
#ifdef SLATE_AUTOMATIC
 if(argc!=5||wcscmp(argv[1],L"--attach-window")||wcscmp(argv[3],L"--session"))return 1;
 sessionDirectory=argv[4];if(sessionDirectory.empty())return 1;if(sessionDirectory.back()!=L'\\')sessionDirectory+=L'\\';
#else
 if(argc!=3||wcscmp(argv[1],L"--attach-window"))return 1;
#endif
#ifdef SLATE_MANAGED
 try{DecorationTheme::load(sessionDirectory+L"decoration.ini");}catch(const std::exception& e){printf("Theme rejected before attachment: %s\n",e.what());return 14;}
#endif
 HWND target=reinterpret_cast<HWND>(_wcstoui64(argv[2],nullptr,10));SlateExplorer::Session session;
 if(!session.read(sessionDirectory,target)){puts("Rejected: Explorer session identity, controller or isolation changed.");return 2;}
 HRESULT initCom=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);if(FAILED(initCom))return 3;
#ifndef SLATE_AUTOMATIC
 if(!exactFolder(target,session.folder)){puts("Rejected: shell folder path does not match the disposable test folder.");CoUninitialize();return 4;}
#endif
 std::wstring framework;HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,session.pid);MODULEENTRY32W entry{sizeof(entry)};
 if(snapshot!=INVALID_HANDLE_VALUE){if(Module32FirstW(snapshot,&entry))do{if(!_wcsicmp(entry.szModule,L"Microsoft.Internal.FrameworkUdk.dll"))framework=entry.szExePath;}while(Module32NextW(snapshot,&entry));CloseHandle(snapshot);}
 if(framework.empty()){puts("No current WinUI diagnostics runtime in this Explorer process.");CoUninitialize();return 5;}
 HMODULE module=LoadLibraryExW(framework.c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);auto init=module?reinterpret_cast<Init>(GetProcAddress(module,"InitializeXamlDiagnosticsEx")):nullptr;
 if(!init){printf("Diagnostics runtime load failed: %lu\n",GetLastError());if(module)FreeLibrary(module);CoUninitialize();return 6;}
 auto dll=besideExe(TapFile),log=sessionDirectory+L"visual-tree.log";std::wstring data=std::to_wstring(reinterpret_cast<ULONG_PTR>(target))+L"|"+std::to_wstring(session.tid)+L"|"+log;
 HRESULT hr=E_FAIL;
 if(session.valid(true))for(int i=1;i<=256;++i){wchar_t endpoint[64];swprintf_s(endpoint,L"WinUIVisualDiagConnection%d",i);hr=init(endpoint,session.pid,L"",dll.c_str(),SlatePrototypeClsid,data.c_str());if(hr!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND)){printf("endpoint=%d hr=%08lx pid=%lu thread=%lu\n",i,hr,session.pid,session.tid);break;}}
 FreeLibrary(module);CoUninitialize();return FAILED(hr)?7:0;
}
