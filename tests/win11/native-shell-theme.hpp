#pragma once
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"uxtheme.lib")
namespace ShellUI {
// Presentation comes from the shared theme compiler, never from a theme ID.
struct Theme {
    COLORREF background=RGB(32,40,51),text=RGB(241,245,250),input=RGB(23,28,36);
    COLORREF button=RGB(34,42,54),hover=RGB(53,77,104),accent=RGB(41,77,112);
    std::wstring font=L"Segoe UI";int size=13,weight=400;
    using ReadString=BOOL(__cdecl*)(LPCWSTR,LPWSTR,LPCWSTR,int);
    using ReadInt=int(__cdecl*)(LPCWSTR,int);
    static COLORREF parse(const wchar_t* value,COLORREF fallback){
        std::wstring s=value;if(s.size()==9&&s[0]==L'#')s.erase(0,1);else if(s.size()==10&&s.substr(0,2)==L"0x")s.erase(0,2);else return fallback;
        if(s.substr(0,2)!=L"FF"&&s.substr(0,2)!=L"ff")return fallback;
        if(s.find_first_not_of(L"0123456789abcdefABCDEF")!=s.npos)return fallback;
        auto n=wcstoul(s.c_str(),nullptr,16);return RGB((n>>16)&255,(n>>8)&255,n&255);
    }
    void load(ReadString read,ReadInt integer){
        auto color=[&](const wchar_t* key,COLORREF& target){wchar_t value[64]={};read(key,value,L"",64);target=parse(value,target);};
        color(L"RunColor",background);color(L"RunTextColor",text);color(L"RunInputColor",input);
        color(L"RunButtonColor",button);color(L"RunHoverColor",hover);color(L"RunAccentColor",accent);
        wchar_t family[LF_FACESIZE]={};read(L"RunFont",family,L"Segoe UI",LF_FACESIZE);if(family[0])font=family;
        size=(std::max)(11,(std::min)(16,integer(L"RunFontSize",13)));
        int requested=integer(L"RunFontWeight",400);weight=requested==600||requested==700?requested:400;
    }
};
class Painting {
    HBRUSH background=nullptr,input=nullptr;bool enabled=true;
    int px(HWND,int n)const{return MulDiv(n,dpi,96);}
    static void fill(HDC dc,RECT r,COLORREF color){SetDCBrushColor(dc,color);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
    static void border(HDC dc,RECT r,COLORREF color,int width=1){for(int i=0;i<width;++i){SetDCBrushColor(dc,color);FrameRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));InflateRect(&r,-1,-1);}}
    void comboFrame(HWND h,HDC dc){
        COMBOBOXINFO info={sizeof(info)};GetComboBoxInfo(h,&info);RECT r;GetClientRect(h,&r);
        bool focused=GetFocus()==h||IsChild(h,GetFocus());
        fill(dc,info.rcButton,SendMessageW(h,CB_GETDROPPEDSTATE,0,0)?theme.hover:theme.button);
        int x=(info.rcButton.left+info.rcButton.right)/2,y=(info.rcButton.top+info.rcButton.bottom)/2;
        HPEN pen=CreatePen(PS_SOLID,(std::max)(1,px(h,1)),theme.text);auto old=SelectObject(dc,pen);
        MoveToEx(dc,x-px(h,4),y-px(h,2),nullptr);LineTo(dc,x,y+px(h,2));LineTo(dc,x+px(h,4),y-px(h,2));SelectObject(dc,old);DeleteObject(pen);
        border(dc,r,focused?theme.hover:theme.button,focused?2:1);
    }
    static LRESULT CALLBACK comboProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto self=reinterpret_cast<Painting*>(data);auto result=DefSubclassProc(h,m,w,l);
        if(m==WM_PAINT||m==WM_PRINTCLIENT||m==WM_PRINT){HDC dc=m==WM_PAINT?GetDC(h):reinterpret_cast<HDC>(w);self->comboFrame(h,dc);if(m==WM_PAINT)ReleaseDC(h,dc);}
        if(m==WM_NCDESTROY)RemoveWindowSubclass(h,comboProc,id);return result;
    }
