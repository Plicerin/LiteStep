param([string]$OutputPath)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$outDir = Join-Path $repo 'bin/Debug_x64'
if($OutputPath){$outDir=[IO.Path]::GetFullPath($OutputPath)}
New-Item -ItemType Directory -Force $outDir | Out-Null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$vsdev = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
$source = Join-Path $PSScriptRoot 'taskbar-probe.cpp'
Push-Location $outDir
try {
    $command = "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /DUNICODE /D_UNICODE `"$source`" /Fe:taskbar-probe.exe ole32.lib user32.lib shell32.lib comctl32.lib"
    cmd /d /s /c $command
    if ($LASTEXITCODE -ne 0) { throw 'Compatibility probe build failed' }
} finally {
    Pop-Location
}
