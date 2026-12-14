param([string]$Root=$PSScriptRoot,[Parameter(Mandatory=$true)][ValidateSet('Run','Desktop','Documents','Downloads','Pictures','TaskManager','DesktopSettings','Restart','ReturnToExplorer')][string]$Action)
$ErrorActionPreference='Stop'
try{
    $Root=(Resolve-Path -LiteralPath $Root).Path
    . (Join-Path $Root 'Desktop-Session.ps1')
    . (Join-Path $Root 'Desktop-Controls.ps1')
    . (Join-Path $Root 'Display-Layout.ps1')
    . (Join-Path $Root 'Desktop-Tools.ps1')
    Invoke-SuiteDesktopTool $Root $Action
}catch{
    Add-Type -AssemblyName System.Windows.Forms
    [void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'LiteStep desktop tools')
    exit 1
}
