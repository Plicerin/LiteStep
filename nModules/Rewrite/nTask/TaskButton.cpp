#include "TaskButton.hpp"

#include "../nCoreApi/Core.h"

#include "../Headers/lsapi.h"
#include "../Headers/Macros.h"

#include <Shellapi.h>

extern BOOL gActiveWindowTracking;
extern HWND gActiveWindow;
extern HWND gPreviouslyActiveWindow;
extern StateDefinition gButtonStates[];
extern BYTE gNumButtonStates;


TaskButton::TaskButton(IPane *parent, IPainter *backgroundPainter, IPainter *textPainter,
    IEventHandler *eventHandler, HWND window, TaskData &taskData,
    const NRECT &iconPosition, const NRECT &overlayIconPosition, TaskWindows::ClickActivation &clickActivation)
  : mEventHandler(eventHandler)
  , mIconPainter(nullptr)
  , mOverlayIconPainter(nullptr)
  , mTaskData(taskData)
  , mFlashInterval(0)
  , mWindow(window)
  , mIdentity(window)
  , mClickActivation(clickActivation)
{
  mIconPosition = iconPosition;
  mIconPainter = nCore::CreateImagePainter();
  mIconPainter->SetPosition(mIconPosition, nullptr);
  mIconPainter->SetImage(nCore::GetWindowIcon(window, 32));

  mOverlayIconPosition = overlayIconPosition;
  mOverlayIconPainter = nCore::CreateImagePainter();
  mOverlayIconPainter->SetPosition(mOverlayIconPosition, nullptr);

  PaneInitData initData;
  ZeroMemory(&initData, sizeof(PaneInitData));
  initData.cbSize = sizeof(PaneInitData);
  initData.messageHandler = this;
  IPainter *painters[] = { backgroundPainter, textPainter, mIconPainter, mOverlayIconPainter };
  initData.painters = painters;
  initData.numPainters = _countof(painters);
  initData.states = gButtonStates;
  initData.numStates = gNumButtonStates;
  mPane = parent->CreateChild(&initData);

  if (taskData.minimized) {
    ActivateState(State::Minimized);
  }
  if (TaskWindows::active(window, GetForegroundWindow())) {
    ActivateState(State::Active);
  }

  wchar_t windowText[256];
  GetWindowText(window, windowText, 256);
  mPane->SetText(windowText);

}


TaskButton::~TaskButton() {
  mMenu.cancel();
  if (mFlashInterval) {
    nCore::ClearInterval(mFlashInterval);
  }
  mPane->Discard();
  mIconPainter->Discard();
  mOverlayIconPainter->Discard();
}


void TaskButton::ActivateState(State state) {
  mPane->ActivateState(state);
  if (state == State::Active) {
    if (mFlashInterval) {
      nCore::ClearInterval(mFlashInterval);
      mFlashInterval = 0;
      ClearState(State::Flashing);
    }
    ClearState(State::Minimized);
  } else if (state == State::Minimized) {
    mTaskData.minimized = true;
  }
}


void TaskButton::ClearState(State state) {
  mPane->ClearState(state);
  if (state == State::Minimized) {
    mTaskData.minimized = false;
  }
}


void TaskButton::Flash() {
  if (!mFlashInterval) {
    ActivateState(State::Flashing);
    mFlashInterval = nCore::SetInterval(500, this);
  }
}


void TaskButton::GetButtonScreenRect(D2D1_RECT_F *rect) {
  WINDOWPLACEMENT wp = {sizeof(wp)};
  GetWindowPlacement(mWindow, &wp);
  if (wp.showCmd == SW_SHOWMINIMIZED || wp.showCmd == SW_SHOWMINNOACTIVE) {
    // The window is being minimized.
    ActivateState(State::Minimized);
  }
  mPane->GetScreenPosition(rect);
}


void TaskButton::Position(const NRECT &position) {
  mPane->Position(&position);
}


void TaskButton::Show() {
  mPane->Show();
}


void TaskButton::Redraw(DWORD parts) {
  mPane->Lock();
  if (CHECKFLAG(parts, Part::Text)) {
    wchar_t windowText[256];
    GetWindowText(mWindow, windowText, 256);
    mPane->SetText(windowText);
  }
  if (CHECKFLAG(parts, Part::Icon)) {
    mIconPainter->SetImage(nCore::GetWindowIcon(mWindow, 32));
    mPane->Repaint(&mIconPosition);
  }
  if (CHECKFLAG(parts, Part::OverlayIcon)) {
    mOverlayIconPainter->SetImage(mTaskData.overlayIcon);
    mPane->Repaint(&mOverlayIconPosition);
  }
  mPane->Unlock();
}


LRESULT TaskButton::HandleMessage(HWND window, UINT msg, WPARAM wParam, LPARAM lParam, NPARAM) {
  switch (msg) {
  case WM_MOUSEMOVE:
    ActivateState(State::Hover);
    return 0;

  case WM_MOUSELEAVE:
    ClearState(State::Hover);
    return 0;

  case WM_TIMER:
    if (wParam == mFlashInterval) {
      mPane->ToggleState(State::Flashing);
    }
    return 0;

  case WM_LBUTTONDOWN:
  case WM_LBUTTONDBLCLK:
    mClickActivation.press(GetForegroundWindow(),window);
    return 0;

  case WM_LBUTTONUP:
    SelectTask(mClickActivation.take(GetForegroundWindow(),window));
    return 0;

  case WM_RBUTTONUP:
    mClickActivation.clear();
    ShowContextMenu();
    return 0;

  case WM_MBUTTONUP:
    mClickActivation.clear();
    OpenTaskProcess();
    return 0;
  }
  return mEventHandler->HandleMessage(window, msg, wParam, lParam, this);
};


bool TaskButton::ProcessEvent(LPCWSTR) {
  return false;
}


void TaskButton::SelectTask(HWND foreground) {
  if(!mIdentity.alive())return;
  if(gActiveWindowTracking&&(!TaskWindows::active(mWindow,GetForegroundWindow())||IsIconic(mWindow)))MoveMouseToWindow();
  TaskWindows::select(mWindow,foreground);
}


void TaskButton::MoveMouseToWindow() {
  WINDOWPLACEMENT placement = {sizeof(placement)};
  RECT &rect = placement.rcNormalPosition;
  if(!GetWindowPlacement(mWindow, &placement))return;
  SetCursorPos((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
}


void TaskButton::OpenTaskProcess() {
  if(!mIdentity.alive())return;
  DWORD processId;
  GetWindowThreadProcessId(mWindow, &processId);
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
  if (process) {
    wchar_t processPath[MAX_PATH];
    DWORD size = MAX_PATH;
    if (QueryFullProcessImageName(process, 0, processPath, &size)) {
      ShellExecute(nullptr, L"open", processPath, L"", L"", SW_SHOW);
    }
    CloseHandle(process);
  }
}


void TaskButton::ShowContextMenu() {
  if(!mIdentity.alive())return;
  POINT point={};GetCursorPos(&point);mMenu.show(mWindow,point);
}


void TaskButton::ToggleAlwaysOnTop() {
  if (CHECKFLAG(GetWindowLongPtr(mWindow, GWL_EXSTYLE), WS_EX_TOPMOST)) {
    SetWindowPos(mWindow, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  } else {
    SetWindowPos(mWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
  }
}


void TaskButton::UpdateState() {
  if (mTaskData.minimized) {
    ActivateState(State::Minimized);
  } else {
    ClearState(State::Minimized);
  }
}
