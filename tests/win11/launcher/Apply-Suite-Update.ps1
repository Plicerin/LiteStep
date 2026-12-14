#Requires -Version 7.0
param([Parameter(Mandatory=$true)][string]$Root,[ValidateSet('Install','Rollback','Recover')][string]$Action='Install',[int]$LauncherProcessId=0,[ValidateSet('Stopped','Preview','Real')][string]$Resume='Stopped',[switch]$NoLauncher)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Suite-Update.ps1')
$Root=(Resolve-Path $Root).Path
$lock=[Threading.Mutex]::new($false,'Local\LiteStepSuiteUpdate')
$locked=$false;$installed=$false
try{
    try{$locked=$lock.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(-not $locked){throw 'Another suite update is running'}
    if($LauncherProcessId){
        $parent=Get-Process -Id $LauncherProcessId -ErrorAction SilentlyContinue
        if($parent -and -not $parent.WaitForExit(45000)){throw 'Launcher did not close; no files changed'}
    }
    . (Join-Path $Root 'Desktop-Session.ps1')
    Invoke-DesktopSession Stop $Root
    if(-not (Get-DesktopSession $Root).Stopped){throw 'Desktop is still using the installed files'}
    $sessionLock=[Threading.Mutex]::new($false,'Local\LiteStepTraySessionLauncher')
    try{
        try{$released=$sessionLock.WaitOne(15000)}catch [Threading.AbandonedMutexException]{$released=$true}
        if(-not $released){throw 'The real desktop launcher is still shutting down'}
        $sessionLock.ReleaseMutex()
    }finally{$sessionLock.Dispose()}
    if($Action -eq 'Install'){$null=Invoke-SuiteFileUpdate $Root;$installed=$true}
    else{Restore-SuiteUpdate $Root -Interrupted:($Action -eq 'Recover')}
    if($Resume -eq 'Real'){& (Join-Path $Root 'Start-Tray-Session.ps1') -Root $Root -Start}
    elseif($Resume -eq 'Preview'){
        $config=Join-Path $Root 'launcher-preview.rc'
        if(-not(Test-Path $config)){$config=Join-Path $Root 'step-typography-preview.rc'}
        $null=Invoke-DesktopSession Start $Root $config
    }
    if($Resume -ne 'Stopped'){
        for($i=0;$i -lt 60;$i++){if((Get-DesktopSession $Root).Ready){break};Start-Sleep -Milliseconds 500}
        if(-not (Get-DesktopSession $Root).Ready){throw 'Updated desktop failed to become ready'}
    }
    Write-SuiteJson @{success=$true;action=$Action;time=[DateTime]::UtcNow.ToString('o')} (Get-SuitePath $Root 'updates/result.json')
}catch{
    $message=$_.Exception.Message
    if($installed){
        try{Invoke-DesktopSession Stop $Root;Restore-SuiteUpdate $Root;$message+=' Previous build restored; Explorer is active.'}catch{$message+=' Recovery needs attention: '+$_.Exception.Message}
    }
    Write-SuiteJson @{success=$false;action=$Action;message=$message;time=[DateTime]::UtcNow.ToString('o')} (Get-SuitePath $Root 'updates/result.json')
}finally{
    if($locked){$lock.ReleaseMutex()};$lock.Dispose()
    if($locked -and -not $NoLauncher){
        # This worker can outlive a rollback to a package without the shared helper.
        $info=[Diagnostics.ProcessStartInfo]::new((Get-Command pwsh.exe).Source)
        $info.Arguments='-NoProfile -STA -File "'+(Join-Path $Root $(if(Test-Path (Join-Path $Root 'LiteStep.ps1')){'LiteStep.ps1'}else{'LiteStep-Test.ps1'}))+'"'
        $info.WorkingDirectory=$Root;$info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.WindowStyle='Hidden'
        $child=[Diagnostics.Process]::Start($info);$child.Dispose()
    }
}
