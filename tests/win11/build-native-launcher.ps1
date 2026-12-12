param([Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference='Stop'
[void][IO.Directory]::CreateDirectory($OutputPath)
$destination=(Resolve-Path $OutputPath).Path
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'Visual Studio C++ tools required'}
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$source=Join-Path $PSScriptRoot 'native-launcher.cpp'
& "$PSScriptRoot/branding/build-icon.ps1" -Destination "$destination/LiteStep.ico"
'101 ICON "LiteStep.ico"' | Set-Content -Encoding ascii -LiteralPath "$destination/brand.rc"
Push-Location $destination
try{
    cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && rc /nologo brand.rc && cl /nologo /std:c++17 /EHsc /O2 `"$source`" /Fe:LiteStep-Launcher.exe user32.lib shell32.lib ole32.lib /link brand.res /SUBSYSTEM:WINDOWS /MANIFEST:EMBED"
    if($LASTEXITCODE){throw 'Native launcher build failed'}
    Copy-Item -LiteralPath 'LiteStep-Launcher.exe' -Destination 'LiteStep-Frame-Preview.exe' -Force
    cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 /utf-8 /EHsc /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX /W4 /LD `"$PSScriptRoot/launcher-frame.cpp`" /Fe:SlateLauncherFrame.dll /link brand.res user32.lib gdi32.lib dwmapi.lib comctl32.lib gdiplus.lib uxtheme.lib"
    if($LASTEXITCODE){throw 'Cooperative launcher frame build failed'}
}finally{Pop-Location}
