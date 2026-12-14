param([switch]$CheckOnly, [switch]$StartPreview)
# Old desktop shortcuts still target Windows PowerShell. Use the same installed
# runtime as Start-Tray-Session before loading helpers or writing any settings.
# CheckOnly remains usable under 5.1 for the compatibility regression suite.
if(-not $CheckOnly -and $PSVersionTable.PSVersion.Major -lt 7){
    $pwsh=Join-Path $env:ProgramFiles 'PowerShell/7/pwsh.exe'
    if(-not (Test-Path -LiteralPath $pwsh -PathType Leaf)){
        Add-Type -AssemblyName System.Windows.Forms
        [void][System.Windows.Forms.MessageBox]::Show('The LiteStep test launcher requires PowerShell 7. Install it, then reopen this shortcut.','LiteStep Test')
        return
    }
    $launchArgs='-NoProfile -STA -File "'+$PSCommandPath+'"'
    if($StartPreview){$launchArgs+=' -StartPreview'}
    Start-Process -FilePath $pwsh -ArgumentList $launchArgs -WindowStyle Hidden
    return
}
if (Test-Path (Join-Path $PSScriptRoot 'PREVIEW-DISABLED.txt')) {
    Add-Type -AssemblyName System.Windows.Forms
    [void][System.Windows.Forms.MessageBox]::Show('LiteStep preview is disabled while the Windows shell issue is investigated. No test has been started.', 'LiteStep Test paused')
    return
}
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()
$script:preview = $null
$root = $PSScriptRoot
$exe = Join-Path $root 'litestep.exe'
. (Join-Path $root 'Theme-V1.ps1')
$skinOptions = Get-SuiteSkinOptions $root
$selectionPath = Join-Path $root 'selected-skin.txt'
$selectedSkin = if($skinOptions.Contains('slate (v1)')){'slate (v1)'}else{'Current settings'}
if (Test-Path -LiteralPath $selectionPath) {
    $saved = [System.IO.File]::ReadAllText($selectionPath).Trim()
    if ($skinOptions.Contains($saved) -and (Test-Path -LiteralPath (Join-Path $root $skinOptions[$saved]))) { $selectedSkin = $saved }
}
$config = Join-Path $root $skinOptions[$selectedSkin]
. (Join-Path $root 'Taskbar-Controls.ps1')
. (Join-Path $root 'Desktop-Session.ps1')
. (Join-Path $root 'Desktop-Controls.ps1')
. (Join-Path $root 'Theme-Library-UI.ps1')
. (Join-Path $root 'Display-Layout.ps1')
if(-not $CheckOnly -and (Test-Path (Join-Path $root 'Suite-Update.ps1'))){
    . (Join-Path $root 'Suite-Update.ps1')
    $updateLock=[Threading.Mutex]::new($false,'Local\LiteStepSuiteUpdate')
    try{
        try{$available=$updateLock.WaitOne(0)}catch [Threading.AbandonedMutexException]{$available=$true}
        if(-not $available){return}
        $updateLock.ReleaseMutex()
    }finally{$updateLock.Dispose()}
}
$script:hasDesktopModules = Test-DesktopModulesInstalled $root
$controlsPath = Join-Path $root 'taskbar-controls.json'
$generatedConfig = Join-Path $root 'launcher-preview.rc'

