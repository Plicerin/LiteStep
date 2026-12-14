# Windows PowerShell 5.1. These settings affect only the LiteStep desktop layer.
$DesktopPreferenceChoices=[ordered]@{
    Visibility=@('Keep current','Shown','Hidden')
    IconSize=@('Keep current','24','32','48','64')
    LabelSize=@('Keep current','10','11','12','13','14','16','18')
    Clock=@('Keep current','12-hour','24-hour','12-hour with date','24-hour with date')
}
function ConvertTo-DesktopPreferences([string]$Text,$Preferences) {
    if($null -eq $Preferences){return $Text}
    foreach($key in $DesktopPreferenceChoices.Keys){
        if($DesktopPreferenceChoices[$key] -cnotcontains $Preferences[$key]){throw "Invalid desktop setting: $key"}
    }
    if($Preferences.Visibility -ne 'Keep current'){
        $Text=Set-TaskbarRCValue $Text 'DesktopPreviewIcon' $(if($Preferences.Visibility -eq 'Shown'){'true'}else{'false'})
    }
    # Legacy nIcon consumes physical pixels. Retain tile geometry and saved icon
    # positions; validate each size against the current tile dimensions.
    if($Preferences.IconSize -ne 'Keep current' -or $Preferences.LabelSize -ne 'Keep current'){
        $size=[int](Get-TaskbarRCValue $Text 'PreviewIconsIconSize' '48')
        $font=[double]::Parse((Get-TaskbarRCValue $Text 'PreviewIconsIconFontSize' '13'),[Globalization.CultureInfo]::InvariantCulture)
        if($Preferences.IconSize -ne 'Keep current'){$size=[int]$Preferences.IconSize}
        if($Preferences.LabelSize -ne 'Keep current'){$font=[int]$Preferences.LabelSize}
        $offset=[double]::Parse((Get-TaskbarRCValue $Text 'PreviewIconsIconTextOffsetTop' '56'),[Globalization.CultureInfo]::InvariantCulture)
        if($Preferences.IconSize -ne 'Keep current'){$offset=$size+8}
        $width=[double](Get-TaskbarRCValue $Text 'PreviewIconsTileWidth' '110')
        $height=[double](Get-TaskbarRCValue $Text 'PreviewIconsTileHeight' '110')
        if($width -lt $size+8 -or $height -lt $offset+2*$font){throw 'These sizes do not fit the custom icon tiles. Choose smaller sizes or edit the tile dimensions.'}
        if($Preferences.IconSize -ne 'Keep current'){
            $Text=Set-TaskbarRCValue $Text 'PreviewIconsIconSize' ([string]$size)
            $Text=Set-TaskbarRCValue $Text 'PreviewIconsIconTextOffsetTop' ([string]($size+8))
        }
        if($Preferences.LabelSize -ne 'Keep current'){$Text=Set-TaskbarRCValue $Text 'PreviewIconsIconFontSize' $Preferences.LabelSize}
    }
    if($Preferences.Clock -ne 'Keep current'){
        $format=if($Preferences.Clock.StartsWith('12-')){'%I:%M %p'}else{'%H:%M'}
        $value="[Time('$format')]"
        if($Preferences.Clock.EndsWith('with date')){$value+="   [Time('%a %d %b')]"}
        $Text=Set-TaskbarRCValue $Text 'PreviewClockText' ('"'+$value+'"')
    }
    return $Text
}
function Apply-DesktopSettingsSession([string]$Root) {
    $state=Get-DesktopSession $Root
    if($state.Stopped){return 'Settings saved. They will apply when you start LiteStep.'}
    if($state.Generated){return 'Preset settings saved. The imported component preview keeps its own settings.'}
    $real=Test-TraySessionActive $Root
    # Use saved taskbar choices, not any unapplied edits in the launcher.
    . (Join-Path $PSScriptRoot 'Theme-V1.ps1')
    $skins=Get-SuiteSkinOptions $Root
    $selected=[IO.File]::ReadAllText((Join-Path $Root 'selected-skin.txt')).Trim()
    if(-not $skins.Contains($selected)){throw 'Unknown selected theme; desktop settings saved but not applied.'}
    $source=Get-SuiteThemeText (Join-Path $Root $skins[$selected])
    $controls=Read-TaskbarControls (Join-Path $Root 'taskbar-controls.json') $selected
    $config=Join-Path $Root 'desktop-settings-preview.rc'
    [IO.File]::WriteAllText($config,(ConvertTo-TaskbarPreviewRC $source $controls))
    $null=Restart-SuiteDisplayLayout -Root $Root -Config $config -Real $real
    return 'Desktop settings applied. LiteStep is running.'
}
function Set-DesktopSurfaceOptions([string]$Path,[string]$Wallpaper,[string]$Folder,[string]$Style,$Preferences=$null) {
    if($Wallpaper -and -not (Test-Path -LiteralPath $Wallpaper -PathType Leaf)){throw 'Choose an existing wallpaper image.'}
    if($Folder -ne 'Desktop' -and -not (Test-Path -LiteralPath $Folder -PathType Container)){throw 'Choose an existing icon folder, or use Desktop.'}
    if($Style -notin @('0','2','6','10')){throw 'Choose a wallpaper fit.'}
    foreach($value in @($Wallpaper,$Folder)){if($value -match '["\r\n]'){throw 'That path cannot be saved in step.rc.'}}
    $text=ConvertTo-DesktopPreferences ([IO.File]::ReadAllText($Path)) $Preferences
    $values=[ordered]@{DesktopPreviewWallpaper=('"'+$Wallpaper+'"');DesktopPreviewWallpaperStyle=$Style;PreviewIconsFolder=('"'+$Folder+'"')}
    foreach($key in $values.Keys){$text=Set-TaskbarRCValue $text $key $values[$key]}
    Copy-Item -LiteralPath $Path -Destination ($Path+'.before-desktop-settings') -Force
    [IO.File]::WriteAllText($Path,$text+"`r`n")
}
function Show-DesktopSettings([string]$Root,[switch]$CheckOnly) {
    if(-not $CheckOnly){. (Join-Path $PSScriptRoot 'Desktop-Tools.ps1');Open-SuiteNativeDesktopSettings $Root;return $false}
    $path=Join-Path $Root 'desktop-menu-preview/step.rc'
    $text=[IO.File]::ReadAllText($path)
    if($text -notmatch '(?im)^DesktopPreviewSurface\s+true\s*$'){throw 'The integrated desktop surface is not installed in this preview.'}
    $dialog=New-Object Windows.Forms.Form
    $dialog.Text='Desktop settings';$dialog.ClientSize=New-Object Drawing.Size(600,490)
    $dialog.AutoScaleMode='Font'
    $dialog.StartPosition='CenterParent';$dialog.FormBorderStyle='FixedDialog';$dialog.MaximizeBox=$false;$dialog.MinimizeBox=$false
    $dialog.Font=New-Object Drawing.Font('Segoe UI',10)
    $wallpaper=New-Object Windows.Forms.TextBox;$wallpaper.SetBounds(115,20,355,28)
    $wallpaper.Text=(Get-TaskbarRCValue $text 'DesktopPreviewWallpaper' '').Trim('"')
    $folder=New-Object Windows.Forms.TextBox;$folder.SetBounds(115,105,355,28)
    $folder.Text=(Get-TaskbarRCValue $text 'PreviewIconsFolder' 'Desktop').Trim('"')
    $fit=New-Object Windows.Forms.ComboBox;$fit.SetBounds(115,62,200,28);$fit.DropDownStyle='DropDownList'
    $styles=[ordered]@{'Fill'='10';'Fit'='6';'Stretch'='2';'Center'='0'}
    foreach($name in $styles.Keys){[void]$fit.Items.Add($name)}
    $fit.SelectedIndex=0;$saved=Get-TaskbarRCValue $text 'DesktopPreviewWallpaperStyle' '10'
    foreach($name in $styles.Keys){if($styles[$name] -eq $saved){$fit.SelectedItem=$name}}
    foreach($item in @(@('Wallpaper',24),@('Fit',66),@('Icons from',109))){$label=New-Object Windows.Forms.Label;$label.Text=$item[0];$label.SetBounds(20,$item[1],95,24);$dialog.Controls.Add($label)}
    $chooseImage=New-Object Windows.Forms.Button;$chooseImage.Text='Browse…';$chooseImage.SetBounds(480,18,100,32)
    $chooseImage.Add_Click({
        $picker=New-Object Windows.Forms.OpenFileDialog
        try{
            $picker.Filter='Images|*.jpg;*.jpeg;*.png;*.bmp;*.tif;*.tiff'
            $bundled=Join-Path $Root 'wallpapers/SLATE'
            if(Test-Path -LiteralPath $bundled -PathType Container){$picker.InitialDirectory=$bundled}
            if($picker.ShowDialog($dialog) -eq 'OK'){$wallpaper.Text=$picker.FileName}
        }finally{$picker.Dispose()}
    })
    $chooseFolder=New-Object Windows.Forms.Button;$chooseFolder.Text='Browse…';$chooseFolder.SetBounds(480,103,100,32)
    $chooseFolder.Add_Click({$picker=New-Object Windows.Forms.FolderBrowserDialog;$picker.Description='Folder to show on the LiteStep desktop';if($picker.ShowDialog($dialog) -eq 'OK'){$folder.Text=$picker.SelectedPath};$picker.Dispose()})
    $defaults=New-Object Windows.Forms.Button;$defaults.Text='Use Windows desktop and wallpaper';$defaults.SetBounds(115,147,355,32)
    $defaults.Add_Click({$wallpaper.Text='';$folder.Text='Desktop';$fit.SelectedItem='Fill'})
    $pickers=[ordered]@{};$row=195
    $labels=@{Visibility='Desktop icons';IconSize='Icon size (pixels)';LabelSize='Label size (pixels)';Clock='Clock format'}
    foreach($key in $DesktopPreferenceChoices.Keys){
        $label=New-Object Windows.Forms.Label;$label.Text=$labels[$key];$label.SetBounds(20,$row+4,175,28);$dialog.Controls.Add($label)
        $picker=New-Object Windows.Forms.ComboBox;$picker.DropDownStyle='DropDownList';$picker.SetBounds(205,$row,375,30);$picker.AccessibleName=$labels[$key]
        foreach($choice in $DesktopPreferenceChoices[$key]){[void]$picker.Items.Add($choice)}
        $picker.SelectedIndex=0;$pickers[$key]=$picker;$dialog.Controls.Add($picker);$row+=42
    }
    $hint=New-Object Windows.Forms.Label;$hint.Text='Keep current preserves custom settings. Blank wallpaper uses Windows wallpaper. Apply briefly restarts a running desktop; stopped desktops stay stopped.';$hint.SetBounds(20,370,560,60)
    $apply=New-Object Windows.Forms.Button;$apply.Text='Apply';$apply.SetBounds(350,440,110,32)
    $apply.Add_Click({try{
        $preferences=@{};foreach($key in $pickers.Keys){$preferences[$key]=[string]$pickers[$key].SelectedItem}
        Set-DesktopSurfaceOptions $path $wallpaper.Text.Trim() $folder.Text.Trim() $styles[[string]$fit.SelectedItem] $preferences
        $dialog.DialogResult='OK'
    }catch{[void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'Desktop settings')}})
    $cancel=New-Object Windows.Forms.Button;$cancel.Text='Cancel';$cancel.SetBounds(470,440,110,32);$cancel.DialogResult='Cancel'
    $dialog.CancelButton=$cancel;$dialog.AcceptButton=$apply
    if(Get-Command Initialize-SuiteToolDialog -ErrorAction SilentlyContinue){Initialize-SuiteToolDialog $dialog}
    foreach($control in @($wallpaper,$folder,$fit,$chooseImage,$chooseFolder,$defaults,$hint,$apply,$cancel)){$dialog.Controls.Add($control)}
    try {if($CheckOnly){return $true};return $dialog.ShowDialog() -eq 'OK'} finally {$dialog.Dispose()}
}
