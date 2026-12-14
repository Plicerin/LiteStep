#pragma once
#include "theme.hpp"
#include <gdiplus.h>
namespace DecorationRaster {
inline Gdiplus::Color color(COLORREF c,BYTE a=255){return {a,GetRValue(c),GetGValue(c),GetBValue(c)};}
inline COLORREF mix(COLORREF a,COLORREF b,int n){return RGB((GetRValue(a)*(255-n)+GetRValue(b)*n)/255,(GetGValue(a)*(255-n)+GetGValue(b)*n)/255,(GetBValue(a)*(255-n)+GetBValue(b)*n)/255);}
inline void path(Gdiplus::GraphicsPath& p,Gdiplus::RectF r,float radius){
 if(radius<=0){p.AddRectangle(r);return;}float d=(std::min)(2*radius,(std::min)(r.Width,r.Height));
 p.AddArc(r.X,r.Y,d,d,180,90);p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);p.CloseFigure();
}
// Generic raster primitives only: no theme names, application classes or state
// persistence. Paint at the actual DPI and pixel dimensions, never stretch art.
inline bool draw(const DecorationTheme::Theme& t,HDC dc,RECT rect,int which,bool down,bool hover,bool disabled,bool active,bool restore,UINT dpi){
 using namespace Gdiplus;const int w=rect.right-rect.left,h=rect.bottom-rect.top;if(w<=0||h<=0)return false;
 HDC memory=CreateCompatibleDC(dc);if(!memory)return false;HBITMAP bitmap=CreateCompatibleBitmap(dc,w,h);if(!bitmap){DeleteDC(memory);return false;}auto old=SelectObject(memory,bitmap);
 SetDCBrushColor(memory,t.title);RECT whole{0,0,w,h};FillRect(memory,&whole,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 const float s=dpi/96.0f;auto base=t.face[which];if(!active)base=mix(base,t.inactive,t.inactiveMix);if(disabled)base=mix(base,t.inactive,t.disabledMix);if(hover&&!disabled)base=mix(base,t.hover,t.hoverMix);
 {
  Graphics g(memory);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
  const float radius=t.radius*s,inset=(std::max)(1.0f,t.bevelWidth*s);
  RectF rim(.5f,.5f,w-1.0f,h-(t.bevel?1.5f*s:1.0f));GraphicsPath outline;path(outline,rim,radius);
  if(t.bevel){
   GraphicsPath shadow;path(shadow,RectF(rim.X,rim.Y+s,rim.Width,rim.Height),radius);SolidBrush shade(color(t.shadow,220));g.FillPath(&shade,&shadow);
   LinearGradientBrush bevel(PointF(0,rim.Y),PointF(0,rim.GetBottom()),color(mix(base,down?t.shadow:t.highlight,155)),color(mix(base,down?t.highlight:t.shadow,down?65:170)));g.FillPath(&bevel,&outline);
   RectF face(rim.X+inset,rim.Y+inset+(down?.65f*s:0),rim.Width-2*inset,rim.Height-2*inset-(down?.65f*s:0));GraphicsPath inner;path(inner,face,(std::max)(0.0f,radius-inset));
   LinearGradientBrush fill(PointF(0,face.Y),PointF(0,face.GetBottom()),color(t.highlight),color(t.shadow));
   Color colors[4]={color(mix(base,down?t.shadow:t.highlight,down?80:65)),color(mix(base,down?t.shadow:t.highlight,down?35:18)),color(base),color(mix(base,t.shadow,down?18:65))};REAL stops[4]={0,.25f,.6f,1};fill.SetInterpolationColors(colors,stops,4);g.FillPath(&fill,&inner);
   Pen edge(color(t.shadow,disabled?35:65),(std::max)(.7f,s*.7f));g.DrawPath(&edge,&inner);
   if(!down){Pen shine(color(t.highlight,disabled?35:105),(std::max)(.8f,s*.8f));g.DrawLine(&shine,face.X+radius*.65f,face.Y+.35f*s,face.GetRight()-radius*.65f,face.Y+.35f*s);}
  }else{
   SolidBrush fill(color(down?mix(base,t.shadow,60):base));g.FillPath(&fill,&outline);Pen edge(color(mix(base,down?t.shadow:t.highlight,80)),inset);g.DrawPath(&edge,&outline);
  }
  float offset=down?t.pressOffset*s:0,cx=float(w/2)+.5f+offset,cy=float(h/2)-.5f+offset,d=t.glyphSize*s;
  Pen glyph(color(disabled?t.disabledInk:t.ink[which]),(std::max)(1.0f,t.glyphStroke*s));glyph.SetLineJoin(LineJoinMiter);
  if(which==0){g.SetSmoothingMode(SmoothingModeNone);g.DrawLine(&glyph,cx-d,cy+2*s,cx+d,cy+2*s);}
  else if(which==1){g.SetSmoothingMode(SmoothingModeNone);if(restore){g.DrawLine(&glyph,cx-d+2*s,cy-d-2*s,cx+d+2*s,cy-d-2*s);g.DrawLine(&glyph,cx+d+2*s,cy-d-2*s,cx+d+2*s,cy+d-2*s);}g.DrawRectangle(&glyph,cx-d,cy-d,2*d,2*d);}
  else{glyph.SetWidth((std::max)(1.2f,1.2f*t.glyphStroke*s));g.DrawLine(&glyph,cx-d,cy-d,cx+d,cy+d);g.DrawLine(&glyph,cx+d,cy-d,cx-d,cy+d);}
 }
 bool ok=BitBlt(dc,rect.left,rect.top,w,h,memory,0,0,SRCCOPY)!=FALSE;SelectObject(memory,old);DeleteObject(bitmap);DeleteDC(memory);return ok;
}
}
