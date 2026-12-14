#Requires -Version 7.0
param([Parameter(Mandatory)][string]$SourceDirectory,[Parameter(Mandatory)][string]$OutputPath)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath $SourceDirectory).Path
$revision=& git -c "safe.directory=$repo" -C $repo rev-parse HEAD
if($LASTEXITCODE -ne 0 -or $revision -ne 'd6f46d74691efd15372f97b9d8cf1279c8f5fbbf'){throw 'Expected pinned pre-Rewrite nModules revision'}
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$output=(Resolve-Path $OutputPath).Path
$source=Join-Path $output 'source'
New-Item -ItemType Directory -Force $source | Out-Null
$archive=Join-Path $output 'source.tar'
& git -c "safe.directory=$repo" -C $repo archive --format=tar "--output=$archive" HEAD
if($LASTEXITCODE){throw 'Source export failed'}
& tar -xf $archive -C $source
if($LASTEXITCODE){throw 'Source extraction failed'}
$header=Join-Path $source 'nShared/Window.hpp'
$text=[IO.File]::ReadAllText($header).Replace('#include <map>',"#include <map>`r`n#include <string>")
[IO.File]::WriteAllText($header,$text)
$header=Join-Path $source 'nClock/Clock.hpp'
$text=[IO.File]::ReadAllText($header)
if($text -notmatch 'Base,\s+Count'){throw 'Unexpected clock state declaration'}
$text=[regex]::Replace($text,'Base,\s+Count',"Base,`r`n    Hover,`r`n    Pressed,`r`n    Count")
[IO.File]::WriteAllText($header,$text)
$clock=Join-Path $source 'nClock/Clock.cpp'
$text=[IO.File]::ReadAllText($clock)
if(-not $text.Contains('mStateRender.Load(mSettings);') -or -not $text.Contains('  case WM_TIMER:')){throw 'Unexpected clock implementation'}
$text=$text.Replace('mStateRender.Load(mSettings);', @'
StateRender<States>::InitData init([](StateRender<States>::InitData &states) {
    states[States::Hover].prefix = L"Hover";
    states[States::Pressed].prefix = L"Pressed";
  });
  mStateRender.Load(init, mSettings);
'@)
$interaction=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'clock-interaction.cpp.inc'))
$interaction+="`r`n"+[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'clock-print-client.cpp.inc'))
$text=$text.Replace('  case WM_TIMER:', $interaction+"`r`n  case WM_TIMER:")
[IO.File]::WriteAllText($clock,$text)
$vswhere="${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'Visual Studio C++ build tools are required'}
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $vs 'MSBuild/Current/Bin/MSBuild.exe'))
$start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
$start.Environment.Clear()
foreach($entry in [Environment]::GetEnvironmentVariables().GetEnumerator()){
    if($entry.Key -ine 'Path'){$start.Environment[$entry.Key]=[string]$entry.Value}
}
$start.Environment['Path']=$env:Path
foreach($arg in @((Join-Path $source 'nClock/nClock.vcxproj'),'/m:1','/nr:false','/v:minimal','/p:Configuration=Release','/p:Platform=x64','/p:PlatformArchitecture=64','/p:PlatformToolset=v143','/p:WindowsTargetPlatformVersion=10.0',('/p:SolutionDir='+$source+'/'),('/p:OutDir='+$output+'/'),'/p:WholeProgramOptimization=false')){$start.ArgumentList.Add($arg)}
$build=[Diagnostics.Process]::Start($start)
$stdout=$build.StandardOutput.ReadToEndAsync();$stderr=$build.StandardError.ReadToEndAsync();$build.WaitForExit()
[IO.File]::WriteAllText((Join-Path $output 'build.log'),$stdout.Result+$stderr.Result)
if($build.ExitCode){Get-Content (Join-Path $output 'build.log') -Tail 30;throw 'Clock compatibility build failed'}
Copy-Item -LiteralPath (Join-Path $output 'nClock.dll') -Destination (Join-Path $output 'nClock-compat.dll') -Force
[pscustomobject]@{SourceRevision=$revision;Module='legacy nClock, pre-Rewrite';Toolset='v143';Platform='x64';SHA256=(Get-FileHash (Join-Path $output 'nClock-compat.dll')).Hash;InteractionSHA256=(Get-FileHash (Join-Path $PSScriptRoot 'clock-interaction.cpp.inc')).Hash;BuildAdjustment='Owned preloaded normal/hover/pressed state renderers, cancellation reset; no cross-module brush mutation'} | ConvertTo-Json | Set-Content (Join-Path $output 'nClock-compat-build.json')
Write-Output "Built x64 native clock states: $output/nClock-compat.dll"
