// Opt-in bounded tray pages. All real TrayIcon objects retain their identities
// and notification callbacks; only their visibility and positions change.
#include "tray-overflow-icon.hpp"
bool Tray::RelayoutPaged() {
  if (mMaxRows <= 0 || (mOverflowAction != OverflowAction::SizeDown && mOverflowAction != OverflowAction::SizeUp)) return false;
  int columns = mIconLayout.ItemsPerRow(mIconSize, (int)mTargetSize.width);
  int rows = std::max(1, std::min(mMaxRows, (int(mIcons.size()) + columns - 1) / columns));
  int height = std::max((long)mTargetSize.height, (mIconSize + mIconLayout.mRowSpacing) * rows -
    mIconLayout.mRowSpacing + mIconLayout.mPadding.top + mIconLayout.mPadding.bottom);
  TrayPage page((int)mIcons.size(), columns, mMaxRows, mPage);
  mPage = page.page;
  int index = 0;
  for (auto icon : mIcons) {
    bool visible = index >= page.first && index < page.first + page.count;
    icon->SetPageVisible(visible);
    if (visible) icon->Reposition(mIconLayout.RectFromID(index - page.first, mIconSize, mIconSize, (int)mTargetSize.width, height));
    ++index;
  }
  if (page.overflow && !mMoreIcon) {
    mMoreCallback = mWindow->RegisterUserMessage(this);
    mMoreData.window = mWindow->GetWindowHandle(); mMoreData.processId = GetCurrentProcessId();
    mMoreData.id = 1; mMoreData.version = NOTIFYICON_VERSION_4; mMoreData.callbackMessage = mMoreCallback;
    wchar_t color[32] = {}, edge[32] = {};
    mSettings->GetString(L"MoreColor", color, 32, L"#FFF1F5FA");
    mSettings->GetString(L"MoreOutlineColor", edge, 32, L"#FF243448");
    mMoreData.icon = CreateTrayMoreIcon(mIconSize, wcstoul(color + (color[0] == L'#'), nullptr, 16) | 0xFF000000, wcstoul(edge + (edge[0] == L'#'), nullptr, 16) | 0xFF000000);
    mMoreIcon = new TrayIcon(this, mMoreData, mIconWindowSettings, &mIconStates);
    LiteStep::LSNOTIFYICONDATA change = {}; change.uFlags = NIF_ICON;
    mMoreIcon->HandleModify(&change);
  }
  if (mMoreIcon) {
    swprintf_s(mMoreData.tip, L"More tray icons (page %d of %d). Click: next. Right-click: previous.", page.page + 1, page.pages);
    mMoreIcon->SetPageVisible(page.overflow);
    if (page.overflow) mMoreIcon->Reposition(mIconLayout.RectFromID(page.slots - 1, mIconSize, mIconSize, (int)mTargetSize.width, height));
  }
  auto size = mWindow->GetSize();
  if (size.height != height) mWindow->SetPosition(mTargetPosition.x,
    float(mOverflowAction == OverflowAction::SizeDown ? mTargetPosition.y : mTargetPosition.y - (height - mTargetSize.height)),
    mTargetSize.width, (float)height, 1);
  HWND window = mWindow->GetWindowHandle();
  SetPropW(window, L"LiteStep.TrayPage", reinterpret_cast<HANDLE>(INT_PTR(page.page + 1)));
  SetPropW(window, L"LiteStep.TrayPages", reinterpret_cast<HANDLE>(INT_PTR(page.pages)));
  SetPropW(window, L"LiteStep.TrayVisibleIcons", reinterpret_cast<HANDLE>(INT_PTR(page.count)));
  SetPropW(window, L"LiteStep.TrayIconCount", reinterpret_cast<HANDLE>(INT_PTR(mIcons.size())));
  if (mMoreIcon && page.overflow) {
    RECT r = {}; mMoreIcon->GetScreenRect(&r); POINT p = {r.left, r.top}; ScreenToClient(window, &p);
    SetPropW(window, L"LiteStep.TrayMorePoint", reinterpret_cast<HANDLE>(INT_PTR(MAKELONG(p.x + mIconSize / 2, p.y + mIconSize / 2))));
  } else RemovePropW(window, L"LiteStep.TrayMorePoint");
  return true;
}
