# Existing two-file packages remain supported alongside portable resource bundles.
. (Join-Path $PSScriptRoot 'Theme-Package.ps1')
function Read-AuthorScreenshot([byte[]]$Bytes) {
    if($Bytes.Length -lt 33 -or $Bytes.Length -gt 8MB -or
        [BitConverter]::ToString($Bytes,0,16) -ne '89-50-4E-47-0D-0A-1A-0A-00-00-00-0D-49-48-44-52'){throw 'Choose a PNG screenshot up to 8 MB.'}
    $width=0L;$height=0L
    foreach($i in 0..3){$width=$width*256+$Bytes[16+$i];$height=$height*256+$Bytes[20+$i]}
    if($width -lt 1 -or $height -lt 1 -or $width -gt 8192 -or $height -gt 8192 -or $width*$height -gt 16000000){throw 'Choose a screenshot of up to 16 megapixels and 8192 pixels per side.'}
    Add-Type -AssemblyName System.Drawing
    $stream=[IO.MemoryStream]::new($Bytes,$false)
    try{
        $image=[Drawing.Image]::FromStream($stream,$false,$true)
        try{return [Drawing.Bitmap]::new($image)}finally{$image.Dispose()}
    }finally{$stream.Dispose()}
}
function Get-AuthorScreenshotBytes([string]$File) {
    if([IO.FileInfo]::new($File).Length -gt 8MB){throw 'Choose a PNG screenshot up to 8 MB.'}
    $bytes=[IO.File]::ReadAllBytes($File)
    (Read-AuthorScreenshot $bytes).Dispose()
    return ,$bytes
}
function Set-AuthorScreenshot([string]$Path,[byte[]]$Bytes){
    $temp=$Path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try{
        [IO.File]::WriteAllBytes($temp,$Bytes)
        if([IO.File]::Exists($Path)){[IO.File]::Replace($temp,$Path,[NullString]::Value)}else{[IO.File]::Move($temp,$Path)}
    }finally{if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
}
function Read-AuthorTheme([string]$Text) {
    if([Text.Encoding]::UTF8.GetByteCount($Text) -gt 65536){throw 'A v1 theme must fit in 64 KB.'}
    ConvertFrom-ThemeV1Lines ([regex]::Split($Text,'\r\n|\n|\r'))
}
function Get-AuthorThemePath([string]$Root,[string]$Id) {
    if($Id -cnotmatch '^[a-z][a-z0-9-]{0,47}$'){throw 'Use a lowercase theme ID beginning with a letter.'}
    Get-SuitePath $Root ("skins/v1/"+$Id+"/theme.rc")
}
function Install-AuthorThemeText([string]$Root,[string]$Text,[switch]$AllowIdentical,[byte[]]$Screenshot) {
    $theme=Read-AuthorTheme $Text
    $dest=Get-AuthorThemePath $Root $theme.ThemeId
    $folder=Split-Path $dest
    if([IO.Directory]::Exists($folder)){
        if($AllowIdentical -and [IO.File]::Exists($dest)){
            $lf=[string][char]10
            $installed=[regex]::Replace([IO.File]::ReadAllText($dest),'\r\n|\r',$lf)
            if($installed -ceq [regex]::Replace($Text,'\r\n|\r',$lf)){
                if($Screenshot){
                    $picture=Get-SuitePath $Root ("skins/v1/"+$theme.ThemeId+"/preview.png")
                    if(![IO.File]::Exists($picture)){Set-AuthorScreenshot $picture $Screenshot}
                }
                return $dest
            }
        }
        throw "A theme named '$($theme.ThemeId)' already exists. Choose a different theme ID."
    }
    $stage=Get-SuitePath $Root ('theme-work/'+[guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($stage)
    $source=Join-Path $stage 'theme.rc'
    try{
        [IO.File]::WriteAllText($source,$Text)
        if($Screenshot){[IO.File]::WriteAllBytes((Join-Path $stage 'preview.png'),$Screenshot)}
        [void][IO.Directory]::CreateDirectory((Split-Path $folder))
        [IO.Directory]::Move($stage,$folder)
    }finally{
        if([IO.File]::Exists($source)){[IO.File]::Delete($source)}
        if([IO.File]::Exists((Join-Path $stage 'preview.png'))){[IO.File]::Delete((Join-Path $stage 'preview.png'))}
        if([IO.Directory]::Exists($stage)){[IO.Directory]::Delete($stage)}
    }
    return $dest
}
function New-AuthorTheme([string]$Root,[string]$Name,[ValidateSet('slate','slate-light')][string]$BaseId='slate') {
    $Name=$Name.Trim()
    if($Name -cnotmatch '^[A-Za-z][A-Za-z0-9 ._-]{0,47}$'){throw 'Use a name starting with a letter, up to 48 characters.'}
    $id=[regex]::Replace($Name.ToLowerInvariant(),'[^a-z0-9]+','-').Trim('-')
    $text=[IO.File]::ReadAllText((Get-AuthorThemePath $Root $BaseId))
    $text=Set-TaskbarRCValue $text 'ThemeName' ('"'+$Name+'"')
    $text=Set-TaskbarRCValue $text 'ThemeId' $id
    $picture=Get-SuitePath $Root ("skins/v1/"+$BaseId+"/preview.png")
    $bytes=if([IO.File]::Exists($picture)){,(Get-AuthorScreenshotBytes $picture)}
    Install-AuthorThemeText $Root $text -Screenshot $bytes
}
function Read-AuthorZipBytes($Entry,[int]$Limit){
    if($Entry.Length -gt $Limit){throw 'Theme package entry exceeds its size limit.'}
    $stream=$Entry.Open()
    try{
        $bytes=[byte[]]::new([int]$Entry.Length)
        $offset=0
        while($offset -lt $bytes.Length){
            $count=$stream.Read($bytes,$offset,$bytes.Length-$offset)
            if(!$count){throw 'The theme package ended early.'}
            $offset+=$count
        }
        if($stream.ReadByte() -ne -1){throw 'Theme size differs from the package directory.'}
        return ,$bytes
    }finally{$stream.Dispose()}
}
function Import-AuthorTheme([string]$Root,[string]$Package) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    if([IO.FileInfo]::new($Package).Length -gt 105MB){throw 'Theme ZIP exceeds 105 MB.'}
    $probe=[IO.Compression.ZipFile]::OpenRead($Package)
    try{$portable=$null -ne $probe.GetEntry('theme-package.json')}finally{$probe.Dispose()}
    if($portable){return Import-PortableTheme $Root $Package}
    if([IO.FileInfo]::new($Package).Length -gt 9MB){throw 'This package exceeds the v1 theme size limit.'}
    $zip=[IO.Compression.ZipFile]::OpenRead($Package)
    try{
        $names=@($zip.Entries | ForEach-Object FullName | Sort-Object)
        if(($names -join '|') -cnotin @('theme.rc','preview.png|theme.rc') -or
            @($zip.Entries | Where-Object {$_.FullName -cnotin @('theme.rc','preview.png')}).Count){throw 'Include exactly one theme.rc and optionally preview.png at the ZIP root.'}
        $bytes=Read-AuthorZipBytes ($zip.GetEntry('theme.rc')) 65536
        $text=[Text.UTF8Encoding]::new($false,$true).GetString($bytes).TrimStart([char]0xfeff)
        $picture=$zip.GetEntry('preview.png')
        $screenshot=$null
        if($picture){$screenshot=Read-AuthorZipBytes $picture 8MB;(Read-AuthorScreenshot $screenshot).Dispose()}
    }finally{$zip.Dispose()}
    Install-AuthorThemeText $Root $text -AllowIdentical -Screenshot $screenshot
}
function Export-AuthorTheme([string]$Text,[string]$Package,[string]$ScreenshotPath,[string]$Directory,[string]$Root) {
    if($Directory){return Export-PortableTheme $Text $Package $Directory $ScreenshotPath $Root}
    $null=Read-AuthorTheme $Text
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $temp=$Package+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try{
        $zip=[IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create)
        try{
            $stream=$zip.CreateEntry('theme.rc').Open()
            try{$bytes=[Text.Encoding]::UTF8.GetBytes($Text);$stream.Write($bytes,0,$bytes.Length)}finally{$stream.Dispose()}
            if($ScreenshotPath -and [IO.File]::Exists($ScreenshotPath)){
                $bytes=Get-AuthorScreenshotBytes $ScreenshotPath
                $stream=$zip.CreateEntry('preview.png').Open()
                try{$stream.Write($bytes,0,$bytes.Length)}finally{$stream.Dispose()}
            }
        }finally{$zip.Dispose()}
        if([IO.File]::Exists($Package)){[IO.File]::Replace($temp,$Package,[NullString]::Value)}else{[IO.File]::Move($temp,$Package)}
    }finally{if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}}
}
function Get-AuthorDraft([string]$Root,[string]$Path,[string]$Text) {
    # Save, export and live preview must enforce the same resource checks as
    # the explicit Check theme action, before writing or touching a session.
    $report=Get-ThemeValidationReport $Text (Split-Path $Path) $Root
    if(!$report.Valid){throw (($report.Issues|ForEach-Object {"$($_.File):$($_.Line): $($_.Message)"}) -join "`n")}
    $theme=Read-AuthorTheme $Text
    if((Get-AuthorThemePath $Root $theme.ThemeId) -ine $Path){throw 'Keep the theme ID matching its folder. Use New from SLATE to create a different theme.'}
    return $theme
}
function Write-AuthorDraft([string]$Root,[string]$Path,[string]$Text,[string]$Original) {
    $null=Get-AuthorDraft $Root $Path $Text
    if([IO.File]::ReadAllText($Path) -cne $Original){throw 'This theme changed on disk. Reopen it before saving.'}
    Write-SuiteAppearanceFile $Path $Text
}
function Test-AuthorPreviewSession($Trial) {
    $current=Get-DesktopSession $Trial.Root
    if(!$current.Ready -or $current.Taskbar[0].Id -ne $Trial.TaskId){return $false}
    return (Test-TraySessionActive $Trial.Root) -eq ($Trial.Mode -eq 'Real')
}
function Restore-AuthorPreview($Trial) {
    # Respect Stop or a separate session start while the confirmation is open.
    if($Trial.TaskId -and !(Test-AuthorPreviewSession $Trial)){return}
    if($Trial.Mode -eq 'Stopped'){
        Invoke-DesktopSession Stop $Trial.Root
        foreach($path in $Trial.Before.Keys){
            if($null -eq $Trial.Before[$path]){[IO.File]::Delete($path)}
            else{Write-SuiteAppearanceFile $path $Trial.Before[$path]}
        }
    }elseif($Trial.Restart){
        $null=Restart-SuiteDisplayLayout $Trial.Root $Trial.Prior ($Trial.Mode -eq 'Real')
    }else{$null=Invoke-SuiteLiveAppearance $Trial.Root $Trial.Prior}
}
function Start-AuthorPreview([string]$Root,[string]$Path,[string]$Text) {
    $theme=Get-AuthorDraft $Root $Path $Text
    $state=Get-DesktopSession $Root
    if($state.Generated -or (!$state.Ready -and !$state.Stopped)){throw 'Finish the current desktop transition or stop the legacy preview first.'}
    $mode=if($state.Stopped){'Stopped'}elseif(Test-TraySessionActive $Root){'Real'}else{'Preview'}
    $draft=Get-SuitePath $Root 'theme-work/draft.rc'
    [void][IO.Directory]::CreateDirectory((Split-Path $draft))
    Write-SuiteAppearanceFile $draft $Text
    $candidate=Get-SuitePath $Root 'theme-work/candidate.rc'
    $controls=Read-TaskbarControls (Join-Path $Root 'taskbar-controls.json') ($theme.ThemeId+' (v1)')
    Write-SuiteAppearanceFile $candidate (ConvertTo-TaskbarPreviewRC (Get-SuiteThemeText $draft (Split-Path $Path)) $controls)
    # Validate layout, monitor fit and required services before changing the session.
    $candidatePlan=Sync-SuiteTrayLayout $Root $candidate -PlanOnly
    $trial=@{Root=$Root;Mode=$mode;Restart=$false;Prior=(Get-SuitePath $Root 'theme-work/prior.rc');Before=@{}}
    if($mode -eq 'Stopped'){
        foreach($name in @('desktop-menu-preview/step.rc','suite-taskbar-preview.rc','preview-session.json','session-theme.rc')){
            $file=Get-SuitePath $Root $name
            $trial.Before[$file]=if([IO.File]::Exists($file)){[IO.File]::ReadAllText($file)}else{$null}
        }
    }else{
        if($mode -eq 'Real'){$previous=Get-SuitePath $Root 'session-theme.rc'}
        else{
            $ledger=Get-Content (Get-SuitePath $Root 'preview-session.json') -Raw | ConvertFrom-Json
            $previous=[string]$ledger.Config
        }
        $priorText=[IO.File]::ReadAllText($previous)
        if((Get-TaskbarRCValue $priorText 'ThemeFormatVersion' '') -ne '1'){throw 'Preview from a running v1 theme or stop the legacy desktop first.'}
        Write-SuiteAppearanceFile $trial.Prior $priorText
        $priorRuntime=if($mode -eq 'Real'){[IO.File]::ReadAllText((Get-SuitePath $Root 'tray-taskbar.rc'))}else{$priorText}
        foreach($key in @('MediaControls','GlassMetricsEnabled')){
            $fallback=if($key -eq 'MediaControls'){'true'}else{'false'}
            if((Get-TaskbarRCValue $priorRuntime $key $fallback) -ne (Get-TaskbarRCValue $candidatePlan.Taskbar $key $fallback)){$trial.Restart=$true}
        }
    }
    $applied=$false
    try{
        if($mode -eq 'Stopped'){$null=Invoke-DesktopSession Start $Root $candidate}
        elseif($trial.Restart){$null=Restart-SuiteDisplayLayout $Root $candidate ($mode -eq 'Real')}
        else{$null=Invoke-SuiteLiveAppearance $Root $candidate}
        $applied=$true
        $verified=Get-DesktopSession $Root
        if(!$verified.Ready){throw 'The theme preview did not become ready.'}
        $trial.TaskId=$verified.Taskbar[0].Id
    }catch{
        $problem=$_.Exception.Message
        if($applied -or $trial.Restart -or $mode -eq 'Stopped'){
            try{Restore-AuthorPreview $trial}catch{throw "$problem Previous desktop recovery also failed. $($_.Exception.Message)"}
        }
        throw $problem
    }
    return $trial
}
function Confirm-AuthorPreview($Trial,[string]$Path,[string]$Text,[string]$Original) {
    if(!(Test-AuthorPreviewSession $Trial)){throw 'The desktop session changed. Preview this theme again before keeping it.'}
    $theme=Get-AuthorDraft $Trial.Root $Path $Text
    Write-AuthorDraft $Trial.Root $Path $Text $Original
    try{Write-SuiteAppearanceFile (Get-SuitePath $Trial.Root 'selected-skin.txt') ($theme.ThemeId+' (v1)')}
    catch{Write-SuiteAppearanceFile $Path $Original;throw}
}


