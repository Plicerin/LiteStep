//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
//
// This is a part of the Litestep Shell source code.
//
// Copyright (C) 1998 (e)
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
#include "COMService.h"
#include "../utility/common.h"
#include "../utility/shlobj.h"
#include "IDesktopWallpaper.h"
#include "COMFactory.h"
#include "../utility/debug.hpp"
#include "../lsapi/lsapi.h"
#include <functional>


//
// COMService
//
COMService::COMService()
{
}


//
// ~COMService
//
COMService::~COMService()
{
    Stop();
}


//
// ThreadProc
// Protects COM objects from actions of modules (CoUninitialize...)
//
void COMService::ThreadProc(std::promise<HRESULT> ready)
{
    m_dwThreadID = GetCurrentThreadId();

#if defined(_DEBUG)
    DbgSetCurrentThreadName("LS COM Service");
#endif

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) { ready.set_value(hr); return; }
    // Create the queue before Start returns: Stop must never lose WM_QUIT.
    MSG msg;
    PeekMessage(&msg, nullptr, 0, 0, PM_NOREMOVE);
    DWORD dwFactoryCookie = 0;
    hr = CoRegisterClassObject(CLSID_DesktopWallpaper, m_pFactory,
        CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE, &dwFactoryCookie);
    ready.set_value(hr);
    if (FAILED(hr)) { CoUninitialize(); return; }
    while (GetMessage(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    CoRevokeClassObject(dwFactoryCookie);

    CoUninitialize();
}


//
// IService::Start
//
HRESULT COMService::Start()
{
    if (m_COMThread.joinable()) return S_FALSE;
    m_pFactory = new COMFactory();
    std::promise<HRESULT> ready;
    auto result = ready.get_future();
    try { m_COMThread = std::thread(&COMService::ThreadProc, this, std::move(ready)); }
    catch (...) { m_pFactory->Release(); m_pFactory = nullptr; return E_FAIL; }
    HRESULT hr = result.get();
    if (SUCCEEDED(hr)) LSAPISetCOMFactory((IClassFactory*)m_pFactory);
    else Stop();
    return hr;
}


//
// IService::Start
//
HRESULT COMService::Stop()
{
    if (!m_COMThread.joinable()) return S_OK;
    // Switch to this if we ever drop XP support, using m_dwThreadID leads to a possible race condition
    //PostThreadMessage(GetThreadId(m_COMThread.native_handle()), WM_QUIT, 0, 0);
    PostThreadMessage(m_dwThreadID, WM_QUIT, 0, 0);
    m_COMThread.join();

    LSAPISetCOMFactory(nullptr);
    m_pFactory->Release();
    m_pFactory = nullptr;
    m_dwThreadID = 0;

    return S_OK;
}


//
// IService::Start
//
HRESULT COMService::Recycle()
{
    return S_OK;
}