public:
    Theme theme;UINT dpi=96;
    bool custom()const{return enabled;}
    void styleCombo(HWND combo){if(enabled&&combo){SetWindowTheme(combo,L"",L"");SetWindowSubclass(combo,comboProc,1,reinterpret_cast<DWORD_PTR>(this));}}
    void release(){if(background)DeleteObject(background);if(input)DeleteObject(input);background=input=nullptr;}
    ~Painting(){release();}
    void initialize(HWND h,HWND combo){
        release();HIGHCONTRASTW hc={sizeof(hc)};SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0);enabled=!(hc.dwFlags&HCF_HIGHCONTRASTON);
        if(!enabled)return;
        background=CreateSolidBrush(theme.background);input=CreateSolidBrush(theme.input);
        BOOL dark=GetRValue(theme.background)+GetGValue(theme.background)+GetBValue(theme.background)<384;
        DwmSetWindowAttribute(h,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
        DwmSetWindowAttribute(h,DWMWA_CAPTION_COLOR,&theme.background,sizeof(COLORREF));
        DwmSetWindowAttribute(h,DWMWA_TEXT_COLOR,&theme.text,sizeof(COLORREF));
        DwmSetWindowAttribute(h,DWMWA_BORDER_COLOR,&theme.button,sizeof(COLORREF));
        styleCombo(combo);
    }
    HBRUSH controlColor(UINT message,HDC dc){
        if(!enabled)return nullptr;
        bool edit=message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX;
        SetTextColor(dc,theme.text);SetBkColor(dc,edit?theme.input:theme.background);return edit?input:background;
    }
    void historyItem(const DRAWITEMSTRUCT& item,HFONT font){
        int saved=SaveDC(item.hDC);bool selected=(item.itemState&ODS_SELECTED)!=0;
        COLORREF bg=enabled?(selected?theme.hover:theme.input):GetSysColor(selected?COLOR_HIGHLIGHT:COLOR_WINDOW);
        COLORREF fg=enabled?theme.text:GetSysColor(selected?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT);
        fill(item.hDC,item.rcItem,bg);
        if(item.itemID!=static_cast<UINT>(-1)){
            auto size=SendMessageW(item.hwndItem,CB_GETLBTEXTLEN,item.itemID,0);
            if(size>=0&&size<=8192){std::vector<wchar_t> value(size+1);SendMessageW(item.hwndItem,CB_GETLBTEXT,item.itemID,reinterpret_cast<LPARAM>(value.data()));RECT r=item.rcItem;r.left+=px(item.hwndItem,8);r.right-=px(item.hwndItem,8);SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,fg);SelectObject(item.hDC,font);DrawTextW(item.hDC,value.data(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);}
        }
        RestoreDC(item.hDC,saved);
    }
    bool button(NMCUSTOMDRAW* draw,HFONT font){
        if(!enabled||draw->hdr.code!=NM_CUSTOMDRAW||draw->dwDrawStage!=CDDS_PREPAINT)return false;
        HWND h=draw->hdr.hwndFrom;wchar_t cls[16];GetClassNameW(h,cls,16);if(wcscmp(cls,L"Button"))return false;
        int saved=SaveDC(draw->hdc);HDC dc=draw->hdc;RECT r=draw->rc,label=r;int id=GetDlgCtrlID(h);
        auto state=draw->uItemState;bool hot=(state&CDIS_HOT)!=0,pressed=(state&CDIS_SELECTED)!=0;
        auto surface=pressed?theme.accent:hot?theme.hover:id==IDOK?theme.accent:theme.button;
        if((GetWindowLongPtrW(h,GWL_STYLE)&BS_TYPEMASK)==BS_AUTOCHECKBOX){
            fill(dc,r,theme.background);RECT box={r.left,r.top+(r.bottom-r.top-px(h,16))/2,r.left+px(h,16),0};box.bottom=box.top+px(h,16);
            bool checked=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;fill(dc,box,checked?theme.accent:surface);border(dc,box,theme.hover);
            if(checked){HPEN pen=CreatePen(PS_SOLID,(std::max)(1,px(h,2)),theme.text);auto old=SelectObject(dc,pen);MoveToEx(dc,box.left+px(h,3),box.top+px(h,8),nullptr);LineTo(dc,box.left+px(h,7),box.top+px(h,12));LineTo(dc,box.left+px(h,13),box.top+px(h,4));SelectObject(dc,old);DeleteObject(pen);}
            label.left+=px(h,25);
        }else {fill(dc,r,surface);border(dc,r,pressed?theme.text:theme.hover);if(pressed)OffsetRect(&label,px(h,1),px(h,1));}
        wchar_t caption[160];GetWindowTextW(h,caption,160);SetTextColor(dc,theme.text);SetBkMode(dc,TRANSPARENT);SelectObject(dc,font);
        UINT flags=DT_SINGLELINE|DT_VCENTER|((GetWindowLongPtrW(h,GWL_STYLE)&BS_TYPEMASK)==BS_AUTOCHECKBOX?DT_LEFT:DT_CENTER);if(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEACCEL)flags|=DT_HIDEPREFIX;
        DrawTextW(dc,caption,-1,&label,flags);
        if((state&CDIS_FOCUS)&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){InflateRect(&r,-px(h,3),-px(h,3));border(dc,r,theme.text);}
        RestoreDC(dc,saved);return true;
    }
};
}
