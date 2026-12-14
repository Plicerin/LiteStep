#Requires -Version 7.0
# Build only. Never starts the DLLs or changes an installed desktop.
param([Parameter(Mandatory)][string]$NModulesPath,[Parameter(Mandatory)][string]$LsapiLib,[Parameter(Mandatory)][string]$BuildRoot,
      [ValidateSet('Prepare','Build','All')][string]$Phase='All')
$ErrorActionPreference='Stop'
$pin='d6f46d74691efd15372f97b9d8cf1279c8f5fbbf'
$modules='nDesk','nKey','nLabel','nTaskSwitch','nCore'
$BuildRoot=[IO.Path]::GetFullPath($BuildRoot)
$source="$BuildRoot/src";$bin="$BuildRoot/bin";$logs="$BuildRoot/logs"
$repo=Split-Path $PSScriptRoot
$vs=& "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'Install Visual Studio 2022 Build Tools, MSVC v143 and the Windows SDK.'}
$msbuild="$vs/MSBuild/Current/Bin/amd64/MSBuild.exe"
if($Phase -ne 'Build'){
 if(Test-Path -LiteralPath $BuildRoot){throw 'Use a new, short output path.'}
 foreach($folder in $source,$bin,$logs,"$source/libs/64","$BuildRoot/payload/desktop-menu-preview","$BuildRoot/payload/licenses/nModules"){[void][IO.Directory]::CreateDirectory($folder)}
 $tree='BuildProperties','Utilities','headers','nCoreCom','nShared'
 & git -C $NModulesPath archive --format=tar "--output=$BuildRoot/upstream.tar" $pin -- @tree @modules
 if($LASTEXITCODE){throw 'Cannot export pinned nModules sources.'}
 & tar -xf "$BuildRoot/upstream.tar" -C $source
 if($LASTEXITCODE){throw 'Cannot unpack upstream sources.'}
 Copy-Item -LiteralPath $LsapiLib -Destination "$source/libs/64/lsapi.lib"
 Copy-Item -LiteralPath "$repo/LICENSES/nModules/LICENSE" -Destination "$BuildRoot/payload/licenses/nModules/LICENSE"
 foreach($file in 'nShared/Window.hpp','nCore/ParsedText.hpp'){
 $header="$source/$file"
 $text=[IO.File]::ReadAllText($header)
 if(!$text.Contains('#include <map>')){throw "Unexpected include block in $file"}
 [IO.File]::WriteAllText($header,$text.Replace('#include <map>',"#include <map>`r`n#include <string>"))
 }
 # Current data-only themes do not require the 2013 V8 engine or script commands.
 $project="$source/nCore/nCore.vcxproj"
 $xml=[IO.File]::ReadAllText($project)
 $xml=[regex]::Replace($xml,'(?s)<ProjectReference Include="\.\.\\External\\v8\\v8\.vcxproj">.*?</ProjectReference>','')
 $xml=[regex]::Replace($xml,'<Cl(?:Compile|Include) Include="Scripting[^"]*" />','')
 if($xml -match 'v8\.vcxproj|Scripting' -or $xml -notmatch 'nCore\.cpp'){throw 'Unexpected nCore project layout'}
 [IO.File]::WriteAllText($project,$xml)
 $core="$source/nCore/nCore.cpp"
 $cpp=[IO.File]::ReadAllText($core)
 foreach($line in '#include "Scripting.h"','Scripting::Initialize();','Scripting::Shutdown();'){
    if(!$cpp.Contains($line)){throw "Unexpected nCore source, missing $line"}
    $cpp=$cpp.Replace($line,'')
 }
 [IO.File]::WriteAllText($core,$cpp)
 $policy=@'
<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemDefinitionGroup>
    <ClCompile>
      <BufferSecurityCheck>true</BufferSecurityCheck>
      <MultiProcessorCompilation>false</MultiProcessorCompilation>
      <AdditionalOptions>/MP4 /Brepro %(AdditionalOptions)</AdditionalOptions>
      <DebugInformationFormat>None</DebugInformationFormat>
    </ClCompile>
    <Link><GenerateDebugInformation>false</GenerateDebugInformation><AdditionalOptions>/Brepro %(AdditionalOptions)</AdditionalOptions></Link>
    <Lib><AdditionalOptions>/Brepro %(AdditionalOptions)</AdditionalOptions></Lib>
  </ItemDefinitionGroup>
</Project>
'@
 [IO.File]::WriteAllText("$BuildRoot/ReleasePolicy.props",$policy)
 $inputs=foreach($f in Get-ChildItem $source -Recurse -File|Sort-Object FullName){
    [ordered]@{file=[IO.Path]::GetRelativePath($source,$f.FullName).Replace('\','/');sha256=(Get-FileHash -LiteralPath $f.FullName).Hash}
 }
 [ordered]@{revision=$pin;archive=(Get-FileHash "$BuildRoot/upstream.tar").Hash;policy=(Get-FileHash "$BuildRoot/ReleasePolicy.props").Hash;inputs=$inputs}|ConvertTo-Json -Depth 5|Set-Content "$BuildRoot/inputs.json"
}
if($Phase -eq 'Prepare'){return}
$inputs=Get-Content "$BuildRoot/inputs.json" -Raw|ConvertFrom-Json
if($inputs.revision -ne $pin -or $inputs.policy -ne (Get-FileHash "$BuildRoot/ReleasePolicy.props").Hash){throw 'Wrong build snapshot'}
$failed=@()
foreach($name in $modules){
 $start=[Diagnostics.ProcessStartInfo]::new($msbuild)
 $start.UseShellExecute=$false;$start.CreateNoWindow=$true
 $start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
 $start.Environment.Clear()
 foreach($entry in [Environment]::GetEnvironmentVariables().GetEnumerator()){if($entry.Key -ine 'Path'){$start.Environment[$entry.Key]=[string]$entry.Value}}
 $start.Environment['Path']=$env:Path
 foreach($arg in @("$source/$name/$name.vcxproj",'/m:1','/nr:false','/v:minimal','/p:Configuration=Release','/p:Platform=x64','/p:PlatformArchitecture=64','/p:PlatformToolset=v143','/p:WindowsTargetPlatformVersion=10.0',"/p:SolutionDir=$source/","/p:OutDir=$bin/",'/p:WholeProgramOptimization=false',"/p:ForceImportAfterCppTargets=$BuildRoot/ReleasePolicy.props")){$start.ArgumentList.Add($arg)}
 $p=[Diagnostics.Process]::Start($start)
 $stdout=$p.StandardOutput.ReadToEndAsync();$stderr=$p.StandardError.ReadToEndAsync();$p.WaitForExit()
 [IO.File]::WriteAllText("$logs/$name.log",$stdout.Result+$stderr.Result)
 if($p.ExitCode -or !(Test-Path "$bin/$name.dll")){$failed+=$name;"FAIL $name";Select-String -LiteralPath "$logs/$name.log" 'error [A-Z]+[0-9]+'|Select-Object -First 2|ForEach-Object Line}
 else{"Built $name"}
}
if($failed.Count){throw "Build failed for $failed"}
foreach($inputFile in $inputs.inputs){
 if((Get-FileHash -LiteralPath "$source/$($inputFile.file)").Hash -ne $inputFile.sha256){throw "Changed build input: $($inputFile.file)"}
}
$receipt=foreach($name in $modules){
 $target="$BuildRoot/payload/desktop-menu-preview/$name-0.7.dll"
 Copy-Item "$bin/$name.dll" $target
 [ordered]@{file="$name-0.7.dll";sha256=(Get-FileHash $target).Hash;log=(Get-FileHash "$logs/$name.log").Hash}
}
[ordered]@{configuration='Release x64';version='0.7.0.1';legacyJavaScript=$false;source=$pin;toolset='v143';msbuild=(Get-Item $msbuild).VersionInfo.FileVersion;inputs=(Get-FileHash "$BuildRoot/inputs.json").Hash;recipe=(Get-FileHash $PSCommandPath).Hash;outputs=$receipt;liveTested=$false}|ConvertTo-Json -Depth 5|Set-Content "$BuildRoot/build.json"
