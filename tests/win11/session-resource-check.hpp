#pragma once
#include <windows.h>
// Check the same USER metadata operation required by module discovery/readiness,
// before releasing Explorer or loading legacy modules. This owns only its probe.
inline DWORD sessionResourceCheck(decltype(&SetPropW) setProperty=SetPropW){
    HWND probe=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!probe)return GetLastError()?GetLastError():ERROR_NOT_ENOUGH_MEMORY;
    wchar_t key[96]={};swprintf_s(key,L"LiteStep.ResourceProbe.%lu.%llu",GetCurrentProcessId(),GetTickCount64());
    SetLastError(ERROR_SUCCESS);
    BOOL written=setProperty(probe,key,reinterpret_cast<HANDLE>(1));
    DWORD error=written?ERROR_SUCCESS:GetLastError();
    if(!written&&!error)error=ERROR_NOT_ENOUGH_MEMORY;
    if(written){
        if(GetPropW(probe,key)!=reinterpret_cast<HANDLE>(1))error=ERROR_INVALID_DATA;
        RemovePropW(probe,key);
    }
    DestroyWindow(probe);return error;
}
