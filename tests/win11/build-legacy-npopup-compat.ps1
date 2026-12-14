#Requires -Version 7.0
param([Parameter(Mandatory=$true)][string]$SourceDirectory,[Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath $SourceDirectory).Path
$revision=& git -c "safe.directory=$repo" -C $repo rev-parse HEAD
if($LASTEXITCODE -ne 0 -or $revision -ne 'd6f46d74691efd15372f97b9d8cf1279c8f5fbbf'){throw 'Unexpected nModules revision'}
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$output=(Resolve-Path $OutputPath).Path
$source=Join-Path $output 'source'
New-Item -ItemType Directory -Force $source | Out-Null
$archive=Join-Path $output 'source.tar'
& git -c "safe.directory=$repo" -C $repo archive --format=tar "--output=$archive" HEAD
if($LASTEXITCODE -ne 0){throw 'Source export failed'}
& tar -xf $archive -C $source
if($LASTEXITCODE -ne 0){throw 'Source extraction failed'}
$header=Join-Path $source 'nShared/Window.hpp'
[IO.File]::WriteAllText($header,([IO.File]::ReadAllText($header).Replace('#include <map>',"#include <map>`r`n#include <string>")))
$brush=Join-Path $source 'nShared/Brush.cpp'
$text=[IO.File]::ReadAllText($brush)
$begin=$text.IndexOf('void Brush::ComputeEdgeData(')
$end=$text.IndexOf('void Brush::ScaleImage(', $begin)
if($begin -lt 0 -or $end -lt 0){throw 'Unexpected brush source'}
$replacement=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'popup-image-edges.cpp.inc'))
[IO.File]::WriteAllText($brush,$text.Substring(0,$begin)+$replacement+"`r`n"+$text.Substring($end))
# Keep behavioral fixes reproducible against the pinned legacy source.
function Replace-PopupSource([string]$Relative,[string]$Before,[string]$After){
    $path=Join-Path $source $Relative;$text=[IO.File]::ReadAllText($path)
    if(-not $text.Contains($Before)){throw "Unexpected popup source: $Relative"}
    [IO.File]::WriteAllText($path,$text.Replace($Before,$After))
}
foreach($file in @('popup-brand.hpp','popup-anchor.hpp','popup-dismiss-input.hpp','popup-fluent-icons.hpp','fluent-menu-paths.hpp','fluent-menu-drawing.hpp')){Copy-Item (Join-Path $PSScriptRoot $file) (Join-Path $source ('nPopup/'+$file))}
# Lazy submenu construction must not activate a hidden window before OpenChild
# has established the owner chain. Explicit Show performs activation later.
Replace-PopupSource 'nShared/Window.cpp' 'SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);' 'SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);'
Replace-PopupSource 'nShared/Window.hpp' '    PAINTER AddPostPainter(IPainter *painter);' "    PAINTER AddPostPainter(IPainter *painter);`r`n    void RemovePostPainter(IPainter *painter) { postPainters.remove(painter); }"
# Fluent vector command icons share the existing icon slot. Native app and custom
# theme icons override them. Nothing is attached to info/separator rows.
Replace-PopupSource 'nPopup/PopupItem.hpp' '#include <Shlobj.h>' "#include <Shlobj.h>`r`n#include `"popup-fluent-icons.hpp`""
Replace-PopupSource 'nPopup/PopupItem.hpp' '    bool ParseDotIcon(LPCTSTR dotIcon);' @'
    PopupFluentIcon fluentIcon;
    bool fluentAttached=false;
    void ClearFluentIcon(){if(fluentAttached){mWindow->RemovePostPainter(&fluentIcon);fluentAttached=false;}}
    void SetFluentIcon(LPCWSTR name){
        ClearFluentIcon();
        if(name&&fluentIcon.Select(name,mSettings)){mWindow->AddPostPainter(&fluentIcon);fluentAttached=true;}
    }
    void SetFluentAction(LPCWSTR title,LPCWSTR command){
        if(mSettings->GetBool(L"FluentIcons",false))SetFluentIcon(PopupFluentAction(title,command));
    }
    bool ParseDotIcon(LPCTSTR dotIcon);
'@
Replace-PopupSource 'nPopup/PopupItem.cpp' '    SAFEDELETE(this->iconSettings);' "    ClearFluentIcon();`r`n    SAFEDELETE(this->iconSettings);"
Replace-PopupSource 'nPopup/PopupItem.cpp' '    // TODO::May cause problems with paths which include a comma.' @'
    if(!*dotIcon)return false;
    if(!_wcsnicmp(dotIcon,L"fluent:",7)){
        SetFluentIcon(dotIcon+7);return fluentAttached;
    }
    ClearFluentIcon();
    // TODO::May cause problems with paths which include a comma.
'@
Replace-PopupSource 'nPopup/PopupItem.cpp' 'void PopupItem::AddIcon(HICON icon) {' @'
void PopupItem::AddIcon(HICON icon) {
    if(!icon)return;
    ClearFluentIcon();
'@
Replace-PopupSource 'nPopup/CommandItem.cpp' '    mWindow->SetText(title);' "    mWindow->SetText(title);`r`n    if(!((Popup*)mParent)->noIcons)SetFluentAction(title,command);"
Replace-PopupSource 'nPopup/FolderItem.cpp' '    mWindow->SetText(title);' "    mWindow->SetText(title);`r`n    if(!((Popup*)mParent)->noIcons)SetFluentAction(title,L`"Folder`");"
Replace-PopupSource 'nPopup/Popup.hpp' '#pragma once' "#pragma once`r`n#include `"popup-brand.hpp`"`r`n#include `"popup-anchor.hpp`""
Replace-PopupSource 'nPopup/Popup.hpp' '    void Show(int x, int y);' @'
    void Show(int x, int y);
    void ShowAnchored(RECT button, HWND invoker);
