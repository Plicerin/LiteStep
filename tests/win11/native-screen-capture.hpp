#pragma once
#include <windows.h>
#include <windowsx.h>
#include <algorithm>
#include <functional>
#include <cstring>
#include <shellscalingapi.h>
#include "native-capture-bar.hpp"
#include "native-capture-result.hpp"
#pragma comment(lib,"shcore.lib")
namespace ScreenCapture {
// Cancel, focus loss and display changes discard the in-memory snapshot.
// A completed selection copies pixels and hands the selected PNG to Snipping Tool.
// The local result window is reserved for recovery after a failed handoff.
class Selector {
    HWND window=nullptr,previous=nullptr;HBITMAP snapshot=nullptr,dimmed=nullptr;
    RECT bounds={};POINT first={},last={};bool selecting=false,closing=false;
    ShellUI::Theme theme;CaptureBar bar;
    CaptureResult result;
    bool dragging=false,barPointer=false;
    std::function<bool(HGLOBAL)> publish;
    static RECT selection(POINT a,POINT b){return {(std::min)(a.x,b.x),(std::min)(a.y,b.y),(std::max)(a.x,b.x),(std::max)(a.y,b.y)};}
    POINT bounded(POINT p)const{return {(std::max)(0L,(std::min)(bounds.right-bounds.left,p.x)),(std::max)(0L,(std::min)(bounds.bottom-bounds.top,p.y))};}
    static HBITMAP bitmap(int width,int height,void** pixels){BITMAPINFO i={};i.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);i.bmiHeader.biWidth=width;i.bmiHeader.biHeight=-height;i.bmiHeader.biPlanes=1;i.bmiHeader.biBitCount=32;return CreateDIBSection(nullptr,&i,DIB_RGB_COLORS,pixels,nullptr,0);}
    bool barVisible()const{RECT r=selection(first,last);return !dragging&&(bar.expanded||!selecting||r.right==r.left||r.bottom==r.top);}
    bool overBar(POINT p)const{return barVisible()&&PtInRect(&bar.frame,p);}
    void render(HDC dc){
        HDC source=CreateCompatibleDC(dc);auto old=SelectObject(source,dimmed);
        BitBlt(dc,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,source,0,0,SRCCOPY);
        RECT r=selection(first,last);
        if(selecting){SelectObject(source,snapshot);BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,source,r.left,r.top,SRCCOPY);HPEN pen=CreatePen(PS_SOLID,2,bar.theme.hover);auto previousPen=SelectObject(dc,pen);auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));Rectangle(dc,r.left,r.top,r.right,r.bottom);SelectObject(dc,brush);SelectObject(dc,previousPen);DeleteObject(pen);}
        if(barVisible())bar.draw(dc);
        SelectObject(source,old);DeleteDC(source);
    }
    void paint(){
        PAINTSTRUCT p;HDC dc=BeginPaint(window,&p);render(dc);EndPaint(window,&p);
    }
    void finish(){
        RECT r=selection(first,last);if(r.right<=r.left||r.bottom<=r.top)return;
        HGLOBAL dib=crop(snapshot,r);bool ok=false;
        if(dib&&!publish){auto data=CaptureImage::read(dib);GlobalFree(dib);dib=nullptr;
            if(!data.empty()){ok=CaptureImage::copy(window,data);close();if(!result.present(std::move(data),ok,theme))MessageBoxW(nullptr,ok?L"Screenshot copied to clipboard. It could not be sent to Snipping Tool.":L"The screenshot could not be prepared and the clipboard is busy. Please capture again.",L"LiteStep capture",MB_OK|MB_ICONINFORMATION);return;}}
        if(dib){ok=publish(dib);GlobalFree(dib);}
        if(!ok){MessageBoxW(window,L"The selection could not be copied. The clipboard may be busy. Press Enter to retry, or Escape to cancel.",L"LiteStep capture",MB_OK|MB_ICONERROR);return;}
        close();
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        auto self=reinterpret_cast<Selector*>(GetWindowLongPtrW(h,GWLP_USERDATA));if(m==WM_NCCREATE){self=static_cast<Selector*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}if(!self)return DefWindowProcW(h,m,w,l);
        switch(m){
        case WM_PAINT:self->paint();return 0;
        case WM_PRINTCLIENT:self->render(reinterpret_cast<HDC>(w));return 0;
        case WM_ERASEBKGND:return 1;
        case WM_SETCURSOR:{POINT p;GetCursorPos(&p);ScreenToClient(h,&p);SetCursor(LoadCursorW(nullptr,self->overBar(p)?IDC_ARROW:IDC_CROSS));return TRUE;}
        case WM_LBUTTONDOWN:{POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};self->barPointer=self->overBar(p);
            if(self->barPointer)self->bar.pressed=PtInRect(&self->bar.helpButton,p)!=FALSE;
            else{self->first=self->last=self->bounded(p);self->selecting=true;self->dragging=true;self->bar.expanded=false;self->bar.arrange();}
            SetCapture(h);InvalidateRect(h,nullptr,FALSE);return 0;}
        case WM_MOUSEMOVE:{POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            bool hot=self->barVisible()&&PtInRect(&self->bar.helpButton,p);if(hot!=self->bar.hot){self->bar.hot=hot;InvalidateRect(h,&self->bar.frame,FALSE);}
            TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);
            if(GetCapture()==h&&self->dragging){self->last=self->bounded(p);InvalidateRect(h,nullptr,FALSE);}return 0;}
        case WM_MOUSELEAVE:self->bar.hot=false;InvalidateRect(h,&self->bar.frame,FALSE);return 0;
        case WM_LBUTTONUP:if(GetCapture()==h){POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};bool onBar=self->barPointer;
            bool toggle=onBar&&self->bar.pressed&&PtInRect(&self->bar.helpButton,p);self->barPointer=self->bar.pressed=self->dragging=false;ReleaseCapture();
            if(toggle)self->bar.toggle();if(!onBar){self->last=self->bounded(p);self->finish();}if(self->window)InvalidateRect(h,nullptr,FALSE);}return 0;
        case WM_CAPTURECHANGED:self->barPointer=self->bar.pressed=self->dragging=false;InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_KEYDOWN:{if(w==VK_ESCAPE){self->close();return 0;}if(w==VK_F1){self->bar.toggle();InvalidateRect(h,nullptr,FALSE);return 0;}if(w==VK_RETURN){self->finish();return 0;}if(w==VK_SPACE){self->first=self->last;self->selecting=true;}
            int step=(GetKeyState(VK_SHIFT)&0x8000)?10:1;if(w==VK_LEFT)self->last.x-=step;if(w==VK_RIGHT)self->last.x+=step;if(w==VK_UP)self->last.y-=step;if(w==VK_DOWN)self->last.y+=step;self->last=self->bounded(self->last);InvalidateRect(h,nullptr,FALSE);return 0;}
        case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE&&!self->closing&&GetWindow(reinterpret_cast<HWND>(l),GW_OWNER)!=h)self->close(false);return 0;
        case WM_DISPLAYCHANGE:case WM_DPICHANGED:case WM_CLOSE:self->close();return 0;
        case WM_NCDESTROY:self->window=nullptr;SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
        }return DefWindowProcW(h,m,w,l);
    }