function Read-ControlsFromUI {
    $settings = @{}
    foreach ($key in $controlPickers.Keys) { $settings[$key] = [string]$controlPickers[$key].SelectedItem }
    return $settings
}
function Load-SkinControls {
    $settings = Read-TaskbarControls $controlsPath $script:selectedSkin
    foreach ($key in $controlPickers.Keys) { $controlPickers[$key].SelectedItem = $settings[$key] }
}
function Prepare-PreviewConfig {
    $settings = Read-ControlsFromUI
    $source = Get-SuiteThemeText $script:config
    $effective = ConvertTo-TaskbarPreviewRC $source $settings
    Save-TaskbarControls $controlsPath $script:selectedSkin $settings
    if ($effective -ceq $source -and $source -notmatch '(?m)^ThemeFormatVersion ') { return $script:config }
    [System.IO.File]::WriteAllText($generatedConfig, $effective)
    return $generatedConfig
}
function Apply-Controls {
    # Validate before interrupting a working preview.
    $config = Prepare-PreviewConfig
    $session=Get-DesktopSession $root
    if(-not $session.Stopped -and (Get-TaskbarRCValue ([IO.File]::ReadAllText($config)) 'ThemeFormatVersion' '') -eq '1'){
        . (Join-Path $PSScriptRoot 'Live-Appearance.ps1')
        $status.Text=Invoke-SuiteLiveAppearance $root $config
        return
    }
    $wasRunning = $script:preview -and -not $script:preview.HasExited
    if ($wasRunning) { Stop-Preview; Start-Preview }
    else { $status.Text = 'Settings saved. Click Start to start.' }
}


function Select-Skin([string]$name) {
    if (-not $skinOptions.Contains($name)) { throw 'Unknown taskbar skin.' }
    $nextConfig = Join-Path $root $skinOptions[$name]
    if (-not (Test-Path -LiteralPath $nextConfig)) { throw "Skin configuration is missing: $name" }
    $null = Get-SuiteThemeText $nextConfig
    # Validate the saved choices before changing the current selection.
    $null = Read-TaskbarControls $controlsPath $name
    $wasRunning = $script:preview -and -not $script:preview.HasExited
    if ($wasRunning) { Stop-Preview }
    $script:config = $nextConfig
    $script:selectedSkin = $name
    Load-SkinControls
    [System.IO.File]::WriteAllText($selectionPath, $name)
    $status.Text = "$name selected. Click Start to start."
    if ($wasRunning) { Start-Preview }
}

function Stop-Preview {
    Invoke-DesktopSession Stop $root
    if ($script:preview) { $script:preview.Dispose(); $script:preview = $null }
    $status.Text = 'LiteStep stopped. Explorer is active.'
}
function Start-Preview {
    $state = Invoke-DesktopSession Start $root (Prepare-PreviewConfig)
    if ($script:preview) { $script:preview.Dispose() }
    $script:preview = $state.Taskbar[0]
    $status.Text = if ($script:hasDesktopModules) { "$selectedSkin and desktop modules are running. Explorer remains active." } else { "$selectedSkin taskbar is running. Explorer remains active." }
}
function Reload-Preview {
    $state = Invoke-DesktopSession Reload $root (Prepare-PreviewConfig)
    if ($script:preview) { $script:preview.Dispose() }
    $script:preview = $state.Taskbar[0]
    $status.Text = 'Desktop preview reloaded from saved settings.'
}
function Show-Error($message) {
    [void][System.Windows.Forms.MessageBox]::Show($message, 'LiteStep Test', 'OK', 'Error')
}
$form = New-Object System.Windows.Forms.Form
$form.Text = 'LiteStep Test'
$form.ClientSize = New-Object System.Drawing.Size(470,595)
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false
$form.Font = New-Object System.Drawing.Font('Segoe UI',10)
$heading = New-Object System.Windows.Forms.Label
$heading.Text = if ($script:hasDesktopModules) { 'LiteStep desktop preview' } else { 'LiteStep taskbar preview' }
$heading.Font = New-Object System.Drawing.Font('Segoe UI',15,[System.Drawing.FontStyle]::Bold)
$heading.SetBounds(20,18,430,35)
$form.Controls.Add($heading)
$status = New-Object System.Windows.Forms.Label
$status.Text = 'Ready. Preview keeps Explorer running.'
$status.SetBounds(20,62,430,42)
$form.Controls.Add($status)

