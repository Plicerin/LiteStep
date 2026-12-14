function Open-SuiteWindowsSettings([string]$Root,[ValidateSet('Settings','Display')][string]$Page='Settings') {
    # Settings activation currently times out without Explorer in real-session
    # mode. Complete ordinary recovery before dispatching the Settings URI.
    # Preview mode already has Explorer and must not be interrupted.
    if(Test-TraySessionActive $Root){Invoke-DesktopSession Stop $Root}
    $uri=if($Page -eq 'Display'){'ms-settings:display'}else{'ms-settings:'}
    Start-Process $uri -ErrorAction Stop
}
function ConvertTo-SuiteWindowsSettingsMenu([string]$Text,[string]$Root) {
    if(-not(Test-Path -LiteralPath (Join-Path $Root 'Open-WindowsSettings.ps1'))){return $Text}
    # Restore and replace only the suite's own default entry or managed block.
    # Preserve unrelated and user-written commands, including custom Settings ones.
    $original='*Popup "Windows settings" explorer.exe ms-settings:'
    $Text=[regex]::Replace($Text,'(?ms)^; SuiteWindowsSettingsBegin\r?\n.*?^; SuiteWindowsSettingsEnd\r?\n?',($original+"`r`n"))
    $pattern='(?im)^\*Popup "Windows settings" explorer\.exe ms-settings:[ \t]*\r?$'
    $match=[regex]::Match($Text,$pattern)
    if(-not $match.Success){return $Text}
    . (Join-Path $PSScriptRoot 'Module-Support.ps1')
    if((Get-SuiteHostServices $Root) -contains 'native-shell-v1'){
        $block="; SuiteWindowsSettingsBegin`r`n*Popup `"Windows settings`" !DesktopWindowsSettings`r`n; SuiteWindowsSettingsEnd"
        return $Text.Substring(0,$match.Index)+$block+$Text.Substring($match.Index+$match.Length)
    }
    $pwsh=Join-Path $env:ProgramFiles 'PowerShell/7/pwsh.exe'
    $command='"'+$pwsh+'" -NoProfile -STA -WindowStyle Hidden -File "'+(Join-Path $Root 'Open-WindowsSettings.ps1')+'" -Root "'+$Root+'" -Page '
    $block=@('; SuiteWindowsSettingsBegin',
        ('*Popup "Windows settings (returns to Explorer)" '+$command+'Settings'),
        ('*Popup "Display settings (returns to Explorer)" '+$command+'Display'),
        '; SuiteWindowsSettingsEnd') -join "`r`n"
    return $Text.Substring(0,$match.Index)+$block+$Text.Substring($match.Index+$match.Length)
}
