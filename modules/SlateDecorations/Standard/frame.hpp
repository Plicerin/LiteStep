#pragma once
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <array>
#include "../theme-renderer.hpp"

// UI-thread adapter for a profiled, conventional Win32 non-client frame.
// It never changes NCCALCSIZE, child positions, styles, menus or client painting.
// The caller must supply the profile's known original DWM rendering policy.
// Unknown/custom chrome must not be treated as a standard frame by inference.
namespace StandardDecoration {
inline void fill(HDC dc,RECT r,COLORREF color){SetDCBrushColor(dc,color);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));}
class Frame {
    HWND window=nullptr;HANDLE owner=nullptr;DWORD thread=0;
    DecorationTheme::Theme theme,artwork;DWMNCRENDERINGPOLICY original{};
    UINT_PTR timer=0;HFONT font=nullptr;ULONG_PTR graphicsToken=0;
    bool active=false,painting=false,detaching=false,policyChanged=false;
    bool destroyed=false,externalOperation=false;unsigned callbacks=0;
    struct Operation {
        Frame* frame;bool previous;explicit Operation(Frame* f):frame(f),previous(f->externalOperation){f->externalOperation=true;}
        ~Operation(){frame->externalOperation=previous;}
    };
    struct Callback {
        Frame* frame;explicit Callback(Frame* f):frame(f){++f->callbacks;}
        ~Callback(){if(--frame->callbacks==0&&frame->destroyed&&!frame->painting&&!frame->externalOperation)delete frame;}
    };
    int hover=-1,pressed=-1;UINT dpi=96;
    static constexpr UINT_PTR subclassId=0x53544631;
    static inline thread_local std::array<Frame*,16> frames{};
    struct Geometry {RECT whole{},client{},title{},menu{};bool hasMenu=false;};
    Geometry geometry()const{
        Geometry g;RECT screen{};GetWindowRect(window,&screen);g.whole={0,0,screen.right-screen.left,screen.bottom-screen.top};
        GetClientRect(window,&g.client);MapWindowPoints(window,nullptr,(POINT*)&g.client,2);OffsetRect(&g.client,-screen.left,-screen.top);
        LONG bottom=g.client.top;
        MENUBARINFO bar{sizeof(bar)};
        if(GetMenu(window)&&GetMenuBarInfo(window,OBJID_MENU,0,&bar)){
            g.menu=bar.rcBar;OffsetRect(&g.menu,-screen.left,-screen.top);g.hasMenu=true;bottom=g.menu.top;
        }
        g.title={0,0,g.whole.right,(std::max)(0L,bottom)};return g;
    }
    int px(int n)const{return MulDiv(n,dpi,96);}
    RECT button(const Geometry& g,int i)const{return DecorationTheme::buttonRect(theme,g.whole,i,dpi,g.title.bottom);}
    int part(POINT p)const{auto g=geometry();for(int i=0;i<3;++i){auto r=button(g,i);if(PtInRect(&r,p))return i;}return -1;}
    bool enabled(int i)const{
        auto style=GetWindowLongPtrW(window,GWL_STYLE);if(!IsWindowEnabled(window))return false;
        if(i==0)return (style&WS_MINIMIZEBOX)!=0;if(i==1)return (style&WS_MAXIMIZEBOX)!=0;
        auto state=GetMenuState(GetSystemMenu(window,FALSE),SC_CLOSE,MF_BYCOMMAND);
        return (style&WS_SYSMENU)&&state!=UINT(-1)&&!(state&(MF_DISABLED|MF_GRAYED));
    }
    void invalidate(){if(window&&!detaching)RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_NOCHILDREN);}
    void updateFont(){if(font)DeleteObject(font);font=CreateFontW(-px(13),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");}
    void paint(HDC supplied=nullptr){
        if(painting||detaching||!window||IsIconic(window))return;painting=true;
        Callback scope(this);HWND paintedWindow=window;
        HDC dc=supplied?supplied:GetWindowDC(window);if(!dc){painting=false;return;}
        int saved=SaveDC(dc);auto g=geometry();
        // Draw only our title and outer strips. Client, scrollbars and native
        // menu remain the application's responsibility.
        ExcludeClipRect(dc,g.client.left,g.title.bottom,g.client.right,g.client.bottom);
        auto title=active?theme.title:DecorationRaster::mix(theme.title,theme.inactive,theme.inactiveMix);
        fill(dc,{0,g.title.bottom,g.client.left,g.whole.bottom},title);
        fill(dc,{g.client.right,g.title.bottom,g.whole.right,g.whole.bottom},title);
        fill(dc,{0,g.client.bottom,g.whole.right,g.whole.bottom},title);
        HDC buffer=CreateCompatibleDC(dc);HBITMAP bitmap=buffer?CreateCompatibleBitmap(dc,g.whole.right,(std::max)(1L,g.title.bottom)):nullptr;
        {
            HDC surface=buffer&&bitmap?buffer:dc;auto old=buffer&&bitmap?SelectObject(buffer,bitmap):nullptr;fill(surface,g.title,title);
            auto border=DecorationRaster::mix(title,theme.highlight,60);
            fill(surface,{0,0,g.whole.right,1},border);fill(surface,{0,0,1,g.title.bottom},border);fill(surface,{g.whole.right-1,0,g.whole.right,g.title.bottom},border);
            fill(surface,{0,g.title.bottom-1,g.whole.right,g.title.bottom},theme.shadow);
            auto icon=(HICON)GetClassLongPtrW(window,GCLP_HICONSM);
            if(icon)DrawIconEx(surface,px(10),(g.title.bottom-px(16))/2,icon,px(16),px(16),0,nullptr,DI_NORMAL);
            wchar_t text[512]{};GetWindowTextW(window,text,512);RECT label{px(32),0,button(g,0).left-px(8),g.title.bottom};
            auto oldFont=font?SelectObject(surface,font):nullptr;SetBkMode(surface,TRANSPARENT);SetTextColor(surface,theme.ink[0]);
            DrawTextW(surface,text,-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);if(oldFont)SelectObject(surface,oldFont);
            artwork.title=title;
            for(int i=0;i<3;++i){auto rect=button(g,i);if(!DecorationRaster::draw(artwork,surface,rect,i,pressed==i&&hover==i,hover==i,!enabled(i),active,IsZoomed(window)!=FALSE,dpi)){
                DrawFrameControl(surface,&rect,DFC_CAPTION,i==0?DFCS_CAPTIONMIN:i==1?DFCS_CAPTIONMAX:DFCS_CAPTIONCLOSE);
            }}
            if(old){BitBlt(dc,0,0,g.whole.right,g.title.bottom,buffer,0,0,SRCCOPY);SelectObject(buffer,old);}
        }
        if(bitmap)DeleteObject(bitmap);if(buffer)DeleteDC(buffer);
        auto border=DecorationRaster::mix(title,theme.highlight,60);
        fill(dc,{0,g.title.bottom,1,g.whole.bottom},border);fill(dc,{g.whole.right-1,g.title.bottom,g.whole.right,g.whole.bottom},border);fill(dc,{0,g.whole.bottom-1,g.whole.right,g.whole.bottom},border);
        if(saved)RestoreDC(dc,saved);if(!supplied)ReleaseDC(paintedWindow,dc);painting=false;
    }
    static void CALLBACK leaseTimer(HWND,UINT,UINT_PTR id,DWORD){
        auto found=std::find_if(frames.begin(),frames.end(),[&](Frame* f){return f&&f->timer==id;});if(found==frames.end())return;
        auto frame=*found;if(WaitForSingleObject(frame->owner,0)!=WAIT_TIMEOUT&&frame->detach())delete frame;
    }
    void resources(){
        if(timer){KillTimer(nullptr,timer);timer=0;}for(auto& frame:frames)if(frame==this)frame=nullptr;
        if(owner){CloseHandle(owner);owner=nullptr;}if(font){DeleteObject(font);font=nullptr;}
        if(graphicsToken){Gdiplus::GdiplusShutdown(graphicsToken);graphicsToken=0;}
    }
    static LRESULT CALLBACK procedure(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR data){
        auto f=(Frame*)data;
        Callback scope(f);
        if(m==WM_NCDESTROY){RemoveWindowSubclass(w,procedure,subclassId);f->window=nullptr;f->destroyed=true;return DefSubclassProc(w,m,a,b);}
        if(f->detaching)return DefSubclassProc(w,m,a,b);
        if(m==WM_NCPAINT&&!IsIconic(w)){
            // Let Windows draw the native menu only. No native caption is drawn
            // underneath the themed caption. The region uses window coordinates.
            auto g=f->geometry();if(g.hasMenu){HRGN region=CreateRectRgn(g.menu.left,g.menu.top,g.menu.right,g.menu.bottom);if(region){DefSubclassProc(w,m,(WPARAM)region,b);DeleteObject(region);}}
            if(get(w)==f)f->paint();return 0;
        }
        if(m==WM_NCACTIVATE&&!IsIconic(w)){f->active=a!=FALSE;auto result=DefSubclassProc(w,m,a,-1);if(get(w)==f)f->paint();return result;}
        if(m==WM_NCHITTEST){
            RECT bounds{};GetWindowRect(w,&bounds);POINT p{GET_X_LPARAM(b)-bounds.left,GET_Y_LPARAM(b)-bounds.top};int i=f->part(p);
            if(i>=0)return i==0?HTMINBUTTON:i==1?HTMAXBUTTON:HTCLOSE;
            auto result=DefSubclassProc(w,m,a,b);if(result==HTMINBUTTON||result==HTMAXBUTTON||result==HTCLOSE)return HTCAPTION;return result;
        }
        if(m==WM_NCMOUSEMOVE||m==WM_MOUSEMOVE){
            POINT p{GET_X_LPARAM(b),GET_Y_LPARAM(b)};if(m==WM_MOUSEMOVE)ClientToScreen(w,&p);RECT bounds{};GetWindowRect(w,&bounds);p.x-=bounds.left;p.y-=bounds.top;
            int i=f->part(p);if(f->hover!=i){f->hover=i;f->paint();}
            if(m==WM_NCMOUSEMOVE){TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE|TME_NONCLIENT,w,0};TrackMouseEvent(&track);if(i>=0)return 0;}
            if(f->pressed>=0)return 0;
        }
        if(m==WM_NCMOUSELEAVE){f->hover=-1;f->paint();return 0;}
        if(m==WM_NCLBUTTONDOWN||m==WM_NCLBUTTONDBLCLK){
            RECT bounds{};GetWindowRect(w,&bounds);int i=f->part({GET_X_LPARAM(b)-bounds.left,GET_Y_LPARAM(b)-bounds.top});
            if(i>=0){if(f->enabled(i)){f->pressed=f->hover=i;SetCapture(w);f->paint();}return 0;}
        }
        if(m==WM_LBUTTONUP&&f->pressed>=0){
            int selected=f->pressed;POINT p{GET_X_LPARAM(b),GET_Y_LPARAM(b)};ClientToScreen(w,&p);RECT r{};GetWindowRect(w,&r);p.x-=r.left;p.y-=r.top;
            bool execute=f->part(p)==selected&&f->enabled(selected);f->pressed=-1;if(GetCapture()==w)ReleaseCapture();f->paint();
            if(execute)PostMessageW(w,WM_SYSCOMMAND,selected==0?SC_MINIMIZE:selected==1?(IsZoomed(w)?SC_RESTORE:SC_MAXIMIZE):SC_CLOSE,0);return 0;
        }
        if(m==WM_CANCELMODE||m==WM_CAPTURECHANGED){f->pressed=-1;f->hover=-1;f->paint();}
        if(m==WM_PRINT){auto result=DefSubclassProc(w,m,a,b);if((b&PRF_NONCLIENT)&&get(w)==f)f->paint((HDC)a);return result;}
        auto result=DefSubclassProc(w,m,a,b);
        if(get(w)!=f)return result; // The application's procedure may destroy its window.
        if(m==WM_DPICHANGED){f->dpi=GetDpiForWindow(w);f->updateFont();}
        if(m==WM_WINDOWPOSCHANGED||m==WM_SETTEXT||m==WM_ENABLE||m==WM_STYLECHANGED||m==WM_DPICHANGED||m==WM_THEMECHANGED)f->paint();
        return result;
    }
public:
    ~Frame(){resources();}
    static Frame* get(HWND w){DWORD_PTR data=0;return GetWindowSubclass(w,procedure,subclassId,&data)?(Frame*)data:nullptr;}
    bool attach(HWND w,const DecorationTheme::Theme& design,HANDLE controller,DWMNCRENDERINGPOLICY knownPolicy,int failureStep=0){
        Operation operation(this);
        DWORD pid=0;thread=GetWindowThreadProcessId(w,&pid);
        if(thread!=GetCurrentThreadId()||pid!=GetCurrentProcessId()||get(w)||!controller)return false;
        auto style=GetWindowLongPtrW(w,GWL_STYLE),ex=GetWindowLongPtrW(w,GWL_EXSTYLE);
        if(GetAncestor(w,GA_ROOT)!=w||(style&WS_CAPTION)!=WS_CAPTION||(style&WS_CHILD)||(ex&(WS_EX_LAYERED|WS_EX_TOOLWINDOW))||GetWindow(w,GW_OWNER)||(GetClassLongPtrW(w,GCL_STYLE)&(CS_OWNDC|CS_CLASSDC|CS_PARENTDC)))return false;
        auto slot=std::find(frames.begin(),frames.end(),nullptr);if(slot==frames.end())return false;
        theme=design;artwork=design;window=w;original=knownPolicy;dpi=GetDpiForWindow(w);if(!dpi)dpi=96;
        auto g=geometry();if(g.title.bottom<px(theme.height)||g.whole.right<px(3*(theme.width+theme.gap)+80)){window=nullptr;return false;}
        if(!DuplicateHandle(GetCurrentProcess(),controller,GetCurrentProcess(),&owner,SYNCHRONIZE,FALSE,0)){window=nullptr;return false;}
        Gdiplus::GdiplusStartupInput input;if(Gdiplus::GdiplusStartup(&graphicsToken,&input,nullptr)!=Gdiplus::Ok){window=nullptr;resources();return false;}
        updateFont();if(failureStep==1||!SetWindowSubclass(w,procedure,subclassId,(DWORD_PTR)this)){window=nullptr;resources();return false;}
        DWMNCRENDERINGPOLICY disabled=DWMNCRP_DISABLED;
        if(FAILED(DwmSetWindowAttribute(w,DWMWA_NCRENDERING_POLICY,&disabled,sizeof(disabled)))){RemoveWindowSubclass(w,procedure,subclassId);window=nullptr;resources();return false;}policyChanged=true;
        if(!window)return false;
        timer=failureStep==2?0:SetTimer(nullptr,0,200,leaseTimer);if(!timer){detach();return false;}
        *slot=this;active=GetActiveWindow()==w;invalidate();paint();return window!=nullptr;
    }
    bool detach(){
        if(callbacks||painting)return false;
        if(!window){resources();return true;}if(thread!=GetCurrentThreadId()||pressed>=0)return false;
        Operation operation(this);
        detaching=true;
        if(policyChanged&&FAILED(DwmSetWindowAttribute(window,DWMWA_NCRENDERING_POLICY,&original,sizeof(original)))){detaching=false;return false;}policyChanged=false;
        if(!window){resources();return true;}
        if(!RemoveWindowSubclass(window,procedure,subclassId)){detaching=false;return false;}
        auto w=window;window=nullptr;resources();RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_NOCHILDREN);return true;
    }
};
}