'@
Replace-PopupSource 'nPopup/Popup.hpp' '    int itemSpacing;' @'
    static Popup* watchedRoot;
    static HHOOK outsideHook;
    static UINT_PTR opening;
    HWND applicationsButton=nullptr;
    void WatchOutsideClicks();
    void StopWatching();
    static LRESULT CALLBACK OutsideClick(int code, WPARAM message, LPARAM data);
    int itemSpacing;
'@
Replace-PopupSource 'nPopup/Popup.hpp' '    int itemSpacing;' "    PopupBrand brand;`r`n    int brandWidth=0;`r`n    bool buttonAnchored=false;RECT buttonAnchor={};`r`n    int itemSpacing;"
Replace-PopupSource 'nPopup/Popup.cpp' '    mWindow->SetText(title);' @'
    mWindow->SetText(title);
    brandWidth=brand.Load(mSettings,bang&&*bang);
    if(brandWidth){mWindow->AddPostPainter(&brand);SetPropW(mWindow->GetWindowHandle(),L"LiteStep.PopupBrandWidth",reinterpret_cast<HANDLE>(INT_PTR(brandWidth)));}
'@
Replace-PopupSource 'nPopup/Popup.cpp' "Popup::~Popup()`r`n{" "Popup::~Popup()`r`n{`r`n    mWindow->RemovePostPainter(&brand);"
Replace-PopupSource 'nPopup/Popup.cpp' 'item->Position(this->padding.left,' 'item->Position(this->padding.left + brandWidth,'
Replace-PopupSource 'nPopup/Popup.cpp' 'item->Position(this->padding.left + (columnWidth' 'item->Position(this->padding.left + brandWidth + (columnWidth'
Replace-PopupSource 'nPopup/Popup.cpp' 'width = itemWidth + this->padding.left + this->padding.right;' 'width = itemWidth + this->padding.left + this->padding.right + brandWidth;'
Replace-PopupSource 'nPopup/Popup.cpp' 'int columnWidth = width;' 'int columnWidth = width - brandWidth;'
Replace-PopupSource 'nPopup/Popup.cpp' 'width = columnWidth * columns + this->itemSpacing*(columns - 1);' 'width = columnWidth * columns + this->itemSpacing*(columns - 1) + brandWidth;'
Replace-PopupSource 'nPopup/Popup.cpp' '    mWindow->Move((float)x, (float)y);' "    if(buttonAnchored&&!owner){auto point=popupButtonPosition(buttonAnchor,limits,int(mWindow->GetSize().width+.5f),int(mWindow->GetSize().height+.5f));x=point.x;y=point.y;}`r`n    mWindow->Move((float)x, (float)y);"
Replace-PopupSource 'nPopup/nPopup.cpp' '    TCHAR x[16], y[16];' @'
    TCHAR mode[16],left[16],top[16],right[16],bottom[16];LPTSTR anchor[]={mode,left,top,right,bottom};
    if(LiteStep::LCTokenize(args,anchor,5,nullptr)==5&&!_wcsicmp(mode,L"anchor")){
      RECT rect={_wtoi(left),_wtoi(top),_wtoi(right),_wtoi(bottom)};if(rect.right>rect.left&&rect.bottom>rect.top){popup->ShowAnchored(rect,invoker);return;}
    }
    TCHAR x[16], y[16];
