#pragma once
#include <windows.h>
#include <cstdio>

namespace SessionWatchdog {
inline void milestone(const char* step,const char* state,ULONGLONG started){
    SYSTEMTIME utc{};GetSystemTime(&utc);
    printf("Watchdog diagnostic step=%s state=%s utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ elapsedMs=%llu\n",
        step,state,utc.wYear,utc.wMonth,utc.wDay,utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds,GetTickCount64()-started);
    fflush(stdout);
}
// Parent/Stop precede the auto-reset pulse: recovery must still win if the
// controller exits or the user requests Stop while diagnostics are collected.
struct NoObservation {void operator()()const{}};
template<class Snapshot,class Capture,class Observe=NoObservation>
DWORD monitor(HANDLE parent,HANDLE stop,HANDLE pulse,DWORD timeout,Snapshot snapshot,Capture capture,Observe observe={}){
    HANDLE waits[]={parent,stop,pulse};ULONGLONG lastPulse=GetTickCount64();bool observationFailed=false;
    for(;;){
        try{observe();}catch(...){if(!observationFailed){puts("Watchdog runtime observation failed; recovery monitoring remains active");fflush(stdout);observationFailed=true;}}
        DWORD cause=WaitForMultipleObjects(3,waits,FALSE,timeout);
        if(cause==WAIT_OBJECT_0+2){lastPulse=GetTickCount64();continue;}
        if(cause==WAIT_OBJECT_0+1)return cause;
        printf("Watchdog recovery trigger=%s cause=%lu\n",cause==WAIT_TIMEOUT?"heartbeat-timeout":cause==WAIT_OBJECT_0?"controller-exited":"wait-failure",cause);
        auto started=GetTickCount64();milestone("snapshot","begin",started);
        snapshot(cause,started-lastPulse);
        milestone("snapshot","end",started);
        if(cause!=WAIT_TIMEOUT)return cause;
        // Snapshot APIs can themselves be delayed by a system-wide GUI stall.
        // Consume a resumed pulse before starting another diagnostic operation.
        DWORD current=WaitForMultipleObjects(3,waits,FALSE,0);
        if(current==WAIT_TIMEOUT){
            started=GetTickCount64();milestone("capture","begin",started);
            capture();
            milestone("capture","end",started);
            current=WaitForMultipleObjects(3,waits,FALSE,0);
        }
        if(current==WAIT_OBJECT_0+2){
            puts("Watchdog controller resumed during diagnostics; recovery cancelled, monitoring continues");fflush(stdout);
            lastPulse=GetTickCount64();continue;
        }
        return current; // Persistent timeout, explicit Stop, exit, or wait failure.
    }
}
}
