#Requires -Version 7.0
param([Parameter(Mandatory=$true)][string]$SourceDirectory,[Parameter(Mandatory=$true)][string]$OutputPath)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath $SourceDirectory).Path
$revision=& git -c "safe.directory=$repo" -C $repo rev-parse HEAD
if($LASTEXITCODE -ne 0 -or $revision -ne 'd6f46d74691efd15372f97b9d8cf1279c8f5fbbf'){throw 'Unexpected nModules revision'}
New-Item -ItemType Directory -Force $OutputPath | Out-Null
$output=(Resolve-Path $OutputPath).Path
$source=Join-Path $output 'source'
New-Item -ItemType Directory -Force $source | Out-Null
$archive=Join-Path $output 'source.tar'
& git -c "safe.directory=$repo" -C $repo archive --format=tar "--output=$archive" HEAD
if($LASTEXITCODE -ne 0){throw 'Source export failed'}
& tar -xf $archive -C $source
if($LASTEXITCODE -ne 0){throw 'Source extraction failed'}
$header=Join-Path $source 'nShared/Window.hpp'
[IO.File]::WriteAllText($header,([IO.File]::ReadAllText($header).Replace('#include <map>',"#include <map>`r`n#include <string>")))
& (Join-Path $PSScriptRoot 'patch-legacy-nicon.ps1') -Source $source
$vswhere="${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ build tools are required.' }
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $vs 'MSBuild/Current/Bin/MSBuild.exe'))
$start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
# Canonical Path casing and no reusable nodes avoid duplicate PATH/Path inherited
# by old .NET MSBuild tasks from the host's environment.
$start.Environment.Clear()
foreach ($entry in [Environment]::GetEnvironmentVariables().GetEnumerator()) {
    if ($entry.Key -ine 'Path') { $start.Environment[$entry.Key]=[string]$entry.Value }
}
$start.Environment['Path']=$env:Path
foreach ($arg in @((Join-Path $source 'nIcon/nIcon.vcxproj'),'/m:1','/nr:false','/v:minimal','/p:Configuration=Release','/p:Platform=x64','/p:PlatformArchitecture=64','/p:PlatformToolset=v143','/p:WindowsTargetPlatformVersion=10.0',('/p:SolutionDir='+$source+'/'),('/p:OutDir='+$output+'/'),'/p:WholeProgramOptimization=false')) { $start.ArgumentList.Add($arg) }
$build=[Diagnostics.Process]::Start($start)
$stdout=$build.StandardOutput.ReadToEndAsync();$stderr=$build.StandardError.ReadToEndAsync();$build.WaitForExit()
[IO.File]::WriteAllText((Join-Path $output 'build.log'),$stdout.Result+$stderr.Result)
if ($build.ExitCode) { Get-Content (Join-Path $output 'build.log') -Tail 30; throw 'Legacy nIcon compatibility build failed.' }
Copy-Item -LiteralPath (Join-Path $output 'nIcon.dll') -Destination (Join-Path $output 'nIcon-compat.dll') -Force
[pscustomobject]@{SourceRevision=$revision;Module='legacy nIcon';Platform='x64';Toolset='v143';SHA256=(Get-FileHash (Join-Path $output 'nIcon-compat.dll')).Hash;BuildAdjustment='Validated folder binding and lifecycle; module-local loading; optional persistent icon positions and drag handling';PositionSourceSHA256=(Get-FileHash (Join-Path $source 'nIcon/TileGroup.cpp')).Hash;FolderBindingSHA256=(Get-FileHash (Join-Path $source 'nIcon/icon-folder-binding.hpp')).Hash} | ConvertTo-Json | Set-Content (Join-Path $output 'nIcon-compat-build.json')