'@
Replace-PopupSource 'nPopup/nPopup.cpp' 'HandlePopupBang(HWND /* owner */,' 'HandlePopupBang(HWND invoker,'
Replace-PopupSource 'nPopup/Popup.cpp' '    SetActiveWindow(mWindow->GetWindowHandle());' "    SetActiveWindow(mWindow->GetWindowHandle());`r`n    if(!owner && bang && !_wcsicmp(bang,L`"!OriginalPopup`") && mWindow->IsVisible())WatchOutsideClicks();"
Replace-PopupSource 'nPopup/Popup.cpp' '    mWindow->Hide();' "    StopWatching();`r`n    mWindow->Hide();"
Replace-PopupSource 'nPopup/Popup.cpp' '    mWindow->RemovePostPainter(&brand);' "    StopWatching();`r`n    mWindow->RemovePostPainter(&brand);"
Replace-PopupSource 'nPopup/Popup.cpp' '    switch (msg)' @'
    if(msg==ApplicationsDismissMessage()){
        if(watchedRoot==this && wParam==opening)Close();
        return 0;
    }
    switch (msg)
'@
Replace-PopupSource 'nPopup/Popup.cpp' '#include "Popup.hpp"' "#include `"Popup.hpp`"`r`n#include `"popup-dismiss-input.hpp`""
Replace-PopupSource 'nPopup/Popup.cpp' '    this->owner = owner;' @'
    this->owner = owner;
    if(owner && watchedRoot){
        Popup* root=owner;
        while(root->owner)root=root->owner;
        if(root==watchedRoot)SetPropW(mWindow->GetWindowHandle(),L"LiteStep.Applications.Root",root->mWindow->GetWindowHandle());
    }
'@
Replace-PopupSource 'nPopup/Popup.cpp' '    if (mWindow->GetWindowHandle() == newActive || this->mouseOver)' @'
    Popup* root=this;
    while(root->owner)root=root->owner;
    if(root==watchedRoot){
        if(newActive)return newActive==root->applicationsButton || applicationsOwnsWindow(root->mWindow->GetWindowHandle(),newActive);
        GUITHREADINFO gui={sizeof(gui)};
        return GetGUIThreadInfo(GetCurrentThreadId(),&gui) && (gui.flags&GUI_INMENUMODE);
    }
    if (mWindow->GetWindowHandle() == newActive || this->mouseOver)
'@
Add-Content -LiteralPath (Join-Path $source 'nPopup/Popup.cpp') -Value ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'popup-dismiss.cpp.inc')))
Replace-PopupSource 'nPopup/PopupItem.hpp' '    bool CompareTo(PopupItem* b);' "    bool CompareTo(PopupItem* b);`r`n    bool IsFolder() const { return mItemType == Type::Folder; }`r`n    bool IsSelectable() const { return mItemType == Type::Command || IsFolder(); }"
Replace-PopupSource 'nPopup/Popup.hpp' '    void AddItem(PopupItem* item);' "    void SetKeyboardItem(PopupItem* item);`r`n    bool HandleKey(WPARAM key);`r`n    void AddItem(PopupItem* item);"
Replace-PopupSource 'nPopup/Popup.hpp' '    PopupItem* childItem;' "    PopupItem* childItem;`r`n    PopupItem* keyboardItem = nullptr;"
Replace-PopupSource 'nPopup/Popup.hpp' '    bool HandleKey(WPARAM key);' "    bool HandleKey(WPARAM key);`r`n    bool HandleText(wchar_t key);`r`n    std::wstring keyboardQuery;ULONGLONG keyboardQueryTime=0;"
Replace-PopupSource 'nPopup/Popup.hpp' '    bool noIcons;' "    bool noIcons;`r`n    bool constructingChild = false;"
Replace-PopupSource 'nPopup/Popup.cpp' 'LOWORD(wParam) == WA_INACTIVE && mWindow->IsVisible()' 'LOWORD(wParam) == WA_INACTIVE && mWindow->IsVisible() && !constructingChild'
Replace-PopupSource 'nPopup/FolderItem.cpp' '        mPopup = mPopupCreator(mCreationData);' @'
        // Window creation can synchronously change activation before OpenChild
        // attaches the new popup. Keep the parent chain alive during that scope.
        struct Construction { Popup* parent; explicit Construction(Popup* p):parent(p){parent->constructingChild=true;} ~Construction(){parent->constructingChild=false;} } construction(static_cast<Popup*>(mParent));
        mPopup = mPopupCreator(mCreationData);
