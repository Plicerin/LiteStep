#pragma once
#include <windows.h>
namespace nVWM {
class IWorkspaceManager {
public:
    virtual ~IWorkspaceManager()=default;
    virtual bool validDesktop(int)const=0;
    virtual int active()const=0;
    virtual int desktops()const=0;
    virtual bool enroll(HWND,int)=0;
    virtual bool switchTo(int)=0;
    virtual bool move(HWND,int)=0;
    virtual bool pin(HWND,bool)=0;
    virtual int assigned(HWND)=0;
    virtual bool pinned(HWND)=0;
    virtual void gather()=0;
    virtual void release()=0;
    virtual bool releaseOne(HWND){return false;}
    virtual void tick(){}
    virtual bool healthy()const{return true;}
    virtual DWORD helperPid()const{return 0;}
};
}
