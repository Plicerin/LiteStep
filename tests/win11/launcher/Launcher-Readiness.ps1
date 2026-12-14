# Shared launcher actions. Reports read only; writes never stop/start a desktop.
. "$PSScriptRoot/First-Run.ps1"
. "$PSScriptRoot/Theme-Portability.ps1"
. "$PSScriptRoot/Stability-Report.ps1"
. "$PSScriptRoot/Release-Checklist.ps1"
function Get-LauncherSettingsSignature([string]$Root){
    $lines=@(foreach($name in Get-SuiteSettingNames){$path=Get-SuitePath $Root $name;$hash=if([IO.File]::Exists($path)){(Get-FileHash -LiteralPath $path).Hash}else{'absent'};"${name}:$hash"})
    Get-SettingsByteHash ([Text.Encoding]::UTF8.GetBytes(($lines -join "`n")))
}
function Get-LauncherSetupPlan([string]$Root,[string]$Mode,[bool]$Dock,[bool]$GlassMetrics,[string]$Decoration,[bool]$Notepad,[bool]$Explorer){
    $before=Get-LauncherSettingsSignature $Root
    $plan=Get-SuiteFirstRunPlan $Root $Mode $Dock $GlassMetrics $Decoration $Notepad $Explorer
    $launcher=Get-SuitePath $Root 'launcher-preferences.json'
    if([IO.File]::Exists($launcher)){$old=Get-Content -LiteralPath $launcher -Raw|ConvertFrom-Json -AsHashtable;$plan.Settings['launcher-preferences.json'].StartAtSignIn=$old.StartAtSignIn}
    $modules=Get-SuitePath $Root 'module-preferences.json'
    if([IO.File]::Exists($modules)){$old=Get-Content -LiteralPath $modules -Raw|ConvertFrom-Json -AsHashtable;foreach($key in @('DesktopIcons','MediaControls')){if($old.ContainsKey($key)){$plan.Settings['module-preferences.json'][$key]=$old[$key]}}}
    if((Get-LauncherSettingsSignature $Root) -ne $before){throw 'Settings changed while preparing setup. Review again.'}
    $plan.Summary="Desktop mode: $Mode. Dock: $Dock. GlassMetrics: $GlassMetrics. Decorations: $Decoration (Notepad: $Notepad; Explorer: $Explorer). Existing sign-in, icon and media choices are preserved."
    $plan.Notice='Save changes preferences for the next start. It does not launch a desktop, install Rainmeter, or change Windows startup registration. Return to Windows and stop automatic decorations before saving.'
    $plan|Add-Member NoteProperty SettingsSignature $before
    $plan
}
function Save-LauncherSetupPlan([string]$Root,$Plan){
    Assert-SuiteSettingsWritable $Root
    if(!$Plan.SettingsSignature -or (Get-LauncherSettingsSignature $Root) -ne $Plan.SettingsSignature){throw 'Settings changed since setup review. Review the choices again.'}
    if($Plan.Schema -ne 1 -or $Plan.Settings.Count -ne 3){throw 'Invalid setup plan.'}
    $lp=$Plan.Settings['launcher-preferences.json'];$mp=$Plan.Settings['module-preferences.json'];$dp=$Plan.Settings['decoration-preferences.json']
    $verified=Get-SuiteFirstRunPlan $Root $lp.Mode $mp.Dock $mp.GlassMetrics $dp.Mode $dp.Notepad $dp.Explorer
    if(@($verified.Warnings|Where-Object {$_ -like '*package component is missing*'}).Count){throw 'A selected optional component is missing. Uncheck it or install the complete component before saving.'}
    $files=@(foreach($name in @('launcher-preferences.json','module-preferences.json','decoration-preferences.json')){$bytes=[Text.Encoding]::UTF8.GetBytes(($Plan.Settings[$name]|ConvertTo-Json -Compress));Assert-SettingsContent $name $bytes;@{Name=$name;Sha256=(Get-SettingsByteHash $bytes);Data=[Convert]::ToBase64String($bytes)}})
    $temp=Get-SuitePath $Root ('setup-review-'+[guid]::NewGuid().ToString('N')+'.json')
    try{
        Write-SettingsAtomic $temp ([Text.Encoding]::UTF8.GetBytes((@{Schema=1;CreatedUtc=[DateTime]::UtcNow.ToString('o');Files=$files}|ConvertTo-Json -Depth 6)))
        $review=Get-SuiteSettingsRestorePlan $Root $temp
        if((Get-LauncherSettingsSignature $Root) -ne $Plan.SettingsSignature){throw 'Settings changed since setup review.'}
        $null=Restore-SuiteSettings $Root $temp $review.Fingerprint
    }finally{if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
}
function Get-LauncherStabilitySnapshot([string]$Root){
    $sources=@{};$notes=[Collections.Generic.List[string]]::new()
    foreach($name in @('real-desktop-last-session.log','real-desktop-last-start.log','session-taskbar.log','session-modules.log','session-recovery.log','display-layout.log')){
        $path=Get-SuitePath $Root $name
        if(![IO.File]::Exists($path)){continue}
        try{$stream=[IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
            try{$tail=$stream.Length -gt 262144;if($tail){[void]$stream.Seek(-262144,[IO.SeekOrigin]::End);$notes.Add("${name}: only the last 256 KiB was read.")};$reader=[IO.StreamReader]::new($stream);try{$text=$reader.ReadToEnd()}finally{$reader.Dispose()};if($tail -and $text.Contains("`n")){$text=$text.Substring($text.IndexOf("`n")+1)};$sources[$name]=$text}finally{$stream.Dispose()}
        }catch{$notes.Add("${name}: log could not be read; evidence is incomplete.")}
    }
    $processes=@();$base=[IO.Path]::GetFullPath($Root).TrimEnd('\')+'\'
    foreach($name in @('litestep','popup-module-host','tray-session','SlateDecorations')){
        foreach($p in @(Get-Process -Name $name -ErrorAction SilentlyContinue)){
            try{if(!$p.Path){throw 'Path unavailable'};if($p.Path.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){$processes+=@{Id=$p.Id;ProcessName=$p.ProcessName;StartTime=$p.StartTime.ToUniversalTime().ToString('o')}}}catch{$notes.Add("${name}: process identity unavailable; lifetime omitted.")}
        }
    }
    $report=Get-SuiteStabilityReport $sources $processes ([DateTimeOffset]::UtcNow)
    $report.Warnings=@($report.Warnings)+$notes.ToArray();$report
}
function Get-LauncherReleaseChecklist([string]$Root){
    $path=Get-SuitePath $Root 'release-evidence.json';$evidence=@{}
    if([IO.File]::Exists($path)){if([IO.FileInfo]::new($path).Length -gt 65536){throw 'Release evidence exceeds 64 KiB.'};$evidence=Get-Content -LiteralPath $path -Raw|ConvertFrom-Json -AsHashtable}
    Get-SuiteReleaseChecklist $evidence $Root
}
function Format-LauncherReleaseChecklist($Report){
    $lines=@("Technical readiness  —  $($Report.Technical.Status)",$Report.CleanInstall.Message,
        "Licensing and source delivery  —  $($Report.Licensing.Status)",
        "Public release  —  $(if($Report.ReadyForPublicRelease){'Ready'}else{'On hold'})",'',$Report.Note)
    foreach($group in @('Technical','Licensing')){
        $lines+='';$lines+=if($group -eq 'Technical'){'TECHNICAL CHECKS'}else{'LICENSING AND SOURCE DELIVERY'}
        foreach($item in $Report.Items | Where-Object Group -eq $group){
            $lines+="[$($item.Status)] $($item.Area)"
            $lines+=$item.Requirement
            if($item.Evidence){$lines+=$item.Evidence}
        }
    }
    $lines -join "`r`n"
}
