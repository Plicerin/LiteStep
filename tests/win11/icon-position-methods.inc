bool TileGroup::ArrangeIcons() {
  if(!mIconInitialLoadComplete){mArrangeIconsPending=true;return true;}
  EndIconDrag(false);
  struct Entry {Tile* tile;std::wstring name,key;POINT point;};
  std::vector<Entry> ordered;
  for(auto tile:mTiles){
    wchar_t name[32768]={};tile->GetDisplayName(SHGDN_NORMAL,name,_countof(name));
    ordered.push_back({tile,name,IconKey(tile->GetItem()),{}});
  }
  std::sort(ordered.begin(),ordered.end(),[](const Entry& a,const Entry& b){
    int order=StrCmpLogicalW(a.name.c_str(),b.name.c_str());
    return order?order<0:a.key<b.key;
  });
  int width=int(mWindow->GetSize().width),height=int(mWindow->GetSize().height),index=0;
  if(width<mTileWidth||height<mTileHeight)return false;
  // Validate the entire grid before touching any positions.
  for(auto& entry:ordered){
    auto r=mLayoutSettings.RectFromID(index++,mTileWidth,mTileHeight,width,height);
    if(r.left<0||r.top<0||r.right>width||r.bottom>height)return false;
    entry.point={r.left,r.top};
  }
  Window::UpdateLock lock(mWindow);
  mEmptySpots.clear();mNextPositionID=int(ordered.size());index=0;
  bool saved=true;
  for(auto& entry:ordered){
    entry.tile->SetPosition(index++,entry.point.x,entry.point.y);
    if(mSaveIconPositions&&!mIconPositions.Save(entry.key,IconDpi(),entry.point))saved=false;
  }
  mWindow->Repaint();
  printf("nIcon: arranged %zu icons by name; positions saved=%d\n",ordered.size(),saved);fflush(stdout);
  return saved;
}
std::wstring TileGroup::IconKey(PCITEMID_CHILD item) const {
  wchar_t name[32768]={};
  STRRET value={};
  return SUCCEEDED(mWorkingFolder->GetDisplayNameOf(item,SHGDN_FORPARSING,&value))&&SUCCEEDED(StrRetToBufW(&value,item,name,_countof(name)))?name:L"";
}
UINT TileGroup::IconDpi() const {
  auto getDpi=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
  UINT dpi=getDpi?getDpi(mWindow->GetWindowHandle()):96; return dpi?dpi:96;
}
void TileGroup::InitializeIconPositions(LPCWSTR folder) {
  if (!mSaveIconPositions) return;
  wchar_t path[32768]={};
  mIconPositions.Open(mIconGroupName,SUCCEEDED(GetFolderPath(path,_countof(path)))?path:folder,
      !_wcsicmp(mIconGroupName.c_str(),L"PreviewIcons")?workspaceId:L"");
}
bool TileGroup::SwitchWorkspaceFolder(LPCWSTR overrideFolder) {
  wchar_t configured[MAX_PATH]={};
  mSettings->GetString(L"Folder",configured,_countof(configured),L"Desktop");
  const std::wstring destination=*overrideFolder?overrideFolder:configured;
  if(_wcsicmp(mBoundFolder.c_str(),destination.c_str())){
    std::vector<wchar_t> path(destination.begin(),destination.end());
    path.push_back(0);
    SetFolder(path.data());
    return !_wcsicmp(mBoundFolder.c_str(),destination.c_str());
  }
  // Same shell folder: retain tiles, textures, notifications and the worker.
  EndIconDrag(false);
  if(mInRectangleSelection)EndRectangleSelection(mRectangleStart);
  if(!mSaveIconPositions)return true;
  InitializeIconPositions(mBoundFolder.c_str());
  std::list<Tile*> pending;
  pending.swap(mTiles);
  // Reserve saved spots before placing unpositioned items. Old positions must
  // not block a swap of two icons between workspaces.
  for(int pass=0;pass<2;++pass){
    for(auto it=pending.begin();it!=pending.end();){
      auto here=it++;
      Tile* tile=*here;
      POINT point={};
      bool saved=RestoreIconPosition(tile->GetItem(),point);
      if((pass==0)!=saved)continue;
      if(!saved){
        RECT r=mLayoutSettings.RectFromID(tile->GetPositionID(),mTileWidth,mTileHeight,
            int(mWindow->GetSize().width+.5f),int(mWindow->GetSize().height+.5f));
        point={r.left,r.top};
      }
      point=FreeIconSpot(point);
      auto old=tile->GetWindow()->GetPosition();
      if(old.x!=point.x||old.y!=point.y)tile->SetPosition(tile->GetPositionID(),point.x,point.y);
      if(tile->IsSelected())tile->Deselect();
      mTiles.splice(mTiles.end(),pending,here);
    }
  }
  return true;
}
bool TileGroup::RestoreIconPosition(PCITEMID_CHILD item,POINT& point) const {
  return mSaveIconPositions&&mIconPositions.Read(IconKey(item),IconDpi(),point);
}
bool TileGroup::IconSpotFree(POINT point,Tile* ignore) const {
  RECT proposed={point.x,point.y,point.x+mTileWidth,point.y+mTileHeight};
  for (auto tile:mTiles) {
    if (tile==ignore) continue;
    auto pos=tile->GetWindow()->GetPosition();
    RECT other={LONG(pos.x),LONG(pos.y),LONG(pos.x)+mTileWidth,LONG(pos.y)+mTileHeight},overlap;
    if (IntersectRect(&overlap,&proposed,&other)) return false;
  }
  return true;
}
POINT TileGroup::FreeIconSpot(POINT preferred) const {
  int width=int(mWindow->GetSize().width),height=int(mWindow->GetSize().height);
  preferred.x=(std::max)(0L,(std::min)(preferred.x,LONG(width-mTileWidth)));
  preferred.y=(std::max)(0L,(std::min)(preferred.y,LONG(height-mTileHeight)));
  if (IconSpotFree(preferred)) return preferred;
  // Deterministic column-first fallback for new items or an occupied restored location.
  for (int x=0;x+mTileWidth<=width;x+=mTileWidth)
    for (int y=0;y+mTileHeight<=height;y+=mTileHeight) {
      POINT point={x,y}; if (IconSpotFree(point)) return point;
    }
  return preferred; // A completely full surface retains all items within reach.
}
void TileGroup::PlaceIcon(Tile* tile,POINT point) {
  point=FreeIconSpot(point);
  tile->SetPosition(tile->GetPositionID(),point.x,point.y);
}
void TileGroup::SaveIconPosition(Tile* tile) {
  if (!mSaveIconPositions) return;
  auto pos=tile->GetWindow()->GetPosition();
  if (!mIconPositions.Save(IconKey(tile->GetItem()),IconDpi(),{LONG(pos.x),LONG(pos.y)}))
    OutputDebugStringW(L"nIcon: could not save icon position\n");
}
void TileGroup::BeginIconDrag(Tile* clicked,LPARAM mouse) {
  if (!mSaveIconPositions || !clicked->IsSelected()) return;
  EndIconDrag(false);
  mIconDragStart={GET_X_LPARAM(mouse),GET_Y_LPARAM(mouse)};
  for (auto tile:mTiles) if (tile->IsSelected()) {
    auto pos=tile->GetWindow()->GetPosition();
    mDraggedIcons.push_back({tile,{LONG(pos.x),LONG(pos.y)}});
  }
  mWindow->SetMouseCapture(this);
  mIconDragTimer=mWindow->SetCallbackTimer(50,this);
}
void TileGroup::MoveIconDrag(LPARAM mouse) {
  if (mDraggedIcons.empty()) return;
  int dx=GET_X_LPARAM(mouse)-mIconDragStart.x,dy=GET_Y_LPARAM(mouse)-mIconDragStart.y;
  if (!mIconDragging && abs(dx)<GetSystemMetrics(SM_CXDRAG) && abs(dy)<GetSystemMetrics(SM_CYDRAG)) return;
  mIconDragging=true;
  int minX=-INT_MAX,minY=-INT_MAX,maxX=int(mWindow->GetSize().width),maxY=int(mWindow->GetSize().height);
  for (auto& entry:mDraggedIcons) {
    minX=(std::max)(minX,-int(entry.origin.x)); minY=(std::max)(minY,-int(entry.origin.y));
    maxX=(std::min)(maxX,int(mWindow->GetSize().width)-mTileWidth-int(entry.origin.x));
    maxY=(std::min)(maxY,int(mWindow->GetSize().height)-mTileHeight-int(entry.origin.y));
  }
  dx=(std::max)(minX,(std::min)(dx,maxX));dy=(std::max)(minY,(std::min)(dy,maxY));
  for (auto& entry:mDraggedIcons) entry.tile->SetPosition(entry.tile->GetPositionID(),entry.origin.x+dx,entry.origin.y+dy);
}
void TileGroup::EndIconDrag(bool commit) {
  if (mDraggedIcons.empty()) return;
  if (mIconDragTimer) { mWindow->ClearCallbackTimer(mIconDragTimer);mIconDragTimer=0; }
  if (mIconDragging&&commit) {
    for (auto& entry:mDraggedIcons) {
      auto p=entry.tile->GetWindow()->GetPosition();RECT a={LONG(p.x),LONG(p.y),LONG(p.x)+mTileWidth,LONG(p.y)+mTileHeight};
      for (auto other:mTiles) {
        bool selected=false;for(auto& moving:mDraggedIcons)if(moving.tile==other)selected=true;
        if(selected)continue;
        auto q=other->GetWindow()->GetPosition();RECT b={LONG(q.x),LONG(q.y),LONG(q.x)+mTileWidth,LONG(q.y)+mTileHeight},overlap;
        if(IntersectRect(&overlap,&a,&b))commit=false;
      }
    }
  }
  for (auto& entry:mDraggedIcons) {
    if (!commit) entry.tile->SetPosition(entry.tile->GetPositionID(),entry.origin.x,entry.origin.y);
    else if (mIconDragging) SaveIconPosition(entry.tile);
  }
  mDraggedIcons.clear();mIconDragging=false;
  mWindow->ReleaseMouseCapture();
}
void TileGroup::ClampIconPositions() {
  if (!mSaveIconPositions) return;
  const int width=int(mWindow->GetSize().width),height=int(mWindow->GetSize().height);
  // A transient zero/tiny parent during display changes is not a new layout.
  if(width<mTileWidth || height<mTileHeight)return;
  EndIconDrag(false);
  std::vector<POINT> positions;
  for(auto tile:mTiles){auto p=tile->GetWindow()->GetPosition();positions.push_back({LONG(p.x),LONG(p.y)});}
  auto fitted=FitIconLayout(positions,width,height,mTileWidth,mTileHeight);
  size_t i=0;
  for(auto tile:mTiles){
    if(fitted[i].x!=positions[i].x || fitted[i].y!=positions[i].y)
      tile->SetPosition(tile->GetPositionID(),fitted[i].x,fitted[i].y);
    ++i;
  }
  // Preserve saved positions: a temporary display shrink must not overwrite
  // the user's preferred layout on their normal monitor.
}
