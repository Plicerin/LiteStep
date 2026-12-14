#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <algorithm>

namespace SlateLocal {
// One geometry contract for cooperative frames and tabbed-window adapters.
// Preserve the accepted frame's pixel rounding, including 125% scaling.
inline RECT captionButtonRect(RECT client,int which,UINT dpi,LONG rowBottom){
 auto px=[&](int value){return MulDiv(value,dpi,96);};
 const LONG width=px(39),height=px(38)-2*px(6),gap=px(5);
 const LONG right=client.right-px(8)-(2-which)*(width+gap);
 const LONG top=(rowBottom-height)/2;
 return {right-width,top,right,top+height};
}
inline Gdiplus::Color artColor(COLORREF c){return Gdiplus::Color(255,GetRValue(c),GetGValue(c),GetBValue(c));}
inline COLORREF artBlend(COLORREF a,COLORREF b,int n){return RGB((GetRValue(a)*(255-n)+GetRValue(b)*n)/255,(GetGValue(a)*(255-n)+GetGValue(b)*n)/255,(GetBValue(a)*(255-n)+GetBValue(b)*n)/255);}
inline void roundedPath(Gdiplus::GraphicsPath& path,Gdiplus::RectF r,float radius){
 const float d=(std::min)(2*radius,(std::min)(r.Width,r.Height));
 path.AddArc(r.X,r.Y,d,d,180,90);path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
 path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);path.CloseFigure();
}
// Native-size vector artwork. The temporary surface prevents intermediate
// brush passes from being shown, and is copied 1:1 (never stretched).
inline bool drawCaptionArt(HDC target,RECT rect,int which,bool down,bool hover,bool disabled,bool active,bool restore,UINT dpi,COLORREF background=CLR_INVALID){
 using namespace Gdiplus;
 const int width=rect.right-rect.left,height=rect.bottom-rect.top;if(width<=0||height<=0)return true;
 HDC memory=CreateCompatibleDC(target);if(!memory)return false;
 HBITMAP bitmap=CreateCompatibleBitmap(target,width,height);if(!bitmap){DeleteDC(memory);return false;}
 auto old=SelectObject(memory,bitmap);const float s=dpi/96.0f;
 COLORREF base=which==0?RGB(69,88,109):which==1?RGB(49,89,123):RGB(184,158,99);
 if(!active)base=artBlend(base,RGB(31,41,53),45);if(disabled)base=artBlend(base,RGB(31,41,53),150);
 if(hover&&!disabled)base=artBlend(base,RGB(245,250,255),30);
 const COLORREF title=active?RGB(43,63,81):RGB(31,42,54);
 // Match the title gradient behind the rounded silhouette; no dark square.
 for(int y=0;y<height;++y){int pos=MulDiv(6,dpi,96)+y,total=(std::max)(1,MulDiv(38,dpi,96)-1);
  auto color=artBlend(artBlend(title,RGB(255,255,255),16),artBlend(title,RGB(0,0,0),25),pos*255/total);
  SetDCBrushColor(memory,background==CLR_INVALID?color:background);RECT row{0,y,width,y+1};FillRect(memory,&row,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
 }
 {
  Graphics g(memory);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
  const float inset=(std::max)(1.0f,s),radius=4.0f*s;
  RectF rim(.5f,.5f,width-1.0f,height-1.5f*s);
  GraphicsPath shadow;roundedPath(shadow,RectF(rim.X,rim.Y+1.0f*s,rim.Width,rim.Height),radius);
  SolidBrush shadowBrush(Color(220,8,16,23));g.FillPath(&shadowBrush,&shadow);
  GraphicsPath outline;roundedPath(outline,rim,radius);
  LinearGradientBrush bevel(PointF(0,rim.Y),PointF(0,rim.GetBottom()),
   artColor(artBlend(base,down?RGB(0,0,0):RGB(255,255,255),155)),
   artColor(artBlend(base,down?RGB(255,255,255):RGB(0,0,0),down?65:170)));
  g.FillPath(&bevel,&outline);
  RectF face(rim.X+inset,rim.Y+inset+(down?.65f*s:0),rim.Width-2*inset,rim.Height-2*inset-(down?.65f*s:0));
  GraphicsPath facePath;roundedPath(facePath,face,(std::max)(1.0f,radius-inset));
  LinearGradientBrush faceBrush(PointF(0,face.Y),PointF(0,face.GetBottom()),Color(255,255,255),Color(0,0,0));
  Color colors[4]={artColor(artBlend(base,down?RGB(0,0,0):RGB(255,255,255),down?80:65)),
   artColor(artBlend(base,down?RGB(0,0,0):RGB(255,255,255),down?35:18)),
   artColor(base),artColor(artBlend(base,RGB(0,0,0),down?18:65))};
  REAL stops[4]={0,.25f,.6f,1};faceBrush.SetInterpolationColors(colors,stops,4);g.FillPath(&faceBrush,&facePath);
  // A thin face edge and lit upper lip describe a physical bevel, rather than
  // an unrelated hover rectangle around the entire control.
  Pen innerEdge(Color(disabled?35:65,8,16,23),(std::max)(.7f,s*.7f));g.DrawPath(&innerEdge,&facePath);
  if(!down){Pen shine(Color(disabled?35:105,255,255,255),(std::max)(.8f,s*.8f));
   g.DrawLine(&shine,face.X+radius*.65f,face.Y+.35f*s,face.GetRight()-radius*.65f,face.Y+.35f*s);}
  const float offset=down?s:0;float cx=float(width/2)+.5f+offset,cy=float(height/2)-.5f+offset,d=4.0f*s;
  const COLORREF ink=disabled?RGB(133,146,156):which==2?RGB(25,39,49):RGB(241,247,252);
  Pen glyph(artColor(ink),(std::max)(1.0f,s));glyph.SetLineJoin(LineJoinMiter);
  if(which==0){g.SetSmoothingMode(SmoothingModeNone);g.DrawLine(&glyph,cx-d,cy+2*s,cx+d,cy+2*s);}
  else if(which==1){g.SetSmoothingMode(SmoothingModeNone);
   if(restore){g.DrawLine(&glyph,cx-d+2*s,cy-d-2*s,cx+d+2*s,cy-d-2*s);g.DrawLine(&glyph,cx+d+2*s,cy-d-2*s,cx+d+2*s,cy+d-2*s);}
   g.DrawRectangle(&glyph,cx-d,cy-d,2*d,2*d);
  }else{glyph.SetWidth((std::max)(1.2f,1.2f*s));g.DrawLine(&glyph,cx-d,cy-d,cx+d,cy+d);g.DrawLine(&glyph,cx+d,cy-d,cx-d,cy+d);}
 }
 const bool copied=BitBlt(target,rect.left,rect.top,width,height,memory,0,0,SRCCOPY)!=FALSE;
 SelectObject(memory,old);DeleteObject(bitmap);DeleteDC(memory);return copied;
}
}
