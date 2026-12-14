param([Parameter(Mandatory=$true)][string]$OutputPath,[ValidateSet('Debug','Release')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$out=(Resolve-Path $OutputPath).Path
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'Visual Studio C++ tools required'}
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$sources=@('tests/win11/session-tray-service.cpp','litestep/TrayService.cpp','litestep/TrayNotifyIcon.cpp','litestep/TaskbarListHandler.cpp')|ForEach-Object{'"'+(Join-Path $repo $_)+'"'}
$libs=@("bin/${Configuration}_x64/lsapi.lib","utility/bin/${Configuration}_x64/utility.lib")|ForEach-Object{'"'+(Join-Path $repo $_)+'"'}
$runtimeFlags=if($Configuration -eq 'Release'){'/MD /O2 /DNDEBUG /Zi'}else{'/MDd'}
$serviceLink=if($Configuration -eq 'Release'){'/link /DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:session-tray-service.pdb'}else{''}
$controllerFlags=if($Configuration -eq 'Release'){'/MT /O2 /DNDEBUG /Zi'}else{'/Zi'}
$controllerLink=if($Configuration -eq 'Release'){'/DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:tray-session.pdb'}else{'/DEBUG /PDB:tray-session.pdb'}
Push-Location $out
try{
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /LD $runtimeFlags /EHsc /DUNICODE /D_UNICODE /DLSAPI_PRIVATE $($sources -join ' ') /Fe:session-tray-service.dll $($libs -join ' ') ole32.lib user32.lib gdi32.lib shell32.lib shlwapi.lib advapi32.lib uuid.lib userenv.lib $serviceLink"
 if($LASTEXITCODE){throw 'Session tray service build failed'}
 $controller=Join-Path $PSScriptRoot 'tray-session.cpp'
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /std:c++17 $controllerFlags /utf-8 /EHsc /DUNICODE /D_UNICODE `"$controller`" /Fe:tray-session.exe user32.lib gdi32.lib shell32.lib advapi32.lib /link $controllerLink /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
 if($LASTEXITCODE){throw 'Tray session controller build failed'}
}finally{Pop-Location}
