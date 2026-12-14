. (Join-Path $PSScriptRoot 'Theme-Library.ps1')
. (Join-Path $PSScriptRoot 'Theme-Adapters.ps1')
. (Join-Path $PSScriptRoot 'Theme-Preview.ps1')
function Show-SuiteThemeLibrary([string]$Root,[switch]$CheckOnly) {
    Add-Type -AssemblyName System.Windows.Forms
    Add-Type -AssemblyName System.Drawing
    $library=Join-Path $Root 'theme-library'
    $dialog=[Windows.Forms.Form]::new();$dialog.Text='Theme library - LiteStep'
    $dialog.ClientSize=[Drawing.Size]::new(820,700);$dialog.MinimumSize=[Drawing.Size]::new(820,700)
    $previewState=@{Build=$null}
    $dialog.Font=[Drawing.Font]::new('Segoe UI',10);$dialog.StartPosition='CenterParent'
    $heading=[Windows.Forms.Label]::new();$heading.SetBounds(18,14,780,44)
    $heading.Text='Legacy compatibility is deferred. These experimental tools remain available. New themes should use Theme Spec v1 and the main theme selector.'
    $heading.Anchor='Top,Left,Right'
    $themePicker=[Windows.Forms.ComboBox]::new();$themePicker.SetBounds(18,68,530,30);$themePicker.DropDownStyle='DropDownList';$themePicker.DisplayMember='Name';$themePicker.AccessibleName='Imported theme';$themePicker.Anchor='Top,Left,Right'
    $importButton=[Windows.Forms.Button]::new();$importButton.Text='Import ZIP / LSZ';$importButton.SetBounds(566,66,234,34);$importButton.Anchor='Top,Right'
    $entryPicker=[Windows.Forms.ComboBox]::new();$entryPicker.SetBounds(18,111,530,30);$entryPicker.DropDownStyle='DropDownList';$entryPicker.AccessibleName='Theme configuration entry';$entryPicker.Anchor='Top,Left,Right'
    $inspect=[Windows.Forms.Button]::new();$inspect.Text='Check compatibility';$inspect.SetBounds(566,109,234,34);$inspect.Anchor='Top,Right';$inspect.Enabled=$false
    $report=[Windows.Forms.TextBox]::new();$report.SetBounds(18,156,782,350);$report.Multiline=$true;$report.ReadOnly=$true;$report.ScrollBars='Both';$report.WordWrap=$false;$report.Anchor='Top,Bottom,Left,Right';$report.AccessibleName='Theme compatibility report'
    $report.Text='Choose an archive to begin. The original files are preserved in the library.'
    $menuLabel=[Windows.Forms.Label]::new();$menuLabel.Text='Preview menu';$menuLabel.SetBounds(18,520,150,30);$menuLabel.Anchor='Bottom,Left'
    $menuPicker=[Windows.Forms.ComboBox]::new();$menuPicker.SetBounds(175,518,625,30);$menuPicker.DropDownStyle='DropDownList';$menuPicker.DisplayMember='Title';$menuPicker.AccessibleName='Menu for generated preview';$menuPicker.Anchor='Bottom,Left,Right'
    $previewHint=[Windows.Forms.Label]::new();$previewHint.SetBounds(18,560,782,72);$previewHint.Anchor='Bottom,Left,Right';$previewHint.Text='Build components first. This is a partial preview, not full theme activation. Tray icons are samples while Explorer is running.'
    $open=[Windows.Forms.Button]::new();$open.Text='Open library folder';$open.SetBounds(18,650,220,34);$open.Anchor='Bottom,Left'
    $build=[Windows.Forms.Button]::new();$build.Text='Build components';$build.SetBounds(252,650,220,34);$build.Anchor='Bottom,Left';$build.Enabled=$false
    $preview=[Windows.Forms.Button]::new();$preview.Text='Preview parts';$preview.SetBounds(486,650,150,34);$preview.Anchor='Bottom,Left';$preview.Enabled=$false
    $close=[Windows.Forms.Button]::new();$close.Text='Close';$close.SetBounds(650,650,150,34);$close.Anchor='Bottom,Right';$close.DialogResult='Cancel';$dialog.CancelButton=$close
    function Refresh-ThemeChoices([string]$Selected='') {
        $themePicker.Items.Clear()
        foreach($item in @(Get-SuiteThemeLibrary $library)){[void]$themePicker.Items.Add($item);if($item.Id -eq $Selected){$themePicker.SelectedItem=$item}}
        if($themePicker.SelectedIndex -lt 0 -and $themePicker.Items.Count){$themePicker.SelectedIndex=0}
    }
    $themePicker.Add_SelectedIndexChanged({
        $entryPicker.Items.Clear();$inspect.Enabled=$false;$build.Enabled=$false;$preview.Enabled=$false;$previewState.Build=$null;$menuPicker.Items.Clear()
        $item=$themePicker.SelectedItem
        if(-not $item){return}
        if($item.PSObject.Properties['Error']){$report.Text=$item.Error;return}
        foreach($entry in $item.Entries){[void]$entryPicker.Items.Add($entry)}
        if($entryPicker.Items.Count -eq 1){$entryPicker.SelectedIndex=0}
        $report.Text=if($entryPicker.Items.Count -gt 1){'This archive has several entry files. Choose the intended theme configuration before checking.'}elseif($entryPicker.Items.Count -eq 0){'No theme.rc or step.rc entry was found. The files are preserved, but this archive cannot be inspected yet.'}else{'Ready to check. This does not activate or change the current desktop.'}
    })
    $entryPicker.Add_SelectedIndexChanged({$inspect.Enabled=$entryPicker.SelectedIndex -ge 0;$build.Enabled=$inspect.Enabled;$preview.Enabled=$false;$previewState.Build=$null;$menuPicker.Items.Clear()})
    $importButton.Add_Click({
        $picker=[Windows.Forms.OpenFileDialog]::new();$picker.Filter='LiteStep theme archives (*.zip;*.lsz)|*.zip;*.lsz';$picker.Title='Import original theme'
        try{
            if($picker.ShowDialog($dialog) -eq 'OK'){
                $dialog.UseWaitCursor=$true
                $item=Import-SuiteThemeArchive $picker.FileName $library
                Refresh-ThemeChoices $item.Id
            }
        }catch{[void][Windows.Forms.MessageBox]::Show($dialog,$_.Exception.Message,'Theme import')}finally{$dialog.UseWaitCursor=$false;$picker.Dispose()}
    })
    $inspect.Add_Click({
        try{
            $dialog.UseWaitCursor=$true
            $screen=Get-5impleScreenSize;$dpi=Get-SuitePrimaryDpi
            $plan=Get-SuiteThemePlan $library $themePicker.SelectedItem.Id ([string]$entryPicker.SelectedItem) $Root $screen[0] $screen[1] $dpi
            $report.Text=Format-SuiteThemePlan $plan;$report.SelectionStart=0;$report.ScrollToCaret()
        }catch{$report.Text='Could not inspect theme: '+$_.Exception.Message}finally{$dialog.UseWaitCursor=$false}
    })
    $open.Add_Click({try{New-Item -ItemType Directory -Force $library | Out-Null;Start-Process explorer.exe -ArgumentList ('"'+$library+'"')}catch{[void][Windows.Forms.MessageBox]::Show($dialog,$_.Exception.Message,'Theme library')}})
    $build.Add_Click({
        try{
            $dialog.UseWaitCursor=$true;$build.Enabled=$false
            $screen=Get-5impleScreenSize;$dpi=Get-SuitePrimaryDpi
            $result=Build-SuiteThemeComponents $library $themePicker.SelectedItem.Id ([string]$entryPicker.SelectedItem) $Root $screen[0] $screen[1] $dpi
            $report.Text=Format-SuiteThemeComponents $result;$report.SelectionStart=0;$report.ScrollToCaret()
            $previewState.Build=$result;$menuPicker.Items.Clear()
            foreach($menu in $result.Menu.Menus){[void]$menuPicker.Items.Add($menu)}
            if($menuPicker.Items.Count){$menuPicker.SelectedIndex=0}
            $preview.Enabled=@($result.Components | Where-Object {$_.Output -and ($_.Family -eq 'taskbar3' -or ($_.Family -eq 'popup2' -and $result.Menu.Menus.Count) -or ($_.Family -eq 'lsbox' -and @($_.Output.Layout.Boxes | Where-Object ActionsReady).Count) -or ($_.Family -in @('shortcut2','label') -and @($_.Output.Surfaces | Where-Object ActionsReady).Count))}).Count -gt 0
            $previewHint.Text=if($preview.Enabled){'Ready for a partial preview. Unsupported panels are omitted; the report lists gaps. Use Stop in the launcher or preview window to close it.'}else{'No supported components are ready to preview. The report lists the missing adapters.'}
        }catch{$report.Text='Could not build components: '+$_.Exception.Message}finally{$dialog.UseWaitCursor=$false;$build.Enabled=$entryPicker.SelectedIndex -ge 0}
    })
    $preview.Add_Click({
        try{
            $dialog.UseWaitCursor=$true;$preview.Enabled=$false
            $menu=if($menuPicker.SelectedItem){$menuPicker.SelectedItem.Bang}else{''}
            $p=New-ThemePreview $previewState.Build $Root $menu
            $previewHint.Text=$p.Notes -join ' ';$previewHint.Refresh()
            $null=Start-ThemePreview $Root $p.Manifest
            $report.Text+= "`r`n`r`nPreview running. "+($p.Notes -join ' ')
        }catch{[void][Windows.Forms.MessageBox]::Show($dialog,$_.Exception.Message,'Component preview')}finally{$dialog.UseWaitCursor=$false;$preview.Enabled=$null -ne $previewState.Build}
    })
    foreach($control in @($heading,$themePicker,$importButton,$entryPicker,$inspect,$report,$open,$build,$preview,$close,$menuLabel,$menuPicker,$previewHint)){$dialog.Controls.Add($control)}
    if(Get-Command Initialize-SuiteToolDialog -ErrorAction SilentlyContinue){Initialize-SuiteToolDialog $dialog}
    try{
        Refresh-ThemeChoices
        if($CheckOnly){return [pscustomobject]@{Themes=$themePicker.Items.Count;CanInspect=$inspect.Enabled;CanBuild=$build.Enabled;HasPreviewControl=$true;HasActivationControl=$false}}
        [void]$dialog.ShowDialog()
    }finally{$dialog.Dispose()}
}