$skinLabel = New-Object System.Windows.Forms.Label
$skinLabel.Text = 'Theme'
$skinLabel.SetBounds(20,118,60,28)
$form.Controls.Add($skinLabel)
$skinPicker = New-Object System.Windows.Forms.ComboBox
$skinPicker.DropDownStyle = 'DropDownList'
$skinPicker.SetBounds(85,114,235,30)
foreach ($name in $skinOptions.Keys) { if (Test-Path -LiteralPath (Join-Path $root $skinOptions[$name])) { [void]$skinPicker.Items.Add($name) } }
$skinPicker.SelectedItem = $selectedSkin
$skinPicker.Add_SelectionChangeCommitted({
    try { Select-Skin ([string]$skinPicker.SelectedItem) }
    catch { $skinPicker.SelectedItem = $script:selectedSkin; Show-Error $_.Exception.Message }
})
$form.Controls.Add($skinPicker)
$status.Text = "$selectedSkin selected. Preview keeps Explorer running."

function Add-Button($text, $x, $y, $width, [scriptblock]$action) {
    $button = New-Object System.Windows.Forms.Button
    $button.Text = $text
    $button.SetBounds($x,$y,$width,36)
    $button.Add_Click($action)
    $form.Controls.Add($button)
}
$controlPickers = [ordered]@{}
$controlLabels = [ordered]@{Position='Position'; Width='Button width'; Height='Button height'; FontSize='Font size'; Display='Show'}
$row = 158
foreach ($key in $controlLabels.Keys) {
    $label = New-Object System.Windows.Forms.Label
    $label.Text = $controlLabels[$key]
    $label.SetBounds(20,$row + 4,140,26)
    $form.Controls.Add($label)
    $picker = New-Object System.Windows.Forms.ComboBox
    $picker.DropDownStyle = 'DropDownList'
    $picker.SetBounds(170,$row,280,30)
    foreach ($choice in $TaskbarControlChoices[$key]) { [void]$picker.Items.Add($choice) }
    $picker.SelectedIndex = 0
    $picker.AccessibleName = $controlLabels[$key]
    $picker.Add_SelectionChangeCommitted({ $status.Text = 'Settings changed. Click Apply, or Start if stopped.' })
    $form.Controls.Add($picker)
    $controlPickers[$key] = $picker
    $row += 36
}
try { Load-SkinControls } catch { $status.Text = 'Saved controls could not be read. Check taskbar-controls.json in the test folder.' }
$hint = New-Object System.Windows.Forms.Label
$hint.Text = 'Sizes scale with Windows. Button width is a maximum.'
$hint.SetBounds(20,343,430,24)
$form.Controls.Add($hint)
Add-Button 'Apply' 20 373 205 { try { Apply-Controls } catch { Show-Error $_.Exception.Message } }
Add-Button 'Restore skin defaults' 245 373 205 {
    try {
        foreach ($picker in $controlPickers.Values) { $picker.SelectedIndex = 0 }
        Apply-Controls
    } catch { Show-Error $_.Exception.Message }
}
Add-Button 'Sample preview' 20 418 130 { try { Start-Preview } catch { Show-Error $_.Exception.Message } }
Add-Button 'Reload' 170 418 130 { try { Reload-Preview } catch { Show-Error $_.Exception.Message } }
Add-Button 'Stop' 320 418 130 { try { Stop-Preview } catch { Show-Error $_.Exception.Message } }
Add-Button 'Theme editor' 330 110 120 {
    $timer.Stop()
    try {
        . (Join-Path $root 'Theme-Author-UI.ps1')
        $kept=Show-ThemeAuthor $root $script:selectedSkin $form
        $script:skinOptions=Get-SuiteSkinOptions $root
        $skinPicker.Items.Clear()
        foreach($name in $skinOptions.Keys){
            if(Test-Path -LiteralPath (Join-Path $root $skinOptions[$name])){[void]$skinPicker.Items.Add($name)}
        }
        if($kept){
            $script:selectedSkin=$kept
            $script:config=Join-Path $root $skinOptions[$kept]
            Load-SkinControls
            $status.Text="$kept is active."
        }
        $skinPicker.SelectedItem=$script:selectedSkin
    } catch { Show-Error $_.Exception.Message } finally { $timer.Start() }
}
Add-Button 'Edit skin' 20 463 130 { try { Start-Process notepad.exe -ArgumentList ('"' + $config + '"') } catch { Show-Error $_.Exception.Message } }
Add-Button 'Legacy themes' 170 463 130 { try { Show-SuiteThemeLibrary $root } catch { Show-Error $_.Exception.Message } }
Add-Button 'Open test folder' 320 463 130 { Start-Process explorer.exe -ArgumentList ('"' + $root + '"') }
if ($script:hasDesktopModules) {
Add-Button 'Desktop settings' 20 508 205 { try { if(Show-DesktopSettings $root){$status.Text=Apply-DesktopSettingsSession $root} } catch { Show-Error $_.Exception.Message } }
Add-Button 'Edit module settings' 245 508 205 { try { Start-Process notepad.exe -ArgumentList ('"' + (Join-Path $root 'desktop-menu-preview/step.rc') + '"') } catch { Show-Error $_.Exception.Message } }
$trayHint = New-Object System.Windows.Forms.Label
$trayHint.Text = if (Test-VWMPreviewInstalled $root) { 'Desktops: Ctrl+Alt+Left/Right. Add Shift to move the active window.' } else { 'Sample preview: one test icon. Real desktop: application icons.' }
$trayHint.SetBounds(20,551,260,40)
$form.Controls.Add($trayHint)
Add-Button 'Workspaces' 300 551 150 {
    $scriptPath=Join-Path $root 'Open-NativeWorkspaces.ps1'
    Start-Process (Get-Command pwsh.exe).Source -ArgumentList ('-NoProfile -STA -File "'+$scriptPath+'"') -WorkingDirectory $root -WindowStyle Hidden
}
}
if (Test-Path -LiteralPath (Join-Path $root 'Start-Tray-Test.ps1')) {
    $form.ClientSize = New-Object System.Drawing.Size(470,643)
    Add-Button 'Separate tray test' 20 596 430 {
        try { & (Join-Path $root 'Start-Tray-Test.ps1') -Root $root } catch { Show-Error $_.Exception.Message }
    }
}
if ((Test-Path -LiteralPath (Join-Path $root 'Start-Tray-Session.ps1')) -and (Test-Path -LiteralPath (Join-Path $root 'tray-session.exe'))) {
    $form.ClientSize = New-Object System.Drawing.Size(470,693)
    Add-Button 'Start real desktop (application icons)' 20 643 430 {
        try { & (Join-Path $root 'Start-Tray-Session.ps1') -Root $root -Config (Prepare-PreviewConfig) -Start } catch { Show-Error $_.Exception.Message }
    }
}
if(-not $CheckOnly -and (Get-Command Get-SuitePending -ErrorAction SilentlyContinue)){
    $updateRow=$form.ClientSize.Height
    $form.ClientSize=New-Object Drawing.Size(470,($updateRow+50))
    function Start-LauncherUpdate([string]$Action){
        if($Action -eq 'Install' -and -not(Get-SuitePending $root)){throw 'No update has been staged'}
        $state=Get-DesktopSession $root
        # Generated fragments must be rebuilt/rechecked against a newly installed host.
        $resume=if(Test-TraySessionActive $root){'Real'}elseif($state.Generated){'Stopped'}elseif($state.Ready){'Preview'}else{'Stopped'}
        # Execute a copy: the installed helper can itself be updated or rolled back.
        $worker=Join-Path $root ('updates/worker-'+[Guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $worker | Out-Null
        foreach($name in @('Suite-Update.ps1','Apply-Suite-Update.ps1')){Copy-Item (Join-Path $root $name) $worker}
        $arguments='-NoProfile -STA -File "'+(Join-Path $worker 'Apply-Suite-Update.ps1')+'" -Root "'+$root+'" -Action '+$Action+' -LauncherProcessId '+$PID+' -Resume '+$resume
        Start-Process (Get-Command pwsh.exe).Source -ArgumentList $arguments -WindowStyle Hidden
        $form.Close()
    }
    $pendingPath=Join-Path $root 'updates/pending.json'
    Add-Button 'Install staged update' 20 $updateRow 205 {try{Start-LauncherUpdate 'Install'}catch{Show-Error $_.Exception.Message}}
    $script:updateButton=$form.Controls[$form.Controls.Count-1]
    $script:updateButton.Enabled=Test-Path $pendingPath
    Add-Button 'Restore previous build' 245 $updateRow 205 {try{Start-LauncherUpdate 'Rollback'}catch{Show-Error $_.Exception.Message}}
    $script:rollbackButton=$form.Controls[$form.Controls.Count-1]
    $script:rollbackButton.Enabled=Test-Path (Join-Path $root 'updates/rollback.json')
    $form.Add_Shown({
        if(Test-Path (Join-Path $root 'updates/in-progress.json')){
            $status.Text='Interrupted update detected. Restoring the previous build.'
            Start-LauncherUpdate 'Recover';return
        }
        $resultPath=Join-Path $root 'updates/result.json'
        if(Test-Path $resultPath){
            $result=Get-Content -LiteralPath $resultPath -Raw | ConvertFrom-Json
            if(-not $result.success){Show-Error $result.message}
        }
    })
}
if(Test-Path -LiteralPath (Join-Path $root 'dock/Obsidian_SLATE_Dock_4.1.rmskin')){
    . (Join-Path $root 'Slate-Dock.ps1')
    $dockRow=$form.ClientSize.Height
    $form.ClientSize=New-Object Drawing.Size(470,($dockRow+50))
    Add-Button 'Install dock' 20 $dockRow 205 {
        try { Install-SlateDock $root } catch { Show-Error $_.Exception.Message }
    }
    Add-Button 'Dock instructions' 245 $dockRow 205 {
        try { Start-Process notepad.exe -ArgumentList ('"'+(Join-Path $root 'dock/README.md')+'"') } catch { Show-Error $_.Exception.Message }
    }
}
$form.Add_FormClosing({ param($sender,$eventArgs)
    # The full desktop now has its own supervisor. Closing its configuration
    # window is not Stop; the explicit Stop button still returns to Explorer.
    if((Test-TraySessionActive $root) -and (Test-Path (Join-Path $root 'Session-Maintenance.ps1'))){
        . (Join-Path $root 'Session-Maintenance.ps1')
        if(Test-SuiteDisplaySupervisorActive){if($script:preview){$script:preview.Dispose();$script:preview=$null};return}
    }
    try { Stop-Preview } catch { $eventArgs.Cancel = $true; Show-Error $_.Exception.Message }
})
$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 1000
$script:lastSessionReady = $false
$script:displayWatch=New-SuiteDisplayWatch
$script:displayClock=[Diagnostics.Stopwatch]::StartNew()
$timer.Add_Tick({
    try {
        if($script:updateButton){$script:updateButton.Enabled=Test-Path (Join-Path $root 'updates/pending.json')}
        if($script:rollbackButton){$script:rollbackButton.Enabled=Test-Path (Join-Path $root 'updates/rollback.json')}
        $state = Get-DesktopSession $root
        if($state.Generated){
            $status.Text=if($state.Ready){'Generated components are running. Use Theme library to rebuild, or Stop to close them.'}else{'Generated preview is incomplete. Stop and rebuild it from Theme library.'}
            $script:lastSessionReady=$state.Ready
            return
        }
        $real=Test-TraySessionActive $root
        $sessionKey=Get-SuiteDisplaySessionKey $state $real
        try{$signature=Get-SuiteDisplaySignature;if($state.ModuleWindow -ne [IntPtr]::Zero){$signature+=';wake='+[LiteStepSessionNative]::GetProp($state.ModuleWindow,'LiteStep.ResumeGeneration').ToInt64()}}catch{$script:displayWatch.Candidate='';throw}
        $refresh=$false
        if($state.Ready -or $state.Stopped){
            $refresh=Test-SuiteDisplayRefresh $script:displayWatch $signature $sessionKey $script:displayClock.ElapsedMilliseconds
        }else{$script:displayWatch.Candidate=''}
        if($real -and (Test-Path (Join-Path $root 'Session-Maintenance.ps1'))){
            . (Join-Path $root 'Session-Maintenance.ps1')
            if(Test-SuiteDisplaySupervisorActive){$refresh=$false;$script:displayWatch.Failed=''}
        }
        if($refresh){
            $timer.Stop()
            try{
                # Recheck ownership immediately before a restart; a user Stop or
                # module replacement while the display settles cancels this refresh.
                $current=Get-DesktopSession $root
                if((Get-SuiteDisplaySessionKey $current (Test-TraySessionActive $root)) -ne $sessionKey){return}
                $status.Text='Display changed. Refreshing the desktop layout...'
                $status.Refresh()
                # Use saved controls, not un-applied selections in the dialog.
                $saved=Read-TaskbarControls $controlsPath $script:selectedSkin
                $effective=ConvertTo-TaskbarPreviewRC (Get-SuiteThemeText $script:config) $saved
                $displayConfig=Join-Path $root 'display-preview.rc'
                [IO.File]::WriteAllText($displayConfig,$effective)
                if((Get-TaskbarRCValue $effective 'ThemeFormatVersion' '') -eq '1'){
                    . (Join-Path $PSScriptRoot 'Live-Appearance.ps1')
                    $null=Invoke-SuiteLiveAppearance $root $displayConfig
                    $state=Get-DesktopSession $root
                }else{$state=Restart-SuiteDisplayLayout $root $displayConfig $real}
                $script:displayWatch.Applied=$signature
                $script:displayWatch.Session=Get-SuiteDisplaySessionKey $state $real
                $script:displayWatch.Candidate='';$script:displayWatch.Failed=''
                $script:displayWatch.Attempts=0;$script:displayWatch.RetryAt=0L
                Add-Content -LiteralPath (Join-Path $root 'display-layout.log') -Value (([DateTime]::UtcNow.ToString('o'))+' Refreshed '+$signature)
            }catch{
                $script:displayFailure='Display refresh failed. '+$_.Exception.Message
                $status.Text=$script:displayFailure
                Add-Content -LiteralPath (Join-Path $root 'display-layout.log') -Value (([DateTime]::UtcNow.ToString('o'))+' Failed: '+$_.Exception.Message)
                return
            }finally{$timer.Start()}
        }
        if($script:displayWatch.Failed -eq $signature){$status.Text=$script:displayFailure;return}
        if($real){$status.Text='Real application icons are active. Stop returns to Explorer.';return}
        if ($script:preview -and -not $state.Ready) {
            $status.Text = if ($state.Stopped) { 'Desktop preview stopped. Click Start to run it.' } else { 'Some modules are restarting or stopped. Reload restarts the whole preview.' }
        }
        if ($state.Ready -and (-not $script:preview -or $script:preview.HasExited -or -not $script:lastSessionReady)) {
            if ($script:preview) { $script:preview.Dispose() }
            $script:preview = $state.Taskbar[0]
            $status.Text = 'Sample preview is running. Real icons remain in Explorer.'
        }
        $script:lastSessionReady = $state.Ready
    } catch { $status.Text = 'Cannot read preview status. '+$_.Exception.Message }
})
if ($CheckOnly) {
    try {
        if ($skinPicker.Items.Count -lt 1 -or $skinPicker.SelectedItem -ne $selectedSkin) { throw 'Skin selector initialization failed.' }
        if (-not (Test-Path -LiteralPath $config)) { throw 'Selected configuration is missing.' }
        Assert-TaskbarControls (Read-ControlsFromUI)
        Write-Output ("PASS: launcher initialized with " + $skinPicker.Items.Count + " skins; selected " + $selectedSkin)
    } finally { $timer.Dispose(); $form.Dispose() }
    return
}
if ($StartPreview) { $form.Add_Shown({ try { Start-Preview } catch { Show-Error $_.Exception.Message } }) }
# A hidden console launch must not hide the actual launcher dialog.
if(-not ('LiteStepLauncherVisibility' -as [type])){
    Add-Type @'
using System;using System.Runtime.InteropServices;
public static class LiteStepLauncherVisibility {
 [DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr window,int command);
}
'@
}
$form.Add_Shown({[void][LiteStepLauncherVisibility]::ShowWindow($form.Handle,5);$form.Activate()})
$timer.Start()
try { [void]$form.ShowDialog() } finally { $timer.Dispose(); $form.Dispose() }
