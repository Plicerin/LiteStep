#pragma once
#include <windows.h>

namespace SlatePreview {
// Retain native-size pixels across position-only layout passes. Rendering and
// allocation are needed only when size, DPI, or visual state changes.
struct CaptionPixels {
 HDC dc=nullptr;HBITMAP bitmap=nullptr;HGDIOBJ previous=nullptr;
 SIZE size{};unsigned long long key=0;bool valid=false;unsigned renders=0,uploads=0;
 CaptionPixels()=default;CaptionPixels(CaptionPixels const&)=delete;CaptionPixels& operator=(CaptionPixels const&)=delete;
 void reset(){if(dc&&previous)SelectObject(dc,previous);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);dc=nullptr;bitmap=nullptr;previous=nullptr;size={};valid=false;}
 ~CaptionPixels(){reset();}
 bool republish(HWND child,DWORD& error){
  if(!valid||!dc){error=ERROR_INVALID_DATA;return false;}
  POINT source{};
  if(!UpdateLayeredWindow(child,nullptr,nullptr,&size,dc,&source,0,nullptr,ULW_OPAQUE)){error=GetLastError();return false;}
  ++uploads;error=0;return true;
 }
 template<class Paint> bool present(HWND child,unsigned long long state,Paint paint,DWORD& error,SIZE requested={}){
  RECT r{};if(!GetClientRect(child,&r)){error=GetLastError();return false;}
  SIZE next=requested.cx>0&&requested.cy>0?requested:SIZE{r.right,r.bottom};
  if(next.cx<=0||next.cy<=0){error=ERROR_INVALID_PARAMETER;return false;}
  if(valid&&size.cx==next.cx&&size.cy==next.cy&&key==state){error=0;return true;}
  if(!dc||size.cx!=next.cx||size.cy!=next.cy){
   reset();dc=CreateCompatibleDC(nullptr);BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
   info.bmiHeader.biWidth=next.cx;info.bmiHeader.biHeight=-next.cy;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
   void* bits=nullptr;if(dc)bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
   if(!dc||!bitmap){error=GetLastError();reset();return false;}previous=SelectObject(dc,bitmap);size=next;
  }
  valid=false;
  if(!paint(dc,RECT{0,0,next.cx,next.cy})){error=GetLastError();return false;}++renders;
  POINT source{};
  // Submit prepared pixels and their new size together. Never expose a resized
  // empty layer first, and never stretch the previous bitmap to fit.
  if(!UpdateLayeredWindow(child,nullptr,nullptr,&next,dc,&source,0,nullptr,ULW_OPAQUE)){error=GetLastError();return false;}
  ++uploads;key=state;valid=true;error=0;return true;
 }
};
// Supply actual pixels to the compositor for a child HWND. A child keeps its
// parent-relative position during dragging; no tracking popup or screen copy.
// Opaque presentation includes the rail-colored pixels outside the rounded
// button face, avoiding premultiplied-alpha and GDI alpha-channel ambiguity.
template<class Paint>
bool presentCaptionChild(HWND child, Paint paint, DWORD& error) {
 RECT r{};if(!GetClientRect(child,&r)){error=GetLastError();return false;}
 const LONG width=r.right,height=r.bottom;
 if(width<=0||height<=0){error=ERROR_INVALID_PARAMETER;return false;}
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
 info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 void* bits=nullptr;auto dc=CreateCompatibleDC(nullptr);
 auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
 if(!dc||!bitmap){error=GetLastError();if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return false;}
 auto old=SelectObject(dc,bitmap);bool ok=paint(dc,r);
 if(ok){POINT source{};SIZE size{width,height};
  // Null destination preserves the child's parent-relative position. No
  // desktop coordinates, resampling, or activation are involved.
  ok=UpdateLayeredWindow(child,nullptr,nullptr,&size,dc,&source,0,nullptr,ULW_OPAQUE)!=FALSE;
 }
 error=ok?ERROR_SUCCESS:GetLastError();
 SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);return ok;
}
}
