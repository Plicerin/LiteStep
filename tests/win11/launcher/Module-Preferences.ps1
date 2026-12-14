# User choices override theme defaults without editing the author's theme.
function Read-SuiteModulePreferences([string]$Root) {
    $result=@{};$path=Join-Path $Root 'module-preferences.json'
    # Bundled desktop companions start by default. An explicit user override
    # below wins across themes; absent optional components are not required.
    if((Test-Path (Join-Path $Root 'GlassMetrics.dll')) -and (Test-Path (Join-Path $Root 'GlassMetrics.exe'))){$result.GlassMetrics=$true}
    if(Test-Path (Join-Path $Root 'dock/Obsidian_SLATE_Dock_4.1.rmskin')){$result.Dock=$true}
    if(Test-Path -LiteralPath $path){
        $data=[IO.File]::ReadAllText($path)|ConvertFrom-Json
        if($data.schema -ne 1){throw 'Unsupported module preferences'}
        foreach($key in @('Dock','GlassMetrics','DesktopIcons','MediaControls')){
            if($data.PSObject.Properties.Name -contains $key){if($data.$key -isnot [bool]){throw "Invalid module preference: $key"};$result[$key]=$data.$key}
        }
    }
    return $result
}
function ConvertTo-SuiteModuleTaskbar([string]$Text,$Preferences) {
    . (Join-Path $PSScriptRoot 'Decoration-Preferences.ps1')
    $Text=Remove-RetiredDecorationSettings $Text
    if($Preferences.ContainsKey('GlassMetrics')){
        $Text=[regex]::Replace($Text,'(?im)^LoadModule\s+"?GlassMetrics\.dll"?\s*\r?\n?','')
        $Text=Set-TaskbarRCValue $Text 'GlassMetricsEnabled' ([string]$Preferences.GlassMetrics).ToLowerInvariant()
        if($Preferences.GlassMetrics){$Text=$Text.TrimEnd()+"`r`n"+'LoadModule "GlassMetrics.dll"'+"`r`n"}
    }
    if($Preferences.ContainsKey('MediaControls')){$Text=Set-TaskbarRCValue $Text 'MediaControls' ([string]$Preferences.MediaControls).ToLowerInvariant()}
    return $Text
}
function ConvertTo-SuiteModuleCompanions([string]$Text,$Preferences) {
    if($Preferences.ContainsKey('DesktopIcons')){$Text=Set-TaskbarRCValue $Text 'DesktopPreviewIcon' ([string]$Preferences.DesktopIcons).ToLowerInvariant()}
    return $Text
}

