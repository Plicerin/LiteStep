#Requires -Version 7.0
param([Parameter(Mandatory=$true)][string]$SourceDirectory,[Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath $SourceDirectory).Path
$source=$repo
$revision=& git -c "safe.directory=$source" -C $source rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $revision -ne 'd6f46d74691efd15372f97b9d8cf1279c8f5fbbf') { throw 'Expected the pinned alur/nModules source revision d6f46d74691efd15372f97b9d8cf1279c8f5fbbf.' }
New-Item -ItemType Directory -Force -Path $OutputPath | Out-Null
$output=(Resolve-Path -LiteralPath $OutputPath).Path
# Export clean pinned sources so compatibility patches never alter another build.
$source=Join-Path $output 'source'
New-Item -ItemType Directory -Force $source | Out-Null
$archive=Join-Path $output 'source.tar'
& git -c "safe.directory=$repo" -C $repo archive --format=tar "--output=$archive" HEAD
if($LASTEXITCODE -ne 0){throw 'Source export failed'}
& tar -xf $archive -C $source
if($LASTEXITCODE -ne 0){throw 'Source extraction failed'}
# Preserve the title and frame when additional notification rows grow the tray.
$brush=Join-Path $source 'nShared/Brush.cpp'
$text=[IO.File]::ReadAllText($brush)
$begin=$text.IndexOf('void Brush::ComputeEdgeData(');$end=$text.IndexOf('void Brush::ScaleImage(', $begin)
if($begin -lt 0 -or $end -lt 0){throw 'Unexpected brush source'}
$replacement=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'popup-image-edges.cpp.inc'))
[IO.File]::WriteAllText($brush,$text.Substring(0,$begin)+$replacement+"`r`n"+$text.Substring($end))
# Opt-in native skin caption, painted by nTray's existing Direct2D renderer.
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tray-image-title.hpp') -Destination (Join-Path $source 'nShared/tray-image-title.hpp')
$stateHeader=Join-Path $source 'nShared/State.hpp'
$text=[IO.File]::ReadAllText($stateHeader)
if(-not $text.Contains('    StateTextRender *mTextRender;')){throw 'Unexpected State declaration'}
$text=$text.Replace('#pragma once',"#pragma once`r`n#include `"tray-image-title.hpp`"")
$text=$text.Replace('    StateTextRender *mTextRender;',"    StateTextRender *mTextRender;`r`n    TrayImageTitle mImageTitle;")
[IO.File]::WriteAllText($stateHeader,$text)
$stateSource=Join-Path $source 'nShared/State.cpp'
$text=[IO.File]::ReadAllText($stateSource)
$needle='  CreateTextFormat(this->textFormat);'
if(-not $text.Contains($needle)){throw 'Unexpected State loading'}
$text=$text.Replace($needle,"  mImageTitle.Load(this->settings);`r`n"+$needle)
$needle='  if (mBrushes[BrushType::Outline].brush && mStateSettings.outlineWidth != 0) {'
if(-not $text.Contains($needle)){throw 'Unexpected State painting'}
$text=$text.Replace($needle,@'
  if (mBrushes[BrushType::Background].IsImageEdgeBrush()) {
    mImageTitle.Paint(renderTarget, mBrushes[BrushType::Background].brush,
      windowData->drawingArea.rect, mStateSettings.brushSettings[BrushType::Background].imageEdges.top);
  }
'@+"`r`n"+$needle)
[IO.File]::WriteAllText($stateSource,$text)
# Overflow must grow from the panel's current dragged position, not its initial RC position.
$tray=Join-Path $source 'nTray/Tray.cpp'
$text=[IO.File]::ReadAllText($tray)
$needle='  case Window::WM_SIZECHANGE:'
if(-not $text.Contains($needle)){throw 'Unexpected tray event handler'}
$text=$text.Replace($needle,@'
  case Window::WM_POSITIONCHANGE:
    if (lParam != 1) mTargetPosition = mWindow->GetPosition();
    return 0;

  case Window::WM_SIZECHANGE:
'@)
[IO.File]::WriteAllText($tray,$text)
# Bounded icon pages are opt-in; old themes retain their overflow policy.
Copy-Item (Join-Path $PSScriptRoot 'tray-paging.hpp') (Join-Path $source 'nTray/tray-paging.hpp')
Copy-Item (Join-Path $PSScriptRoot 'tray-overflow-icon.hpp') (Join-Path $source 'nTray/tray-overflow-icon.hpp')
$trayHeader=Join-Path $source 'nTray/Tray.hpp'
$text=[IO.File]::ReadAllText($trayHeader).Replace('#pragma once',"#pragma once`r`n#include `"tray-paging.hpp`"")
$text=$text.Replace('  void Relayout();',@'
  void Relayout();
  bool RelayoutPaged();
  int mMaxRows = 0, mPage = 0;
  TrayIcon* mMoreIcon = nullptr;
  IconData mMoreData;
  UINT mMoreCallback = 0;
'@)
[IO.File]::WriteAllText($trayHeader,$text)
$text=[IO.File]::ReadAllText($tray)
$text=$text.Replace('  mIconLayout.Load(mSettings);',"  mIconLayout.Load(mSettings);`r`n  mMaxRows = std::max(0, std::min(20, mSettings->GetInt(L`"MaxRows`", 0)));")
$text=$text.Replace('  D2D1_SIZE_F const &size = mWindow->GetSize();',"  if (RelayoutPaged()) return;`r`n  D2D1_SIZE_F const &size = mWindow->GetSize();")
$text=$text.Replace('Tray::~Tray() {',@'
Tray::~Tray() {
  delete mMoreIcon;
  if (mMoreData.icon) DestroyIcon(mMoreData.icon);
  if (mMoreCallback) mWindow->ReleaseUserMessage(mMoreCallback);
'@)
$text=$text.Replace('  mEventHandler->HandleMessage(wnd, message, wParam, lParam);',@'
  if (mMoreCallback && message == mMoreCallback) {
    UINT event = LOWORD(lParam);
    if (event == NIN_SELECT || event == WM_CONTEXTMENU) {
      TrayPage page((int)mIcons.size(), mIconLayout.ItemsPerRow(mIconSize, (int)mTargetSize.width), mMaxRows, mPage);
      mPage = (page.page + (event == NIN_SELECT ? 1 : page.pages - 1)) % page.pages;
      HideTip(); Relayout();
    }
    return 0;
  }
  mEventHandler->HandleMessage(wnd, message, wParam, lParam);
'@)
$text+="`r`n"+[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'tray-paging.cpp.inc'))
[IO.File]::WriteAllText($tray,$text)
$iconHeader=Join-Path $source 'nTray/TrayIcon.hpp'
$text=[IO.File]::ReadAllText($iconHeader).Replace('  void Show();',"  void Show();`r`n  void SetPageVisible(bool visible);`r`n  bool mPageVisible = true;")
[IO.File]::WriteAllText($iconHeader,$text)
$iconSource=Join-Path $source 'nTray/TrayIcon.cpp'
$text=[IO.File]::ReadAllText($iconSource).Replace('  mWindow->Show();','  if (mPageVisible) mWindow->Show();')
$text=$text.Replace('  mWindow->GetScreenRect(rect);',"  if (!mPageVisible) { SetRectEmpty(rect); return; }`r`n  mWindow->GetScreenRect(rect);")
$text+=@'

void TrayIcon::SetPageVisible(bool visible) {
  if (!visible && mShowingTip) { ((Tray*)mParent)->HideTip(); mShowingTip = false; }
  mPageVisible = visible;
  if (visible) mWindow->Show(); else mWindow->Hide();
}
'@
[IO.File]::WriteAllText($iconSource,$text)
# Shared hover/pressed feedback also applies to the overflow control. Preserve
# the actual notification objects and callback identities during appearance refresh.
$text=[IO.File]::ReadAllText($iconHeader).Replace('    Base = 0,','    Base = 0, Hover, Pressed,')
$text=$text.Replace('  int mIconSize;',"  int mIconSize;`r`n  StateRender<States>* mSharedStates;")
[IO.File]::WriteAllText($iconHeader,$text)
$text=[IO.File]::ReadAllText($iconSource).Replace('  mWindow->Initialize(wndSettings, stateRender);',"  mSharedStates = stateRender;`r`n  mWindow->Initialize(wndSettings, stateRender);")
$text=$text.Replace('  if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {',@'
  if (message == WM_MOUSEMOVE) mSharedStates->ActivateState(States::Hover, mWindow);
  if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN) mSharedStates->ActivateState(States::Pressed, mWindow);
  if (message == WM_LBUTTONUP || message == WM_RBUTTONUP || message == WM_MOUSELEAVE) mSharedStates->ClearState(States::Pressed, mWindow);
  if (message == WM_MOUSELEAVE) mSharedStates->ClearState(States::Hover, mWindow);
  if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
'@)
$text=$text.Replace('  mPageVisible = visible;',"  if (!visible) { mSharedStates->ClearState(States::Hover, mWindow); mSharedStates->ClearState(States::Pressed, mWindow); }`r`n  mPageVisible = visible;")
[IO.File]::WriteAllText($iconSource,$text)
$text=[IO.File]::ReadAllText($tray).Replace('  initData[TrayIcon::States::Base].defaults.brushSettings',@'
  initData[TrayIcon::States::Hover].prefix = L"Hover";
  initData[TrayIcon::States::Pressed].prefix = L"Pressed";
  initData[TrayIcon::States::Base].defaults.brushSettings
'@)
[IO.File]::WriteAllText($tray,$text)
# Tag the real surface; its tooltip and balloon intentionally share its class.
$text=[IO.File]::ReadAllText($tray)
$needle='  mWindow->Initialize(windowSettings, &mStateRender);'
if(-not $text.Contains($needle)){throw 'Unexpected tray surface initialization'}
$text=$text.Replace($needle,$needle+"`r`n  SetPropW(mWindow->GetWindowHandle(), L`"LiteStep.TraySurface`", reinterpret_cast<HANDLE>(1));")
$text=$text.Replace('Tray::~Tray() {',"Tray::~Tray() {`r`n  RemovePropW(mWindow->GetWindowHandle(), L`"LiteStep.TraySurface`" );")
[IO.File]::WriteAllText($tray,$text)
$entry=Join-Path $source 'nTray/nTray.cpp'
$text=[IO.File]::ReadAllText($entry).Replace("  case LM_REFRESH:`r`n    return 0;","  case LM_REFRESH:`r`n    TrayManager::DetachInstances();`r`n    gTrays.clear();`r`n    LoadSettings();`r`n    TrayManager::AttachInstances();`r`n    return 0;")
if($text -notmatch 'TrayManager::AttachInstances'){throw 'Tray refresh patch failed'}
[IO.File]::WriteAllText($entry,$text)
$managerHeader=Join-Path $source 'nTray/TrayManager.h'
$text=[IO.File]::ReadAllText($managerHeader).Replace('  void Stop();',"  void DetachInstances();`r`n  void AttachInstances();`r`n  void Stop();")
[IO.File]::WriteAllText($managerHeader,$text)
$managerSource=Join-Path $source 'nTray/TrayManager.cpp'
[IO.File]::AppendAllText($managerSource,@'

void TrayManager::DetachInstances() {
  for (auto& icon : sCurrentIcons) icon.instances.clear();
}
void TrayManager::AttachInstances() {
  for (auto& icon : sCurrentIcons) for (auto& tray : gTrays) {
    auto instance = tray.second.AddIcon(icon.data);
    if (instance) {
      icon.instances[&tray.second] = instance;
      LiteStep::LSNOTIFYICONDATA change = {}; change.uFlags = NIF_ICON;
      instance->HandleModify(&change);
    }
  }
}
'@)
# Virtual child windows must not receive mouse input while hidden on another page.
$windowSource=Join-Path $source 'nShared/Window.cpp'
$text=[IO.File]::ReadAllText($windowSource)
$needle='if (!child->mWindowSettings.clickThrough)'
if(-not $text.Contains($needle)){throw 'Unexpected virtual child hit-testing source'}
[IO.File]::WriteAllText($windowSource,$text.Replace($needle,'if (child->IsVisible() && !child->mWindowSettings.clickThrough)'))
# The pinned pre-Rewrite source already sends NIN_SELECT/WM_CONTEXTMENU for
# NOTIFYICON_VERSION (3). The distributed 0.7 DLL omits these callbacks.
# Modern MSVC also needs the direct string include (old STL supplied it transitively).
$header=Join-Path $source 'nShared/Window.hpp'
$text=[IO.File]::ReadAllText($header)
if ($text -notmatch '#include <string>') {
    if ($text -notmatch '#include <map>') { throw 'Unexpected nShared Window.hpp.' }
    [IO.File]::WriteAllText($header,$text.Replace('#include <map>',"#include <map>`r`n#include <string>"))
}
$traySource=[IO.File]::ReadAllText((Join-Path $source 'nTray/TrayIcon.cpp'))
if ($traySource -notmatch 'mIconData.version >= NOTIFYICON_VERSION\)' -or $traySource -notmatch 'SendCallback\(NIN_SELECT') { throw 'Source lacks the expected version-3 notification handling.' }
# A null GUID identifies no icon. Query non-GUID icons by their owner and ID;
# otherwise every such query returns the first null-GUID icon in the tray.
$manager=Join-Path $source 'nTray/TrayManager.cpp'
$managerText=[IO.File]::ReadAllText($manager)
$oldLookup='(?s)  IconIterator ret = FindIcon\(pSTE->guidItem\);\s+if \(ret == sCurrentIcons.end\(\)\) \{\s+ret = FindIcon\(pSTE->hWnd, pSTE->uID\);\s+\}\s+return ret;'
$newLookup=@'
  if (pSTE->guidItem != GUID_NULL) {
    return FindIcon(pSTE->guidItem);
  }
  return FindIcon(pSTE->hWnd, pSTE->uID);
'@
if ($managerText -match $oldLookup) {
    [IO.File]::WriteAllText($manager,[regex]::Replace($managerText,$oldLookup,$newLookup))
} elseif ($managerText -notmatch 'pSTE->guidItem != GUID_NULL') { throw 'Unexpected nTray icon-position lookup.' }
& (Join-Path $PSScriptRoot 'patch-tray-reliability.ps1') -SourceDirectory $source
& (Join-Path $PSScriptRoot 'patch-module-state-properties.ps1') -SourceDirectory $source -Module nTray
$vswhere="${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ build tools are required.' }
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $vs 'MSBuild/Current/Bin/MSBuild.exe'))
$start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
# Canonical Path casing and no reusable nodes avoid duplicate PATH/Path inherited
# by old .NET MSBuild tasks from the host's environment.
$start.Environment.Clear()
foreach ($entry in [Environment]::GetEnvironmentVariables().GetEnumerator()) {
    if ($entry.Key -ine 'Path') { $start.Environment[$entry.Key]=[string]$entry.Value }
}
$start.Environment['Path']=$env:Path
foreach ($arg in @((Join-Path $source 'nTray/nTray.vcxproj'),'/m:1','/nr:false','/v:minimal','/p:Configuration=Release','/p:Platform=x64','/p:PlatformArchitecture=64','/p:PlatformToolset=v143','/p:WindowsTargetPlatformVersion=10.0',('/p:SolutionDir='+$source+'/'),('/p:OutDir='+$output+'/'),'/p:WholeProgramOptimization=false')) { $start.ArgumentList.Add($arg) }
$build=[Diagnostics.Process]::Start($start)
$stdout=$build.StandardOutput.ReadToEndAsync();$stderr=$build.StandardError.ReadToEndAsync();$build.WaitForExit()
[IO.File]::WriteAllText((Join-Path $output 'build.log'),$stdout.Result+$stderr.Result)
if ($build.ExitCode) { Get-Content (Join-Path $output 'build.log') -Tail 30; throw 'Legacy nTray compatibility build failed.' }
Copy-Item -LiteralPath (Join-Path $output 'nTray.dll') -Destination (Join-Path $output 'nTray-compat.dll') -Force
[pscustomobject]@{SourceRevision=$revision;Module='legacy nTray, pre-Rewrite';Toolset='v143';Platform='x64';Configuration='Release';SHA256=(Get-FileHash (Join-Path $output 'nTray-compat.dll') -Algorithm SHA256).Hash;TrayIconSourceSHA256=(Get-FileHash (Join-Path $source 'nTray/TrayIcon.cpp') -Algorithm SHA256).Hash;TrayManagerSourceSHA256=(Get-FileHash $manager -Algorithm SHA256).Hash;BrushSHA256=(Get-FileHash $brush).Hash;TraySourceSHA256=(Get-FileHash $tray).Hash;ImageTitleSHA256=(Get-FileHash (Join-Path $source 'nShared/tray-image-title.hpp')).Hash;ReliabilityPatchSHA256=(Get-FileHash (Join-Path $PSScriptRoot 'patch-tray-reliability.ps1')).Hash;BuildAdjustment='Direct string include; non-GUID identity lookup; frame edge transforms; bounded wheel paging; tooltip lifetime and monitor bounds; callback anchors; GUID rebind and stale owner pruning; refresh page preservation'} | ConvertTo-Json | Set-Content (Join-Path $output 'nTray-compat-build.json')
Write-Output "Built x64 legacy nTray compatibility module: $output/nTray-compat.dll"
