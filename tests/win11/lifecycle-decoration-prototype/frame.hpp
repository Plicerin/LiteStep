#pragma once
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <vector>
#include "caption-art.hpp"

// Cooperative host contract: call handle() before default processing, paint()
// during the host's WM_PAINT/WM_PRINTCLIENT and lay out content in contentRect().
// No foreign subclass, popup, window ownership, global hook, timer or worker.
namespace SlateLocal {
inline COLORREF blend(COLORREF a,COLORREF b,int n){return RGB((GetRValue(a)*(255-n)+GetRValue(b)*n)/255,(GetGValue(a)*(255-n)+GetGValue(b)*n)/255,(GetBValue(a)*(255-n)+GetBValue(b)*n)/255);}
inline void fill(HDC dc,RECT r,COLORREF c){auto b=CreateSolidBrush(c);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
inline void gradient(HDC dc,RECT r,COLORREF top,COLORREF bottom){for(int y=r.top;y<r.bottom;++y)fill(dc,{r.left,y,r.right,y+1},blend(top,bottom,(y-r.top)*255/(std::max)(1L,r.bottom-r.top-1)));}
// Queue all caption and content-child geometry before committing a resize.
// Do not generate repaint work for controls whose rectangle is unchanged.
class ChildLayout {
 struct Entry{HWND window;RECT rect;UINT flags;};std::vector<Entry> entries_;
public:
 void add(HWND w,RECT desired){if(!w)return;RECT current{};GetWindowRect(w,&current);MapWindowPoints(nullptr,GetParent(w),reinterpret_cast<POINT*>(&current),2);bool visible=(GetWindowLongPtrW(w,GWL_STYLE)&WS_VISIBLE)!=0;if(EqualRect(&current,&desired)&&visible)return;
  // Geometry is committed without intermediate erase/paint. Do not explicitly
  // discard every child's pixels with SWP_NOCOPYBITS. Windows may still choose
  // its own preservation flags internally.
  // The host must invalidate the completed tree after commit, including child
  // non-client borders and any parent area exposed by a moved control.
  // Do not add SWP_DEFERERASE: the repeated attach/detach fixture retained
  // roughly three USER objects per cycle with it, even after queued paints.
  entries_.push_back({w,desired,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOREDRAW|(visible?0u:SWP_SHOWWINDOW)});
 }
 void commit(){if(entries_.empty())return;auto batch=BeginDeferWindowPos(static_cast<int>(entries_.size()));
  if(batch)for(auto& e:entries_){batch=DeferWindowPos(batch,e.window,nullptr,e.rect.left,e.rect.top,e.rect.right-e.rect.left,e.rect.bottom-e.rect.top,e.flags);if(!batch)break;}
  if(!batch||!EndDeferWindowPos(batch))for(auto& e:entries_)SetWindowPos(e.window,nullptr,e.rect.left,e.rect.top,e.rect.right-e.rect.left,e.rect.bottom-e.rect.top,e.flags);
  entries_.clear();
 }
};
struct Platform {
 virtual HRESULT setCorner(HWND w,DWORD value){return DwmSetWindowAttribute(w,DWMWA_WINDOW_CORNER_PREFERENCE,&value,sizeof(value));}
 virtual HRESULT setBorder(HWND w,COLORREF value){return DwmSetWindowAttribute(w,DWMWA_BORDER_COLOR,&value,sizeof(value));}
 virtual bool reframe(HWND w){return SetWindowPos(w,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED)!=FALSE;}
 virtual bool setComposited(HWND w,bool enabled){auto ex=GetWindowLongPtrW(w,GWL_EXSTYLE);auto next=enabled?(ex|WS_EX_COMPOSITED):(ex&~LONG_PTR(WS_EX_COMPOSITED));if(next==ex)return true;SetLastError(0);return SetWindowLongPtrW(w,GWL_EXSTYLE,next)!=0||GetLastError()==0;}
 virtual ~Platform()=default;
};
class Frame {
 HWND window_=nullptr,buttons_[3]{};bool active_=false,attached_=false,transition_=false,moving_=false;
 DWORD thread_=0,originalCorner_=0;bool cornerChanged_=false;UINT dpi_=96;HFONT font_=nullptr;
 COLORREF originalBorder_=DWMWA_COLOR_DEFAULT;bool borderChanged_=false;
 bool originalComposited_=false,compositionChanged_=false;
 int hover_=0;DWORD lastError_=0;
 Platform defaultPlatform_;Platform* platform_=&defaultPlatform_;
 static constexpr UINT_PTR buttonSubclass=0x534C4652;
 static constexpr int firstButton=0x5A10;
 static LRESULT CALLBACK buttonProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR data){
  auto self=reinterpret_cast<Frame*>(data);
  if(m==WM_ERASEBKGND)return 1; // Owner draw covers the complete face in the parent's composited buffer.
  if(m==WM_MOUSEMOVE){int which=GetDlgCtrlID(w)-firstButton+1;if(self->hover_!=which){self->hover_=which;InvalidateRect(w,nullptr,FALSE);}TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);}
  if(m==WM_MOUSELEAVE){self->hover_=0;InvalidateRect(w,nullptr,FALSE);}
  if(m==WM_NCDESTROY)RemoveWindowSubclass(w,buttonProc,id);
  return DefSubclassProc(w,m,a,b);
 }
 bool ownThread()const{return window_&&GetCurrentThreadId()==thread_&&GetWindowThreadProcessId(window_,nullptr)==thread_;}
 bool reframe(){return platform_->reframe(window_);}
 void destroyButtons(){for(auto& b:buttons_)if(b){RemoveWindowSubclass(b,buttonProc,buttonSubclass);DestroyWindow(b);b=nullptr;}hover_=0;}
 void releaseFont(){if(font_){DeleteObject(font_);font_=nullptr;}}
 void refreshFont(){releaseFont();font_=CreateFontW(-px(13),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");}
public:
 static constexpr COLORREF borderColor=RGB(74,91,105);
 // BORDER_COLOR is setter-only on Windows. A cooperating host supplies its
 // known original value (the fixture uses the system default), never a guessed
 // value read from an unsupported DwmGetWindowAttribute call.
 explicit Frame(Platform* platform=nullptr,COLORREF hostBorder=DWMWA_COLOR_DEFAULT):originalBorder_(hostBorder){if(platform)platform_=platform;}Frame(const Frame&)=delete;Frame& operator=(const Frame&)=delete;
 ~Frame(){// The consenting host must destroy/detach on its own UI thread.
  if(window_&&ownThread())detach();releaseFont();
 }
 bool attached()const{return attached_;}bool moving()const{return moving_;}DWORD error()const{return lastError_;}
 bool hasState()const{return window_!=nullptr;}
 HWND button(int index)const{return index>=0&&index<3?buttons_[index]:nullptr;}
 int px(int v)const{return MulDiv(v,dpi_,96);}int titleHeight()const{return px(38);}int edge()const{return IsZoomed(window_)?px(1):px(4);}
 bool attach(HWND w,int failButton=-1){
  lastError_=0;DWORD pid=0;auto tid=GetWindowThreadProcessId(w,&pid);
  if(pid!=GetCurrentProcessId()||tid!=GetCurrentThreadId()){lastError_=ERROR_ACCESS_DENIED;return false;}
  if(attached_){if(w!=window_)lastError_=ERROR_ALREADY_EXISTS;return w==window_;}
  if(window_){lastError_=ERROR_BUSY;return false;} // Finish a failed restoration before another attach.
  if(transition_||moving_){lastError_=ERROR_BUSY;return false;}
  // The host explicitly cooperates. Do not infer cooperation from class names.
  if(GetAncestor(w,GA_ROOT)!=w||(GetWindowLongPtrW(w,GWL_STYLE)&WS_CAPTION)!=WS_CAPTION||GetMenu(w)||(GetClassLongPtrW(w,GCL_STYLE)&(CS_OWNDC|CS_CLASSDC|CS_PARENTDC))){lastError_=ERROR_NOT_SUPPORTED;return false;}
  DWORD original=0;
  if(FAILED(DwmGetWindowAttribute(w,DWMWA_WINDOW_CORNER_PREFERENCE,&original,sizeof(original)))){lastError_=ERROR_NOT_SUPPORTED;return false;}
  window_=w;thread_=tid;originalCorner_=original;originalComposited_=(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_COMPOSITED)!=0;dpi_=GetDpiForWindow(w);if(!dpi_)dpi_=96;transition_=true;
  const wchar_t* names[]={L"Minimize",L"Maximize",L"Close"};bool ok=true;
  for(int i=0;i<3&&ok;++i){
   if(i==failButton){lastError_=ERROR_NOT_ENOUGH_MEMORY;ok=false;break;}
   buttons_[i]=CreateWindowExW(0,L"BUTTON",names[i],WS_CHILD|BS_OWNERDRAW|BS_NOTIFY,0,0,0,0,w,reinterpret_cast<HMENU>(INT_PTR(firstButton+i)),GetModuleHandleW(nullptr),nullptr);
   ok=buttons_[i]&&SetWindowSubclass(buttons_[i],buttonProc,buttonSubclass,reinterpret_cast<DWORD_PTR>(this));
   if(!ok)lastError_=GetLastError();
  }
  if(ok&&!originalComposited_){ok=platform_->setComposited(w,true);compositionChanged_=ok;if(!ok)lastError_=GetLastError();}
  // The compositor owns the complete outline and corner coverage. Do not
  // combine its curved silhouette with separate square client-edge strips.
  if(ok){ok=SUCCEEDED(platform_->setCorner(w,DWMWCP_ROUND));cornerChanged_=ok;if(!ok)lastError_=ERROR_NOT_SUPPORTED;}
  if(ok){ok=SUCCEEDED(platform_->setBorder(w,borderColor));borderChanged_=ok;if(!ok)lastError_=ERROR_NOT_SUPPORTED;}
  if(ok){attached_=true;refreshFont();ok=reframe();if(!ok)lastError_=GetLastError();}
  if(!ok){auto failure=lastError_;transition_=false;bool restored=detach();if(restored)lastError_=failure;return false;}
  transition_=false;active_=GetActiveWindow()==w;layout();RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);return true;
 }
 bool detach(){
  lastError_=0;if(!window_)return true;if(!ownThread()){lastError_=ERROR_ACCESS_DENIED;return false;}
  if(moving_||transition_){lastError_=ERROR_BUSY;return false;}
  // Restore first. A failed restoration stays explicit and retains state for retry.
  if(cornerChanged_&&FAILED(platform_->setCorner(window_,originalCorner_))){lastError_=ERROR_GEN_FAILURE;return false;}
  cornerChanged_=false;
  if(borderChanged_&&FAILED(platform_->setBorder(window_,originalBorder_))){lastError_=ERROR_GEN_FAILURE;return false;}
  borderChanged_=false;
  if(compositionChanged_&&!platform_->setComposited(window_,originalComposited_)){lastError_=GetLastError();if(!lastError_)lastError_=ERROR_GEN_FAILURE;return false;}
  compositionChanged_=false;transition_=true;bool wasAttached=attached_;attached_=false;
  if(!reframe()){lastError_=GetLastError();if(!lastError_)lastError_=ERROR_GEN_FAILURE;attached_=wasAttached;transition_=false;return false;}
  destroyButtons();releaseFont();RedrawWindow(window_,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);window_=nullptr;thread_=0;transition_=false;return true;
 }
 void destroyed(){// Called from the host's WM_NCDESTROY, before host state dies.
  for(auto& b:buttons_)b=nullptr;releaseFont();window_=nullptr;thread_=0;attached_=transition_=moving_=cornerChanged_=borderChanged_=compositionChanged_=false;
 }
 RECT buttonRect(int i,RECT client)const{return captionButtonRect(client,i,dpi_,titleHeight());}
 RECT contentRect(HWND w)const{RECT r{};GetClientRect(w,&r);if(attached_){r.left+=edge();r.top+=titleHeight();r.right-=edge();r.bottom-=edge();}return r;}
 void queueLayout(ChildLayout& batch){if(!attached_||transition_||!ownThread())return;UINT now=GetDpiForWindow(window_);if(now&&now!=dpi_){dpi_=now;refreshFont();}
  RECT r{};GetClientRect(window_,&r);auto style=GetWindowLongPtrW(window_,GWL_STYLE);
  for(int i=0;i<3;++i){batch.add(buttons_[i],buttonRect(i,r));bool enabled=i==0?(style&WS_MINIMIZEBOX)!=0:i==1?(style&WS_MAXIMIZEBOX)!=0:!(GetMenuState(GetSystemMenu(window_,FALSE),SC_CLOSE,MF_BYCOMMAND)&(MF_DISABLED|MF_GRAYED));if(bool(IsWindowEnabled(buttons_[i]))!=enabled)EnableWindow(buttons_[i],enabled);}
  const wchar_t* label=IsZoomed(window_)?L"Restore":L"Maximize";wchar_t current[32]{};GetWindowTextW(buttons_[1],current,32);if(wcscmp(current,label))SetWindowTextW(buttons_[1],label);
 }
 void layout(){ChildLayout batch;queueLayout(batch);batch.commit();if(window_)RedrawWindow(window_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);}
 int hit(POINT client)const{
  RECT r{};GetClientRect(window_,&r);int e=edge(),corner=px(12);
  if(!IsZoomed(window_)&&(GetWindowLongPtrW(window_,GWL_STYLE)&WS_THICKFRAME)){
   if(client.y<e)return client.x<corner?HTTOPLEFT:client.x>=r.right-corner?HTTOPRIGHT:HTTOP;
   if(client.y>=r.bottom-e)return client.x<corner?HTBOTTOMLEFT:client.x>=r.right-corner?HTBOTTOMRIGHT:HTBOTTOM;
   if(client.x<e)return HTLEFT;if(client.x>=r.right-e)return HTRIGHT;
  }
  for(int i=0;i<3;++i){auto b=buttonRect(i,r);if(PtInRect(&b,client))return HTCLIENT;}
  return client.y<titleHeight()?HTCAPTION:HTCLIENT;
 }
 void drawButton(HDC dc,RECT r,int i,bool down,bool hover,bool disabled){
  if(!drawCaptionArt(dc,r,i,down,hover,disabled,active_,IsZoomed(window_)!=FALSE,dpi_)){
   // A temporary surface failure must not leave the window without controls.
   UINT shape=i==0?DFCS_CAPTIONMIN:i==1?(IsZoomed(window_)?DFCS_CAPTIONRESTORE:DFCS_CAPTIONMAX):DFCS_CAPTIONCLOSE;
   DrawFrameControl(dc,&r,DFC_CAPTION,shape|(down?DFCS_PUSHED:0)|(disabled?DFCS_INACTIVE:0));
  }
 }
 void paint(HDC dc,HWND w,bool includeButtons=false,HICON mark=nullptr){if(!attached_)return;RECT r{};GetClientRect(w,&r);auto base=active_?RGB(43,63,81):RGB(31,42,54);
  gradient(dc,{0,0,r.right,titleHeight()},blend(base,RGB(255,255,255),16),blend(base,RGB(0,0,0),25));
  // Only the internal title/content separator is client-painted. The outer
  // border is one DWM contour, including the title's sides and all corners.
  fill(dc,{0,titleHeight()-px(1),r.right,titleHeight()},RGB(13,22,30));
  const int side=px(24);
  const bool branded=mark && DrawIconEx(dc,px(10),(titleHeight()-side)/2,mark,side,side,0,nullptr,DI_NORMAL);
  if(!branded)fill(dc,{px(12),px(11),px(15),titleHeight()-px(11)},RGB(184,158,99));
  auto old=font_?SelectObject(dc,font_):nullptr;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(227,237,246));wchar_t title[256]{};GetWindowTextW(w,title,256);RECT text{px(branded?42:25),0,buttonRect(0,r).left-px(12),titleHeight()};DrawTextW(dc,title,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);if(old)SelectObject(dc,old);
  if(includeButtons)for(int i=0;i<3;++i)drawButton(dc,buttonRect(i,r),i,false,false,!IsWindowEnabled(buttons_[i]));
 }
 bool handle(HWND w,UINT m,WPARAM a,LPARAM b,LRESULT& result){
  if(m==WM_NCDESTROY){destroyed();return false;}
  if(!attached_)return false;
  switch(m){
   case WM_NCCALCSIZE:if(a){if(IsZoomed(w)){auto p=reinterpret_cast<NCCALCSIZE_PARAMS*>(b);MONITORINFO mi{sizeof(mi)};if(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi))IntersectRect(&p->rgrc[0],&p->rgrc[0],&mi.rcWork);}result=0;return true;}break;
   case WM_NCHITTEST:{POINT p{GET_X_LPARAM(b),GET_Y_LPARAM(b)};ScreenToClient(w,&p);result=hit(p);return true;}
   case WM_NCACTIVATE:if(active_!=(a!=FALSE)){active_=a!=FALSE;RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);}result=TRUE;return true;
   case WM_NCPAINT:result=0;return true;
   case WM_ENTERSIZEMOVE:moving_=true;break;
   case WM_EXITSIZEMOVE:moving_=false;layout();break;
   // WM_SIZE belongs to the host's one layout transaction, which also queues
   // caption controls. Do not independently move/repaint them before content.
   case WM_DRAWITEM:{auto d=reinterpret_cast<DRAWITEMSTRUCT*>(b);for(int i=0;i<3;++i)if(d&&d->hwndItem==buttons_[i]){drawButton(d->hDC,d->rcItem,i,(d->itemState&ODS_SELECTED)!=0,hover_==i+1,(d->itemState&ODS_DISABLED)!=0);result=TRUE;return true;}break;}
   case WM_COMMAND:for(int i=0;i<3;++i)if(reinterpret_cast<HWND>(b)==buttons_[i]&&HIWORD(a)==BN_CLICKED){if(IsWindowEnabled(buttons_[i]))PostMessageW(w,WM_SYSCOMMAND,i==0?SC_MINIMIZE:i==1?(IsZoomed(w)?SC_RESTORE:SC_MAXIMIZE):SC_CLOSE,0);result=0;return true;}break;
  }return false;
 }
};
}
