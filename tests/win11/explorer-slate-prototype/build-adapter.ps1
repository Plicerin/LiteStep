param([Parameter(Mandatory)][string]$OutputPath,[Parameter(Mandatory)][string]$ProjectionPath,[switch]$SkipTap)
$ErrorActionPreference='Stop'
$out=[IO.Path]::GetFullPath($OutputPath);[void][IO.Directory]::CreateDirectory($out)
$projection=(Resolve-Path $ProjectionPath).Path
$shared=Join-Path (Split-Path $PSScriptRoot -Parent) 'notepad-slate-prototype'
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
Push-Location $out
try {
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /MT /DUNICODE /D_UNICODE `"$PSScriptRoot/host.cpp`" /Fe:SlateExplorerAttach.exe user32.lib ole32.lib oleaut32.lib shlwapi.lib uuid.lib"
 if($LASTEXITCODE){throw 'Explorer attach host build failed'}
 if(-not $SkipTap){
  cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /MT /DUNICODE /D_UNICODE /DSLATE_EXPLORER /I`"$projection`" /LD `"$shared/tap.cpp`" /Fe:SlateExplorerTap.dll /link /DEF:`"$shared/tap.def`" user32.lib ole32.lib oleaut32.lib dwmapi.lib runtimeobject.lib comctl32.lib gdi32.lib gdiplus.lib"
  if($LASTEXITCODE){throw 'Explorer adapter DLL build failed'}
 }elseif(-not (Test-Path (Join-Path $out 'SlateExplorerTap.dll'))){throw 'SkipTap requires an already built adapter DLL'}
} finally {Pop-Location}
$framework=Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319'
$refs=@('System.dll','System.Core.dll','System.Drawing.dll','System.Windows.Forms.dll','System.Web.Extensions.dll') | ForEach-Object { '/reference:'+(Join-Path $framework $_) }
$refs+=@('UIAutomationClient.dll','UIAutomationTypes.dll','WindowsBase.dll') | ForEach-Object { '/reference:'+(Join-Path $framework ('WPF/'+$_)) }
& (Join-Path $framework 'csc.exe') /nologo /target:winexe /platform:x64 /optimize+ /warnaserror+ /main:ExplorerPreview @refs ('/out:'+(Join-Path $out 'SlateExplorerPreview.exe')) (Join-Path $PSScriptRoot 'ExplorerCheck.cs') (Join-Path $PSScriptRoot 'ExplorerPreview.cs')
if($LASTEXITCODE){throw 'Explorer preview controller build failed'}
