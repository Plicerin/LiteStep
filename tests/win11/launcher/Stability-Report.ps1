. (Join-Path $PSScriptRoot 'Diagnostic-Timeline.ps1')
function Get-SuiteStabilityReport([Collections.IDictionary]$Sources,[object[]]$Processes,[DateTimeOffset]$ObservedUtc){
    $timeline=Get-SuiteDiagnosticTimeline $Sources;$warnings=[Collections.Generic.List[string]]::new()
    foreach($w in $timeline.Warnings){$warnings.Add($w)}
    $lifetimes=@(foreach($p in $Processes){
        try{
            if($p.ProcessName -notin @('litestep','popup-module-host','tray-session','SlateDecorations')){continue}
            $start=[DateTimeOffset]::Parse([string]$p.StartTime)
            if($start -gt $ObservedUtc -or [int]$p.Id -le 0){throw 'Invalid snapshot time or process ID.'}
            [pscustomobject]@{Process=$p.ProcessName;Id=$p.Id;StartedUtc=$start.UtcDateTime.ToString('o');LifetimeSeconds=[math]::Floor(($ObservedUtc-$start).TotalSeconds)}
        }catch{$warnings.Add('A process snapshot entry had missing or invalid identity/time; its lifetime is unknown.')}
    })
    $core=@($lifetimes|Where-Object Process -in @('litestep','popup-module-host','tray-session'))
    $coreNames=@($core.Process|Select-Object -Unique)
    $boundary=$null
    if($coreNames.Count -eq 3){$boundary=($core|Sort-Object StartedUtc -Descending|Select-Object -First 1).StartedUtc}else{$warnings.Add('The snapshot does not contain all three core process types; current session duration is unknown.')}
    $failureNames=@('Runtime replacement failed','Session health lost','Explorer recovery failed','Component recovery exhausted','Startup failed','Resource check failed')
    $current=@();$historical=@();$future=@()
    foreach($e in $timeline.Timed){if([DateTimeOffset]::Parse($e.Utc) -gt $ObservedUtc){$future+=$e}elseif($boundary -and $e.Utc -ge $boundary){$current+=$e}else{$historical+=$e}}
    if($future.Count){$warnings.Add('Some log events postdate the snapshot and are excluded from its observation window.')}
    $currentFailures=@($current|Where-Object Event -in $failureNames)
    $recovered=@($current|Where-Object Event -eq 'Explorer recovered')
    $triggers=@($current|Where-Object Event -eq 'Recovery triggered')
    [pscustomobject]@{Schema=1;ObservedUtc=$ObservedUtc.UtcDateTime.ToString('o');Processes=$lifetimes;ConcurrentCoreLifetimeSeconds=$(if($boundary){[math]::Floor(($ObservedUtc-[DateTimeOffset]::Parse($boundary)).TotalSeconds)}else{$null});CurrentWindowStartUtc=$boundary;CurrentWindowFailures=$currentFailures;ConfirmedRecoveryAcknowledgements=$recovered;RecoveryTriggers=$triggers;HistoricalOrUnassignedEvents=$historical;UntimedEvents=$timeline.Untimed;PostSnapshotEvents=$future;Warnings=$warnings.ToArray();Note='Process lifetime is not proof of uninterrupted desktop responsiveness. Events in the observation window are not conclusively tied to a session without session IDs. Untimed and older logs are separate. A recovery trigger is not proof Explorer returned; only an explicit restored=1 acknowledgement is counted. Missing events do not prove no crash occurred. Windows Hello is not inferred.'}
}
function Format-SuiteStabilityReport($Report){
    $lines=@('# LiteStep stability observation','',"Snapshot: $($Report.ObservedUtc)",'',$Report.Note,'')
    $duration=if($null -ne $Report.ConcurrentCoreLifetimeSeconds){[TimeSpan]::FromSeconds($Report.ConcurrentCoreLifetimeSeconds).ToString()}else{'Unknown'}
    $lines+=@("Concurrent core process lifetime: $duration",'',"Recorded failure events in this time window: $(@($Report.CurrentWindowFailures).Count)","Explicit successful Explorer recovery acknowledgements: $(@($Report.ConfirmedRecoveryAcknowledgements).Count)","Recovery triggers: $(@($Report.RecoveryTriggers).Count)","Older/unassigned timestamped events: $(@($Report.HistoricalOrUnassignedEvents).Count)","Untimed events (cannot assign to this session): $(@($Report.UntimedEvents).Count)",'','| Process | PID | Started (UTC) | Lifetime (seconds) |','|---|---:|---|---:|')
    foreach($p in $Report.Processes){$lines+="| $($p.Process) | $($p.Id) | $($p.StartedUtc) | $($p.LifetimeSeconds) |"}
    foreach($w in $Report.Warnings){$lines+='';$lines+='Note: '+$w}
    $lines -join "`r`n"
}
