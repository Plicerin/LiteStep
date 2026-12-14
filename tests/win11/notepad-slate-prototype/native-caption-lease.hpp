#pragma once
#include <windows.h>
// Own the complete WS_CAPTION mask. A partial mask leaves native frame paint
// eligible to cover child controls. Preserve the existing client allocation.
// Refuse this adapter if suppressing the native caption changes that allocation.
namespace SlatePreview {
struct NativeCaptionLease {
 static constexpr LONG_PTR Mask=WS_CAPTION;
 HWND target=nullptr,island=nullptr;LONG_PTR caption=0;bool owned=false;int error=0;
 struct Layout {RECT client{},island{};POINT origin{};};
 static Layout layout(HWND target,HWND island){Layout s;GetClientRect(target,&s.client);ClientToScreen(target,&s.origin);GetWindowRect(island,&s.island);MapWindowPoints(nullptr,target,reinterpret_cast<POINT*>(&s.island),2);return s;}
 static bool equal(Layout const&a,Layout const&b){return EqualRect(&a.client,&b.client)&&EqualRect(&a.island,&b.island)&&a.origin.x==b.origin.x&&a.origin.y==b.origin.y;}
 Layout before{};RECT insets{};UINT originalDpi=96;bool originalMaximized=false;
 void constrain(RECT const& window,RECT& client)const{
  const auto dpi=GetDpiForWindow(target);auto scale=[&](LONG v){return MulDiv(v,dpi,originalDpi);};
  RECT edge{scale(insets.left),scale(insets.top),scale(insets.right),scale(insets.bottom)};
  if(IsZoomed(target)&&!originalMaximized){int x=GetSystemMetricsForDpi(SM_CXSIZEFRAME,dpi)+GetSystemMetricsForDpi(SM_CXPADDEDBORDER,dpi);int y=GetSystemMetricsForDpi(SM_CYSIZEFRAME,dpi)+GetSystemMetricsForDpi(SM_CXPADDEDBORDER,dpi);edge={x,y,x,y};}
  client={window.left+edge.left,window.top+edge.top,window.right-edge.right,window.bottom-edge.bottom};
 }

 bool apply(HWND w,HWND child){
  if(owned)return target==w;if(IsZoomed(w)||IsIconic(w)){error=5;return false;}target=w;island=child;before=layout(w,child);RECT window{};GetWindowRect(w,&window);originalDpi=GetDpiForWindow(w);originalMaximized=IsZoomed(w)!=FALSE;
  insets={before.origin.x-window.left,before.origin.y-window.top,window.right-before.origin.x-before.client.right,window.bottom-before.origin.y-before.client.bottom};caption=GetWindowLongPtrW(w,GWL_STYLE)&Mask;
  if(!caption){error=1;target=island=nullptr;return false;}
  SetLastError(0);auto previous=SetWindowLongPtrW(w,GWL_STYLE,GetWindowLongPtrW(w,GWL_STYLE)&~Mask);
  if(!previous&&GetLastError()){error=2;target=island=nullptr;return false;}
  owned=true;
  if(!SetWindowPos(w,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED)){error=3;restore();return false;}
  if(!equal(before,layout(w,child))){error=4;restore();return false;}
  return true;
 }
 bool restore(){
  if(!owned)return true;
  if(!IsWindow(target)){owned=false;target=island=nullptr;return true;}
  const auto style=GetWindowLongPtrW(target,GWL_STYLE);
  // Respect another owner reintroducing a caption meanwhile.
  if(!(style&Mask)){
   SetLastError(0);auto previous=SetWindowLongPtrW(target,GWL_STYLE,style|caption);
   if(!previous&&GetLastError())return false;
   if(!SetWindowPos(target,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED))return false;
  }
  owned=false;target=island=nullptr;return true;
 }
};
}
