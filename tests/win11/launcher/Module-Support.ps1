# Shared contracts. Theme names and archive filenames must never select a provider.
function Get-SuiteAdapterCatalog {
    return @{
        popup2=[pscustomobject]@{Prefix='Popup';Versions=@('','2.0','2.1.7');Function='Convert-Popup2Component';Capability='menus'}
        taskbar3=[pscustomobject]@{Prefix='Taskbar';Versions=@('0.305');Function='Convert-Taskbar3Component';Capability='tasks'}
        lsbox=[pscustomobject]@{Prefix='LsBox';Versions=@('');Function='Convert-LsBoxComponent';Capability='surfaces'}
        shortcut2=[pscustomobject]@{Prefix='Shortcut';Versions=@('2.0');Function='Convert-Shortcut2Surfaces';Capability='surfaces'}
        label=[pscustomobject]@{Prefix='Labels';Versions=@('1.99');Function='Convert-LabelSurfaces';Capability='surfaces'}
    }
}
function Get-SuiteHostServices([string]$Runtime) {
    $folder=Join-Path $Runtime 'desktop-menu-preview'
    try{
        $path=Join-Path $folder 'module-services.json'
        if(-not(Test-Path -LiteralPath $path -PathType Leaf)){return @()}
        $manifest=Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
        if($manifest.Schema -ne 1 -or $manifest.HostSha256 -notmatch '^[A-Fa-f0-9]{64}$'){return @()}
        if((Get-FileHash -LiteralPath (Join-Path $folder 'popup-module-host.exe')).Hash -ne $manifest.HostSha256){return @()}
        return @($manifest.Services | Where-Object {$_ -in @('audio-media-v1','primary-bar-v1','bar-layer-v1','native-run-v1','native-shell-v1','live-appearance-v1','popup-brand-v1','recent-programs-v1','native-capture-v1','native-session-v1','icon-arrange-v1','native-notifications-v1','native-volume-v1','native-workspace-selector-v1')})
    }catch{return @()}
}
function Get-SuiteCapabilities([string]$Runtime) {
    $files=@{
        tasks=@('nCore.dll','nTask.dll');menus=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nPopup-compat.dll')
        surfaces=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nLabel-0.7.dll')
        clock=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nClock-compat.dll')
        keyboard=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nKey-0.7.dll')
        icons=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nIcon-compat.dll')
        desktop=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nDesk-0.7.dll')
        'tray-notifications'=@('desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nTray-compat.dll','desktop-menu-preview/session-tray-service.dll')
        session=@('Open-DesktopTool.ps1')
    }
    $result=@{}
    $services=Get-SuiteHostServices $Runtime
    foreach($name in @('native-shell-v1','live-appearance-v1','popup-brand-v1','recent-programs-v1','native-capture-v1','native-session-v1','icon-arrange-v1','native-notifications-v1','native-volume-v1','native-workspace-selector-v1')){$result[$name]=[pscustomobject]@{Id=$name;Status=$(if($services -contains $name){'available'}else{'unavailable'});Provider='Native shell host';Reason='Update LiteStep to use this shell service.'}}
    foreach($name in $files.Keys){
        $missing=@($files[$name] | Where-Object {-not(Test-Path -LiteralPath (Join-Path $Runtime $_) -PathType Leaf)})
        $result[$name]=[pscustomobject]@{Id=$name;Status=$(if($missing.Count){'unavailable'}else{'available'});Provider=($files[$name] -join ', ');Reason=$(if($missing.Count){'Missing runtime files: '+($missing -join ', ')}else{'Runtime provider present; legacy configuration still requires its module adapter.'})}
    }
    $nativeRun=(Get-SuiteHostServices $Runtime) -contains 'native-run-v1'
    $result['run']=[pscustomobject]@{Id='run';Status=$(if($nativeRun){'available'}else{'unavailable'});Provider='Native Run dialog';Reason='A matching native Run host is required.'}
    $audio=(Get-SuiteHostServices $Runtime) -contains 'audio-media-v1'
    $layers=(Get-SuiteHostServices $Runtime) -contains 'bar-layer-v1'
    $result['bar-layer-v1']=[pscustomobject]@{Id='bar-layer-v1';Status=$(if($layers){'available'}else{'unavailable'});Provider='Theme v1 module host';Reason='Update the module host to support the normal taskbar layer.'}
    $primary=(Get-SuiteHostServices $Runtime) -contains 'primary-bar-v1'
    $result['primary-bar-v1']=[pscustomobject]@{Id='primary-bar-v1';Status=$(if($primary){'available'}else{'unavailable'});Provider='Theme v1 module host';Reason='A matching v1 host is required for shared bar and companion visibility.'}
    foreach($name in @('media-playback','audio-volume')){
        $result[$name]=[pscustomobject]@{Id=$name;Status=$(if($audio){'available'}else{'unavailable'});Provider='Shared Windows audio/media service';Reason=$(if($audio){'Uses the current Windows media session or default audio output; individual player commands may be unavailable.'}else{'Installed host does not advertise a matching audio/media service contract.'})}
    }
    $result['virtual-desktops']=[pscustomobject]@{Id='virtual-desktops';Status='paused';Provider='';Reason='Legacy workspace commands are deferred. Use Workspaces in the launcher for native Windows desktops.'}
    $result['screen-capture']=[pscustomobject]@{Id='screen-capture';Status='unavailable';Provider='';Reason='Windows capture is unresolved in the full desktop session.'}
    return $result
}
function Get-ModuleCapability([string]$Family) {
    $groups=@{
        tasks=@('ntask','tasks','taskbar3','xtaskbar');menus=@('npopup','popup2','xpopup')
        surfaces=@('nlabel','label','xlabel','lsbox','shortcut2');clock=@('nclock');keyboard=@('nkey','hotkey','jkey')
        icons=@('nicon','clickonic','recycler');desktop=@('ndesk','jdesk','desktop2')
        'tray-notifications'=@('ntray','systray2','vtray','xtray');run=@('lsxcommand','lsxwharf')
        'media-playback'=@('geekamp','dynamp','nmediainfo');'audio-volume'=@('lsslider','tvolezy')
        'virtual-desktops'=@('ckvwm','rabidvwm','sysvwm','nvwm')
    }
    foreach($key in $groups.Keys){if($groups[$key] -contains $Family){return $key}}
    return ''
}
function Get-SuiteModuleSupport($Plan,[string]$Runtime) {
    $capabilities=Get-SuiteCapabilities $Runtime;$catalog=Get-SuiteAdapterCatalog
    return @($Plan.Dependencies | Where-Object {$_.Use -eq 'load' -and $_.State -eq 'active'} | ForEach-Object {
        $id=Get-ModuleCapability $_.Family;$cap=$capabilities[$id]
        $adapter=if($catalog.ContainsKey($_.Family)){$catalog[$_.Family]}else{$null}
        $status=if(-not $cap){'unmapped'}elseif($cap.Status -ne 'available'){$cap.Status}elseif($adapter -and $adapter.Versions -contains $_.Version){'partial'}else{'adapter-needed'}
        [pscustomobject]@{Module=$_.Requested;Family=$_.Family;Capability=$id;Status=$status;Provider=$(if($cap){$cap.Provider}else{''});Reason=$(if(-not $cap){'No shared capability contract.'}elseif($cap.Status -ne 'available'){$cap.Reason}elseif($status -eq 'partial'){'Supported subset; controls are checked separately.'}else{'A backend exists, but this module version/configuration is not fully adapted.'});File=$_.File;Line=$_.Line}
    })
}
function Resolve-SuiteAction([string]$Text,[string]$Runtime) {
    $tools=@{'!Run'='Run';'!Recycle'='Restart';'!Quit'='ReturnToExplorer'}
    $media=@{'!AMP_PREV'='Previous';'!AMP_PLAY'='Play';'!AMP_PAUSE'='TogglePause';'!AMP_STOP'='Stop';'!AMP_NEXT'='Next'}
    $id='';$argument=''
    if($tools.ContainsKey($Text)){$id=if($Text -eq '!Run'){'run'}else{'session'};$argument=$tools[$Text]}
    elseif($media.ContainsKey($Text)){$id='media-playback';$argument=$media[$Text]}
    elseif($Text -match '^!DesktopAudioMedia (VolumeUp|VolumeDown|Mute|Previous|Stop|Pause|TogglePause|Play|Next)$'){
        $argument=$Matches[1];$id=if($argument -in @('VolumeUp','VolumeDown','Mute')){'audio-volume'}else{'media-playback'}
    }elseif($Text -match '^!(?:ckvwm|rabidvwm|sysvwm|nvwm|vwm)'){$id='virtual-desktops'}
    else{return $null}
    $cap=(Get-SuiteCapabilities $Runtime)[$id]
    $action=New-ThemeAction 'deferred' 'command' '' $cap.Reason
    $action.Capability=$id
    if($cap.Status -ne 'available'){return $action}
    if($id -eq 'run'){$action.Command='!DesktopRun';$action.Reason='Opens the native Run dialog in the running module host.'}
    elseif($id -eq 'session'){
        $pwsh=Join-Path $env:ProgramFiles 'PowerShell/7/pwsh.exe'
        if(-not(Test-Path -LiteralPath $pwsh -PathType Leaf)){$action.Reason='PowerShell 7 runtime is missing.';return $action}
        $action.Command=(Quote-AdapterValue $pwsh)+' -NoProfile -STA -WindowStyle Hidden -File '+(Quote-AdapterValue (Join-Path $Runtime 'Open-DesktopTool.ps1'))+' -Root '+(Quote-AdapterValue $Runtime)+' -Action '+$argument
        $action.Reason='Uses the shared suite action helper.'
    }else{
        $action.Command='!DesktopAudioMedia '+$argument
        $action.Reason='Uses the current Windows media session/default audio output, not a Winamp-specific interface.'
    }
    $action.Status='translated';$action.RequiredServices=@($id);return $action
}
function Format-SuiteModuleSupport($Support) {
    return (@('Shared module support (provider availability is not full theme compatibility):')+@($Support | ForEach-Object {'  ['+$_.Status+'] '+$_.Module+' -> '+$_.Capability+': '+$_.Reason})) -join "`r`n"
}
function Assert-SuiteCapabilities([string]$Runtime,$Required) {
    $catalog=Get-SuiteCapabilities $Runtime
    foreach($name in @($Required | Where-Object {$_} | Select-Object -Unique)){
        if(-not $catalog.ContainsKey($name)){throw ('Unknown runtime capability: '+$name)}
        if($catalog[$name].Status -ne 'available'){throw ('Cannot activate '+$name+': '+$catalog[$name].Reason)}
    }
}
