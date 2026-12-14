#include "Taskbar.hpp"
#include "../WindowStateProperty.hpp"

#include "../nShared/StringMap.hpp"

#include "../nCoreApi/Core.h"

#include "../Headers/lsapi.h"

#include <assert.h>
#include <algorithm>
#include <commctrl.h>
#include <windowsx.h>
#include <cmath>

// TODO(Erik):Simplify this
StateDefinition gButtonStates[] = {
  { L"Minimized",               0x0000, 0 }, // 1
  { L"Flashing",                0x0000, 0 }, // 2
  { L"MinimizedFlashing",       0x0003, 2 }, // 3
  { L"Active",                  0x0000, 0 }, // 4
  { L"Hover",                   0x0000, 0 }, // 5
  { L"MinimizedHover",          0x0011, 5 }, // 6
  { L"ActiveHover",             0x0018, 4 }, // 7
  { L"FlashingHover",           0x0012, 5 }, // 8
  { L"MinimizedFlashingHover",  0x0013, 8 }  // 9
};

BYTE gNumButtonStates = _countof(gButtonStates);
#include "DesktopIndicator.hpp"

static const StringMap sDefaults({
  { L"ButtonFlashingColor", L"0xAAFF0000" },
  { L"Width", L"100%" },
});


Taskbar::Taskbar(LPCWSTR prefix, HWND control)
  : mPane(nullptr)
  , mBackgroundPainter(nullptr)
  , mButtonTextPainter(nullptr)
  , mButtonBackgroundPainter(nullptr)
  , mEventHandler(nullptr)
  , mLayoutOnUnlock(false)
  , mLock(1)
{
  mReplacementPosition = mButtons.end();

  ISettingsReader *reader = nCore::CreateSettingsReader(prefix, &sDefaults);
  mEventHandler = nCore::CreateEventHandler(reader);
  mBackgroundPainter = nCore::CreateBackgroundPainter(reader, nullptr, 0);

  PaneInitData initData;
  ZeroMemory(&initData, sizeof(PaneInitData));
  initData.cbSize = sizeof(PaneInitData);
  initData.name = prefix;
  initData.settingsReader = reader;
  initData.messageHandler = (IMessageHandler*)this;
  IPainter *painters[] = { mBackgroundPainter, nCore::GetChildPainter(), &mMarker };
  initData.painters = painters;
  initData.numPainters = _countof(painters);
  mPane = nCore::CreatePane(&initData);
  SetPropW(mPane->GetWindow(),L"LiteStep.nTask.Control.1",control);
  SetPropW(mPane->GetWindow(),L"LiteStep.nTask.ClickActivation.1",reinterpret_cast<HANDLE>(1));
  // Reject activation before Windows deactivates the application. Returning
  // MA_NOACTIVATE alone can arrive after GetForegroundWindow has become null.
  HWND paneWindow=mPane->GetWindow();
  SetWindowLongPtrW(paneWindow,GWL_EXSTYLE,GetWindowLongPtrW(paneWindow,GWL_EXSTYLE)|WS_EX_NOACTIVATE);

  SetWindowSubclass(paneWindow, Route, 1, reinterpret_cast<DWORD_PTR>(this));
  mMonitor = reader->GetMonitor(L"Monitor", MONITOR_ALL);

  ISettingsReader *buttonReader = reader->CreateChild(L"Button");
  mButtonEventHandler = nCore::CreateEventHandler(buttonReader);
  mButtonBackgroundPainter = nCore::CreateBackgroundPainter(buttonReader, gButtonStates,
    gNumButtonStates);
  mButtonTextPainter = nCore::CreateTextPainter(buttonReader, gButtonStates, gNumButtonStates);

  mButtonWidth = buttonReader->GetLength(L"Width", NLENGTH(0, 0, 150));
  mButtonHeight = buttonReader->GetLength(L"Height", NLENGTH(0, 0, 36));
  mButtonMaxWidth = buttonReader->GetLength(L"MaxWidth", mButtonWidth);
  mButtonMaxHeight = buttonReader->GetLength(L"MaxHeight", mButtonHeight);
  const NLENGTH iconX = buttonReader->GetLength(L"IconX", NLENGTH(0, 0, 0));
  const NLENGTH iconY = buttonReader->GetLength(L"IconY", NLENGTH(0, 0, 0));
  const NLENGTH iconSize = buttonReader->GetLength(L"IconSize", NLENGTH(0, 0, 32));
  mButtonIconPosition = NRECT(iconX, iconY, iconX + iconSize, iconY + iconSize);
  const NLENGTH overlaySize = buttonReader->GetLength(L"OverlayIconSize", NLENGTH(0, 0, 16));
  mButtonOverlayIconPosition = NRECT(iconX + iconSize - overlaySize,
    iconY + iconSize - overlaySize, iconX + iconSize, iconY + iconSize);

  mDesktop.reset(new DesktopIndicator(mPane,mButtonBackgroundPainter,reader,buttonReader,prefix));
  buttonReader->Discard();

  mLayoutSettings.Load(reader);

  reader->Discard();
}