public:
    ~Selector(){shutdown();}
    HWND handle()const{return window;}
    void setTheme(const ShellUI::Theme& value){theme=value;}
    void setEditor(std::function<void(const std::wstring&,UINT_PTR)> callback){result.setEditor(std::move(callback));}
    void editorFinished(UINT_PTR token,HRESULT hr){result.editorFinished(token,hr);}
    bool filter(MSG& msg){return result.filter(msg);}
    void shutdown(){close(false);result.close();}
    const CaptureBar& captureBar()const{return bar;}
    static HGLOBAL crop(HBITMAP image,RECT r){
        BITMAP bm={};if(!GetObjectW(image,sizeof(bm),&bm)||r.left<0||r.top<0||r.right>bm.bmWidth||r.bottom>bm.bmHeight||r.right<=r.left||r.bottom<=r.top)return nullptr;
        int width=r.right-r.left,height=r.bottom-r.top;void* pixels=nullptr;HBITMAP part=bitmap(width,height,&pixels);if(!part)return nullptr;
        HDC source=CreateCompatibleDC(nullptr),target=CreateCompatibleDC(nullptr);auto a=SelectObject(source,image),b=SelectObject(target,part);BOOL ok=BitBlt(target,0,0,width,height,source,r.left,r.top,SRCCOPY);GdiFlush();
        SIZE_T bytes=SIZE_T(width)*height*4;HGLOBAL result=ok?GlobalAlloc(GMEM_MOVEABLE,sizeof(BITMAPINFOHEADER)+bytes):nullptr;
        if(result){auto data=static_cast<BYTE*>(GlobalLock(result));if(data){BITMAPINFOHEADER header={};header.biSize=sizeof(header);header.biWidth=width;header.biHeight=-height;header.biPlanes=1;header.biBitCount=32;header.biSizeImage=DWORD(bytes);memcpy(data,&header,sizeof(header));memcpy(data+sizeof(header),pixels,bytes);GlobalUnlock(result);}else{GlobalFree(result);result=nullptr;}}
        SelectObject(source,a);SelectObject(target,b);DeleteDC(source);DeleteDC(target);DeleteObject(part);return result;
    }
    bool open(HBITMAP fixture=nullptr,const RECT* fixtureBounds=nullptr,std::function<bool(HGLOBAL)> sink={}){
        if(window){SetForegroundWindow(window);return true;}result.close();previous=GetForegroundWindow();publish=sink;
        bounds=fixtureBounds?*fixtureBounds:RECT{GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),0,0};
        if(!fixtureBounds){bounds.right=bounds.left+GetSystemMetrics(SM_CXVIRTUALSCREEN);bounds.bottom=bounds.top+GetSystemMetrics(SM_CYVIRTUALSCREEN);}
        int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;if(width<=0||height<=0||SIZE_T(width)*height>128*1024*1024)return false;
        void *raw=nullptr,*dark=nullptr;snapshot=bitmap(width,height,&raw);dimmed=bitmap(width,height,&dark);if(!snapshot||!dimmed){close(false);return false;}
        HDC source=fixture?CreateCompatibleDC(nullptr):GetDC(nullptr),target=CreateCompatibleDC(nullptr);HGDIOBJ sourceOld=fixture?SelectObject(source,fixture):nullptr;auto targetOld=SelectObject(target,snapshot);
        BOOL copied=BitBlt(target,0,0,width,height,source,fixture?0:bounds.left,fixture?0:bounds.top,SRCCOPY|CAPTUREBLT);GdiFlush();SelectObject(target,targetOld);DeleteDC(target);if(fixture){SelectObject(source,sourceOld);DeleteDC(source);}else ReleaseDC(nullptr,source);if(!copied){close(false);return false;}
        auto src=static_cast<BYTE*>(raw),dst=static_cast<BYTE*>(dark);for(SIZE_T i=0;i<SIZE_T(width)*height*4;i+=4){for(int c=0;c<3;++c)dst[i+c]=BYTE(src[i+c]/2);dst[i+3]=0;}
        WNDCLASSW wc={};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LiteStepRegionCapture";wc.hCursor=LoadCursorW(nullptr,IDC_CROSS);RegisterClassW(&wc);
        selecting=dragging=barPointer=false;POINT cursor={};GetCursorPos(&cursor);last=bounded({cursor.x-bounds.left,cursor.y-bounds.top});first=last;
        HMONITOR active=MonitorFromPoint(cursor,MONITOR_DEFAULTTOPRIMARY);MONITORINFO monitor={sizeof(monitor)};GetMonitorInfoW(active,&monitor);
        UINT dpi=96,dpiY=96;if(FAILED(GetDpiForMonitor(active,MDT_EFFECTIVE_DPI,&dpi,&dpiY)))dpi=96;
        RECT area=fixtureBounds?*fixtureBounds:monitor.rcMonitor;OffsetRect(&area,-bounds.left,-bounds.top);bar.initialize(area,fixtureBounds?96:dpi,theme);
        HWND h=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,wc.lpszClassName,L"LiteStep capture",WS_POPUP,bounds.left,bounds.top,width,height,nullptr,nullptr,wc.hInstance,this);if(!h){close(false);return false;}
        ShowWindow(h,SW_SHOW);SetForegroundWindow(h);SetFocus(h);return true;
    }
    void close(bool restore=true){if(closing)return;closing=true;bool owned=window&&GetForegroundWindow()==window;if(window){if(GetCapture()==window)ReleaseCapture();DestroyWindow(window);}if(snapshot)DeleteObject(snapshot);if(dimmed)DeleteObject(dimmed);snapshot=dimmed=nullptr;publish={};if(restore&&owned&&IsWindow(previous)&&IsWindowVisible(previous))SetForegroundWindow(previous);closing=false;}
};
}
