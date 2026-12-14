# Shared menu generation and shell tools. Dot-sourcing does not launch anything.
function ConvertTo-SuiteSessionHotkeys([string]$Text,[string]$Root) {
    # Apply only to tray-session.rc, after Explorer has released its hotkeys.
    $Text=[regex]::Replace($Text,'(?ms)^; SuiteSessionHotkeysBegin\r?\n.*?^; SuiteSessionHotkeysEnd\r?\n?','')
    if((Get-TaskbarRCValue $Text 'DesktopPreviewKeyboard' 'false') -ne 'true'){return $Text}
    $helper=Join-Path $Root 'Open-DesktopTool.ps1'
    if(-not(Test-Path -LiteralPath $helper -PathType Leaf)){return $Text}
    if($Root -match '["\r\n]'){throw 'The suite path cannot be represented in step.rc.'}
    . (Join-Path $PSScriptRoot 'Module-Support.ps1')
    Assert-SuiteCapabilities $Root @('run')
    $bindings=[ordered]@{R='!DesktopRun'}
    if((Get-SuiteHostServices $Root) -contains 'native-shell-v1'){$bindings.E='!DesktopOpenExplorer';$bindings.I='!DesktopWindowsSettings'}
    if((Get-SuiteHostServices $Root) -contains 'native-notifications-v1'){$bindings.N='!DesktopNotifications'}
    $lines=@()
    foreach($letter in $bindings.Keys){
        $custom=$false
        foreach($key in [regex]::Matches($Text,('(?im)^\*HotKey[ \t]+(\S+)[ \t]+'+$letter+'[ \t]+'))){$mods=$key.Groups[1].Value;if($mods -match 'win' -and $mods -notmatch 'ctrl|alt|shift'){$custom=$true}}
        if(-not $custom){$lines+='*HotKey Win+NoRepeat '+$letter+' '+$bindings[$letter]}
    }
    if((Get-SuiteHostServices $Root) -contains 'native-capture-v1'){
        $custom=[regex]::Matches($Text,'(?im)^\*HotKey[ \t]+(\S+)[ \t]+S[ \t]+') | Where-Object {$_.Groups[1].Value -match 'win' -and $_.Groups[1].Value -match 'shift' -and $_.Groups[1].Value -notmatch 'ctrl|alt'}
        if(-not $custom){$lines+='*HotKey Win+Shift+NoRepeat S !DesktopCapture'}
    }
    # A discoverable keyboard entry point without taking the bare Windows key.
    $customMenu=[regex]::Matches($Text,'(?im)^\*HotKey[ \t]+(\S+)[ \t]+F1[ \t]+') | Where-Object {$_.Groups[1].Value -match 'alt' -and $_.Groups[1].Value -notmatch 'ctrl|win|shift'}
    if(-not $customMenu -and (Get-TaskbarRCValue $Text 'DesktopPreviewLabel' 'false') -eq 'true'){
        $table=Get-TaskbarRCValue $Text 'nKeyVKTable' ''
        # nKey has no built-in function-key names. Preserve custom tables; only
        # supply the suite table when no table has already been configured.
        if(-not $table){$lines+='nKeyVKTable "'+(Join-Path $Root 'desktop-menu-preview/suite-vkeys.txt')+'"';$lines+='*HotKey Alt+NoRepeat F1 !LabelPreviewMenu'}
        elseif($table.Trim('"') -eq (Join-Path $Root 'desktop-menu-preview/suite-vkeys.txt')){$lines+='*HotKey Alt+NoRepeat F1 !LabelPreviewMenu'}
    }
    if(-not $lines.Count){return $Text}
    return $Text.TrimEnd("`r","`n")+"`r`n; SuiteSessionHotkeysBegin`r`n"+($lines -join "`r`n")+"`r`n; SuiteSessionHotkeysEnd`r`n"
}
function ConvertTo-SuiteDesktopToolsMenu([string]$Text,[string]$Root) {
    $helper=Join-Path $Root 'Open-DesktopTool.ps1'
    if(-not(Test-Path -LiteralPath $helper -PathType Leaf)){return $Text}
    if($Root -match '["\r\n]'){throw 'The suite path cannot be represented in step.rc.'}
    $Text=[regex]::Replace($Text,'(?ms)^; SuiteDesktopToolsBegin\r?\n.*?^; SuiteDesktopToolsEnd\r?\n?','')
    $rootMenu=[regex]::Match($Text,'(?im)^\*Popup "[^"\r\n]*" !New !OriginalPopup[ \t]*(?:\r?\n|$)')
    if(-not $rootMenu.Success){return $Text}
    $pwsh=Join-Path $env:ProgramFiles 'PowerShell/7/pwsh.exe'
    $command='"'+$pwsh+'" -NoProfile -STA -WindowStyle Hidden -File "'+$helper+'" -Root "'+$Root+'" -Action '
    . (Join-Path $PSScriptRoot 'Module-Support.ps1')
    Assert-SuiteCapabilities $Root @('run')
    # A bare Explorer launch can reclaim the desktop when LiteStep is the shell.
    # Keep menu labels and commands with explicit arguments intact; route bare
    # Explorer entries through the same folder-only action used by Win+E.
    if((Get-SuiteHostServices $Root) -contains 'native-shell-v1'){
        $Text=[regex]::Replace($Text,'(?im)^(\*Popup[ \t]+"[^"\r\n]*"[ \t]+)"?explorer\.exe"?[ \t]*(?=\r?$)','$1!DesktopOpenExplorer')
        $rootMenu=[regex]::Match($Text,'(?im)^\*Popup "[^"\r\n]*" !New !OriginalPopup[ \t]*(?:\r?\n|$)')
    }
    $block=@('; SuiteDesktopToolsBegin',
        '*Popup "Run..." !DesktopRun',
        '*Popup "Places" Folder',
        ('*Popup "Desktop folder" '+$command+'Desktop'),
        ('*Popup "Documents" '+$command+'Documents'),
        ('*Popup "Downloads" '+$command+'Downloads'),
        ('*Popup "Pictures" '+$command+'Pictures'),
        '*Popup ~Folder',
        # Launch the GUI directly: a PowerShell intermediary can flash a console.
        ('*Popup "Task Manager" "'+(Join-Path ([Environment]::SystemDirectory) 'Taskmgr.exe')+'"'),
        ('*Popup "Desktop settings" '+$command+'DesktopSettings'),
        '*Popup "Session" Folder',
        '*Popup "Reload desktop modules" !DesktopPreviewReload',
        ('*Popup "Restart LiteStep" '+$command+'Restart'),
        ('*Popup "Return to Explorer" '+$command+'ReturnToExplorer'),
        '*Popup ~Folder','; SuiteDesktopToolsEnd') -join "`r`n"
    $end=$rootMenu.Index+$rootMenu.Length
    if((Get-SuiteHostServices $Root) -contains 'icon-arrange-v1' -and (Get-TaskbarRCValue $Text 'DesktopPreviewIcon' 'true') -ne 'false'){
        $block=$block.Replace('*Popup "Session" Folder',('*Popup "Arrange icons by name" !nIconArrange PreviewIcons'+[Environment]::NewLine+'*Popup "Session" Folder'))
    }
    if((Get-SuiteHostServices $Root) -contains 'recent-programs-v1'){
        $entry='*Popup "Recently used apps" !PopupRecentPrograms'
        $block=$block.Replace('*Popup "Places" Folder',$entry+[Environment]::NewLine+'*Popup "Places" Folder')
    }
    $metrics=Join-Path $Root 'GlassMetrics.exe'
    if(Test-Path -LiteralPath $metrics -PathType Leaf){
        # The menu-specific outline mark shares Fluent's geometry and theme ink.
        # Keep the executable's full-color application icon unchanged.
        $entry='*Popup .icon=fluent:glass_metrics "Glass Metrics" "'+$metrics+'"'
        $block=$block.Replace('*Popup "Session" Folder',$entry+[Environment]::NewLine+'*Popup "Session" Folder')
    }
    $workspaces=Join-Path $Root 'Open-NativeWorkspaces.ps1'
    if((Test-Path -LiteralPath $workspaces) -and (Test-Path -LiteralPath (Join-Path $Root 'Native-Workspaces.cs'))){
        $entry='*Popup "Workspaces" "'+$pwsh+'" -NoProfile -STA -WindowStyle Hidden -File "'+$workspaces+'"'
        $block=$block.Replace('*Popup "Session" Folder',$entry+[Environment]::NewLine+'*Popup "Session" Folder')
    }
    if((Get-SuiteHostServices $Root) -contains 'native-capture-v1'){$block=$block.Replace('*Popup "Run..." !DesktopRun',('*Popup "Run..." !DesktopRun'+"`r`n"+'*Popup "Capture area" !DesktopCapture'))}
    if((Get-SuiteHostServices $Root) -contains 'native-notifications-v1'){$block=$block.Replace('*Popup "Desktop settings"',('*Popup "Notifications" !DesktopNotifications'+"`r`n"+'*Popup "Desktop settings"'))}
    if((Get-SuiteHostServices $Root) -contains 'native-shell-v1'){$block=$block.Replace(('*Popup "Desktop settings" '+$command+'DesktopSettings'),'*Popup "Desktop settings" !DesktopSettings')}
    if((Get-SuiteHostServices $Root) -contains 'native-session-v1'){
        $session=@('*Popup "Session" Folder','*Popup "Lock..." !DesktopSession Lock','*Popup "Sleep..." !DesktopSession Sleep','*Popup "Sign out..." !DesktopSession SignOut','*Popup "Restart Windows..." !DesktopSession Restart','*Popup "Shut down..." !DesktopSession ShutDown') -join "`r`n"
        $block=$block.Replace('*Popup "Session" Folder',$session)
    }
    $prefix=$Text.Substring(0,$end)
    if(-not $prefix.EndsWith("`n")){$prefix+="`r`n"}
    return $prefix+$block+"`r`n"+$Text.Substring($end)
}
function ConvertTo-SuiteApplicationsOrder([string]$Text) {
    # Run after feature generators. Move whole folders, keeping each generated
    # entry's ownership markers so the next compile can replace it cleanly.
    $root=[regex]::Match($Text,'(?ims)(^\*Popup "[^"\r\n]*" !New !OriginalPopup[^\r\n]*\r?\n)(.*?)(^\*Popup ~New[^\r\n]*)')
    if(-not $root.Success){return $Text}
    $nodes=[Collections.Generic.List[object]]::new()
    $lines=[Collections.Generic.List[string]]::new()
    $owner='';$depth=0;$label='';$command=''
    foreach($line in ($root.Groups[2].Value -split '\r?\n')){
        # Ignore an optional icon token only while classifying/sorting. Preserve
        # the original line, including its custom icon, in the emitted menu.
        $menuLine=[regex]::Replace($line,'^(\*Popup\s+)(?:"\.icon=[^"]*"|\.icon=\S+)\s+','$1')
        if($depth -eq 0 -and $line -match '^; (SuiteDesktopTools|V1Media|SuiteWindowsSettings)(Begin|End)\s*$'){
            $owner=if($Matches[2] -eq 'Begin'){$Matches[1]}else{''};continue
        }
        if($depth -eq 0 -and ($line -match '^\s*$' -or $line -match '^\*Popup !Separator\s*$')){continue}
        if($depth -eq 0 -and $menuLine -match '^\*Popup "([^"\r\n]*)" (.*)$'){
            $label=$Matches[1] -replace '\s+>$','';$command=$Matches[2].Trim()
        }
        $lines.Add($line)
        if($menuLine -match '^\*Popup "[^"\r\n]*" Folder\s*$'){$depth++}
        elseif($line -match '^\*Popup ~Folder\s*$'){$depth--}
        if($depth -lt 0){return $Text}
        if($depth -eq 0 -and $line -match '^\*Popup '){
            $rank=switch($label){
                'Programs'{0};'Recently used apps'{5};'Places'{10};'Media'{20};'File Explorer'{100};'Run...'{110};
                'Capture area'{120};'Calendar'{130};'Task Manager'{140};'Notepad'{150};
                'Windows settings'{200};'Windows settings (returns to Explorer)'{200};'Display settings (returns to Explorer)'{205};
                'Desktop settings'{210};'Arrange icons by name'{215};'Desktop controls'{220};'Workspaces'{225};'Session'{300};
                default{if($command -eq 'Folder' -or $command -match '^!Popup'){30}else{190}}
            }
            # The shared Session generator owns this action now.
            if($command -ne '!DesktopPreviewReload'){
                $body=$lines -join "`r`n"
                if($owner){$body='; '+$owner+"Begin`r`n"+$body+"`r`n; "+$owner+'End'}
                $nodes.Add([pscustomobject]@{Rank=$rank;Index=$nodes.Count;Body=$body})
            }
            $lines.Clear();$label='';$command=''
        }
    }
    if($depth -ne 0){return $Text}
    $output=[Collections.Generic.List[string]]::new();$lastGroup=-1
    foreach($node in ($nodes | Sort-Object Rank,Index)){
        $group=[int][Math]::Floor($node.Rank/100)
        if($lastGroup -ge 0 -and $group -ne $lastGroup){$output.Add('*Popup !Separator')}
        $output.Add($node.Body);$lastGroup=$group
    }
    foreach($line in $lines){$output.Add($line)}
    $replacement=$root.Groups[1].Value+($output -join "`r`n")+"`r`n"+$root.Groups[3].Value
    return $Text.Substring(0,$root.Index)+$replacement+$Text.Substring($root.Index+$root.Length)
}
function Get-SuiteKnownFolder([ValidateSet('Desktop','Documents','Downloads','Pictures')][string]$Name) {
    if(-not ('SuiteKnownFolders' -as [type])){
        Add-Type @'
using System;using System.Runtime.InteropServices;
public static class SuiteKnownFolders {
 [DllImport("shell32.dll")]static extern int SHGetKnownFolderPath(ref Guid id,uint flags,IntPtr token,out IntPtr path);
 public static string Read(string id){
  var guid=new Guid(id);IntPtr path=IntPtr.Zero;
  try {int hr=SHGetKnownFolderPath(ref guid,0,IntPtr.Zero,out path);Marshal.ThrowExceptionForHR(hr);return Marshal.PtrToStringUni(path);}
  finally {if(path!=IntPtr.Zero)Marshal.FreeCoTaskMem(path);}
 }
}
'@
    }
    # Query the user's registered paths, including OneDrive/folder redirection.
    $ids=@{Desktop='B4BFCC3A-DB2C-424C-B029-7FE99A87C641';Documents='FDD39AD0-238F-46AF-ADB4-6C85480369C7';Downloads='374DE290-123F-4565-9164-39C4925E467B';Pictures='33E28130-4E1E-4676-835A-98395C3BC3BB'}
    $path=[SuiteKnownFolders]::Read($ids[$Name])
    if(-not $path -or -not(Test-Path -LiteralPath $path -PathType Container)){throw "$Name is not available."}
    return $path
}
function Start-SuiteShellTarget([string]$File,[string]$Arguments='') {
    $info=New-Object Diagnostics.ProcessStartInfo
    $info.FileName=$File;$info.Arguments=$Arguments;$info.UseShellExecute=$true
    $info.WorkingDirectory=[Environment]::GetFolderPath('UserProfile')
    $process=[Diagnostics.Process]::Start($info)
    if($process){$process.Dispose()}
}
function Initialize-SuiteToolDialog($Dialog) {
    if(-not ('SuiteToolWindowVisibility' -as [type])){
        Add-Type @'
using System;using System.Runtime.InteropServices;
public static class SuiteToolWindowVisibility {
 [DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr window,int command);
}
'@
    }
    # The menu launches a hidden PowerShell console. Explicitly show its dialog
    # even when STARTUPINFO requested a hidden first window.
    $Dialog.Add_Shown({param($sender,$eventArgs)
        # SW_SHOW leaves a minimized window minimized. Restore before activation.
        $sender.WindowState=[Windows.Forms.FormWindowState]::Normal
        [void][SuiteToolWindowVisibility]::ShowWindow($sender.Handle,9)
        $sender.Activate()
    })
}
function Open-SuiteNativeRun([string]$Root) {
    $state=Get-DesktopSession $Root
    $window=$state.ModuleWindow
    if($window -eq [IntPtr]::Zero -or [LiteStepSessionNative]::GetProp($window,'LiteStep.NativeRunReady') -eq [IntPtr]::Zero){throw 'Start the updated LiteStep desktop to use Run.'}
    if(-not [LiteStepSessionNative]::PostMessage($window,0x805d,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'LiteStep could not open Run.'}
}
function Open-SuiteNativeDesktopSettings([string]$Root) {
    $state=Get-DesktopSession $Root;$window=$state.ModuleWindow
    if($window -eq [IntPtr]::Zero -or [LiteStepSessionNative]::GetProp($window,'LiteStep.NativeShellReady') -eq [IntPtr]::Zero){throw 'Start the updated LiteStep desktop to open Desktop settings.'}
    if(-not [LiteStepSessionNative]::PostMessage($window,0x805e,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'LiteStep could not open Desktop settings.'}
}
function Invoke-SuiteDesktopTool([string]$Root,[ValidateSet('Run','Desktop','Documents','Downloads','Pictures','TaskManager','DesktopSettings','Restart','ReturnToExplorer')][string]$Action) {
    switch($Action){
        'Run' {Open-SuiteNativeRun $Root;return}
        'TaskManager' {Start-SuiteShellTarget (Join-Path ([Environment]::SystemDirectory) 'Taskmgr.exe');return}
        'DesktopSettings' {Open-SuiteNativeDesktopSettings $Root;return}
        'Restart' {
            if((Get-DesktopSession $Root).Generated){. (Join-Path $Root 'Theme-Preview.ps1');$null=Restart-ThemePreview $Root}
            else{$null=Apply-DesktopSettingsSession $Root};return
        }
        'ReturnToExplorer' {Invoke-DesktopSession Stop $Root;return}
        default {Start-SuiteShellTarget (Get-SuiteKnownFolder $Action);return}
    }
}
