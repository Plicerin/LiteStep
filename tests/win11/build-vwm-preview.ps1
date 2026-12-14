param([Parameter(Mandatory=$true)][string]$OutputPath, [switch]$SkipCustomFixture)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$destination=(Resolve-Path $OutputPath).Path
$module=(Resolve-Path (Join-Path $PSScriptRoot '../../modules/nVWM/nVWM.cpp')).Path
$recovery=(Resolve-Path (Join-Path $PSScriptRoot '../../modules/nVWM/recovery-main.cpp')).Path
$fixture=Join-Path $PSScriptRoot 'vwm-application-fixture.cpp'
$hostSource=Join-Path $PSScriptRoot 'vwm-test-host.cpp'
$vswhere="${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'Visual Studio C++ tools not found'}
$vsdev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
Push-Location $destination
try {
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 /W4 /EHsc /MT /DUNICODE /D_UNICODE /LD `"$module`" /Fe:nVWM-preview.dll user32.lib dwmapi.lib"
    if($LASTEXITCODE -ne 0){throw 'nVWM preview module build failed'}
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 /W4 /EHsc /MT /DUNICODE /D_UNICODE `"$recovery`" /Fe:vwm-recovery.exe user32.lib /link /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
    if($LASTEXITCODE -ne 0){throw 'VWM recovery helper build failed'}
    if(-not $SkipCustomFixture){
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 /W4 /EHsc /MT /DUNICODE /D_UNICODE `"$fixture`" /Fe:vwm-application-fixture.exe user32.lib /link /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
    if($LASTEXITCODE -ne 0){throw 'VWM application fixture build failed'}
    }
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 /W4 /EHsc /MT /DUNICODE /D_UNICODE `"$hostSource`" /Fe:vwm-test-host.exe user32.lib gdi32.lib ole32.lib dwmapi.lib /link /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
    if($LASTEXITCODE -ne 0){throw 'VWM test host build failed'}
} finally {Pop-Location}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'vwm-preview.rc') -Destination (Join-Path $destination 'step.rc') -Force
