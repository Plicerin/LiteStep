#pragma once
#include "native-shell-dialog.hpp"
#include "capture-image.hpp"
#include <shobjidl.h>
#include <functional>
namespace ScreenCapture {
class CaptureResult:public ShellUI::Dialog {
    std::vector<BYTE> pixels;std::wstring file;bool copied=false,pending=false;UINT_PTR generation=0;
    std::function<void(const std::wstring&,UINT_PTR)> edit;
    void status(const wchar_t* text){if(window)SetDlgItemTextW(window,201,text);}
    void recovery(const wchar_t* message){
        if(show(L"Screenshot recovery \u2014 LiteStep")){
            SetDlgItemTextW(window,200,copied?L"Screenshot copied to clipboard":L"Screenshot captured \u2014 clipboard is busy");
            EnableWindow(GetDlgItem(window,101),!pending);
            status(message);
        }else{
            MessageBoxW(nullptr,copied?L"Snipping Tool could not open. Your screenshot is on the clipboard.":
                L"Snipping Tool could not open and the recovery window is unavailable. Please capture again.",L"LiteStep capture",MB_OK|MB_ICONERROR);
        }
    }
    void copyAgain(){copied=CaptureImage::copy(window,pixels);SetDlgItemTextW(window,200,copied?L"Screenshot copied to clipboard":L"Screenshot captured \u2014 clipboard is busy");}
    void openEditor(){
        if(pending)return;if(file.empty()){file=CaptureImage::temporaryPath();if(file.empty()||FAILED(CaptureImage::savePng(pixels,file))){if(!file.empty())DeleteFileW(file.c_str());file.clear();recovery(L"Could not prepare the editor image. You can still Copy or Save as.");return;}}
        if(!edit){recovery(L"The editor is unavailable. You can still Copy or Save as.");return;}
        pending=true;++generation;
        if(window){EnableWindow(GetDlgItem(window,101),FALSE);status(L"Opening in Snipping Tool\u2026");}
        edit(file,generation);
    }
    void saveAs(){
        CaptureImage::ComPtr<IFileSaveDialog> dialog;HRESULT hr=CoCreateInstance(CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog));
        if(SUCCEEDED(hr)){COMDLG_FILTERSPEC type={L"PNG image",L"*.png"};dialog->SetFileTypes(1,&type);dialog->SetDefaultExtension(L"png");dialog->SetFileName(L"Screenshot.png");dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_OVERWRITEPROMPT|FOS_PATHMUSTEXIST);hr=dialog->Show(window);}
        if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return;
        CaptureImage::ComPtr<IShellItem> item;PWSTR path=nullptr;if(SUCCEEDED(hr))hr=dialog->GetResult(&item);if(SUCCEEDED(hr))hr=item->GetDisplayName(SIGDN_FILESYSPATH,&path);
        // Encode beside the destination first; failed encoding must not truncate
        // an existing image which the user agreed to replace.
        if(SUCCEEDED(hr)){GUID id={};wchar_t unique[40]={};hr=CoCreateGuid(&id);if(SUCCEEDED(hr)){StringFromGUID2(id,unique,40);std::wstring staged=std::wstring(path)+L"."+unique+L".tmp";hr=CaptureImage::savePng(pixels,staged);if(SUCCEEDED(hr)&&!MoveFileExW(staged.c_str(),path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))hr=HRESULT_FROM_WIN32(GetLastError());if(FAILED(hr))DeleteFileW(staged.c_str());}}
        CoTaskMemFree(path);status(SUCCEEDED(hr)?L"Screenshot saved.":L"Could not save the image. Try another location.");
    }
protected:
    void initialize()override{
        control(L"STATIC",L"",200);control(L"STATIC",L"",201);
        control(L"STATIC",L"Captured image preview",202,SS_OWNERDRAW);
        control(L"BUTTON",L"&Open in Snipping Tool",101,WS_TABSTOP|BS_PUSHBUTTON);
        control(L"BUTTON",L"&Copy",102,WS_TABSTOP|BS_PUSHBUTTON);
        control(L"BUTTON",L"&Save as\u2026",103,WS_TABSTOP|BS_PUSHBUTTON);
        control(L"BUTTON",L"Close",IDCANCEL,WS_TABSTOP|BS_PUSHBUTTON);
    }
    void layout()override{size(584,386);place(200,20,16,544,24);place(201,20,44,544,44);place(202,20,96,544,218);place(101,20,334,200,34);place(102,232,334,86,34);place(103,330,334,122,34);place(IDCANCEL,464,334,100,34);}
    bool command(int id,int)override{if(id==101)openEditor();else if(id==102)copyAgain();else if(id==103)saveAs();else return false;return true;}
    INT_PTR message(UINT m,WPARAM,LPARAM l)override{
        if(m==WM_DESTROY){pending=false;++generation;pixels.clear();file.clear();return FALSE;}
        if(m!=WM_DRAWITEM)return FALSE;auto item=reinterpret_cast<DRAWITEMSTRUCT*>(l);if(item->CtlID!=202||!CaptureImage::valid(pixels))return FALSE;
        SetDCBrushColor(item->hDC,painting.custom()?painting.theme.input:GetSysColor(COLOR_WINDOW));FillRect(item->hDC,&item->rcItem,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        auto h=reinterpret_cast<const BITMAPINFOHEADER*>(pixels.data());int width=item->rcItem.right-item->rcItem.left,height=item->rcItem.bottom-item->rcItem.top;
        double scale=(std::min)(1.0,(std::min)(double(width)/h->biWidth,double(height)/-h->biHeight));int w=(std::max)(1,int(h->biWidth*scale)),v=(std::max)(1,int(-h->biHeight*scale));
        int saved=SaveDC(item->hDC);SetStretchBltMode(item->hDC,HALFTONE);SetBrushOrgEx(item->hDC,0,0,nullptr);
        StretchDIBits(item->hDC,item->rcItem.left+(width-w)/2,item->rcItem.top+(height-v)/2,w,v,0,0,h->biWidth,-h->biHeight,pixels.data()+sizeof(*h),reinterpret_cast<const BITMAPINFO*>(h),DIB_RGB_COLORS,SRCCOPY);RestoreDC(item->hDC,saved);return TRUE;
    }
public:
    void setEditor(std::function<void(const std::wstring&,UINT_PTR)> callback){edit=std::move(callback);}
    bool present(std::vector<BYTE> data,bool clipboard,const ShellUI::Theme& theme,const std::wstring& preparedFile={}){
        if(!CaptureImage::valid(data))return false;close();pixels=std::move(data);file=preparedFile;copied=clipboard;pending=false;++generation;setTheme(theme);
        openEditor();return true;
    }
    void editorFinished(UINT_PTR token,HRESULT result){
        if(token!=generation||!pending)return;pending=false;
        if(SUCCEEDED(result)){close();pixels.clear();file.clear();}
        else{wchar_t text[240];swprintf_s(text,L"Snipping Tool handoff failed (0x%08X). Copy, Save as, or try opening it again.",static_cast<unsigned>(result));recovery(text);}
    }
    UINT_PTR token()const{return generation;}
};
}
