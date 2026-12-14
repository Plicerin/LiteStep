#pragma once
#include <windows.h>
#include <fstream>
#include <string>
#include <sstream>

namespace SlatePreviewStatus {
struct Value {std::string state,request;};
// Capture identity without executing a command. Cleanup may precede the first
// UI tick (scope/owner loss or WM_NCDESTROY), but still owes a correlated reply.
inline std::wstring cleanupRequest(std::wstring const& path){
 auto f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return {};
 char bytes[4096];DWORD count=0;auto ok=ReadFile(f,bytes,sizeof(bytes),&count,nullptr);CloseHandle(f);
 if(!ok||count==sizeof(bytes))return {};
 std::string request(bytes,count);
 if(!request.empty()&&request.back()=='\n')request.pop_back();
 if(!request.empty()&&request.back()=='\r')request.pop_back();
 auto space=request.find(' ');
 if(space==std::string::npos||space+1==request.size())return {};
 auto action=request.substr(0,space);
 if(action!="apply"&&action!="stop"&&action!="restore")return {};
 for(unsigned char c:request)if(c<32||c>126)return {};
 return std::wstring(request.begin(),request.end());
}
inline Value read(std::wstring const& path){
 // Allow the producer to atomically replace the file even while it is read.
 auto f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return {};
 char bytes[4096];DWORD count=0;auto ok=ReadFile(f,bytes,sizeof(bytes),&count,nullptr);CloseHandle(f);
 if(!ok||count==sizeof(bytes))return {};
 std::istringstream input(std::string(bytes,count));Value v;std::getline(input,v.state);std::getline(input,v.request);return v;
}
inline bool replace(std::wstring const& path,std::string const& contents){
 auto temporary=path+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
 {std::ofstream f(temporary,std::ios::binary|std::ios::trunc);f<<contents;f.flush();if(!f)return false;}
 // Readers only see whole acknowledgements. A diagnostic log is not an IPC
 // channel: it can be busy, verbose, stale, or late during XAML initialization.
 DWORD error=ERROR_SUCCESS;
 for(int attempt=0;attempt<100;++attempt){
  if(MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
  error=GetLastError();
  if(error!=ERROR_SHARING_VIOLATION&&error!=ERROR_ACCESS_DENIED)break;
  Sleep(10);
 }
 DeleteFileW(temporary.c_str());SetLastError(error);return false;
}
inline bool write(std::wstring const& path,std::string const& state,std::string const& request){return replace(path,state+"\n"+request+"\n");}
enum class Result {Ready,Failed,Timeout,TargetGone};
template<class Alive>
Result wait(std::wstring const& path,std::string const& request,std::string const& expected,DWORD timeout,Alive alive){
 const auto start=GetTickCount64();
 for(;;){
  if(!alive())return Result::TargetGone;
  auto current=read(path);
  if(current.request==request){
   if(current.state==expected)return Result::Ready;
   if(current.state=="failed")return Result::Failed;
  }
  if(GetTickCount64()-start>=timeout)return Result::Timeout;
  Sleep(100);
 }
}
}
