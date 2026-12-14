param([string]$Root=$PSScriptRoot,[switch]$Run,[switch]$Start,[string]$Config)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath $Root).Path
if(Test-Path (Join-Path $Root 'settings-restore-journal.json')){throw 'Recover the interrupted settings restore before starting LiteStep.'}
if(-not $Run){
    $pwsh=(Get-Command pwsh.exe -ErrorAction Stop).Source
    $argsText='-STA -NoProfile -ExecutionPolicy Bypass -File "'+$PSCommandPath+'" -Root "'+$Root+'" -Run'
    if($Start){$argsText+=' -Start'}
    if($Config){$argsText+=' -Config "'+$Config+'"'}
    . (Join-Path $PSScriptRoot 'Background-Process.ps1')
    $null=Start-SuiteBackgroundProcess $pwsh $argsText $Root
    return
}
# Staging replaces the empty pin when bundling the precompiled interop types.
# Older builds and installations without a matching assembly use the source.
$sessionTypesHash='F2BC903E9E59FC47532DA3806CE3BB865FC455FBE678D7D55AEEA6DB1DA12DBC'
if($sessionTypesHash){
    $typesPath=Join-Path $PSScriptRoot 'LiteStep.SessionTypes.dll'
    if([IO.File]::Exists($typesPath)){
        try{
            $bytes=[IO.File]::ReadAllBytes($typesPath)
            if([Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)) -eq $sessionTypesHash){
                [void][Reflection.Assembly]::Load($bytes)
            }
        }catch{}finally{$bytes=$null}
    }
}
Add-Type -AssemblyName System.Windows.Forms
. (Join-Path $Root 'Desktop-Session.ps1')
$lock=New-Object Threading.Mutex($false,'Local\LiteStepTraySessionLauncher')
$locked=$false
try{
    $locked=$lock.WaitOne(0);if(-not $locked){return}
    # An active controller cannot be overwritten. Apply a staged update on the next start.
    $pending=Join-Path $Root 'tray-session.pending.exe'
    if(Test-Path -LiteralPath $pending){
        if(@(Get-Process tray-session -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq (Join-Path $Root 'tray-session.exe')}).Count){throw 'Stop the current real desktop before applying its controller update.'}
        $expected=[IO.File]::ReadAllText($pending+'.sha256').Trim()
        if((Get-FileHash -LiteralPath $pending -Algorithm SHA256).Hash -ne $expected){throw 'Staged controller checksum does not match.'}
        Copy-Item -LiteralPath $pending -Destination (Join-Path $Root 'tray-session.exe') -Force
        Remove-Item -LiteralPath $pending,($pending+'.sha256')
    }
    foreach($name in @('tray-session.exe','desktop-menu-preview/session-tray-service.dll')){if(-not (Test-Path (Join-Path $Root $name))){throw 'The real tray session build is not installed.'}}
    if(-not $Config){
        . (Join-Path $Root 'Theme-V1.ps1')
        $skins=Get-SuiteSkinOptions $Root
        $selection=Join-Path $Root 'selected-skin.txt'
        $selected=if(Test-Path -LiteralPath $selection){[IO.File]::ReadAllText($selection).Trim()}elseif($skins.Contains('slate (v1)')){'slate (v1)'}else{'Current settings'}
        if(-not $skins.Contains($selected)){throw 'Unknown selected theme'}
        $source=Get-SuiteThemeText (Join-Path $Root $skins[$selected])
        $settings=Read-TaskbarControls (Join-Path $Root 'taskbar-controls.json') $selected
        $Config=Join-Path $Root 'launcher-preview.rc'
        [IO.File]::WriteAllText($Config,(ConvertTo-TaskbarPreviewRC $source $settings))
    }
    . (Join-Path $Root 'Live-Appearance.ps1')
    $themeSource=[IO.File]::ReadAllText($Config)
    $config=Sync-SuiteTrayLayout $Root $config
    Write-SuiteAppearanceFile (Join-Path $Root 'session-theme.rc') $themeSource
    # Keep the original mode/settings intact. Session uses separate RC files.
    $taskText=[IO.File]::ReadAllText($config)
    [IO.File]::WriteAllText((Join-Path $Root 'tray-taskbar.rc'),$taskText)
    $moduleText=[IO.File]::ReadAllText((Join-Path $Root 'desktop-menu-preview/step.rc'))
    $bottom=(Get-TaskbarRCValue $taskText 'TaskbarY' '') -match '100%'
    $floating=(Get-TaskbarRCValue $moduleText 'DesktopPreviewFloatingPanels' 'false') -eq 'true'
    $moduleText=Set-TaskbarRCValue $moduleText 'SampleTrayOverflowAction' $(if($bottom -and -not $floating){'SizeUp'}else{'SizeDown'})
    $moduleText=$moduleText.Replace('"Reload desktop modules" !DesktopPreviewReload','"Refresh notification icons" !DesktopPreviewReload')
    . (Join-Path $Root 'Desktop-Tools.ps1')
    $moduleText=ConvertTo-SuiteSessionHotkeys $moduleText $Root
    [IO.File]::WriteAllText((Join-Path $Root 'desktop-menu-preview/tray-session.rc'),$moduleText)
    $arguments=if($Start){'--start-quiet'}else{'--control'}
    if($Start -and (Test-Path (Join-Path $Root 'Slate-Dock.ps1'))){. (Join-Path $Root 'Slate-Dock.ps1');Start-SlateDock $Root}
    . (Join-Path $Root 'Session-Maintenance.ps1')
    . (Join-Path $Root 'Workspace-Profiles.ps1')
    $workspaceWatch=@{}
    $workspaceRequest=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::AutoReset,'Local\LiteStepWorkspaceSelection')
    $maintenance=New-Object Threading.Mutex($false,'Local\LiteStepSessionMaintenance');$maintained=$false
    $stopRequest=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,'Local\LiteStepSessionStopRequested');[void]$stopRequest.Reset()
    try{
    try{$maintained=$maintenance.WaitOne(0)}catch [Threading.AbandonedMutexException]{$maintained=$true}
    $attempts=0
    do{
    if($stopRequest.WaitOne(0)){break}
    $process=Start-Process (Join-Path $Root 'tray-session.exe') -ArgumentList $arguments -WorkingDirectory $Root -WindowStyle Hidden -PassThru
    $controllerId=$process.Id
    $displayWatch=New-SuiteDisplayWatch;$clock=[Diagnostics.Stopwatch]::StartNew()
    while(-not $process.HasExited){
        $requested=$workspaceRequest.WaitOne(1000)
        if($process.HasExited){break}
        if(-not $maintained){continue}
        try{
            $state=Get-SuiteMaintenanceSession $Root $displayWatch $clock.ElapsedMilliseconds
            if($state.Ready){
                $runtime=[LiteStepSessionNative]::GetProp($state.ModuleWindow,'LiteStep.AppRuntimePid').ToInt64()
                $resume=[LiteStepSessionNative]::GetProp($state.ModuleWindow,'LiteStep.ResumeGeneration').ToInt64()
                Sync-WorkspaceProfile $Root $workspaceWatch $state -Requested:$requested -RuntimeId $runtime -Resume $resume
            }
            $signature=Get-SuiteMaintenanceSignature $displayWatch $state $clock.ElapsedMilliseconds
            if(Invoke-SuiteDisplayMaintenance $Root $Config $displayWatch $state $signature $clock.ElapsedMilliseconds){Add-Content (Join-Path $Root 'display-layout.log') (([DateTime]::UtcNow.ToString('o'))+' Live display refresh '+$signature)}
        }catch{$displayWatch.Candidate='';$displayWatch.State=$null;$displayWatch.MeasureAt=0L;Add-Content (Join-Path $Root 'display-layout.log') (([DateTime]::UtcNow.ToString('o'))+' Display refresh: '+$_.Exception.Message)}
    }
    $code=$process.ExitCode;$process.Dispose()
    . (Join-Path $Root 'Session-Status.ps1')
    $controllerPath=Join-Path $env:TEMP ('LiteStep-TrayController-'+$controllerId+'.log')
    $controllerLog=if(Test-Path -LiteralPath $controllerPath){(Get-Content -LiteralPath $controllerPath -Tail 2000) -join "`r`n"}else{''}
    $moduleLogPath=Join-Path $env:TEMP ('LiteStep-TraySession-'+$controllerId+'.log')
    if(Test-Path -LiteralPath $moduleLogPath){
        $moduleLog=(Get-Content -LiteralPath $moduleLogPath -Tail 2000) -join "`r`n"
        [IO.File]::WriteAllText((Join-Path $Root 'real-desktop-last-session.log'),$moduleLog)
        # Health and recovery outcomes are emitted by the module/watchdog log,
        # not necessarily by the controller. Include them when classifying the
        # result; an exited controller alone does not prove Explorer recovered.
        $controllerLog+="`r`n"+$moduleLog
    }
    $outcome=Get-RealDesktopOutcome $controllerLog $code
    $outcome | Add-Member -NotePropertyName TimeUtc -NotePropertyValue ([DateTime]::UtcNow.ToString('o'))
    [IO.File]::WriteAllText((Join-Path $Root 'real-desktop-status.json'),($outcome | ConvertTo-Json))
    [IO.File]::WriteAllText((Join-Path $Root 'real-desktop-last-start.log'),$controllerLog)
    $retry=(Test-SuiteSessionRetry $outcome $attempts $controllerLog $code) -and -not $stopRequest.WaitOne(0)
    if($retry){
        ++$attempts;$arguments='--start-quiet'
        Add-Content (Join-Path $Root 'session-recovery.log') (([DateTime]::UtcNow.ToString('o'))+' Component failure recovered to Explorer; restarting saved desktop once.')
    }elseif($outcome.Failed -and -not $stopRequest.WaitOne(0)){throw ($outcome.Message+' Explorer recovery was requested. Details were saved in real-desktop-last-start.log.')}
    }while($retry)
    }finally{if($workspaceWatch.Service){$workspaceWatch.Service.Dispose()};$workspaceRequest.Dispose();if($maintained){$maintenance.ReleaseMutex()};$maintenance.Dispose();$stopRequest.Dispose()}
}catch{
    # An error notice must not hold the session lock while the user is away.
    # Recovery has finished before this notice; allow a new start or update.
    if($locked){$lock.ReleaseMutex();$locked=$false}
    [void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'LiteStep real tray session')
}
finally{
    # Stop means return to Explorer. Do not silently replace real notifications with a sample icon.
    if($locked){$lock.ReleaseMutex()};$lock.Dispose()
}
