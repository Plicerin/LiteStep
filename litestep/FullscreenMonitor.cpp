//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
//
// This is a part of the Litestep Shell source code.
//
// Copyright (C) 1997-2015  LiteStep Development Team
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//
//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
#include "FullscreenMonitor.h"
#include "../lsapi/lsapi.h"
#include "../utility/debug.hpp"
#include <functional>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")


//
// FullscreenMonitor
//
FullscreenMonitor::FullscreenMonitor() :
    m_workerSleepDuration(100)
{
    m_bReHide = false;
}


//
// ~FullscreenMonitor
//
FullscreenMonitor::~FullscreenMonitor()
{
}


//
// _FullScreenGetMonitorHelper
//
HMONITOR FullscreenMonitor::_FullScreenGetMonitorHelper(HWND hWnd)
{
    if (!IsWindow(hWnd) || !IsWindowVisible(hWnd) || IsIconic(hWnd))
    {
        return nullptr;
    }

    // External module hosts can share a UI thread between their desktop surface
    // and ordinary panels/calendar windows. The surface fills the monitor by
    // design; it must not make every window on that thread count as fullscreen.
    if (GetPropW(hWnd, L"LiteStep.DesktopSurface.1") == hWnd)
    {
        return nullptr;
    }

    wchar_t name[128] = {};
    GetClassNameW(hWnd, name, _countof(name));
    if (!wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW") ||
        !wcscmp(name, L"Shell_TrayWnd") || !wcscmp(name, L"Shell_SecondaryTrayWnd")) return nullptr;
    const LONG_PTR exStyle = GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
    if (exStyle & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)) return nullptr;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hWnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return nullptr;

    HMONITOR hMonFS = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONULL);

    if (nullptr == hMonFS)
    {
        return nullptr;
    }

    RECT rScreen = { 0 };

    if (nullptr != hMonFS)
    {
        MONITORINFO miFS;
        miFS.cbSize = sizeof(MONITORINFO);

        if (GetMonitorInfo(hMonFS, &miFS))
        {
            VERIFY(CopyRect(&rScreen, &miFS.rcMonitor));
        }
        else
        {
            rScreen.left = 0;
            rScreen.top = 0;
            rScreen.right = GetSystemMetrics(SM_CXSCREEN);
            rScreen.bottom = GetSystemMetrics(SM_CYSCREEN);

            hMonFS = MonitorFromRect(&rScreen, MONITOR_DEFAULTTOPRIMARY);
        }
    }

    RECT rWnd;
    if (!GetClientRect(hWnd, &rWnd)) return nullptr;

    LONG width = rWnd.right - rWnd.left;
    LONG height = rWnd.bottom - rWnd.top;

    POINT pt = { rWnd.left, rWnd.top };
    if (!ClientToScreen(hWnd, &pt)) return nullptr;

    rWnd.left = pt.x;
    rWnd.top = pt.y;
    rWnd.right = pt.x + width;
    rWnd.bottom = pt.y + height;

    // If the client area is the size of the screen, then consider it to be
    // a full screen window.
    if (EqualRect(&rScreen, &rWnd))
    {
        return hMonFS;
    }

    DWORD dwStyle = GetWindowLong(hWnd, GWL_STYLE);

    // Check Window Rect if WS_CAPTION or WS_THICKFRAME is part of the style.
    // As long as at least one of them is not set, then we can check if the
    // window is full screen or not: http://support.microsoft.com/kb/q179363/
    if (WS_CAPTION != (WS_CAPTION & dwStyle) ||
        WS_THICKFRAME != (WS_THICKFRAME & dwStyle))
    {
        VERIFY(GetWindowRect(hWnd, &rWnd));

        if (EqualRect(&rScreen, &rWnd))
        {
            return hMonFS;
        }
    }

    return nullptr;
}


//
// _EnumThreadFSWnd
//
HMONITOR FullscreenMonitor::IsFullscreenWindow(HWND window)
{
    // A fullscreen sibling on the same UI thread does not make this window fullscreen.
    return _FullScreenGetMonitorHelper(window);
}

