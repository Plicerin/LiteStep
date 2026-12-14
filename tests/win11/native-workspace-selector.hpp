#pragma once
#include <windows.h>
#include <cstring>
#include <functional>
#include "native-shell-dialog.hpp"
// The existing session supervisor owns the Windows COM bridge. The UI receives
// immutable snapshots and returns a choice against that same GUID list. No COM,
// shell activation or desktop switching runs on the module's window thread.
namespace WorkspaceUI {
constexpr ULONG_PTR Packet=0x4C535753; // LSWS: current GUID, count, GUID[count]
class State {
    std::vector<GUID> ids_;GUID current_={},pending_={};ULONGLONG updated_=0;
public:
    const std::vector<GUID>& ids()const{return ids_;}
    bool available()const{return !ids_.empty()&&GetTickCount64()-updated_<6000;}
    int index()const{for(size_t i=0;i<ids_.size();++i)if(IsEqualGUID(current_,ids_[i]))return int(i);return -1;}
    std::wstring label()const{return available()?L"Desktop "+std::to_wstring(index()+1):L"Desktops";}
    bool choose(GUID id){
        if(!available()||IsEqualGUID(current_,id))return false;
        for(auto& item:ids_)if(IsEqualGUID(item,id)){pending_=id;return true;}
        return false;
    }
    LRESULT apply(const COPYDATASTRUCT* packet){
        if(!packet||packet->dwData!=Packet||!packet->lpData||packet->cbData<20)return 0;
        GUID current={};DWORD count=0;auto bytes=static_cast<const BYTE*>(packet->lpData);
        memcpy(&current,bytes,16);memcpy(&count,bytes+16,4);
        if(count>1024||packet->cbData!=20+count*16)return 0;
        std::vector<GUID> next(count);if(count)memcpy(next.data(),bytes+20,count*16);
        bool found=false;
        for(size_t i=0;i<next.size();++i){
            if(IsEqualGUID(next[i],GUID_NULL))return 0;
            for(size_t j=0;j<i;++j)if(IsEqualGUID(next[i],next[j]))return 0;
            found=found||IsEqualGUID(current,next[i]);
        }
        if(count&&!found)return 0;
        ids_=std::move(next);current_=current;updated_=GetTickCount64();
        LRESULT request=0;
        for(size_t i=0;i<ids_.size();++i)if(IsEqualGUID(ids_[i],pending_)&&!IsEqualGUID(current_,pending_))request=LRESULT(i+1);
        pending_={};return request;
    }
};
inline void wakeSupervisor(){
    HANDLE event=OpenEventW(EVENT_MODIFY_STATE,FALSE,L"Local\\LiteStepWorkspaceSelection");
    if(event){SetEvent(event);CloseHandle(event);}
}
class Dropdown:public ShellUI::Dialog {
    enum {List=301,Status};HWND anchor_=nullptr;State* state_=nullptr;
    std::vector<GUID> shown_;int current_=-1;std::function<void()> wake_;
    static LRESULT CALLBACK listProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
        if(m==WM_KEYDOWN&&w==VK_RETURN){PostMessageW(GetParent(h),WM_COMMAND,IDOK,0);return 0;}
        if(m==WM_LBUTTONUP){
            auto item=SendMessageW(h,LB_ITEMFROMPOINT,0,l);auto result=DefSubclassProc(h,m,w,l);
            if(!HIWORD(item))PostMessageW(GetParent(h),WM_COMMAND,IDOK,0);return result;
        }
        return DefSubclassProc(h,m,w,l);
    }
    void update(){
        bool ready=state_&&state_->available();
        auto next=ready?state_->ids():std::vector<GUID>{};int index=ready?state_->index():-1;
        bool same=next.size()==shown_.size()&&(next.empty()||!memcmp(next.data(),shown_.data(),next.size()*sizeof(GUID)));
        EnableWindow(GetDlgItem(window,List),ready);
        if(same&&index==current_)return;
        // A switch made elsewhere dismisses the old desktop's popup. Never
        // foreground an old popup and accidentally switch the user back.
        if(current_>=0&&index!=current_){close();return;}
        shown_=std::move(next);current_=index;
        HWND list=GetDlgItem(window,List);SendMessageW(list,LB_RESETCONTENT,0,0);
        for(size_t i=0;i<shown_.size();++i){auto label=L"Desktop "+std::to_wstring(i+1)+(int(i)==current_?L"   (current)":L"");SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));}
        SendMessageW(list,LB_SETCURSEL,current_,0);
        SetDlgItemTextW(window,Status,ready?L"Choose a desktop":L"Windows workspaces unavailable. Try again shortly.");
        EnableWindow(list,ready);
        if(font){layout();ShellUI::keepOnScreen(window);}
    }
    void select(){
        int index=int(SendDlgItemMessageW(window,List,LB_GETCURSEL,0,0));
        bool queued=index>=0&&size_t(index)<shown_.size()&&state_->choose(shown_[index]);
        close();if(queued&&wake_)wake_();
    }
