#pragma once
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <roapi.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <string>
#include <vector>
#include <algorithm>
#pragma comment(lib,"comdlg32.lib")
#include "native-run-theme.hpp"
#include "native-focus.hpp"
namespace NativeRun {
constexpr UINT OpenMessage=WM_APP+93;
struct Target {std::wstring file,arguments;};
inline std::wstring trim(std::wstring s){auto a=s.find_first_not_of(L" \t");if(a==s.npos)return {};return s.substr(a,s.find_last_not_of(L" \t")-a+1);}
inline bool valid(const std::wstring& s){return !trim(s).empty()&&s.size()<=8192&&s.find_first_of(std::wstring(L"\r\n\0",3))==s.npos;}
inline bool split(const std::wstring& input,Target& target,std::wstring& error){
    target={};auto text=trim(input);
    if(!valid(text)){error=L"Enter a program, document, folder or address on one line.";return false;}
    DWORD size=ExpandEnvironmentStringsW(text.c_str(),nullptr,0);
    if(!size||size>32768){error=L"The expanded command is too long.";return false;}
    std::vector<wchar_t> expanded(size);DWORD written=ExpandEnvironmentStringsW(text.c_str(),expanded.data(),size);
    if(!written||written>size){error=L"The command could not be expanded.";return false;}text=trim(expanded.data());
    if(!valid(text)){error=L"Enter a program, document, folder or address.";return false;}
    if(GetFileAttributesW(text.c_str())!=INVALID_FILE_ATTRIBUTES){target.file=text;return true;}
    if(text[0]==L'"'){
        auto end=text.find(L'"',1);
        if(end==text.npos||end==1||(end+1<text.size()&&text[end+1]!=L' '&&text[end+1]!=L'\t')){error=L"Close the quote around the program path, then add any arguments.";return false;}
        target.file=text.substr(1,end-1);target.arguments=trim(text.substr(end+1));
    }else{
        auto end=text.find_first_of(L" \t");target.file=text.substr(0,end);if(end!=text.npos)target.arguments=trim(text.substr(end));
        bool rooted=target.file[0]==L'\\'||(target.file.size()>2&&target.file[1]==L':'&&(target.file[2]==L'\\'||target.file[2]==L'/'));
        if(rooted&&!target.arguments.empty()&&GetFileAttributesW(target.file.c_str())==INVALID_FILE_ATTRIBUTES){error=L"Put quotes around a program path containing spaces, then add its arguments.";return false;}
    }
    return true;
}
inline bool launch(const Target& target,std::wstring& error){
    PWSTR profile=nullptr;SHGetKnownFolderPath(FOLDERID_Profile,0,nullptr,&profile);
    SHELLEXECUTEINFOW info={sizeof(info)};info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
    info.lpFile=target.file.c_str();info.lpParameters=target.arguments.empty()?nullptr:target.arguments.c_str();info.lpDirectory=profile;info.nShow=SW_SHOWNORMAL;
    BOOL ok=ShellExecuteExW(&info);DWORD code=GetLastError();if(profile)CoTaskMemFree(profile);if(info.hProcess)CloseHandle(info.hProcess);
    if(!ok){wchar_t message[512]={};FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,code,0,message,512,nullptr);error=message[0]?trim(message):L"Windows could not open that command.";}
    return ok!=FALSE;
}
struct Apartment {HRESULT hr=RoInitialize(RO_INIT_SINGLETHREADED);~Apartment(){if(SUCCEEDED(hr))RoUninitialize();}};
inline std::wstring historyPath(const std::wstring& root){return root+L"\\run-history.json";}
inline std::vector<std::wstring> readHistory(const std::wstring& root){
    std::vector<std::wstring> result;
    HANDLE file=CreateFileW(historyPath(root).c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(file==INVALID_HANDLE_VALUE)return result;
    LARGE_INTEGER size={};std::string bytes;DWORD read=0;
    bool ok=GetFileSizeEx(file,&size)&&size.QuadPart>0&&size.QuadPart<=1024*1024;
    if(ok){bytes.resize(static_cast<size_t>(size.QuadPart));ok=ReadFile(file,&bytes[0],static_cast<DWORD>(bytes.size()),&read,nullptr)&&read==bytes.size();}CloseHandle(file);
    if(!ok)return result;
    try{
        Apartment apartment;if(bytes.compare(0,3,"\xEF\xBB\xBF")==0)bytes.erase(0,3);
        auto json=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(bytes));
        if(json.GetNamedNumber(L"schema",0)!=1)return result;
        for(auto item:json.GetNamedArray(L"commands")){
            if(item.ValueType()!=winrt::Windows::Data::Json::JsonValueType::String)continue;
            std::wstring value=item.GetString().c_str();
            if(valid(value)&&std::find(result.begin(),result.end(),value)==result.end())result.push_back(value);
            if(result.size()==12)break;
        }
    }catch(...){result.clear();}
    return result;
}
inline bool saveHistory(const std::wstring& root,const std::wstring& command){
    if(!valid(command))return false;
    auto items=readHistory(root);auto value=trim(command);items.erase(std::remove(items.begin(),items.end(),value),items.end());items.insert(items.begin(),value);if(items.size()>12)items.resize(12);
    try{
        Apartment apartment;using namespace winrt::Windows::Data::Json;
        JsonObject json;json.Insert(L"schema",JsonValue::CreateNumberValue(1));JsonArray array;for(auto& item:items)array.Append(JsonValue::CreateStringValue(item));json.Insert(L"commands",array);
        auto bytes=winrt::to_string(json.Stringify());auto path=historyPath(root);auto temp=path+L"."+std::to_wstring(GetCurrentProcessId())+L".native.tmp";
        HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE)return false;
        DWORD written=0;bool ok=WriteFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size();CloseHandle(file);
        if(ok)ok=MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
        if(!ok)DeleteFileW(temp.c_str());return ok;
    }catch(...){return false;}
}
class Dialog {
    ShellUI::ReturnFocus returnFocus;
    HWND window=nullptr;HFONT font=nullptr;std::wstring root;Painting painting;
    enum {Command=101,Remember=102,Clear=103,Browse=104,Hint=105,Error=106};
    static std::wstring text(HWND h){int size=GetWindowTextLengthW(h);std::vector<wchar_t> value(size+1);GetWindowTextW(h,value.data(),size+1);return value.data();}
    void history(){auto combo=GetDlgItem(window,Command);auto current=text(combo);SendMessageW(combo,CB_RESETCONTENT,0,0);for(auto& entry:readHistory(root))SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(entry.c_str()));SetWindowTextW(combo,current.c_str());}
    void error(const std::wstring& message){SetDlgItemTextW(window,Error,message.c_str());}
    void layout(UINT dpi){
        painting.dpi=dpi;
        auto px=[dpi](int value){return MulDiv(value,dpi,96);};auto& theme=painting.theme;HFONT next=CreateFontW(-px(theme.size),0,0,0,theme.weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,theme.font.c_str());
        struct Place {int id,x,y,w,h;};const Place controls[]={{Hint,20,16,530,28},{Command,20,51,530,220},{Remember,20,93,260,28},{Clear,370,92,180,30},{Error,20,128,530,42},{Browse,20,181,110,32},{IDOK,310,181,110,32},{IDCANCEL,440,181,110,32}};
        for(auto& p:controls){HWND h=GetDlgItem(window,p.id);SetWindowPos(h,nullptr,px(p.x),px(p.y),px(p.w),px(p.h),SWP_NOZORDER|SWP_NOACTIVATE);SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(next),TRUE);}
        if(font)DeleteObject(font);font=next;
        SendDlgItemMessageW(window,Command,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(25));
        SendDlgItemMessageW(window,Command,CB_SETITEMHEIGHT,0,px(28));
        RECT frame={0,0,px(570),px(233)};AdjustWindowRectExForDpi(&frame,GetWindowLongW(window,GWL_STYLE),FALSE,GetWindowLongW(window,GWL_EXSTYLE),dpi);
        SetWindowPos(window,nullptr,0,0,frame.right-frame.left,frame.bottom-frame.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    void initialize(){
        SetWindowTextW(window,L"Run - LiteStep");SetPropW(window,L"LiteStep.NativeRun",reinterpret_cast<HANDLE>(1));
        auto control=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int id){return CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,0,0,0,0,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);};
        control(L"STATIC",L"Open a program, document, folder or web address.",0,Hint);
        auto command=control(L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWN|CBS_AUTOHSCROLL|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL,Command);SendMessageW(command,CB_LIMITTEXT,8192,0);
        control(L"BUTTON",L"&Remember this command",WS_TABSTOP|BS_AUTOCHECKBOX,Remember);CheckDlgButton(window,Remember,BST_CHECKED);
        control(L"BUTTON",L"&Clear history",WS_TABSTOP,Clear);control(L"STATIC",L"",0,Error);
        control(L"BUTTON",L"&Browse...",WS_TABSTOP,Browse);control(L"BUTTON",L"&Open",WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK);control(L"BUTTON",L"Cancel",WS_TABSTOP,IDCANCEL);
        painting.initialize(window,command);SendMessageW(window,DM_SETDEFID,IDOK,0);history();layout(GetDpiForWindow(window));
    }
    void browse(){
        wchar_t path[32768]={};OPENFILENAMEW open={sizeof(open)};open.hwndOwner=window;open.lpstrFilter=L"All files\0*.*\0\0";open.lpstrFile=path;open.nMaxFile=32768;open.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(GetOpenFileNameW(&open)){auto value=L"\""+std::wstring(path)+L"\"";SetDlgItemTextW(window,Command,value.c_str());}
        SetFocus(GetDlgItem(window,Command));
    }
    void submit(){
        auto command=text(GetDlgItem(window,Command));Target target;std::wstring message;
        if(!split(command,target,message)||!launch(target,message)){error(message);SetFocus(GetDlgItem(window,Command));return;}
        if(IsDlgButtonChecked(window,Remember)==BST_CHECKED&&!saveHistory(root,command)){
            // The command already launched; never leave an enabled Open button
            // inviting the user to launch it again after a history-write failure.
            MessageBoxW(window,L"The command opened, but its history could not be saved.",L"Run - LiteStep",MB_OK|MB_ICONINFORMATION);
        }
        close();
    }
    static INT_PTR CALLBACK proc(HWND h,UINT message,WPARAM w,LPARAM l){
        auto self=reinterpret_cast<Dialog*>(GetWindowLongPtrW(h,DWLP_USER));
        if(message==WM_INITDIALOG){self=reinterpret_cast<Dialog*>(l);self->window=h;SetWindowLongPtrW(h,DWLP_USER,l);self->initialize();SetFocus(GetDlgItem(h,Command));return FALSE;}
        if(!self)return FALSE;
        if(message==WM_MEASUREITEM&&w==Command){reinterpret_cast<MEASUREITEMSTRUCT*>(l)->itemHeight=MulDiv(28,GetDpiForWindow(h),96);return TRUE;}
        if(message==WM_DRAWITEM&&w==Command){self->painting.historyItem(*reinterpret_cast<DRAWITEMSTRUCT*>(l),self->font);return TRUE;}
        if(message==WM_CTLCOLORDLG||message==WM_CTLCOLORSTATIC||message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX||message==WM_CTLCOLORBTN){auto brush=self->painting.controlColor(message,reinterpret_cast<HDC>(w));if(brush)return reinterpret_cast<INT_PTR>(brush);}
        if(message==WM_NOTIFY&&self->painting.button(reinterpret_cast<NMCUSTOMDRAW*>(l),self->font)){SetWindowLongPtrW(h,DWLP_MSGRESULT,CDRF_SKIPDEFAULT);return TRUE;}
        if(message==WM_COMMAND&&LOWORD(w)==Command){InvalidateRect(GetDlgItem(h,Command),nullptr,FALSE);}
        if(message==WM_COMMAND){switch(LOWORD(w)){
            case IDOK:self->submit();return TRUE;
            case IDCANCEL:self->returnFocus.close(h);return TRUE;
            case Browse:self->browse();return TRUE;
            case Clear:if(DeleteFileW(historyPath(self->root).c_str())||GetLastError()==ERROR_FILE_NOT_FOUND){self->history();self->error(L"");}else self->error(L"History could not be cleared.");return TRUE;
        }}
        if(message==WM_DPICHANGED){auto rect=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,rect->left,rect->top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);self->layout(HIWORD(w));ShellUI::keepOnScreen(h);return TRUE;}
        if(message==WM_DISPLAYCHANGE||message==WM_SETTINGCHANGE){ShellUI::keepOnScreen(h);return FALSE;}
        if(message==WM_CLOSE){self->returnFocus.close(h);return TRUE;}
        if(message==WM_NCDESTROY){self->window=nullptr;RemovePropW(h,L"LiteStep.NativeRun");if(self->font){DeleteObject(self->font);self->font=nullptr;}self->painting.release();return FALSE;}
        return FALSE;
    }
