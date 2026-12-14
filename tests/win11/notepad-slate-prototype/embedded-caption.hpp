#pragma once
#include "../../../modules/SlateDecorations/theme-renderer.hpp"
#include "../../../modules/SlateDecorations/legacy-theme.hpp"
#include <windowsx.h>
#include <commctrl.h>
#include "native-caption-lease.hpp"
#include "caption-presentation.hpp"
#include "title-backdrop.hpp"
#include <cmath>

// Notepad adapter: three real child buttons in the native caption allocation.
// Keep native caption styles and client layout: they reserve space for tabs.
// Never add a title strip or cover the tab rail.
// All HWNDs, subclasses and rendering belong to Notepad's owning UI thread.
namespace SlatePreview {
#ifdef SLATE_EXPLORER
inline constexpr wchar_t EmbeddedClass[]=L"LiteStep.Explorer.CaptionControls.1";
#else
inline constexpr wchar_t EmbeddedClass[]=L"LiteStep.Notepad.CaptionControls.3";
#endif
struct EmbeddedCaption {
 WindowClassLease<EmbeddedCaption> classLease;
 HWND target=nullptr,surface=nullptr,bridge=nullptr,controls[3]{};
 HWND chromePeer=nullptr;
 bool installed=false,bridgeInstalled=false,layoutBusy=false,hot[3]{};
 RECT buttons[3]{},client{},slot{};
 DWORD states[3]{};
 UINT dpi=96;
 double titleRowBottomDip=0;
 ULONG_PTR graphics=0;
 bool refreshPending=false;
 static constexpr UINT RefreshLayout=WM_APP+71;
 TitleBackdrop backdrop;
 CaptionPixels buttonPixels[3],backgroundPixels;
 int geometryError=0;RECT rejected{},measuredClient{};
 DWORD presentationError=0;unsigned presentations[4]{};
 static COLORREF Background(){return DecorationTheme::current.title;}
 int px(int n)const{return MulDiv(n,dpi,96);}
 static RECT clientRect(HWND parent,HWND child){RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);return r;}
 static bool slateFaces(RECT client,LONG rowBottom,UINT dpi,RECT const native[3],RECT output[3],RECT& coverage){
  if(!dpi||rowBottom<=0)return false;
  for(int i=0;i<3;++i){
   output[i]=DecorationTheme::buttonRect(DecorationTheme::current,client,i,dpi,rowBottom);
   if(output[i].top<0||output[i].bottom>rowBottom||output[i].left<native[0].left||output[i].right>native[2].right||output[i].bottom<=output[i].top)return false;
  }
  // Native rectangles reserve space and determine availability, but they do
  // not size the artwork. Cover them fully to suppress their old pixels/hits.
  coverage={native[0].left,(std::min)(native[0].top,output[0].top),native[2].right,(std::max)(native[2].bottom,output[2].bottom)};
  return true;
 }
 static bool validate(const RECT& area,UINT scale,const RECT native[3],const DWORD state[3],RECT clipped[3],int& error){
  auto scaled=[&](int n){return MulDiv(n,scale,96);};
  error=0;if(!scale||area.right<=area.left||area.bottom<=area.top){error=2;return false;}
  const int edge=(std::max)(1,scaled(2));
  for(int i=0;i<3;++i){auto r=native[i];
   if(r.left<area.left-edge||r.top<area.top-edge||r.right>area.right+edge||r.bottom>area.bottom+edge||r.bottom>scaled(80)||
      r.right-r.left<scaled(20)||r.right-r.left>scaled(80)||r.bottom-r.top<scaled(18)||r.bottom-r.top>scaled(48)||
      (state[i]&(STATE_SYSTEM_OFFSCREEN|STATE_SYSTEM_INVISIBLE))||
      (i&&(r.left<native[i-1].right||r.left-native[i-1].right>edge||abs(r.top-native[i-1].top)>edge||abs(r.bottom-native[i-1].bottom)>edge))){error=10+i;return false;}
   if(!IntersectRect(&clipped[i],&r,&area)){error=10+i;return false;}
  }
  if(abs(native[2].right-area.right)>edge){error=20;return false;}
  return true;
 }
 bool measure(){
  geometryError=0;
  if(GetWindowThreadProcessId(target,nullptr)!=GetCurrentThreadId()){geometryError=1;return false;}
  TITLEBARINFOEX info{sizeof(info)};
  SendMessageW(target,WM_GETTITLEBARINFOEX,0,reinterpret_cast<LPARAM>(&info));
  RECT nextClient{};GetClientRect(target,&nextClient);measuredClient=nextClient;dpi=GetDpiForWindow(target);
  RECT candidate[3]{},clipped[3]{};DWORD candidateStates[3]{};const int ids[]={2,3,5};
  for(int i=0;i<3;++i){
   candidate[i]=info.rgrect[ids[i]];MapWindowPoints(nullptr,target,reinterpret_cast<POINT*>(&candidate[i]),2);
   candidateStates[i]=info.rgstate[ids[i]];
  }
  if(!validate(nextClient,dpi,candidate,candidateStates,clipped,geometryError)){rejected=candidate[geometryError>=10&&geometryError<=12?geometryError-10:2];return false;}
  client=nextClient;for(int i=0;i<3;++i){buttons[i]=clipped[i];states[i]=candidateStates[i];}
  return true;
 }

