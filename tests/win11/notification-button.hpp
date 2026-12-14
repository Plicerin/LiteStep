#pragma once
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <commctrl.h>
#include <string>
#include "native-shell-theme.hpp"
namespace Notifications {
class Button {
    HWND window_=nullptr,tooltip_=nullptr;int width_=0;bool hover_=false,pressed_=false;
    ShellUI::Theme theme_;void(*request_)(HWND,bool)=nullptr;
    std::wstring glyph_=L"\xE7F4",title_=L"Notifications (Win+N)",tip_=L"Notifications (Win+N)\nRight-click for notification settings";
    void paint(HDC dc){
        RECT r={};GetClientRect(window_,&r);SetDCBrushColor(dc,hover_||pressed_?theme_.hover:theme_.input);
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        // Rasterize the Windows bell glyph at the destination DPI; no bitmap scaling.
        int dpi=GetDpiForWindow(window_);HFONT font=CreateFontW(-MulDiv(18,dpi,96),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe Fluent Icons");
        auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,theme_.text);
        DrawTextW(dc,glyph_.c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        SelectObject(dc,old);DeleteObject(font);
        if(GetFocus()==window_){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}
    }
    static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
        auto self=reinterpret_cast<Button*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(m==WM_NCCREATE){self=static_cast<Button*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);self->window_=w;SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        if(!self)return DefWindowProcW(w,m,a,b);
        switch(m){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{PAINTSTRUCT p;HDC dc=BeginPaint(w,&p);self->paint(dc);EndPaint(w,&p);return 0;}
        case WM_MOUSEMOVE:if(!self->hover_){self->hover_=true;TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);InvalidateRect(w,nullptr,FALSE);}return 0;
        case WM_MOUSELEAVE:self->hover_=false;InvalidateRect(w,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:self->pressed_=true;SetCapture(w);SetFocus(w);InvalidateRect(w,nullptr,FALSE);return 0;
        case WM_LBUTTONUP:{bool pressed=self->pressed_;self->pressed_=false;ReleaseCapture();InvalidateRect(w,nullptr,FALSE);POINT p={GET_X_LPARAM(b),GET_Y_LPARAM(b)};RECT r;GetClientRect(w,&r);if(pressed&&PtInRect(&r,p)&&self->request_)self->request_(w,false);return 0;}
        case WM_CAPTURECHANGED:self->pressed_=false;InvalidateRect(w,nullptr,FALSE);return 0;
        case WM_KEYDOWN:if((a==VK_SPACE||a==VK_RETURN)&&self->request_){self->request_(w,false);return 0;}break;
        case WM_CONTEXTMENU:if(self->request_)self->request_(w,true);return 0;
        case WM_SETFOCUS:case WM_KILLFOCUS:InvalidateRect(w,nullptr,FALSE);return 0;
        case WM_CLOSE:return 0;
        case WM_NCDESTROY:self->window_=nullptr;break;
        }
        return DefWindowProcW(w,m,a,b);
    }
public:
    ~Button(){if(IsWindow(window_))DestroyWindow(window_);}
    HWND handle()const{return window_;}
    bool enabled()const{return width_>0;}
    void identity(const wchar_t* title,const wchar_t* glyph,const std::wstring& tip){
        if(title_==title&&glyph_==glyph&&tip_==tip)return;
        title_=title;glyph_=glyph;tip_=tip;
        if(window_){SetWindowTextW(window_,title_.c_str());InvalidateRect(window_,nullptr,FALSE);}
        if(tooltip_){TOOLINFOW info={sizeof(info)};info.hwnd=window_;info.uId=reinterpret_cast<UINT_PTR>(window_);info.lpszText=const_cast<wchar_t*>(tip_.c_str());SendMessageW(tooltip_,TTM_UPDATETIPTEXTW,0,reinterpret_cast<LPARAM>(&info));}
    }
    void configure(ShellUI::Theme const& theme,int width,void(*request)(HWND,bool)){
        theme_=theme;width_=(std::max)(0,(std::min)(512,width));request_=request;if(window_)InvalidateRect(window_,nullptr,FALSE);
    }
    bool sync(HWND clock,bool visible,HWND tray=nullptr,int trayIconSize=0){
        if(!width_||!IsWindow(clock)||!visible){if(window_)ShowWindow(window_,SW_HIDE);return false;}
        if(!window_){
            WNDCLASSW cls={};cls.lpfnWndProc=proc;cls.hInstance=GetModuleHandleW(nullptr);cls.hCursor=LoadCursorW(nullptr,IDC_HAND);cls.lpszClassName=L"LiteStepNotificationButton";RegisterClassW(&cls);
            // Match legacy companions' initial band. Shared synchronization
            // lowers normal-layer themes before the next frame and hides this
            // window whenever the taskbar yields to fullscreen applications.
            window_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,cls.lpszClassName,title_.c_str(),WS_POPUP|WS_TABSTOP,0,0,1,1,nullptr,nullptr,cls.hInstance,this);
            if(!window_)return false;
            tooltip_=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,window_,nullptr,cls.hInstance,nullptr);
            TOOLINFOW info={sizeof(info)};info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;info.hwnd=window_;info.uId=reinterpret_cast<UINT_PTR>(window_);info.lpszText=const_cast<wchar_t*>(tip_.c_str());SendMessageW(tooltip_,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
        }
        RECT clockRect={},current={};GetWindowRect(clock,&clockRect);GetWindowRect(window_,&current);
        RECT target={clockRect.left-width_,clockRect.top,clockRect.left,clockRect.bottom};
        // The overflow arrow can end before the tray's reserved right edge.
        // Center in the actual gap, rather than hugging the clock's left edge.
        auto more=reinterpret_cast<LPARAM>(GetPropW(tray,L"LiteStep.TrayMorePoint"));
        if(more&&IsWindow(tray)&&trayIconSize>0){
            POINT point={GET_X_LPARAM(more),GET_Y_LPARAM(more)};RECT client={};GetClientRect(tray,&client);
            if(PtInRect(&client,point)&&ClientToScreen(tray,&point)){
                LONG arrowRight=point.x+(trayIconSize+1)/2;
                if(arrowRight<clockRect.left&&point.y>=clockRect.top&&point.y<clockRect.bottom){
                    LONG gap=clockRect.left-arrowRight,buttonWidth=(std::min)(LONG(width_),gap);
                    target.left=arrowRight+(gap-buttonWidth)/2;target.right=target.left+buttonWidth;
                }
            }
        }
        if(!EqualRect(&current,&target))SetWindowPos(window_,nullptr,target.left,target.top,target.right-target.left,target.bottom-target.top,SWP_NOZORDER|SWP_NOACTIVATE);
        return true;
    }
};
}
