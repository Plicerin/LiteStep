#pragma once
#include <windows.h>
#include <string>
#include <cwchar>
namespace SlateExplorer {
inline unsigned long long created(HANDLE p){FILETIME c{},e{},k{},u{};return GetProcessTimes(p,&c,&e,&k,&u)?(static_cast<unsigned long long>(c.dwHighDateTime)<<32)|c.dwLowDateTime:0;}
inline std::wstring setting(const std::wstring& ini,const wchar_t* key){wchar_t value[32768]{};GetPrivateProfileStringW(L"Target",key,L"",value,_countof(value),ini.c_str());return value;}
inline bool countsFolder(HWND window,HWND target){
#ifdef SLATE_AUTOMATIC
 // Diagnostics are scoped by UI thread. A hidden frame on another thread is
 // inert here, but a second frame on the target thread must still reject.
 return window==target||GetWindowThreadProcessId(window,nullptr)==GetWindowThreadProcessId(target,nullptr);
#else
 return true;
#endif
}
inline bool shellSurface(const wchar_t* cls,bool actual,bool visible,bool view,LONG width,LONG height,UINT dpi){
 if(actual||view||!wcscmp(cls,L"Progman")||!wcscmp(cls,L"Shell_TrayWnd")||!wcscmp(cls,L"Shell_SecondaryTrayWnd"))return true;
 return !wcscmp(cls,L"WorkerW")&&(visible||!dpi||width<0||height<0||static_cast<long long>(width)*96>256LL*dpi||static_cast<long long>(height)*96>128LL*dpi);
}
struct Session {
 HWND target=nullptr;DWORD pid=0,tid=0;unsigned long long birth=0;std::wstring folder;HANDLE controller=nullptr;
 ~Session(){if(controller)CloseHandle(controller);}
 bool read(const std::wstring& directory,HWND expected){
  const auto ini=directory+L"target.ini";
  target=reinterpret_cast<HWND>(_wcstoui64(setting(ini,L"Window").c_str(),nullptr,10));
  pid=wcstoul(setting(ini,L"Pid").c_str(),nullptr,10);tid=wcstoul(setting(ini,L"Thread").c_str(),nullptr,10);
  birth=_wcstoui64(setting(ini,L"Created").c_str(),nullptr,10);folder=setting(ini,L"Folder");
  if(target!=expected||!pid||!tid||!birth)return false;
#ifdef SLATE_AUTOMATIC
  if(setting(ini,L"Automatic")!=L"1")return false;
#else
  if(folder.empty())return false;
  wchar_t full[32768]{};if(!GetFullPathNameW(folder.c_str(),_countof(full),full,nullptr))return false;
  std::wstring prefix=directory+L"TestFolders\\SLATE-Explorer-Preview-";
  if(_wcsnicmp(full,prefix.c_str(),prefix.size())||std::wstring(full).find(L'\\',prefix.size())!=std::wstring::npos)return false;
  folder=full;auto attr=GetFileAttributesW(full);if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
#endif
  DWORD controllerId=wcstoul(setting(ini,L"ControllerPid").c_str(),nullptr,10);
  auto controllerBirth=_wcstoui64(setting(ini,L"ControllerCreated").c_str(),nullptr,10);
  if(controller)CloseHandle(controller);controller=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,controllerId);
  return controller&&controllerBirth&&created(controller)==controllerBirth&&valid(true);
 }
 bool valid(bool initial=false)const{
  if(!controller||WaitForSingleObject(controller,0)!=WAIT_TIMEOUT)return false;
  DWORD current=0;if(GetWindowThreadProcessId(target,&current)!=tid||current!=pid)return false;
  wchar_t cls[100]{};GetClassNameW(target,cls,100);if(wcscmp(cls,L"CabinetWClass"))return false;
  HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);if(!p)return false;
  wchar_t path[32768]{},windows[MAX_PATH]{};DWORD length=_countof(path);GetWindowsDirectoryW(windows,MAX_PATH);
  const bool processOk=created(p)==birth&&WaitForSingleObject(p,0)==WAIT_TIMEOUT&&QueryFullProcessImageNameW(p,0,path,&length)&&!_wcsicmp(path,(std::wstring(windows)+L"\\explorer.exe").c_str());CloseHandle(p);if(!processOk)return false;
  HWND shell=GetShellWindow();DWORD shellPid=0;GetWindowThreadProcessId(shell,&shellPid);if(!shell||!shellPid||shellPid==pid)return false;
  if(initial){if(IsIconic(target)||IsZoomed(target))return false;
#ifndef SLATE_AUTOMATIC
   wchar_t title[2048]{};GetWindowTextW(target,title,_countof(title));auto marker=folder.substr(folder.find_last_of(L'\\')+1);if(!wcsstr(title,marker.c_str()))return false;
#endif
  }
  struct Scan{DWORD pid;HWND target,shell;unsigned folders=0;bool blocked=false;} scan{pid,target,shell};
  EnumWindows([](HWND w,LPARAM data)->BOOL{auto& s=*reinterpret_cast<Scan*>(data);DWORD owner=0;GetWindowThreadProcessId(w,&owner);if(owner!=s.pid)return TRUE;
   wchar_t c[100]{};GetClassNameW(w,c,100);RECT r{};GetWindowRect(w,&r);bool view=false;
   if(!wcscmp(c,L"WorkerW"))EnumChildWindows(w,[](HWND child,LPARAM p)->BOOL{wchar_t cls[100]{};GetClassNameW(child,cls,100);if(!wcscmp(cls,L"SHELLDLL_DefView"))*reinterpret_cast<bool*>(p)=true;return TRUE;},reinterpret_cast<LPARAM>(&view));
   if(shellSurface(c,w==s.shell,IsWindowVisible(w)!=FALSE,view,r.right-r.left,r.bottom-r.top,GetDpiForWindow(w)))s.blocked=true;
   if((!wcscmp(c,L"CabinetWClass")||!wcscmp(c,L"ExploreWClass"))&&countsFolder(w,s.target))++s.folders;
   // Initial guard is stricter in the controller. During a session, native
   // tooltips and context menus are expected and must not tear down the skin.
   return TRUE;
  },reinterpret_cast<LPARAM>(&scan));return !scan.blocked&&scan.folders==1;
 }
};
}
