# Data-only first-run planning. Saving is sandbox-only and never starts a shell.
. (Join-Path $PSScriptRoot 'Settings-Backup.ps1')
function Test-SuiteFirstRunNeeded([string]$Root){
    foreach($name in @('first-run-complete.json','launcher-preferences.json','module-preferences.json','selected-skin.txt')){if(Test-Path -LiteralPath (Get-SuitePath $Root $name)){return $false}}
    return $true
}
function Get-SuiteFirstRunPlan([string]$PackageRoot,[ValidateSet('Preview','Real')][string]$Mode='Preview',[bool]$Dock=$false,[bool]$GlassMetrics=$false,[ValidateSet('Off','SLATE','EMBER','AERO')][string]$Decoration='Off',[bool]$Notepad=$true,[bool]$Explorer=$true){
    $warnings=[Collections.Generic.List[string]]::new()
    $requirements=@{}
    if($Dock){$requirements.Dock=@('dock/Obsidian_SLATE_Dock_4.1.rmskin')}
    if($GlassMetrics){$requirements.GlassMetrics=@('GlassMetrics.exe','GlassMetrics.dll')}
    if($Decoration -ne 'Off'){$requirements.Decorations=@('decorations/SlateDecorations.exe')}
    foreach($key in $requirements.Keys){foreach($file in $requirements[$key]){if(!(Test-Path -LiteralPath (Get-SuitePath $PackageRoot $file))){$warnings.Add("${key}: package component is missing: $file")}}}
    if($Dock){$warnings.Add('The dock requires Rainmeter; this review does not install or start Rainmeter.')}
    if($Decoration -ne 'Off' -and !$Notepad -and !$Explorer){$warnings.Add('A decoration design is selected, but both supported applications are disabled.')}
    $settings=[ordered]@{
        'launcher-preferences.json'=@{schema=1;Mode=$Mode;StartAtSignIn=$false}
        'module-preferences.json'=@{schema=1;Dock=$Dock;GlassMetrics=$GlassMetrics;DesktopIcons=$true;MediaControls=$true}
        'decoration-preferences.json'=@{schema=1;Mode=$Decoration;Notepad=$Notepad;Explorer=$Explorer}
    }
    [pscustomobject]@{Schema=1;Mode=$Mode;Settings=$settings;Warnings=$warnings.ToArray();Summary="Start choice: $Mode. Dock: $Dock. GlassMetrics: $GlassMetrics. Decorations: $Decoration (Notepad: $Notepad; Explorer: $Explorer). Sign-in startup: off.";Notice='Saving records choices only. Preview keeps Explorer running. Real desktop replaces Explorer for the session when explicitly started. No programs start during this staged setup.'}
}
function Save-StagedFirstRunPlan([string]$Root,$Plan){
    Assert-SettingsSandbox $Root
    if($Plan.Schema -ne 1 -or $Plan.Settings.Count -ne 3){throw 'Invalid first-run plan.'}
    $files=@(foreach($name in @('launcher-preferences.json','module-preferences.json','decoration-preferences.json')){
        if(!$Plan.Settings.Contains($name)){throw 'Missing first-run setting.'}
        $bytes=[Text.Encoding]::UTF8.GetBytes(($Plan.Settings[$name]|ConvertTo-Json -Compress));Assert-SettingsContent $name $bytes
        @{Name=$name;Sha256=(Get-SettingsByteHash $bytes);Data=[Convert]::ToBase64String($bytes)}
    })
    $backup=Join-Path $Root ('first-run-'+[guid]::NewGuid().ToString('N')+'.json')
    try{
        Write-SettingsAtomic $backup ([Text.Encoding]::UTF8.GetBytes((@{Schema=1;CreatedUtc=[DateTime]::UtcNow.ToString('o');Files=$files}|ConvertTo-Json -Depth 6)))
        $review=Get-SuiteSettingsRestorePlan $Root $backup
        $null=Restore-StagedSuiteSettings $Root $backup $review.Fingerprint
    }finally{if([IO.File]::Exists($backup)){[IO.File]::Delete($backup)}}
    Write-SettingsAtomic (Join-Path $Root 'first-run-complete.json') ([Text.Encoding]::UTF8.GetBytes('{"schema":1,"staged":true}'))
}