 bool layout(){
  if(!surface||layoutBusy||IsIconic(target))return surface!=nullptr;
  layoutBusy=true;
  if(!measure()){layoutBusy=false;return false;}
  RECT next{buttons[0].left,buttons[0].top,buttons[2].right,buttons[2].bottom};
  RECT displayed[3]{buttons[0],buttons[1],buttons[2]};
#ifndef SLATE_FIXTURE
  // Use the full XAML tab-row height, not the shorter native hit-test slots.
  // Use the accepted cooperative frame's exact face dimensions and gaps,
  // within the host's existing reservation. No bitmap scaling or tab changes.
  auto island=clientRect(target,bridge);
#ifdef SLATE_EXPLORER
  if(!std::isfinite(titleRowBottomDip)||titleRowBottomDip<=0||titleRowBottomDip>64){geometryError=31;layoutBusy=false;return false;}
  const LONG rowBottom=island.top+static_cast<LONG>(std::lround(titleRowBottomDip*dpi/96.0));
#else
  // Notepad exposes a separate, short title island. Use its live bottom edge
  // rather than its shorter native caption slots or a cached XAML height.
  const LONG rowBottom=island.bottom;
  if(rowBottom>px(80)||island.right>buttons[0].left){geometryError=31;layoutBusy=false;return false;}
#endif
  if(rowBottom>island.bottom||rowBottom>client.bottom||!slateFaces(client,rowBottom,dpi,buttons,displayed,next)){geometryError=31;layoutBusy=false;return false;}
#endif
  // No full-width paint and no HRGN covering XAML. Only the native slots.
  auto current=clientRect(target,surface);
  if(!EqualRect(&current,&next)&&!SetWindowPos(surface,HWND_TOP,next.left,next.top,next.right-next.left,next.bottom-next.top,SWP_NOACTIVATE|SWP_NOREDRAW)){layoutBusy=false;return false;}
  // A deferred batch must contain siblings with the same parent.
  auto batch=BeginDeferWindowPos(3);
  if(!batch){layoutBusy=false;return false;}
  for(int i=0;i<3&&batch;++i){
   RECT face=displayed[i];OffsetRect(&face,-next.left,-next.top);
#ifdef SLATE_FIXTURE
   InflateRect(&face,-px(3),-px(3));
#endif
   auto old=clientRect(surface,controls[i]);
   if(!EqualRect(&old,&face))batch=DeferWindowPos(batch,controls[i],nullptr,face.left,face.top,face.right-face.left,face.bottom-face.top,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW);
   const bool enabled=!(states[i]&STATE_SYSTEM_UNAVAILABLE)&&IsWindowEnabled(target);
   if(bool(IsWindowEnabled(controls[i]))!=enabled)EnableWindow(controls[i],enabled);
   if(i==1){wchar_t label[32]{};GetWindowTextW(controls[i],label,32);const auto nextLabel=IsZoomed(target)?L"Restore":L"Maximize";if(wcscmp(label,nextLabel))SetWindowTextW(controls[i],nextLabel);}
  }
  bool ok=batch&&EndDeferWindowPos(batch);slot=next;
  if(ok)ok=present();
  if(ok&&backdrop.window)ok=backdrop.layout(bridge,surface,dpi);
  layoutBusy=false;return ok;
 }
 bool draw(DRAWITEMSTRUCT const& item){
  for(int i=0;i<3;++i)if(item.hwndItem==controls[i]){
   const bool hover=hot[i];
   return DecorationRaster::draw(DecorationTheme::current,item.hDC,item.rcItem,i,(item.itemState&ODS_SELECTED)!=0,hover,(item.itemState&ODS_DISABLED)!=0,GetForegroundWindow()==target,IsZoomed(target)!=FALSE,dpi);
  }
  return false;
 }
 static UINT action(int index,bool maximized){return index==0?SC_MINIMIZE:index==1?(maximized?SC_RESTORE:SC_MAXIMIZE):SC_CLOSE;}
 bool presentButton(int i){
  if(!controls[i])return false;
  const bool down=(SendMessageW(controls[i],BM_GETSTATE,0,0)&BST_PUSHED)!=0,disabled=!IsWindowEnabled(controls[i]),active=GetForegroundWindow()==target,maximized=IsZoomed(target)!=FALSE;
  const auto state=(static_cast<unsigned long long>(dpi)<<8)|(down?1:0)|(hot[i]?2:0)|(disabled?4:0)|(active?8:0)|(maximized?16:0);
  bool ok=buttonPixels[i].present(controls[i],state,[&](HDC dc,RECT r){return DecorationRaster::draw(DecorationTheme::current,dc,r,i,down,hot[i],disabled,active,maximized,dpi);},presentationError);
  if(ok)++presentations[i+1];return ok;
 }
 bool presentBackground(){
  if(!surface)return false;
  bool ok=backgroundPixels.present(surface,Background(),[](HDC dc,RECT r){SetDCBrushColor(dc,Background());return FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)))!=FALSE;},presentationError);
  if(ok)++presentations[0];return ok;
 }
 bool present(){if(!presentBackground())return false;for(int i=0;i<3;++i)if(!presentButton(i))return false;return true;}
 void invalidate(){if(surface)present();if(backdrop.window)backdrop.present();}
 void refreshAfterHostLayout(){if(surface&&!refreshPending){refreshPending=true;if(!PostMessageW(surface,RefreshLayout,0,0))refreshPending=false;}}
 static LRESULT CALLBACK ButtonProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR data){
  auto self=reinterpret_cast<EmbeddedCaption*>(data);
  if(m==WM_PAINT){PAINTSTRUCT ps{};BeginPaint(w,&ps);EndPaint(w,&ps);for(int i=0;i<3;++i)if(self->controls[i]==w)self->presentButton(i);return 0;}
  if(m==WM_ERASEBKGND)return 1;
  if(m==WM_MOUSEMOVE||m==WM_MOUSELEAVE)for(int i=0;i<3;++i)if(self->controls[i]==w)self->hot[i]=m==WM_MOUSEMOVE;
  if(m==WM_MOUSEMOVE){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,w,0};TrackMouseEvent(&t);}
  auto result=DefSubclassProc(w,m,a,b);
  if(m==WM_NCDESTROY){RemoveWindowSubclass(w,ButtonProc,id);for(auto& child:self->controls)if(child==w)child=nullptr;}
  else if(m==WM_MOUSEMOVE||m==WM_MOUSELEAVE||m==WM_ENABLE||m==BM_SETSTATE||m==WM_LBUTTONDOWN||m==WM_LBUTTONUP||m==WM_CAPTURECHANGED)for(int i=0;i<3;++i)if(self->controls[i]==w)self->presentButton(i);
  return result;
 }
 static LRESULT CALLBACK SurfaceProc(HWND w,UINT m,WPARAM a,LPARAM b){
  auto self=reinterpret_cast<EmbeddedCaption*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(m==WM_NCCREATE){self=static_cast<EmbeddedCaption*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
  if(self){
   if(m==RefreshLayout){self->refreshPending=false;self->layout();return 0;}
   if(m==WM_ERASEBKGND)return 1;
   if(m==WM_PAINT){PAINTSTRUCT ps{};BeginPaint(w,&ps);EndPaint(w,&ps);self->presentBackground();return 0;}
   if(m==WM_DRAWITEM&&b&&self->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(b)))return TRUE;
   if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED){
    for(int i=0;i<3;++i)if(reinterpret_cast<HWND>(b)==self->controls[i]&&IsWindowEnabled(self->controls[i])){
     PostMessageW(self->target,WM_SYSCOMMAND,action(i,IsZoomed(self->target)!=FALSE),0);return 0;
    }
   }
   if(m==WM_NCHITTEST)return HTTRANSPARENT; // gaps retain native title hit testing
   if(m==WM_NCDESTROY){self->surface=nullptr;SetWindowLongPtrW(w,GWLP_USERDATA,0);}
  }
  return DefWindowProcW(w,m,a,b);
 }
 static LRESULT CALLBACK TargetProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR data){
  auto self=reinterpret_cast<EmbeddedCaption*>(data);
  if(m==WM_NCHITTEST&&self->surface&&IsWindowVisible(self->surface)){
   POINT p{GET_X_LPARAM(b),GET_Y_LPARAM(b)};ScreenToClient(w,&p);
   // Only our actual button faces are client controls; drag/resize/tab hit
   // tests everywhere else continue through the application's own procedure.
   for(auto child:self->controls)if(child){auto r=clientRect(w,child);if(PtInRect(&r,p))return HTCLIENT;}
#ifndef SLATE_FIXTURE
   auto covered=clientRect(w,self->surface);
   if(PtInRect(&covered,p)){
    auto native=DefSubclassProc(w,m,a,b);
    // Vacated native button locations become drag space, not invisible
    // minimize/maximize/close targets. Keep genuine frame-resize hits intact.
    if(native==HTMINBUTTON||native==HTMAXBUTTON||native==HTCLOSE||native==HTCLIENT)return HTCAPTION;
    return native;
   }
#endif
  }
  if(m==WM_DESTROY){self->stop(true);return DefSubclassProc(w,m,a,b);}
  auto result=DefSubclassProc(w,m,a,b);
  if(m==WM_NCDESTROY){RemoveWindowSubclass(w,TargetProc,id);self->installed=false;self->target=nullptr;}
  else if(m==WM_SIZE||m==WM_DPICHANGED||m==WM_EXITSIZEMOVE){self->layout();self->refreshAfterHostLayout();}
  else if(m==WM_NCACTIVATE||m==WM_ENABLE)self->invalidate();
  return result;
 }
 static LRESULT CALLBACK BridgeProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR data){
  auto self=reinterpret_cast<EmbeddedCaption*>(data);auto result=DefSubclassProc(w,m,a,b);
  if(m==WM_NCDESTROY){RemoveWindowSubclass(w,BridgeProc,id);self->bridgeInstalled=false;self->bridge=nullptr;if(self->surface)ShowWindow(self->surface,SW_HIDE);self->backdrop.stop();}
  else if(m==WM_WINDOWPOSCHANGED||m==WM_SIZE){self->layout();self->refreshAfterHostLayout();}
  return result;
 }
 static LRESULT CALLBACK PeerProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR data){
  auto self=reinterpret_cast<EmbeddedCaption*>(data);auto result=DefSubclassProc(w,m,a,b);
  if(m==WM_NCDESTROY){RemoveWindowSubclass(w,PeerProc,id);self->chromePeer=nullptr;self->backdrop.stop();if(self->surface)ShowWindow(self->surface,SW_HIDE);}
  else if(m==WM_WINDOWPOSCHANGED||m==WM_SIZE){self->layout();self->refreshAfterHostLayout();}
  return result;
 }
 bool start(HWND window,HWND titleIsland){
  if(surface)return target==window;
  if(GetWindowThreadProcessId(window,nullptr)!=GetCurrentThreadId()||GetWindowThreadProcessId(titleIsland,nullptr)!=GetCurrentThreadId())return false;
  target=window;bridge=titleIsland;
  if((GetWindowLongPtrW(target,GWL_STYLE)&WS_CAPTION)!=WS_CAPTION){geometryError=30;target=bridge=nullptr;return false;}
  if(!measure()){target=bridge=nullptr;return false;}
  Gdiplus::GdiplusStartupInput input;
  if(Gdiplus::GdiplusStartup(&graphics,&input,nullptr)!=Gdiplus::Ok){graphics=0;stop();return false;}
  WNDCLASSW wc{};wc.lpfnWndProc=SurfaceProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=EmbeddedClass;
  if(!classLease.acquire(wc)){DWORD error=GetLastError();geometryError=201;stop();SetLastError(error);return false;}
  surface=CreateWindowExW(WS_EX_LAYERED,EmbeddedClass,L"SLATE window controls",WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,0,0,target,nullptr,wc.hInstance,this);
  if(!surface){stop();return false;}
  const wchar_t* labels[]={L"Minimize",L"Maximize",L"Close"};
  for(int i=0;i<3;++i){
   controls[i]=CreateWindowExW(WS_EX_LAYERED,L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,0,0,0,0,surface,reinterpret_cast<HMENU>(INT_PTR(i+1)),wc.hInstance,nullptr);
   if(!controls[i]||!SetWindowSubclass(controls[i],ButtonProc,1,reinterpret_cast<DWORD_PTR>(this))){stop();return false;}
  }
  installed=SetWindowSubclass(target,TargetProc,0x534C454D,reinterpret_cast<DWORD_PTR>(this))!=FALSE;
  if(!installed){stop();return false;}
  bridgeInstalled=SetWindowSubclass(bridge,BridgeProc,0x534C4542,reinterpret_cast<DWORD_PTR>(this))!=FALSE;
  if(!bridgeInstalled||!layout()){stop();return false;}
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
  chromePeer=FindWindowExW(target,nullptr,L"TITLE_BAR_SCAFFOLDING_WINDOW_CLASS",nullptr);
  if(!chromePeer||GetWindowThreadProcessId(chromePeer,nullptr)!=GetCurrentThreadId()||!SetWindowSubclass(chromePeer,PeerProc,0x534C4550,reinterpret_cast<DWORD_PTR>(this))){stop();return false;}
#endif
  if(!backdrop.start(target)||!backdrop.layout(bridge,surface,dpi)){geometryError=200;stop();return false;}
  return true; // host geometry verified, then caller makes controls visible
 }
 bool show(){return surface&&present()&&backdrop.show()&&SetWindowPos(surface,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);}
 void stop(bool destroying=false){
  if(IsWindow(chromePeer))RemoveWindowSubclass(chromePeer,PeerProc,0x534C4550);chromePeer=nullptr;
  if(installed&&IsWindow(target))RemoveWindowSubclass(target,TargetProc,0x534C454D);installed=false;
  if(bridgeInstalled&&IsWindow(bridge))RemoveWindowSubclass(bridge,BridgeProc,0x534C4542);bridgeInstalled=false;
  backdrop.stop();
  if(surface)DestroyWindow(surface);surface=nullptr;
  for(auto& pixels:buttonPixels)pixels.reset();backgroundPixels.reset();
  refreshPending=false;
  for(int i=0;i<3;++i){controls[i]=nullptr;hot[i]=false;}
  classLease.release();
  if(graphics){Gdiplus::GdiplusShutdown(graphics);graphics=0;}
  if(!destroying&&IsWindow(target))RedrawWindow(target,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ALLCHILDREN);
  target=bridge=nullptr;
 }
 ~EmbeddedCaption(){stop();}
};
}
