param([Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$destination = (Resolve-Path $OutputPath).Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$vsdev = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$sources = @('tests/win11/tray-service-integration.cpp','litestep/TrayService.cpp','litestep/TrayNotifyIcon.cpp','litestep/TaskbarListHandler.cpp') | ForEach-Object { '"' + (Join-Path $repo $_) + '"' }
$libraries = @('bin/Debug_x64/lsapi.lib','utility/bin/Debug_x64/utility.lib') | ForEach-Object { '"' + (Join-Path $repo $_) + '"' }
Push-Location $destination
try {
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /MDd /EHsc /DUNICODE /D_UNICODE /DLSAPI_PRIVATE $($sources -join ' ') /Fe:tray-service-integration.exe $($libraries -join ' ') ole32.lib user32.lib gdi32.lib shell32.lib shlwapi.lib advapi32.lib uuid.lib userenv.lib"
    if ($LASTEXITCODE -ne 0) { throw 'Tray service integration build failed' }
} finally { Pop-Location }