'@
Replace-PopupSource 'nPopup/Popup.cpp' '    mWindow->Hide();' "    SetKeyboardItem(nullptr);`r`n    mWindow->Hide();"
Replace-PopupSource 'nPopup/Popup.cpp' '    PreShow();' "    SetKeyboardItem(nullptr);`r`n    PreShow();"
Replace-PopupSource 'nPopup/Popup.cpp' '    if (!this->sized) {' '    { // Recompute for changing folder contents and monitor bounds.'
Replace-PopupSource 'nPopup/Popup.cpp' '    mWindow->Move((float)x, (float)y);' "    x = std::max<int>(limits.left, std::min<int>(x, limits.right-int(mWindow->GetSize().width+0.5f)));`r`n    mWindow->Move((float)x, (float)y);"
Replace-PopupSource 'nPopup/Popup.cpp' '    case Window::WM_HIDDEN:' "    case WM_KEYDOWN:`r`n        if(HandleKey(wParam))return 0;`r`n        break;`r`n    case Window::WM_HIDDEN:"
Replace-PopupSource 'nPopup/Popup.cpp' '    case WM_KEYDOWN:' "    case WM_CHAR:if(HandleText(wchar_t(wParam)))return 0;return DefWindowProc(window,msg,wParam,lParam);`r`n    case WM_KEYDOWN:"
Replace-PopupSource 'nPopup/Popup.cpp' '            PostClose();' '            if(!mWindow->IsVisible())PostClose(); // Ignore a queued hide from an earlier opening.'
$popupPath=Join-Path $source 'nPopup/Popup.cpp'
$popupText=[IO.File]::ReadAllText($popupPath)
$closeBegin=$popupText.IndexOf('void Popup::CloseChild(bool closing)')
$closeEnd=$popupText.IndexOf('void Popup::OpenChild(', $closeBegin)
if($closeBegin -lt 0 -or $closeEnd -lt 0){throw 'Unexpected popup CloseChild source'}
$closeReplacement=@'
void Popup::CloseChild(bool closing)
{
    if (!openChild) return;
    // Focus changes and Hide synchronously dispatch activation messages. Detach
    // first so a closing child cannot recursively dismiss its parent.
    Popup* child=openChild;
    child->owner=nullptr;
    openChild=nullptr;
    ((nPopup::FolderItem*)childItem)->ClosingPopup();
    childItem=nullptr;
    if(!closing){SetActiveWindow(mWindow->GetWindowHandle());SetFocus(mWindow->GetWindowHandle());}
    child->Close();
}


