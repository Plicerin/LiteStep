param([Parameter(Mandatory)][string]$Root,[Parameter(Mandatory)][string]$OutputPath)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Decoration-Status.ps1')
# Read-only collector in a separate, bounded process; no controller is launched.
$windows=@(Read-DecorationWindowMetadata)
$state=Read-LauncherDecorationState $Root
$report=Get-LauncherDecorationReport $windows $state
[IO.File]::WriteAllText($OutputPath,($report|ConvertTo-Json -Depth 8))
