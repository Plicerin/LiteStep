
void ContentPopup::UseProgramsCache(std::shared_ptr<ProgramsMenu::Cache> cache) {
    mProgramsCache=cache;this->dynamic=false;
}
void ContentPopup::ShowCachedPrograms() {
    auto snapshot=mProgramsCache->peek();
    HWND window=mWindow->GetWindowHandle();
    if(!snapshot){
        if(items.empty())AddItem(new InfoItem(this,L"Loading programs..."));
        if(!mProgramsTimer)mProgramsTimer=mWindow->SetCallbackTimer(100,this);return;
    }
    StopProgramsTimer();
    auto preferences=ProgramsMenu::library();
    if(loaded&&mProgramsVersion==snapshot->version&&mProgramsPreferenceVersion==preferences->version())return;
    CloseChild(true);SetKeyboardItem(nullptr);
    for(auto item:items)delete item;items.clear();
    const auto& programs=snapshot->alphabetical;
    if(!mProgramsQuery.empty()){
        auto matches=ProgramsMenu::search(programs,mProgramsQuery);
        AddProgramPage(matches,L"Search: "+mProgramsQuery,{});
        SetPropW(window,L"LiteStep.ProgramsSearch.Results",reinterpret_cast<HANDLE>(matches.size()));
    }else if(source==PROGRAMS){
        using ProgramsMenu::BrowseGroup;
        if(mBrowseGroup==BrowseGroup::Index){
            AddItem(new InfoItem(this,L"Type an app name to search"));
            auto saved=preferences->snapshot();
            if(!saved.pins.empty())AddProgramGroup(BrowseGroup::Pinned);
            std::set<BrowseGroup> groups;
            for(const auto& entry:programs)groups.insert(ProgramsMenu::groupFor(entry.name));
            for(auto group:groups)AddProgramGroup(group);
            if(groups.empty())AddItem(new InfoItem(this,snapshot->errors?L"Programs are temporarily unavailable":L"No programs found"));
        }else{
            std::vector<ProgramsMenu::Entry> entries;
            std::set<std::wstring,ProgramsMenu::Less> unavailable;
            if(mBrowseGroup==BrowseGroup::Pinned){
                for(const auto& pin:preferences->snapshot().pins){
                    auto match=std::find_if(programs.begin(),programs.end(),[&](const ProgramsMenu::Entry& entry){return ProgramsMenu::same(entry.path,pin.path);});
                    if(match!=programs.end())entries.push_back(*match);
                    else{
                        ProgramsMenu::Entry missing;missing.name=pin.name;missing.path=pin.path;
                        entries.push_back(missing);unavailable.insert(pin.path);
                    }
                }
                std::sort(entries.begin(),entries.end(),[](const ProgramsMenu::Entry& a,const ProgramsMenu::Entry& b){return ProgramsMenu::Less()(a.name,b.name);});
            }else{
                for(const auto& entry:programs)if(ProgramsMenu::groupFor(entry.name)==mBrowseGroup)entries.push_back(entry);
            }
            AddProgramPage(entries,ProgramsMenu::groupTitle(mBrowseGroup),unavailable);
        }
    }else{
    const size_t folderBegin=items.size();
    std::vector<std::wstring> roots;
    if(source==START_MENU)roots=snapshot->startMenu;
    else for(auto path:paths)roots.push_back(path);
    for(const auto& path:roots){
        auto folder=snapshot->folders.find(path);if(folder==snapshot->folders.end())continue;
        for(const auto& entry:folder->second){
            PopupItem* item=nullptr;
            if(entry.folder){
                auto existing=std::find_if(items.begin(),items.end(),[&](PopupItem* p){return p->CheckMerge(entry.name.c_str());});
                if(existing!=items.end()){static_cast<nPopup::FolderItem*>(*existing)->AddPath(entry.path.c_str());continue;}
                auto cache=mProgramsCache;
                item=new nPopup::FolderItem(this,entry.name.c_str(),[cache](nPopup::FolderItem::CreationData* data)->Popup*{
                    auto child=new ContentPopup(data->command,false,data->name,nullptr,data->prefix);
                    child->UseProgramsCache(cache);
                    for(auto path:data->paths)child->AddPath(path);
                    return child;
                },new nPopup::FolderItem::CreationData(entry.path.c_str(),entry.name.c_str(),mSettings->GetPrefix()));
            }else{
                item=new ProgramItem(this,entry);
            }
            if(entry.folder&&!noIcons&&entry.icon)item->SetCachedIcon(entry.icon->value);
            AddItem(item);
        }
    }
    if(items.size()==folderBegin)AddItem(new InfoItem(this,snapshot->errors?L"Programs are temporarily unavailable":L"No programs in this folder"));
    std::sort(items.begin()+folderBegin,items.end(),[](PopupItem* a,PopupItem* b){return a->CompareTo(b);});
    }
    loaded=true;mProgramsVersion=snapshot->version;mProgramsPreferenceVersion=preferences->version();
    SetPropW(window,L"LiteStep.ProgramsSearch.Length",reinterpret_cast<HANDLE>(mProgramsQuery.size()));
    SetPropW(window,L"LiteStep.ProgramsCache.Ready",reinterpret_cast<HANDLE>(1));
    SetPropW(window,L"LiteStep.ProgramsCache.Items",reinterpret_cast<HANDLE>(items.size()));
    size_t steps=0;for(auto item:items){if(item->IsFolder()){SetPropW(window,L"LiteStep.ProgramsFirstFolderSteps",reinterpret_cast<HANDLE>(steps));break;}if(item->IsSelectable())++steps;}
}

