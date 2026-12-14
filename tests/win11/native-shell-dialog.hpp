#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <algorithm>
#include "native-shell-theme.hpp"
#include "native-focus.hpp"
namespace ShellUI {
class Dialog {
    ReturnFocus returnFocus;
    static INT_PTR CALLBACK procedure(HWND h,UINT m,WPARAM w,LPARAM l){
        auto self=reinterpret_cast<Dialog*>(GetWindowLongPtrW(h,DWLP_USER));
        if(m==WM_INITDIALOG){self=reinterpret_cast<Dialog*>(l);self->window=h;SetWindowLongPtrW(h,DWLP_USER,l);self->initialize();self->restyle();return TRUE;}
        if(!self)return FALSE;
        if(m==WM_CTLCOLORDLG||m==WM_CTLCOLORSTATIC||m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX||m==WM_CTLCOLORBTN){auto brush=self->painting.controlColor(m,reinterpret_cast<HDC>(w));if(brush)return reinterpret_cast<INT_PTR>(brush);}
        if(m==WM_NOTIFY&&self->painting.button(reinterpret_cast<NMCUSTOMDRAW*>(l),self->font)){SetWindowLongPtrW(h,DWLP_MSGRESULT,CDRF_SKIPDEFAULT);return TRUE;}
        if(m==WM_MEASUREITEM){auto measure=reinterpret_cast<MEASUREITEMSTRUCT*>(l);if(measure->CtlType==ODT_COMBOBOX){measure->itemHeight=self->px(28);return TRUE;}}
        if(m==WM_DRAWITEM){auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);if(item->CtlType==ODT_COMBOBOX){self->painting.historyItem(*item,self->font);return TRUE;}}
        if(m==WM_COMMAND){if(LOWORD(w)==IDCANCEL){self->close();return TRUE;}return self->command(LOWORD(w),HIWORD(w));}
        if(m==WM_DPICHANGED){auto r=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,r->left,r->top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);self->restyle(HIWORD(w));return TRUE;}
        if(m==WM_CLOSE){self->close();return TRUE;}
        if(m==WM_DISPLAYCHANGE||m==WM_SETTINGCHANGE){keepOnScreen(h);return FALSE;}
        if(m==WM_NCDESTROY){self->window=nullptr;if(self->font)DeleteObject(self->font);self->font=nullptr;self->painting.release();return FALSE;}
        return self->message(m,w,l);
    }
protected:
    virtual DWORD windowStyle()const{return WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|WS_CLIPCHILDREN;}
    virtual DWORD extendedStyle()const{return WS_EX_APPWINDOW|WS_EX_CONTROLPARENT;}
    HWND window=nullptr;HFONT font=nullptr;Painting painting;
    virtual void initialize()=0;
    virtual void layout()=0;
    virtual void styled(){}
    virtual bool command(int,int){return false;}
    virtual INT_PTR message(UINT,WPARAM,LPARAM){return FALSE;}
    HWND control(const wchar_t* type,const wchar_t* caption,int id,DWORD style=0){return CreateWindowExW(0,type,caption,WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);}
    HWND combo(const wchar_t* label,int id,const std::vector<std::wstring>& choices){auto h=control(L"COMBOBOX",label,id,WS_TABSTOP|CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL);for(auto& c:choices)SendMessageW(h,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(c.c_str()));SendMessageW(h,CB_SETCURSEL,0,0);return h;}
    int px(int value)const{return MulDiv(value,painting.dpi,96);}
    void place(int id,int x,int y,int width,int height){SetWindowPos(GetDlgItem(window,id),nullptr,px(x),px(y),px(width),px(height),SWP_NOZORDER|SWP_NOACTIVATE);}
    void size(int width,int height){RECT r={0,0,px(width),px(height)};AdjustWindowRectExForDpi(&r,GetWindowLongW(window,GWL_STYLE),FALSE,GetWindowLongW(window,GWL_EXSTYLE),painting.dpi);SetWindowPos(window,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);}
    void restyle(UINT dpi=0){
        if(!window)return;painting.dpi=dpi?dpi:GetDpiForWindow(window);painting.initialize(window,nullptr);auto& t=painting.theme;
        HFONT next=CreateFontW(-px(t.size),0,0,0,t.weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,t.font.c_str());
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(next),TRUE);wchar_t name[32];GetClassNameW(child,name,32);if(!_wcsicmp(name,L"COMBOBOX")){painting.styleCombo(child);SendMessageW(child,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(24));SendMessageW(child,CB_SETITEMHEIGHT,0,px(28));}}
        if(font)DeleteObject(font);font=next;layout();styled();keepOnScreen(window);RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
    }
public:
    virtual ~Dialog(){close();}
    HWND handle()const{return window;}
    void setTheme(const Theme& t){painting.theme=t;restyle();}
    bool filter(MSG& msg){return window&&IsDialogMessageW(window,&msg);}
    void close(){if(window)returnFocus.close(window);}
    bool show(const wchar_t* title,const RECT* anchor=nullptr){
        bool created=!window;
        if(created)returnFocus.remember();
        if(created){struct Template {DLGTEMPLATE dialog;WORD menu,cls,title;} t={};t.dialog.style=windowStyle();t.dialog.dwExtendedStyle=extendedStyle();t.dialog.cx=400;t.dialog.cy=300;
            if(!CreateDialogIndirectParamW(GetModuleHandleW(nullptr),&t.dialog,nullptr,procedure,reinterpret_cast<LPARAM>(this)))return false;SetWindowTextW(window,title);
            POINT p;GetCursorPos(&p);MONITORINFO mi={sizeof(mi)};GetMonitorInfoW(anchor?MonitorFromRect(anchor,MONITOR_DEFAULTTONEAREST):MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi);RECT r;GetWindowRect(window,&r);int width=r.right-r.left,height=r.bottom-r.top;
            LONG x=anchor?anchor->right-width:mi.rcWork.left+(mi.rcWork.right-mi.rcWork.left-width)/2;
            LONG y=anchor?anchor->bottom+px(8):mi.rcWork.top+(mi.rcWork.bottom-mi.rcWork.top-height)/2;if(anchor&&y+height>mi.rcWork.bottom)y=anchor->top-height-px(8);
            x=(std::max)(mi.rcWork.left,(std::min)(x,mi.rcWork.right-width));y=(std::max)(mi.rcWork.top,(std::min)(y,mi.rcWork.bottom-height));SetWindowPos(window,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);if(created)SetFocus(GetNextDlgTabItem(window,nullptr,FALSE));return true;
    }
};
}