Taskbar::~Taskbar() {
  auto window = mPane->GetWindow();
  CancelPress(window);
  RemoveWindowSubclass(window, Route, 1);
  RemovePropW(window,L"LiteStep.nTask.ClickActivation.1");
  mPane->Lock(); // Never paint again.
  
  mButtonMap.clear();
  mButtons.clear();
  mDesktop.reset();
  RemovePropW(mPane->GetWindow(),L"LiteStep.nTask.Control.1");
  RemovePropW(mPane->GetWindow(),L"LiteStep.nTask.Desktop.1");
  mButtonBackgroundPainter->Discard();
  mButtonTextPainter->Discard();
  mButtonEventHandler->Discard();

  mPane->Discard();
  mBackgroundPainter->Discard();
  mEventHandler->Discard();
}


Taskbar::Order Taskbar::Snapshot() const {
  Order order;
  for (const auto& button : mButtons) order.push_back(button.Identity());
  return order;
}

void Taskbar::Restore(const Order& order) {
  // Refresh recreates the panes from an unordered map. Keep surviving windows
  // in their previous order and leave any new tasks at the end.
  for (auto it = order.rbegin(); it != order.rend(); ++it) {
    auto found = mButtonMap.find(it->window);
    if (found != mButtonMap.end() && it->alive())
      mButtons.splice(mButtons.begin(), mButtons, found->second);
  }
}

HWND Taskbar::Hit(POINT pt) const {
  for (const auto& button : mButtons) {
    auto r = button.Bounds();
    if (pt.x >= r.left && pt.x <= r.right && pt.y >= r.top && pt.y <= r.bottom)
      return button.Window();
  }
  return nullptr;
}

void Taskbar::CancelPress(HWND pane) {
  bool pressed = mPressed != nullptr;
  mPressed = nullptr;
  mDragging = false;
  mMarker.set(mPane, nullptr);
  mClickActivation.clear();
  if (pressed && GetCapture() == pane) ReleaseCapture();
}

void Taskbar::UpdateDrop(POINT pt, bool commit) {
  auto source = mButtonMap.find(mPressed);
  if (source == mButtonMap.end() || !source->second->Identity().alive()) {
    mMarker.set(mPane, nullptr);
    return;
  }
  using Start = LayoutSettings::StartPosition;
  auto start = mLayoutSettings.mStartPosition;
  bool across = mLayoutSettings.mPrimaryDirection == LayoutSettings::Direction::Horizontal;
  bool reverse = across ? (start == Start::TopRight || start == Start::BottomRight)
                        : (start == Start::BottomLeft || start == Start::BottomRight);
  RECT client = {};
  GetClientRect(mPane->GetWindow(), &client);
  auto nearest = mButtons.end();
  float distance = 0;
  // Use the actual button rectangles, including wrapped and mirrored layouts.
  // Padding, fixed controls and space outside the taskbar aren't drop targets.
  if (PtInRect(&client, pt) && pt.x >= mButtonArea.left && pt.x < mButtonArea.right &&
      pt.y >= mButtonArea.top && pt.y < mButtonArea.bottom) {
    float along = float(across ? pt.x : pt.y);
    float cross = float(across ? pt.y : pt.x);
    for (auto it = mButtons.begin(); it != mButtons.end(); ++it) {
      auto r = it->Bounds();
      if (cross < (across ? r.top : r.left) || cross > (across ? r.bottom : r.right)) continue;
      float lo = across ? r.left : r.top, hi = across ? r.right : r.bottom;
      // Trailing free space belongs to the final slot, up to the reserved area.
      float gap = std::max(0.f, std::max(lo - along, along - hi));
      if (nearest == mButtons.end() || gap < distance) {
        nearest = it;
        distance = gap;
      }
    }
  }
  if (nearest == mButtons.end() || nearest == source->second || !nearest->Identity().alive()) {
    mMarker.set(mPane, nullptr);
    return;
  }
  auto r = nearest->Bounds();
  auto from = source->second->Bounds();
  float midpoint = across ? (r.left+r.right)*.5f : (r.top+r.bottom)*.5f;
  float origin = across ? (from.left+from.right)*.5f : (from.top+from.bottom)*.5f;
  float delta = float(across ? pt.x : pt.y) - midpoint;
  bool farEdge = std::abs(delta) <= 1.f ? origin < midpoint : delta > 0;
  auto before = nearest;
  if (farEdge != reverse) ++before;
  if (before == source->second || before == std::next(source->second)) {
    mMarker.set(mPane, nullptr);
    return;
  }
  if (commit) {
    // Splice preserves all identities, iterators, event handlers and painters.
    mButtons.splice(before, mButtons, source->second);
    Relayout();
    return;
  }
  float width = std::max(2.f, std::round(mPane->EvaluateLength(NLENGTH(0,0,2), true)));
  float edge = std::round(across ? (farEdge ? r.right : r.left) : (farEdge ? r.bottom : r.top));
  // Place the marker in the gap when the theme has room for it.
  float gap = mPane->EvaluateLength(across ? mLayoutSettings.mColumnSpacing : mLayoutSettings.mRowSpacing, across);
  float shift = std::floor((gap - width)*.5f);
  if (shift > 0 && (farEdge ? edge + shift + width <= (across ? mButtonArea.right : mButtonArea.bottom)
                            : edge - shift - width >= (across ? mButtonArea.left : mButtonArea.top)))
    edge += farEdge ? shift : -shift - width;
  else if (farEdge) edge -= width;
  auto marker = across ? D2D1::RectF(edge, r.top+3, edge+width, r.bottom-3)
                       : D2D1::RectF(r.left+3, edge, r.right-3, edge+width);
  mMarker.set(mPane, &marker);
}

