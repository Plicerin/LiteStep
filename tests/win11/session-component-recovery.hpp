#pragma once
#include <windows.h>
struct SessionComponentRecovery {
    enum class Part {None,Taskbar,Modules};
    Part part=Part::None;
    bool taskAttempted=false,moduleAttempted=false,started=false;
    ULONGLONG since=0;
    bool begin(bool taskExited,DWORD taskCode,bool modulesExited,DWORD moduleCode,ULONGLONG now){
        if(part!=Part::None||taskExited==modulesExited)return false;
        if(taskExited){if(taskCode==0||taskAttempted)return false;taskAttempted=true;part=Part::Taskbar;}
        else{if(moduleCode==0||moduleAttempted)return false;moduleAttempted=true;part=Part::Modules;}
        started=false;since=now;return true;
    }
    bool canStart(ULONGLONG now)const{return part!=Part::None&&!started&&now-since>=500;}
    bool expired(ULONGLONG now)const{return part!=Part::None&&now-since>=15000;}
    void complete(){part=Part::None;started=false;}
};
