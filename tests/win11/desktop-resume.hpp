#pragma once
#include <windows.h>
// Resume notifications can arrive twice. Coalesce them and let display/audio
// drivers settle before rebuilding visual resources or replaying notifications.
struct DesktopResumeRepair {
    bool pending=false;
    unsigned attempts=0;
    ULONGLONG due=0;
    void request(ULONGLONG now){if(!pending){pending=true;attempts=0;due=now+2000;}}
    bool ready(ULONGLONG now)const{return pending&&now>=due;}
    void completed(bool ok,ULONGLONG now){
        ++attempts;
        if(ok||attempts>=3)pending=false;
        else due=now+(attempts==1?5000:15000);
    }
};
