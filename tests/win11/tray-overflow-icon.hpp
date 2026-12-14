#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <vector>
// Rasterize vector strokes directly into the final physical-pixel icon. Never
// enlarge a small bitmap: fractional DPI sizes need uniform diagonal coverage.
inline HICON CreateTrayMoreIcon(int size,DWORD foreground,DWORD outlineColor){
    if(size<8||size>512)return nullptr;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=size;info.bmiHeader.biHeight=-size;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    DWORD* pixels=nullptr;
    HBITMAP color=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
    std::vector<BYTE> maskBits(((size+15)/16)*2*size,0);
    HBITMAP mask=CreateBitmap(size,size,1,1,maskBits.data());
    if(!color||!mask){if(color)DeleteObject(color);if(mask)DeleteObject(mask);return nullptr;}
    const double scale=size/20.0,center=size/2.0,radius=.75*scale,edgeRadius=radius+.35*scale;
    auto distance=[](double x,double y,double ax,double ay,double bx,double by){
        double dx=bx-ax,dy=by-ay,t=((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy);
        t=(std::max)(0.0,(std::min)(1.0,t));dx=x-(ax+t*dx);dy=y-(ay+t*dy);return dx*dx+dy*dy;
    };
    constexpr int samples=8,total=samples*samples;
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        unsigned a=0,r=0,g=0,b=0;
        for(int sy=0;sy<samples;++sy)for(int sx=0;sx<samples;++sx){
            double px=x+(sx+.5)/samples,py=y+(sy+.5)/samples,d=1e9;
            for(double offset:{-3.25,3.25}){
                double left=center+(offset-2.25)*scale,tip=left+4.5*scale;
                d=(std::min)(d,distance(px,py,left,center-4.5*scale,tip,center));
                d=(std::min)(d,distance(px,py,tip,center,left,center+4.5*scale));
            }
            if(d>edgeRadius*edgeRadius)continue;
            DWORD c=d<=radius*radius?foreground:outlineColor;
            a+=255;r+=(c>>16)&255;g+=(c>>8)&255;b+=c&255;
        }
        // HICON uses premultiplied BGRA, including partially covered edge pixels.
        pixels[y*size+x]=((a+total/2)/total<<24)|((r+total/2)/total<<16)|((g+total/2)/total<<8)|(b+total/2)/total;
    }
    ICONINFO icon={};icon.fIcon=TRUE;icon.hbmColor=color;icon.hbmMask=mask;
    HICON result=CreateIconIndirect(&icon);DeleteObject(color);DeleteObject(mask);return result;
}