HWND FullscreenMonitor::FullscreenTarget(HWND foreground)
{
    if (IsFullscreenWindow(foreground)) return foreground;
    // Keep an owned in-game dialog attached to its actual fullscreen owner.
    HWND owner = GetAncestor(foreground, GA_ROOTOWNER);
    return owner != foreground && IsFullscreenWindow(owner) ? owner : nullptr;
}

FullscreenMonitor::Coverage FullscreenMonitor::NextCoverage(HWND foreground, const Coverage& previous)
{
    Coverage next;
    for (const auto& entry : previous) {
        if (IsFullscreenWindow(entry.second) == entry.first) next.insert(entry);
    }
    // A temporary null foreground during activation should not flash the bar.
    if (IsWindow(foreground)) {
        HMONITOR monitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL);
        if (monitor) next.erase(monitor);
        if (HWND target = FullscreenTarget(foreground)) {
            if (HMONITOR covered = IsFullscreenWindow(target)) next[covered] = target;
        }
    }
    return next;
}

void FullscreenMonitor::ShowModules(HMONITOR hMonitor)
{
    if (m_bAutoHideModules)
    {
        ParseBangCommandW((HWND)hMonitor, L"!ShowModules", nullptr);
    }
    PostMessage(GetLitestepWnd(), LM_FULLSCREENDEACTIVATED, (WPARAM) hMonitor, 0);
}


//
// HideModules
//
void FullscreenMonitor::HideModules(HMONITOR hMonitor, HWND hWnd)
{
    if (m_bAutoHideModules)
    {
        ParseBangCommandW((HWND)hMonitor, L"!HideModules", nullptr);
    }
    PostMessage(GetLitestepWnd(), LM_FULLSCREENACTIVATED, (WPARAM) hMonitor, (LPARAM) hWnd);
}


//
// ThreadProc
//
void FullscreenMonitor::ThreadProc()
{
#if defined(_DEBUG)
    DbgSetCurrentThreadName("LS FullscreenMonitor Service");
#endif
    // Compare client and monitor rectangles in physical coordinates.
    auto setDpi = reinterpret_cast<HANDLE(WINAPI*)(HANDLE)>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"));
    HANDLE oldDpi = setDpi ? setDpi(reinterpret_cast<HANDLE>(-4)) : nullptr;
    Coverage active;
    while (m_bRun.load()) {
        Coverage next = NextCoverage(GetForegroundWindow(), active);
        const bool replay = m_bReHide.exchange(false);
        for (const auto& entry : active) {
            if (!next.count(entry.first)) ShowModules(entry.first);
        }
        for (const auto& entry : next) {
            auto previous = active.find(entry.first);
            if (replay || previous == active.end() || previous->second != entry.second) {
                HideModules(entry.first, entry.second);
            }
        }
        active.swap(next);
        std::this_thread::sleep_for(m_workerSleepDuration);
    }
    if (setDpi && oldDpi) setDpi(oldDpi);
}

HRESULT FullscreenMonitor::Start()
{
    m_bAutoHideModules = GetRCBoolW(L"LSAutoHideModules", TRUE) != FALSE;
    m_bRun.store(true);
    m_fullscreenMonitorThread = std::thread(std::bind(&FullscreenMonitor::ThreadProc, this));

    return S_OK;
}


//
// IService::Stop
//
HRESULT FullscreenMonitor::Stop()
{
    m_bRun.store(false);
    m_fullscreenMonitorThread.join();

    return S_OK;
}


//
// IService::Recycle
//
HRESULT FullscreenMonitor::Recycle()
{
    bool bAlreadyHidden = m_bAutoHideModules;
    m_bAutoHideModules = GetRCBoolW(L"LSAutoHideModules", TRUE) != FALSE;

    // We need to show the modules that were hidden before
    if (bAlreadyHidden && !m_bAutoHideModules)
    {
        // TODO::We could possibly just show the modules on monitors with fullscreen windows.
        ParseBangCommandW(nullptr, L"!ShowModules", nullptr);
    }

    m_bReHide.store(true);

    return S_OK;
}
