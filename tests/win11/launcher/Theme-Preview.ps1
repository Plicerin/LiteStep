# Combined component preview. Originals and the selected preset remain untouched.
. (Join-Path $PSScriptRoot 'Theme-Library.ps1')
. (Join-Path $PSScriptRoot 'Theme-Adapters.ps1')
function New-ThemePreview($Build,[string]$Root,[string]$Menu='') {
    $Root=(Resolve-Path -LiteralPath $Root).Path
    $library=Join-Path $Root 'theme-library';$import=Read-SuiteThemeImport $library $Build.ThemeId
    $base=[IO.Path]::GetFullPath($Build.BuildDirectory)
    if(-not $base.StartsWith(($import.Directory+'\builds\'),[StringComparison]::OrdinalIgnoreCase)){throw 'Component build is outside this theme library.'}
    $null=Get-ThemeContainedPath $import.Directory $base.Substring($import.Directory.Length+1)
    $menus=@($Build.Menu.Menus | Where-Object {$_});$popup=@($Build.Components | Where-Object {$_.Family -eq 'popup2' -and $_.Output})
    if($Menu -and @($menus | Where-Object Bang -eq $Menu).Count -ne 1){throw 'Choose a menu from this generated build.'}
    if(-not $Menu -and $menus.Count -eq 1){$Menu=$menus[0].Bang}
    if($menus.Count -gt 1 -and -not $Menu){throw 'Choose the menu to open in this preview.'}
    if($Menu -and $popup.Count -ne 1){throw 'Generated menu appearance is missing.'}
    $boxes=@($Build.Components | Where-Object {$_.Family -eq 'lsbox' -and $_.Output} | ForEach-Object {$_.Output.Layout.Boxes})
    $frames=@($boxes | Where-Object ActionsReady)
    $surfaces=@($Build.Components | Where-Object {$_.Family -in @('shortcut2','label') -and $_.Output} | Sort-Object @{Expression={if($_.Family -eq 'shortcut2'){0}else{1}}} | ForEach-Object {$_.Output.Surfaces})
    $surfaces=@($surfaces | Where-Object ActionsReady)
    $task=@($Build.Components | Where-Object {$_.Family -eq 'taskbar3' -and $_.Output})
    if(-not $Menu -and -not $frames.Count -and -not $surfaces.Count -and -not $task.Count){throw 'No supported components are available to preview yet.'}
    $dir=Join-Path $base ('preview-'+[guid]::NewGuid().ToString('N').Substring(0,8));New-Item -ItemType Directory $dir | Out-Null
    $modules=@(@($frames.RequiredModules)+@($surfaces.RequiredModules) | Where-Object {$_} | Select-Object -Unique)
    foreach($module in $modules){if($module -notin @('nTray-compat.dll','nClock-0.7.dll','nLabel-0.7.dll')){throw 'Unsupported generated module dependency.'}}
    $services=@(@($frames.RequiredServices)+@($surfaces.RequiredServices)+@($Build.Menu.RequiredServices) | Where-Object {$_} | Select-Object -Unique)
    $required=@($services)+@('session')
    if($frames.Count -or $surfaces.Count){$required+='surfaces'}
    if($task.Count){$required+='tasks'}
    if($Menu){$required+='menus'}
    if($modules -contains 'nClock-0.7.dll'){$required+='clock'}
    if($modules -contains 'nTray-compat.dll'){$required+='tray-notifications'}
    $required=@($required | Select-Object -Unique)
    Assert-SuiteCapabilities $Root $required
    $stop=Convert-ThemeAction '!Quit' $Root
    if($stop.Status -ne 'translated'){throw 'The preview stop helper is missing.'}
    $values=[ordered]@{GeneratedPreviewSchema=1;GeneratedMenu=$Menu;GeneratedTaskbar=($task.Count -gt 0).ToString().ToLowerInvariant();GeneratedFrames=$frames.Count;GeneratedLabels=($frames.Count -gt 0).ToString().ToLowerInvariant();GeneratedClock=($modules -contains 'nClock-0.7.dll').ToString().ToLowerInvariant();GeneratedTray=($modules -contains 'nTray-compat.dll').ToString().ToLowerInvariant();GeneratedStopCommand=$stop.Command}
    $labelSurfaces=@($surfaces | Where-Object {$_.RequiredModules -contains 'nLabel-0.7.dll'})
    $values.GeneratedLabels=($frames.Count -gt 0 -or $labelSurfaces.Count -gt 0).ToString().ToLowerInvariant()
    $values.GeneratedFrames=$frames.Count+$labelSurfaces.Count
    $values.GeneratedAudioMedia=(@($services | Where-Object {$_ -in @('media-playback','audio-volume')}).Count -gt 0).ToString().ToLowerInvariant()
    $lines=@('; Combined generated components. Explorer retains its desktop and real notification icons.')
    foreach($key in $values.Keys){$lines+=$key+' '+$values[$key]}
    if($Menu){$lines+='Include '+(Quote-AdapterValue $popup[0].Output.Config);$lines+='Include '+(Quote-AdapterValue $Build.Menu.Config)}
    $i=0;foreach($frame in $frames){$i++;$lines+='GeneratedFrame'+$i+' '+$frame.Prefix;$lines+='Include '+(Quote-AdapterValue $frame.Config)}
    foreach($surface in $surfaces){
        if($surface.RequiredModules -contains 'nLabel-0.7.dll'){$i++;$lines+='GeneratedFrame'+$i+' '+$surface.Prefix}
        $lines+='Include '+(Quote-AdapterValue $surface.Config)
    }
    $tray=@($frames.Children | Where-Object {$_.Status -eq 'bound-partial' -and $_.Family -eq 'systray2'})
    if($tray.Count){
        $settings=$tray[0].Binding.Settings;$key=$tray[0].Prefix+'IconSize'
        $size=if($settings -is [Collections.IDictionary]){$settings[$key]}else{$settings.PSObject.Properties[$key].Value}
        $lines+='SampleTrayIconSize '+$size
    }
    $moduleConfig=Join-Path $dir 'modules.rc';[IO.File]::WriteAllText($moduleConfig,($lines -join "`r`n")+"`r`n")
    $taskConfig=''
    if($task.Count){
        $taskConfig=Join-Path $dir 'taskbar.rc'
        $lines=@('LSCloseExplorer false','LSSetAsShell false','LSNoShellWarning true','LSNoStartup true','LoadModule "nCore.dll"','LoadModule "nTask.dll"',('Include '+(Quote-AdapterValue $task[0].Output.Config)))
        [IO.File]::WriteAllText($taskConfig,($lines -join "`r`n")+"`r`n")
    }
    $notes=@('Partial component preview; Explorer keeps its wallpaper, desktop icons and application notification icons.')
    if($tray.Count){$notes+='Tray uses a clearly labelled sample icon in preview mode.'}
    if(-not $task.Count){$notes+='This build has no supported taskbar component.'}
    foreach($box in $boxes | Where-Object {-not $_.ActionsReady}){$notes+='Panel omitted because its children are incomplete: '+$box.Name}
    if($Build.RemainingModules.Count){$notes+='Module families still without adapters: '+($Build.RemainingModules -join ', ')}
    $manifest=Join-Path $dir 'preview.json'
    $files=@(Get-ChildItem -LiteralPath $base -File -Recurse | Where-Object {$_.FullName -notmatch '\\preview-[a-f0-9]{8}\\' -or $_.DirectoryName -eq $dir} | ForEach-Object {[pscustomobject]@{Path=$_.FullName.Substring($base.Length+1);Sha256=(Get-FileHash -LiteralPath $_.FullName).Hash}})
    $result=[pscustomobject]@{Schema=1;ThemeId=$Build.ThemeId;Entry=$Build.Entry;Root=$Root;BuildDirectory=$base;Manifest=$manifest;ModuleConfig=$moduleConfig;TaskConfig=$taskConfig;Menu=$Menu;Display=$Build.Display;Notes=$notes;CanActivate=$false;RequiredCapabilities=$required;Files=$files}
    [IO.File]::WriteAllText($manifest,($result | ConvertTo-Json -Depth 10));return $result
}
function Read-ThemePreview([string]$Root,[string]$Manifest) {
    $Root=(Resolve-Path -LiteralPath $Root).Path;$library=Join-Path $Root 'theme-library'
    $full=[IO.Path]::GetFullPath($Manifest);$prefix=$library+'\'
    if(-not $full.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)){throw 'Preview must belong to this theme library.'}
    $null=Get-ThemeContainedPath $library $full.Substring($prefix.Length)
    $p=Get-Content -LiteralPath $full -Raw | ConvertFrom-Json
    if($p.Schema -ne 1 -or $p.Root -ne $Root -or $p.Manifest -ne $full -or $p.CanActivate){throw 'Invalid component preview manifest.'}
    $import=Read-SuiteThemeImport $library $p.ThemeId
    if(-not $p.BuildDirectory.StartsWith(($import.Directory+'\builds\'),[StringComparison]::OrdinalIgnoreCase)){throw 'Preview build does not belong to its theme.'}
    $seen=@{}
    foreach($file in $p.Files){
        $path=Get-ThemeContainedPath $p.BuildDirectory $file.Path
        if($seen.ContainsKey($path) -or $file.Sha256 -notmatch '^[A-Fa-f0-9]{64}$' -or (Get-FileHash -LiteralPath $path).Hash -ne $file.Sha256){throw 'Generated components changed. Build the preview again.'}
        $seen[$path]=$true
    }
    foreach($path in @($p.ModuleConfig,$p.TaskConfig) | Where-Object {$_}){if(-not $seen.ContainsKey($path)){throw 'Preview configuration is not covered by its manifest.'}}
    if($p.PSObject.Properties['RequiredCapabilities']){Assert-SuiteCapabilities $Root $p.RequiredCapabilities}
    return $p
}
function Start-ThemePreview([string]$Root,[string]$Manifest) {
    $p=Read-ThemePreview $Root $Manifest
    if((Get-Command Get-5impleScreenSize -ErrorAction SilentlyContinue) -and (Get-Command Get-SuitePrimaryDpi -ErrorAction SilentlyContinue)){
        $size=Get-5impleScreenSize;$dpi=Get-SuitePrimaryDpi
        if($size[0] -ne $p.Display.Width -or $size[1] -ne $p.Display.Height -or $dpi -ne $p.Display.Dpi){throw 'The display changed. Build the components again before previewing.'}
    }
    if(Test-TraySessionActive $Root){throw 'Return to Explorer before starting a generated component preview.'}
    $state=Get-DesktopSession $Root;$previous=$null;$ledger=Join-Path $Root 'preview-session.json'
    if(-not $state.Stopped){
        if(-not (Test-Path -LiteralPath $ledger)){throw 'Stop the current preview first; its restart settings have not been recorded.'}
        $previous=Get-Content -LiteralPath $ledger -Raw | ConvertFrom-Json
    }
    try{return Invoke-DesktopSession Reload $Root '' -GeneratedPreview $Manifest}catch{
        $problem=$_.Exception.Message
        if($previous){try{$null=Invoke-DesktopSession Reload $Root $previous.Config -GeneratedPreview $previous.GeneratedPreview;$problem+=' Previous preview restored.'}catch{$problem+=' Previous preview could not be restored: '+$_.Exception.Message}}
        throw $problem
    }
}
function Restart-ThemePreview([string]$Root) {
    $previous=Get-Content -LiteralPath (Join-Path $Root 'preview-session.json') -Raw | ConvertFrom-Json
    if(-not $previous.GeneratedPreview){throw 'No generated preview is recorded.'}
    return Start-ThemePreview $Root $previous.GeneratedPreview
}
