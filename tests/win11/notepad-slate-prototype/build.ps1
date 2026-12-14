param([Parameter(Mandatory)][string]$OutputPath)
$ErrorActionPreference='Stop'
[void][IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($OutputPath))
$out=(Resolve-Path $OutputPath).Path
$projection=Join-Path (Split-Path $out -Parent) 'generated'
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
Push-Location $out
try {
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /MT /DUNICODE /D_UNICODE `"$PSScriptRoot/host.cpp`" /Fe:SlateNotepadPrototype.exe user32.lib ole32.lib"
 if($LASTEXITCODE){throw 'Prototype host build failed'}
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /MT /DUNICODE /D_UNICODE /I`"$projection`" /LD `"$PSScriptRoot/tap.cpp`" /Fe:SlateNotepadTap.dll /link /DEF:`"$PSScriptRoot/tap.def`" user32.lib ole32.lib oleaut32.lib dwmapi.lib runtimeobject.lib comctl32.lib gdi32.lib gdiplus.lib"
 if($LASTEXITCODE){throw 'Prototype TAP build failed'}
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /MT /DUNICODE /D_UNICODE `"$PSScriptRoot/preview-launcher.cpp`" /Fe:SlateNotepadPreview.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib gdiplus.lib shell32.lib"
 if($LASTEXITCODE){throw 'Manual preview controller build failed'}
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'preserve-session.ps1') -Destination (Join-Path $out 'preserve-session.ps1') -Force
} finally {Pop-Location}
