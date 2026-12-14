# Versioned data-only backups; installed restores require idle suite processes.
. (Join-Path $PSScriptRoot 'Suite-Update.ps1')
function Get-SuiteSettingNames { @('launcher-preferences.json','module-preferences.json','decoration-preferences.json','taskbar-controls.json','desktop-settings.json','selected-skin.txt') }
function Get-SettingsByteHash([byte[]]$Bytes){[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($Bytes))}
function Assert-SettingsContent([string]$Name,[byte[]]$Bytes){
    if($Name -cnotin (Get-SuiteSettingNames) -or $Bytes.Length -gt 262144){throw 'Unsupported settings file or size.'}
    $text=[Text.UTF8Encoding]::new($false,$true).GetString($Bytes).TrimStart([char]0xFEFF)
    if($Name -eq 'selected-skin.txt'){if(!$text.Trim() -or $text.Trim().Length -gt 128 -or $text.Trim() -match '[\r\n\x00\\/:]' -or $text.Trim() -in @('.','..')){throw 'Invalid saved theme name.'};return}
    $data=ConvertFrom-Json -InputObject $text -AsHashtable -Depth 12
    if($data -isnot [Collections.IDictionary] -or $data.Count -gt 128){throw 'Settings must be a bounded JSON object.'}
    if($Name -in @('launcher-preferences.json','module-preferences.json','decoration-preferences.json') -and (($data.schema -isnot [int] -and $data.schema -isnot [long]) -or $data.schema -ne 1)){throw "Unsupported settings schema: $Name"}
    if($Name -eq 'launcher-preferences.json' -and ($data.Mode -cnotin @('Real','Preview') -or $data.StartAtSignIn -isnot [bool])){throw 'Invalid launcher choices.'}
    if($Name -eq 'decoration-preferences.json' -and ($data.Mode -cnotin @('Off','SLATE','EMBER','AERO') -or $data.Notepad -isnot [bool] -or $data.Explorer -isnot [bool])){throw 'Invalid decoration choices.'}
    if($Name -eq 'module-preferences.json'){foreach($key in @('Dock','GlassMetrics','DesktopIcons','MediaControls','WindowDecorations','WindowSkin')){if($data.ContainsKey($key) -and $data[$key] -isnot [bool]){throw "Invalid module choice: $key"}}}
}
function Assert-SettingsSandbox([string]$Root){
    $marker=Get-SuitePath $Root 'STAGING-SETTINGS.json'
    if(!(Test-Path -LiteralPath $marker) -or [IO.FileInfo]::new($marker).Length -gt 1024){throw 'Restore is restricted to an explicitly marked settings sandbox in this staged version.'}
    $m=Get-Content -LiteralPath $marker -Raw|ConvertFrom-Json
    if($m.schema -ne 1 -or $m.settingsSandbox -isnot [bool] -or !$m.settingsSandbox){throw 'Invalid settings sandbox marker.'}
    foreach($name in @('litestep.exe','tray-session.exe','desktop-menu-preview/popup-module-host.exe','decorations/SlateDecorations.exe')){if(Test-Path -LiteralPath (Get-SuitePath $Root $name)){throw 'A settings sandbox must not contain a shell or decoration runtime.'}}
}
function Export-SuiteSettingsBackup([string]$Root,[string]$Destination){
    $files=@(foreach($name in Get-SuiteSettingNames){$path=Get-SuitePath $Root $name;if([IO.File]::Exists($path)){
        if([IO.FileInfo]::new($path).Length -gt 262144){throw "Settings file too large: $name"}
        $bytes=[IO.File]::ReadAllBytes($path);Assert-SettingsContent $name $bytes
        [ordered]@{Name=$name;Sha256=(Get-SettingsByteHash $bytes);Data=[Convert]::ToBase64String($bytes)}
    }})
    if(!$files.Count){throw 'No supported settings were found to back up.'}
    $record=[ordered]@{Schema=1;CreatedUtc=[DateTime]::UtcNow.ToString('o');Files=$files}
    $stream=[IO.File]::Open([IO.Path]::GetFullPath($Destination),[IO.FileMode]::CreateNew)
    try{$writer=[IO.StreamWriter]::new($stream,[Text.UTF8Encoding]::new($false));try{$writer.Write(($record|ConvertTo-Json -Depth 6))}finally{$writer.Dispose()}}finally{$stream.Dispose()}
    $record
}
function Read-SuiteSettingsBackup([string]$Path){
    if([IO.FileInfo]::new($Path).Length -gt 4MB){throw 'Backup exceeds 4 MiB.'}
    $record=Get-Content -LiteralPath $Path -Raw|ConvertFrom-Json -AsHashtable -Depth 12
    if($record -isnot [Collections.IDictionary] -or $record.Schema -ne 1 -or $record.Files -isnot [array] -or $record.Files.Count -notin 1..6 -or @($record.Keys|Where-Object {$_ -cnotin @('Schema','CreatedUtc','Files')}).Count){throw 'Unsupported settings backup format.'}
    $null=[DateTimeOffset]::Parse($record.CreatedUtc);$seen=@{}
    foreach($file in $record.Files){
        if($file -isnot [Collections.IDictionary] -or @($file.Keys|Where-Object {$_ -cnotin @('Name','Sha256','Data')}).Count -or $file.Name -cnotin (Get-SuiteSettingNames) -or $seen.ContainsKey($file.Name) -or $file.Data.Length -gt 349528){throw 'Invalid, duplicate or oversized backup entry.'}
        $seen[$file.Name]=$true;$bytes=[Convert]::FromBase64String($file.Data)
        if($file.Sha256 -notmatch '^[A-Fa-f0-9]{64}$' -or (Get-SettingsByteHash $bytes) -ne $file.Sha256){throw "Backup checksum mismatch: $($file.Name)"}
        Assert-SettingsContent $file.Name $bytes
    }
    $record
}
function Get-SuiteSettingsRestorePlan([string]$Root,[string]$Backup){
    $backupHash=(Get-FileHash -LiteralPath $Backup).Hash
    $record=Read-SuiteSettingsBackup $Backup
    if((Get-FileHash -LiteralPath $Backup).Hash -ne $backupHash){throw 'Backup changed while reading.'}
    $rows=@(foreach($file in $record.Files){
        $path=Get-SuitePath $Root $file.Name;$before=if([IO.File]::Exists($path)){(Get-FileHash -LiteralPath $path).Hash}else{$null}
        $content=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($file.Data)).TrimStart([char]0xFEFF)
        $summary=if($file.Name -eq 'selected-skin.txt'){$content.Trim()}elseif($file.Name -in @('launcher-preferences.json','module-preferences.json','decoration-preferences.json')){($content|ConvertFrom-Json -AsHashtable).GetEnumerator()|Where-Object Key -ne 'schema'|Sort-Object Key|ForEach-Object {"$($_.Key)=$($_.Value)"}}else{'Saved layout/background settings; exact file replacement'}
        [ordered]@{Name=$file.Name;Action=$(if($before -eq $file.Sha256){'Unchanged'}elseif($before){'Replace'}else{'Add'});BeforeHash=$before;AfterHash=$file.Sha256;Bytes=[Convert]::FromBase64String($file.Data).Length;IncomingChoices=($summary -join '; ')}
    })
    $identity=[ordered]@{Root=[IO.Path]::GetFullPath($Root);BackupHash=$backupHash;Rows=$rows}
    $fingerprint=Get-SettingsByteHash ([Text.Encoding]::UTF8.GetBytes(($identity|ConvertTo-Json -Depth 6 -Compress)))
    [pscustomobject]@{Schema=1;Rows=$rows;Fingerprint=$fingerprint;BackupHash=$backupHash;BackupUtc=$record.CreatedUtc;Note='Only the listed files change. Missing backup entries leave current settings alone. Theme files, icons, history, screenshots, startup shortcuts and shell registration are excluded. Restoring saved choices does not start applications or apply a desktop.'}
}
function Write-SettingsAtomic([string]$Path,[byte[]]$Bytes){
    $temp=$Path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try{[IO.File]::WriteAllBytes($temp,$Bytes);if([IO.File]::Exists($Path)){[IO.File]::Replace($temp,$Path,[NullString]::Value)}else{[IO.File]::Move($temp,$Path)}}
    finally{if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
}
function Get-SuiteSettingsActivity([string]$Root){
    $base=[IO.Path]::GetFullPath($Root).TrimEnd('\')+'\'
    $active=[Collections.Generic.List[string]]::new()
    foreach($name in @('litestep','tray-session','popup-module-host','SlateDecorations','WindowDecorationsHost','vwm-test-host')){
        foreach($process in @(Get-Process -Name $name -ErrorAction SilentlyContinue)){
            try{$path=$process.Path;if(!$path){throw 'Process path unavailable'};if($path.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){$active.Add($name)}}
            catch{$active.Add("$name (identity unavailable)")}
        }
    }
    @($active.ToArray()|Select-Object -Unique)
}
function Assert-SuiteSettingsWritable([string]$Root,[switch]$Sandbox){
    if($Sandbox){Assert-SettingsSandbox $Root;return}
    foreach($name in @('LiteStep.ps1','litestep.exe')){if(![IO.File]::Exists((Get-SuitePath $Root $name))){throw 'Choose a complete LiteStep installation for settings restoration.'}}
    if(Test-Path -LiteralPath (Get-SuitePath $Root 'STAGING-ONLY.json')){throw 'This launcher preview cannot write installed settings.'}
    if(Test-Path -LiteralPath (Get-SuitePath $Root 'updates/in-progress.json')){throw 'Finish or recover the interrupted suite update before restoring settings.'}
    $active=@(Get-SuiteSettingsActivity $Root)
    if($active.Count){throw ('Return to Windows and stop automatic decorations before saving setup or restoring settings. Active: '+($active -join ', '))}
}
function Undo-SuiteSettingsRestore([string]$Root,[switch]$Sandbox){
    Assert-SuiteSettingsWritable $Root -Sandbox:$Sandbox;$journalPath=Get-SuitePath $Root 'settings-restore-journal.json'
    if(![IO.File]::Exists($journalPath) -or [IO.FileInfo]::new($journalPath).Length -gt 4MB){throw 'Restore journal missing or too large.'}
    $journal=Get-Content -LiteralPath $journalPath -Raw|ConvertFrom-Json -AsHashtable
    if($journal.Schema -ne 1 -or $journal.Files -isnot [array] -or $journal.Files.Count -gt 6){throw 'Invalid restore journal.'}
    $seen=@{}
    foreach($file in $journal.Files){
        if($file.Name -cnotin (Get-SuiteSettingNames) -or $seen.ContainsKey($file.Name)){throw 'Invalid journal filename.'};$seen[$file.Name]=$true
        if($file.BeforeHash){$bytes=[Convert]::FromBase64String($file.BeforeData);if((Get-SettingsByteHash $bytes) -ne $file.BeforeHash){throw 'Journal backup checksum mismatch.'};Assert-SettingsContent $file.Name $bytes}
        $path=Get-SuitePath $Root $file.Name;$current=if([IO.File]::Exists($path)){(Get-FileHash $path).Hash}else{$null}
        if($current -ne $file.BeforeHash -and $current -ne $file.AfterHash){throw 'Settings changed after restoration began. Journal retained for review.'}
    }
    foreach($file in $journal.Files){Assert-SuiteSettingsWritable $Root -Sandbox:$Sandbox;$path=Get-SuitePath $Root $file.Name;if($file.BeforeHash){Write-SettingsAtomic $path ([Convert]::FromBase64String($file.BeforeData))}elseif([IO.File]::Exists($path)){[IO.File]::Delete($path)}}
    [IO.File]::Delete($journalPath)
}
function Restore-SuiteSettings([string]$Root,[string]$Backup,[string]$ReviewedFingerprint,[switch]$Sandbox){
    Assert-SuiteSettingsWritable $Root -Sandbox:$Sandbox
    $journalPath=Get-SuitePath $Root 'settings-restore-journal.json';if([IO.File]::Exists($journalPath)){throw 'An unfinished settings restore needs recovery first.'}
    $plan=Get-SuiteSettingsRestorePlan $Root $Backup
    if(!$ReviewedFingerprint -or $plan.Fingerprint -cne $ReviewedFingerprint){throw 'Settings or backup changed since review. Review a fresh restore plan.'}
    $record=Read-SuiteSettingsBackup $Backup;$journal=@()
    if((Get-FileHash -LiteralPath $Backup).Hash -ne $plan.BackupHash){throw 'Backup changed after review.'}
    if(!$Sandbox){
        $entry=@($record.Files|Where-Object Name -eq 'launcher-preferences.json')
        if($entry.Count){
            $incoming=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($entry[0].Data)).TrimStart([char]0xFEFF)|ConvertFrom-Json
            $currentPath=Get-SuitePath $Root 'launcher-preferences.json'
            $signIn=if([IO.File]::Exists($currentPath)){(Get-Content -LiteralPath $currentPath -Raw|ConvertFrom-Json).StartAtSignIn}else{$false}
            if($incoming.StartAtSignIn -ne $signIn){throw 'This backup has a different sign-in startup choice. Set that choice on the Desktop tab first, then review the backup again. Restore never edits Windows startup shortcuts.'}
        }
    }
    foreach($row in $plan.Rows|Where-Object Action -ne 'Unchanged'){
        $path=Get-SuitePath $Root $row.Name;$before=if($row.BeforeHash){[IO.File]::ReadAllBytes($path)}else{$null}
        if($before -and (Get-SettingsByteHash $before) -ne $row.BeforeHash){throw 'Settings changed before backup.'}
        $journal+=@{Name=$row.Name;BeforeHash=$row.BeforeHash;BeforeData=$(if($before){[Convert]::ToBase64String($before)}else{''});AfterHash=$row.AfterHash}
    }
    Write-SettingsAtomic $journalPath ([Text.Encoding]::UTF8.GetBytes((@{Schema=1;Files=@($journal)}|ConvertTo-Json -Depth 6)))
    try{
        foreach($row in $journal){
            Assert-SuiteSettingsWritable $Root -Sandbox:$Sandbox
            $path=Get-SuitePath $Root $row.Name;$current=if([IO.File]::Exists($path)){(Get-FileHash $path).Hash}else{$null}
            if($current -ne $row.BeforeHash){throw 'Settings changed during restore.'}
            $file=@($record.Files|Where-Object Name -eq $row.Name)[0];$bytes=[Convert]::FromBase64String($file.Data)
            if((Get-SettingsByteHash $bytes) -ne $row.AfterHash){throw 'Backup entry changed after review.'}
            Write-SettingsAtomic $path $bytes
            if((Get-FileHash -LiteralPath $path).Hash -ne $row.AfterHash){throw 'Restored settings verification failed.'}
        }
        [IO.File]::Delete($journalPath)
    }catch{$failure=$_.Exception.Message;try{Undo-SuiteSettingsRestore $Root -Sandbox:$Sandbox}catch{throw ($failure+' Recovery remains pending: '+$_.Exception.Message)};throw $failure}
    $plan
}
function Restore-StagedSuiteSettings([string]$Root,[string]$Backup,[string]$ReviewedFingerprint){Restore-SuiteSettings $Root $Backup $ReviewedFingerprint -Sandbox}
function Undo-StagedSettingsRestore([string]$Root){Undo-SuiteSettingsRestore $Root -Sandbox}
