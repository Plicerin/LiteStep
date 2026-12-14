param(
    [Parameter(Mandatory=$true)][string]$NModulesPath,
    [Parameter(Mandatory=$true)][string]$OutputPath,
    [string]$TrayCompatibilityPath,
    [string]$PopupCompatibilityPath,
    [string]$SessionTrayPath,
    [string]$IconCompatibilityPath,
    [string]$ClockCompatibilityPath,
    [ValidateSet('Debug','Release')][string]$Configuration='Debug'
)
$ErrorActionPreference = 'Stop'
if($SessionTrayPath -and [IO.Path]::GetFileName($SessionTrayPath) -ine 'session-tray-service.dll'){
    throw 'SessionTrayPath must point to session-tray-service.dll, not the tray-session controller executable.'
}
$headers = (Resolve-Path (Join-Path $NModulesPath 'headers')).Path
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$destination = (Resolve-Path $OutputPath).Path
$compatHash=''
if($TrayCompatibilityPath){
    $compatHash=(Get-FileHash -LiteralPath $TrayCompatibilityPath -Algorithm SHA256).Hash
}
$forcedHeader=Join-Path $destination 'tray-compat-build.h'
[IO.File]::WriteAllText($forcedHeader,('#define PREVIEW_NTRAY_COMPAT_SHA256 "'+$compatHash+'"'))
$popupHash=if($PopupCompatibilityPath){(Get-FileHash -LiteralPath $PopupCompatibilityPath -Algorithm SHA256).Hash}else{''}
[IO.File]::AppendAllText($forcedHeader,"`r`n"+('#define PREVIEW_NPOPUP_COMPAT_SHA256 "'+$popupHash+'"'))
$sessionHash=if($SessionTrayPath){(Get-FileHash -LiteralPath $SessionTrayPath -Algorithm SHA256).Hash}else{''}
[IO.File]::AppendAllText($forcedHeader,"`r`n"+('#define PREVIEW_SESSION_TRAY_SHA256 "'+$sessionHash+'"'))
$source = Join-Path $PSScriptRoot 'popup-module-host.cpp'
$clockHash=if($ClockCompatibilityPath){(Get-FileHash -LiteralPath $ClockCompatibilityPath -Algorithm SHA256).Hash}else{''}
[IO.File]::AppendAllText($forcedHeader,"`r`n"+('#define PREVIEW_NCLOCK_COMPAT_SHA256 "'+$clockHash+'"'))
$iconHash=if($IconCompatibilityPath){(Get-FileHash -LiteralPath $IconCompatibilityPath -Algorithm SHA256).Hash}else{''}
[IO.File]::AppendAllText($forcedHeader,"`r`n"+('#define PREVIEW_NICON_COMPAT_SHA256 "'+$iconHash+'"'))
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$vsdev = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$releaseFlags=if($Configuration -eq 'Release'){'/MT /O2 /DNDEBUG /Zi'}else{''}
$hostLink=if($Configuration -eq 'Release'){'/DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:popup-module-host.pdb'}else{''}
$helperLink=if($Configuration -eq 'Release'){'/DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:native-shell-helper.pdb'}else{''}
Push-Location $destination
try {
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 $releaseFlags /EHsc /DUNICODE /D_UNICODE /FI`"$forcedHeader`" /I`"$headers`" `"$source`" /Fe:popup-module-host.exe ole32.lib user32.lib gdi32.lib shell32.lib shlwapi.lib comctl32.lib windowsapp.lib /link $hostLink /MANIFEST:EMBED /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
    if ($LASTEXITCODE -ne 0) { throw 'Original popup host build failed' }
    $helperSource=Join-Path $PSScriptRoot 'native-shell-helper.cpp'
    cmd /d /s /c "`"$vsdev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 $releaseFlags /EHsc /DUNICODE /D_UNICODE `"$helperSource`" /Fe:native-shell-helper.exe ole32.lib user32.lib shell32.lib /link $helperLink /MANIFEST:EMBED /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
    if ($LASTEXITCODE -ne 0) { throw 'Native shell helper build failed' }
    @{Schema=1;HostSha256=(Get-FileHash 'popup-module-host.exe').Hash;Services=@('audio-media-v1','primary-bar-v1','bar-layer-v1','native-run-v1','native-shell-v1','live-appearance-v1','popup-brand-v1','recent-programs-v1','native-capture-v1','native-session-v1','icon-arrange-v1','native-notifications-v1','native-volume-v1','native-workspace-selector-v1')} | ConvertTo-Json | Set-Content -LiteralPath 'module-services.json' -Encoding UTF8
} finally { Pop-Location }
