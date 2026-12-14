
void Popup::SetKeyboardItem(PopupItem* item) {
    if(!item){keyboardQuery.clear();keyboardQueryTime=0;}
    if(keyboardItem&&keyboardItem!=item){
        if(keyboardItem->IsFolder())mPopupSettings.mFolderStateRender.ClearState(nPopup::FolderItem::State::Hover,keyboardItem->GetWindow());
        else mPopupSettings.mCommandStateRender.ClearState(CommandItem::State::Hover,keyboardItem->GetWindow());
    }
    keyboardItem=item;
    if(item){
        if(item->IsFolder())mPopupSettings.mFolderStateRender.ActivateState(nPopup::FolderItem::State::Hover,item->GetWindow());
        else mPopupSettings.mCommandStateRender.ActivateState(CommandItem::State::Hover,item->GetWindow());
    }
    auto at=std::find(items.begin(),items.end(),item);
    SetPropW(mWindow->GetWindowHandle(),L"LiteStep.PopupSelection.1",
        reinterpret_cast<HANDLE>(at==items.end()?0:static_cast<INT_PTR>(at-items.begin()+1)));
}

bool Popup::HandleText(wchar_t key) {
    // Programs consumes WM_CHAR first for its full catalogue search. Ordinary
    // menus use prefix selection without activating a command just by typing.
    if(key<32||key==127||items.empty())return false;
    auto now=GetTickCount64();
    if(now-keyboardQueryTime>1000)keyboardQuery.clear();
    keyboardQueryTime=now;
    bool cycle=keyboardQuery.size()==1&&CompareStringOrdinal(keyboardQuery.c_str(),1,&key,1,TRUE)==CSTR_EQUAL;
    if(!cycle&&keyboardQuery.size()<128)keyboardQuery+=key;
    auto at=std::find(items.begin(),items.end(),keyboardItem);
    int current=at==items.end()?-1:static_cast<int>(at-items.begin()),count=static_cast<int>(items.size());
    auto find=[&](const std::wstring& query,bool after)->PopupItem*{
        for(int i=after?1:0;i<count+(after?1:0);++i){
            int index=(current+i+count)%count;auto item=items[index];if(!item->IsSelectable())continue;
            auto label=item->GetWindow()->GetText();
            if(label&&wcslen(label)>=query.size()&&CompareStringOrdinal(label,static_cast<int>(query.size()),query.c_str(),static_cast<int>(query.size()),TRUE)==CSTR_EQUAL)return item;
        }return nullptr;
    };
    PopupItem* found=find(keyboardQuery,cycle||current<0);
    if(!found&&keyboardQuery.size()>1){keyboardQuery.assign(1,key);found=find(keyboardQuery,true);}
    if(found){CloseChild();SetKeyboardItem(found);SetFocus(mWindow->GetWindowHandle());}
    return true;
}

bool Popup::HandleKey(WPARAM key) {
    if(key==VK_HOME||key==VK_END||key==VK_UP||key==VK_DOWN||key==VK_LEFT||key==VK_RIGHT||key==VK_RETURN||key==VK_ESCAPE)keyboardQuery.clear();
    if(key==VK_PRIOR||key==VK_NEXT){
        keyboardQuery.clear();
        // Page navigation stops at the edge instead of wrapping past short menus.
        for(int step=0;step<10;++step){
            auto at=std::find(items.begin(),items.end(),keyboardItem);
            int index=at==items.end()?(key==VK_NEXT?-1:static_cast<int>(items.size())):static_cast<int>(at-items.begin());
            int direction=key==VK_NEXT?1:-1;PopupItem* next=nullptr;
            for(index+=direction;index>=0&&index<static_cast<int>(items.size());index+=direction)if(items[index]->IsSelectable()){next=items[index];break;}
            if(!next)break;CloseChild();SetKeyboardItem(next);
        }
        SetFocus(mWindow->GetWindowHandle());return true;
    }
    if(key==VK_APPS||(key==VK_F10&&(GetKeyState(VK_SHIFT)&0x8000))){
        if(!keyboardItem)HandleKey(VK_HOME);if(keyboardItem)keyboardItem->HandleMessage(mWindow->GetWindowHandle(),WM_CONTEXTMENU,0,-1,nullptr);return true;
    }
    if(key==VK_ESCAPE||key==VK_LEFT){
        if(owner)owner->CloseChild();else if(key==VK_ESCAPE)Close();
        return true;
    }
    if(key==VK_UP||key==VK_DOWN||key==VK_HOME||key==VK_END){
        int count=static_cast<int>(items.size());if(!count)return true;
        auto at=std::find(items.begin(),items.end(),keyboardItem);
        int index=at==items.end()?-1:static_cast<int>(at-items.begin());
        int direction=(key==VK_UP||key==VK_END)?-1:1;
        if(key==VK_HOME||key==VK_END||index<0)index=direction>0?-1:count;
        for(int i=0;i<count;++i){
            index=(index+direction+count)%count;
            if(items[index]->IsSelectable()){
                CloseChild();SetKeyboardItem(items[index]);
                SetFocus(mWindow->GetWindowHandle());break;
            }
        }
        return true;
    }
    if(key==VK_RETURN||key==VK_RIGHT){
        if(!keyboardItem)HandleKey(VK_HOME);
        auto item=keyboardItem;if(!item)return true;
        if(item->IsFolder()){
            auto child=static_cast<nPopup::FolderItem*>(item)->GetPopup();
            if(child){
                RECT r={};item->GetWindow()->GetScreenRect(&r);OpenChild(child,&r,item);
                mPopupSettings.mFolderStateRender.ActivateState(nPopup::FolderItem::State::Open,item->GetWindow());
                child->HandleKey(VK_HOME);
            }
        }else if(key==VK_RETURN){
            // Preserve original command/shortcut execution and dismissal behavior.
            item->HandleMessage(mWindow->GetWindowHandle(),WM_LBUTTONDOWN,MK_LBUTTON,0,nullptr);
        }
        return true;
    }
    return false;
}
