#Requires -Version 7.0
# Staging only. Run under the same PowerShell runtime as the target supervisor.
param([Parameter(Mandatory)][string]$OutputPath)
$ErrorActionPreference='Stop'
$source=Join-Path $PSScriptRoot launcher
[void][IO.Directory]::CreateDirectory($OutputPath)
$out=(Resolve-Path $OutputPath).Path
$assembly=Join-Path $out 'LiteStep.SessionTypes.dll'
if(Test-Path -LiteralPath $assembly){throw 'Use a fresh staging directory.'}
$parts=Join-Path $out ('session-cs-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($parts)
try{
    # Keep the .ps1 type definitions authoritative for development and fallback.
    foreach($name in 'Desktop-Session','Display-Layout','Tray-Layout','Live-Appearance','Desktop-Tools'){
        $script=[IO.File]::ReadAllText((Join-Path $source "$name.ps1"))
        $blocks=[regex]::Matches($script,"(?ms)^\s*Add-Type (?:-TypeDefinition )?@'\r?\n(.*?)^'@")
        $expected=if($name -eq 'Desktop-Tools'){2}else{1}
        if($blocks.Count -ne $expected){throw "Unexpected interop source count in $name"}
        for($i=0;$i -lt $blocks.Count;$i++){
            [IO.File]::WriteAllText((Join-Path $parts "$name-$i.cs"),$blocks[$i].Groups[1].Value)
        }
    }
    $paths=@((Get-ChildItem $parts -Filter '*.cs'|Sort-Object Name).FullName)
    foreach($name in 'Native-Workspaces.cs','Theme-Reader.cs'){$paths+=Join-Path $source $name}
    Add-Type -Path $paths -OutputAssembly $assembly -CompilerOptions '/optimize+','/debug-'
    $hash=(Get-FileHash $assembly).Hash
    $start=[IO.File]::ReadAllText((Join-Path $source 'Start-Tray-Session.ps1'))
    $placeholder="`$sessionTypesHash=''"
    if(!$start.Contains($placeholder)){throw 'Missing interop assembly pin'}
    [IO.File]::WriteAllText((Join-Path $out 'Start-Tray-Session.ps1'),$start.Replace($placeholder,"`$sessionTypesHash='$hash'"))
    foreach($file in 'Desktop-Session.ps1','Session-Maintenance.ps1'){Copy-Item -LiteralPath (Join-Path $source $file) -Destination $out}
    "Session interop SHA256 $hash"
}finally{
    foreach($file in Get-ChildItem -LiteralPath $parts -File -Filter '*.cs'){Remove-Item -LiteralPath $file.FullName}
    [IO.Directory]::Delete($parts)
}
