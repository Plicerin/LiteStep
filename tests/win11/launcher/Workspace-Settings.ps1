. (Join-Path $PSScriptRoot 'Workspace-Theme.ps1')
function Show-WorkspaceSettings($Owner,[string]$Root,[guid]$Id,[int]$Number,$Service,[scriptblock]$OnReady){
    $saved=Read-WorkspaceProfile $Root $Id
    $dialog=[Windows.Forms.Form]::new()
    try {
        $dialog.Text="Customize Desktop $Number"
        $dialog.Font=$Owner.Font
        $dialog.AutoScaleMode='Dpi'
        $dialog.StartPosition='CenterParent'
        $dialog.FormBorderStyle='FixedDialog'
        $dialog.MaximizeBox=$false;$dialog.MinimizeBox=$false
        $dialog.ClientSize=[Drawing.Size]::new(550,360)
        function Add-ProfileLabel([string]$text,[int]$y){
            $label=[Windows.Forms.Label]::new()
            $label.Text=$text;$label.SetBounds(16,$y,515,22)
            $dialog.Controls.Add($label)
        }
        function Add-ProfileEdit([string]$name,[string]$value,[int]$y){
            $edit=[Windows.Forms.TextBox]::new()
            $edit.AccessibleName=$name;$edit.Text=$value;$edit.SetBounds(16,$y,407,28)
            $dialog.Controls.Add($edit)
            return $edit
        }
        function Add-ProfileButton([string]$name,[int]$x,[int]$y,[int]$width,[scriptblock]$action){
            $button=[Windows.Forms.Button]::new()
            $button.Text=$name;$button.SetBounds($x,$y,$width,32);$button.Add_Click($action)
            $dialog.Controls.Add($button)
            return $button
        }
        Add-ProfileLabel "Background source for Desktop $Number" 12
        $source=[Windows.Forms.ComboBox]::new();$source.DropDownStyle='DropDownList';$source.SetBounds(16,36,516,28)
        [void]$source.Items.AddRange(@('Use desktop defaults','Follow Windows background','Separate picture for this workspace'))
        $source.SelectedIndex=@('Default','Windows','Picture').IndexOf($saved.WallpaperSource);$dialog.Controls.Add($source)
        $wall=Add-ProfileEdit 'Wallpaper' $saved.Wallpaper 78
        $imageBrowse=Add-ProfileButton 'Browse…' 432 75 100 {
            $picker=[Windows.Forms.OpenFileDialog]::new()
            $bundled=Join-Path $Root 'wallpapers/SLATE'
            if(Test-Path -LiteralPath $bundled -PathType Container){$picker.InitialDirectory=$bundled}
            try{$picker.Filter='Wallpaper images|*.jpg;*.jpeg;*.png;*.bmp;*.tif;*.tiff';if($picker.ShowDialog($dialog) -eq 'OK'){$wall.Text=$picker.FileName}}finally{$picker.Dispose()}
        }
        $wall.Add_TextChanged({if($wall.Text){$source.SelectedIndex=2}})
        $fit=[Windows.Forms.ComboBox]::new();$fit.DropDownStyle='DropDownList';$fit.SetBounds(16,117,516,28)
        [void]$fit.Items.AddRange(@('Fill','Fit','Stretch','Center','Span all monitors'))
        $fit.SelectedIndex=@('10','6','2','0','22').IndexOf($saved.WallpaperFit);$dialog.Controls.Add($fit)
        $source.Add_SelectedIndexChanged({$wall.Enabled=$fit.Enabled=$source.SelectedIndex -eq 2})
        $wall.Enabled=$fit.Enabled=$source.SelectedIndex -eq 2
        Add-ProfileLabel 'Icon folder' 159
        $folder=Add-ProfileEdit 'Icon folder' $saved.IconFolder 183
        $null=Add-ProfileButton 'Browse…' 432 180 100 {
            $picker=[Windows.Forms.FolderBrowserDialog]::new()
            try{if($picker.ShowDialog($dialog) -eq 'OK'){$folder.Text=$picker.SelectedPath}}finally{$picker.Dispose()}
        }
        $null=Add-ProfileButton 'Use Windows Desktop folder' 16 218 220 {$folder.Text='Desktop'}
        $null=Add-ProfileButton 'Use desktop defaults' 245 218 165 {$wall.Clear();$folder.Clear();$source.SelectedIndex=0}
        Add-ProfileLabel 'Windows background includes its slideshow and per-monitor choices.' 261
        Add-ProfileLabel 'Icon positions remain saved separately for each workspace.' 284
        $dialog.AcceptButton=Add-ProfileButton 'Save' 314 315 103 {
            try{
                if($Service.List() -notcontains $Id){throw 'Windows has removed this workspace.'}
                $image=if($source.SelectedIndex -eq 2){$wall.Text}else{''}
                Save-WorkspaceProfile $Root $Id $image $folder.Text $saved.Original @('Default','Windows','Picture')[$source.SelectedIndex] @('10','6','2','0','22')[$fit.SelectedIndex]
                $dialog.DialogResult='OK'
            }catch{if($OnReady){throw};[void][Windows.Forms.MessageBox]::Show($dialog,$_.Exception.GetBaseException().Message,'Workspace settings','OK','Warning')}
        }
        $cancel=Add-ProfileButton 'Cancel' 428 315 104 {}
        $cancel.DialogResult='Cancel';$dialog.CancelButton=$cancel
        Initialize-WorkspaceDialogTheme $dialog $Root
        if($OnReady){& $OnReady $dialog $wall $folder;return $dialog.DialogResult -eq 'OK'}
        return $dialog.ShowDialog($Owner) -eq 'OK'
    }finally{$dialog.Dispose()}
}