// nCore dispatches mouse messages to whichever child is under the cursor.
// Route the gesture on the owning pane so a drop never clicks that child.
LRESULT CALLBACK Taskbar::Route(HWND pane, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR context) {
  auto& bar = *reinterpret_cast<Taskbar*>(context);
  POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
  switch (msg) {
  case WM_LBUTTONDOWN:
  case WM_LBUTTONDBLCLK:
    if (bar.mPressed) bar.CancelPress(pane);
    if (auto hit = bar.Hit(pt)) {
      bar.mPressed = hit;
      bar.mDown = pt;
      SetCapture(pane);
    }
    break;
  case WM_MOUSEMOVE:
  case WM_LBUTTONUP:
    if (!bar.mPressed) {
      if (msg == WM_LBUTTONUP && bar.Hit(pt)) return 0;
      break;
    }
    if ((msg == WM_MOUSEMOVE && !(w & MK_LBUTTON)) || GetKeyState(VK_ESCAPE) < 0) {
      bar.CancelPress(pane);
      return 0;
    }
    if (std::abs(pt.x-bar.mDown.x) >= GetSystemMetrics(SM_CXDRAG) ||
        std::abs(pt.y-bar.mDown.y) >= GetSystemMetrics(SM_CYDRAG))
      bar.mDragging = true;
    if (bar.mDragging) {
      bar.UpdateDrop(pt, msg == WM_LBUTTONUP);
      if (msg == WM_LBUTTONUP) bar.CancelPress(pane);
      return 0;
    }
    if (msg == WM_LBUTTONUP) {
      if (bar.Hit(pt) != bar.mPressed) { bar.CancelPress(pane); return 0; }
      bar.mPressed = nullptr;
      bar.mReleasing = true;
      if (GetCapture() == pane) ReleaseCapture();
      bar.mReleasing = false;
    }
    break;
  case WM_CAPTURECHANGED:
  case WM_CANCELMODE:
  case WM_RBUTTONDOWN:
  case WM_MBUTTONDOWN:
  case WM_SIZE:
  case WM_NCDESTROY:
    if (bar.mPressed) bar.CancelPress(pane);
    break;
  }
  return DefSubclassProc(pane, msg, w, l);
}

void Taskbar::Initialized() {
  --mLock;
  Relayout();
  mPane->Show();
}


