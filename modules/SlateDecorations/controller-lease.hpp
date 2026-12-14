#pragma once
#include <windows.h>
#include <string>
namespace SlateManaged {
inline unsigned long long birth(HANDLE process){FILETIME c{},e{},k{},u{};return GetProcessTimes(process,&c,&e,&k,&u)?(static_cast<unsigned long long>(c.dwHighDateTime)<<32)|c.dwLowDateTime:0;}
struct Lease {
 HANDLE owner=nullptr;HWND target=nullptr;DWORD pid=0,tid=0;unsigned long long targetBirth=0;
 ~Lease(){if(owner)CloseHandle(owner);}
 void close(){if(owner)CloseHandle(owner);owner=nullptr;}
 bool valid()const{
  if(!owner||WaitForSingleObject(owner,0)!=WAIT_TIMEOUT)return false;
  DWORD actual=0;if(GetWindowThreadProcessId(target,&actual)!=tid||actual!=pid)return false;
  auto p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);if(!p)return false;
  bool ok=WaitForSingleObject(p,0)==WAIT_TIMEOUT&&birth(p)==targetBirth;CloseHandle(p);
  struct Other{DWORD pid;HWND target;bool found=false;} other{pid,target};
  EnumWindows([](HWND w,LPARAM data)->BOOL{auto& o=*reinterpret_cast<Other*>(data);DWORD p=0;GetWindowThreadProcessId(w,&p);wchar_t cls[80]{};GetClassNameW(w,cls,80);if(p==o.pid&&w!=o.target&&!wcscmp(cls,L"Notepad"))o.found=true;return TRUE;},reinterpret_cast<LPARAM>(&other));
  return ok&&!other.found;
 }
 bool read(const std::wstring& directory,HWND expected){
  auto ini=directory+L"target.ini";
  auto value=[&](const wchar_t* key){wchar_t s[128]{};GetPrivateProfileStringW(L"Target",key,L"",s,128,ini.c_str());return _wcstoui64(s,nullptr,10);};
#ifdef SLATE_AUTOMATIC
  if(value(L"Automatic")!=1)return false;
#endif
  target=reinterpret_cast<HWND>(value(L"Window"));pid=static_cast<DWORD>(value(L"Pid"));tid=static_cast<DWORD>(value(L"Thread"));targetBirth=value(L"Created");
  if(target!=expected||!pid||!tid||!targetBirth)return false;
  if(owner)CloseHandle(owner);owner=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(value(L"ControllerPid")));
  return owner&&birth(owner)==value(L"ControllerCreated")&&valid();
 }
};
}
