#pragma once
#include "icon-position-store.hpp"
#include "icon-layout.hpp"
static bool checkIconResizeLayout(){
    std::vector<POINT> input={{790,540},{230,220},{0,0}};
    auto shrunk=FitIconLayout(input,220,220,110,110);
    auto valid=[](const std::vector<POINT>& points,int width,int height){
        for(size_t i=0;i<points.size();++i){
            RECT a={points[i].x,points[i].y,points[i].x+110,points[i].y+110};
            if(a.left<0||a.top<0||a.right>width||a.bottom>height)return false;
            for(size_t j=0;j<i;++j){RECT b={points[j].x,points[j].y,points[j].x+110,points[j].y+110},overlap;if(IntersectRect(&overlap,&a,&b))return false;}
        }return true;
    };
    if(!valid(shrunk,220,220)||shrunk[2].x!=0||shrunk[2].y!=0)return false;
    auto tiny=FitIconLayout(input,0,0,110,110);
    auto grown=FitIconLayout(shrunk,900,650,110,110);
    for(size_t i=0;i<input.size();++i)
        if(tiny[i].x!=input[i].x||tiny[i].y!=input[i].y||grown[i].x!=shrunk[i].x||grown[i].y!=shrunk[i].y)return false;
    // Existing collisions, right/bottom overflow and a full grid of 100 items.
    input.assign(100,POINT{9000,9000});
    if(!valid(FitIconLayout(input,1100,1100,110,110),1100,1100))return false;
    input={{55,55},{55,55},{500,700}};
    auto repaired=FitIconLayout(input,440,440,110,110);
    return valid(repaired,440,440)&&repaired[0].x==55&&repaired[0].y==55;
}
static bool iconLayoutCheck=false,iconLayoutRestore=false,iconLayoutMultiple=false,iconEmptyCheck=false;
static bool iconArrangeRestore=false;
static bool workspaceCheck=false,workspaceRestart=false;
static void iconLayoutTick() {
    static int tick=0,waits=0;
    if(iconEmptyCheck){
        if(!IsWindow(deskWindow)||!IsWindowVisible(deskWindow)){fail("Unavailable icon folder lost the desktop surface");return;}
        SendMessageW(deskWindow,WM_KEYDOWN,VK_F5,0);
        if(++tick==3){puts("PASS: unavailable icon folder survived module startup, refresh and shutdown request");passed=true;PostMessageW(host,WM_CLOSE,0,0);}
        return;
    }
    IconPositionStore store;store.Open(L"PreviewIcons",directory+L"icon-shortcuts");
    std::wstring item=directory+L"icon-shortcuts\\Launch test.lnk";
    UINT dpi=GetDpiForWindow(deskWindow);
    auto require=[&](int x,int y)->bool{POINT p={};bool ok=store.Read(item,dpi,p)&&abs(p.x-x)<=1&&abs(p.y-y)<=1;
        printf("Icon position expected=%d,%d actual=%ld,%ld ok=%d\n",x,y,p.x,p.y,ok);return ok;};
    auto mouse=[&](UINT msg,int x,int y){SendMessageW(deskWindow,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(x+20,y+40));};
    auto drag=[&](int x,int y,int dx,int dy,bool end){mouse(WM_MOUSEMOVE,x+55,y+25);mouse(WM_LBUTTONDOWN,x+55,y+25);mouse(WM_MOUSEMOVE,x+55+dx,y+25+dy);if(end)mouse(WM_LBUTTONUP,x+55+dx,y+25+dy);};
    if(iconArrangeRestore){
        auto renamed=directory+L"icon-shortcuts\\Renamed.lnk";POINT point={};
        if(!store.Read(renamed,dpi,point)||point.x!=0||point.y!=0){fail("Arranged position did not survive restart");return;}
        drag(0,0,20,20,true);
        if(!store.Read(renamed,dpi,point)||point.x!=20||point.y!=20){fail("Arranged icon could not be dragged after restart");return;}
        puts("PASS: arranged layout persisted across restart; manual dragging still works");passed=true;PostMessageW(host,WM_CLOSE,0,0);return;
    }
    if(workspaceCheck || workspaceRestart){
        const wchar_t* keys[]={L"11111111-1111-1111-1111-111111111111",L"22222222-2222-2222-2222-222222222222",L"33333333-3333-3333-3333-333333333333"};
        auto activate=[&](int n){
            GUID id={};auto name=std::wstring(L"{")+keys[n]+L"}";
            CLSIDFromString(name.c_str(),&id);COPYDATASTRUCT data={WorkspaceSurface::Packet,sizeof(id),&id};
            auto reads=workspaceWallpaperReads;
            return SendMessageW(host,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&data))==1 && (n==2||workspaceWallpaperReads>reads)
                &&GetPropW(host,(std::wstring(L"LiteStep.Workspace.")+keys[n]).c_str());
        };
        auto at=[&](int n,int x,int y){
            auto folder=directory+(n==2?L"other-icons":L"icon-shortcuts");
            IconPositionStore scoped;scoped.Open(L"PreviewIcons",folder,keys[n]);
            POINT p={};return scoped.Read(folder+(n==2?L"\\Other.lnk":L"\\Launch test.lnk"),dpi,p)&&abs(p.x-x)<=1&&abs(p.y-y)<=1;
        };
        if(tick==0){
            if(!workspaceRestart && !store.Save(item,dpi,{65,10})){fail("seed layout failed");return;}
            if(!activate(0)||desktopWallpaper!=directory+L"sample-a.bmp"){fail("first workspace wallpaper");return;}
        }else if(tick==1){
            if(workspaceRestart){
                drag(195,100,10,0,true);
                if(!at(0,205,100)||!at(1,320,130)){fail("restart did not restore both independent layouts");return;}
                puts("PASS: fresh host restored the persisted workspace wallpaper and icon hit positions");passed=true;PostMessageW(host,WM_CLOSE,0,0);return;
            }
            drag(65,10,120,80,true);
            if(!at(0,185,90)||!activate(1)||desktopWallpaper!=directory+L"sample-b.bmp"){fail("first layout or second wallpaper");return;}
        }else if(tick==2){
            drag(65,10,235,120,true);
            if(!at(0,185,90)||!at(1,300,130)||!activate(0)){fail("shared folder layout isolation");return;}
        }else if(tick==3){
            drag(185,90,10,10,true);
            if(!at(0,195,100)||!activate(2)){fail("return to workspace or change icon folder");return;}
        }else if(tick==4){
            drag(0,0,30,20,true);
            if(!at(2,30,20)||!at(1,300,130)||!require(65,10)){fail("custom folder binding or original layout preservation");return;}
            if(!activate(1)){fail("return to cached icon folder");return;}
        }else if(tick==5){
            drag(300,130,20,0,true);
            if(!at(1,320,130)||!at(0,195,100)){fail("cached folder lost its icons or saved layout");return;}
            puts("PASS: separate wallpapers, shared-folder layouts, custom icon folder and switch-back hit testing");passed=true;PostMessageW(host,WM_CLOSE,0,0);return;
        }
        ++tick;return;
    }
    if(iconLayoutMultiple){
        if(tick==0){
            mouse(WM_LBUTTONDOWN,550,300);mouse(WM_MOUSEMOVE,0,0);mouse(WM_LBUTTONUP,0,0);
            drag(120,0,110,220,true);
            POINT second={};
            if(!require(460,300)||!store.Read(directory+L"icon-shortcuts\\Second.lnk",dpi,second)||abs(second.x-230)>1||abs(second.y-220)>1){fail("Multiple selected icons did not move together");return;}
            auto oldName=directory+L"icon-shortcuts\\Second.lnk",newName=directory+L"icon-shortcuts\\Renamed.lnk";
            if(!MoveFileW(oldName.c_str(),newName.c_str())){fail("Fixture rename failed");return;}
            SHChangeNotify(SHCNE_RENAMEITEM,SHCNF_PATHW|SHCNF_FLUSH,oldName.c_str(),newName.c_str());
        }else if(tick==1){
            POINT renamed={};
            if(!store.Read(directory+L"icon-shortcuts\\Renamed.lnk",dpi,renamed)||abs(renamed.x-230)>1||abs(renamed.y-220)>1){if(++waits<10)return;fail("Rename lost saved position");return;}
            drag(460,300,5000,5000,true);
            if(!require(790,540)){fail("Drag escaped the desktop bounds");return;}
            if(!checkIconResizeLayout()){fail("Icon resize layout regression");return;}
            if(!parseBang(host,L"!nIconArrange",L"PreviewIcons")||!require(0,0)||!store.Read(directory+L"icon-shortcuts\\Renamed.lnk",dpi,renamed)||renamed.x!=120||renamed.y!=0){fail("Arrange bang did not save alphabetical compact positions");return;}
        }else if(tick==2){
            drag(0,0,0,10,true);if(!require(0,10)){fail("Arranged icon hit-test location did not move");return;}
            if(!DeleteFileW(item.c_str())){fail("Could not delete fixture shortcut");return;}
            SHChangeNotify(SHCNE_DELETE,SHCNF_PATHW|SHCNF_FLUSH,item.c_str(),nullptr);
        }else if(tick==3){
            POINT old={};if(store.Read(item,dpi,old)){if(++waits<15)return;fail("Deleted icon was not removed");return;}
            HWND handler=FindWindowW(L"LSnIconMessageHandler",nullptr);
            if(!handler||SendMessageW(handler,RegisterWindowMessageW(L"LiteStep.nIcon.Arrange.v1"),0,0)!=1||!store.Read(directory+L"icon-shortcuts\\Renamed.lnk",dpi,old)||old.x!=0||old.y!=0){fail("Arrange did not close deleted icon's gap");return;}
            puts("PASS: drag, bounds, resize layout, alphabetical arrangement and closing deleted-item gaps");passed=true;PostMessageW(host,WM_CLOSE,0,0);
        }
        ++tick;return;
    }
    if(tick==0){
        if(iconLayoutRestore){if(!require(240,80)){fail("Saved layout missing after restart");return;}drag(240,80,110,0,true);if(!require(350,80)){fail("Restored icon is not at its saved hit-test location");return;}}
        else {drag(0,0,220,80,true);if(!require(220,80)){fail("Drag did not save position");return;}}
    } else if(tick==1&&!iconLayoutRestore){drag(220,80,200,100,false);SetCapture(host);}
    else if(tick==2&&!iconLayoutRestore){ReleaseCapture();drag(220,80,20,0,true);if(!require(240,80)){fail("Capture-loss cancellation did not restore icon");return;}}
    else if(tick==3){DeleteFileW((directory+L"popup-launch-proof.txt").c_str());mouse(WM_LBUTTONDBLCLK,(iconLayoutRestore?350:240)+55,80+25);}
    else if(tick==4){
        if(GetFileAttributesW((directory+L"popup-launch-proof.txt").c_str())==INVALID_FILE_ATTRIBUTES){if(++waits<10)return;fail("Moved shortcut did not launch");return;}
        puts("PASS: icon drag, saved position, capture cancellation, restart hit testing and shortcut launch");
        passed=true;PostMessageW(host,WM_CLOSE,0,0);
    }
    ++tick;
}