// Since we can't exactly simplify the division of 2 linear equations, we work with pixels here
// and rerun this whenever the taskbar is resized.
void Taskbar::Relayout() {
  if (mLock != 0) {
    mLayoutOnUnlock = true;
    return;
  }
  mLayoutOnUnlock = false;

  mPane->Lock();

  float x0 = 0, y0 = 0, xdir = 0, ydir = 0;
  D2D1_RECT_F padding = mPane->EvaluateRect(mLayoutSettings.mPadding);
  D2D1_SIZE_F size = mPane->GetRenderingSize();
  if(mDesktop->visible()){
    float width=std::max(1.0f,std::min(mPane->EvaluateLength(mDesktop->width,true),size.width-padding.left-padding.right));
    float height=std::min(mPane->EvaluateLength(mButtonHeight,false),size.height-padding.top-padding.bottom);
    mDesktop->position(NRECT(NLENGTH(padding.left,0,0),NLENGTH(padding.top,0,0),NLENGTH(padding.left+width,0,0),NLENGTH(padding.top+height,0,0)));
    padding.left+=width+std::max(0.0f,mPane->EvaluateLength(mLayoutSettings.mColumnSpacing,true));
  }
  mButtonArea = D2D1::RectF(padding.left, padding.top, size.width-padding.right, size.height-padding.bottom);
  mMarker.set(mPane, nullptr);
  if(mButtons.empty()){mPane->Unlock();return;}
  D2D1_SIZE_F contentSize = D2D1::SizeF(
    size.width - padding.left - padding.right,
    size.height - padding.top - padding.bottom);
  if(contentSize.width<=0||contentSize.height<=0){mPane->Unlock();return;}

  switch (mLayoutSettings.mStartPosition) {
  case LayoutSettings::StartPosition::TopLeft:
    x0 = padding.left;
    y0 = padding.top;
    xdir = 1;
    ydir = 1;
    break;

  case LayoutSettings::StartPosition::TopRight:
    x0 = size.width - padding.right;
    y0 = padding.top;
    xdir = -1;
    ydir = 1;
    break;

  case LayoutSettings::StartPosition::BottomLeft:
    x0 = padding.left;
    y0 = size.height - padding.bottom;
    xdir = 1;
    ydir = -1;
    break;

  case LayoutSettings::StartPosition::BottomRight:
    x0 = size.width - padding.right;
    y0 = size.height - padding.bottom;
    xdir = -1;
    ydir = -1;
    break;

  default:
    assert(false); // If we change the enum we should update this function.
  }

  float rowSpacing = mPane->EvaluateLength(mLayoutSettings.mRowSpacing, false);
  float colSpacing = mPane->EvaluateLength(mLayoutSettings.mColumnSpacing, true);
  float buttonCount = (float)mButtons.size();
  if (mLayoutSettings.mPrimaryDirection == LayoutSettings::Direction::Horizontal) {
    float buttonHeight = mPane->EvaluateLength(mButtonHeight, false);
    // We need to consider that buttons can't be split between multiple lines.
    float maxLines = std::max(1.0f, floorf((contentSize.height + rowSpacing) / (buttonHeight + rowSpacing)));
    float columns = ceilf(buttonCount / maxLines);
    float buttonSize = std::min(
      mPane->EvaluateLength(mButtonMaxWidth, true),
      (contentSize.width - colSpacing * (columns - 1)) / columns);
    if (ydir == -1) {
      y0 -= buttonHeight;
    }
    if (xdir == -1) {
      x0 -= buttonSize;
    }

    float x = x0, y = y0;
    for (TaskButton &button : mButtons) {
      button.Position(NRECT(
        NLENGTH(x, 0, 0),
        NLENGTH(y, 0, 0),
        NLENGTH(x + buttonSize, 0, 0),
        NLENGTH(y + buttonHeight, 0, 0)));
      x += xdir*(buttonSize + colSpacing);
      if (x < padding.left || x > size.width - padding.right - buttonSize + 1.0f) {
        x = x0;
        y += ydir*(buttonHeight + rowSpacing);
      }
    }
  } else {
    float buttonWidth = mPane->EvaluateLength(mButtonWidth, true);
    float maxLines = std::max(1.0f, floorf((contentSize.width + colSpacing) / (buttonWidth + colSpacing)));
    float rows = ceilf(buttonCount / maxLines);
    float buttonSize = std::min(
      mPane->EvaluateLength(mButtonMaxHeight, false),
      (contentSize.height - rowSpacing * (rows - 1)) / rows);
    if (ydir == -1) {
      y0 -= buttonSize;
    }
    if (xdir == -1) {
      x0 -= buttonWidth;
    }

    float x = x0, y = y0;
    for (TaskButton &button : mButtons) {
      button.Position(NRECT(
        NLENGTH(x, 0, 0),
        NLENGTH(y, 0, 0),
        NLENGTH(x + buttonWidth, 0, 0),
        NLENGTH(y + buttonSize, 0, 0)));
      y += ydir*(buttonSize + rowSpacing);
      if (y < padding.top || y > size.height - padding.bottom - buttonSize + 1.0f) {
        y = y0;
        x += xdir*(buttonWidth + colSpacing);
      }
    }
  }

  mPane->Unlock();
}


