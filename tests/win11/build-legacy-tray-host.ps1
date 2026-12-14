param(
    [Parameter(Mandatory=$true)][string]$NModulesPath,
    [Parameter(Mandatory=$true)][string]$OutputPath
)
$ErrorActionPreference = 'Stop'
$headers = (Resolve-Path (Join-Path $NModulesPath 'headers')).Path
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$destination = (Resolve-Path $OutputPath).Path
$source = Join-Path $PSScriptRoot 'legacy-tray-host.cpp'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$vsdev = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
Push-Location $destination
try {
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /DUNICODE /D_UNICODE /I`"$headers`" `"$source`" /Fe:legacy-tray-host.exe ole32.lib user32.lib gdi32.lib shell32.lib"
    if ($LASTEXITCODE -ne 0) { throw 'Legacy tray host build failed' }
} finally { Pop-Location }
