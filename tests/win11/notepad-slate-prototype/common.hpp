#pragma once
#include <windows.h>
#include <string>
// Prototype only. This GUID is not registered and no global loader is changed.
inline constexpr CLSID SlatePrototypeClsid={0xf7df8951,0x051c,0x4cdd,{0x9e,0xee,0xd3,0x13,0x5d,0x2e,0x97,0x76}};
inline constexpr wchar_t TestFileName[]=L"SLATE-Notepad-Prototype-A.txt";
inline std::wstring besideExe(const wchar_t* leaf){wchar_t p[32768];GetModuleFileNameW(nullptr,p,_countof(p));std::wstring s=p;return s.substr(0,s.find_last_of(L"\\")+1)+leaf;}

#if defined(SLATE_FIXTURE)
inline constexpr wchar_t TargetExe[]=L"SlateRestorationFixture.exe";
inline constexpr wchar_t TargetClass[]=L"WinUIDesktopWin32WindowClass";
inline constexpr wchar_t TapFile[]=L"SlateFixtureTap.dll";
#elif defined(SLATE_EXPLORER)
inline constexpr wchar_t TargetExe[]=L"explorer.exe";
inline constexpr wchar_t TargetClass[]=L"CabinetWClass";
inline constexpr wchar_t TapFile[]=L"SlateExplorerTap.dll";
#else
inline constexpr wchar_t TargetExe[]=L"Notepad.exe";
inline constexpr wchar_t TargetClass[]=L"Notepad";
inline constexpr wchar_t TapFile[]=L"SlateNotepadTap.dll";
#endif