LRESULT Taskbar::HandleMessage(HWND window, UINT msg, WPARAM wParam, LPARAM lParam, NPARAM) {
  if(msg==WM_MOUSEACTIVATE){
    if(HIWORD(lParam)==WM_LBUTTONDOWN||HIWORD(lParam)==WM_LBUTTONDBLCLK)mClickActivation.begin(GetForegroundWindow());
    else mClickActivation.clear();
    return MA_NOACTIVATE;
  }
  if(msg==WM_CANCELMODE||(msg==WM_CAPTURECHANGED&&!mReleasing))mClickActivation.clear();
  if(msg==WM_SIZE)Relayout();
  return mEventHandler->HandleMessage(window, msg, wParam, lParam, nullptr);
};

void Taskbar::RefreshDesktop(){
  if(mDesktop->refresh())Relayout();
  LiteStepWindowState::set(mPane->GetWindow(),L"LiteStep.nTask.Desktop.1",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(mDesktop->current())));
}


void Taskbar::ActiveWindowChanged(HWND, HWND newWindow) {
  HWND active=TaskWindows::representative(newWindow);
  mPane->Lock();
  for(auto& item:mButtonMap){
    if(item.first==active)item.second->ActivateState(TaskButton::State::Active);
    else item.second->ClearState(TaskButton::State::Active);
  }
  mPane->Unlock();
}


void Taskbar::AddTask(HWND window, TaskData &taskData, bool isReplacement) {
  if (mMonitor != MONITOR_ALL && taskData.monitor != mMonitor || mButtonMap.count(window) != 0) {
    return;
  }

  mPane->Lock();

  std::list<TaskButton>::iterator inserted;
  if (isReplacement) {
    inserted=mButtons.emplace(mReplacementPosition, mPane, mButtonBackgroundPainter, mButtonTextPainter,
      mButtonEventHandler, window, taskData, mButtonIconPosition, mButtonOverlayIconPosition, mClickActivation);
    mReplacementPosition = mButtons.end();
  } else {
    mButtons.emplace_back(mPane, mButtonBackgroundPainter, mButtonTextPainter, mButtonEventHandler,
      window, taskData, mButtonIconPosition, mButtonOverlayIconPosition, mClickActivation);
    inserted=--mButtons.end();
  }
  mButtonMap[window] = inserted;

  TaskButton &button = *inserted;
  Relayout();
  button.Show();

  mPane->Unlock();
}


bool Taskbar::GetButtonScreenRect(HWND window, D2D1_RECT_F *rect) {
  auto iter = mButtonMap.find(window);
  if (iter == mButtonMap.end()) {
    return false;
  }
  iter->second->GetButtonScreenRect(rect);
  return true;
}


void Taskbar::Lock() {
  ++mLock;
  mPane->Lock();
}


void Taskbar::MonitorChanged(HWND window, TaskData &taskData) {
  if (taskData.monitor == mMonitor) {
    AddTask(window, taskData, false);
  } else if (mMonitor != MONITOR_ALL) {
    RemoveTask(window, false);
  }
}


void Taskbar::RemoveTask(HWND window, bool isBeingReplaced) {
  auto iter = mButtonMap.find(window);
  if (iter != mButtonMap.end()) {
    // Destroying the actual button may trigger message processing, which may attempt to delete
    // the task once again (WindowMaintenance + LM_WINDOWDESTROYED). Therefore, it must be erased
    // from the mButtonMap before being erased from mButtons.
    if (mPressed == window) CancelPress(mPane->GetWindow());
    auto buttonsIter = iter->second;
    mButtonMap.erase(iter);
    mPane->Lock();
    if (isBeingReplaced) {
      mReplacementPosition = mButtons.erase(buttonsIter);
    } else {
      mReplacementPosition = mButtons.end();
      mButtons.erase(buttonsIter);
    }
    Relayout();
    mPane->Unlock();
  }
}


void Taskbar::RedrawTask(HWND window, DWORD parts, bool flash) {
  auto iter = mButtonMap.find(window);
  if (iter != mButtonMap.end()) {
    iter->second->Redraw(parts);
    if (flash) {
      iter->second->Flash();
    }
  }
}


void Taskbar::Unlock() {
  if (--mLock == 0 && mLayoutOnUnlock) {
    Relayout();
  }
  mPane->Unlock();
}


void Taskbar::UpdateButtonState(HWND window) {
  auto iter = mButtonMap.find(window);
  if (iter != mButtonMap.end()) {
    iter->second->UpdateState();
  }
}
