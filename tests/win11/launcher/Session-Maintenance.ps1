# Background session maintenance; independent of the settings launcher window.
. (Join-Path $PSScriptRoot 'Display-Layout.ps1')
. (Join-Path $PSScriptRoot 'Live-Appearance.ps1')
# Only the background supervisor caches discovery. A mutation always performs
# the independent fresh check in Invoke-SuiteDisplayMaintenance below.
function Test-SuiteCachedSession($State) {
    if(!$State.Ready -or $State.Generated -or $State.Modules.Count -ne 1 -or $State.Taskbar.Count -ne 1){return $false}
    try{
        if($State.Taskbar[0].HasExited -or $State.Modules[0].HasExited){return $false}
        if(![LiteStepSessionNative]::IsCurrent($State.TaskWindow,$State.Taskbar[0].Id,'LSnPane',$false)){return $false}
        if(![LiteStepSessionNative]::IsCurrent($State.ModuleWindow,$State.Modules[0].Id,'LiteStepOriginalPopupTest',$true)){return $false}
        if($State.VWM.Count){
            if($State.VWM.Count -ne 1 -or $State.VWM[0].HasExited){return $false}
            return [LiteStepSessionNative]::IsCurrent($State.VWMWindow,$State.VWM[0].Id,'LiteStepVWMPreview',$true)
        }
        return $true
    }catch{return $false}
}
function Get-SuiteMaintenanceSession([string]$Root,$Watch,[long]$Now){
    if($Watch.State -and $Now -lt $Watch.DiscoverAt -and (Test-SuiteCachedSession $Watch.State)){return $Watch.State}
    $Watch.State=Get-DesktopSession $Root
    $Watch.DiscoverAt=$Now+15000L
    $Watch.MeasureAt=0L
    return $Watch.State
}
function Get-SuiteMaintenanceSignature($Watch,$State,[long]$Now){
    $wake=0L;$display=0L
    if($State.ModuleWindow -ne [IntPtr]::Zero){
        $wake=[LiteStepSessionNative]::GetProp($State.ModuleWindow,'LiteStep.ResumeGeneration').ToInt64()
        $display=[LiteStepSessionNative]::GetProp($State.ModuleWindow,'LiteStep.DisplayGeneration').ToInt64()
    }
    # Notifications trigger a fresh inventory. Fall back to polling if a driver
    # omits an event. Never reuse a measurement during debounce or retry.
    if(!$Watch.Inventory -or $Watch.Candidate -or $Watch.Failed -or $Now -ge $Watch.MeasureAt -or
       $wake -ne $Watch.Wake -or $display -ne $Watch.Display){
        $Watch.Inventory=Get-SuiteDisplaySignature
        $Watch.Wake=$wake;$Watch.Display=$display;$Watch.MeasureAt=$Now+5000L
    }
    return $Watch.Inventory+';wake='+$wake
}
function Invoke-SuiteDisplayMaintenance([string]$Root,[string]$Config,$Watch,$State,[string]$Signature,[long]$Now) {
    $key=Get-SuiteDisplaySessionKey $State $true
    if(-not (Test-SuiteDisplayRefresh $Watch $Signature $key $Now)){return $false}
    # Recheck immediately before mutation. User Stop and process replacement win.
    $current=Get-DesktopSession $Root
    if(-not (Test-TraySessionActive $Root) -or (Get-SuiteDisplaySessionKey $current $true) -ne $key){return $false}
    # A later Apply can replace the launcher's original config. Recompile the
    # last successfully applied source, not a stale snapshot from session start.
    $saved=Join-Path $Root 'session-theme.rc'
    if(Test-Path -LiteralPath $saved){$Config=$saved}
    $null=Invoke-SuiteLiveAppearance $Root $Config
    $Watch.Applied=$Signature;$Watch.Candidate='';$Watch.Failed=''
    $Watch.Attempts=0;$Watch.RetryAt=0L
    return $true
}
function Test-SuiteSessionRetry($Outcome,[int]$Attempts,[string]$Log,[int]$ExitCode) {
    # A startup failure or explicit Stop must never start another desktop.
      # Require the recovery acknowledgement as well as the controller exit.
    $abnormal=$false
    foreach($exit in [regex]::Matches($Log,'Suite process exit: task=(\d+) modules=(\d+)')){
        foreach($group in @(1,2)){if([uint64]$exit.Groups[$group].Value -notin @(0,259)){$abnormal=$true}}
    }
      return $Attempts -eq 0 -and $ExitCode -eq 0 -and $Outcome.Recovery -eq '1' -and $Outcome.ReachedReady -and $Outcome.Failed -and $abnormal -and $Log -notmatch 'User return request:|Component recovery exhausted'
}
function Test-SuiteDisplaySupervisorActive {
    $mutex=New-Object Threading.Mutex($false,'Local\LiteStepSessionMaintenance')
    try{try{$free=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$free=$true};if($free){$mutex.ReleaseMutex()};return -not $free}finally{$mutex.Dispose()}
}
