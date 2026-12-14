. (Join-Path $PSScriptRoot 'Decoration-Compatibility.ps1')
. (Join-Path $PSScriptRoot 'Decoration-Preferences.ps1')
function Read-DecorationStatusJson([string]$Path){
    if(![IO.File]::Exists($Path)){return $null}
    if([IO.FileInfo]::new($Path).Length -gt 2MB){throw 'Decoration status file exceeds its size limit.'}
    $text=[IO.File]::ReadAllText($Path)
    if($text.Length -gt 2MB){throw 'Decoration status file exceeds its size limit.'}
    ConvertFrom-Json -InputObject $text -AsHashtable
}
function Test-DecorationPreviousImage($Identity,[string]$Root){
    # Atomic replacement can rename a running image until its process exits.
    # Match only the previous image in the current installation's rollback journal.
    $marker=Read-DecorationStatusJson (Join-Path $Root 'updates/rollback.json')
    if(!$marker -or $marker.backup -notmatch '^backup-[a-f0-9]{32}$'){return $false}
    $folder=Join-Path $Root ('updates/'+$marker.backup)
    $image=Join-Path $folder 'original-SlateDecorations.exe'
    if([IO.Path]::GetFullPath($Identity.ImagePath) -ine [IO.Path]::GetFullPath($image)){return $false}
    $installed=Read-DecorationStatusJson (Join-Path $Root 'suite-installed.json')
    $journal=Read-DecorationStatusJson (Join-Path $folder 'journal.json')
    if(!$installed.id -or $installed.id -ne $marker.release -or $journal.release -ne $installed.id){return $false}
    if([DateTime]::FromFileTimeUtc($Identity.Created) -ge ([DateTime]$installed.installedUtc).ToUniversalTime()){return $false}
    $entry=@($journal.files|Where-Object name -eq 'decorations/SlateDecorations.exe')
    if($entry.Count -ne 1 -or $entry[0].after -ne $installed.hashes['decorations/SlateDecorations.exe']){return $false}
    return $entry[0].before -eq (Get-FileHash -LiteralPath $image -Algorithm SHA256).Hash
}
function Test-DecorationControllerEvidence($Record,$Identity,[string]$Root,[DateTime]$Now=[DateTime]::UtcNow){
    if(!$Record -or $Record.Version -ne 1 -or $Record.Kind -cne 'automatic' -or $Record.State -cnotin @('running','restoring')){return $false}
    try{
        # Recent PowerShell versions decode ISO JSON dates into DateTime. Do not
        # stringify them and lose their UTC kind before checking heartbeat age.
        $stamp=if($Record.Utc -is [DateTime]){$Record.Utc.ToUniversalTime()}else{[DateTime]::Parse($Record.Utc,[Globalization.CultureInfo]::InvariantCulture,[Globalization.DateTimeStyles]::RoundtripKind).ToUniversalTime()}
        if([Math]::Abs(($Now.ToUniversalTime()-$stamp).TotalSeconds) -gt 10){return $false}
        if(!$Identity.Accessible -or $Identity.ProcessId -ne $Record.Pid -or $Identity.Created -le 0 -or $Identity.Created -ne $Record.Created){return $false}
        if([IO.Path]::GetFullPath($Identity.ImagePath) -ine [IO.Path]::GetFullPath((Join-Path $Root 'decorations/SlateDecorations.exe')) -and !(Test-DecorationPreviousImage $Identity $Root)){return $false}
        if([IO.Path]::GetFullPath($Record.Preferences) -ine [IO.Path]::GetFullPath((Join-Path $Root 'decoration-preferences.json'))){return $false}
        return $true
    }catch{return $false}
}
function Read-LauncherDecorationState([string]$Root){
    $state=@{Preferences=$null;Controller=$null;ControllerVerified=$false;Records=@();PackageInstalled=(Test-Path -LiteralPath (Join-Path $Root 'decorations/SlateDecorations.exe'));Note='No current automatic-controller status is available.'}
    try{$state.Preferences=Read-LauncherDecorationPreferences $Root}catch{$state.Note='Saved decoration preferences could not be read. '+$_.Exception.Message}
    try{
        $record=Read-DecorationStatusJson (Join-Path $Root 'decorations/controller-live.json')
        if($record){
            if(!('LiteStep.Staging.WindowMetadata' -as [type])){Add-Type -Path (Join-Path $PSScriptRoot 'Decoration-Compatibility.cs')}
            $identity=[LiteStep.Staging.WindowMetadata]::Identity([int]$record.Pid)
            $state.ControllerVerified=Test-DecorationControllerEvidence $record $identity $Root
            if($state.ControllerVerified){
                $state.Controller=$record
                $state.Records=@(Read-DecorationStatusJson (Join-Path $Root 'decorations/automatic-status.json'))
                if($state.Records.Count -gt 512){throw 'Too many decoration status records.'}
                $state.Note=if($record.State -eq 'restoring'){'Controller is restoring native appearance.'}else{'Automatic controller identity and heartbeat verified.'}
                if(@($state.Records|Where-Object {$_ -and $_.Version -ne 2}).Count){$state.Note+=' Older records lack target identity; their applied claims are not treated as confirmed.'}
            }else{$state.Note='Controller heartbeat is stale, inaccessible or belongs to another session. Old applied claims are ignored.'}
        }
    }catch{$state.ControllerVerified=$false;$state.Records=@();$state.Note='Controller status unavailable: '+$_.Exception.Message}
    return $state
}
function Get-DecorationStatusGuidance([string]$Status,[string]$Reason){
    $code='unknown';$next='Refresh this read-only report to obtain current evidence.'
    switch($Status){
        'Decorated' {$code='applied';$next='No action needed. Visual appearance still needs your judgment.'}
        'Disabled' {$code='disabled';$next='Choose a design and enable this application under Modules if you want decorations.'}
        'Unsupported' {$code='unsupported-app';$next='Keep this application native; no validated adapter is available.'}
        'Preview only' {$code='fixture-only';$next='Use this fixture only to evaluate the frame, not as proof of support for other apps.'}
        'Restoring' {$code='restoring';$next='Wait for cleanup to finish, then Refresh. Do not apply another design during restoration.'}
        'Cleanup needed' {$code='cleanup-pending';$next='Save your work and close the affected application normally before another decoration attempt.'}
        'Module missing' {$code='module-missing';$next='Install a complete LiteStep release before enabling decorations.'}
        'Unconfirmed' {$code='conflicting-evidence';$next='Refresh once. If the mismatch remains, save this report for diagnosis.'}
        'Decoration detected' {$code='surface-only';$next='Refresh to obtain a matching controller report; the design cannot yet be confirmed.'}
        'Waiting' {$code='waiting';$next='Let the application finish opening, then Refresh.'}
        'Not decorated' {$code='not-applied';$next='Refresh after the controller checks the window.'}
    }
    if($Status -in @('Waiting','Not decorated')){
        if($Reason -match 'Multiple.*(share|shared)'){$code='shared-layout';$next='Save work and close extra windows sharing this process or UI thread, then Refresh. Other Explorer processes alone are not a problem.'}
        elseif($Reason -match 'Restore the window'){$code='window-state';$next='Restore this window from minimized or maximized to normal size, then Refresh.'}
        elseif($Reason -match 'No verified active controller'){$code='controller-unavailable';$next='Check saved decoration choices. This report does not start the controller; apply changes during your next planned test.'}
        elseif($Reason -match 'unsupported|not the packaged'){$code='unsupported-layout';$next='Leave the window native. Save this report with the application version if you want support investigated.'}
    }
    [pscustomobject]@{Code=$code;NextStep=$next}
}
function Get-LauncherDecorationReport([object[]]$Windows,$State){
    $metadata=Get-DecorationCompatibilityReport $Windows
    $rows=@(foreach($row in $metadata.Rows){
        $w=@($Windows|Where-Object {$_.Window -eq $row.Window -and $_.ProcessId -eq $row.ProcessId})[0]
        if($w.PSObject.Properties['Visible'] -and !$w.Visible){continue}
        $supported=$row.Profile -in @('Notepad','Explorer')
        $status=switch($row.Status){Candidate{'Not decorated'} Deferred{'Waiting'} Native{if($row.Profile -eq 'None'){'Unsupported'}else{'Not decorated'}} default{$row.Status}}
        $reason=$row.Reason;$evidence='Window metadata';$design=''
        $matches=@($State.Records|Where-Object {$_ -and $_.Version -eq 2 -and $_.Pid -eq $w.ProcessId -and $_.Window -eq $w.Window -and $_.Created -gt 0 -and $_.Created -eq $w.Created -and $_.ControllerPid -eq $State.Controller.Pid -and $_.ControllerCreated -eq $State.Controller.Created -and $_.App -ieq $w.App})
        $record=if($State.ControllerVerified -and $matches.Count -eq 1){$matches[0]}else{$null}
        if($supported -and $record -and ($record.Restoring -or $State.Controller.State -eq 'restoring')){
            $status='Restoring';$reason=if($record.Restoring){$record.Status}else{'The controller is restoring native appearance; cleanup has not yet been confirmed.'};$evidence='Verified controller';
        }elseif($supported -and $record -and $record.CleanupPending -and !$record.Applied -and !$record.Busy){
            $status='Cleanup needed';$reason=$record.Status;$evidence='Verified controller'
        }elseif($supported -and $record -and $record.Applied){
            if($w.CaptionSurface){$status='Decorated';$reason='Controller reports applied and the decoration caption surface is present.';$design=$record.Mode;$evidence='Controller + window surface'}
            else{$status='Unconfirmed';$reason='Controller reports applied, but no decoration caption surface was found. Refresh to check again.';$evidence='Conflicting observations'}
        }elseif($supported -and $w.CaptionSurface){
            $status='Decoration detected';$reason='Decoration caption controls are present, but a matching current applied report is unavailable. The design and complete frame are not confirmed.';$evidence='Window surface only'
        }elseif($supported -and !$State.Preferences){$status='Unknown';$reason='Saved preferences are unreadable. No application was changed.'}
        elseif($supported -and ($State.Preferences.Mode -eq 'Off' -or !$State.Preferences[$row.Profile])){
            $status='Disabled';$reason=if($State.Preferences.Mode -eq 'Off'){'Decorations are Off in saved preferences.'}else{"$($row.Profile) is disabled in saved preferences."};$evidence='Saved preferences'
        }elseif($supported -and !$State.PackageInstalled){$status='Module missing';$reason='The decoration controller is not installed in this launcher package.'}
        elseif($supported -and $record){
            $status=if($record.Status -match '^(Native:|Off)'){'Not decorated'}else{'Waiting'};$reason=$record.Status;$evidence='Verified controller'
        }elseif($supported -and $row.Status -eq 'Candidate'){
            $status='Not decorated';$reason=if($State.ControllerVerified){'Recognized app, but no matching current attachment result is available. Refresh after the controller checks it.'}else{'Recognized app. No verified active controller is available; opening this report does not start one.'}
        }
        $guidance=Get-DecorationStatusGuidance $status $reason
        [pscustomobject]@{Application=$row.Application;ProcessId=$row.ProcessId;Window=$row.Window;Profile=$row.Profile;Status=$status;Design=$design;Reason=$reason;Evidence=$evidence;Supported=$supported;ReasonCode=$guidance.Code;NextStep=$guidance.NextStep}
    })
    [pscustomobject]@{Schema=2;CapturedUtc=[DateTime]::UtcNow.ToString('o');SavedPreferences=$State.Preferences;ControllerNote=$State.Note;Rows=$rows;Note='Read-only snapshot. Decorated means an identity-verified applied report plus a detected caption surface, not a visual-quality check. Refresh after opening or closing apps. Document titles and file contents are not collected.'}
}
