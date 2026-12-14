# Launcher overrides are separate from the author's RC files. Windows PowerShell 5.1 compatible.
$TaskbarControlChoices = [ordered]@{
    Position = @('Skin default', 'Top', 'Bottom')
    Width = @('Skin default', '120', '160', '180', '240', '320')
    Height = @('Skin default', '32', '40', '48', '56', '64')
    FontSize = @('Skin default', '10', '11', '12', '13', '14', '16', '18', '20', '24')
    Display = @('Skin default', 'Icons and labels', 'Icons only')
}
function Get-DefaultTaskbarControls {
    $result = @{}
    foreach ($key in $TaskbarControlChoices.Keys) { $result[$key] = 'Skin default' }
    return $result
}
function Assert-TaskbarControls($Settings) {
    foreach ($key in $TaskbarControlChoices.Keys) {
        if (-not ($TaskbarControlChoices[$key] -ccontains $Settings[$key])) { throw "Invalid taskbar setting: $key" }
    }
}
function Read-TaskbarControls([string]$Path, [string]$Skin) {
    $result = Get-DefaultTaskbarControls
    $document=Read-TaskbarControlDocument $Path
    if ($null -ne $document) {
        $entry = $document.PSObject.Properties[$Skin]
        if ($entry) {
            foreach ($key in $TaskbarControlChoices.Keys) {
                $value = $entry.Value.PSObject.Properties[$key]
                if ($value -and ($TaskbarControlChoices[$key] -ccontains [string]$value.Value)) { $result[$key] = [string]$value.Value }
            }
        }
    }
    return $result
}
function Read-TaskbarControlDocument([string]$Path) {
    $found=$false
    foreach($candidate in @($Path,($Path+'.backup'))){
        if(-not(Test-Path -LiteralPath $candidate)){continue};$found=$true
        try{
            $document=[IO.File]::ReadAllText($candidate)|ConvertFrom-Json -ErrorAction Stop
            if($null -eq $document -or $document -isnot [pscustomobject]){throw 'Expected a settings object'}
            return $document
        }catch{continue}
    }
    if($found){throw 'Saved taskbar settings and their backup could not be read. Both files have been preserved.'}
    return $null
}
function Save-TaskbarControls([string]$Path, [string]$Skin, $Settings) {
    Assert-TaskbarControls $Settings
    $Path=[IO.Path]::GetFullPath($Path)
    $sha=[Security.Cryptography.SHA256]::Create()
    try{$id=[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Path.ToUpperInvariant()))).Replace('-','')}finally{$sha.Dispose()}
    $mutex=[Threading.Mutex]::new($false,('Local\LiteStepTaskbarSettings-'+$id));$locked=$false
    $temporary=$Path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try{
        try{$locked=$mutex.WaitOne(5000)}catch [Threading.AbandonedMutexException]{$locked=$true}
        if(-not $locked){throw 'Taskbar settings are busy. Try Apply again.'}
        $document=@{};$existing=Read-TaskbarControlDocument $Path
        if($null -ne $existing){foreach($entry in $existing.PSObject.Properties){$document[$entry.Name]=$entry.Value}}
        $document[$Skin]=$Settings
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
        $bytes=[Text.UTF8Encoding]::new($false).GetBytes(($document|ConvertTo-Json -Depth 5))
        $stream=[IO.File]::Open($temporary,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
        try{$stream.Write($bytes,0,$bytes.Length);$stream.Flush($true)}finally{$stream.Dispose()}
        if(Test-Path -LiteralPath $Path){
            # Keep a valid backup if the primary was damaged and we recovered it.
            $backup=$null
            try{$primary=[IO.File]::ReadAllText($Path)|ConvertFrom-Json -ErrorAction Stop;if($primary -is [pscustomobject]){$backup=$Path+'.backup'}}catch{}
            if($backup){[IO.File]::Replace($temporary,$Path,$backup)}else{[IO.File]::Replace($temporary,$Path,[NullString]::Value)}
        }else{[IO.File]::Move($temporary,$Path)}
    }finally{
        if(Test-Path -LiteralPath $temporary){Remove-Item -LiteralPath $temporary}
        if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()
    }
}
function Get-TaskbarRCValue([string]$Text, [string]$Key, [string]$Fallback) {
    $matches = [regex]::Matches($Text, '(?im)^\s*' + [regex]::Escape($Key) + '[ \t]+([^\r\n;]+)')
    if ($matches.Count -gt 1) { throw "More than one $Key setting exists. Keep a single value before using launcher controls." }
    if ($matches.Count -eq 1) { return $matches[0].Groups[1].Value.Trim() }
    return $Fallback
}
function Get-TaskbarDipValue([string]$Text, [string]$Key, [string]$Fallback) {
    $value = Get-TaskbarRCValue $Text $Key $Fallback
    if ($value -notmatch '^([0-9]+(?:\.[0-9]+)?)dip$') { throw "$Key must use a simple dip value to adjust this layout in the launcher." }
    return [double]::Parse($Matches[1], [System.Globalization.CultureInfo]::InvariantCulture)
}
function Format-TaskbarDip([double]$Value) {
    return $Value.ToString('0.###', [System.Globalization.CultureInfo]::InvariantCulture) + 'dip'
}
function Set-TaskbarRCValue([string]$Text, [string]$Key, [string]$Value) {
    $pattern = '(?im)^[ \t]*' + [regex]::Escape($Key) + '[ \t]+[^\r\n]*'
    $line = $Key + ' ' + $Value
    if ([regex]::IsMatch($Text, $pattern)) { return [regex]::Replace($Text, $pattern, $line) }
    return $Text.TrimEnd() + "`r`n" + $line + "`r`n"
}
function ConvertTo-TaskbarPreviewRC([string]$Text, $Settings) {
    Assert-TaskbarControls $Settings
    $custom = @($TaskbarControlChoices.Keys | Where-Object { $Settings[$_] -ne 'Skin default' })
    if ($custom.Count -eq 0) { return $Text }
    # Imported themes can contain conditional/includes that cannot safely be rewritten as a flat preset.
    if ($Text -match '(?im)^\s*(?:\*?Include|If|Else|EndIf)\b') { throw 'Launcher controls require a standalone skin RC without includes or conditions. Use Skin defaults or Edit skin for this configuration.' }
    $changes = [ordered]@{}
    if ($Settings.Height -ne 'Skin default') {
        $oldBar = Get-TaskbarDipValue $Text 'TaskbarHeight' '48dip'
        $oldButton = Get-TaskbarDipValue $Text 'TaskbarButtonHeight' '36dip'
        $newHeight = [double]$Settings.Height
        if ($oldBar -lt $oldButton) { throw 'The skin button is taller than its taskbar. Correct the skin dimensions first.' }
        $changes.TaskbarButtonHeight = Format-TaskbarDip $newHeight
        $changes.TaskbarHeight = Format-TaskbarDip ($oldBar - $oldButton + $newHeight)
    }
    if ($Settings.Position -eq 'Top') { $changes.TaskbarY = '0' }
    if ($Settings.Position -eq 'Bottom') {
        $barHeight = if ($changes.Contains('TaskbarHeight')) { $changes.TaskbarHeight } else { Format-TaskbarDip (Get-TaskbarDipValue $Text 'TaskbarHeight' '48dip') }
        $changes.TaskbarY = '100%-' + $barHeight
    } elseif ($Settings.Height -ne 'Skin default' -and $Settings.Position -eq 'Skin default') {
        $originalY = Get-TaskbarRCValue $Text 'TaskbarY' '0'
        # Preserve an explicitly bottom-anchored source when changing its height.
        if ($originalY -match '^100%-[0-9.]+dip$') { $changes.TaskbarY = '100%-' + $changes.TaskbarHeight }
    }
    if ($Settings.Width -ne 'Skin default') {
        $changes.TaskbarButtonWidth = $Settings.Width + 'dip'
        $changes.TaskbarButtonMaxWidth = $Settings.Width + 'dip'
    }
    if ($Settings.FontSize -ne 'Skin default') { $changes.TaskbarButtonFontSize = $Settings.FontSize + 'dip' }
    if ($Settings.Display -eq 'Icons only') {
        $icon = Get-TaskbarDipValue $Text 'TaskbarButtonIconSize' '32dip'
        $changes.TaskbarButtonIconX = '50%-' + (Format-TaskbarDip ($icon / 2))
        if ($Settings.Width -eq 'Skin default') {
            $height = if ($changes.Contains('TaskbarButtonHeight')) { $changes.TaskbarButtonHeight } else { Format-TaskbarDip (Get-TaskbarDipValue $Text 'TaskbarButtonHeight' '36dip') }
            $changes.TaskbarButtonWidth = $height
            $changes.TaskbarButtonMaxWidth = $height
        }
        foreach ($state in @('', 'Minimized', 'Flashing', 'MinimizedFlashing', 'Active', 'Hover', 'MinimizedHover', 'ActiveHover', 'FlashingHover', 'MinimizedFlashingHover')) {
            $changes['TaskbarButton' + $state + 'TextColor'] = '0x00000000'
            $changes['TaskbarButton' + $state + 'TextShadowColor'] = '0x00000000'
        }
    }
    foreach ($key in $changes.Keys) {
        # Also reject ambiguous duplicated values instead of relying on parser precedence.
        $null = Get-TaskbarRCValue $Text $key ''
        $Text = Set-TaskbarRCValue $Text $key $changes[$key]
    }
    return $Text
}
