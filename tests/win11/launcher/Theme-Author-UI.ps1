. (Join-Path $PSScriptRoot 'Theme-V1.ps1')
. (Join-Path $PSScriptRoot 'Theme-Author.ps1')
. (Join-Path $PSScriptRoot 'Theme-Thumbnail.ps1')
. (Join-Path $PSScriptRoot 'Live-Appearance.ps1')
. (Join-Path $PSScriptRoot 'Theme-Starter.ps1')
. (Join-Path $PSScriptRoot 'Distribution-Check.ps1')

function New-ThemeButton([string]$Label,[scriptblock]$Click) {
    $button=[Windows.Forms.Button]::new()
    $button.Text=$Label
    $button.AutoSize=$true
    $button.Padding=[Windows.Forms.Padding]::new(5,2,5,2)
    $button.Add_Click($Click)
    return $button
}

function Show-NewThemeOptions($Owner) {
    $dialog=[Windows.Forms.Form]::new()
    try{
        $dialog.Text='New from SLATE'
        $dialog.StartPosition='CenterParent'
        $dialog.FormBorderStyle='FixedDialog'
        $dialog.MinimizeBox=$false
        $dialog.MaximizeBox=$false
        $dialog.Font=$Owner.Font
        $dialog.ClientSize=[Drawing.Size]::new(385,150)
        $name=[Windows.Forms.TextBox]::new()
        $name.AccessibleName='Theme name'
        $name.SetBounds(100,14,267,28)
        $name.MaxLength=48
        $name.Text='My SLATE'
        $palette=[Windows.Forms.ComboBox]::new()
        $palette.AccessibleName='Starting palette'
        $palette.DropDownStyle='DropDownList'
        $palette.SetBounds(100,52,267,28)
        $palette.Items.AddRange(@('Original','Light'))
        $palette.SelectedIndex=0
        foreach($pair in @(@('Name',18),@('Palette',56))){
            $label=[Windows.Forms.Label]::new()
            $label.Text=$pair[0];$label.SetBounds(16,$pair[1],82,25)
            $dialog.Controls.Add($label)
        }
        $create=New-ThemeButton 'Create theme' {}
        $create.DialogResult='OK';$create.Location=[Drawing.Point]::new(143,102)
        $cancel=New-ThemeButton 'Cancel' {}
        $cancel.DialogResult='Cancel';$cancel.Location=[Drawing.Point]::new(275,102)
        $dialog.Controls.AddRange(@($name,$palette,$create,$cancel))
        $dialog.AcceptButton=$create;$dialog.CancelButton=$cancel
        if($dialog.ShowDialog($Owner) -eq 'OK'){
            return @{Name=$name.Text;BaseId=$(if($palette.SelectedIndex -eq 1){'slate-light'}else{'slate'})}
        }
    }finally{$dialog.Dispose()}
}
function Show-ThemeDecision($Owner) {
    $dialog=[Windows.Forms.Form]::new()
    $dialog.Text='Theme preview'
    $dialog.StartPosition='CenterParent'
    $dialog.FormBorderStyle='FixedDialog'
    $dialog.MinimizeBox=$false
    $dialog.MaximizeBox=$false
    $dialog.Font=$Owner.Font
    $dialog.ClientSize=[Drawing.Size]::new(385,100)
    $notice=[Windows.Forms.Label]::new()
    $notice.SetBounds(14,12,360,28)
    $dialog.Controls.Add($notice)
    $keep=New-ThemeButton 'Keep theme' {}
    $keep.DialogResult='OK'
    $keep.Location=[Drawing.Point]::new(140,52)
    $back=New-ThemeButton 'Revert' {}
    $back.DialogResult='Cancel'
    $back.Location=[Drawing.Point]::new(270,52)
    $dialog.Controls.AddRange(@($keep,$back))
    $dialog.CancelButton=$back
    $clock=[Diagnostics.Stopwatch]::StartNew()
    $timer=[Windows.Forms.Timer]::new()
    $timer.Interval=250
    $notice.Text='Reverting in 60 seconds.'
    $timer.Add_Tick({
        $remaining=60-[int][Math]::Floor($clock.Elapsed.TotalSeconds)
        $notice.Text="Reverting in $remaining seconds."
        if($remaining -le 0){$dialog.DialogResult='Cancel';$dialog.Close()}
    })
    try{$timer.Start();return $dialog.ShowDialog($Owner) -eq 'OK'}
    finally{$timer.Dispose();$dialog.Dispose()}
}

