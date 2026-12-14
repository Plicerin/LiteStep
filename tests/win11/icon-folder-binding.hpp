#pragma once
#include <windows.h>
#include <shlobj.h>

// Recreate the shell folder in the consuming COM apartment. Icon handlers such
// as IExtractIcon are not necessarily marshalable even when IShellFolder2 is.
inline HRESULT BindIconWorkerFolder(PCIDLIST_ABSOLUTE id,IShellFolder2** folder) {
    if(!folder)return E_POINTER;
    *folder=nullptr;
    if(!id)return E_INVALIDARG;
    if(ILIsEmpty(id)){
        IShellFolder* desktop=nullptr;
        HRESULT hr=SHGetDesktopFolder(&desktop);
        if(SUCCEEDED(hr)){hr=desktop->QueryInterface(IID_PPV_ARGS(folder));desktop->Release();}
        return hr;
    }
    return SHBindToObject(nullptr,id,nullptr,IID_PPV_ARGS(folder));
}

// Publish both outputs only after a successful bind. A failed switch must not
// discard the current folder or pass an uninitialized PIDL to the shell.
inline HRESULT BindIconFolder(IShellFolder* root,LPCWSTR name,
    PIDLIST_ABSOLUTE* outputId,IShellFolder2** outputFolder) {
    if(!outputId||!outputFolder)return E_POINTER;
    *outputId=nullptr;*outputFolder=nullptr;
    if(!root||!name||!*name)return E_INVALIDARG;
    PIDLIST_ABSOLUTE id=nullptr;IShellFolder2* folder=nullptr;
    HRESULT hr;
    if(!_wcsicmp(name,L"desktop")) {
        hr=SHGetKnownFolderIDList(FOLDERID_Desktop,0,nullptr,&id);
        if(SUCCEEDED(hr))hr=root->QueryInterface(IID_PPV_ARGS(&folder));
    }else{
        hr=root->ParseDisplayName(nullptr,nullptr,const_cast<LPWSTR>(name),nullptr,&id,nullptr);
        if(SUCCEEDED(hr)&&id)hr=root->BindToObject(id,nullptr,IID_PPV_ARGS(&folder));
    }
    if(FAILED(hr)||!id||!folder){
        if(folder)folder->Release();CoTaskMemFree(id);
        return FAILED(hr)?hr:E_FAIL;
    }
    *outputId=id;*outputFolder=folder;return S_OK;
}
