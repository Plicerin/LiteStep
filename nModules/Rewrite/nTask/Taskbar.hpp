#pragma once

#include "TaskButton.hpp"
#include "DropMarker.hpp"
#include <vector>

#include "../nShared/LayoutSettings.hpp"

#include "../nCoreApi/IDiscardablePainter.hpp"
#include "../nCoreApi/IEventHandler.hpp"
#include "../nCoreApi/IPane.hpp"

#include <list>
#include <unordered_map>
#include <memory>
class DesktopIndicator;

class Taskbar : public IMessageHandler {
public:
  explicit Taskbar(LPCWSTR prefix, HWND control);
  ~Taskbar();

  // IMessageHandler
public:
  LRESULT APICALL HandleMessage(HWND, UINT message, WPARAM, LPARAM, NPARAM) override;

public:
  void ActiveWindowChanged(HWND oldWindow, HWND newWindow);
  void AddTask(HWND, TaskData&, bool isReplacement);
  bool GetButtonScreenRect(HWND window, D2D1_RECT_F*);
  void Lock();
  void MonitorChanged(HWND, TaskData&);
  void RedrawTask(HWND window, DWORD parts, bool flash);
  void RemoveTask(HWND window, bool isBeingReplaced);
  void Unlock();
  void UpdateButtonState(HWND window);
  void RefreshDesktop();
  bool HasButton(HWND window)const{return mButtonMap.count(window)!=0;}

  void Initialized();
  using Order = std::vector<TaskWindows::Identity>;
  Order Snapshot() const;
  void Restore(const Order& order);

private:
  void Relayout();
  static LRESULT CALLBACK Route(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
  HWND Hit(POINT pt) const;
  void CancelPress(HWND pane);
  void UpdateDrop(POINT pt, bool commit);
  DropMarker mMarker;
  D2D1_RECT_F mButtonArea = {};
  HWND mPressed = nullptr;
  POINT mDown = {};
  bool mDragging = false;
  bool mReleasing = false;

  // Settings
private:
  LayoutSettings mLayoutSettings;
  NLENGTH mButtonMaxWidth;
  NLENGTH mButtonMaxHeight;
  NLENGTH mButtonWidth;
  NLENGTH mButtonHeight;
  NRECT mButtonIconPosition;
  NRECT mButtonOverlayIconPosition;
  UINT mMonitor;

private:
  IPane *mPane;
  TaskWindows::ClickActivation mClickActivation;
  std::unique_ptr<DesktopIndicator> mDesktop;
  IDiscardablePainter *mBackgroundPainter;
  IEventHandler *mEventHandler;
  int mLock;
  bool mLayoutOnUnlock;

private:
  IDiscardablePainter *mButtonTextPainter;
  IDiscardablePainter *mButtonBackgroundPainter;
  IEventHandler *mButtonEventHandler;
  std::list<TaskButton> mButtons;
  std::unordered_map<HWND, std::list<TaskButton>::iterator> mButtonMap;
  std::list<TaskButton>::const_iterator mReplacementPosition;

  // ButtonSettings
};
