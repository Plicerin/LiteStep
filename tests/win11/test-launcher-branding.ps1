#Requires -Version 7.4
# Test the launcher branding in isolation. Run with pwsh -NoProfile -STA.
param([Parameter(Mandatory)][string]$OutputPath)
$ErrorActionPreference='Stop'
$build=[IO.Path]::GetFullPath($OutputPath)
if(Test-Path -LiteralPath $build){throw 'Choose a new folder for the branding preview.'}
& "$PSScriptRoot/build-native-launcher.ps1" -OutputPath $build
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
foreach($size in 16,20,24,28,30,32,36,40,42,48,60,64,72,80,96,128,256){
    $icon=[Drawing.Icon]::ExtractIcon("$build/LiteStep-Launcher.exe",0,$size)
    if(!$icon){throw "No launcher icon at $size px"}
    try{
        $bmp=$icon.ToBitmap()
        try{
            if($bmp.Width -ne $size -or $bmp.Height -ne $size){throw "Wrong icon dimensions at $size px"}
            # Sample the three strokes and the two transparent openings on the square grid.
            foreach($point in @(@(20,8,'FFE8BA70'),@(20,22,'FFC4E1F4'),@(20,36,'FF658FAE'),@(21,15,'00000000'),@(21,29,'00000000'))){
                $pixel=$bmp.GetPixel([int][Math]::Floor($size*$point[0]/44),[int][Math]::Floor($size*$point[1]/44))
                if($pixel.ToArgb().ToString('X8') -ne $point[2]){throw "Incorrect logo at $size px"}
            }
        }finally{$bmp.Dispose()}
    }finally{$icon.Dispose()}
}
Copy-Item -LiteralPath "$PSScriptRoot/launcher/Launcher-Frame.cs" -Destination $build
. "$PSScriptRoot/launcher/Launcher-Frame.ps1"
. "$PSScriptRoot/launcher/Launcher-Accessibility.ps1"
. "$PSScriptRoot/launcher/Launcher-UI.ps1"
Initialize-LauncherFrame $build
$owner=[LiteStep.Slate.LauncherForm]::new()
try{
    $owner.BackColor=[Drawing.Color]::FromArgb(32,40,51)
    $owner.ForeColor=[Drawing.Color]::FromArgb(241,245,250)
    $owner.Font=[Drawing.Font]::new('Segoe UI',10)
    Show-LiteStepAbout $owner $build
}finally{$owner.Dispose()}
$about=[Drawing.Bitmap]::new("$build/About.png")
try{
    $found=$false
    for($x=0;$x -lt $about.Width/3 -and !$found;$x++){
        for($y=[int]($about.Height*0.20);$y -lt $about.Height/2;$y++){
            if($about.GetPixel($x,$y).ToArgb().ToString('X8') -eq 'FFE8BA70'){$found=$true;break}
        }
    }
    if(!$found){throw 'Missing gold stroke in the About preview.'}
}finally{$about.Dispose()}
'PASS: 17 launcher icon sizes and offscreen About preview.'
