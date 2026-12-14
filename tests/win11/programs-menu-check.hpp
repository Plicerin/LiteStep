#pragma once
static bool programsMenuCheck=false;
static int programsMenuPhase=0,programsMenuWait=0;
static void programsMenuTick(){
    if(programsMenuPhase==0){
        auto start=GetTickCount64();BOOL opened=parseBang(host,L"!PopupPrograms",L"120 200");auto elapsed=GetTickCount64()-start;
        printf("Programs open: %llu ms\n",elapsed);
        if(!opened||popups().empty()||elapsed>1000){fail("Programs blocked the UI or failed to open");return;}
        rootPopup=popups()[0];programsMenuPhase=1;return;
    }
    if(programsMenuPhase==1){
        if(!GetPropW(rootPopup,L"LiteStep.ProgramsCache.Ready")){
            if(++programsMenuWait>20)fail("Programs placeholder did not populate");return;
        }
        printf("Programs cached items: %llu\n",reinterpret_cast<ULONG_PTR>(GetPropW(rootPopup,L"LiteStep.ProgramsCache.Items")));
        for(int i=0;i<5;++i){
            SendMessageW(rootPopup,WM_KEYDOWN,VK_ESCAPE,0);
            auto start=GetTickCount64();parseBang(host,L"!PopupPrograms",L"120 200");auto elapsed=GetTickCount64()-start;
            printf("Programs reopen %d: %llu ms\n",i+1,elapsed);
            if(popups().empty()||elapsed>500){fail("Cached Programs reopen blocked");return;}
            rootPopup=popups()[0];
        }
        SendMessageW(rootPopup,WM_KEYDOWN,VK_HOME,0);
        auto steps=reinterpret_cast<ULONG_PTR>(GetPropW(rootPopup,L"LiteStep.ProgramsFirstFolderSteps"));for(ULONG_PTR i=0;i<steps;++i)SendMessageW(rootPopup,WM_KEYDOWN,VK_DOWN,0);
        SendMessageW(rootPopup,WM_KEYDOWN,VK_RIGHT,0);
        if(!submenu()||!GetPropW(submenu(),L"LiteStep.ProgramsCache.Ready")){fail("Nested Programs folder did not use shared cache");return;}
        auto rows=[](HWND w){return reinterpret_cast<ULONG_PTR>(GetPropW(w,L"LiteStep.ProgramsCache.Items"));};
        if(rows(rootPopup)>9||rows(submenu())>11){fail("Alphabetical index or app page exceeded its row limit");return;}
        printf("Compact Programs index: %llu rows; first group: %llu rows\n",rows(rootPopup),rows(submenu()));
        if(GetPropW(submenu(),L"LiteStep.ProgramsHasNextPage")){
            HWND group=submenu();
            SendMessageW(group,WM_KEYDOWN,VK_END,0);SendMessageW(group,WM_KEYDOWN,VK_RETURN,0);
            MSG pageRefresh{};
            auto msg=RegisterWindowMessageW(L"LiteStep.ProgramsMenu.Refresh.1");
            if(!PeekMessageW(&pageRefresh,group,msg,msg,PM_REMOVE)){fail("Next page did not request refresh");return;}
            DispatchMessageW(&pageRefresh);
            if(reinterpret_cast<ULONG_PTR>(GetPropW(group,L"LiteStep.ProgramsPage"))!=2||rows(group)>11){fail("Could not browse the second app page");return;}
        }
        if(!IsWindowVisible(rootPopup)){fail("Lazy submenu construction dismissed its parent");return;}
        SendMessageW(submenu(),WM_KEYDOWN,VK_ESCAPE,0);
        printf("After folder Escape: root visible=%d\n",IsWindowVisible(rootPopup));
        const wchar_t* absent=L"zzq-no-program-exists-847236";
        auto begin=GetTickCount64();for(auto p=absent;*p;++p)SendMessageW(rootPopup,WM_CHAR,*p,0);
        if(GetTickCount64()-begin>2000||reinterpret_cast<ULONG_PTR>(GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Length"))!=wcslen(absent)||GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Results")){fail("Cached search did not handle typed query / empty results");return;}
        SendMessageW(rootPopup,WM_KEYDOWN,VK_ESCAPE,0);
        printf("After search Escape: visible=%d query=%llu\n",IsWindowVisible(rootPopup),reinterpret_cast<ULONG_PTR>(GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Length")));
        if(!IsWindowVisible(rootPopup)||GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Length")){fail("Escape did not clear search while keeping Programs open");return;}
        SendMessageW(rootPopup,WM_CHAR,'a',0);
        if(!GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Results")){fail("Search did not find known program names");return;}
        SendMessageW(rootPopup,WM_KEYDOWN,VK_HOME,0);SendMessageW(rootPopup,WM_KEYDOWN,VK_DOWN,0);SendMessageW(rootPopup,WM_KEYDOWN,VK_UP,0);
        programsMenuPhase=3;SendMessageW(rootPopup,WM_KEYDOWN,VK_APPS,0);
        if(programsMenuPhase!=4){fail("Keyboard program context menu did not open");return;}
        printf("After context menu: visible=%d query=%llu\n",IsWindowVisible(rootPopup),reinterpret_cast<ULONG_PTR>(GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Length")));
        return; // Let the native menu's key/message stack unwind before more input.
    }
    if(programsMenuPhase==4){
        SendMessageW(rootPopup,WM_CHAR,VK_BACK,0);
        printf("After Backspace: visible=%d query=%llu\n",IsWindowVisible(rootPopup),reinterpret_cast<ULONG_PTR>(GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Length")));
        if(GetPropW(rootPopup,L"LiteStep.ProgramsSearch.Length")){fail("Backspace did not clear search");return;}
        puts("PASS: shared cached Programs/nested folders, fast reopens, typed search/no-results, Escape/Backspace, arrows and keyboard context menu cancellation. No program launched.");
        passed=true;PostMessageW(host,WM_CLOSE,0,0);programsMenuPhase=5;
    }
    if(programsMenuPhase==3){HWND menu=FindWindowW(L"#32768",nullptr);DWORD pid=0;GetWindowThreadProcessId(menu,&pid);if(!menu||pid!=GetCurrentProcessId()){fail("Program context menu is missing");EndMenu();return;}programsMenuPhase=4;EndMenu();}
}
