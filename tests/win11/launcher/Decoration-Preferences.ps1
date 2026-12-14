# Saved selection only. This helper never starts/restarts LiteStep, changes RC
# files, attaches to applications, or invokes the retired decoration renderer.
function Read-LauncherDecorationPreferences([string]$Root) {
    $path=Join-Path $Root 'decoration-preferences.json'
    if(-not(Test-Path -LiteralPath $path)){return @{schema=1;Mode='Off';Notepad=$true;Explorer=$true}}
    $p=[IO.File]::ReadAllText($path)|ConvertFrom-Json -AsHashtable
    if($p -isnot [Collections.IDictionary] -or $p.Count -ne 4 -or ($p.schema -isnot [int] -and $p.schema -isnot [long]) -or $p.schema -ne 1 -or $p.Mode -cnotin @('Off','SLATE','EMBER','AERO') -or $p.Notepad -isnot [bool] -or $p.Explorer -isnot [bool]){throw 'Invalid decoration preferences. Choose Off / SLATE / EMBER / AERO and save again.'}
    return $p
}
function Save-LauncherDecorationPreferences([string]$Root,[ValidateSet('Off','SLATE','EMBER','AERO')][string]$Mode,[bool]$Notepad,[bool]$Explorer) {
    $Mode=if($Mode -eq 'Off'){'Off'}else{$Mode.ToUpperInvariant()}
    $path=Join-Path $Root 'decoration-preferences.json'
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($Root))
    $temp=$path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        [IO.File]::WriteAllText($temp,(@{schema=1;Mode=$Mode;Notepad=$Notepad;Explorer=$Explorer}|ConvertTo-Json))
        if(Test-Path -LiteralPath $path){[IO.File]::Replace($temp,$path,[NullString]::Value)}else{[IO.File]::Move($temp,$path)}
    } finally {if(Test-Path -LiteralPath $temp){Remove-Item -LiteralPath $temp}}
}
function Get-LauncherDecorationCommand([string]$Root,[switch]$Automatic) {
    $p=Read-LauncherDecorationPreferences $Root
    if($p.Mode -eq 'Off'){throw 'Decorations are Off. Select SLATE, EMBER or AERO and save before testing.'}
    if(-not $p.Notepad -and -not $p.Explorer){throw 'Choose at least one application before testing.'}
    $folder=Join-Path $Root 'decorations';$exe=Join-Path $folder 'SlateDecorations.exe'
    if(-not(Test-Path -LiteralPath $exe -PathType Leaf)){throw 'The decoration module is not installed.'}
    if(-not(Test-Path -LiteralPath (Join-Path $folder ('Themes/'+$p.Mode+'/decoration.ini')))){throw 'The selected decoration design is missing.'}
    if($Automatic){
        foreach($file in @('Notepad/SlateNotepadTap.dll','Notepad/SlateNotepadPrototype.exe','Explorer-v2/SlateExplorerTap.dll','Explorer-v2/SlateExplorerAttach.exe')){
            $path=Join-Path $folder "Automatic/$file"
            if(![IO.File]::Exists($path) -or ![IO.FileInfo]::new($path).Length){throw "Missing automatic decoration adapter file: $file"}
        }
    }
    $prefix=if($Automatic){'--automatic --preferences "'}else{'--preferences "'}
    return @{FilePath=$exe;ArgumentList=($prefix+[IO.Path]::GetFullPath((Join-Path $Root 'decoration-preferences.json'))+'"');WorkingDirectory=$folder}
}
function Remove-RetiredDecorationSettings([string]$Text){
    # Migrate old saved RC text in memory, including quoted and path-qualified loads.
    return [regex]::Replace($Text,'(?im)^[ \t]*(?:Window(?:Skin|Decorations)Enabled\b[^\r\n]*|LoadModule[ \t]+"?(?:[^"\r\n]*[\\/])?WindowDecorations\.dll"?(?=[ \t;\r\n]|$)[^\r\n]*)\r?\n?', '')
}
function ConvertTo-SuiteDecorationTaskbar([string]$Text,[string]$Root){
    $Text=Remove-RetiredDecorationSettings $Text
    $Text=[regex]::Replace($Text,'(?im)^[ \t]*(?:SlateDecorationsEnabled\b|LoadModule[ \t]+"?decorations[\\/]SlateDecorations\.dll"?)[^\r\n]*\r?\n?', '')
    $Text=[regex]::Replace($Text,'(?ms)^; BEGIN OPTIONAL DECORATIONS\r?\n.*?^; END OPTIONAL DECORATIONS\r?\n?','')
    $p=Read-LauncherDecorationPreferences $Root
    if($p.Mode -eq 'Off' -or (-not $p.Notepad -and -not $p.Explorer)){return $Text}
    $null=Get-LauncherDecorationCommand $Root -Automatic
    $dll=Join-Path $Root 'decorations/SlateDecorations.dll'
    if(-not(Test-Path -LiteralPath $dll)){throw 'The optional decoration loader is missing.'}
    # The loader accepts this exact app-relative path, not arbitrary absolute paths.
    return $Text.TrimEnd()+"`r`n; BEGIN OPTIONAL DECORATIONS`r`nSlateDecorationsEnabled true`r`nLoadModule `"decorations\SlateDecorations.dll`"`r`n; END OPTIONAL DECORATIONS`r`n"
}
