param([string]$Root=$PSScriptRoot,[ValidateSet('Settings','Display')][string]$Page='Settings')
$ErrorActionPreference='Stop'
try{
    $Root=(Resolve-Path -LiteralPath $Root).Path
    . (Join-Path $Root 'Desktop-Session.ps1')
    . (Join-Path $Root 'Windows-Settings.ps1')
    Open-SuiteWindowsSettings $Root $Page
}catch{
    Add-Type -AssemblyName System.Windows.Forms
    [void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'LiteStep Windows settings')
    exit 1
}
