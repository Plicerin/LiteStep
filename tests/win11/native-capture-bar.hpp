#pragma once
#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>
#include "native-shell-theme.hpp"
namespace ScreenCapture {
// Draw text at its final monitor DPI; there are no scaled bitmap decorations.
class CaptureBar {
    HFONT font=nullptr,bold=nullptr;
    RECT monitor={};UINT dpi=96;
    RECT title={},instruction={},helpText={};
    bool branded=true,highContrast=false;
    int px(int n)const{return MulDiv(n,dpi,96);}
    static void fill(HDC dc,RECT r,COLORREF c){SetDCBrushColor(dc,c);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
    static int width(HDC dc,const wchar_t* text){SIZE s={};GetTextExtentPoint32W(dc,text,int(wcslen(text)),&s);return s.cx;}
    static constexpr const wchar_t* hint=L"Select an area \u00b7 Esc to cancel";
    static constexpr const wchar_t* keys=L"Arrow keys move the selection end. Shift moves 10 pixels.\nSpace sets the start. Enter copies. Esc cancels.";
public:
    ShellUI::Theme theme;
    RECT frame={},helpButton={};bool expanded=false,hot=false,pressed=false;
    ~CaptureBar(){if(font)DeleteObject(font);if(bold)DeleteObject(bold);}
    void initialize(RECT area,UINT scale,const ShellUI::Theme& value){
        monitor=area;dpi=scale?scale:96;theme=value;expanded=hot=pressed=false;
        HIGHCONTRASTW hc={sizeof(hc)};SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0);
        highContrast=(hc.dwFlags&HCF_HIGHCONTRASTON)!=0;
        if(highContrast){theme.background=GetSysColor(COLOR_WINDOW);theme.text=GetSysColor(COLOR_WINDOWTEXT);theme.button=GetSysColor(COLOR_BTNFACE);theme.hover=theme.accent=GetSysColor(COLOR_HIGHLIGHT);}
        if(font)DeleteObject(font);if(bold)DeleteObject(bold);
        font=CreateFontW(-px(theme.size),0,0,0,theme.weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,theme.font.c_str());
        bold=CreateFontW(-px(theme.size),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,theme.font.c_str());
        arrange();
    }
    void arrange(){
        HDC dc=CreateCompatibleDC(nullptr);auto old=SelectObject(dc,font);
        int padding=px(16),gap=px(16),buttonWidth=width(dc,L"Help  F1")+px(24);
        int hintWidth=width(dc,hint);SelectObject(dc,bold);int titleWidth=width(dc,L"LightStep");SelectObject(dc,font);
        int available=(std::max)(1,int(monitor.right-monitor.left)-px(32));
        int wanted=padding*2+titleWidth+gap*2+hintWidth+gap+buttonWidth;
        int barWidth=(std::min)(wanted,available);branded=wanted<=available;
        int textWidth=(std::max)(1,barWidth-padding*2-buttonWidth-gap-(branded?titleWidth+gap*2:0));
        RECT measured={0,0,textWidth,0};DrawTextW(dc,hint,-1,&measured,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        int rowHeight=(std::max)(px(48),int(measured.bottom)+px(20));
        int x=monitor.left+(monitor.right-monitor.left-barWidth)/2,y=monitor.top+px(20);
        frame={x,y,x+barWidth,y+rowHeight};
        helpButton={frame.right-padding-buttonWidth,y+px(8),frame.right-padding,y+rowHeight-px(8)};
        title={x+padding,y,x+padding+titleWidth,y+rowHeight};
        instruction={x+padding+(branded?titleWidth+gap*2:0),y+(rowHeight-measured.bottom)/2,helpButton.left-gap,0};instruction.bottom=instruction.top+measured.bottom;
        helpText={x+padding,frame.bottom+px(12),frame.right-padding,0};
        if(expanded){RECT size={0,0,helpText.right-helpText.left,0};DrawTextW(dc,keys,-1,&size,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);helpText.bottom=helpText.top+size.bottom;frame.bottom=helpText.bottom+padding;}
        SelectObject(dc,old);DeleteDC(dc);
    }
    void toggle(){expanded=!expanded;arrange();}
    void draw(HDC dc)const{
        int saved=SaveDC(dc);fill(dc,frame,theme.background);SetDCBrushColor(dc,theme.hover);FrameRect(dc,&frame,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        RECT accent=frame;accent.right=accent.left+px(3);fill(dc,accent,theme.accent);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,theme.text);
        if(branded){SelectObject(dc,bold);RECT r=title;DrawTextW(dc,L"LightStep",-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);RECT separator={title.right+px(16),title.top+px(16),title.right+px(16)+1,title.bottom-px(16)};fill(dc,separator,theme.hover);}
        SelectObject(dc,font);RECT r=instruction;DrawTextW(dc,hint,-1,&r,DT_WORDBREAK|DT_NOPREFIX);
        fill(dc,helpButton,pressed?theme.accent:hot?theme.hover:theme.button);SetDCBrushColor(dc,theme.hover);FrameRect(dc,&helpButton,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        if(highContrast)SetTextColor(dc,GetSysColor((pressed||hot)?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT));
        r=helpButton;DrawTextW(dc,expanded?L"Hide  F1":L"Help  F1",-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        SetTextColor(dc,theme.text);
        if(expanded){RECT line={frame.left+px(16),helpText.top-px(12),frame.right-px(16),helpText.top-px(12)+1};fill(dc,line,theme.button);r=helpText;DrawTextW(dc,keys,-1,&r,DT_WORDBREAK|DT_NOPREFIX);}
        RestoreDC(dc,saved);
    }
};
}
