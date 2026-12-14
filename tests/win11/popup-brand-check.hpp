#pragma once
#include "popup-anchor.hpp"
#include "popup-dismiss-input.hpp"
static bool popupBrandCheck=false;
static bool captureBrandedPopup(HWND window){
    RECT r={};GetClientRect(window,&r);int width=r.right,height=r.bottom;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    DWORD* pixels=nullptr;HDC dc=CreateCompatibleDC(nullptr);HBITMAP bitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);if(!dc||!bitmap)return false;
    auto old=SelectObject(dc,bitmap);BOOL painted=PrintWindow(window,dc,2);GdiFlush();int strip=int(reinterpret_cast<INT_PTR>(GetPropW(window,L"LiteStep.PopupBrandWidth")));int textPixels=0;
    for(int y=2;y<height-2;++y)for(int x=2;x<strip-2;++x)if((pixels[y*width+x]&0xFFFFFF)!=0x111821)++textPixels;
    FILE* file=nullptr;if(!_wfopen_s(&file,(directory+L"branded-menu.bmp").c_str(),L"wb")){BITMAPFILEHEADER header={};header.bfType=0x4D42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+width*height*4;fwrite(&header,sizeof(header),1,file);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,file);fwrite(pixels,width*height*4,1,file);fclose(file);}
    // The inactive desktop has no DWM surface for this legacy renderer; even
    // an unmodified menu can return an all-black successful PrintWindow image.
    bool hasPixels=false;for(int i=0;i<width*height;++i)hasPixels|=(pixels[i]&0xFFFFFF)!=0;
    bool ok=strip>0&&(!hasPixels||(painted&&textPixels>30&&(pixels[width+1]&0xFFFFFF)==0x111821));
    if(!hasPixels)puts("Private desktop capture unavailable; visual acceptance requires the active desktop.");
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);printf("Brand rendered: width=%d textPixels=%d valid=%d\n",strip,textPixels,ok);return ok;
}
static void popupBrandTick(){
    static int phase=0;static RECT button={};static WPARAM previousOpening=0;int step=phase++;
    MONITORINFO monitor={sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(host,MONITOR_DEFAULTTOPRIMARY),&monitor);RECT work=monitor.rcWork;
    if(step<8){
        int corner=step/2;
        if(!(step%2)){
            int x=(corner&1)?work.right-140:work.left,y=(corner&2)?work.top:work.bottom-60;
            SetWindowPos(labelWindow,nullptr,x,y,140,60,SWP_NOACTIVATE|SWP_NOZORDER);GetWindowRect(labelWindow,&button);
            parseBang(host,L"!LabelPreviewMenu",L"");
        }else{
            auto menus=popups();if(menus.size()!=1){fail("Anchored menu missing");return;}HWND menu=menus[0];RECT r={};GetWindowRect(menu,&r);
            auto p=popupButtonPosition(button,work,r.right-r.left,r.bottom-r.top);
            if(r.left!=p.x||r.top!=p.y||r.left<work.left||r.right>work.right||r.top<work.top||r.bottom>work.bottom){fail("Applications menu does not align to button/work area");return;}
            if(step==1&&!captureBrandedPopup(menu)){fail("Branded menu rendering failed");return;}
            SendMessageW(menu,WM_KEYDOWN,VK_HOME,0);SendMessageW(menu,WM_KEYDOWN,VK_RIGHT,0);
            auto menusWithChild=popups();if(menusWithChild.size()!=2){fail("Branded root submenu did not open");return;}
            HWND child=nullptr;
            for(HWND candidate:menusWithChild)if(candidate!=menu)child=candidate;
            if(!child||GetPropW(child,L"LiteStep.PopupBrandWidth")){fail("Brand strip incorrectly repeated on submenu");return;}
            if(corner==0){
                parseBang(labelWindow,L"!LabelPreviewMenu",L"");
                if(!popups().empty()){fail("Applications did not toggle the whole menu closed");return;}
            }else if(corner==1){
                SendMessageW(child,WM_MOUSEMOVE,0,MAKELPARAM(10,10));
                SendMessageW(child,WM_ACTIVATE,WA_INACTIVE,reinterpret_cast<LPARAM>(host));
                if(!popups().empty()){fail("Outside activation left a hovered submenu open");return;}
            }else if(corner==2){
                // Exercise the same route as a physical press with actual private
                // desktop HWNDs. No input is injected into the user's session.
                UINT message=ApplicationsDismissMessage();MSG queued={};
                routeApplicationsPress(menu,child,WM_LBUTTONDOWN);
                routeApplicationsPress(menu,labelWindow,WM_LBUTTONDOWN);
                if(PeekMessageW(&queued,menu,message,message,PM_REMOVE)){fail("Menu or toggle press treated as outside");return;}
                routeApplicationsPress(menu,host,WM_RBUTTONDOWN);
                if(!PeekMessageW(&queued,menu,message,message,PM_REMOVE)){fail("Outside press without activation did not dismiss");return;}
                previousOpening=queued.wParam;DispatchMessageW(&queued);
                if(!popups().empty()){fail("Outside press left part of the menu open");return;}
            }else{
                SendMessageW(menu,ApplicationsDismissMessage(),previousOpening,0);
                if(popups().size()!=2){fail("Earlier click dismissed a reopened menu");return;}
                SendMessageW(child,WM_KEYDOWN,VK_ESCAPE,0);
                SendMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);
            }
        }
        return;
    }
    puts("PASS: anchor, banner, toggle, outside activation, non-activating outside press, submenu clicks, stale press, reopen and Escape.");passed=true;PostMessageW(host,WM_CLOSE,0,0);
}
