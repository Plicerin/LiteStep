param([Parameter(Mandatory)][string]$OutputPath,[switch]$IncludeTests)
$ErrorActionPreference='Stop'
$out=[IO.Path]::GetFullPath($OutputPath)
[void][IO.Directory]::CreateDirectory($out)
$source=(Resolve-Path "$PSScriptRoot/../modules/SlateDecorations").Path
$explorer=(Resolve-Path "$PSScriptRoot/../tests/win11/explorer-slate-prototype").Path
$framework=Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319'
$refs=@('System.dll','System.Core.dll','System.Drawing.dll','System.Windows.Forms.dll','System.Web.Extensions.dll') | ForEach-Object {'/reference:'+(Join-Path $framework $_)}
$refs+=@('UIAutomationClient.dll','UIAutomationTypes.dll','WindowsBase.dll') | ForEach-Object {'/reference:'+(Join-Path $framework ('WPF/'+$_))}
$inputs=@((Join-Path $explorer 'ExplorerCheck.cs'))+@('Sessions.cs','Controller.cs','Preferences.cs','Automatic.cs','Coordinator.cs'|ForEach-Object {Join-Path $source $_})
& "$framework/csc.exe" /nologo /target:winexe /platform:x64 /optimize+ /warnaserror+ /main:DecorationsController @refs ('/out:'+(Join-Path $out 'SlateDecorations.exe')) @inputs
if($LASTEXITCODE){throw 'Decoration controller build failed'}
if($IncludeTests){foreach($test in @(@('AutomaticTests','automatic-tests.cs'),@('SessionTests','session-tests.cs'),@('PreferenceTests','preference-tests.cs'),@('CoordinatorTests','coordinator-tests.cs'))){
 & "$framework/csc.exe" /nologo /target:exe /platform:x64 /optimize+ /warnaserror+ ("/main:"+$test[0]) @refs ('/out:'+(Join-Path $out ($test[0]+'.exe'))) @inputs (Join-Path $source $test[1])
 if($LASTEXITCODE){throw ('Controller test build failed: '+$test[0])}
}}
