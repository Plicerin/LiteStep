#pragma once
static bool iconEnabled=false;
static HWND iconWindow=nullptr,iconMessageWindow=nullptr;
static WNDPROC iconOriginalProc=nullptr;
static unsigned iconMenus=0,iconMenuItems=0;
static LRESULT CALLBACK iconTraceProc(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_INITMENUPOPUP) {
        ++iconMenus;int count=GetMenuItemCount(reinterpret_cast<HMENU>(w));
        if(count>0)iconMenuItems+=count;
        // Cancel only our own module's menu. Do not execute any shell menu action.
        PostMessageW(window,WM_CANCELMODE,0,0);
    }
    return CallWindowProcW(iconOriginalProc,window,message,w,l);
}
static void stopIconTrace() {
    if(iconOriginalProc&&IsWindow(iconWindow))SetWindowLongPtrW(iconWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(iconOriginalProc));
    iconOriginalProc=nullptr;
}
static bool findIcon(bool trace) {
    iconWindow=FindWindowW(L"LSnIconDrawable",nullptr);
    iconMessageWindow=FindWindowW(L"LSnIconMessageHandler",nullptr);
    DWORD owner=0,messageOwner=0;GetWindowThreadProcessId(iconWindow,&owner);GetWindowThreadProcessId(iconMessageWindow,&messageOwner);
    RECT bounds={},client={};GetWindowRect(iconWindow,&bounds);GetClientRect(iconWindow,&client);
    bool ok=iconWindow&&iconMessageWindow&&owner==GetCurrentProcessId()&&messageOwner==owner&&IsWindowVisible(iconWindow)
        &&client.right>0&&client.bottom>0&&(!trace||(bounds.left==1020&&bounds.top==110&&client.right==180&&client.bottom==140));
    printf("Original icon group owned/visible/configured-geometry=%d (%ld,%ld %ld x %ld)\n",ok,bounds.left,bounds.top,client.right,client.bottom);
    if(ok&&trace) {
        iconOriginalProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(iconWindow,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(iconTraceProc)));
        ok=iconOriginalProc!=nullptr;
    }
    return ok;
}
static bool iconSnapshot(const std::wstring& path,unsigned expectedTile=0x182231) {
    // Only the verified module HWND is rendered. Icon and caption occupy separate regions.
    constexpr int width=180,height=140;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(nullptr);void* pixels=nullptr;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return false;}
    HGDIOBJ previous=SelectObject(dc,bitmap);memset(pixels,0,width*height*4);
    BOOL rendered=PrintWindow(iconWindow,dc,2);GdiFlush();
    auto data=static_cast<unsigned*>(pixels);unsigned background=0,glyphs=0,iconPixels=0,tile=0;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x) {
        unsigned color=data[y*width+x]&0xffffff;
        if(color==0x182231)++background;
        if(y>=74&&y<125&&color==0xF1F5F9)++glyphs;
        if(y>=12&&y<60&&x>=66&&x<114&&color!=expectedTile)++iconPixels;
        if(x>=12&&x<168&&y>=12&&y<128&&color==expectedTile)++tile;
    }
    FILE* output=nullptr;
    if(rendered&&!_wfopen_s(&output,path.c_str(),L"wb")) {
        BITMAPFILEHEADER header={};header.bfType=0x4D42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+width*height*4;
        fwrite(&header,sizeof(header),1,output);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,output);fwrite(pixels,width*height*4,1,output);fclose(output);
    }
    SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
    printf("Icon frame rendered=%d background=%u glyphs=%u icon-region=%u tile=%06X pixels=%u\n",rendered,background,glyphs,iconPixels,expectedTile,tile);
    return rendered&&background>1000&&glyphs>20&&iconPixels>100&&tile>1000;
}
