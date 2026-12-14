#Requires -Version 7.0
. (Join-Path $PSScriptRoot 'Suite-Update.ps1')
. (Join-Path $PSScriptRoot 'Module-Preferences.ps1')
. (Join-Path $PSScriptRoot 'Decoration-Preferences.ps1')
. (Join-Path $PSScriptRoot 'Background-Process.ps1')
. (Join-Path $PSScriptRoot 'Diagnostic-Timeline.ps1')
function Read-LauncherPreferences([string]$Root){
    $p=@{schema=1;Mode='Real';StartAtSignIn=$false};$file=Join-Path $Root 'launcher-preferences.json'
    if(Test-Path $file){$saved=[IO.File]::ReadAllText($file)|ConvertFrom-Json -AsHashtable;if($saved.schema -ne 1 -or $saved.Mode -notin @('Real','Preview') -or $saved.StartAtSignIn -isnot [bool]){throw 'Invalid startup preferences'};$p=$saved}
    return $p
}
function Save-LauncherPreferences([string]$Root,[ValidateSet('Real','Preview')][string]$Mode,[bool]$StartAtSignIn,[string]$StartupDirectory=[Environment]::GetFolderPath('Startup')){
    $file=Join-Path $Root 'launcher-preferences.json';$linkPath=Join-Path $StartupDirectory 'LiteStep.lnk'
    $script=[IO.Path]::GetFullPath((Join-Path $Root 'LiteStep.ps1'))
    $shell=New-Object -ComObject WScript.Shell
    $before=if(Test-Path $linkPath){[IO.File]::ReadAllBytes($linkPath)}else{$null}
    $bootstrap=[IO.Path]::GetFullPath((Join-Path $Root 'LiteStep-Launcher.exe'))
    if($before){$existing=$shell.CreateShortcut($linkPath);if($existing.Arguments -notlike ('*"'+$script+'"*') -and $existing.TargetPath -ine $bootstrap){throw 'A different LiteStep startup entry already exists. No changes made.'}}
    try{
        if($StartAtSignIn){
            if(-not(Test-Path -LiteralPath $bootstrap -PathType Leaf)){throw 'The native LiteStep launcher is missing. Install the complete launcher update.'}
            $link=$shell.CreateShortcut($linkPath);$link.TargetPath=$bootstrap
            $link.Arguments='-AutoStart';$link.WorkingDirectory=$Root;$link.Description='Start the saved LiteStep session. Hold Shift to skip.';$link.Save()
        }elseif($before){Remove-Item -LiteralPath $linkPath}
        Write-SuiteJson @{schema=1;Mode=$Mode;StartAtSignIn=$StartAtSignIn} $file
    }catch{if($before){[IO.File]::WriteAllBytes($linkPath,$before)}elseif(Test-Path $linkPath){Remove-Item -LiteralPath $linkPath};throw}
}
function Get-LauncherModules([string]$Root){
    $task=if(Test-Path "$Root/session-theme.rc"){[IO.File]::ReadAllText("$Root/session-theme.rc")}else{''}
    $modules=if(Test-Path "$Root/desktop-menu-preview/step.rc"){[IO.File]::ReadAllText("$Root/desktop-menu-preview/step.rc")}else{''}
    $p=@{Dock=$true;GlassMetrics=((Get-TaskbarRCValue $task 'GlassMetricsEnabled' 'false') -eq 'true');DesktopIcons=((Get-TaskbarRCValue $modules 'DesktopPreviewIcon' 'true') -eq 'true');MediaControls=((Get-TaskbarRCValue $task 'MediaControls' 'true') -eq 'true')}
    $overrides=Read-SuiteModulePreferences $Root;foreach($key in $overrides.Keys){$p[$key]=$overrides[$key]};return $p
}
function Save-LauncherModules([string]$Root,$Preferences){
    $data=@{schema=1};foreach($key in @('Dock','GlassMetrics','DesktopIcons','MediaControls')){if($Preferences[$key] -isnot [bool]){throw "Invalid module choice: $key"};$data[$key]=$Preferences[$key]}
    if($data.GlassMetrics -and (!(Test-Path "$Root/GlassMetrics.dll") -or !(Test-Path "$Root/GlassMetrics.exe"))){throw 'GlassMetrics is not installed in this package.'}
    Write-SuiteJson $data (Join-Path $Root 'module-preferences.json')
}
function New-LauncherPreviewConfig([string]$Root){
    $skins=Get-SuiteSkinOptions $Root;$selection=Join-Path $Root 'selected-skin.txt'
    $selected=if(Test-Path $selection){[IO.File]::ReadAllText($selection).Trim()}else{'slate (v1)'}
    if(-not $skins.Contains($selected)){throw 'The selected theme is unavailable.'}
    $source=Get-SuiteThemeText (Join-Path $Root $skins[$selected]);$settings=Read-TaskbarControls (Join-Path $Root 'taskbar-controls.json') $selected
    $path=Join-Path $Root 'launcher-preview.rc';[IO.File]::WriteAllText($path,(ConvertTo-TaskbarPreviewRC $source $settings));return $path
}
function Invoke-LauncherDesktop([string]$Root,[ValidateSet('Real','Preview')][string]$Mode){
    if(Test-Path (Join-Path $Root 'settings-restore-journal.json')){throw 'Recover the interrupted settings restore in Settings backup / restore before starting LiteStep.'}
    $config=New-LauncherPreviewConfig $Root
    & (Join-Path $Root 'Assert-PreviewBuild.ps1') -Directory $Root
    $state=Get-DesktopSession $Root
    if(-not $state.Stopped){Invoke-DesktopSession Stop $Root}
    Write-SuiteJson @{phase='Starting';mode=$Mode;timeUtc=[DateTime]::UtcNow.ToString('o')} (Join-Path $Root 'startup-attempt.json')
    try{
        if($Mode -eq 'Real'){& (Join-Path $Root 'Start-Tray-Session.ps1') -Root $Root -Config $config -Start
            $end=[DateTime]::UtcNow.AddSeconds(50);do{Start-Sleep -Milliseconds 400;$state=Get-DesktopSession $Root;if($state.Ready){break}}while([DateTime]::UtcNow -lt $end)
            if(-not $state.Ready){throw 'LiteStep did not become ready. Use Return to Windows and review the support logs.'}
        }else{$null=Invoke-DesktopSession Start $Root $config}
        Write-SuiteJson @{phase='Ready';mode=$Mode;timeUtc=[DateTime]::UtcNow.ToString('o')} (Join-Path $Root 'startup-attempt.json')
    }catch{Write-SuiteJson @{phase='Failed';mode=$Mode;message=$_.Exception.Message} (Join-Path $Root 'startup-attempt.json');throw}
}
function Test-LauncherAutoStart([string]$Root,[bool]$ShiftHeld){
    if($ShiftHeld -or -not (Read-LauncherPreferences $Root).StartAtSignIn){return $false}
    $file=Join-Path $Root 'startup-attempt.json'
    if(Test-Path $file){$record=[IO.File]::ReadAllText($file)|ConvertFrom-Json;if($record.phase -in @('Starting','Failed')){return $false}}
    if((Test-Path "$Root/updates/in-progress.json") -or (Test-Path "$Root/settings-restore-journal.json")){return $false};return $true
}
function Start-LauncherUpdateWorker([string]$Root,[ValidateSet('Install','Rollback','Recover')][string]$Action,[int]$LauncherProcessId){
    if($Action -eq 'Install' -and -not(Get-SuitePending $Root)){throw 'Choose an update package first.'}
    $state=Get-DesktopSession $Root;$resume=if(Test-TraySessionActive $Root){'Real'}elseif($state.Ready -and -not $state.Generated){'Preview'}else{'Stopped'}
    $worker=Join-Path $Root ('updates/worker-'+[Guid]::NewGuid().ToString('N'));[void][IO.Directory]::CreateDirectory($worker)
    foreach($name in @('Suite-Update.ps1','Apply-Suite-Update.ps1')){Copy-Item -LiteralPath (Join-Path $Root $name) -Destination $worker}
    $args='-NoProfile -STA -File "'+(Join-Path $worker 'Apply-Suite-Update.ps1')+'" -Root "'+$Root+'" -Action '+$Action+' -LauncherProcessId '+$LauncherProcessId+' -Resume '+$resume
    $null=Start-SuiteBackgroundProcess (Get-Command pwsh.exe).Source $args $Root
}
function Export-LauncherDiagnostics([string]$Root,[string]$Destination){
    Add-Type -AssemblyName System.IO.Compression
    $files=@('BUILDINFO.json','SUITE-RELEASE.json','PREVIEW-SAFETY.json','suite-installed.json','launcher-preferences.json','decoration-preferences.json','module-preferences.json','startup-attempt.json','selected-skin.txt','taskbar-controls.json','desktop-settings.json','session-theme.rc','tray-taskbar.rc','desktop-menu-preview/tray-session.rc','desktop-menu-preview/module-services.json','real-desktop-status.json','real-desktop-last-start.log','real-desktop-last-session.log','session-taskbar.log','session-modules.log','session-modules-error.log','session-recovery.log','display-layout.log','updates/result.json')
    $hashes=@{};foreach($name in @('litestep.exe','lsapi.dll','nCore.dll','nTask.dll','tray-session.exe','GlassMetrics.dll','desktop-menu-preview/popup-module-host.exe','desktop-menu-preview/nIcon-compat.dll')){if(Test-Path "$Root/$name"){$hashes[$name]=(Get-FileHash "$Root/$name").Hash}}
    $stream=[IO.File]::Open($Destination,[IO.FileMode]::CreateNew);$zip=[IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Create)
    try{
        $texts=@{'summary.json'=(@{createdUtc=[DateTime]::UtcNow.ToString('o');os=[Environment]::OSVersion.VersionString;architecture=[Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString();powershell=$PSVersionTable.PSVersion.ToString();hashes=$hashes}|ConvertTo-Json -Depth 5);'README.txt'='Local support report. User profile/root paths are redacted. No Run history, recent-app history, screenshots or documents are collected. Review configuration and log text before sharing.'}
        foreach($name in $files){$path=Join-Path $Root $name;if(-not(Test-Path -LiteralPath $path -PathType Leaf)){continue};$f=[IO.File]::Open($path,'Open','Read','ReadWrite');try{if($f.Length -gt 131072){[void]$f.Seek(-131072,[IO.SeekOrigin]::End)};$reader=[IO.StreamReader]::new($f);try{$texts[$name]=$reader.ReadToEnd()}finally{$reader.Dispose()}}finally{$f.Dispose()}}
        $timelineSources=@{};foreach($name in $texts.Keys){if($name -like '*.log'){$timelineSources[$name]=$texts[$name]}}
        $timeline=Get-SuiteDiagnosticTimeline $timelineSources
        $texts['timeline.md']=Format-SuiteDiagnosticTimeline $timeline
        $texts['timeline.json']=$timeline|ConvertTo-Json -Depth 6
        foreach($name in $texts.Keys){$text=$texts[$name];foreach($path in @($Root,$env:USERPROFILE)){if($path){foreach($variant in @($path,$path.Replace('\','/'),$path.Replace('\','\\'))){$text=[regex]::Replace($text,[regex]::Escape($variant),'[local-path]','IgnoreCase')}}};$text=[regex]::Replace($text,'\\\\[^\s"\r\n]+','[network-path]');$entry=$zip.CreateEntry($name);$writer=[IO.StreamWriter]::new($entry.Open());try{$writer.Write($text)}finally{$writer.Dispose()}}
    }finally{$zip.Dispose();$stream.Dispose()}
    return $Destination
}


