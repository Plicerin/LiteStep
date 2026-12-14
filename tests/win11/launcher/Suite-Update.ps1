#Requires -Version 7.0
# Local, hash-verified release staging. No network feed or shell-registration writes.
function Get-SuitePath([string]$Root,[string]$Name){
    $name=$Name.Replace('\','/')
    if($name -notmatch '^[A-Za-z0-9][A-Za-z0-9._ /-]*$'){throw "Invalid package path: $Name"}
    foreach($part in $name.Split('/')){
        if(-not $part -or $part -in @('.','..') -or $part -match '[. ]$' -or $part -match '^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\.|$)'){throw "Invalid package path: $Name"}
    }
    $base=[IO.Path]::GetFullPath($Root).TrimEnd('\')+'\'
    $path=[IO.Path]::GetFullPath((Join-Path $base $name))
    if(-not $path.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw 'Package path escapes destination'}
    $check=$path
    while($check -and $check.Length -ge $base.TrimEnd('\').Length){
        if((Test-Path -LiteralPath $check) -and ((Get-Item -LiteralPath $check -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw "Links are not allowed in update paths: $check"}
        $check=Split-Path $check
    }
    return $path
}
function Write-SuiteJson($Value,[string]$Path){
    New-Item -ItemType Directory -Force (Split-Path $Path) | Out-Null
    [IO.File]::WriteAllText($Path+'.tmp',($Value|ConvertTo-Json -Depth 12))
    Move-Item -LiteralPath ($Path+'.tmp') -Destination $Path -Force
}
function Read-SuiteRelease([string]$Directory){
    $manifest=Get-SuitePath $Directory 'SUITE-RELEASE.json'
    $release=[IO.File]::ReadAllText($manifest)|ConvertFrom-Json -AsHashtable
    if($release.schema -ne 1 -or $release.id -notmatch '^[A-Za-z0-9][A-Za-z0-9._-]{0,79}$' -or -not $release.files){throw 'Invalid suite release manifest'}
    $seen=@{}
    foreach($file in $release.files){
        if($file.name.Contains('\')){throw 'Manifest paths must use forward slashes'}
        $path=Get-SuitePath $Directory $file.name
        if($file.name -match '^workspace-profiles/' -or $file.name -match '^setup-review-' -or $file.name -in @('settings-restore-journal.json','first-run-complete.json','STAGING-SETTINGS.json')){throw "Package includes personal workspace/settings state: $($file.name)"}
        if($file.name -match '^(updates|backups|defaults|vwm-preview|theme-library|diagnostics)/' -or $file.name -in @('selected-skin.txt','taskbar-controls.json','taskbar-controls.json.backup','session-theme.rc','desktop-settings.json','run-history.json','suite-installed.json','SUITE-RELEASE.json','launcher-preferences.json','decoration-preferences.json','module-preferences.json','startup-attempt.json')){throw "Package includes user state: $($file.name)"}
        if($seen.ContainsKey($file.name) -or $file.sha256 -notmatch '^[A-Fa-f0-9]{64}$'){throw 'Invalid or duplicate manifest entry'}
        $seen[$file.name]=$true
        if(-not(Test-Path -LiteralPath $path -PathType Leaf) -or (Get-FileHash -LiteralPath $path).Hash -ne $file.sha256){throw "Package checksum mismatch: $($file.name)"}
    }
    foreach($name in @('litestep.exe','lsapi.dll','nCore.dll','nTask.dll','tray-session.exe','desktop-menu-preview/popup-module-host.exe','desktop-menu-preview/session-tray-service.dll','desktop-menu-preview/nPopup-compat.dll','LiteStep-Test.ps1','Suite-Update.ps1','Apply-Suite-Update.ps1')){if(-not $seen.ContainsKey($name)){throw "Incomplete desktop release: $name"}}
    # The executable and its service declaration form one runtime contract.
    # Per-file checksums alone cannot detect an omitted or stale declaration.
    $serviceName='desktop-menu-preview/module-services.json'
    if(-not $seen.ContainsKey($serviceName)){throw "Incomplete desktop release: $serviceName"}
    $services=[IO.File]::ReadAllText((Get-SuitePath $Directory $serviceName))|ConvertFrom-Json
    $hostHash=(Get-FileHash (Get-SuitePath $Directory 'desktop-menu-preview/popup-module-host.exe')).Hash
    if($services.Schema -ne 1 -or $services.HostSha256 -ne $hostHash -or -not $services.Services){throw 'Host service contract mismatch: package the module host with its matching module-services.json.'}
    return $release
}
function Stage-SuiteUpdate([string]$Root,[string]$PackageDirectory){
    $release=Read-SuiteRelease $PackageDirectory
    $id='stage-'+[Guid]::NewGuid().ToString('N')
    $stage=Get-SuitePath $Root "updates/$id"
    New-Item -ItemType Directory -Path $stage | Out-Null
    foreach($file in $release.files){
        $dest=Get-SuitePath $stage $file.name
        New-Item -ItemType Directory -Force (Split-Path $dest)|Out-Null
        Copy-Item -LiteralPath (Get-SuitePath $PackageDirectory $file.name) -Destination $dest
    }
    Copy-Item -LiteralPath (Join-Path $PackageDirectory 'SUITE-RELEASE.json') -Destination $stage
    $null=Read-SuiteRelease $stage
    Write-SuiteJson @{stage=$id;id=$release.id;manifest=(Get-FileHash (Join-Path $stage 'SUITE-RELEASE.json')).Hash} (Get-SuitePath $Root 'updates/pending.json')
    return $release.id
}
function Get-SuitePackageReadiness([string]$Directory){
    # Release-author check, independent of desktop state. Partial local updates
    # still use Read-SuiteRelease; distribution builders require this full check.
    $checks=[Collections.Generic.List[object]]::new()
    function Check($name,$ok,$message){$checks.Add([pscustomobject]@{Check=$name;Passed=[bool]$ok;Message=$message})}
    try{$release=Read-SuiteRelease $Directory;Check 'Release integrity' $true 'Manifest and file hashes match.'}
    catch{Check 'Release integrity' $false $_.Exception.Message;return [pscustomobject]@{Valid=$false;Checks=$checks.ToArray()}}
    $listed=@{};foreach($f in $release.files){$listed[$f.name]=$true}
    $services=Get-Content (Join-Path $Directory 'desktop-menu-preview/module-services.json') -Raw|ConvertFrom-Json
    $known=@('audio-media-v1','primary-bar-v1','bar-layer-v1','native-run-v1','native-shell-v1','live-appearance-v1','popup-brand-v1','recent-programs-v1','native-capture-v1','native-session-v1','icon-arrange-v1','native-notifications-v1','native-volume-v1','native-workspace-selector-v1')
    Check 'Service identifiers' ($services.Services -is [array] -and @($services.Services|Where-Object {$_ -isnot [string] -or $_ -notin $known}).Count -eq 0 -and @($services.Services|Select-Object -Unique).Count -eq @($services.Services).Count) 'Services must be an array of recognized, unique identifiers.'
    $dependencies=@{
        'native-shell-v1'=@('desktop-menu-preview/native-shell-helper.exe')
        'native-run-v1'=@('Module-Support.ps1')
        'native-capture-v1'=@('desktop-menu-preview/native-shell-helper.exe')
        'native-notifications-v1'=@('desktop-menu-preview/native-shell-helper.exe')
        'native-workspace-selector-v1'=@('Native-Workspaces.cs','Workspace-Profiles.ps1','Start-Tray-Session.ps1','Tray-Layout.ps1','Module-Support.ps1')
        'native-volume-v1'=@('desktop-menu-preview/native-shell-helper.exe','Tray-Layout.ps1','Module-Support.ps1')
        'icon-arrange-v1'=@('desktop-menu-preview/nIcon-compat.dll')
    }
    foreach($service in $services.Services){foreach($name in @($dependencies[$service])){if(!$name){continue};Check ("$service dependency") $listed.ContainsKey($name) ("Include $name in the release manifest.")}}
    foreach($group in @(
        @('Launcher-UI.ps1','Launcher-Accessibility.ps1','Launcher-Frame.ps1','Launcher-Frame.cs','SlateLauncherFrame.dll','Launcher-Readiness-UI.ps1'),
        @('Launcher-Readiness-UI.ps1','Launcher-Readiness.ps1','First-Run.ps1','Settings-Backup.ps1','Theme-Portability.ps1','Theme-V1.ps1','Theme-Package.ps1','Stability-Report.ps1','Diagnostic-Timeline.ps1','Release-Checklist.ps1'),
        @('Launcher-Services.ps1','Diagnostic-Timeline.ps1'),
        @('Decoration-Status-UI.ps1','Decoration-Status.ps1','Decoration-Status-Worker.ps1','Decoration-Compatibility.ps1','Decoration-Compatibility.cs','Decoration-Preferences.ps1')
    )){if($listed.ContainsKey($group[0])){foreach($name in $group){Check 'Launcher dependency' $listed.ContainsKey($name) ("Include $name alongside $($group[0]).")}}}
    foreach($module in @('nTray','nPopup','nClock','nIcon')){
        $recordName="desktop-menu-preview/$module-compat-build.json"
        if(!$listed.ContainsKey($recordName)){continue}
        $dllName="desktop-menu-preview/$module-compat.dll"
        try{
            $record=Get-Content (Get-SuitePath $Directory $recordName) -Raw|ConvertFrom-Json
            $valid=$listed.ContainsKey($dllName) -and $record.Platform -eq 'x64' -and $record.SHA256 -match '^[A-Fa-f0-9]{64}$' -and (Get-FileHash (Get-SuitePath $Directory $dllName)).Hash -eq $record.SHA256
            Check ("Build pairing: $module") $valid 'Compatibility build metadata must match its x64 DLL.'
        }catch{Check ("Build pairing: $module") $false $_.Exception.Message}
    }
    foreach($name in @('litestep.exe','lsapi.dll','nCore.dll','nTask.dll','tray-session.exe','desktop-menu-preview/popup-module-host.exe','desktop-menu-preview/session-tray-service.dll','desktop-menu-preview/nPopup-compat.dll','desktop-menu-preview/native-shell-helper.exe')){
        if(!$listed.ContainsKey($name)){continue}
        $stream=$null;$reader=$null
        try{
            $stream=[IO.File]::OpenRead((Get-SuitePath $Directory $name));$reader=[IO.BinaryReader]::new($stream)
            if($stream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5A4D){throw 'Missing DOS/PE header.'}
            $stream.Position=60;$offset=$reader.ReadUInt32()
            if($offset -lt 64 -or $offset -gt $stream.Length-24){throw 'PE header is outside the file.'}
            $stream.Position=$offset
            if($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664){throw 'Expected a native x64 binary.'}
            Check "Architecture: $name" $true 'Native x64 PE header verified; this is not a load test.'
        }catch{Check "Architecture: $name" $false $_.Exception.Message}
        finally{if($reader){$reader.Dispose()}elseif($stream){$stream.Dispose()}}
    }
    [pscustomobject]@{Valid=(@($checks|Where-Object {!$_.Passed}).Count -eq 0);Checks=$checks.ToArray()}
}
function Stage-SuiteArchive([string]$Root,[string]$Archive){
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip=[IO.Compression.ZipFile]::OpenRead($Archive)
    $folder=Get-SuitePath $Root ('updates/import-'+[guid]::NewGuid().ToString('N'))
    try{
        $manifests=@($zip.Entries|Where-Object {$_.FullName -match '(^|/)SUITE-RELEASE\.json$'})
        if($manifests.Count -ne 1){throw 'Choose a LiteStep release ZIP containing one SUITE-RELEASE.json.'}
        $prefix=$manifests[0].FullName.Substring(0,$manifests[0].FullName.Length-'SUITE-RELEASE.json'.Length)
        if($zip.Entries.Count -gt 20000){throw 'Update archive contains too many entries'}
        $seen=@{};$size=0L;$plan=@()
        foreach($entry in $zip.Entries){
            if(-not $entry.FullName.StartsWith($prefix,[StringComparison]::Ordinal) -or $entry.FullName.EndsWith('/')){continue}
            $name=$entry.FullName.Substring($prefix.Length);$dest=Get-SuitePath $folder $name
            if($seen.ContainsKey($dest)){throw 'Update archive contains duplicate paths'};$seen[$dest]=$true
            $size+=$entry.Length;if($size -gt 2GB){throw 'Update archive exceeds the supported size'}
            $plan+=@{Entry=$entry;Path=$dest}
        }
        foreach($item in $plan){[void][IO.Directory]::CreateDirectory((Split-Path $item.Path));$input=$item.Entry.Open();$output=[IO.File]::Open($item.Path,'CreateNew');try{$input.CopyTo($output)}finally{$output.Dispose();$input.Dispose()}}
        return Stage-SuiteUpdate $Root $folder
    }finally{$zip.Dispose()}
}
function Get-SuitePending([string]$Root){
    $path=Get-SuitePath $Root 'updates/pending.json'
    if(-not(Test-Path -LiteralPath $path)){return $null}
    $pending=[IO.File]::ReadAllText($path)|ConvertFrom-Json -AsHashtable
    if($pending.stage -notmatch '^stage-[a-f0-9]{32}$'){throw 'Invalid staged update reference'}
    $stage=Get-SuitePath $Root ('updates/'+$pending.stage)
    if((Get-FileHash (Join-Path $stage 'SUITE-RELEASE.json')).Hash -ne $pending.manifest){throw 'Staged manifest changed'}
    $release=Read-SuiteRelease $stage
    return @{Directory=$stage;Release=$release}
}
function Copy-SuiteUpdateFile([string]$Source,[string]$Destination){
    New-Item -ItemType Directory -Force (Split-Path $Destination)|Out-Null
    Copy-Item -LiteralPath $Source -Destination $Destination -Force
}
function Restore-SuiteJournal([string]$Root,[string]$Backup,[switch]$KeepNewSkinEdits){
    $journal=[IO.File]::ReadAllText((Join-Path $Backup 'journal.json'))|ConvertFrom-Json -AsHashtable
    # Verify all recovery inputs before replacing any installed file.
    foreach($file in $journal.files){
        $null=Get-SuitePath $Root $file.name
        if($file.existed -and (Get-FileHash -LiteralPath (Get-SuitePath $Backup ('files/'+$file.name))).Hash -ne $file.before){throw "Rollback checksum mismatch: $($file.name)"}
    }
    foreach($file in $journal.files){
        $dest=Get-SuitePath $Root $file.name
        if($KeepNewSkinEdits -and $file.name.StartsWith('skins/') -and (Test-Path -LiteralPath $dest) -and (Get-FileHash $dest).Hash -ne $file.after){continue}
        if($file.existed){Copy-Item -LiteralPath (Get-SuitePath $Backup ('files/'+$file.name)) -Destination $dest -Force}
        elseif(Test-Path -LiteralPath $dest){Remove-Item -LiteralPath $dest -Force}
    }
}
function Invoke-SuiteFileUpdate([string]$Root){
    if(Test-Path -LiteralPath (Get-SuitePath $Root 'updates/in-progress.json')){throw 'Recover the interrupted update before installing another build'}
    $pending=Get-SuitePending $Root
    if(-not $pending){throw 'No staged update'}
    $statePath=Get-SuitePath $Root 'suite-installed.json'
    $old=if(Test-Path -LiteralPath $statePath){[IO.File]::ReadAllText($statePath)|ConvertFrom-Json -AsHashtable}else{@{hashes=@{}}}
    $plan=[Collections.Generic.List[object]]::new();$hashes=@{};$preserved=[Collections.Generic.List[string]]::new()
    foreach($file in $pending.Release.files){
        $dest=Get-SuitePath $Root $file.name
        $source=Get-SuitePath $pending.Directory $file.name
        $exists=Test-Path -LiteralPath $dest
        $hash=if($exists){(Get-FileHash $dest).Hash}else{''}
        # RC files are always user-owned. New defaults remain reviewable separately.
        if($file.name.EndsWith('.rc',[StringComparison]::OrdinalIgnoreCase)){
            $plan.Add(@{name=('defaults/'+$file.name);source=$source;after=$file.sha256})
            if($exists){$preserved.Add($file.name);continue}
        }
        if($file.name.StartsWith('skins/') -and $exists -and $hash -ne $file.sha256 -and (-not $old.hashes.ContainsKey($file.name) -or $old.hashes[$file.name] -ne $hash)){
            $preserved.Add($file.name);$plan.Add(@{name=('defaults/'+$file.name);source=$source;after=$file.sha256});continue
        }
        $hashes[$file.name]=$file.sha256
        if($hash -ne $file.sha256){$plan.Add(@{name=$file.name;source=$source;after=$file.sha256})}
    }
    $id='backup-'+[Guid]::NewGuid().ToString('N');$backup=Get-SuitePath $Root "updates/$id"
    New-Item -ItemType Directory -Path $backup | Out-Null
    $state=@{id=$pending.Release.id;hashes=$hashes;preserved=$preserved.ToArray();installedUtc=[DateTime]::UtcNow.ToString('o')}
    Write-SuiteJson $state (Join-Path $backup 'new-state.json')
    $plan.Add(@{name='suite-installed.json';source=(Join-Path $backup 'new-state.json');after=(Get-FileHash (Join-Path $backup 'new-state.json')).Hash})
    foreach($file in $plan){
        $dest=Get-SuitePath $Root $file.name;$file.existed=Test-Path -LiteralPath $dest
        if($file.existed){
            $file.before=(Get-FileHash $dest).Hash
            $saved=Get-SuitePath $backup ('files/'+$file.name)
            Copy-SuiteUpdateFile $dest $saved
            if((Get-FileHash $saved).Hash -ne $file.before){throw "Backup checksum mismatch: $($file.name)"}
        }
    }
    Write-SuiteJson @{files=$plan.ToArray();release=$pending.Release.id} (Join-Path $backup 'journal.json')
    # A journal is durable before the first change; next launch can recover a crash.
    Write-SuiteJson @{backup=$id} (Get-SuitePath $Root 'updates/in-progress.json')
    try{
        foreach($file in $plan){
            $dest=Get-SuitePath $Root $file.name
            Copy-SuiteUpdateFile $file.source $dest
            if((Get-FileHash $dest).Hash -ne $file.after){throw "Installed checksum mismatch: $($file.name)"}
        }
        Write-SuiteJson @{backup=$id;release=$pending.Release.id} (Get-SuitePath $Root 'updates/rollback.json')
        Remove-Item -LiteralPath (Get-SuitePath $Root 'updates/in-progress.json')
        Remove-Item -LiteralPath (Get-SuitePath $Root 'updates/pending.json')
    }catch{
        Restore-SuiteJournal $Root $backup
        Remove-Item -LiteralPath (Get-SuitePath $Root 'updates/in-progress.json') -ErrorAction SilentlyContinue
        throw
    }
    return $state
}
function Restore-SuiteUpdate([string]$Root,[switch]$Interrupted){
    $marker=Get-SuitePath $Root $(if($Interrupted){'updates/in-progress.json'}else{'updates/rollback.json'})
    if(-not(Test-Path -LiteralPath $marker)){throw 'No previous build is available'}
    $record=[IO.File]::ReadAllText($marker)|ConvertFrom-Json -AsHashtable
    if($record.backup -notmatch '^backup-[a-f0-9]{32}$'){throw 'Invalid rollback reference'}
    Restore-SuiteJournal $Root (Get-SuitePath $Root ('updates/'+$record.backup)) -KeepNewSkinEdits:(!$Interrupted)
    Remove-Item -LiteralPath $marker
}