void ContentPopup::AddProgramGroup(ProgramsMenu::BrowseGroup group){
    auto title=ProgramsMenu::groupTitle(group);
    auto data=new nPopup::FolderItem::CreationData(L"",title,mSettings->GetPrefix());
    AddItem(new nPopup::FolderItem(this,title,[group](nPopup::FolderItem::CreationData* data)->Popup*{
        auto child=new ContentPopup(PROGRAMS,data->name,nullptr,data->prefix);
        child->mBrowseGroup=group;
        return child;
    },data));
}

void ContentPopup::AddProgramPage(const std::vector<ProgramsMenu::Entry>& entries,const std::wstring& heading,
                                  const std::set<std::wstring,ProgramsMenu::Less>& unavailable){
    const size_t pageSize=8;
    size_t pages=(entries.size()+pageSize-1)/pageSize;
    if(mProgramsPage>=pages)mProgramsPage=pages?pages-1:0;
    std::wstring label=heading;
    if(pages>1)label+=L"   ("+std::to_wstring(mProgramsPage+1)+L"/"+std::to_wstring(pages)+L")";
    AddItem(new InfoItem(this,label.c_str()));
    auto window=mWindow->GetWindowHandle();
    SetPropW(window,L"LiteStep.ProgramsPage",reinterpret_cast<HANDLE>(mProgramsPage+1));
    SetPropW(window,L"LiteStep.ProgramsHasNextPage",reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(mProgramsPage+1<pages)));
    auto changePage=[this,window](size_t page){mProgramsPage=page;PostMessageW(window,ProgramsMenu::refreshMessage(),0,0);};
    size_t first=mProgramsPage*pageSize, end=(std::min)(entries.size(),first+pageSize);
    for(size_t i=first;i<end;++i){
        const auto& entry=entries[i];
        bool duplicate=(i>0&&ProgramsMenu::same(entries[i-1].name,entry.name))||
                       (i+1<entries.size()&&ProgramsMenu::same(entries[i+1].name,entry.name));
        std::wstring caption=entry.name;
        if(duplicate){
            auto parent=entry.path.substr(0,entry.path.find_last_of(L'\\'));
            caption+=L" ("+parent.substr(parent.find_last_of(L'\\')+1)+L")";
        }
        AddItem(new ProgramItem(this,entry,!unavailable.count(entry.path),caption));
    }
    if(entries.empty())AddItem(new InfoItem(this,L"No matching apps"));
    const size_t page=mProgramsPage;
    if(page)AddItem(new ProgramActionItem(this,L"Previous page",[changePage,page](){changePage(page-1);}));
    if(page+1<pages)AddItem(new ProgramActionItem(this,L"Next page",[changePage,page](){changePage(page+1);}));
}

bool ContentPopup::HandleProgramsInput(UINT message,WPARAM key){
    if(!mProgramsCache)return false;
    bool changed=false;
    if(message==WM_CHAR){
        if(key==VK_BACK){if(!mProgramsQuery.empty()){wchar_t last=mProgramsQuery.back();mProgramsQuery.pop_back();if(last>=0xDC00&&last<=0xDFFF&&!mProgramsQuery.empty()&&mProgramsQuery.back()>=0xD800&&mProgramsQuery.back()<=0xDBFF)mProgramsQuery.pop_back();changed=true;}}
        else if(key>=32&&key!=127&&mProgramsQuery.size()<128){mProgramsQuery+=wchar_t(key);changed=true;}
        else return false;
    }else if(message==WM_KEYDOWN&&key==VK_ESCAPE&&!mProgramsQuery.empty()){mProgramsQuery.clear();changed=true;}
    else if(message==WM_KEYDOWN&&key=='F'&&(GetKeyState(VK_CONTROL)&0x8000)){mProgramsQuery.clear();changed=true;}
    else return false;
    if(changed){mProgramsPage=0;loaded=false;ShowCachedPrograms();RefreshVisibleLayout();HandleKey(VK_HOME);}
    return true;
}
void ContentPopup::ShowRecentApps(){
    auto state=WindowsRecent::slot();
    auto revision=state?state->history->version():0;
    if(loaded&&revision==mProgramsPreferenceVersion)return;
    CloseChild(true);SetKeyboardItem(nullptr);
    for(auto item:items)delete item;
    items.clear();
    auto window=mWindow->GetWindowHandle();
    if(state){
        auto saved=state->history->snapshot();
        for(const auto& app:saved.recent){
            auto base=app.path.substr(app.path.find_last_of(L'\\')+1);
            if(ProgramsMenu::same(base,L"explorer.exe")){
                AddItem(new CommandItem(this,app.name.c_str(),L"!DesktopOpenExplorer"));
            }else{
                ProgramsMenu::Entry entry;entry.path=app.path;entry.name=app.name;
                AddItem(new ProgramActionItem(this,app.name,[this,entry,window](){
                    if(ProgramsMenu::launch(entry,ProgramsMenu::Action::Open,nullptr))Close();
                    else MessageBoxW(window,L"The application could not be started.",L"LiteStep",MB_OK|MB_ICONERROR);
                }));
            }
        }
        if(!items.empty())AddItem(new ProgramActionItem(this,L"Clear recent apps",[state,window](){
            if(FAILED(state->history->clear()))MessageBoxW(window,L"The history could not be cleared.",L"LiteStep",MB_OK|MB_ICONERROR);
            else PostMessageW(window,ProgramsMenu::refreshMessage(),0,0);
        }));
    }
    if(items.empty())AddItem(new InfoItem(this,L"No recently used apps"));
    mProgramsPreferenceVersion=revision;loaded=true;
}

