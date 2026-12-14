param([Parameter(Mandatory)][string]$OutputPath,[switch]$Test)
$ErrorActionPreference='Stop'
[void][IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($OutputPath));$out=(Resolve-Path $OutputPath).Path
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
Push-Location $out
try {
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /utf-8 /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX /W4 `"$PSScriptRoot/main.cpp`" /Fe:SlateFramePrototype.exe /link /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup user32.lib gdi32.lib dwmapi.lib comctl32.lib gdiplus.lib uxtheme.lib"
 if($LASTEXITCODE){throw 'Cooperative frame prototype build failed'}
 if($Test){& "$PSScriptRoot/test.ps1" -Directory $out}
}finally {Pop-Location}