'@
[IO.File]::WriteAllText($popupPath,$popupText.Substring(0,$closeBegin)+$closeReplacement+$popupText.Substring($closeEnd))
foreach($file in @('CommandItem.cpp','FolderItem.cpp')){
    Replace-PopupSource ('nPopup/'+$file) '    case WM_MOUSEMOVE:' "    case WM_MOUSEMOVE:`r`n        ((Popup*)mParent)->SetKeyboardItem(this);"
}
# A non-navigation key must still get normal default processing.
Replace-PopupSource 'nPopup/Popup.cpp' "        if(HandleKey(wParam))return 0;`r`n        break;" '        if(HandleKey(wParam))return 0; return DefWindowProc(window,msg,wParam,lParam);'
Add-Content -LiteralPath (Join-Path $source 'nPopup/Popup.cpp') -Value ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'popup-keyboard.cpp.inc')))
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'programs-cache.hpp') -Destination (Join-Path $source 'nPopup/programs-cache.hpp')
foreach($file in @('programs-library.hpp','programs-actions.hpp','popup-program-item.hpp','windows-recent-apps.hpp')){Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination (Join-Path $source ('nPopup/'+$file))}
Replace-PopupSource 'nPopup/PopupItem.hpp' '    bool IsFolder() const' "    void SetCachedIcon(HICON icon) { AddIcon(icon); }`r`n    bool IsFolder() const"
foreach($pair in @(@('static float time;','static float contentLoadTime;'),@('time = 0.0f;','contentLoadTime = 0.0f;'),@('time += watch.Clock();','contentLoadTime += watch.Clock();'),@('watch.Clock(), time);','watch.Clock(), contentLoadTime);'))){Replace-PopupSource 'nPopup/ContentPopup.cpp' $pair[0] $pair[1]}
Replace-PopupSource 'nPopup/ContentPopup.hpp' '#include <ShlObj.h>' "#include <ShlObj.h>`r`n#include `"programs-cache.hpp`""
Replace-PopupSource 'nPopup/ContentPopup.hpp' '    void AddPath(LPCTSTR path);' "    void AddPath(LPCTSTR path);`r`n    void UseProgramsCache(std::shared_ptr<ProgramsMenu::Cache> cache);"
Replace-PopupSource 'nPopup/ContentPopup.hpp' '    void LoadContent();' "    void LoadContent();`r`n    void ShowCachedPrograms();`r`n    std::shared_ptr<ProgramsMenu::Cache> mProgramsCache;`r`n    unsigned long long mProgramsVersion = 0;"
Replace-PopupSource 'nPopup/ContentPopup.cpp' '#include "CommandItem.hpp"' "#include `"CommandItem.hpp`"`r`n#include `"InfoItem.hpp`""
Replace-PopupSource 'nPopup/ContentPopup.cpp' '#include "InfoItem.hpp"' "#include `"InfoItem.hpp`"`r`n#include `"popup-program-item.hpp`""
Replace-PopupSource 'nPopup/ContentPopup.hpp' '    void ShowCachedPrograms();' "    void ShowCachedPrograms();`r`n    bool HandleProgramsInput(UINT message,WPARAM key);`r`n    std::wstring mProgramsQuery;size_t mProgramsPage=0;UINT_PTR mProgramsTimer=0; void StopProgramsTimer(){if(mProgramsTimer){mWindow->ClearCallbackTimer(mProgramsTimer);mProgramsTimer=0;}}`r`n    unsigned long long mProgramsPreferenceVersion=0;"
Replace-PopupSource 'nPopup/ContentPopup.hpp' '        RECENT_DOCUMENTS,' "        RECENT_PROGRAMS,`r`n        RECENT_DOCUMENTS,"
$recentToken='else if (_wcsicmp(token, L"!PopupRecentDocuments") == 0)'
# Nested content entries do not register a bang. Keep the root banner out of them.
Replace-PopupSource 'nPopup/nPopup.cpp' 'new ContentPopup(source, title, command,' 'new ContentPopup(source, title, nullptr,'
Replace-PopupSource 'nPopup/nPopup.cpp' $recentToken @"
else if (_wcsicmp(token, L"!PopupRecentPrograms") == 0)
            {
                source = ContentPopup::ContentSource::RECENT_PROGRAMS;
                type = PopupLineType::Content;
            }
            $recentToken
"@
Replace-PopupSource 'nPopup/ContentPopup.cpp' '    this->source = source;' "    this->source = source;`r`n    if(source==RECENT_PROGRAMS){WindowsRecent::start();this->dynamic=false;}`r`n    if(source==PROGRAMS||source==START_MENU)UseProgramsCache(ProgramsMenu::acquire());"
Replace-PopupSource 'nPopup/ContentPopup.hpp' '    void ShowCachedPrograms();' "    void ShowRecentApps();`r`n    void ShowCachedPrograms();"
Replace-PopupSource 'nPopup/ContentPopup.hpp' '#include "programs-cache.hpp"' '#include "programs-library.hpp"'
Replace-PopupSource 'nPopup/ContentPopup.hpp' '    void ShowRecentApps();' @'
    ProgramsMenu::BrowseGroup mBrowseGroup=ProgramsMenu::BrowseGroup::Index;
    void AddProgramGroup(ProgramsMenu::BrowseGroup group);
    void AddProgramPage(const std::vector<ProgramsMenu::Entry>& entries,const std::wstring& heading,const std::set<std::wstring,ProgramsMenu::Less>& unavailable);
    void ShowRecentApps();
