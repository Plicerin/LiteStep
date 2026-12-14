param([Parameter(Mandatory=$true)][string]$OutputPath,[ValidateSet('Debug','Release')][string]$Configuration='Debug')
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$out=(Resolve-Path $OutputPath).Path
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'Visual Studio C++ tools required'}
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$source=Join-Path $PSScriptRoot '../modules/TaskIcons/Resolver.cpp'
$compileFlags=if($Configuration -eq 'Release'){'/MT /O2 /DNDEBUG /Zi'}else{'/Zi'}
$linkFlags=if($Configuration -eq 'Release'){'/DEBUG:FULL /OPT:REF /OPT:ICF /PDBALTPATH:task-icon-resolver.pdb'}else{'/DEBUG'}
Push-Location $out
try{
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 $compileFlags /DUNICODE /D_UNICODE `"$source`" /Fe:task-icon-resolver.exe user32.lib gdi32.lib shell32.lib ole32.lib propsys.lib uuid.lib /link $linkFlags /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup"
 if($LASTEXITCODE){throw 'Task icon resolver build failed'}
}finally{Pop-Location}
