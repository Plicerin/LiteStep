param([Parameter(Mandatory)][string]$Destination,[string]$NativeHelperPath)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
. "$PSScriptRoot/../tests/win11/launcher/Dock-Integration.ps1"
New-Item -ItemType Directory -Force $Destination | Out-Null
if(-not $NativeHelperPath){
    $NativeHelperPath=Join-Path ([IO.Path]::GetFullPath($Destination)) 'LiteStepDock.exe'
    $vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
    $sourceCpp=[IO.Path]::GetFullPath("$PSScriptRoot/../tests/win11/native-shell-helper.cpp")
    Push-Location $Destination
    try{
        cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 /EHsc /DUNICODE /D_UNICODE `"$sourceCpp`" /Fe:`"$NativeHelperPath`" ole32.lib user32.lib shell32.lib /link /MANIFEST:EMBED /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
        if($LASTEXITCODE){throw 'Native dock shortcut helper did not build'}
    }finally{Pop-Location}
}
$source=Join-Path $PSScriptRoot '../assets/dock/Obsidian_SLATE_Dock_4.1.rmskin'
$expected='AF7B1093BD9A7C12647B300C5531BC6DD09720C7D28C67402C933B7BA8A73F26'
if((Get-FileHash -LiteralPath $source).Hash -ne $expected){throw 'Unexpected source dock package'}
$bytes=[IO.File]::ReadAllBytes($source)
# Rainmeter package footer: archive size (uint64), flags, "RMSKIN\0".
$footer=[byte[]]$bytes[($bytes.Length-16)..($bytes.Length-1)]
if([Text.Encoding]::ASCII.GetString($footer,9,7) -ne ("RMSKIN"+[char]0) -or
   [BitConverter]::ToUInt64($footer,0) -ne ($bytes.Length-16)){throw 'Invalid Rainmeter package footer'}
$inputZip=[IO.Compression.ZipFile]::OpenRead($source)
$memory=[IO.MemoryStream]::new()
$outputZip=[IO.Compression.ZipArchive]::new($memory,[IO.Compression.ZipArchiveMode]::Create,$true)
$patched=$false
try{
    foreach($entry in $inputZip.Entries){
        $copy=$outputZip.CreateEntry($entry.FullName,[IO.Compression.CompressionLevel]::Optimal)
        $copy.LastWriteTime=$entry.LastWriteTime
        $outputStream=$copy.Open()
        try{
            if($entry.FullName -eq 'Skins/ObsidianGlassDock/ObsidianGlassDock.ini' -or $entry.FullName -eq 'Skins/ObsidianGlassDock/@Resources/Motion.lua'){
                $reader=[IO.StreamReader]::new($entry.Open())
                try{$text=$reader.ReadToEnd()}finally{$reader.Dispose()}
                $isSkin=$entry.FullName.EndsWith('.ini')
                $text=if($isSkin){ConvertTo-SlateDockIntegration $text}else{ConvertTo-SlateDockMotion $text}
                $encoding=if($isSkin){[Text.Encoding]::Unicode}else{[Text.UTF8Encoding]::new($false)}
                $writer=[IO.StreamWriter]::new($outputStream,$encoding,1024,$true)
                try{$writer.Write($text)}finally{$writer.Dispose()}
                $patched=$true
            }else{
                $inputStream=$entry.Open()
                try{$inputStream.CopyTo($outputStream)}finally{$inputStream.Dispose()}
            }
        }finally{$outputStream.Dispose()}
    }
    $helper=$outputZip.CreateEntry('Skins/ObsidianGlassDock/@Resources/LiteStepDock.exe')
    $stream=$helper.Open();$input=[IO.File]::OpenRead($NativeHelperPath)
    try{$input.CopyTo($stream)}finally{$input.Dispose();$stream.Dispose()}
    foreach($notice in @('MIT.txt','CC0-1.0.txt','SCOPE.md')){
        $entry=$outputZip.CreateEntry('Skins/ObsidianGlassDock/@Resources/Licenses/'+$notice)
        $stream=$entry.Open();$noticeInput=[IO.File]::OpenRead((Join-Path $PSScriptRoot ('../LICENSES/'+$notice)))
        try{$noticeInput.CopyTo($stream)}finally{$noticeInput.Dispose();$stream.Dispose()}
    }
}finally{$outputZip.Dispose();$inputZip.Dispose()}
try{
    if(-not $patched){throw 'Dock configuration missing'}
    [BitConverter]::GetBytes([uint64]$memory.Length).CopyTo($footer,0)
    New-Item -ItemType Directory -Force $Destination | Out-Null
    $target=Join-Path $Destination 'Obsidian_SLATE_Dock_4.1.rmskin'
    $file=[IO.File]::Create($target)
    try{$memory.Position=0;$memory.CopyTo($file);$file.Write($footer,0,$footer.Length)}finally{$file.Dispose()}
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot '../assets/dock/README.md') -Destination $Destination
    [IO.File]::WriteAllText((Join-Path $Destination 'slate-integration.enabled'),'SLATE dock integration v1')
    @{sourceSha256=$expected;packageSha256=(Get-FileHash $target).Hash;version='4.1';integrationVersion=1;codeLicense='MIT';artworkLicense='CC0-1.0';changes=@('Native dock shortcuts','Shared geometry, fullscreen visibility and palette','Original artwork retained','Owner-approved MIT and CC0 notices included')} |
        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Destination 'dock-manifest.json') -Encoding utf8
}finally{$memory.Dispose()}