function Show-ThemeAuthor([string]$Root,[string]$Initial,$Owner,[scriptblock]$OnReady,[switch]$Offline,[string]$DistributionRoot='') {
    $lock=[Threading.Mutex]::new($false,'Local\LiteStepV1ThemeAuthor')
    try{$locked=$lock.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
    if(!$locked){$lock.Dispose();throw 'Another theme editor is open.'}
    $window=[Windows.Forms.Form]::new()
    try{
        $window.Text='LiteStep theme editor'
        if($Offline){$window.Text+=' — offline workbench (desktop unchanged)'}
        $window.Font=[Drawing.Font]::new('Segoe UI',10)
        $window.AutoScaleMode='Dpi'
        $window.StartPosition='CenterParent'
        $window.ClientSize=[Drawing.Size]::new(730,560)
        $window.MinimumSize=[Drawing.Size]::new(650,450)
        $layout=[Windows.Forms.TableLayoutPanel]::new()
        $layout.Dock='Fill'
        $layout.Padding=[Windows.Forms.Padding]::new(12)
        $layout.ColumnCount=1
        $layout.RowCount=4
        foreach($size in @('AutoSize','Percent','AutoSize','AutoSize')){
            $row=[Windows.Forms.RowStyle]::new()
            $row.SizeType=$size
            if($size -eq 'Percent'){$row.Height=100}
            [void]$layout.RowStyles.Add($row)
        }
        $window.Controls.Add($layout)
        function New-AuthorRow {
            $panel=[Windows.Forms.FlowLayoutPanel]::new()
            $panel.Dock='Fill'
            $panel.AutoSize=$true
            $panel.WrapContents=$true
            return $panel
        }
        $top=New-AuthorRow
        $layout.Controls.Add($top,0,0)
        $list=[Windows.Forms.ComboBox]::new()
        $list.DropDownStyle='DropDownList'
        $list.AccessibleName='Installed v1 themes'
        $list.Width=245
        $top.Controls.Add($list)
        $tabs=[Windows.Forms.TabControl]::new()
        $tabs.Dock='Fill'
        $layout.Controls.Add($tabs,0,1)
        $appearance=[Windows.Forms.TabPage]::new('Appearance')
        $sourcePage=[Windows.Forms.TabPage]::new('Theme source')
        $desktopPage=[Windows.Forms.TabPage]::new('Desktop')
        $tabs.TabPages.AddRange(@($desktopPage,$appearance,$sourcePage))
        $companions=[Windows.Forms.TabPage]::new('Companions')
        $details=[Windows.Forms.Label]::new()
        $details.SetBounds(24,26,600,122);$details.AutoEllipsis=$true
        $saveCompanions=New-ThemeButton 'Export matching styles…' {
            $picker=[Windows.Forms.FolderBrowserDialog]::new()
            try{
                if($picker.ShowDialog($window) -eq 'OK'){
                    $dest=Export-ThemeCompanionFiles $Root (Split-Path $editor.Path) $picker.SelectedPath
                    $message.Text="Companion files saved in $dest. See README.txt."
                }
            }catch{Show-AuthorProblem $_.Exception.Message}finally{$picker.Dispose()}
        }
        $saveCompanions.SetBounds(24,160,235,42)
        $companions.Controls.AddRange(@($details,$saveCompanions))
        [void]$tabs.TabPages.Add($companions)
        $reportPage=[Windows.Forms.TabPage]::new('Checks')
        $reportView=[Windows.Forms.TextBox]::new()
        $reportView.Name='ThemeValidationReport';$reportView.Dock='Fill';$reportView.Multiline=$true;$reportView.ReadOnly=$true;$reportView.ScrollBars='Both';$reportView.WordWrap=$false
        $reportView.Font=[Drawing.Font]::new('Consolas',10)
        $reportPage.Controls.Add($reportView);$tabs.TabPages.Add($reportPage)
        $tabs.SelectedTab=$desktopPage
        $imageView=[Windows.Forms.PictureBox]::new()
        $imageView.Name='ThemeDesktopThumbnail'
        $imageView.Dock='Fill'
        $imageView.SizeMode='Zoom'
        $imageView.BackColor=[Drawing.Color]::FromArgb(32,39,48)
        $imageView.AccessibleName='Whole desktop preview'
        $desktopPage.Controls.Add($imageView)
        $imageActions=New-AuthorRow
        $imageActions.Dock='Bottom'
        $desktopPage.Controls.Add($imageActions)
        $imageLabel=[Windows.Forms.Label]::new()
        $imageLabel.AutoSize=$true
        $imageLabel.Anchor='Left'
        $imageActions.Controls.Add($imageLabel)
        $sceneMode=[Windows.Forms.ComboBox]::new();$sceneMode.Name='ThemeSceneMode';$sceneMode.DropDownStyle='DropDownList';$sceneMode.Width=140
        $sceneMode.Items.AddRange(@('Author screenshot','Normal','Hover','Pressed'));$sceneMode.SelectedIndex=0
        $sceneDesign=[Windows.Forms.ComboBox]::new();$sceneDesign.DropDownStyle='DropDownList';$sceneDesign.Width=85
        $sceneDesign.Items.AddRange(@('SLATE','EMBER','AERO'));$sceneDesign.SelectedIndex=0
        $imageActions.Controls.AddRange(@($sceneMode,$sceneDesign))
        $grid=[Windows.Forms.DataGridView]::new()
        $grid.Dock='Fill'
        $grid.RowHeadersVisible=$false
        $grid.AllowUserToAddRows=$false
        $grid.AllowUserToDeleteRows=$false
        $grid.AutoSizeColumnsMode='Fill'
        $grid.SelectionMode='CellSelect'
        $grid.AccessibleName='Theme appearance settings'
        [void]$grid.Columns.Add('Setting','Setting')
        [void]$grid.Columns.Add('Value','Value')
        $grid.Columns[0].ReadOnly=$true
        foreach($column in $grid.Columns){$column.SortMode='NotSortable'}
        $appearance.Controls.Add($grid)
        $source=[Windows.Forms.TextBox]::new()
        $source.Multiline=$true
        $source.Dock='Fill'
        $source.ScrollBars='Both'
        $source.WordWrap=$false
        $source.AcceptsTab=$true
        $source.AcceptsReturn=$true
        $source.Font=[Drawing.Font]::new('Consolas',10)
        $source.AccessibleName='Theme source'
        $source.MaxLength=65536
        $sourcePage.Controls.Add($source)
        $message=[Windows.Forms.Label]::new()
        $message.Dock='Fill'
        $message.AutoSize=$true
        $message.MaximumSize=[Drawing.Size]::new(680,0)
        $message.Padding=[Windows.Forms.Padding]::new(0,6,0,6)
        $layout.Controls.Add($message,0,2)
        $actions=New-AuthorRow
        $layout.Controls.Add($actions,0,3)
        $editor=@{Path='';Original='';SavedText='';Loading=$false;Kept=$null;Recovery=$null}
        $rules=Get-ThemeV1Rules
        function Get-EditorPicturePath {
            $id=Split-Path (Split-Path $editor.Path) -Leaf
            Get-SuitePath $Root ("skins/v1/"+$id+"/preview.png")
        }
        function Update-DesktopThumbnail {
            $old=$imageView.Image
            $imageView.Image=$null
            if($old){$old.Dispose()}
            try{
                $picture=Get-EditorPicturePath
                if($sceneMode.SelectedIndex -eq 0 -and [IO.File]::Exists($picture)){
                    if([IO.FileInfo]::new($picture).Length -gt 8MB){throw 'Screenshot exceeds 8 MB.'}
                    $imageView.Image=Read-AuthorScreenshot ([IO.File]::ReadAllBytes($picture))
                    $imageLabel.Text='Theme screenshot'
                }else{
                    $state=if($sceneMode.SelectedIndex -gt 0){[string]$sceneMode.SelectedItem}else{'Normal'}
                    $imageView.Image=New-ThemeSampleDesktop (Read-AuthorTheme $source.Text) $Root (Split-Path $editor.Path) $state ([string]$sceneDesign.SelectedItem)
                    $imageLabel.Text='Sample desktop (illustrative)'
                }
            }catch{$imageLabel.Text='Preview unavailable';$message.Text=$_.Exception.Message}
        }
        $sceneMode.Add_SelectedIndexChanged({if($editor.Path){Update-DesktopThumbnail}})
        $sceneDesign.Add_SelectedIndexChanged({if($editor.Path){Update-DesktopThumbnail}})
        $imageActions.Controls.Add((New-ThemeButton 'Enlarge' {
            if(!$imageView.Image){return}
            $large=[Windows.Forms.Form]::new()
            try{
                $large.Text=$list.SelectedItem+' — '+$imageLabel.Text
                $large.StartPosition='CenterParent'
                $screen=[Windows.Forms.Screen]::FromControl($window).WorkingArea
                $large.ClientSize=[Drawing.Size]::new([Math]::Min($imageView.Image.Width,$screen.Width*.9),[Math]::Min($imageView.Image.Height,$screen.Height*.85))
                $view=[Windows.Forms.PictureBox]::new()
                $view.Dock='Fill';$view.SizeMode='Zoom';$view.BackColor=$imageView.BackColor
                $view.Image=$imageView.Image
                $large.Controls.Add($view)
                $large.KeyPreview=$true
                $large.Add_KeyDown({param($sender,$e) if($e.KeyCode -eq 'Escape'){$sender.Close()}})
                [void]$large.ShowDialog($window)
            }finally{$large.Dispose()}
        }))
        $imageActions.Controls.Add((New-ThemeButton 'Set screenshot…' {
            $file=[Windows.Forms.OpenFileDialog]::new()
            try{
                $file.Filter='Desktop screenshot (*.png)|*.png'
                if($file.ShowDialog($window) -ne 'OK'){return}
                Set-AuthorScreenshot (Get-EditorPicturePath) (Get-AuthorScreenshotBytes $file.FileName)
                Update-DesktopThumbnail
                $message.Text='Screenshot saved for this theme.'
            }catch{Show-AuthorProblem $_.Exception.Message}finally{$file.Dispose()}
        }))
        function Show-AuthorProblem([string]$Problem) {
            $message.Text=$Problem
            if($Problem -match 'Theme line (\d+)'){
                $line=[int]$Matches[1]-1
                $tabs.SelectedTab=$sourcePage
                [void]$source.Focus()
                $lines=[regex]::Matches($source.Text,'(?m)^[^\r\n]*')
                if($line -ge 0 -and $line -lt $lines.Count){$source.Select($lines[$line].Index,$lines[$line].Length)}
                else{$source.Select($source.TextLength,0)}
                $source.ScrollToCaret()
            }
        }
        function Update-AuthorGrid {
            $values=Read-AuthorTheme $source.Text
            $editor.Loading=$true
            try{
                $grid.Rows.Clear()
                foreach($key in $rules.Keys){
                    $index=$grid.Rows.Add(($key -creplace '(?<=[a-z])(?=[A-Z])',' '),$values[$key])
                    $row=$grid.Rows[$index]
                    $row.Tag=$key
                    $row.Cells[0].ToolTipText=$key
                    $row.Cells[1].ReadOnly=$key -in @('ThemeId','ThemeFormatVersion')
                    $pattern=$rules[$key][1]
                    if($pattern -match '^\^\(([\w|]+)\)(dip)?\$$'){
                        $options=$Matches[1].Split('|')
                        $suffix=$Matches[2]
                        $combo=[Windows.Forms.DataGridViewComboBoxCell]::new()
                        foreach($option in $options){[void]$combo.Items.Add($option+$suffix)}
                        $row.Cells[1]=$combo
                        $combo.Value=$values[$key]
                    }
                    if($key -eq 'ApplicationsButtonDesign'){
                        $row.Cells[0].Value='Start button design'
                        $row.Cells[0].ToolTipText='Artwork with normal, hover and pressed states. Choosing a design enables the image button.'
                        $choices=[Data.DataTable]::new()
                        [void]$choices.Columns.Add('Value');[void]$choices.Columns.Add('Label')
                        foreach($pair in @(@('Default','Theme default'),@('SlateStep','SLATE Step'),@('BrassKnob','Brass Knob'),@('GoldSeam','Gold Seam'))){[void]$choices.Rows.Add($pair)}
                        $combo=[Windows.Forms.DataGridViewComboBoxCell]::new()
                        $combo.DisplayMember='Label';$combo.ValueMember='Value';$combo.DataSource=$choices
                        $row.Cells[1]=$combo;$combo.Value=$values[$key]
                    }
                    if($key -like '*Color'){
                        $rgb=[Drawing.ColorTranslator]::FromHtml('#'+$values[$key].Substring(4))
                        $row.Cells[1].Style.BackColor=$rgb
                        $row.Cells[1].Style.ForeColor=if($rgb.GetBrightness() -gt .55){[Drawing.Color]::Black}else{[Drawing.Color]::White}
                    }
                }
            }finally{$editor.Loading=$false}
        }
        function Open-AuthorFile([string]$Path) {
            $editor.Path=$Path
            $saveCompanions.Enabled=$false
            $details.Text='This theme has no matching dock or GlassMetrics profile. Your existing choices stay in effect.'
            try{
                $profile=Read-ThemeCompanions (Split-Path $Path)
                if($profile){
                    $layout=if($profile.glassMetrics['layout'] -eq 'Row'){'   •   Row (manual)'}else{''}
                    $details.Text="Dock   $($profile.dock.style)   $($profile.dock.tint)$layout`r`nGlassMetrics   Glass $($profile.glassMetrics.glass)   Tint $($profile.glassMetrics.tint)   Accent $($profile.glassMetrics.accent)`r`n`r`nExport the saved theme's optional settings and setup instructions to a new folder. Your current desktop stays unchanged."
                    $saveCompanions.Enabled=$true
                }
            }catch{$details.Text=$_.Exception.Message}
            $editor.Original=[IO.File]::ReadAllText($Path)
            $source.Text=[regex]::Replace($editor.Original,'\r\n|\r|\n',[Environment]::NewLine)
            $editor.SavedText=$source.Text
            $list.SelectedItem=Split-Path (Split-Path $Path) -Leaf
            Update-DesktopThumbnail
            try{Update-AuthorGrid;if($imageView.Image){$message.Text=''}}catch{Show-AuthorProblem $_.Exception.Message}
        }
        function Update-AuthorList([string]$Id) {
            $list.Items.Clear()
            foreach($name in (Get-SuiteSkinOptions $Root).Keys){
                if($name.EndsWith(' (v1)')){[void]$list.Items.Add($name.Substring(0,$name.Length-5))}
            }
            if(!$list.Items.Contains($Id)){$Id='slate'}
            Open-AuthorFile (Get-AuthorThemePath $Root $Id)
        }
        function Can-LeaveDraft {
            [void]$grid.EndEdit()
            if($source.Text -ceq $editor.SavedText){return $true}
            return [Windows.Forms.MessageBox]::Show($window,'Discard unsaved theme edits?','Theme editor','YesNo','Question','Button2') -eq 'Yes'
        }
        function Get-CheckedDraft {
            [void]$grid.EndEdit()
            Get-AuthorDraft $Root $editor.Path $source.Text
        }
        $list.Add_SelectionChangeCommitted({
            try{
                if(Can-LeaveDraft){Open-AuthorFile (Get-AuthorThemePath $Root ([string]$list.SelectedItem))}
                else{$list.SelectedItem=Split-Path (Split-Path $editor.Path) -Leaf}
            }catch{Show-AuthorProblem $_.Exception.Message}
        })
        $grid.Add_CurrentCellDirtyStateChanged({if($grid.IsCurrentCellDirty -and $grid.CurrentCell -is [Windows.Forms.DataGridViewComboBoxCell]){[void]$grid.CommitEdit('Commit')}})
        $grid.Add_CellValueChanged({param($sender,$eventArgs)
            if($editor.Loading -or $eventArgs.RowIndex -lt 0 -or $eventArgs.ColumnIndex -ne 1){return}
            $row=$grid.Rows[$eventArgs.RowIndex]
            if($row.Tag){
                $value=[string]$row.Cells[1].Value
                if($row.Tag -in @('ThemeName','TaskbarButtonFont','ApplicationsText','PopupBrandText')){$value='"'+$value.Trim('"')+'"'}
                $source.Text=Set-TaskbarRCValue $source.Text $row.Tag $value
                if($row.Tag -eq 'ApplicationsButtonDesign'){
                    $source.Text=Set-TaskbarRCValue $source.Text 'ApplicationsStyle' 'Metal'
                    $editor.Loading=$true
                    try{foreach($styleRow in $grid.Rows){if($styleRow.Tag -eq 'ApplicationsStyle'){$styleRow.Cells[1].Value='Metal'}}}finally{$editor.Loading=$false}
                }
            }
        })
        $tabs.Add_SelectedIndexChanged({
            if($tabs.SelectedTab -eq $appearance){try{Update-AuthorGrid}catch{Show-AuthorProblem $_.Exception.Message}}
            if($tabs.SelectedTab -eq $desktopPage -and $editor.Path){Update-DesktopThumbnail}
        })
        $top.Controls.Add((New-ThemeButton 'New from SLATE' {
            try{
                if(!(Can-LeaveDraft)){return}
                $options=Show-NewThemeOptions $window
                if(!$options){return}
                $path=New-AuthorTheme $Root $options.Name $options.BaseId
                Update-AuthorList (Split-Path (Split-Path $path) -Leaf)
                $tabs.SelectedTab=$desktopPage
            }catch{Show-AuthorProblem $_.Exception.Message}
        }))
        $top.Controls.Add((New-ThemeButton 'Install ZIP…' {
            $file=[Windows.Forms.OpenFileDialog]::new()
            try{
                if(!(Can-LeaveDraft)){return}
                $file.Filter='LiteStep theme (*.zip)|*.zip'
                if($file.ShowDialog($window) -ne 'OK'){return}
                $path=Import-AuthorTheme $Root $file.FileName
                Update-AuthorList (Split-Path (Split-Path $path) -Leaf)
                $message.Text=if($Offline){'Imported into this workbench. Use Desktop to inspect it.'}else{'Installed. Choose Preview to try it.'}
            }catch{Show-AuthorProblem $_.Exception.Message}finally{$file.Dispose()}
        }))
        $choose=New-ThemeButton 'Choose color…' {
            if(!$grid.CurrentRow -or $grid.CurrentRow.Tag -notlike '*Color'){return}
            $picker=[Windows.Forms.ColorDialog]::new()
            try{
                $cell=$grid.CurrentRow.Cells[1]
                $picker.Color=[Drawing.ColorTranslator]::FromHtml('#'+([string]$cell.Value).Substring(4))
                $picker.FullOpen=$true
                if($picker.ShowDialog($window) -eq 'OK'){
                    $cell.Value='0xFF'+$picker.Color.R.ToString('X2')+$picker.Color.G.ToString('X2')+$picker.Color.B.ToString('X2')
                    $cell.Style.BackColor=$picker.Color
                    $cell.Style.ForeColor=if($picker.Color.GetBrightness() -gt .55){[Drawing.Color]::Black}else{[Drawing.Color]::White}
                }
            }catch{Show-AuthorProblem $_.Exception.Message}finally{$picker.Dispose()}
        }
        $actions.Controls.Add($choose)
        $choose.Enabled=$false
        $grid.Add_SelectionChanged({$choose.Enabled=($null -ne $grid.CurrentRow -and $grid.CurrentRow.Tag -like '*Color')})
        $actions.Controls.Add((New-ThemeButton 'Check theme' {
            try{
                $report=Get-ThemeValidationReport $source.Text (Split-Path $editor.Path) $Root
                $reportView.Text=if($report.Valid){
                    $version=if(Read-ThemeCompanions (Split-Path $editor.Path)){' in a v2 package'}else{''}
                    "Valid v1 theme$version. $($report.Assets) packaged resources checked."
                }else{($report.Issues|ForEach-Object {"$($_.File):$($_.Line) [$($_.Setting)] $($_.Message)"}) -join "`r`n"}
                if($report.Valid){$v=Get-CheckedDraft;$message.Text=$v.ThemeName.Trim('"')+' passes the v1 theme check.'}
                else{$first=$report.Issues[0];Show-AuthorProblem "Theme line $($first.Line): $($first.Message)";$message.Text+=" $($report.Errors) errors; see Checks."}
            }catch{Show-AuthorProblem $_.Exception.Message}
        }))
        $actions.Controls.Add((New-ThemeButton 'Save' {
            try{$null=Get-CheckedDraft;Write-AuthorDraft $Root $editor.Path $source.Text $editor.Original;$editor.Original=$source.Text;$editor.SavedText=$source.Text;$message.Text='Theme saved.'}catch{Show-AuthorProblem $_.Exception.Message}
        }))
        $actions.Controls.Add((New-ThemeButton 'Export ZIP…' {
            $file=[Windows.Forms.SaveFileDialog]::new()
            try{
                $v=Get-CheckedDraft
                $file.Filter='LiteStep theme (*.zip)|*.zip'
                $file.FileName=$v.ThemeId+'.zip'
                if($file.ShowDialog($window) -eq 'OK'){Export-AuthorTheme $source.Text $file.FileName (Get-EditorPicturePath) (Split-Path $editor.Path) $Root;$message.Text='Theme and declared resources exported.'}
            }catch{Show-AuthorProblem $_.Exception.Message}finally{$file.Dispose()}
        }))
        $livePreview=New-ThemeButton 'Preview…' {
            try{
                if($Offline){throw 'Live desktop actions are disabled in this workbench.'}
                $v=Get-CheckedDraft
                $trial=Start-AuthorPreview $Root $editor.Path $source.Text
                $editor.Recovery=$trial
                if(Show-ThemeDecision $window){
                    Confirm-AuthorPreview $trial $editor.Path $source.Text $editor.Original
                    $editor.Original=$source.Text
                    $editor.SavedText=$source.Text
                    $editor.Kept=$v.ThemeId+' (v1)'
                    $editor.Recovery=$null
                    $message.Text='Theme kept.'
                }else{
                    Restore-AuthorPreview $trial
                    $editor.Recovery=$null
                    $message.Text='Previous desktop restored.'
                }
            }catch{
                $problem=$_.Exception.Message
                if($editor.Recovery){
                    try{Restore-AuthorPreview $editor.Recovery;$editor.Recovery=$null}catch{$problem+=' Recovery: '+$_.Exception.Message}
                }
                Show-AuthorProblem $problem
            }
        }
        $livePreview.Enabled=!$Offline
        $actions.Controls.Add($livePreview)
        $top.Controls.Add((New-ThemeButton 'Starter kit…' {
            $folder=[Windows.Forms.FolderBrowserDialog]::new()
            try{if($folder.ShowDialog($window) -eq 'OK'){$path=New-ThemeStarter $folder.SelectedPath 'My Theme' $Root;$message.Text="Starter created: $path"}}catch{Show-AuthorProblem $_.Exception.Message}finally{$folder.Dispose()}
        }))
        $actions.Controls.Add((New-ThemeButton 'Check distribution' {
            try{
                . (Join-Path $PSScriptRoot 'Button-Art.ps1')
                $target=if($DistributionRoot){$DistributionRoot}else{$Root}
                if(Test-Path (Join-Path $target 'CONTENT-MANIFEST.json')){
                    . (Join-Path $PSScriptRoot 'Distribution-Content.ps1')
                    $r=Get-DistributionContentReport $target
                    $reportView.Text="Staged content valid: $($r.ContentValid). Public release ready: $($r.PublicReleaseReady).`r`n"+($r.PendingNotices|Format-Table Component,ReleaseStatus,Note -Wrap|Out-String -Width 140)+($r.Checks|Format-Table Component,Status,Path,Message -Wrap|Out-String -Width 140)+$r.Note
                    $tabs.SelectedTab=$reportPage;$message.Text='Staging inventory checked; see Checks for content and licensing.'
                    return
                }
                $r=Get-SuiteDistributionReport $target
                $reportView.Text="Read-only check of $target`r`n"+($r.Checks|Format-Table Component,Status,Path,Message -Wrap|Out-String -Width 140)+"`r`n"+$r.Note
                $tabs.SelectedTab=$reportPage;$message.Text="$($r.Failures) distribution problems. See Checks."
            }catch{Show-AuthorProblem $_.Exception.Message}
        }))
        $window.Add_FormClosing({param($sender,$eventArgs)
            try{
                if($editor.Recovery){Restore-AuthorPreview $editor.Recovery;$editor.Recovery=$null}
                if(!(Can-LeaveDraft)){$eventArgs.Cancel=$true}
            }catch{$eventArgs.Cancel=$true;Show-AuthorProblem $_.Exception.Message}
        })
        Update-AuthorList ($Initial -replace ' \(v1\)$','')
        if($OnReady){& $OnReady $window $grid $source $list $actions $top}
        else{[void]$window.ShowDialog($Owner)}
        return $editor.Kept
    }finally{if($imageView -and $imageView.Image){$imageView.Image.Dispose()};$window.Dispose();$lock.ReleaseMutex();$lock.Dispose()}
}
