# Pure bounded log interpretation. No event subscriptions, hooks or shell actions.
function Get-SuiteDiagnosticTimeline([System.Collections.IDictionary]$Sources){
    $events=[Collections.Generic.List[object]]::new();$warnings=[Collections.Generic.List[string]]::new();$seen=@{}
    foreach($source in @($Sources.Keys|Sort-Object)){
        $text=[string]$Sources[$source]
        if($text.Length -gt 262144){$text=$text.Substring($text.Length-262144);$warnings.Add("${source}: only the last 256 KiB of text was examined.")}
        $number=0
        foreach($line in ($text -split '\r?\n')){
            ++$number;$kind='';$detail='';$stamp=$null
            if($line -match '(?<utc>\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?(?:Z|[+-]\d\d:\d\d))'){
                try{$stamp=[DateTimeOffset]::Parse($Matches.utc,[Globalization.CultureInfo]::InvariantCulture).UtcDateTime.ToString('o')}catch{}
            }
            switch -Regex ($line){
                'Real tray ready; no session time limit' {$kind='Desktop ready';$detail='LiteStep reported a ready desktop.';break}
                'Starting session shell runtime: PID=(\d+)' {$kind='Runtime started';$detail='Windows runtime PID '+$Matches[1];break}
                'Session runtime replacement accepted: oldPid=(\d+) newPid=(\d+)' {$kind='Runtime replaced';$detail="Verified replacement $($Matches[1]) → $($Matches[2]); desktop retained.";break}
                'Session runtime replacement (adoption|verification) failed' {$kind='Runtime replacement failed';$detail='Replacement was not accepted; normal recovery requested.';break}
                'Session health lost:' {$kind='Session health lost';$detail='Module host reported failed session health.';break}
                'Watchdog recovery trigger=([a-z-]+)' {$kind='Recovery triggered';$detail='Watchdog reason: '+$Matches[1];break}
                'Recovery cause=(\d+) restored=([01])' {$kind=if($Matches[2] -eq '1'){'Explorer recovered'}else{'Explorer recovery failed'};$detail='Explicit watchdog acknowledgement; cause '+$Matches[1];break}
                'User return request:' {$kind='Return requested';$detail='A user return/stop request was recorded.';break}
                'Live display refresh.*wake=(\d+)' {$kind='Display resumed';$detail='Display maintenance observed wake generation '+$Matches[1]+'. This does not identify the sign-in method.';break}
                'Component recovery succeeded:' {$kind='Component recovered';$detail='Controller reported successful component recovery.';break}
                'Component recovery exhausted' {$kind='Component recovery exhausted';$detail='The component retry budget was exhausted.';break}
                'Handoff timed out:|Session start failed' {$kind='Startup failed';$detail='Desktop startup did not complete.';break}
                'Session resource preflight failed:.*error=(\d+)' {$kind='Resource check failed';$detail='Windows error '+$Matches[1]+' before module startup.';break}
                'Hang capture saved' {$kind='Hang evidence saved';$detail='The watchdog recorded a successful thread-stack capture.';break}
            }
            if(!$kind){continue}
            # Only timestamped identical events can be deduplicated across logs.
            $key="$stamp|$kind|$detail"
            if($stamp -and $seen.ContainsKey($key)){continue};if($stamp){$seen[$key]=$true}
            $events.Add([pscustomobject]@{Utc=$stamp;Event=$kind;Detail=$detail;Source=[string]$source;Line=$number})
            if($events.Count -ge 2000){$warnings.Add('Event limit reached; report is incomplete.');break}
        }
        if($events.Count -ge 2000){break}
    }
    $timed=@($events|Where-Object Utc|Sort-Object Utc,Source,Line)
    $untimed=@($events|Where-Object {!$_.Utc})
    [pscustomobject]@{Schema=1;Timed=$timed;Untimed=$untimed;Warnings=$warnings.ToArray();Note='UTC times come from log lines, never file modification times. Untimed events retain source order and cannot establish ordering between logs. Absence of an event is not proof it did not occur. Windows Hello and lock/unlock are not inferred from a display wake.'}
}
function Format-SuiteDiagnosticTimeline($Report){
    function Cell($value){([string]$value).Replace('|','\|').Replace("`r",' ').Replace("`n",' ')}
    $lines=[Collections.Generic.List[string]]::new();$lines.Add('# LiteStep diagnostic timeline');$lines.Add('');$lines.Add($Report.Note);$lines.Add('')
    foreach($section in @(@{Title='Timestamped events (UTC)';Events=@($Report.Timed)},@{Title='Events without timestamps (source order)';Events=@($Report.Untimed)})){
        $lines.Add('## '+$section.Title);$lines.Add('')
        if(!$section.Events.Count){$lines.Add('No matching events were found.');$lines.Add('');continue}
        $lines.Add('| Time | Event | Details | Source |');$lines.Add('|---|---|---|---|')
        foreach($e in $section.Events){$time=if($e.Utc){$e.Utc}else{'Unknown'};$lines.Add('| '+(Cell $time)+' | '+(Cell $e.Event)+' | '+(Cell $e.Detail)+' | '+(Cell ($e.Source+':'+$e.Line))+' |')}
        $lines.Add('')
    }
    foreach($warning in $Report.Warnings){$lines.Add('Warning: '+$warning)}
    $lines -join "`r`n"
}
