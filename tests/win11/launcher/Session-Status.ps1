# Recovery can succeed after startup failed; report the two outcomes separately.
function Get-RealDesktopOutcome([string]$Log,[int]$ExitCode) {
    $ready=$Log -match 'Real tray ready; no session time limit';$message=''
    $recoveries=[regex]::Matches($Log,'Recovery cause=\d+ restored=([01])')
    $recovery=if($recoveries.Count){$recoveries[$recoveries.Count-1].Groups[1].Value}else{'unknown'}
    if($recovery -eq '0'){$message='Explorer recovery did not complete. A shell runtime or desktop owner may still be blocking the handoff. See real-desktop-last-session.log.'}
    elseif($Log -match 'Session resource preflight failed: window property error=(\d+)'){$message='Windows could not allocate a required window property (error '+$Matches[1]+'). LiteStep stopped before loading its modules; Explorer remains running.'}
    elseif($ExitCode -eq 152){$message='Windows could not allocate the window resources required to start LiteStep. Startup stopped before loading modules; Explorer remains running.'}
    elseif($Log -match 'Handoff timed out: taskbar not visible'){$message='LiteStep could not show its taskbar during startup.'}
    elseif($Log -match 'Handoff timed out: Explorer release'){$message='Explorer did not release the desktop before the startup timeout.'}
    elseif($Log -match 'Handoff timed out: module host'){$message='The desktop modules did not finish starting.'}
    elseif($Log -match 'Handoff failed: Explorer notification'){$message='Explorer notification routing changed during the desktop handoff.'}
    elseif($Log -match 'Watchdog recovery trigger=heartbeat-timeout'){$message='The LiteStep session controller stopped responding. See operation and resource diagnostics in real-desktop-last-session.log.'}
    elseif($Log -match 'Watchdog recovery trigger=controller-exited'){$message='The LiteStep session controller exited. See real-desktop-last-session.log.'}
    elseif($Log -match 'Session health lost:.*runtimePid=0'){$message='The Windows shell runtime exited. LiteStep ended the desktop session; see real-desktop-last-session.log.'}
    elseif($Log -match 'Component recovery exhausted'){$message='A desktop component could not be restored. Explorer recovery was requested.'}
    elseif($Log -match 'Suite process exit:'){$message='A LiteStep desktop component stopped unexpectedly.'}
    elseif($Log -match 'Session taskbar window did not return'){$message='The taskbar did not return after refreshing.'}
    elseif($Log -match 'Session start failed|Minimized-window setup failed|Session work-area (setup|update) failed'){$message='LiteStep could not complete the desktop handoff.'}
    elseif($ExitCode){$message='The desktop session ended with code '+$ExitCode+'.'}
    elseif(-not $ready -and $Log -notmatch 'User return request:'){$message='LiteStep startup did not complete.'}
    if($message -and $recovery -eq '1'){$message+=' Explorer recovery completed.'}
    return [pscustomobject]@{ReachedReady=$ready;Failed=[bool]$message;Message=$message;Recovery=$recovery}
}
