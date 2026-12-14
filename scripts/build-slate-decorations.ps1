param([Parameter(Mandatory)][string]$OutputPath,[Parameter(Mandatory)][string]$ProjectionPath)
$ErrorActionPreference='Stop'
$out=[IO.Path]::GetFullPath($OutputPath)
$source=(Resolve-Path "$PSScriptRoot/../modules/SlateDecorations").Path
$shared=(Resolve-Path "$PSScriptRoot/../tests/win11/notepad-slate-prototype").Path
$explorer=(Resolve-Path "$PSScriptRoot/../tests/win11/explorer-slate-prototype").Path
$projection=(Resolve-Path $ProjectionPath).Path
foreach($leaf in @('','Notepad','Explorer')){[void][IO.Directory]::CreateDirectory((Join-Path $out $leaf))}
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
Push-Location $out
try {
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /O2 /MT /DUNICODE /D_UNICODE /LD `"$source/module.cpp`" /Fe:SlateDecorations.dll /link /DEF:`"$source/module.def`" user32.lib ole32.lib"
 if($LASTEXITCODE){throw 'Combined module build failed'}
 cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /O2 /MT /DUNICODE /D_UNICODE `"$source/theme-tool.cpp`" /Fe:DecorationThemeTool.exe user32.lib gdi32.lib gdiplus.lib comctl32.lib dwmapi.lib"
 if($LASTEXITCODE){throw 'Decoration theme validation tool build failed'}
 foreach($flavor in @('Manual','Automatic')){foreach($adapter in @('Notepad','Explorer')){
  $folder=if($flavor -eq 'Automatic'){Join-Path $out ('Automatic/'+$(if($adapter -eq 'Explorer'){'Explorer-v2'}else{$adapter}))}else{Join-Path $out $adapter}
  [void][IO.Directory]::CreateDirectory($folder);Push-Location $folder
  try {
   $define=if($adapter -eq 'Explorer'){'/DSLATE_EXPLORER'}else{''}
   $autoDefine=if($flavor -eq 'Automatic'){'/DSLATE_AUTOMATIC'}else{''}
   $hostFile=if($adapter -eq 'Explorer'){Join-Path $explorer 'host.cpp'}else{Join-Path $shared 'host.cpp'}
   $hostExe=if($adapter -eq 'Explorer'){'SlateExplorerAttach.exe'}else{'SlateNotepadPrototype.exe'}
   cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /O2 /MT /DUNICODE /D_UNICODE /DSLATE_MANAGED $autoDefine `"$hostFile`" /Fe:$hostExe user32.lib ole32.lib oleaut32.lib shlwapi.lib uuid.lib"
   if($LASTEXITCODE){throw "$adapter host build failed"}
   cmd /d /s /c "`"$dev`" -no_logo -arch=x64 -host_arch=x64 && cl /nologo /EHsc /std:c++17 /O2 /MT /DUNICODE /D_UNICODE /DSLATE_MANAGED $autoDefine $define /I`"$projection`" /LD `"$shared/tap.cpp`" /Fe:Slate$($adapter)Tap.dll /link /DEF:`"$shared/tap.def`" user32.lib ole32.lib oleaut32.lib dwmapi.lib runtimeobject.lib comctl32.lib gdi32.lib gdiplus.lib"
   if($LASTEXITCODE){throw "$adapter TAP build failed"}
  } finally {Pop-Location}
 }}
} finally {Pop-Location}
& "$PSScriptRoot/build-decoration-controller.ps1" -OutputPath $out
[IO.File]::WriteAllText((Join-Path $out 'Automatic/Explorer-v2/adapter-protocol.txt'),'2')
Copy-Item -LiteralPath (Join-Path $source 'README.md') -Destination (Join-Path $out 'README.md') -Force
foreach($theme in Get-ChildItem -LiteralPath (Join-Path $source 'themes') -Directory){$folder=Join-Path (Join-Path $out 'Themes') $theme.Name;[void][IO.Directory]::CreateDirectory($folder);Copy-Item -LiteralPath (Join-Path $theme.FullName 'decoration.ini') -Destination (Join-Path $folder 'decoration.ini') -Force}
Copy-Item -LiteralPath (Join-Path $source 'THEME-SPEC-v1.md') -Destination (Join-Path $out 'THEME-SPEC-v1.md') -Force
