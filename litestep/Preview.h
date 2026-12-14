#pragma once
#include <Shlwapi.h>
#include "../lsapi/lsapi.h"

// A preview is an observer of the real Explorer desktop, never its replacement.
inline bool IsExplorerDesktopAvailable()
{
    HWND desktop = GetShellWindow();
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    DWORD desktopPid = 0, trayPid = 0;
    GetWindowThreadProcessId(desktop, &desktopPid);
    GetWindowThreadProcessId(tray, &trayPid);
    if (!desktop || !tray || !desktopPid || desktopPid != trayPid) return false;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, desktopPid);
    if (!process) return false;
    wchar_t path[MAX_PATH] = {}, expected[MAX_PATH] = {};
    DWORD length = MAX_PATH;
    bool ok = QueryFullProcessImageNameW(process, 0, path, &length) != FALSE;
    CloseHandle(process);
    if (!GetWindowsDirectoryW(expected, MAX_PATH)) return false;
    if (!PathAppendW(expected, L"explorer.exe")) return false;
    return ok && _wcsicmp(path, expected) == 0;
}

inline bool IsPreviewModuleName(LPCWSTR name)
{
    return name && (!_wcsicmp(name, L"nCore.dll") || !_wcsicmp(name, L"nTask.dll")
                    || !_wcsicmp(name, L"GlassMetrics.dll") || !_wcsicmp(name, L"WindowDecorations.dll")
                    || !_wcsicmp(name, L"decorations\\SlateDecorations.dll"));
}

inline bool ValidatePreviewSettings()
{
    if (GetRCBoolW(L"LSCloseExplorer", TRUE) || GetRCBoolW(L"LSSetAsShell", TRUE))
        return false;
    LPVOID file = LCOpenW(nullptr);
    if (!file) return false;
    wchar_t line[MAX_LINE_LENGTH] = {};
    unsigned count = 0;
    unsigned companions = 0;
    bool valid = true;
    while (LCReadNextConfigW(file, L"LoadModule", line, MAX_LINE_LENGTH))
    {
        wchar_t command[MAX_RCCOMMAND] = {}, name[MAX_LINE_LENGTH] = {}, options[MAX_LINE_LENGTH] = {};
        LPWSTR tokens[] = { command, name, options };
        int fields = LCTokenizeW(line, tokens, 3, nullptr);
        static const wchar_t* const expected[] = {L"nCore.dll", L"nTask.dll"};
        unsigned companion = !_wcsicmp(name,L"GlassMetrics.dll") ? 1u :
            // Both renderers share a slot: never load legacy and new decorations together.
            ((!_wcsicmp(name,L"WindowDecorations.dll") ||
              !_wcsicmp(name,L"decorations\\SlateDecorations.dll")) ? 2u : 0u);
        if (fields != 2 || (count < 2 ? _wcsicmp(name,expected[count]) != 0 :
            (!companion || (companions & companion))))
        {
            valid = false;
            break;
        }
        if(count >= 2) companions |= companion;
        ++count;
    }
    LCClose(file);
    return valid && (count == 0 || count >= 2);
}
