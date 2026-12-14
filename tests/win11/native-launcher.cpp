// GUI-subsystem entry point: PowerShell hosts the existing launcher UI, but no
// console window is allocated in this startup path.
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <string>
#include <vector>

static std::wstring quote(const std::wstring& text){
    std::wstring result=L"\"";size_t slashes=0;
    for(wchar_t c:text){
        if(c==L'\\'){++slashes;continue;}
        result.append(c==L'"'?slashes*2+1:slashes,L'\\');slashes=0;result+=c;
    }
    result.append(slashes*2,L'\\');return result+L"\"";
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    wchar_t module[32768]={};DWORD length=GetModuleFileNameW(nullptr,module,_countof(module));
    if(!length||length>=_countof(module))return 1;
    std::wstring root(module);auto separator=root.find_last_of(L"\\/");bool framePreview=!_wcsicmp(root.substr(separator+1).c_str(),L"LiteStep-Frame-Preview.exe");root.resize(separator);
    int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv)return 1;
    std::wstring options=framePreview?L" -FramePreview":L"";
    for(int i=1;i<argc;++i){
        if(framePreview&&!_wcsicmp(argv[i],L"-AutoStart")){LocalFree(argv);return 2;}
        if(!_wcsicmp(argv[i],L"-AutoStart")||!_wcsicmp(argv[i],L"-CheckOnly")||!_wcsicmp(argv[i],L"-FramePreview"))options+=L" "+std::wstring(argv[i]);
        else{LocalFree(argv);MessageBoxW(nullptr,L"Unsupported launcher option.",L"LiteStep",MB_OK|MB_ICONERROR);return 2;}
    }
    LocalFree(argv);
    PWSTR programs=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles,0,nullptr,&programs)))return 3;
    std::wstring runtime=std::wstring(programs)+L"\\PowerShell\\7\\pwsh.exe";CoTaskMemFree(programs);
    std::wstring script=root+L"\\LiteStep.ps1";
    if(GetFileAttributesW(runtime.c_str())==INVALID_FILE_ATTRIBUTES||GetFileAttributesW(script.c_str())==INVALID_FILE_ATTRIBUTES){
        MessageBoxW(nullptr,L"LiteStep needs PowerShell 7 and the complete launcher files. Run this launcher from its LiteStep installation folder.",L"LiteStep",MB_OK|MB_ICONERROR);return 4;
    }
    std::wstring command=quote(runtime)+L" -NoLogo -NoProfile -STA -File "+quote(script)+options;
    std::vector<wchar_t> writable(command.begin(),command.end());writable.push_back(0);
    STARTUPINFOW startup={sizeof(startup)};startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
    PROCESS_INFORMATION process={};
    if(!CreateProcessW(runtime.c_str(),writable.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&startup,&process)){
        DWORD error=GetLastError();std::wstring message=L"Could not start the LiteStep launcher. Windows error "+std::to_wstring(error)+L".";
        MessageBoxW(nullptr,message.c_str(),L"LiteStep",MB_OK|MB_ICONERROR);return 5;
    }
    CloseHandle(process.hThread);CloseHandle(process.hProcess);return 0;
}
