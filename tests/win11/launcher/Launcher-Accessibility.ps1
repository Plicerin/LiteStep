function Get-LauncherErrorHelp([string]$Message){
    $summary='The requested action could not finish.';$next='Review the details below. Export diagnostics from Support if the problem continues.'
    switch -Regex ($Message){
        'matching native Run host|Host service contract mismatch|module-services.json' {$summary='The installed module host and its service information do not match.';$next='Use a complete, validated LiteStep update. Do not bypass the service check.';break}
        'window property error=|window resources|error 8\b' {$summary='Windows could not allocate a required desktop resource.';$next='Leave the current desktop as it is and export diagnostics. This message alone does not establish that a Windows restart is needed.';break}
        'Explorer recovery did not complete' {$summary='Explorer recovery has not been confirmed.';$next='Check whether the Windows taskbar returned before trying another LiteStep start. Export diagnostics from Support.';break}
        'Loaded or locked file|being used by another process' {$summary='An update file is still in use.';$next='Save work and close the application named in the details, then retry the update.';break}
        'Package checksum|Staged manifest changed|Incomplete desktop release' {$summary='The update package did not pass validation.';$next='Choose the complete release package again. Do not bypass its integrity checks.';break}
    }
    [pscustomobject]@{Summary=$summary;NextStep=$next;Details=$Message}
}
function Set-LauncherControlFocus($Control,[bool]$Focused){
    $Control.FlatAppearance.BorderSize=if($Focused){2}else{1}
    $Control.FlatAppearance.BorderColor=if([Windows.Forms.SystemInformation]::HighContrast){[Drawing.SystemColors]::Highlight}elseif($Focused){[Drawing.ColorTranslator]::FromHtml('#B8CBE2')}else{[Drawing.ColorTranslator]::FromHtml('#52657B')}
}
function Initialize-LauncherAccessibility($Control){
    # Visual row order, then left-to-right. Labels do not consume keyboard stops.
    $index=0
    foreach($child in @($Control.Controls|Sort-Object Top,Left)){
        $child.TabIndex=$index++
        if($child -is [Windows.Forms.Label]){$child.TabStop=$false}
        if($child -is [Windows.Forms.Button] -or $child -is [Windows.Forms.CheckBox] -or $child -is [Windows.Forms.RadioButton]){
            if(!$child.AccessibleName){$child.AccessibleName=$child.Text.Replace('&','')}
            $child.Add_TextChanged({param($sender,$args) $sender.AccessibleName=$sender.Text.Replace('&','')})
        }
        if($child -is [Windows.Forms.Button]){
            Set-LauncherControlFocus $child $false
            $child.Add_GotFocus({param($sender,$args) Set-LauncherControlFocus $sender $true})
            $child.Add_LostFocus({param($sender,$args) Set-LauncherControlFocus $sender $false})
        }
        Initialize-LauncherAccessibility $child
    }
}
