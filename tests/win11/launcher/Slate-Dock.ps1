function Get-SlateDockInstaller {
    # Include a running portable Rainmeter before checking standard installs.
    $candidates=@()
    foreach($process in @(Get-Process Rainmeter -ErrorAction SilentlyContinue)){
        if($process.Path){$candidates+=Join-Path (Split-Path $process.Path) 'SkinInstaller.exe'}
    }
    foreach($base in @($env:ProgramFiles,[Environment]::GetEnvironmentVariable('ProgramFiles(x86)'))){
        if($base){$candidates+=Join-Path $base 'Rainmeter/SkinInstaller.exe'}
    }
    foreach($path in $candidates){if(Test-Path -LiteralPath $path -PathType Leaf){return $path}}
    throw 'Install Rainmeter 4.5 or newer from https://www.rainmeter.net, then choose Install dock again.'
}
function Install-SlateDock([string]$Root){
    $package=Join-Path $Root 'dock/Obsidian_SLATE_Dock_4.1.rmskin'
    if(-not(Test-Path -LiteralPath $package -PathType Leaf)){throw 'The bundled SLATE dock package is missing.'}
    $installer=Get-SlateDockInstaller
    # Use Rainmeter's installer so it can review/backup an existing skin.
    Start-Process -FilePath $installer -ArgumentList ('"'+[IO.Path]::GetFullPath($package)+'"')
}
function Start-SlateDock([string]$Root=$PSScriptRoot) {
    $preferences=@{}
    if(Test-Path (Join-Path $PSScriptRoot 'Module-Preferences.ps1')){. (Join-Path $PSScriptRoot 'Module-Preferences.ps1');$preferences=Read-SuiteModulePreferences $Root}
    if($preferences.ContainsKey('Dock')){
        $marker=Join-Path $Root 'dock/slate-integration.enabled'
        if($preferences.Dock){[void][IO.Directory]::CreateDirectory((Split-Path $marker));[IO.File]::WriteAllText($marker,'1')}
        elseif(Test-Path $marker){Remove-Item -LiteralPath $marker}
        if(-not $preferences.Dock -and -not @(Get-Process Rainmeter -ErrorAction SilentlyContinue).Count){return}
        # An optional external dependency must not prevent the shell from starting.
        try{$installer=Get-SlateDockInstaller}catch{Write-Warning $_.Exception.Message;return}
        $rainmeter=Join-Path (Split-Path $installer) 'Rainmeter.exe'
        # Rainmeter 4.x does not start its engine for an ActivateConfig-only
        # invocation. Start it first, then send the scoped dock command.
        if($preferences.Dock -and -not @(Get-Process Rainmeter -ErrorAction SilentlyContinue).Count){
            $engine=Start-Process $rainmeter -WindowStyle Hidden -PassThru
            try{[void]$engine.WaitForInputIdle(5000)}catch{Write-Warning 'Rainmeter is still starting.'}
            if($engine.HasExited){Write-Warning 'Rainmeter exited before the dock could be activated.';return}
        }
        $action=if($preferences.Dock){'[!ActivateConfig "ObsidianGlassDock" "ObsidianGlassDock.ini"]'}else{'[!DeactivateConfig "ObsidianGlassDock"]'}
        Start-Process $rainmeter -ArgumentList $action -WindowStyle Hidden
        return
    }
    # Rainmeter owns its saved active skins. Never load unrelated configurations
    # or change the user's choice to disable a skin.
    if(@(Get-Process Rainmeter -ErrorAction SilentlyContinue).Count){return}
    try{$installer=Get-SlateDockInstaller}catch{return}
    $rainmeter=Join-Path (Split-Path $installer) 'Rainmeter.exe'
    if(Test-Path -LiteralPath $rainmeter){Start-Process $rainmeter -WindowStyle Hidden}
}
