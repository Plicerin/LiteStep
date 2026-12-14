#pragma once
#include "native-shell-dialog.hpp"
class NativeCalendar : public ShellUI::Dialog {
    static LRESULT CALLBACK monthProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto self=reinterpret_cast<NativeCalendar*>(data);auto result=DefSubclassProc(h,m,w,l);
        if(self->painting.custom()&&(m==WM_PAINT||m==WM_PRINTCLIENT||m==WM_PRINT)){
            HDC dc=m==WM_PAINT?GetDC(h):reinterpret_cast<HDC>(w);int saved=SaveDC(dc);auto& t=self->painting.theme;SelectObject(dc,self->font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,t.text);
            // The classic month control otherwise uses its dark title background
            // as the weekday text color. Keep its native hit testing/navigation.
            for(int column=0;column<7;++column){wchar_t name[64]={};MCGRIDINFO grid={sizeof(grid)};grid.dwPart=MCGIP_CALENDARCELL;grid.dwFlags=MCGIF_RECT|MCGIF_NAME;grid.iCalendar=0;grid.iRow=-1;grid.iCol=column;grid.pszName=name;grid.cchName=64;
                if(MonthCal_GetCalendarGridInfo(h,&grid)){SetDCBrushColor(dc,t.background);FillRect(dc,&grid.rc,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));DrawTextW(dc,name,-1,&grid.rc,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);}}
            RestoreDC(dc,saved);if(m==WM_PAINT)ReleaseDC(h,dc);
        }
        if(m==WM_NCDESTROY)RemoveWindowSubclass(h,monthProc,id);return result;
    }
    void initialize()override{auto month=control(MONTHCAL_CLASSW,L"Calendar",201,WS_TABSTOP|MCS_NOTODAYCIRCLE);SetWindowSubclass(month,monthProc,1,reinterpret_cast<DWORD_PTR>(this));control(L"BUTTON",L"&Today",202,WS_TABSTOP);control(L"BUTTON",L"Close",IDCANCEL,WS_TABSTOP);SetPropW(window,L"LiteStep.Calendar",reinterpret_cast<HANDLE>(1));}
    void styled()override{
        auto month=GetDlgItem(window,201);if(!painting.custom())return;SetWindowTheme(month,L"",L"");auto& t=painting.theme;
        MonthCal_SetColor(month,MCSC_BACKGROUND,t.background);MonthCal_SetColor(month,MCSC_MONTHBK,t.background);MonthCal_SetColor(month,MCSC_TEXT,t.text);MonthCal_SetColor(month,MCSC_TITLEBK,t.accent);MonthCal_SetColor(month,MCSC_TITLETEXT,t.text);MonthCal_SetColor(month,MCSC_TRAILINGTEXT,RGB((GetRValue(t.text)+GetRValue(t.background))/2,(GetGValue(t.text)+GetGValue(t.background))/2,(GetBValue(t.text)+GetBValue(t.background))/2));
        layout();
    }
    void layout()override{
        RECT minimum={};MonthCal_GetMinReqRect(GetDlgItem(window,201),&minimum);int width=(std::max)(px(310),static_cast<int>(minimum.right)),height=minimum.bottom;
        SetWindowPos(GetDlgItem(window,201),nullptr,px(16),px(16),width,height,SWP_NOZORDER|SWP_NOACTIVATE);
        int logicalWidth=MulDiv(width,96,painting.dpi)+32,logicalHeight=MulDiv(height,96,painting.dpi)+80;place(202,16,logicalHeight-48,100,32);place(IDCANCEL,logicalWidth-116,logicalHeight-48,100,32);size(logicalWidth,logicalHeight);
    }
    bool command(int id,int)override{if(id==202){SYSTEMTIME today;GetLocalTime(&today);MonthCal_SetCurSel(GetDlgItem(window,201),&today);SetFocus(GetDlgItem(window,201));return true;}return false;}
public:
    bool toggle(const RECT& anchor){if(handle()){close();return true;}INITCOMMONCONTROLSEX c={sizeof(c),ICC_DATE_CLASSES};if(!InitCommonControlsEx(&c))return false;return show(L"Calendar - LiteStep",&anchor);}
};
