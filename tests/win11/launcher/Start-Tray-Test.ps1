param([string]$Root = $PSScriptRoot)
$ErrorActionPreference = 'Stop'
$folder = Join-Path $Root 'tray-test'
$executable = Join-Path $folder 'tray-service-integration.exe'
if (-not (Test-Path -LiteralPath $executable)) { throw 'Separate tray test is not installed.' }
$existing = Get-CimInstance Win32_Process -Filter "Name = 'tray-service-integration.exe'" | Where-Object {
    $_.ExecutablePath -eq $executable -and $_.CommandLine -match '--preview(?:"|\s|$)'
}
if ($existing) { return }
Start-Process -FilePath $executable -ArgumentList '--preview' -WorkingDirectory $folder -WindowStyle Hidden `
    -RedirectStandardOutput (Join-Path $folder 'preview.log') -RedirectStandardError (Join-Path $folder 'preview-errors.log')
