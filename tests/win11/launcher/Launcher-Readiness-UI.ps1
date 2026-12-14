. "$PSScriptRoot/Launcher-Readiness.ps1"
function Show-LauncherReadiness([string]$Root,[ValidateSet('Setup','Backup','Theme','Stability','Release')][string]$Mode,$Owner,[string]$RenderPath,[scriptblock]$InspectLayout=$null){
    . "$PSScriptRoot/Launcher-Accessibility.ps1"
    $titles=@{Setup='Setup choices';Backup='Settings backup and restore';Theme='Theme portability';Stability='Stability report';Release='Release checklist'}
    $dialog=[LiteStep.Slate.LauncherForm]::new();$dialog.Text=$titles[$Mode]+' — LiteStep';$dialog.SetContentSize(740,570);$dialog.StartPosition='CenterParent';$dialog.FormBorderStyle='FixedDialog';$dialog.MaximizeBox=$false
    $dialog.BackColor=[Drawing.Color]::FromArgb(32,40,51);$dialog.ForeColor=[Drawing.Color]::WhiteSmoke;$dialog.Font=[Drawing.Font]::new('Segoe UI',10);$area=$dialog.Content
    function TextLabel($text,$x,$y,$w=690,$h=50){$c=[Windows.Forms.Label]::new();$c.Text=$text;$c.SetBounds($x,$y,$w,$h);$area.Controls.Add($c);$c}
    function ActionButton($text,$x,$y,$w=200){$c=[Windows.Forms.Button]::new();$c.Text=$text;$c.SetBounds($x,$y,$w,38);$c.FlatStyle='Flat';$c.BackColor=[Drawing.Color]::FromArgb(44,56,71);$c.ForeColor=$dialog.ForeColor;$area.Controls.Add($c);$c}
    function OutputBox($y,$height){$c=[Windows.Forms.TextBox]::new();$c.Multiline=$true;$c.ReadOnly=$true;$c.ScrollBars='Vertical';$c.SetBounds(20,$y,700,$height);$c.BackColor=$dialog.BackColor;$c.ForeColor=$dialog.ForeColor;$area.Controls.Add($c);$c}
    function Choice($items,$x,$y){$c=[Windows.Forms.ComboBox]::new();$c.DropDownStyle='DropDownList';$c.BackColor=[Drawing.SystemColors]::Window;$c.ForeColor=[Drawing.SystemColors]::WindowText;$c.SetBounds($x,$y,220,32);$c.Items.AddRange([object[]]$items);$area.Controls.Add($c);$c.SelectedIndex=0;$c}
    function Toggle($text,$x,$y,$value){$c=[Windows.Forms.CheckBox]::new();$c.Text=$text;$c.Checked=$value;$c.SetBounds($x,$y,270,30);$area.Controls.Add($c);$c}
    $ui=@{Plan=$null;Backup=$null;Changed=$false}
    $close=ActionButton 'Close' 560 516 160;$close.Add_Click({$dialog.Close()});$dialog.CancelButton=$close
    if($Mode -eq 'Setup'){
        $null=TextLabel 'Choose the next desktop start. Save requires LiteStep and automatic decorations to be stopped; nothing starts automatically.' 20 15
        $lp=Read-LauncherPreferences $Root;$mp=Read-SuiteModulePreferences $Root;$dp=Read-LauncherDecorationPreferences $Root
        $null=TextLabel 'Desktop mode' 20 76 170 30;$desktopMode=Choice @('Preview','Real') 200 73;$desktopMode.AccessibleName='Desktop mode'
        $desktopMode.SelectedItem=if(Test-SuiteFirstRunNeeded $Root){'Preview'}else{$lp.Mode}
        $dock=Toggle 'Include dock' 20 117 ($mp.Dock -eq $true);$metrics=Toggle 'Include GlassMetrics' 330 117 ($mp.GlassMetrics -eq $true)
        $null=TextLabel 'Window decorations' 20 166 170 30;$design=Choice @('Off','SLATE','EMBER','AERO') 200 163;$design.SelectedItem=$dp.Mode;$design.AccessibleName='Window decoration design'
        $notepad=Toggle 'Notepad' 20 206 $dp.Notepad;$explorer=Toggle 'Explorer' 330 206 $dp.Explorer
        $review=ActionButton 'Review choices' 20 250;$save=ActionButton 'Save for next start' 240 250;$save.Enabled=$false
        $output=OutputBox 305 193
        $invalidate={$save.Enabled=$false;$ui.Plan=$null;$output.Text='Choices changed. Review before saving.'}
        foreach($c in @($desktopMode,$design)){$c.Add_SelectedIndexChanged($invalidate)};foreach($c in @($dock,$metrics,$notepad,$explorer)){$c.Add_CheckedChanged($invalidate)}
        $review.Add_Click({try{$ui.Plan=Get-LauncherSetupPlan $Root $desktopMode.SelectedItem $dock.Checked $metrics.Checked $design.SelectedItem $notepad.Checked $explorer.Checked;$output.Text=$ui.Plan.Summary+"`r`n`r`n"+$ui.Plan.Notice+"`r`n"+($ui.Plan.Warnings -join "`r`n");$save.Enabled=$true}catch{$output.Text=$_.Exception.Message}})
        $save.Add_Click({try{Save-LauncherSetupPlan $Root $ui.Plan;$output.Text='Saved for the next start. No desktop or companion was started.';$ui.Changed=$true;$save.Enabled=$false}catch{$output.Text=$_.Exception.Message;$save.Enabled=$false}})
    }elseif($Mode -eq 'Backup'){
        $null=TextLabel 'Back up preferences while running. Restoring requires Return to Windows and Stop and restore all in automatic decorations. Review incoming changes first.' 20 15
        $export=ActionButton 'Export backup…' 20 80;$review=ActionButton 'Review backup…' 240 80;$restore=ActionButton 'Restore reviewed settings' 460 80 260;$restore.Enabled=$false
        $recover=ActionButton 'Recover interrupted restore' 20 130 270;$recover.Enabled=Test-Path (Get-SuitePath $Root 'settings-restore-journal.json')
        $output=OutputBox 185 313
        $export.Add_Click({$picker=[Windows.Forms.SaveFileDialog]::new();try{$picker.Filter='Settings backup (*.json)|*.json';$picker.FileName='LiteStep-settings-'+(Get-Date -Format yyyyMMdd-HHmmss)+'.json';if($picker.ShowDialog($dialog) -eq 'OK'){$null=Export-SuiteSettingsBackup $Root $picker.FileName;$output.Text='Backup saved. It may include personal file paths; keep it private.'}}catch{$output.Text=$_.Exception.Message}finally{$picker.Dispose()}})
        $review.Add_Click({$picker=[Windows.Forms.OpenFileDialog]::new();$restore.Enabled=$false;try{$picker.Filter='Settings backup (*.json)|*.json';if($picker.ShowDialog($dialog) -eq 'OK'){$ui.Backup=$picker.FileName;$ui.Plan=Get-SuiteSettingsRestorePlan $Root $ui.Backup;$output.Text=(($ui.Plan.Rows|ForEach-Object {"$($_.Action): $($_.Name)`r`nIncoming: $($_.IncomingChoices)"}) -join "`r`n`r`n")+"`r`n`r`n"+$ui.Plan.Note;$restore.Enabled=$true}}catch{$output.Text=$_.Exception.Message}finally{$picker.Dispose()}})
        $restore.Add_Click({try{$null=Restore-SuiteSettings $Root $ui.Backup $ui.Plan.Fingerprint;$ui.Changed=$true;$output.Text='Settings restored and verified. They take effect at the next start. Windows startup registration was not changed.'}catch{$output.Text=$_.Exception.Message}finally{$restore.Enabled=$false;$recover.Enabled=Test-Path (Get-SuitePath $Root 'settings-restore-journal.json')}})
        $recover.Add_Click({try{Undo-SuiteSettingsRestore $Root;$ui.Changed=$true;$output.Text='The interrupted restore was rolled back to its previous settings.';$restore.Enabled=$false;$recover.Enabled=$false}catch{$output.Text=$_.Exception.Message}})
    }elseif($Mode -eq 'Theme'){
        $null=TextLabel 'Check an unpacked v1 theme folder for missing resources, machine-specific paths, image states and portability dependencies. This does not apply a theme.' 20 15
        $choose=ActionButton 'Check theme folder…' 20 80 240;$output=OutputBox 135 363
        $choose.Add_Click({$picker=[Windows.Forms.FolderBrowserDialog]::new();try{if($picker.ShowDialog($dialog) -eq 'OK'){$r=Get-ThemePortabilityReport $picker.SelectedPath;$output.Text="Valid: $($r.Valid)   Self-contained: $($r.SelfContained)`r`n`r`n"+(($r.Issues|ForEach-Object {"$($_.Severity): $($_.File): $($_.Message)"}) -join "`r`n`r`n")+"`r`n`r`n"+$r.Note}}catch{$output.Text=$_.Exception.Message}finally{$picker.Dispose()}})
    }else{
        $null=TextLabel $(if($Mode -eq 'Stability'){'Refresh reads current process start times and bounded log tails. Process age alone does not prove the desktop stayed responsive.'}else{'This is the release evidence supplied with the build. Pending items are not runtime failures. Missing evidence remains pending.'}) 20 15
        $refresh=ActionButton 'Refresh report' 20 80;$export=ActionButton 'Save report…' 240 80;$output=OutputBox 135 363
        $loadReport={try{$output.Text=if($Mode -eq 'Stability'){Format-SuiteStabilityReport (Get-LauncherStabilitySnapshot $Root)}else{Format-LauncherReleaseChecklist (Get-LauncherReleaseChecklist $Root)}}catch{$output.Text=$_.Exception.Message}}
        $refresh.Add_Click($loadReport)
        $export.Add_Click({$picker=[Windows.Forms.SaveFileDialog]::new();try{$picker.Filter='Text report (*.txt)|*.txt';$picker.FileName='LiteStep-'+$Mode+'-'+(Get-Date -Format yyyyMMdd-HHmmss)+'.txt';if($picker.ShowDialog($dialog) -eq 'OK'){$stream=[IO.File]::Open($picker.FileName,[IO.FileMode]::CreateNew);try{$bytes=[Text.Encoding]::UTF8.GetBytes($output.Text);$stream.Write($bytes,0,$bytes.Length)}finally{$stream.Dispose()}}}catch{$output.Text+="`r`n"+$_.Exception.Message}finally{$picker.Dispose()}})
        if(!$RenderPath){& $loadReport}else{$output.Text='Read-only report preview. Refresh takes a new snapshot; this rendering does not query the running desktop.'}
    }
    $output.AccessibleName=$titles[$Mode]+' details';Initialize-LauncherAccessibility $area
    try{
        if($InspectLayout){& $InspectLayout $dialog}
        if($RenderPath){function Handles($c){$null=$c.Handle;foreach($child in $c.Controls){Handles $child}};Handles $dialog;$dialog.PerformLayout();$image=[Drawing.Bitmap]::new($dialog.Width,$dialog.Height);try{$dialog.DrawToBitmap($image,[Drawing.Rectangle]::new(0,0,$dialog.Width,$dialog.Height));$image.Save($RenderPath)}finally{$image.Dispose()}}
        elseif($Owner){[void]$dialog.ShowDialog($Owner)}else{[void]$dialog.ShowDialog()}
    }finally{$dialog.Dispose()}
    return $ui.Changed
}
