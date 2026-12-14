#pragma once
#include <windows.h>

namespace LiteStepWindowState {
// For state owned by the caller on its window thread. A zero value means absent.
// Repeated string-key SetProp calls accumulate global atom references on affected
// Windows builds. Create once with the string; update with the existing atom.
// RemoveProp(window, name) still balances the original string-key insertion.
inline BOOL set(HWND window,LPCWSTR name,HANDLE value) {
    if(!IsWindow(window)){SetLastError(ERROR_INVALID_WINDOW_HANDLE);return FALSE;}
    HANDLE previous=GetPropW(window,name);
    if(!value){RemovePropW(window,name);return TRUE;}
    if(previous==value)return TRUE;
    if(!previous)return SetPropW(window,name,value);
    ATOM atom=GlobalFindAtomW(name);
    if(!atom)return FALSE;
    return SetPropW(window,reinterpret_cast<LPCWSTR>(UINT_PTR(atom)),value);
}
}
