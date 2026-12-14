void TileGroup::SetFolder(LPWSTR folder) {
  PIDLIST_ABSOLUTE idList=nullptr;IShellFolder2* next=nullptr;
  HRESULT bound=BindIconFolder(mRootFolder,folder,&idList,&next);
  if(FAILED(bound)) {
    printf("nIcon: folder unavailable (HRESULT=0x%08lX); keeping current view\n",static_cast<unsigned long>(bound));
    return;
  }
  // Resolve first, then retire the old view and worker before releasing its COM
  // folder. No old thumbnails or tiles may survive into the new folder.
  if(mChangeNotifyUID){SHChangeNotifyDeregister(mChangeNotifyUID);mChangeNotifyUID=0;}
  EndIconDrag(false);
  if(mIconLoadTimer){mWindow->ClearCallbackTimer(mIconLoadTimer);mIconLoadTimer=0;}
  mIconLoader.Stop();
  for(auto tile:mTiles)delete tile;
  mTiles.clear();mEmptySpots.clear();mNextPositionID=0;
  mIconInitialLoadComplete=false;mArrangeIconsPending=false;
  SAFERELEASE(mWorkingFolder);mWorkingFolder=next;
  mBoundFolder=folder;
  InitializeIconPositions(folder);
  SHChangeNotifyEntry watchEntries[]={{idList,FALSE}};
  mChangeNotifyUID=SHChangeNotifyRegister(mWindow->GetWindowHandle(),CHANGE_SOURCES,
      CHANGE_EVENTS,mChangeNotifyMsg,1,watchEntries);
  mIconLoader.Start(mWorkingFolder,mTileSettings.mIconSize,mHiddenItems);
  mIconLoadTimer=mWindow->SetCallbackTimer(30,this);
  CoTaskMemFree(idList);
  mWindow->Repaint();
}


