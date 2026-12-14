#include <windows.h>
#include <objbase.h>
#include <string>
#include <filesystem>
#include "controller-lease.hpp"
namespace {
 HANDLE worker=nullptr,stopEvent=nullptr,ready=nullptr;DWORD shutdownStatus=0;
 std::filesystem::path directory;
 void record(const wchar_t* state){
  auto p=directory/L"module-status.txt";auto f=CreateFileW(p.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f!=INVALID_HANDLE_VALUE){DWORD written;WriteFile(f,state,static_cast<DWORD>(wcslen(state)*sizeof(wchar_t)),&written,nullptr);CloseHandle(f);}
 }
 void closeHandles(){if(worker)CloseHandle(worker);if(stopEvent)CloseHandle(stopEvent);if(ready)CloseHandle(ready);worker=stopEvent=ready=nullptr;}
 void stop(){
  if(!worker){closeHandles();return;}
  SetEvent(stopEvent);
  auto result=WaitForSingleObject(worker,5000);
  if(result==WAIT_OBJECT_0){DWORD exit=1;GetExitCodeProcess(worker,&exit);shutdownStatus=exit?2:0;record(exit?L"controller exited with cleanup error":L"stopped; cleanup acknowledged");closeHandles();}
  else {shutdownStatus=1;record(L"cleanup pending; controller remains alive and owns restoration; do not start another renderer");}
  // No worker thread or callback executes this DLL's code. On a timeout the
  // external controller retains its own event handle and completes cleanup.
 }
}
extern "C" __declspec(dllexport) DWORD __cdecl SlateDecorationsShutdownStatus(){return shutdownStatus;}
extern "C" int __cdecl initModuleW(HWND,HINSTANCE instance,LPCWSTR){
 if(worker){if(WaitForSingleObject(worker,0)==WAIT_TIMEOUT)return shutdownStatus?3:0;closeHandles();}
 using ReadBool=BOOL(__cdecl*)(LPCWSTR,BOOL);auto api=GetModuleHandleW(L"lsapi.dll");auto read=api?reinterpret_cast<ReadBool>(GetProcAddress(api,"GetRCBoolDefW")):nullptr;
 if(!read||!read(L"SlateDecorationsEnabled",FALSE))return 0;
 wchar_t file[32768]{};if(!GetModuleFileNameW(instance,file,32768))return 1;directory=std::filesystem::path(file).parent_path();
 try{
  GUID guid{};if(FAILED(CoCreateGuid(&guid)))return 1;wchar_t id[64]{};StringFromGUID2(guid,id,64);
  auto stopName=std::wstring(L"Local\\LiteStep.SlateDecorations.Stop.")+id,readyName=std::wstring(L"Local\\LiteStep.SlateDecorations.Ready.")+id;
  stopEvent=CreateEventW(nullptr,TRUE,FALSE,stopName.c_str());ready=CreateEventW(nullptr,TRUE,FALSE,readyName.c_str());if(!stopEvent||!ready){closeHandles();return 1;}
  auto exe=directory/L"SlateDecorations.exe";
  auto command=L"\""+exe.wstring()+L"\" --module "+std::to_wstring(GetCurrentProcessId())+L" "+std::to_wstring(SlateManaged::birth(GetCurrentProcess()))+L" "+stopName+L" "+readyName;
  STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
  wchar_t desktop[256]{};DWORD needed=0;if(!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,desktop,sizeof(desktop),&needed)){closeHandles();return 1;}si.lpDesktop=desktop;
  if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,directory.c_str(),&si,&pi)){closeHandles();return 1;}
  worker=pi.hProcess;CloseHandle(pi.hThread);HANDLE waits[]={ready,worker};
  auto result=WaitForMultipleObjects(2,waits,FALSE,8000);
  if(result!=WAIT_OBJECT_0){
   if(result==WAIT_OBJECT_0+1){DWORD exit=1;GetExitCodeProcess(worker,&exit);shutdownStatus=2;
    record(exit==4?L"startup blocked: an older/manual decoration controller already owns the adapters; stop and restore that controller before updating":exit==5?L"startup blocked: an earlier Notepad or Explorer preview controller is still open":L"controller failed before readiness; see controller-error.txt");
    closeHandles();return 2;
   }
   stop();closeHandles();return 2;
  }
  shutdownStatus=0;record(L"ready; automatic supported-window attachment using saved preferences");return 0;
 }catch(...){stop();closeHandles();return 1;}
}
extern "C" void __cdecl quitModule(HINSTANCE){stop();
 // Handles may be released on unload; this never terminates application
 // processes. A live controller retains the signaled stop event independently.
 closeHandles();
}
