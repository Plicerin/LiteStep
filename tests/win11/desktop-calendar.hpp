#pragma once
#include "native-calendar.hpp"
#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
static NativeCalendar nativeCalendar;
static HWND desktopCalendar=nullptr;
static void __cdecl showDesktopCalendar(HWND,LPCWSTR){
    RECT anchor={};GetWindowRect(clockWindow?clockWindow:host,&anchor);
    nativeCalendar.toggle(anchor);desktopCalendar=nativeCalendar.handle();
}
