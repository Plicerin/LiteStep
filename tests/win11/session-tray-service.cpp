// Production notification parser/store, hosted by the existing module process.
#include "../../utility/core.hpp"
#include "../../litestep/TrayService.h"
static TrayService* receiver=nullptr;
extern "C" __declspec(dllexport) HRESULT SessionTrayStart(HANDLE recovery) {
    if(receiver)return E_UNEXPECTED;
    receiver=new TrayService();
    HRESULT result=receiver->StartSessionNotificationReceiver(recovery);
    if(FAILED(result)){delete receiver;receiver=nullptr;}
    return result;
}
extern "C" __declspec(dllexport) HWND SessionTrayReplay() {return receiver?receiver->SendSystemTray():nullptr;}
extern "C" __declspec(dllexport) void SessionTrayStop() {
    if(receiver){receiver->Stop();delete receiver;receiver=nullptr;}
}