protected:
    DWORD windowStyle()const override{return WS_POPUP|WS_BORDER|WS_CLIPCHILDREN;}
    DWORD extendedStyle()const override{return WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT;}
    void initialize()override{
        control(L"STATIC",L"Windows workspaces unavailable. Try again shortly.",Status,SS_NOPREFIX);
        auto list=control(L"LISTBOX",L"Windows desktops",List,WS_TABSTOP|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS);
        SetWindowSubclass(list,listProc,1,0);
        SendMessageW(window,DM_SETDEFID,IDOK,0);SetTimer(window,1,250,nullptr);update();
    }
    void layout()override{
        int rows=(std::max)(2,(std::min)(8,int(shown_.size())));size(244,52+rows*32);
        place(Status,12,8,220,36);place(List,6,46,232,rows*32);SendDlgItemMessageW(window,List,LB_SETITEMHEIGHT,0,px(32));
    }
    bool command(int id,int code)override{
        if(id==IDOK){select();return true;}
        return false;
    }
    INT_PTR message(UINT message,WPARAM w,LPARAM l)override{
        if(message==WM_TIMER&&w==1){update();return TRUE;}
        if(message==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE&&reinterpret_cast<HWND>(l)!=anchor_){close();return TRUE;}
        if(message==WM_DRAWITEM){
            auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);if(item->CtlID!=List||item->itemID==UINT(-1))return FALSE;
            auto r=item->rcItem;auto& t=painting.theme;bool selected=(item->itemState&ODS_SELECTED)!=0;
            SetDCBrushColor(item->hDC,selected?t.hover:t.background);FillRect(item->hDC,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            wchar_t text[100]={};SendMessageW(item->hwndItem,LB_GETTEXT,item->itemID,reinterpret_cast<LPARAM>(text));
            auto old=SelectObject(item->hDC,font);SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,t.text);
            r.left+=px(30);DrawTextW(item->hDC,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);SelectObject(item->hDC,old);
            if(int(item->itemID)==current_){
                HPEN pen=CreatePen(PS_SOLID,px(2),t.text);auto previous=SelectObject(item->hDC,pen);int y=(r.top+r.bottom)/2;
                MoveToEx(item->hDC,px(9),y,nullptr);LineTo(item->hDC,px(13),y+px(4));LineTo(item->hDC,px(21),y-px(5));SelectObject(item->hDC,previous);DeleteObject(pen);
            }
            if(item->itemState&ODS_FOCUS)DrawFocusRect(item->hDC,&item->rcItem);return TRUE;
        }
        return FALSE;
    }
public:
    void bind(State& state,std::function<void()> wake){state_=&state;wake_=std::move(wake);}
    void toggle(HWND anchor){
        if(window){close();return;}
        // Explicit opens bypass a background retry delay. No COM on this thread.
        if(state_&&!state_->available()&&wake_)wake_();
        anchor_=anchor;shown_.clear();current_=-1;RECT r={};GetWindowRect(anchor,&r);show(L"Workspaces - LiteStep",&r);
    }
};
}
