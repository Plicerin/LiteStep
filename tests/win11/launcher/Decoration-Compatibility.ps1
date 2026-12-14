# Metadata only. This file never installs hooks, sends input, or starts an adapter.
function Get-DecorationCompatibilityReport([object[]]$Windows) {
    $rows=@(foreach($w in $Windows){
        $profile='None';$status='Native';$reason='No validated adapter for this window. Its appearance stays native.'
        if(!$w.Accessible){$status='Unknown';$reason='Process identity is inaccessible or the window has closed. No compatibility claim can be made.'}
        elseif($w.ClassName -eq 'LiteStepStandardFrameFixture.1'){
            $profile='Standard Win32 fixture';$status='Preview only';$reason='The isolated standard-frame preview supports this disposable fixture, not arbitrary Win32 apps.'
        }elseif($w.App -eq 'Notepad' -and $w.ClassName -eq 'Notepad'){
            $profile='Notepad'
            if($w.ImagePath -notmatch '[\\/]Microsoft\.WindowsNotepad_[^\\/]+[\\/]Notepad[\\/]Notepad\.exe$'){
                $reason='This is not the packaged Windows 11 Notepad profile.'
            }elseif(@($Windows|Where-Object {$_.ProcessId -eq $w.ProcessId -and $_.ClassName -eq 'Notepad'}).Count -gt 1){
                $reason='Multiple Notepad windows share this process; the adapter requires one supported window.'
            }else{$status='Candidate';$reason='Recognized packaged Notepad. Runtime layout, access and adapter readiness still need the controller probe.'}
        }elseif($w.App -eq 'explorer' -and $w.ClassName -eq 'CabinetWClass'){
            $profile='Explorer'
            if(@($Windows|Where-Object {$_.ProcessId -eq $w.ProcessId -and $_.ThreadId -eq $w.ThreadId -and $_.ClassName -eq 'CabinetWClass'}).Count -gt 1){
                $reason='Multiple folder windows share this UI thread. They stay native to protect shared tab controls.'
            }else{$status='Candidate';$reason='Recognized folder window. Other Explorer processes alone do not block it; runtime layout and access still require a probe.'}
        }
        if($status -eq 'Candidate' -and ($w.Minimized -or $w.Maximized)){$status='Deferred';$reason='Restore the window to its normal size before the initial compatibility probe.'}
        [pscustomobject]@{Application=$w.App;ProcessId=$w.ProcessId;Window=$w.Window;Profile=$profile;Status=$status;Reason=$reason}
    })
    [pscustomobject]@{Schema=1;CapturedUtc=[DateTime]::UtcNow.ToString('o');Rows=$rows;Note='Read-only metadata screening, not an attachment test. Candidate does not mean currently decorated. Window titles and document paths are not collected.'}
}
function Read-DecorationWindowMetadata {
    if(!('LiteStep.Staging.WindowMetadata' -as [type])){Add-Type -Path (Join-Path $PSScriptRoot 'Decoration-Compatibility.cs')}
    [LiteStep.Staging.WindowMetadata]::Read()
}
