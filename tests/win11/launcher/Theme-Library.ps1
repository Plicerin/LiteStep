# General theme intake and inspection. Imported content is data, never shell code.
. (Join-Path $PSScriptRoot 'Module-Support.ps1')
function Initialize-ThemeReader {
    if(-not ('LiteStepTheme.Reader' -as [type])){Add-Type -Path (Join-Path $PSScriptRoot 'Theme-Reader.cs')}
}
function Get-ThemeContainedPath([string]$Root,[string]$Relative) {
    if(-not $Relative -or [IO.Path]::IsPathRooted($Relative) -or $Relative.Contains(':')){throw 'Theme path must be relative.'}
    $parts=$Relative.Replace('\','/').TrimEnd('/').Split('/')
    foreach($part in $parts){
        if(-not $part -or $part -in @('.','..') -or $part -match '[. ]$|[<>:"|?*\x00-\x1F]' -or $part -match '^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\.|$)'){throw "Invalid archive path: $Relative"}
    }
    $base=[IO.Path]::GetFullPath($Root).TrimEnd('\','/')+'\'
    $path=[IO.Path]::GetFullPath((Join-Path $base ($parts -join '\')))
    if(-not $path.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw 'Theme path escapes its folder.'}
    $check=$path
    while($check -and $check.Length -ge $base.TrimEnd('\').Length){
        if(([IO.File]::Exists($check) -or [IO.Directory]::Exists($check)) -and ([IO.File]::GetAttributes($check) -band [IO.FileAttributes]::ReparsePoint)){throw 'Linked theme paths are not supported.'}
        $check=[IO.Path]::GetDirectoryName($check)
    }
    return $path
}
function Import-SuiteThemeArchive([string]$Archive,[string]$Library) {
    Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
    $Archive=(Resolve-Path -LiteralPath $Archive).Path
    if([IO.Path]::GetExtension($Archive) -notin @('.zip','.lsz')){throw 'Choose a ZIP or LSZ theme archive.'}
    if((Get-Item -LiteralPath $Archive).Length -gt 256MB){throw 'Theme archive exceeds 256 MB.'}
    $hash=(Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash
    $id='theme-'+$hash.Substring(0,24).ToLowerInvariant()
    $destination=Get-ThemeContainedPath $Library $id
    if(Test-Path -LiteralPath $destination){
        $existing=Read-SuiteThemeImport $Library $id
        if($existing.Sha256 -ne $hash){throw 'Theme identifier collision.'}
        return $existing
    }
    $source=Join-Path $destination 'source'
    $zip=[IO.Compression.ZipFile]::OpenRead($Archive)
    $created=$false
    try{
        if($zip.Entries.Count -gt 10000){throw 'Theme archive has too many entries.'}
        $seen=@{};$files=[Collections.Generic.List[object]]::new();[long]$total=0
        # Validate the whole archive before creating any extraction files.
        foreach($entry in $zip.Entries){
            $relative=$entry.FullName.Replace('\','/').TrimEnd('/')
            $path=Get-ThemeContainedPath $source $relative
            if($seen.ContainsKey($relative)){throw "Duplicate archive path: $relative"}
            if((($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000){throw 'Archive contains a symbolic link.'}
            $total+=$entry.Length
            if($entry.Length -gt 64MB -or $total -gt 256MB){throw 'Expanded theme archive exceeds the import limit.'}
            $directory=$entry.FullName.EndsWith('/') -or $entry.FullName.EndsWith('\')
            $seen[$relative]=$directory
            if(-not $directory){$files.Add([pscustomobject]@{Entry=$entry;Relative=$relative;Path=$path})}
        }
        if(-not $files.Count){throw 'Theme archive contains no files.'}
        foreach($file in $files){
            $parent=$file.Relative
            while($parent.Contains('/')){$parent=$parent.Substring(0,$parent.LastIndexOf('/'));if($seen.ContainsKey($parent) -and -not $seen[$parent]){throw 'Archive path is both a file and a directory.'}}
        }
        New-Item -ItemType Directory -Path $destination | Out-Null;$created=$true
        [long]$written=0;$buffer=[byte[]]::new(65536)
        foreach($file in $files){
            New-Item -ItemType Directory -Force (Split-Path $file.Path) | Out-Null
            $input=$file.Entry.Open();$output=[IO.File]::Open($file.Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
            try{
                [long]$fileBytes=0
                while(($count=$input.Read($buffer,0,$buffer.Length)) -gt 0){
                    $fileBytes+=$count;$written+=$count
                    if($fileBytes -gt $file.Entry.Length -or $fileBytes -gt 64MB -or $written -gt 256MB){throw 'Expanded theme data exceeds the declared size or import limit.'}
                    $output.Write($buffer,0,$count)
                }
                if($fileBytes -ne $file.Entry.Length){throw 'Archive entry size does not match its data.'}
            }finally{$input.Dispose();$output.Dispose()}
        }
        $manifestFiles=@($files | ForEach-Object {[ordered]@{path=$_.Relative;sha256=(Get-FileHash -LiteralPath $_.Path -Algorithm SHA256).Hash}})
        # Root candidates are explicit choices; never infer an entry from file order.
        $candidates=@($files | Where-Object {[IO.Path]::GetFileName($_.Relative) -in @('theme.rc','step.rc')} | ForEach-Object {$_.Relative})
        $record=[ordered]@{schema=1;id=$id;archiveName=[IO.Path]::GetFileName($Archive);sha256=$hash;entries=$candidates;files=$manifestFiles;importedUtc=[DateTime]::UtcNow.ToString('o')}
        [IO.File]::WriteAllText((Join-Path $destination 'import.json'),($record | ConvertTo-Json -Depth 8))
    }catch{
        # Only this new, validated import directory can be rolled back. Never
        # remove a pre-existing library entry or a computed unverified path.
        if($created -and (Get-ThemeContainedPath $Library $id) -eq $destination){Remove-Item -LiteralPath $destination -Recurse -Force}
        throw
    }finally{$zip.Dispose()}
    return Read-SuiteThemeImport $Library $id
}
function Read-SuiteThemeImport([string]$Library,[string]$Id) {
    if($Id -notmatch '^theme-[a-f0-9]{24}$'){throw 'Invalid theme identifier.'}
    $directory=Get-ThemeContainedPath $Library $Id
    $manifest=Get-ThemeContainedPath $directory 'import.json'
    $data=[IO.File]::ReadAllText($manifest) | ConvertFrom-Json
    if($data.schema -ne 1 -or $data.id -ne $Id -or $data.sha256 -notmatch '^[A-Fa-f0-9]{64}$'){throw 'Invalid theme import record.'}
    $source=Get-ThemeContainedPath $directory 'source';$seen=@{}
    $pending=[Collections.Generic.Queue[string]]::new();$pending.Enqueue($source);$actual=[Collections.Generic.List[string]]::new()
    while($pending.Count){
        $folder=$pending.Dequeue()
        foreach($child in [IO.Directory]::GetFileSystemEntries($folder)){
            $attributes=[IO.File]::GetAttributes($child)
            if($attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Imported theme contains a linked path.'}
            if($attributes -band [IO.FileAttributes]::Directory){$pending.Enqueue($child)}else{$actual.Add($child)}
            if($actual.Count+$pending.Count -gt 10000){throw 'Imported theme exceeds the file limit.'}
        }
    }
    if($actual.Count -ne @($data.files).Count){throw 'Files were added to or removed from the imported theme.'}
    foreach($file in $data.files){
        if($seen.ContainsKey([string]$file.path)){throw 'Duplicate imported file record.'};$seen[[string]$file.path]=$true
        $path=Get-ThemeContainedPath $source $file.path
        if($file.sha256 -notmatch '^[A-Fa-f0-9]{64}$' -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $file.sha256){throw "Imported theme file changed: $($file.path). Reimport an edited archive as a new version."}
    }
    foreach($entry in $data.entries){if(-not $seen.ContainsKey([string]$entry)){throw 'Entry is absent from the file manifest.'}}
    return [pscustomobject]@{Id=$Id;Directory=$directory;Source=$source;Name=$data.archiveName;Sha256=$data.sha256;Entries=@($data.entries);Files=@($data.files)}
}
function Get-SuiteThemeLibrary([string]$Library) {
    if(-not(Test-Path -LiteralPath $Library)){return}
    foreach($folder in Get-ChildItem -LiteralPath $Library -Directory){
        if($folder.Name -match '^theme-[a-f0-9]{24}$'){
            try{Read-SuiteThemeImport $Library $folder.Name}catch{[pscustomobject]@{Id=$folder.Name;Name=$folder.Name;Error=$_.Exception.Message;Entries=@()}}
        }
    }
}
function Get-ThemePEArchitecture([string]$Path) {
    # Read the PE header only. Imported libraries are never loaded to identify them.
    $stream=[IO.File]::OpenRead($Path);$reader=[IO.BinaryReader]::new($stream)
    try{
        if($stream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5A4D){return 'not-pe'}
        $stream.Position=60;$offset=$reader.ReadInt32()
        if($offset -lt 64 -or $offset -gt $stream.Length-6){return 'invalid-pe'}
        $stream.Position=$offset;if($reader.ReadUInt32() -ne 0x4550){return 'invalid-pe'}
        switch($reader.ReadUInt16()){0x8664{return 'x64'};0x14c{return 'x86'};0xaa64{return 'arm64'};default{return 'other'}}
    }finally{$reader.Dispose();$stream.Dispose()}
}
function Get-ThemeModuleContract([string]$Family,[string]$Runtime) {
    # Contracts are per module family, never per theme. Availability is not a
    # declaration that the old module's RC vocabulary has been implemented.
    $native=@{ncore='nCore-0.7.dll';ndesk='nDesk-0.7.dll';nclock='nClock-0.7.dll';nkey='nKey-0.7.dll';nlabel='nLabel-0.7.dll';nicon='nIcon-compat.dll';ntray='nTray-compat.dll';npopup='nPopup-compat.dll';ntaskswitch='nTaskSwitch-0.7.dll'}
    $replacement=@{taskbar3='nTask';tasks='nTask';xtaskbar='nTask';popup2='nPopup';xpopup='nPopup';jdesk='nDesk';desktop2='nDesk';label='nLabel';xlabel='nLabel';vtray='nTray';systray2='nTray';xtray='nTray';hotkey='nKey';jkey='nKey';shortcut2='nIcon';clickonic='nIcon';lsxcommand='Run and clock';geekamp='Media controls';lsslider='Media controls';recycler='Desktop icons'}
    if((Get-ModuleCapability $Family) -eq 'virtual-desktops'){return [pscustomobject]@{Status='paused';Target='Virtual desktops';Reason='Virtual desktop work is paused; selectors are unavailable.'}}
    if($Family -eq 'ntask'){return [pscustomobject]@{Status='adapter-needed';Target='nTask Rewrite';Reason='The current taskbar uses the Rewrite configuration contract; legacy nTask settings need translation.'}}
    if($native.ContainsKey($Family)){
        $available=Test-Path -LiteralPath (Join-Path $Runtime ('desktop-menu-preview/'+$native[$Family]))
        return [pscustomobject]@{Status=$(if($available){'bundled-unverified'}else{'runtime-missing'});Target=$native[$Family];Reason='Module family exists; requested version, configuration and host behavior still need contract validation.'}
    }
    if($Family -in @('label','shortcut2')){return [pscustomobject]@{Status='adapter-partial';Target='Standalone nLabel/nClock surfaces';Reason='Source artwork, numeric/right/center coordinates, literal labels and bounded date/time expressions can be built. Unsupported actions, Winamp data and sliders remain incomplete.'}}
    if($Family -eq 'lsbox'){return [pscustomobject]@{Status='adapter-partial';Target='Floating nLabel frames';Reason='Container artwork/position and Wharf child rectangles can be built; child hosting and dynamic layout remain incomplete.'}}
    if($Family -in @('popup2','taskbar3')){return [pscustomobject]@{Status='adapter-partial';Target=$replacement[$Family];Reason='Partial appearance and popup menu contracts are available. Build components to validate settings/actions; whole-theme activation remains incomplete.'}}
    if($replacement.ContainsKey($Family)){return [pscustomobject]@{Status='adapter-needed';Target=$replacement[$Family];Reason='A suite component serves this role, but its original module contract has not been translated.'}}
    return [pscustomobject]@{Status='unsupported';Target='';Reason='No registered module contract. Importing a DLL does not enable it.'}
}
function Resolve-ThemeArtwork([string]$Value,[string]$Source,[string]$ThemeDirectory,[string]$ConfigFile,[string]$ImageFolder) {
    if($Value.Contains('$')){return [pscustomobject]@{Status='unresolved';Paths=@()}}
    $candidates=[Collections.Generic.List[string]]::new()
    if([IO.Path]::IsPathRooted($Value)){$candidates.Add($Value)}else{
        if($ImageFolder -and -not $ImageFolder.Contains('$')){
            if(-not [IO.Path]::IsPathRooted($ImageFolder)){$ImageFolder=Join-Path $ThemeDirectory $ImageFolder}
            $candidates.Add((Join-Path $ImageFolder $Value))
        }
        $candidates.Add((Join-Path (Split-Path (Join-Path $Source $ConfigFile)) $Value))
        $candidates.Add((Join-Path $ThemeDirectory $Value))
    }
    $found=@{};$outside=$false;$base=[IO.Path]::GetFullPath($Source).TrimEnd('\','/')+'\'
    foreach($candidate in $candidates){
        try{
            $full=[IO.Path]::GetFullPath($candidate)
            if(-not $full.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){$outside=$true;continue}
            $relative=$full.Substring($base.Length)
            $full=Get-ThemeContainedPath $Source $relative
            if([IO.File]::Exists($full)){$found[$relative]=$true}
        }catch{continue}
    }
    return [pscustomobject]@{Status=$(if($found.Count -eq 1){'resolved'}elseif($found.Count -gt 1){'ambiguous'}elseif($outside){'external'}else{'missing'});Paths=@($found.Keys | Sort-Object)}
}
function Get-SuiteThemePlan([string]$Library,[string]$Id,[string]$Entry,[string]$Runtime,[int]$Width=1920,[int]$Height=1080,[int]$Dpi=96) {
    if($Width -lt 320 -or $Width -gt 32768 -or $Height -lt 200 -or $Height -gt 32768 -or $Dpi -lt 96 -or $Dpi -gt 480){throw 'Invalid display dimensions.'}
    $import=Read-SuiteThemeImport $Library $Id
    if($import.Entries -notcontains $Entry){throw 'Choose an entry listed in the imported archive.'}
    Initialize-ThemeReader
    $path=Get-ThemeContainedPath $import.Source $Entry
    $environment=[Collections.Generic.Dictionary[string,string]]::new([StringComparer]::OrdinalIgnoreCase)
    $environment['LiteStepDir']=$Runtime.TrimEnd('\','/')+'\';$environment['ResolutionX']=[string]$Width;$environment['ResolutionY']=[string]$Height
    $environment['Win9x']='false';$environment['WinNT']='true'
    # Existing lsapi OS flags, evaluated for this Windows 11 x64 target.
    foreach($legacy in @('Win95','Win98','WinME','WinNT4','Win2000','WinXP','WinVista','Win7','Win8','Win81','Win2003','Win2008','Win2008R2','Win2012','Win2012R2')){$environment[$legacy]='false'}
    $environment['Win64']='true'
    $reader=[LiteStepTheme.Reader]::new($import.Source,$path,$environment)
    $parsed=$reader.Inspect($path)
    $dependencies=[Collections.Generic.List[object]]::new();$actions=[Collections.Generic.List[object]]::new();$references=[Collections.Generic.List[object]]::new()
    $artwork=[Collections.Generic.List[object]]::new()
    $imageSetting=$parsed.Entries | Where-Object {$_.State -eq 'active' -and $_.Key -eq 'LSImageFolder'} | Select-Object -First 1
    $imageFolder=if($imageSetting){$imageSetting.FirstValue}else{''}
    foreach($item in $parsed.Entries){
        if($item.Key -match '^\*?(NetLoadModule|NetInstallModule|LoadModule)$'){
            if($item.FirstValue){$requested=$item.FirstValue}else{try{$requested=[LiteStepTheme.Reader]::Token($item.Raw)}catch{$requested=$item.Raw}}
            # Strip only a literal DLL extension; .7 may be part of a version.
            $family=[IO.Path]::GetFileName($requested) -replace '(?i)\.dll$',''
            $version='';if($family -match '^(.+?)-([0-9].*)$'){$family=$Matches[1];$version=$Matches[2]}
            $family=$family.ToLowerInvariant();$contract=Get-ThemeModuleContract $family $Runtime
            if($requested.Contains('$')){$contract=[pscustomobject]@{Status='unresolved';Target='';Reason='Module name contains unresolved variables.'}}
            $dependencies.Add([pscustomobject]@{Family=$family;Version=$version;Requested=$requested;Use=$(if($item.Key -match 'NetInstall'){'install-only'}else{'load'});State=$item.State;Status=$contract.Status;Target=$contract.Target;Reason=$contract.Reason;File=$item.File;Line=$item.Line})
        }
        if($item.Key -match '(?i)^\*(LsBoxCreate|mzScriptFile|mzVarFile)$'){
            $references.Add([pscustomobject]@{Kind=$item.Key;Value=$item.Value;State=$item.State;File=$item.File;Line=$item.Line;Status='adapter-needed'})
        }
        if($item.Value -match '![A-Za-z]' -or $item.Key -match '(?i)^\*?(Startup|OnStartup|OnLoad|Exec|Run)' -or $item.Key -match '(?i)^\*(Popup|Shortcut|HotKey|On.*|.*On|mzScript|LsBoxCreate)'){
            $actions.Add([pscustomobject]@{Key=$item.Key;Value=$item.Value;State=$item.State;File=$item.File;Line=$item.Line;Execution='not-enabled'})
        }
        if($item.State -eq 'active'){
            $images=@{}
            if($item.FirstValue -match '(?i)\.(png|bmp|jpg|jpeg|gif|ico)$'){$images[$item.FirstValue]=$true}
            foreach($match in [regex]::Matches($item.Raw,'(?i)"([^"\r\n]+\.(?:png|bmp|jpg|jpeg|gif|ico))"|''([^''\r\n]+\.(?:png|bmp|jpg|jpeg|gif|ico))''|([^\s"'']+\.(?:png|bmp|jpg|jpeg|gif|ico))')){
                $rawImage=($match.Groups | Select-Object -Skip 1 | Where-Object Success | Select-Object -First 1).Value
                try{$images[$reader.Expand($rawImage)]=$true}catch{$images[$rawImage]=$true}
            }
            foreach($image in $images.Keys){
                $resolved=Resolve-ThemeArtwork $image $import.Source (Split-Path $path) $item.File $imageFolder
                $artwork.Add([pscustomobject]@{Value=$image;Status=$resolved.Status;Paths=$resolved.Paths;File=$item.File;Line=$item.Line})
            }
        }
    }
    $binaries=@($import.Files | Where-Object {$_.path -match '(?i)\.(dll|exe)$'} | ForEach-Object {
        [pscustomobject]@{File=$_.path;Architecture=(Get-ThemePEArchitecture (Get-ThemeContainedPath $import.Source $_.path));Execution='not-enabled'}
    })
    $name=if($parsed.Settings.ContainsKey('ThemeName')){[LiteStepTheme.Reader]::Token($parsed.Settings['ThemeName'])}else{$import.Name}
    $active=@($dependencies | Where-Object {$_.Use -eq 'load' -and $_.State -eq 'active'})
    $plan=[pscustomobject][ordered]@{
        Schema=1;ThemeId=$Id;Name=$name;Archive=$import.Name;ArchiveSha256=$import.Sha256;Entry=$Entry;
        Display=[pscustomobject]@{Width=$Width;Height=$Height;Dpi=$Dpi};
        Stage='inspected';CanActivate=$false;ActivationReason='Original-theme activation is not implemented yet. This plan identifies the contracts needed; it does not claim visual compatibility.';
        Summary=[pscustomobject]@{FilesRead=$parsed.Documents.Count;ActiveModuleRequests=$active.Count;UnresolvedConditions=@($parsed.Issues | Where-Object Code -eq 'condition-unresolved').Count;Issues=$parsed.Issues.Count;ActionRecords=$actions.Count};
        Documents=@($parsed.Documents);Dependencies=@($dependencies.ToArray());References=@($references.ToArray());Artwork=@($artwork.ToArray());Binaries=$binaries;Actions=@($actions.ToArray());Diagnostics=@($parsed.Issues);Configuration=@($parsed.Entries)
    }
    $plan | Add-Member ModuleSupport (Get-SuiteModuleSupport $plan $Runtime)
    $planPath=Join-Path $import.Directory 'plan.json'
    [IO.File]::WriteAllText($planPath,($plan | ConvertTo-Json -Depth 12))
    [IO.File]::WriteAllText((Join-Path $import.Directory 'compatibility.txt'),(Format-SuiteThemePlan $plan))
    return $plan
}
function Format-SuiteThemePlan($Plan) {
    $lines=[Collections.Generic.List[string]]::new()
    $lines.Add($Plan.Name+' — theme inspection')
    $lines.Add('Archive: '+$Plan.Archive);$lines.Add('Entry: '+$Plan.Entry)
    $lines.Add(('Display: {0} x {1}, {2}% scale' -f $Plan.Display.Width,$Plan.Display.Height,[int]($Plan.Display.Dpi/96*100)))
    $lines.Add('');$lines.Add('Imported for inspection. Original-theme activation is not available yet.')
    $lines.Add('Module availability does not mean the theme is supported. No completeness percentage is assigned.')
    $lines.Add('');$lines.Add(('Read {0} configuration files; {1} active module requests; {2} unresolved conditions.' -f $Plan.Summary.FilesRead,$Plan.Summary.ActiveModuleRequests,$Plan.Summary.UnresolvedConditions))
    $lines.Add('');$lines.Add('Module contracts:')
    if($Plan.PSObject.Properties['ModuleSupport']){$lines.Add((Format-SuiteModuleSupport $Plan.ModuleSupport))}
    foreach($dep in $Plan.Dependencies){
        $lines.Add(('  {0} [{1}, {2}] — {3}{4}' -f $dep.Requested,$dep.Use,$dep.State,$dep.Status,$(if($dep.Target){' -> '+$dep.Target}else{''})))
        $lines.Add(('    {0} ({1}:{2})' -f $dep.Reason,$dep.File,$dep.Line))
    }
    if($Plan.References.Count){$lines.Add('');$lines.Add('Additional container/script files needing a module adapter:');foreach($ref in $Plan.References){$lines.Add('  '+$ref.Kind+' '+$ref.Value+' ['+$ref.State+']')}}
    if($Plan.Binaries.Count){$lines.Add('');$lines.Add('Included programs and libraries (not loaded):');foreach($bin in $Plan.Binaries){$lines.Add('  '+$bin.File+' — '+$bin.Architecture)}}
    $lines.Add('');$lines.Add(('Artwork: {0} references resolved; {1} need attention.' -f @($Plan.Artwork | Where-Object Status -eq 'resolved').Count,@($Plan.Artwork | Where-Object Status -ne 'resolved').Count))
    foreach($art in @($Plan.Artwork | Where-Object Status -ne 'resolved' | Select-Object -First 40)){$lines.Add(('  [{0}] {1} ({2}:{3})' -f $art.Status,$art.Value,$art.File,$art.Line))}
    $lines.Add('');$lines.Add('Configuration findings:')
    foreach($issue in $Plan.Diagnostics){$lines.Add(('  [{0}] {1}:{2} — {3}' -f $issue.Code,$issue.File,$issue.Line,$issue.Message))}
    $lines.Add('');$lines.Add(('Recorded {0} action declarations without executing them. Full source locations and resolved settings are in plan.json.' -f $Plan.Actions.Count))
    return $lines -join "`r`n"
}