'@
Replace-PopupSource 'nPopup/ContentPopup.cpp' "ContentPopup::~ContentPopup()`r`n{" "ContentPopup::~ContentPopup()`r`n{`r`n    StopProgramsTimer();"
Replace-PopupSource 'nPopup/ContentPopup.cpp' "void ContentPopup::PreShow()`r`n{" "void ContentPopup::PreShow()`r`n{`r`n    if(source==RECENT_PROGRAMS){ShowRecentApps();return;}`r`n    if(mProgramsCache){if(!mWindow->IsVisible()&&!mProgramsQuery.empty()){mProgramsQuery.clear();mProgramsPage=0;loaded=false;}ShowCachedPrograms();return;}"
Replace-PopupSource 'nPopup/ContentPopup.cpp' "void ContentPopup::PostClose()`r`n{" "void ContentPopup::PostClose()`r`n{`r`n    if(mProgramsCache){StopProgramsTimer();if(!mProgramsQuery.empty()){mProgramsQuery.clear();mProgramsPage=0;loaded=false;}return;}"
Replace-PopupSource 'nPopup/ContentPopup.cpp' '    if (this->loaded)' '    if (this->loaded && !mProgramsCache)'
Replace-PopupSource 'nPopup/ContentPopup.cpp' '    if (message >= Window::WM_FIRSTREGISTERED)' @'
    if(HandleProgramsInput(message,wParam))return 0;
    if(source==RECENT_PROGRAMS&&message==ProgramsMenu::refreshMessage()){
        ShowRecentApps();RefreshVisibleLayout();HandleKey(VK_HOME);return 0;
    }
    if(mProgramsCache&&message==ProgramsMenu::refreshMessage()){
        loaded=false;ShowCachedPrograms();RefreshVisibleLayout();HandleKey(VK_HOME);return 0;
    }
    if(mProgramsCache&&message==WM_TIMER&&mProgramsTimer&&wParam==mProgramsTimer){
        if(!mWindow->IsVisible())StopProgramsTimer();
        else if(mProgramsCache->peek()){ShowCachedPrograms();RefreshVisibleLayout();}
        return 0;
    }
    if (message >= Window::WM_FIRSTREGISTERED)
'@
Replace-PopupSource 'nPopup/Popup.hpp' '    void Size(LPRECT limits);' "    void Size(LPRECT limits);`r`n    void RefreshVisibleLayout();"
Replace-PopupSource 'nPopup/nPopup.cpp' '#include "ContentPopup.hpp"' "#include `"ContentPopup.hpp`"`r`n#include `"windows-recent-apps.hpp`""
Replace-PopupSource 'nPopup/nPopup.cpp' '    gLSModule.DeInitalize();' "    gRootPopups.clear();`r`n    WindowsRecent::stop();`r`n    ProgramsMenu::shutdown();`r`n    gLSModule.DeInitalize();"
Add-Content -LiteralPath (Join-Path $source 'nPopup/ContentPopup.cpp') -Value ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'popup-programs.cpp.inc')))
Add-Content -LiteralPath (Join-Path $source 'nPopup/Popup.cpp') -Value ([IO.File]::ReadAllText((Join-Path $PSScriptRoot 'popup-refresh.cpp.inc')))
& (Join-Path $PSScriptRoot 'patch-module-state-properties.ps1') -SourceDirectory $source -Module nPopup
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
foreach ($arg in @((Join-Path $source 'nPopup/nPopup.vcxproj'),'/m:1','/nr:false','/v:minimal','/p:Configuration=Release','/p:Platform=x64','/p:PlatformArchitecture=64','/p:PlatformToolset=v143','/p:WindowsTargetPlatformVersion=10.0',('/p:SolutionDir='+$source+'/'),('/p:OutDir='+$output+'/'),'/p:WholeProgramOptimization=false')) { $start.ArgumentList.Add($arg) }
$build=[Diagnostics.Process]::Start($start)
$stdout=$build.StandardOutput.ReadToEndAsync();$stderr=$build.StandardError.ReadToEndAsync();$build.WaitForExit()
[IO.File]::WriteAllText((Join-Path $output 'build.log'),$stdout.Result+$stderr.Result)
if ($build.ExitCode) { Get-Content (Join-Path $output 'build.log') -Tail 30; throw 'Legacy nPopup compatibility build failed.' }
Copy-Item -LiteralPath (Join-Path $output 'nPopup.dll') -Destination (Join-Path $output 'nPopup-compat.dll') -Force
[pscustomobject]@{SourceRevision=$revision;Module='legacy nPopup';Platform='x64';Toolset='v143';SHA256=(Get-FileHash (Join-Path $output 'nPopup-compat.dll')).Hash;BuildAdjustment='Direct string include; corrected nine-slice transforms; keyboard navigation, monitor placement, background Programs catalog and icon cache; cached search, persistent pins/recents and context actions; lazy submenu activation and callback timer fixes';BrushSHA256=(Get-FileHash $brush).Hash;PopupSHA256=(Get-FileHash (Join-Path $source 'nPopup/Popup.cpp')).Hash} | ConvertTo-Json | Set-Content (Join-Path $output 'nPopup-compat-build.json')
