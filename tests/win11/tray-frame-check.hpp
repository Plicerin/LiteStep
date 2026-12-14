// Runs only inside tray-session's private-desktop notification client.
static int trayPageTestCallbacks=0;
static bool checkTrayPages(HWND tray){
    RECT before={};GetWindowRect(tray,&before);bool ok=true;
    std::vector<NOTIFYICONDATAW> icons={nid};std::vector<bool> seen(41,false);
    for(int i=0;i<40;++i){auto item=nid;item.uID=100+i;item.hIcon=LoadIconW(nullptr,IDI_WARNING);
        if(!Shell_NotifyIconW(NIM_ADD,&item)){ok=false;break;}icons.push_back(item);
        item.uVersion=NOTIFYICON_VERSION_4;if(!Shell_NotifyIconW(NIM_SETVERSION,&item))ok=false;}
    int pages=int(reinterpret_cast<INT_PTR>(GetPropW(tray,L"LiteStep.TrayPages")));
    ok=ok&&pages>1;
    for(int page=0;page<pages;++page){
        RECT bounds={};GetWindowRect(tray,&bounds);ok=ok&&EqualRect(&before,&bounds);
        std::vector<RECT> cells;std::vector<LONG> rows;bool clicked=false;
        for(size_t i=0;i<icons.size();++i){auto& icon=icons[i];NOTIFYICONIDENTIFIER id={sizeof(id)};id.hWnd=icon.hWnd;id.uID=icon.uID;RECT r={};
            HRESULT hr=Shell_NotifyIconGetRect(&id,&r);
            if(FAILED(hr)||IsRectEmpty(&r))continue;
            if(r.left<bounds.left||r.right>bounds.right||r.top<bounds.top||r.bottom>bounds.bottom)ok=false;
            for(auto& cell:cells){RECT overlap={};if(IntersectRect(&overlap,&cell,&r))ok=false;}
            cells.push_back(r);seen[i]=true;
            if(std::find(rows.begin(),rows.end(),r.top)==rows.end())rows.push_back(r.top);
            if(!clicked){POINT p={(r.left+r.right)/2,(r.top+r.bottom)/2};ScreenToClient(tray,&p);
                SendMessageW(tray,WM_MOUSEMOVE,0,MAKELPARAM(p.x,p.y));SendMessageW(tray,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(p.x,p.y));SendMessageW(tray,WM_LBUTTONUP,0,MAKELPARAM(p.x,p.y));
                ++trayPageTestCallbacks;clicked=true;}
        }
        ok=ok&&clicked&&rows.size()<=2;
        printf("Tray page %d/%d: visible=%zu rows=%zu frame=%ldx%ld original=%ldx%ld\n",page+1,pages,cells.size(),rows.size(),bounds.right-bounds.left,bounds.bottom-bounds.top,before.right-before.left,before.bottom-before.top);
        LPARAM point=reinterpret_cast<LPARAM>(GetPropW(tray,L"LiteStep.TrayMorePoint"));ok=ok&&point;
        SendMessageW(tray,WM_MOUSEMOVE,0,point);SendMessageW(tray,WM_LBUTTONDOWN,MK_LBUTTON,point);SendMessageW(tray,WM_LBUTTONUP,0,point);
        int expected=(page+1)%pages+1;
        for(int wait=0;wait<40&&reinterpret_cast<INT_PTR>(GetPropW(tray,L"LiteStep.TrayPage"))!=expected;++wait)Sleep(25);
        ok=ok&&reinterpret_cast<INT_PTR>(GetPropW(tray,L"LiteStep.TrayPage"))==expected;
        printf("Tray next: point=%lld expected=%d actual=%lld\n",static_cast<long long>(point),expected,static_cast<long long>(reinterpret_cast<INT_PTR>(GetPropW(tray,L"LiteStep.TrayPage"))));
    }
    for(size_t i=0;i<icons.size();++i){if(!seen[i])printf("Tray icon %zu was unreachable\n",i);ok=ok&&seen[i];}
    for(size_t i=1;i<icons.size();++i)Shell_NotifyIconW(NIM_DELETE,&icons[i]);
    RECT after={};GetWindowRect(tray,&after);
    ok=ok&&EqualRect(&before,&after)&&reinterpret_cast<INT_PTR>(GetPropW(tray,L"LiteStep.TrayPages"))==1&&!GetPropW(tray,L"LiteStep.TrayMorePoint");
    printf("Bounded tray: 41 icons, all pages reachable, two rows, fixed frame, click callbacks and return to single page=%d\n",ok);
    return ok;
}
static std::vector<DWORD> trayFramePixels(HWND tray,RECT& bounds,const wchar_t* file){
    GetWindowRect(tray,&bounds);int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    void* data=nullptr;HDC dc=CreateCompatibleDC(nullptr);HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
    if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return {};}
    auto old=SelectObject(dc,bitmap);BOOL ok=PrintWindow(tray,dc,2);GdiFlush();
    std::vector<DWORD> pixels;if(ok)pixels.assign(static_cast<DWORD*>(data),static_cast<DWORD*>(data)+width*height);
    if(ok&&file){FILE* out=nullptr;if(!_wfopen_s(&out,(root+file).c_str(),L"wb")){
        BITMAPFILEHEADER header={};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+width*height*4;
        fwrite(&header,sizeof(header),1,out);fwrite(&info.bmiHeader,sizeof(info.bmiHeader),1,out);fwrite(data,width*height*4,1,out);fclose(out);
    }}
    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);return pixels;
}
static bool checkTrayFrame(HWND tray){
    if(GetPropW(tray,L"LiteStep.TrayPages"))return checkTrayPages(tray);
    if(!GetPropW(tray,L"LiteStepFloatingPanel"))return true;
    // Move first, then cause overflow: adding icons must not snap back to the RC position.
    SendMessageW(tray,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,10));
    SendMessageW(tray,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(60,40));
    SendMessageW(tray,WM_LBUTTONUP,0,MAKELPARAM(30,10));
    RECT before={},after={};auto a=trayFramePixels(tray,before,L"tray-one-row.bmp");
    bool ok=!a.empty();std::vector<NOTIFYICONDATAW> extras;
    for(int i=0;i<20;++i){auto extra=nid;extra.uID=100+i;extra.hIcon=LoadIconW(nullptr,IDI_WARNING);
        if(!Shell_NotifyIconW(NIM_ADD,&extra)){ok=false;break;}extras.push_back(extra);}
    auto b=trayFramePixels(tray,after,L"tray-multiple-rows.bmp");
    int width=before.right-before.left,top=MulDiv(26,GetDpiForWindow(tray),96),bottom=MulDiv(5,GetDpiForWindow(tray),96);
    ok=ok&&!b.empty()&&before.left==after.left&&before.top==after.top&&width==after.right-after.left&&after.bottom>before.bottom;
    bool rendered=false;for(auto pixel:a)if(pixel!=a[0]){rendered=true;break;}
    if(ok&&rendered){
        for(int i=0;i<width*top;++i)if(a[i]!=b[i])ok=false;
        for(int i=1;i<=width*bottom;++i)if(a[a.size()-i]!=b[b.size()-i])ok=false;
    }
    // Every application icon must fit inside the recessed content, without overlap.
    std::vector<RECT> cells;
    for(auto& extra:extras){NOTIFYICONIDENTIFIER id={sizeof(id)};id.hWnd=extra.hWnd;id.uID=extra.uID;RECT r={};
        if(FAILED(Shell_NotifyIconGetRect(&id,&r))||r.left<after.left||r.right>after.right||r.top<after.top+top||r.bottom>after.bottom-bottom||r.right<=r.left)ok=false;
        for(auto& cell:cells){RECT overlap={};if(IntersectRect(&overlap,&cell,&r))ok=false;}cells.push_back(r);
    }
    for(auto& extra:extras)Shell_NotifyIconW(NIM_DELETE,&extra);
    RECT restored={};GetWindowRect(tray,&restored);ok=ok&&EqualRect(&before,&restored);
    printf("Tray overflow: 21 icons, distinct icon cells, moved anchor, shrink-to-fit=%d; frame pixels available=%d\n",ok,rendered);
    return ok;
}