public:
    void setTheme(const Theme& theme){painting.theme=theme;if(window){painting.initialize(window,GetDlgItem(window,Command));layout(GetDpiForWindow(window));RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);}}
    HWND handle()const{return window;}
    bool filter(MSG& message){return window&&IsDialogMessageW(window,&message);}
    bool show(const std::wstring& directory){
        if(!window){
            returnFocus.remember();
            root=directory;
            struct Template {DLGTEMPLATE dialog;WORD menu,cls,title;} layout={};layout.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME;layout.dialog.dwExtendedStyle=WS_EX_APPWINDOW|WS_EX_CONTROLPARENT;layout.dialog.cx=380;layout.dialog.cy=160;
            // Deliberately unowned: minimizing the host controls must not hide Run.
            if(!CreateDialogIndirectParamW(GetModuleHandleW(nullptr),&layout.dialog,nullptr,proc,reinterpret_cast<LPARAM>(this)))return false;
            POINT point;GetCursorPos(&point);MONITORINFO monitor={sizeof(monitor)};GetMonitorInfoW(MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST),&monitor);RECT bounds;GetWindowRect(window,&bounds);
            int x=monitor.rcWork.left+((monitor.rcWork.right-monitor.rcWork.left)-(bounds.right-bounds.left))/2;
            int y=monitor.rcWork.top+((monitor.rcWork.bottom-monitor.rcWork.top)-(bounds.bottom-bounds.top))/2;
            SetWindowPos(window,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);SetFocus(GetDlgItem(window,Command));return true;
    }
    void close(){if(window)DestroyWindow(window);}
    ~Dialog(){close();}
};
}
