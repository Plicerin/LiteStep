#pragma once
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <string>

// Runs only after watchdog timeout, outside the controller and its recovery job.
// No symbols are downloaded and no full heap/kernel dump is requested.
namespace SessionHangCapture {
constexpr DWORD BudgetMs=3000;
constexpr ULONGLONG MaxBytes=32ull*1024*1024;
constexpr unsigned MaxFiles=5;
struct Handle {
    HANDLE value=nullptr;
    explicit Handle(HANDLE h=nullptr):value(h){}
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
};
inline ULONGLONG birth(HANDLE p){FILETIME c{},e{},k{},u{};return GetProcessTimes(p,&c,&e,&k,&u)?(ULONGLONG(c.dwHighDateTime)<<32)|c.dwLowDateTime:0;}
struct Writer {HANDLE file;ULONGLONG limit,start;bool boundedIo=false;};
inline BOOL CALLBACK callback(PVOID context,PMINIDUMP_CALLBACK_INPUT input,PMINIDUMP_CALLBACK_OUTPUT output){
    auto& writer=*static_cast<Writer*>(context);
    switch(input->CallbackType){
    case IoStartCallback:writer.boundedIo=true;output->Status=S_FALSE;return TRUE;
    case IoWriteAllCallback:{
        if(input->Io.Offset>writer.limit||input->Io.BufferBytes>writer.limit-input->Io.Offset){output->Status=HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);return FALSE;}
        LARGE_INTEGER offset{};offset.QuadPart=input->Io.Offset;DWORD written=0;
        if(!SetFilePointerEx(writer.file,offset,nullptr,FILE_BEGIN)||!WriteFile(writer.file,input->Io.Buffer,input->Io.BufferBytes,&written,nullptr)||written!=input->Io.BufferBytes){output->Status=E_FAIL;return FALSE;}
        output->Status=S_OK;return TRUE;
    }
    case IoFinishCallback:output->Status=S_OK;return TRUE;
    case CancelCallback:output->CheckCancel=TRUE;output->Cancel=GetTickCount64()-writer.start>=BudgetMs;return TRUE;
    default:return TRUE;
    }
}
// Invoked by a disposable worker; the watchdog enforces the external deadline.
inline int write(DWORD pid,ULONGLONG expectedBirth,DWORD uiThread,const std::wstring& partial,ULONGLONG limit=MaxBytes){
    Handle process(OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid));
    if(!process.value||!expectedBirth||birth(process.value)!=expectedBirth||WaitForSingleObject(process.value,0)!=WAIT_TIMEOUT)return 10;
    HMODULE library=LoadLibraryExW(L"dbghelp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!library)return 11;
    auto dump=reinterpret_cast<decltype(&MiniDumpWriteDump)>(GetProcAddress(library,"MiniDumpWriteDump"));
    if(!dump){FreeLibrary(library);return 12;}
    Handle file(CreateFileW(partial.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(file.value==INVALID_HANDLE_VALUE){FreeLibrary(library);return 13;}
    Writer writer{file.value,limit,GetTickCount64()};MINIDUMP_CALLBACK_INFORMATION callbacks{callback,&writer};
    std::string note="LiteStep watchdog heartbeat timeout; controller="+std::to_string(pid)+"; creationFileTime="+std::to_string(expectedBirth)+"; uiThread="+std::to_string(uiThread);
    MINIDUMP_USER_STREAM stream{CommentStreamA,static_cast<ULONG>(note.size()+1),const_cast<char*>(note.c_str())};MINIDUMP_USER_STREAM_INFORMATION streams{1,&stream};
    auto flags=static_cast<MINIDUMP_TYPE>(MiniDumpNormal|MiniDumpWithThreadInfo|MiniDumpWithUnloadedModules|MiniDumpIgnoreInaccessibleMemory);
    BOOL ok=dump(process.value,pid,file.value,flags,nullptr,&streams,&callbacks);
    LARGE_INTEGER size{};bool valid=ok&&writer.boundedIo&&GetFileSizeEx(file.value,&size)&&size.QuadPart>sizeof(MINIDUMP_HEADER)&&ULONGLONG(size.QuadPart)<=limit;
    FreeLibrary(library);return valid?0:14;
}
inline bool prepare(const std::wstring& root,std::wstring& directory){
    std::wstring diagnostics=root+L"diagnostics";
    if(!CreateDirectoryW(diagnostics.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    DWORD parentAttrs=GetFileAttributesW(diagnostics.c_str());
    if(parentAttrs==INVALID_FILE_ATTRIBUTES||!(parentAttrs&FILE_ATTRIBUTE_DIRECTORY)||(parentAttrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    directory=diagnostics+L"\\hangs";
    if(!CreateDirectoryW(directory.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    // Never follow a replaced diagnostics directory or delete previous evidence.
    for(const auto& path:{diagnostics,directory}){DWORD attrs=GetFileAttributesW(path.c_str());if(attrs==INVALID_FILE_ATTRIBUTES||!(attrs&FILE_ATTRIBUTE_DIRECTORY)||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))return false;}
    WIN32_FIND_DATAW item{};HANDLE search=FindFirstFileW((directory+L"\\controller-*").c_str(),&item);unsigned count=0;
    if(search!=INVALID_HANDLE_VALUE){do{if(!(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))++count;}while(FindNextFileW(search,&item));FindClose(search);}
    if(count>=MaxFiles){puts("Hang capture skipped: five retained captures; archive diagnostics/hangs to make room");return false;}
    return true;
}
inline bool capture(const std::wstring& executable,const std::wstring& root,HANDLE target,DWORD uiThread,DWORD budget=BudgetMs,const wchar_t* mode=L"--capture-hang"){
    DWORD pid=GetProcessId(target);ULONGLONG created=birth(target);
    if(!pid||!created||WaitForSingleObject(target,0)!=WAIT_TIMEOUT){puts("Hang capture skipped: controller already exited or identity unavailable");return false;}
    std::wstring directory;if(!prepare(root,directory)){puts("Hang capture unavailable: output directory or retention limit");return false;}
    FILETIME now{};GetSystemTimeAsFileTime(&now);ULONGLONG stamp=(ULONGLONG(now.dwHighDateTime)<<32)|now.dwLowDateTime;
    auto final=directory+L"\\controller-"+std::to_wstring(pid)+L"-"+std::to_wstring(stamp)+L".dmp",partial=final+L".partial";
    std::wstring command=L"\""+executable+L"\" "+mode+L" "+std::to_wstring(pid)+L" "+std::to_wstring(created)+L" "+std::to_wstring(uiThread)+L" \""+partial+L"\"";
    STARTUPINFOW startup{sizeof(startup)};startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;PROCESS_INFORMATION child{};
    printf("Hang capture starting controller=%lu uiThread=%lu budgetMs=%lu maxBytes=%llu\n",pid,uiThread,budget,MaxBytes);fflush(stdout);
    if(!CreateProcessW(executable.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&startup,&child)){printf("Hang capture worker unavailable error=%lu; continuing recovery\n",GetLastError());return false;}
    Handle process(child.hProcess),thread(child.hThread);DWORD wait=WaitForSingleObject(process.value,budget),code=99;
    if(wait==WAIT_OBJECT_0)GetExitCodeProcess(process.value,&code);
    else{TerminateProcess(process.value,99);WaitForSingleObject(process.value,500);}
    // Rename only a completed, bounded dump. Incomplete evidence is never
    // presented as a valid capture. A stuck worker cannot block shell recovery.
    WIN32_FILE_ATTRIBUTE_DATA attrs{};bool bounded=GetFileAttributesExW(partial.c_str(),GetFileExInfoStandard,&attrs)&&!attrs.nFileSizeHigh&&attrs.nFileSizeLow>sizeof(MINIDUMP_HEADER)&&attrs.nFileSizeLow<=MaxBytes;
    bool ok=wait==WAIT_OBJECT_0&&code==0&&bounded&&MoveFileExW(partial.c_str(),final.c_str(),0);
    if(ok)printf("Hang capture saved controller=%lu uiThread=%lu path=%ls\n",pid,uiThread,final.c_str());
    else{DeleteFileW(partial.c_str());printf("Hang capture failed wait=%lu workerExit=%lu; continuing recovery\n",wait,code);}
    fflush(stdout);return ok;
}
}
