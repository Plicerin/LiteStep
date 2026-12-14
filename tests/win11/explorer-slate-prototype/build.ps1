param([Parameter(Mandatory)][string]$OutputPath)
$ErrorActionPreference='Stop'
$out=[IO.Path]::GetFullPath($OutputPath)
[void][IO.Directory]::CreateDirectory($out)
$framework=Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319'
$refs=@('System.dll','System.Core.dll','System.Drawing.dll','System.Windows.Forms.dll','System.Web.Extensions.dll') | ForEach-Object { '/reference:'+(Join-Path $framework $_) }
$refs+=@('UIAutomationClient.dll','UIAutomationTypes.dll','WindowsBase.dll') | ForEach-Object { '/reference:'+(Join-Path $framework ('WPF/'+$_)) }
& (Join-Path $framework 'csc.exe') /nologo /target:winexe /platform:x64 /optimize+ /warnaserror+ @refs ('/out:'+(Join-Path $out 'SlateExplorerCheck.exe')) (Join-Path $PSScriptRoot 'ExplorerCheck.cs')
if($LASTEXITCODE){throw 'Explorer compatibility checker build failed'}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination (Join-Path $out 'README.md') -Force
& (Join-Path $out 'SlateExplorerCheck.exe') --self-test
if($LASTEXITCODE){throw 'Explorer scope guard regression failed'}
