# Portable, data-only theme resources. Import never applies a desktop or preferences.
. (Join-Path $PSScriptRoot 'Suite-Update.ps1')
# A v2 package keeps theme.rc at version 1. Only preset data crosses this boundary.
function Read-ThemeCompanions([string]$Directory) {
    $file=Get-SuitePath $Directory 'theme-package.json'
    if(![IO.File]::Exists($file)){return}
    if([IO.FileInfo]::new($file).Length -gt 65536){throw 'Theme manifest exceeds 64 KB.'}
    $m=[IO.File]::ReadAllText($file)|ConvertFrom-Json -AsHashtable
    if($m.schema -ne 2){return}
    $styles=$m.companions
    function MatchFields($data,[string[]]$names){
        if($data -isnot [Collections.IDictionary] -or $data.Count -ne $names.Count -or @($data.Keys|Where-Object {$_ -cnotin $names}).Count){throw 'Unexpected or missing companion settings.'}
    }
    MatchFields $styles @('dock','glassMetrics')
    MatchFields $styles.dock @('style','tint')
    $fields=@('glass','tint','accent')
    if($styles.glassMetrics -is [Collections.IDictionary] -and $styles.glassMetrics.Contains('layout')){
        $fields+='layout'
        if($styles.glassMetrics.layout -isnot [string] -or $styles.glassMetrics.layout -cnotin @('Row','Column')){throw 'Panel layout must be Row or Column.'}
    }
    MatchFields $styles.glassMetrics $fields
    if($styles.dock.style -isnot [string] -or $styles.dock.style -cnotin @('Dark','Light','GlassDark','GlassLight')){throw 'Invalid dock style.'}
    $glass=$styles.glassMetrics.glass
    if(($glass -isnot [long] -and $glass -isnot [int]) -or $glass -lt 0 -or $glass -gt 100){throw 'Glass must be an integer from 0 through 100.'}
    foreach($s in @($styles.dock.tint,$styles.glassMetrics.tint,$styles.glassMetrics.accent)){
        if($s -isnot [string] -or $s -cnotmatch '\A#[0-9a-fA-F]{6}\z'){throw 'Companion colors must be #RRGGBB.'}
    }
    return $styles
}
function Read-ThemeResources([string]$Directory) {
    $path=Get-SuitePath $Directory 'theme-package.json'
    if(![IO.File]::Exists($path)){return @()}
    if([IO.FileInfo]::new($path).Length -gt 65536){throw 'Theme resource manifest exceeds 64 KB.'}
    $m=[IO.File]::ReadAllText($path)|ConvertFrom-Json -AsHashtable
    $keys=@('schema','assets')
    if($m.schema -eq 2){$keys+='companions';$null=Read-ThemeCompanions $Directory}
    if($m -isnot [Collections.IDictionary] -or ($m.schema -isnot [int] -and $m.schema -isnot [long]) -or $m.schema -notin @(1,2) -or @($m.Keys|Where-Object {$_ -cnotin $keys}).Count -or $m.assets -isnot [array] -or $m.assets.Count -gt 128){throw 'Expected theme-package.json schema 1 or 2 and an assets array (up to 128 files).'}
    $seen=@{};$roles=@{}
    foreach($a in $m.assets){
        if($a -isnot [Collections.IDictionary] -or @($a.Keys|Where-Object {$_ -cnotin @('role','path','sha256')}).Count -or $a.role -cnotin @('artwork','start-normal','start-hover','start-pressed','wallpaper','decoration','license','readme')){throw 'Unknown theme asset field or role.'}
        $null=Get-SuitePath $Directory $a.path
        if($a.path -cnotmatch '^(assets|wallpapers|decorations|licenses|docs)/[A-Za-z0-9._ /-]+$' -or $seen.ContainsKey($a.path)){throw "Invalid or duplicate asset path: $($a.path)"}
        $extension=[IO.Path]::GetExtension($a.path).ToLowerInvariant()
        $allowed=switch($a.role){decoration{@('.ini')} license{@('.txt','.md')} readme{@('.txt','.md')} default{@('.png','.jpg','.jpeg')}}
        if($extension -notin $allowed -or ($a.role -like 'start-*' -and $extension -ne '.png')){throw "Unsupported file type for $($a.role): $($a.path)"}
        if($a.role -in @('start-normal','start-hover','start-pressed','wallpaper','decoration') -and $roles.ContainsKey($a.role)){throw "Only one $($a.role) may be designated."}
        if($a.ContainsKey('sha256') -and $a.sha256 -cnotmatch '^[A-Fa-f0-9]{64}$'){throw "Invalid SHA-256: $($a.path)"}
        $seen[$a.path]=$true;$roles[$a.role]=$true
        $a
    }
    if(@($roles.Keys|Where-Object {$_ -like 'start-*'}).Count -notin @(0,3)){throw 'Provide all three start button states: normal, hover and pressed.'}
}
# Produce optional files for the user to review. No session, desktop or app settings writes.
function Export-ThemeCompanionFiles([string]$Root,[string]$Directory,[string]$Destination){
    $text=[IO.File]::ReadAllText((Get-SuitePath $Directory 'theme.rc'))
    Assert-ThemePackage $text $Directory
    $style=Read-ThemeCompanions $Directory
    if(!$style){throw 'This theme has no v2 companion profile.'}
    $id=(Read-ThemeV1 (Get-SuitePath $Directory 'theme.rc')).ThemeId
    $folder=Get-SuitePath $Destination ("LiteStep-"+$id+"-companions")
    if(Test-Path -LiteralPath $folder){throw 'That companion folder exists. Choose another destination.'}
    $gm=$style.glassMetrics
    $appearance="[Appearance]`r`nTheme=windows`r`nGlass=$($gm.glass)`r`nTint=$($gm.tint)`r`nAccent=$($gm.accent)`r`n"
    # Use only the installed project dock as input. A downloaded theme cannot supply Rainmeter commands.
    $file=Get-SuitePath $Root 'dock/Obsidian_SLATE_Dock_4.1.rmskin'
    $zip=[IO.Compression.ZipFile]::OpenRead($file)
    try{
        $entry=$zip.GetEntry('Skins/ObsidianGlassDock/ObsidianGlassDock.ini')
        if(!$entry -or $entry.Length -gt 128KB){throw 'Expected the bundled Obsidian dock.'}
        $reader=[IO.StreamReader]::new($entry.Open())
        try{$skin=$reader.ReadToEnd()}finally{$reader.Dispose()}
    }finally{$zip.Dispose()}
    $skin=[regex]::Replace($skin,'\r+\n',"`n")
    $skin=[regex]::Replace($skin,'(?m)^Theme=.*$',('Theme='+$style.dock.style))
    $tint=$style.dock.tint.Substring(1)
    $skin=[regex]::Replace($skin,'(?m)^Meter=Image\s*$',"Meter=Image`nImageTint=$tint")
    if([regex]::Matches($skin,"(?m)^ImageTint=$tint$").Count -ne 10){throw 'Unexpected Rainmeter dock layout.'}
    $skin=$skin.Replace('ObsidianGlassDock.ini',"LiteStep-$id.ini").Replace("`n","`r`n")
    [void][IO.Directory]::CreateDirectory($folder)
    [IO.File]::WriteAllText("$folder/LiteStep-$id.ini",$skin,[Text.Encoding]::Unicode)
    [IO.File]::WriteAllText("$folder/GlassMetrics.ini",$appearance,[Text.Encoding]::ASCII)
    $instructions=@(
        'Open GlassMetrics > Glass > Edit colors and fonts. Copy the four keys from GlassMetrics.ini into the existing [Appearance] section, replacing their previous values. Keep the other sections. Save to refresh.',
        "Install the LiteStep dock first. Place LiteStep-$id.ini beside ObsidianGlassDock.ini in the installed Rainmeter skin folder. Refresh Rainmeter and load the new variant. To revert, choose the original INI.",
        'These are separate choices. Back up existing settings before making changes. The launcher can reactivate its default dock when you start a new session.'
    )
    if($gm['layout'] -eq 'Row'){
        $instructions+='Place CPU, Memory and Disk left to right above the dock and tilt the outer panels toward the center. Placement is manual.'
    }
    foreach($a in @(Read-ThemeResources $Directory)){
        if($a.role -eq 'wallpaper'){
            $image=Get-SuitePath $Directory $a.path
            $name='Wallpaper'+[IO.Path]::GetExtension($image)
            [IO.File]::Copy($image,"$folder/$name")
            $instructions+="Select $name under Windows Settings > Personalization > Background. Use Fill."
        }
        if($a.role -eq 'decoration'){
            $design=(Read-ThemeDecoration (Get-SuitePath $Directory $a.path))['Decoration.Name']
            if($design -cin @('EMBER','SLATE','AERO')){$instructions+="Choose $design in Launcher > Modules for supported apps. Save work and close affected apps before changing the design."}
        }
    }
    [IO.File]::WriteAllLines("$folder/README.txt",[string[]]$instructions)
    return $folder
}
function Read-ThemeDecoration([string]$Path) {
    if([IO.FileInfo]::new($Path).Length -gt 32768){throw 'Decoration theme exceeds 32 KB.'}
    $ranges=@{Version=@(1,1);ButtonWidth=@(24,60);ButtonHeight=@(18,36);ButtonGap=@(0,12);RightInset=@(0,20);ButtonRadius=@(0,10);BevelWidth=@(1,3);GlyphSize=@(3,6);GlyphStroke=@(1,2);PressOffset=@(0,2);InactiveMix=@(0,255);DisabledMix=@(0,255);HoverMix=@(0,255)}
    $colors=@('TitleColor','SelectedTabColor','HoverTabColor','HighlightColor','ShadowColor','InactiveMixColor','HoverMixColor','DisabledGlyphColor')
    $v=@{};$section='';$sections=@{}
    foreach($line in [IO.File]::ReadAllLines($Path)){
        $s=$line.Trim();if(!$s -or $s.StartsWith(';') -or $s.StartsWith('#')){continue}
        if($s -match '^\[(.+)\]$'){$section=$Matches[1];if($section -cnotin @('Decoration','Minimize','Maximize','Close') -or $sections.ContainsKey($section)){throw "Unknown or duplicate decoration section: $section"};$sections[$section]=$true;continue}
        if($s -notmatch '^([A-Za-z]+)\s*=\s*(.+)$'){throw "Invalid decoration line: $s"}
        $key=$Matches[1];$value=$Matches[2].Trim();$full="$section.$key"
        if($v.ContainsKey($full)){throw "Duplicate decoration setting: $full"}
        if($section -ceq 'Decoration'){
            if($key -cin $ranges.Keys){$range=$ranges[$key];if($value -notmatch '^\d{1,5}$' -or [int]$value -lt $range[0] -or [int]$value -gt $range[1] -or ($key -ceq 'Version' -and $value -cne '1')){throw "Out-of-range decoration setting: $full"}}
            elseif($key -cin $colors){if($value -cnotmatch '^#[A-Fa-f0-9]{6}$'){throw "Invalid decoration color: $full"}}
            elseif($key -ceq 'Name'){if([Text.Encoding]::UTF8.GetByteCount($value) -gt 64 -or $value -match '[\t\r\n]'){throw 'Invalid decoration name.'}}
            elseif($key -ceq 'Finish'){if($value -cnotin @('bevel','flat')){throw 'Unsupported decoration finish.'}}
            else{throw "Unknown decoration setting: $full"}
        }elseif($section -cin @('Minimize','Maximize','Close') -and $key -cin @('FaceColor','GlyphColor')){if($value -cnotmatch '^#[A-Fa-f0-9]{6}$'){throw "Invalid decoration color: $full"}}
        else{throw "Unknown decoration setting: $full"}
        $v[$full]=$value
    }
    $required=@($ranges.Keys)+$colors+@('Name','Finish')
    foreach($key in $required){if(!$v.ContainsKey("Decoration.$key")){throw "Missing decoration setting: $key"}}
    foreach($section in @('Minimize','Maximize','Close')){foreach($key in @('FaceColor','GlyphColor')){if(!$v.ContainsKey("$section.$key")){throw "Missing decoration setting: $section.$key"}}}
    if(2*[int]$v['Decoration.ButtonRadius'] -gt [int]$v['Decoration.ButtonHeight'] -or 2*[int]$v['Decoration.GlyphSize']+2*[int]$v['Decoration.PressOffset']+4 -gt [int]$v['Decoration.ButtonHeight']){throw 'Decoration shape or glyph exceeds button height.'}
    return $v
}
function Get-ThemeValidationReport([string]$Text,[string]$Directory='', [string]$Root='') {
    $issues=[Collections.Generic.List[object]]::new();$rules=Get-ThemeV1Rules;$seen=@{};$number=0
    function Issue($file,$line,$setting,$message){$issues.Add([pscustomobject]@{Severity='Error';File=$file;Line=$line;Setting=$setting;Message=$message})}
    if([Text.Encoding]::UTF8.GetByteCount($Text) -gt 65536){Issue theme.rc 0 '' 'Theme source exceeds 64 KB.'}
    foreach($raw in [regex]::Split($Text,'\r\n|\n|\r')){
        $number++;$s=$raw.Trim();if(!$s -or $s.StartsWith(';')){continue}
        if($s -notmatch '^([A-Za-z][A-Za-z0-9]*)\s+(.+)$'){Issue theme.rc $number '' 'Expected a setting and value.';continue}
        $key=$Matches[1];$value=$Matches[2].Trim()
        if(!$rules.Contains($key)){Issue theme.rc $number $key "Unknown v1 setting '$key'. Remove it or use a supported setting.";continue}
        if($seen.ContainsKey($key)){Issue theme.rc $number $key "Duplicate setting '$key'. Keep one definition."};$seen[$key]=$true
        if($value -cnotmatch $rules[$key][1]){$example=$rules[$key][0];if($key -eq 'ThemeId'){$example='my-theme'};if($key -eq 'ThemeName'){$example='"My Theme"'};Issue theme.rc $number $key "Invalid value. Try $key $example."}
    }
    foreach($key in @('ThemeFormatVersion','ThemeId','ThemeName')){if(!$seen.ContainsKey($key)){Issue theme.rc ($number+1) $key "Add the required $key setting."}}
    $assets=@()
    if($Directory){
        try{$assets=@(Read-ThemeResources $Directory)}catch{Issue theme-package.json 0 '' $_.Exception.Message}
        $dimensions=@{};$total=0L
        foreach($asset in $assets){
            try{
                $file=Get-SuitePath $Directory $asset.path
                if(![IO.File]::Exists($file)){throw "Missing image or resource: $($asset.path)"}
                $size=[IO.FileInfo]::new($file).Length;$total+=$size
                if($size -gt 24MB){throw 'Asset exceeds 24 MB.'}
                if($asset.ContainsKey('sha256') -and (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $asset.sha256){throw 'Asset checksum differs from the manifest. Re-export after intentional changes.'}
                if($asset.role -eq 'decoration'){$null=Read-ThemeDecoration $file}
                elseif($asset.role -notin @('license','readme')){
                    Add-Type -AssemblyName System.Drawing
                    $im=[Drawing.Image]::FromFile($file)
                    try{if($im.Width -gt 8192 -or $im.Height -gt 8192 -or [long]$im.Width*$im.Height -gt 16000000){throw 'Image exceeds 8192 pixels per side or 16 megapixels.'};if($asset.role -like 'start-*'){$dimensions[$asset.role]="$($im.Width)x$($im.Height)"}}finally{$im.Dispose()}
                }
            }catch{Issue $asset.path 0 $asset.role $_.Exception.Message}
        }
        if($total -gt 96MB){Issue theme-package.json 0 '' 'Combined resources exceed 96 MB.'}
        if(@($dimensions.Values|Select-Object -Unique).Count -gt 1){Issue theme-package.json 0 '' 'All three start button images must have identical dimensions.'}
    }
    if(!$issues.Count -and $Root){
        $v=Read-AuthorTheme $Text
        if($v.ApplicationsStyle -eq 'Metal' -and !@($assets|Where-Object role -eq 'start-normal').Count){
            . (Join-Path $PSScriptRoot 'Button-Art.ps1')
            $builtInDimensions=@{}
            foreach($state in @('Normal','Hover','Pressed')){
                try{
                    $imagePath=Get-SlateButtonSource $Root $v.ApplicationsButtonDesign $state
                    Add-Type -AssemblyName System.Drawing
                    $image=[Drawing.Image]::FromFile($imagePath)
                    try{$builtInDimensions[$state]="$($image.Width)x$($image.Height)"}finally{$image.Dispose()}
                }catch{Issue theme.rc 0 ApplicationsButtonDesign ("${state}: "+$_.Exception.Message)}
            }
            if(@($builtInDimensions.Values|Select-Object -Unique).Count -gt 1){Issue theme.rc 0 ApplicationsButtonDesign 'Built-in start button states have different dimensions.'}
        }
    }
    [pscustomobject]@{Valid=($issues.Count -eq 0);Errors=$issues.Count;Issues=@($issues.ToArray());Assets=$assets.Count}
}
function Assert-ThemePackage([string]$Text,[string]$Directory){
    $report=Get-ThemeValidationReport $Text $Directory
    if(!$report.Valid){throw (($report.Issues|ForEach-Object {"$($_.File):$($_.Line): $($_.Message)"}) -join "`n")}
}
function Export-PortableTheme([string]$Text,[string]$Package,[string]$Directory,[string]$ScreenshotPath,[string]$Root='') {
    Assert-ThemePackage $Text $Directory
    $files=[ordered]@{'theme.rc'=[Text.Encoding]::UTF8.GetBytes($Text)};$assets=@(Read-ThemeResources $Directory)
    if($ScreenshotPath -and [IO.File]::Exists($ScreenshotPath)){$files['preview.png']=Get-AuthorScreenshotBytes $ScreenshotPath}
    foreach($a in $assets){$files[$a.path]=[IO.File]::ReadAllBytes((Get-SuitePath $Directory $a.path));$a.sha256=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($files[$a.path]))}
    if($Root -and !(Test-Path -LiteralPath (Join-Path $Directory 'theme-package.json'))){
        $v=Read-AuthorTheme $Text
        $include=@()
        if($v.ApplicationsStyle -eq 'Metal'){
            . (Join-Path $PSScriptRoot 'Button-Art.ps1')
            foreach($state in @('Normal','Hover','Pressed')){$include+=@{role=('start-'+$state.ToLowerInvariant());path=('assets/start-'+$state.ToLowerInvariant()+'.png');source=(Get-SlateButtonSource $Root $v.ApplicationsButtonDesign $state)}}
        }
        $color=[Convert]::ToInt32($v.TaskbarColor.Substring(4,2),16)
        $variant=if($color -gt 160){'Light'}else{'Dark'}
        foreach($item in @(@('wallpaper','wallpapers/background.png',"wallpapers/SLATE/Strata $variant.png"),@('decoration','decorations/decoration.ini','decorations/Themes/SLATE/decoration.ini'))){
            $file=Get-SuitePath $Root $item[2];if([IO.File]::Exists($file)){$include+=@{role=$item[0];path=$item[1];source=$file}}
        }
        foreach($a in $include){$files[$a.path]=[IO.File]::ReadAllBytes($a.source);$assets+=@{role=$a.role;path=$a.path;sha256=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($files[$a.path]))}}
    }
    $manifest=[ordered]@{schema=1;assets=@($assets)}
    $profile=Read-ThemeCompanions $Directory
    if($profile){$manifest.schema=2;$manifest.companions=$profile}
    $files['theme-package.json']=[Text.Encoding]::UTF8.GetBytes(($manifest|ConvertTo-Json -Depth 6))
    $expanded=0L
    foreach($name in $files.Keys){$expanded+=$files[$name].Length;if($files[$name].Length -gt 24MB){throw "Resource exceeds export limit: $name"}}
    if($expanded -gt 96MB){throw 'Theme resources exceed the export limit.'}
    $temp=$Package+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try{
        $zip=[IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create)
        try{foreach($name in $files.Keys){$stream=$zip.CreateEntry($name).Open();try{$stream.Write($files[$name],0,$files[$name].Length)}finally{$stream.Dispose()}}}finally{$zip.Dispose()}
        if([IO.File]::Exists($Package)){[IO.File]::Replace($temp,$Package,[NullString]::Value)}else{[IO.File]::Move($temp,$Package)}
    }finally{if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
}
function Import-PortableTheme([string]$Root,[string]$Package) {
    if([IO.FileInfo]::new($Package).Length -gt 105MB){throw 'Theme ZIP exceeds 105 MB.'}
    $stage=Get-SuitePath $Root ('theme-work/import-'+[guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($stage)
    try{
        $zip=[IO.Compression.ZipFile]::OpenRead($Package)
        try{
            $seen=@{};$total=0L
            if($zip.Entries.Count -gt 131){throw 'Theme package has too many entries.'}
            foreach($entry in $zip.Entries){
                $name=$entry.FullName;$null=Get-SuitePath $stage $name
                if($seen.ContainsKey($name) -or $name.Contains('\') -or (($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000){throw "Duplicate or linked package entry: $name"}
                if($name -cnotin @('theme.rc','preview.png','theme-package.json') -and $name -cnotmatch '^(assets|wallpapers|decorations|licenses|docs)/.+\.(png|jpg|jpeg|ini|txt|md)$'){throw "Unsupported package entry: $name"}
                $total+=$entry.Length;if($entry.Length -gt 24MB -or $total -gt 105MB){throw 'Expanded theme exceeds size limit.'};$seen[$name]=$true
            }
            if(!$seen.ContainsKey('theme.rc') -or !$seen.ContainsKey('theme-package.json')){throw 'Include theme.rc and theme-package.json at ZIP root.'}
            foreach($entry in $zip.Entries){$dest=Get-SuitePath $stage $entry.FullName;[void][IO.Directory]::CreateDirectory((Split-Path $dest));[IO.File]::WriteAllBytes($dest,(Read-AuthorZipBytes $entry 24MB))}
        }finally{$zip.Dispose()}
        $text=[Text.UTF8Encoding]::new($false,$true).GetString([IO.File]::ReadAllBytes((Join-Path $stage 'theme.rc'))).TrimStart([char]0xfeff)
        Assert-ThemePackage $text $stage
        $allowed=@('theme.rc','theme-package.json','preview.png')+@(Read-ThemeResources $stage|ForEach-Object path)
        foreach($name in $seen.Keys){if($name -cnotin $allowed){throw "Undeclared package resource: $name"}}
        if($seen.ContainsKey('preview.png')){$null=Get-AuthorScreenshotBytes (Join-Path $stage 'preview.png')}
        $theme=Read-AuthorTheme $text;$dest=Get-AuthorThemePath $Root $theme.ThemeId;$folder=Split-Path $dest
        if([IO.Directory]::Exists($folder)){
            foreach($name in $seen.Keys){$existing=Get-SuitePath $folder $name;if(![IO.File]::Exists($existing) -or (Get-FileHash -LiteralPath $existing).Hash -ne (Get-FileHash -LiteralPath (Get-SuitePath $stage $name)).Hash){throw "Theme '$($theme.ThemeId)' already exists with different content. Change ThemeId to install another version."}}
            return $dest
        }
        [void][IO.Directory]::CreateDirectory((Split-Path $folder));[IO.Directory]::Move($stage,$folder)
        return $dest
    }finally{
        # Only the freshly-created, contained import stage can be removed.
        if([IO.Directory]::Exists($stage)){$verified=Get-SuitePath $Root ('theme-work/'+(Split-Path $stage -Leaf));if($verified -ne $stage){throw 'Invalid cleanup path.'};[IO.Directory]::Delete($verified,$true)}
    }
}
