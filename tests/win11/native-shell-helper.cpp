#include "native-windows-settings.hpp"
#include "native-snipping-editor.hpp"
#include "native-session-action.hpp"
#include "capture-editor-broker.hpp"
#include "dock-actions.hpp"
int wmain(int argc,wchar_t** argv){
    bool background=argc==2&&!wcscmp(argv[1],L"--settings-background");
    bool notifications=argc==2&&!wcscmp(argv[1],L"--settings-notifications");
    bool sound=argc==2&&!wcscmp(argv[1],L"--settings-sound"),mixer=argc==2&&!wcscmp(argv[1],L"--settings-mixer");
    bool bluetooth=argc==2&&!wcscmp(argv[1],L"--settings-bluetooth");
    bool settings=bluetooth||sound||mixer||notifications||background||(argc==2&&!wcscmp(argv[1],L"--settings")),capture=argc==5&&!wcscmp(argv[1],L"--capture-broker");
    if(argc==3&&!wcscmp(argv[1],L"--session-action"))return static_cast<int>(SessionAction::execute(SessionAction::parse(argv[2])));
    bool dock=argc==3&&!wcscmp(argv[1],L"--dock")&&DockActions::valid(argv[2]);
    if(!settings&&!capture&&!dock)return static_cast<int>(E_INVALIDARG);
    auto apartment=CoInitializeEx(nullptr,capture?COINIT_MULTITHREADED:COINIT_APARTMENTTHREADED);if(FAILED(apartment))return static_cast<int>(apartment);
    int result=0;
    if(dock){result=static_cast<int>(DockActions::run(argv[2]));if(FAILED(result))MessageBoxW(nullptr,L"Windows could not open this dock shortcut. Check that the associated application is installed.",L"LiteStep dock",MB_OK|MB_ICONERROR);}
    else if(settings)result=static_cast<int>(bluetooth?WindowsSettings::openPage(L"ms-settings:bluetooth"):sound?WindowsSettings::openPage(L"ms-settings:sound"):mixer?WindowsSettings::openPage(L"ms-settings:apps-volume"):notifications?WindowsSettings::openPage(L"ms-settings:notifications"):(background?WindowsSettings::openBackground():WindowsSettings::open()));
    else{
        HANDLE handles[3]={};for(int i=0;i<3;++i){wchar_t* end=nullptr;auto value=_wcstoui64(argv[i+2],&end,10);DWORD flags=0;handles[i]=reinterpret_cast<HANDLE>(value);if(!value||!end||*end||!GetHandleInformation(handles[i],&flags)){CoUninitialize();return static_cast<int>(E_INVALIDARG);}}
        SnippingEditor::Session session;
        result=CaptureEditor::serve(handles[0],handles[1],handles[2],[&](const std::wstring& file){return session.open(file);});
        for(auto handle:handles)CloseHandle(handle);
    }
    CoUninitialize();return result;
}
