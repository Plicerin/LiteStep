param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference = 'Stop'
$manifestPath = Join-Path $Directory 'PREVIEW-SAFETY.json'
if (-not (Test-Path -LiteralPath $manifestPath)) { throw 'This test copy has no verified preview build. Update it before previewing.' }
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($manifest.mode -ne 'observer-v1') { throw 'Unsupported preview build.' }
$files=@('litestep.exe','lsapi.dll','nCore.dll','nTask.dll')
if($manifest.files.'task-icon-resolver.exe'){$files+='task-icon-resolver.exe'}
if($manifest.files.'GlassMetrics.dll' -or $manifest.files.'GlassMetrics.exe'){$files+=@('GlassMetrics.dll','GlassMetrics.exe')}
if($manifest.files.'WindowDecorations.dll' -or $manifest.files.'WindowDecorationsHost.exe'){throw 'Withdrawn decoration renderer in preview manifest.'}
foreach ($name in $files) {
    $expected = $manifest.files.$name
    # The desktop launcher uses Windows PowerShell, where Get-FileHash may be unavailable.
    $sha256 = [System.Security.Cryptography.SHA256]::Create()
    $stream = $null
    try {
        $stream = [System.IO.File]::OpenRead((Join-Path $Directory $name))
        $actual = [System.BitConverter]::ToString($sha256.ComputeHash($stream)).Replace('-', '')
    }
    finally {
        if ($null -ne $stream) { $stream.Dispose() }
        $sha256.Dispose()
    }
    if (-not $expected -or $actual -ne $expected) { throw "Preview build mismatch: $name. Update the test copy before previewing." }
}
