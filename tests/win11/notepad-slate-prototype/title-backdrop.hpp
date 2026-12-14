#pragma once
#include "caption-presentation.hpp"
#include "window-class-lease.hpp"
#include "../../../modules/SlateDecorations/legacy-theme.hpp"
#include <vector>
#include <algorithm>
#include <functional>

namespace SlatePreview {
#ifdef SLATE_EXPLORER
inline constexpr wchar_t BackdropClass[]=L"LiteStep.Explorer.TitleBackdrop.1";
#else
inline constexpr wchar_t BackdropClass[]=L"LiteStep.Notepad.TitleBackdrop.5";
#endif
// Fill only the host-owned gaps surrounding the native XAML title island.
// No foreign window region, style, layout, or input state is changed. Windows
// retains the outer silhouette; this child is clipped by that same contour.
struct TitleBackdrop {
 WindowClassLease<TitleBackdrop> classLease;
 HWND parent=nullptr,window=nullptr;
 RECT bounds{};DWORD error=0;unsigned submissions=0;
 CaptionPixels pixels;SIZE capacity{};
 unsigned regionGeneration=0,publishedGeneration=0;
 // Supplied by the adapter on the owning XAML/UI thread. A native
 // title scaffold may overlap a control's visible hover background.
 std::function<bool(RECT&)> titleControlsBounds;
 static COLORREF Background(){return DecorationTheme::current.title;}
 static RECT relative(HWND root,HWND child){RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,root,reinterpret_cast<POINT*>(&r),2);return r;}
 static HRGN coverage(RECT band,std::vector<RECT> const& exclusions){
  auto result=CreateRectRgn(0,0,band.right-band.left,band.bottom-band.top);
  auto cut=CreateRectRgn(0,0,0,0);
  if(!result||!cut){if(result)DeleteObject(result);if(cut)DeleteObject(cut);return nullptr;}
  for(auto r:exclusions){RECT intersection{};if(!IntersectRect(&intersection,&band,&r))continue;
   OffsetRect(&intersection,-band.left,-band.top);
   if(!SetRectRgn(cut,intersection.left,intersection.top,intersection.right,intersection.bottom)||CombineRgn(result,result,cut,RGN_DIFF)==ERROR){DeleteObject(cut);DeleteObject(result);return nullptr;}
  }
  DeleteObject(cut);return result;
 }
 bool present(){
  if(!window||bounds.right<=bounds.left||bounds.bottom<=bounds.top)return false;
  auto ok=pixels.present(window,Background(),[](HDC dc,RECT r){SetDCBrushColor(dc,Background());return FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)))!=FALSE;},error,capacity);
  if(ok)++submissions;return ok;
 }
 static LRESULT CALLBACK Proc(HWND w,UINT m,WPARAM a,LPARAM b){
  auto self=reinterpret_cast<TitleBackdrop*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(m==WM_NCCREATE){self=static_cast<TitleBackdrop*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
  if(self){
   if(m==WM_ERASEBKGND)return 1;
   if(m==WM_PAINT){PAINTSTRUCT ps{};BeginPaint(w,&ps);EndPaint(w,&ps);self->present();if(self->publishedGeneration!=self->regionGeneration&&self->pixels.republish(w,self->error))self->publishedGeneration=self->regionGeneration;return 0;}
   if(m==WM_NCHITTEST)return HTTRANSPARENT;
   if(m==WM_NCDESTROY){self->window=nullptr;SetWindowLongPtrW(w,GWLP_USERDATA,0);}
  }
  return DefWindowProcW(w,m,a,b);
 }
 bool start(HWND root){
  if(window)return parent==root;
  if(GetWindowThreadProcessId(root,nullptr)!=GetCurrentThreadId())return false;
  WNDCLASSW wc{};wc.lpfnWndProc=Proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=BackdropClass;
  if(!classLease.acquire(wc))return false;
  parent=root;
  // Layered + TRANSPARENT makes this paint-only child pass mouse input through.
  window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT,BackdropClass,L"",WS_CHILD|WS_CLIPSIBLINGS,0,0,0,0,root,nullptr,wc.hInstance,this);
  if(!window){stop();return false;}return true;
 }
 bool layout(HWND island,HWND captions,UINT dpi){
  if(!window||!IsWindow(island)||!IsWindow(captions))return false;
  RECT client{};GetClientRect(parent,&client);auto tab=relative(parent,island),buttons=relative(parent,captions);
  // Notepad's title island is a short row. A whole-window fixture's island
  // must not turn this into a full-window paint surface.
  LONG rowBottom=tab.bottom<=MulDiv(80,dpi,96)?tab.bottom:MulDiv(42,dpi,96);
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
  // Explorer's bridge also contains the address/command bars. The native
  // scaffold marks the caption area but may overlap the Add button's paint.
  // Combine that allocation with actual control bounds; never move the tabs.
  HWND scaffold=FindWindowExW(parent,nullptr,L"TITLE_BAR_SCAFFOLDING_WINDOW_CLASS",nullptr);
  if(!scaffold||GetWindowThreadProcessId(scaffold,nullptr)!=GetCurrentThreadId())return false;
  auto gap=relative(parent,scaffold);
  if(gap.left<tab.left||gap.right>client.right+MulDiv(2,dpi,96)||gap.bottom>MulDiv(64,dpi,96)||gap.bottom<=gap.top||gap.top>buttons.top+MulDiv(4,dpi,96))return false;
  rowBottom=gap.bottom;
  RECT controls{};
  if(titleControlsBounds&&titleControlsBounds(controls)){
   // Protect the complete XAML control rectangle, including subpixel edge
   // coverage. Keep the native tab rail uncovered all the way through +.
   const LONG edge=(std::max)(1,MulDiv(1,dpi,96));
   tab.right=(std::min)(tab.right,(std::max)(gap.left,controls.right+edge));
  }
  // If XAML is rebuilding and cannot supply bounds, retain the whole-island
  // exclusion. A temporary native gap is preferable to covering native input.
#endif
  RECT next{0,0,client.right,(std::min)(client.bottom,(std::max)(buttons.bottom,rowBottom))};
  if(next.right<=0||next.bottom<=0)return false;
  std::vector<RECT> excluded{tab,buttons};
#ifndef SLATE_EXPLORER
  // Preserve the complete Notepad New tab hover surface, with a pixel of
  // antialiasing coverage beyond its measured bounds. The native island
  // remains entirely excluded even while XAML is rebuilding the control.
  RECT controls{};
  if(titleControlsBounds&&titleControlsBounds(controls)){
   const int edge=(std::max)(1,MulDiv(1,dpi,96));
   InflateRect(&controls,edge,edge);excluded.push_back(controls);
  }
#endif
  struct Scan{HWND root,self,caption,island;std::vector<RECT>* regions;} scan{parent,window,captions,island,&excluded};
  EnumChildWindows(parent,[](HWND child,LPARAM data)->BOOL{
   auto& s=*reinterpret_cast<Scan*>(data);
   if(GetParent(child)!=s.root||child==s.self||child==s.caption||child==s.island||!IsWindowVisible(child))return TRUE;
   wchar_t cls[100]{};GetClassNameW(child,cls,100);
   // This invisible-content HWND supplies pointer regions, not pixels.
   if(!wcscmp(cls,L"InputNonClientPointerSource"))return TRUE;
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
   if(!wcscmp(cls,L"TITLE_BAR_SCAFFOLDING_WINDOW_CLASS"))return TRUE;
#endif
   s.regions->push_back(relative(s.root,child));return TRUE;
  },reinterpret_cast<LPARAM>(&scan));
  auto region=coverage(next,excluded);if(!region)return false;
  bounds=next;
  if(capacity.cx<next.right||capacity.cy<next.bottom){
   // Reserve the monitor span once. Parent clipping prevents the wider child
   // from drawing outside its host, and the precise region still excludes all
   // native content. Normal narrow/wide drags reuse already submitted pixels.
   LONG reserve=(std::max)(next.right,LONG((std::min)(16384,GetSystemMetrics(SM_CXVIRTUALSCREEN))));
   capacity.cx=(std::max)(capacity.cx,((reserve+255)/256)*256);
   capacity.cy=(std::max)(capacity.cy,(std::max)(next.bottom,LONG(MulDiv(80,dpi,96))));
   if(!present()){DeleteObject(region);return false;}
  }
  auto old=CreateRectRgn(0,0,0,0);if(!old){DeleteObject(region);return false;}
  bool same=GetWindowRgn(window,old)!=ERROR&&EqualRgn(old,region);DeleteObject(old);
  if(!same){
   if(!SetWindowRgn(window,region,TRUE)){error=GetLastError();DeleteObject(region);return false;}
   ++regionGeneration;
  }else DeleteObject(region);
  // A cached bitmap is not an acknowledgement that a changed clipping region
  // reached the compositor. Publish the retained pixels now, in the resize
  // handler, instead of waiting for a queued paint or unrelated invalidation.
  if(publishedGeneration!=regionGeneration){
   if(!pixels.republish(window,error))return false;
   publishedGeneration=regionGeneration;
  }
  return true;
 }
 bool show(){return window&&SetWindowPos(window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW)!=FALSE;}
 void stop(){if(window)DestroyWindow(window);window=parent=nullptr;bounds={};capacity={};pixels.reset();titleControlsBounds={};regionGeneration=publishedGeneration=0;classLease.release();}
 ~TitleBackdrop(){stop();}
};
}
