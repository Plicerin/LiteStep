public:
  bool ArrangeIcons();
  bool SwitchWorkspaceFolder(LPCWSTR overrideFolder);
  bool SavesIconPositions() const { return mSaveIconPositions; }
  void BeginIconDrag(Tile*, LPARAM);
private:
  bool mIconInitialLoadComplete=false,mArrangeIconsPending=false;
  bool mSaveIconPositions=false, mIconDragging=false;
  UINT_PTR mIconDragTimer=0;
  POINT mIconDragStart={};
  std::wstring mIconGroupName;
  std::wstring mBoundFolder;
  IconPositionStore mIconPositions;
  IconFolderLoader mIconLoader;
  UINT_PTR mIconLoadTimer=0;
  struct DragTile { Tile* tile; POINT origin; };
  std::vector<DragTile> mDraggedIcons;
  std::wstring IconKey(PCITEMID_CHILD) const;
  UINT IconDpi() const;
  void InitializeIconPositions(LPCWSTR);
  bool RestoreIconPosition(PCITEMID_CHILD,POINT&) const;
  bool IconSpotFree(POINT,Tile* ignore=nullptr) const;
  POINT FreeIconSpot(POINT) const;
  void PlaceIcon(Tile*, POINT);
  void SaveIconPosition(Tile*);
  void MoveIconDrag(LPARAM);
  void EndIconDrag(bool);
  void ClampIconPositions();
