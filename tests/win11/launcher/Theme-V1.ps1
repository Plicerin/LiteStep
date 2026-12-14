# Theme v1: a bounded, declarative primary-bar profile. No legacy adapter dispatch.
function Get-ThemeV1Rules {
    $r=[ordered]@{}
    $r.ThemeFormatVersion=@('1','^1$');$r.ThemeId=@('','^[a-z][a-z0-9-]{0,47}$');$r.ThemeName=@('','^"[A-Za-z0-9][A-Za-z0-9 ._-]{0,47}"$')
    $r.TaskbarPosition=@('Top','^(Top|Bottom)$');$r.TaskbarHeight=@('48dip','^(40|48|56|64)dip$')
    $r.TaskbarAlwaysOnTop=@('false','^(true|false)$')
    $r.TaskbarButtonWidth=@('180dip','^(120|160|180|200|240)dip$')
    $r.TaskbarButtonSpacing=@('4dip','^(0|2|4|6|8|12)dip$')
    $r.TaskbarButtonCornerRadius=@('0dip','^([0-9]|1[0-2])dip$')
    $r.TaskbarButtonFont=@('"Segoe UI"','^"[A-Za-z][A-Za-z0-9 -]{0,63}"$')
    $r.TaskbarButtonFontSize=@('13dip','^(11|12|13|14|15|16)dip$')
    $r.TaskbarButtonFontWeight=@('400','^(400|600|700)$')
    $r.TaskbarButtonIconSize=@('20dip','^(16|20|24)dip$')
    foreach($pair in @(@('TaskbarColor','0xFF171C24'),@('TaskbarButtonColor','0xFF222A36'),@('TaskbarButtonHoverColor','0xFF354359'),@('TaskbarButtonActiveColor','0xFF294D70'),@('TaskbarButtonFlashingColor','0xFF735529'),@('TaskbarButtonTextColor','0xFFF1F5FA'),@('PopupColor','0xFF202833'),@('PopupHoverColor','0xFF354D68'))){$r[$pair[0]]=@($pair[1],'^0xFF[0-9a-fA-F]{6}$')}
    $r.ApplicationsWidth=@('112dip','^(96|112|128|144)dip$');$r.ApplicationsText=@('"Applications"','^"[A-Za-z0-9][A-Za-z0-9 ._-]{0,23}"$')
    $r.ApplicationsStyle=@('Text','^(Text|Brand|Metal)$')
    $r.ApplicationsButtonDesign=@('Default','^(Default|SlateStep|BrassKnob|GoldSeam)$')
    $r.NotificationsEnabled=@('true','^(true|false)$')
    $r.VolumeEnabled=@('true','^(true|false)$')
    $r.WorkspaceSelectorEnabled=@('true','^(true|false)$')
    $r.ClockStyle=@('Plain','^(Plain|Button)$')
    $r.TaskbarTrayWidth=@('160dip','^(128|160|192|224)dip$');$r.TaskbarClockWidth=@('176dip','^(144|160|176|192|208)dip$')
    $r.ClockFormat=@('12h','^(12h|24h)$');$r.PopupWidth=@('280dip','^(240|280|320|360)dip$');$r.PopupItemHeight=@('34dip','^(30|34|38|42)dip$')
    $r.PopupBrandWidth=@('40dip','^(0|24|32|40|48|56|64)dip$');$r.PopupBrandText=@('"LiteStep"','^"[A-Za-z0-9][A-Za-z0-9 ._-]{0,23}"$')
    $r.PopupBrandColor=@('0xFF111821','^0xFF[0-9a-fA-F]{6}$');$r.PopupBrandTextColor=@('0xFFB8CBE2','^0xFF[0-9a-fA-F]{6}$');$r.PopupBrandFontSize=@('24dip','^(18|20|22|24|28|32)dip$')
    $r.DesktopIconTextColor=@('0xFFF1F5FA','^0xFF[0-9a-fA-F]{6}$');$r.MediaControls=@('true','^(true|false)$')
    $r.GlassMetricsEnabled=@('false','^(true|false)$')
    $r.WindowDecorationsEnabled=@('false','^(true|false)$')
    $r.WindowSkinEnabled=@('false','^(true|false)$')
    return $r
}
function Read-ThemeV1([string]$Path) {
    ConvertFrom-ThemeV1Lines ([IO.File]::ReadAllLines($Path))
}
function ConvertFrom-ThemeV1Lines([string[]]$Lines) {
    $rules=Get-ThemeV1Rules;$values=[ordered]@{};$seen=@{};$line=0
    foreach($key in $rules.Keys){$values[$key]=$rules[$key][0]}
    foreach($raw in $Lines){
        $line++;$text=$raw.Trim();if(-not $text -or $text.StartsWith(';')){continue}
        if($text -notmatch '^([A-Za-z][A-Za-z0-9]*)\s+(.+)$'){throw "Theme line ${line}: expected a setting and value."}
        $key=$Matches[1];$value=$Matches[2].Trim()
        if(-not $rules.Contains($key)){throw "Theme line ${line}: unknown v1 setting '$key'. Remove it or choose a supported setting."}
        if($seen.ContainsKey($key)){throw "Theme line ${line}: duplicate setting '$key'. Keep one definition."}
        if($value -cnotmatch $rules[$key][1]){
            $example=$rules[$key][0]
            if($key -eq 'ThemeId'){$example='my-theme'}
            if($key -eq 'ThemeName'){$example='"My Theme"'}
            throw "Theme line ${line}: invalid value for '$key'. Try $key $example."
        }
        # Keep validating legacy theme syntax, but only launcher preferences may select a renderer.
        if($key -in @('WindowDecorationsEnabled','WindowSkinEnabled')){$value='false'}
        $seen[$key]=$true;$values[$key]=$value
    }
    foreach($key in @('ThemeFormatVersion','ThemeId','ThemeName')){
        if(-not $seen.ContainsKey($key)){throw "Theme line $($line+1): add the required $key setting."}
    }
    return $values
}
function Get-SuiteSkinOptions([string]$Root) {
    $options=[ordered]@{}
    $dir=Join-Path $Root 'skins/v1'
    if(Test-Path -LiteralPath $dir){
        foreach($folder in Get-ChildItem -LiteralPath $dir -Directory | Sort-Object Name){
            $path=Join-Path $folder.FullName 'theme.rc';if(-not(Test-Path -LiteralPath $path)){continue}
            # Invalid entries stay selectable so validation can explain the error.
            $options[($folder.Name+' (v1)')]='skins/v1/'+$folder.Name+'/theme.rc'
        }
    }
    foreach($pair in @(@('Current settings','step-typography-preview.rc'),@('Plain','step-plain-preview.rc'),@('5imple','step-5imple-preview.rc'),@('NoOS','step-noos-preview.rc'),@('LiteStep Enhanced','step-enhanced-preview.rc'))){$options[$pair[0]]=$pair[1]}
    return $options
}
function Get-SuiteThemeText([string]$Path,[string]$ResourceDirectory='') {
    $text=[IO.File]::ReadAllText($Path)
    if($Path -notmatch '[\\/]skins[\\/]v1[\\/]' -and $text -notmatch '(?im)^ThemeFormatVersion\s'){return $text}
    $v=Read-ThemeV1 $Path
    $lines=@('; Generated from a validated v1 theme. Edit its theme.rc, not this file.','LSCloseExplorer false','LSSetAsShell false','LSNoShellWarning true','LSNoStartup true','LoadModule "nCore.dll"','LoadModule "nTask.dll"','*nTaskbar Taskbar')
    if($v.GlassMetricsEnabled -eq 'true'){$lines+='LoadModule "GlassMetrics.dll"'}
    foreach($key in $v.Keys){$lines+=$key+' '+$v[$key]}
    if(!$ResourceDirectory){$ResourceDirectory=Split-Path ([IO.Path]::GetFullPath($Path))}
    if(Test-Path -LiteralPath (Join-Path $ResourceDirectory 'theme-package.json')){
        . (Join-Path $PSScriptRoot 'Theme-Package.ps1')
        Assert-ThemePackage $text $ResourceDirectory
        foreach($asset in @(Read-ThemeResources $ResourceDirectory|Where-Object role -like 'start-*')){
            $state=@{'start-normal'='Normal';'start-hover'='Hover';'start-pressed'='Pressed'}[$asset.role]
            $lines+='ThemeStartImage'+$state+' "'+(Get-SuitePath $ResourceDirectory $asset.path)+'"'
        }
    }
    $bar=[int]($v.TaskbarHeight -replace 'dip','');$icon=[int]($v.TaskbarButtonIconSize -replace 'dip','')
    $native=[ordered]@{TaskbarX='0';TaskbarY=$(if($v.TaskbarPosition -eq 'Bottom'){'100%-'+$v.TaskbarHeight}else{'0'});TaskbarWidth='100%';TaskbarTrayAlwaysOnTop=$v.TaskbarAlwaysOnTop;TaskbarPaddingLeft=$v.ApplicationsWidth;TaskbarPaddingRight='0dip';TaskbarPaddingTop='6dip';TaskbarPaddingBottom='6dip';TaskbarColumnSpacing='4dip';TaskbarRowSpacing='0dip';TaskbarStart='TopLeft';ThemeCompanionTextColor=$v.TaskbarButtonTextColor;TaskbarPrimaryDirection='Horizontal';TaskbarButtonHeight=(($bar-12).ToString()+'dip');TaskbarButtonMaxWidth=$v.TaskbarButtonWidth;TaskbarButtonIconX='10dip';TaskbarButtonIconY=('50%-'+($icon/2)+'dip');TaskbarButtonOverlayIconSize='10dip';TaskbarButtonTextOffsetLeft=(($icon+20).ToString()+'dip');TaskbarButtonTextOffsetRight='10dip';TaskbarButtonTextOffsetTop='0dip';TaskbarButtonFontStyle='normal';TaskbarButtonTextAlign='left';TaskbarButtonVerticalAlign='center';TaskbarButtonTextEllipsis='true';TaskbarApplicationsButton='true'}
    $native.TaskbarColumnSpacing=$v.TaskbarButtonSpacing
    if($v.ClockStyle -eq 'Button'){
        # Match the clock's outside gutter without shrinking the Start artwork
        # or consuming the gap before the first running-app button.
        $native.TaskbarPaddingLeft=([int]($v.ApplicationsWidth -replace 'dip$','')+[int]($v.TaskbarButtonSpacing -replace 'dip$','')).ToString()+'dip'
    }
    $native.TaskbarButtonCornerRadiusX=$v.TaskbarButtonCornerRadius
    $native.TaskbarButtonCornerRadiusY=$v.TaskbarButtonCornerRadius
    foreach($key in $native.Keys){$lines+=$key+' '+$native[$key]}
    return ($lines -join "`r`n")+"`r`n"
}
function ConvertTo-ThemeV1Modules([string]$TaskbarText,[string]$ModuleText,[string]$Root,[uint32]$Dpi) {
    # Called only after source validation. Effective taskbar sizes include launcher overrides.
    $get={param($key) Get-TaskbarRCValue $TaskbarText $key ''}
    $px={param($key) [int][Math]::Round((Get-TaskbarDipValue $TaskbarText $key '0dip')*$Dpi/96.0)}
    $height=& $px 'TaskbarHeight';$left=& $px 'ApplicationsWidth';$tray=& $px 'TaskbarTrayWidth';$clock=& $px 'TaskbarClockWidth';$font=& $px 'TaskbarButtonFontSize'
    $screen=Get-5impleScreenSize
    $taskLeft=& $px 'TaskbarPaddingLeft'
    if($taskLeft+$tray+$clock+240*$Dpi/96 -gt $screen[0]){throw 'The v1 bar does not fit this display. Reduce Applications, tray or clock widths.'}
    if($taskLeft+$tray+$clock+240*$Dpi/96+[int](Get-TaskbarRCValue $ModuleText 'DesktopNotificationButtonWidth' '0')+[int](Get-TaskbarRCValue $ModuleText 'DesktopVolumeButtonWidth' '0')+[int](Get-TaskbarRCValue $ModuleText 'DesktopWorkspaceButtonWidth' '0') -gt $screen[0]){throw 'The v1 bar does not fit this display with its companion controls. Reduce the reserved widths or disable NotificationsEnabled, VolumeEnabled or WorkspaceSelectorEnabled.'}
    $topmost=& $get 'TaskbarAlwaysOnTop'
    if($topmost -notin @('true','false') -or (& $get 'TaskbarTrayAlwaysOnTop') -ne $topmost){throw 'The v1 bar and companions must share the same window layer.'}
    Assert-SuiteCapabilities $Root @('primary-bar-v1','tasks','surfaces','menus','clock','tray-notifications','desktop','icons','keyboard','run')
    if((& $px 'PopupBrandWidth') -gt 0){Assert-SuiteCapabilities $Root @('popup-brand-v1')}
    if($topmost -eq 'false'){Assert-SuiteCapabilities $Root @('bar-layer-v1')}
    $media=(& $get 'MediaControls') -eq 'true';if($media){Assert-SuiteCapabilities $Root @('media-playback','audio-volume')}
    $color=(& $get 'TaskbarColor').Replace('0x','#');$foreground=(& $get 'ThemeCompanionTextColor').Replace('0x','#');$hover=(& $get 'TaskbarButtonHoverColor').Replace('0x','#')
    $y=if((& $get 'TaskbarY') -eq '0'){'0'}else{'100%-'+$height}
    $v=[ordered]@{DesktopPreviewTaskbarAlwaysOnTop=$topmost;DesktopPreviewSurfaces='false';DesktopPreviewSurfaceClock='false';DesktopPreviewFloatingPanels='false';DesktopPreviewFloatingPanelControls='false';DesktopPreviewLabel='true';DesktopPreviewApplicationsButton='true';DesktopPreviewLabelFollowTaskbar='true';DesktopPreviewClock='true';DesktopPreviewAudioMedia=$media.ToString().ToLowerInvariant();DesktopPreviewClockInTrayHeader='false';DesktopPreviewPopupSkin='false';DesktopPreviewTrayCompatibility='true';PreviewLabelX=0;PreviewLabelY=$y;PreviewLabelWidth=$left;PreviewLabelHeight=$height;PreviewLabelAlwaysOnTop=$topmost;PreviewLabelBrushType='SolidColor';PreviewLabelColor=$color;PreviewLabelHoverBrushType='SolidColor';PreviewLabelHoverColor=$hover;PreviewLabelPressedBrushType='SolidColor';PreviewLabelPressedColor=(& $get 'TaskbarButtonActiveColor').Replace('0x','#');PreviewLabelText=(& $get 'ApplicationsText');PreviewLabelFont=(& $get 'TaskbarButtonFont');PreviewLabelFontSize=$font;PreviewLabelFontWeight='Regular';PreviewLabelFontStrokeWidth=0;PreviewLabelTextAlign='Center';PreviewLabelTextVerticalAlign='Middle';PreviewLabelFontColor=$foreground;PreviewLabelOutlineWidth=0;SampleTrayX=('100%-'+($tray+$clock+[int](Get-TaskbarRCValue $ModuleText 'DesktopNotificationButtonWidth' '0')+[int](Get-TaskbarRCValue $ModuleText 'DesktopVolumeButtonWidth' '0')+[int](Get-TaskbarRCValue $ModuleText 'DesktopWorkspaceButtonWidth' '0')));SampleTrayY=$y;SampleTrayWidth=$tray;SampleTrayHeight=$height;SampleTrayMaxRows=1;SampleTrayOverflowAction='SizeDown';SampleTrayColumnSpacing=[int][Math]::Round(8*$Dpi/96);PreviewClockX=('100%-'+$clock);PreviewClockY=$y;PreviewClockWidth=$clock;PreviewClockHeight=$height;PreviewClockAlwaysOnTop=$topmost;PreviewClockFontColor=$foreground;PreviewClockText=$(if((& $get 'ClockFormat') -eq '12h'){'"[Time(''%I:%M %p'')]  [Time(''%a %d %b'')]"'}else{'"[Time(''%H:%M'')]  [Time(''%a %d %b'')]"'});PreviewIconsIconFont=(& $get 'TaskbarButtonFont');PreviewIconsIconFontColor=(& $get 'DesktopIconTextColor').Replace('0x','#')}
    # Applications occupies the reserved left slot, but its clickable surface
    # shares the task buttons' vertical inset and height. Keep the slot width.
    $inset=[int][Math]::Round((Get-SuiteTrayLengthPixels (& $get 'TaskbarPaddingTop') $height ($Dpi/96.0)))
    $gap=[int][Math]::Round((Get-SuiteTrayLengthPixels (& $get 'TaskbarColumnSpacing') $left ($Dpi/96.0)))
    if((& $get 'ClockStyle') -eq 'Button'){$v.PreviewLabelX=$gap}
    $v.PreviewLabelWidth=$left-$gap
    $v.PreviewLabelY=if($y -eq '0'){[string]$inset}else{'100%-'+($height-$inset)}
    $v.PreviewLabelHeight=[int][Math]::Round((Get-SuiteTrayLengthPixels (& $get 'TaskbarButtonHeight') $height ($Dpi/96.0)))
    $v.PreviewLabelHoverOutlineWidth=0;$v.PreviewLabelPressedOutlineWidth=0
    # Render the clock bevel at its exact physical pixel size. Text stays native.
    $ModuleText=[regex]::Replace($ModuleText,'(?ms)^; V1ClockInteractionBegin\r?\n.*?^; V1ClockInteractionEnd\r?\n?','')
    # Keep its reserved slot and text size; the bell remains outside this slot.
    $v.PreviewClockCornerRadiusX=0;$v.PreviewClockCornerRadiusY=0
    $v.PreviewClockColor=$color;$v.PreviewClockHoverColor=$color;$v.PreviewClockPressedColor=$color
    $v.PreviewClockHoverOutlineWidth=0;$v.PreviewClockPressedOutlineWidth=0
    foreach($state in @('','Hover','Pressed')){$v['PreviewClock'+$state+'BrushType']='SolidColor';$v['PreviewClock'+$state+'Image']='""'}
    if((& $get 'ClockStyle') -eq 'Button'){
        $v.PreviewClockTextAlign='Center';$v.PreviewClockTextVerticalAlign='Middle'
        $v.PreviewClockTextOffsetLeft=0;$v.PreviewClockTextOffsetRight=0
        $v.PreviewClockTextOffsetTop=0;$v.PreviewClockTextOffsetBottom=0
        $v.PreviewClockY=$v.PreviewLabelY;$v.PreviewClockHeight=$v.PreviewLabelHeight
        $v.PreviewClockWidth=$clock-$gap
        $v.PreviewClockCornerRadiusX=& $px 'TaskbarButtonCornerRadius'
        $v.PreviewClockCornerRadiusY=$v.PreviewClockCornerRadiusX
        $v.PreviewClockColor=$hover
        $v.PreviewClockHoverColor=(& $get 'TaskbarButtonActiveColor').Replace('0x','#')
        $v.PreviewClockPressedColor=(& $get 'TaskbarButtonColor').Replace('0x','#')
        . (Join-Path $PSScriptRoot 'Button-Art.ps1')
        $radius=$v.PreviewClockCornerRadiusX
        # The antialiased art owns the corners; avoid a second native clip edge.
        $v.PreviewClockCornerRadiusX=0;$v.PreviewClockCornerRadiusY=0;$v.PreviewClockOutlineWidth=0
        foreach($state in @('','Hover','Pressed')){
            $artState=if($state){$state}else{'Normal'}
            $art=Get-SlateRaisedButtonImage $Root $v.PreviewClockWidth $v.PreviewClockHeight (& $get 'TaskbarColor') (& $get 'TaskbarButtonHoverColor') $radius $artState
            $v['PreviewClock'+$state+'BrushType']='Image';$v['PreviewClock'+$state+'Image']='"'+$art+'"';$v['PreviewClock'+$state+'ImageScalingMode']='Center'
        }
        # nClock-compat owns and preloads all three states. No cross-module
        # SetImage bang is needed on pointer movement (unsafe in original 0.7).
    }
    if((& $get 'ApplicationsStyle') -eq 'Brand'){
        # Use the menu wordmark's native font and palette, laid out horizontally.
        # Redraw the type at the target DPI; never stretch a captured image.
        $v.PreviewLabelText=& $get 'PopupBrandText'
        $v.PreviewLabelFontWeight='Bold'
        $v.PreviewLabelFontSize=[Math]::Min((& $px 'PopupBrandFontSize'),$v.PreviewLabelHeight-[int][Math]::Round(8*$Dpi/96))
        $v.PreviewLabelFontColor=(& $get 'PopupBrandTextColor').Replace('0x','#')
        $v.PreviewLabelColor=(& $get 'PopupBrandColor').Replace('0x','#')
    }
    if((& $get 'ApplicationsStyle') -eq 'Metal'){
        . (Join-Path $PSScriptRoot 'Button-Art.ps1')
        $v.PreviewLabelText='""'
        $buttonDesign=& $get 'ApplicationsButtonDesign'
        if(-not $buttonDesign){$buttonDesign='Default'} # Configurations compiled by older launchers.
        foreach($state in @('','Hover','Pressed')){
            $artState=if($state){$state}else{'Normal'}
            $customSource=(& $get ('ThemeStartImage'+$artState)).Trim('"')
            $art=Get-SlateMetalButtonImage $Root $v.PreviewLabelWidth $v.PreviewLabelHeight (& $get 'TaskbarColor') $artState $buttonDesign $customSource
            $v['PreviewLabel'+$state+'BrushType']='Image'
            $v['PreviewLabel'+$state+'Image']='"'+$art+'"'
            $v['PreviewLabel'+$state+'ImageScalingMode']='Center'
        }
        $v.PreviewLabelHoverOutlineWidth=0
        $v.PreviewLabelPressedOutlineWidth=0
    }
    $v['*PreviewLabelOn']='LeftClickUp None !LabelPreviewMenu'
    $ModuleText=[regex]::Replace($ModuleText,'(?im)^\*PreviewLabelOn[^\r\n]*\r?\n?','')
    # Native shell dialogs inherit the shared palette. Font size stays logical;
    # the dialog scales itself for the monitor where it opens.
    $v['RunColor']=(& $get 'PopupColor').Replace('0x','#');$v['RunTextColor']=$foreground
    $v['RunInputColor']=$color;$v['RunButtonColor']=(& $get 'TaskbarButtonColor').Replace('0x','#')
    $v['RunHoverColor']=(& $get 'PopupHoverColor').Replace('0x','#');$v['RunAccentColor']=(& $get 'TaskbarButtonActiveColor').Replace('0x','#')
    $v['RunFont']=& $get 'TaskbarButtonFont';$v['RunFontSize']=Get-TaskbarDipValue $TaskbarText 'TaskbarButtonFontSize' '13dip';$v['RunFontWeight']=& $get 'TaskbarButtonFontWeight'
    $v['DesktopThemeFormatVersion']='1'
    $v['SampleTrayMoreColor']=$foreground;$v['SampleTrayMoreOutlineColor']=$color
    $v['SampleTrayIconHoverColor']=$hover;$v['SampleTrayIconPressedColor']=(& $get 'TaskbarButtonActiveColor').Replace('0x','#')
    $v['SampleTrayTooltipColor']=$v.RunColor;$v['SampleTrayTooltipFontColor']=$foreground
    $v['SampleTrayTooltipFont']=$v.RunFont;$v['SampleTrayTooltipFontSize']=$font;$v['SampleTrayTooltipOutlineColor']=$hover
    $v['SampleTrayTooltipOutlineWidth']=1;$v['SampleTrayTooltipTextOffsetLeft']=8;$v['SampleTrayTooltipTextOffsetRight']=8
    # Explicit user choices survive theme compilation and live reload.
    $v['DesktopThemeClockText']=$v.PreviewClockText
    $clockChoice=Get-TaskbarRCValue $ModuleText 'DesktopClockFormat' '0'
    $clockFormats=@{'1'='"[Time(''%I:%M %p'')]"';'2'='"[Time(''%H:%M'')]"';'3'='"[Time(''%I:%M %p'')]   [Time(''%a %d %b'')]"';'4'='"[Time(''%H:%M'')]   [Time(''%a %d %b'')]"'}
    if($clockFormats.ContainsKey($clockChoice)){$v.PreviewClockText=$clockFormats[$clockChoice]}
    foreach($key in $v.Keys){$ModuleText=Set-TaskbarRCValue $ModuleText $key ([string]$v[$key])}
    foreach($pair in @(@('nLabel','PreviewLabel'),@('nClock','PreviewClock'))){if($ModuleText -notmatch ('(?im)^\*'+$pair[0]+'\s+'+$pair[1]+'\s*$')){$ModuleText+="`r`n*"+$pair[0]+' '+$pair[1]+"`r`n"}}
    # Replace presentation only; the shared menu retains system/session actions.
    $ModuleText=[regex]::Replace($ModuleText,'(?im)^nPopup[^\r\n]*\r?\n?','')
    $popup=[ordered]@{nPopupWidth=(& $px 'PopupWidth');nPopupMaxWidth=(& $px 'PopupWidth');nPopupColor=(& $get 'PopupColor').Replace('0x','#');nPopupPaddingLeft=6;nPopupPaddingRight=6;nPopupPaddingTop=6;nPopupPaddingBottom=6;nPopupItemSpacing=2}
    $popup.nPopupBrandWidth=& $px 'PopupBrandWidth';$popup.nPopupBrandText=& $get 'PopupBrandText';$popup.nPopupBrandFont=& $get 'TaskbarButtonFont';$popup.nPopupBrandFontSize=& $px 'PopupBrandFontSize'
    $popup.nPopupBrandColor=(& $get 'PopupBrandColor').Replace('0x','#');$popup.nPopupBrandTextColor=(& $get 'PopupBrandTextColor').Replace('0x','#')
    foreach($prefix in @('nPopupItem','nPopupFolderItem','nPopupInfoItem')){
        # nShared child settings append the prefix; they do not inherit a
        # setting from the popup itself. Enable both selectable row types.
        if($prefix -ne 'nPopupInfoItem'){$popup[$prefix+'FluentIcons']='true'}
        $popup[$prefix+'Height']=& $px 'PopupItemHeight';$popup[$prefix+'Color']=$popup.nPopupColor;$popup[$prefix+'HoverColor']=(& $get 'PopupHoverColor').Replace('0x','#');$popup[$prefix+'Font']=& $get 'TaskbarButtonFont';$popup[$prefix+'FontSize']=$font;$popup[$prefix+'FontColor']=$foreground;$popup[$prefix+'TextOffsetLeft']=[int][Math]::Round(30*$Dpi/96)
        # Move the existing 16-pixel icon to the row center; do not rescale it.
        # Whole-pixel coordinates avoid introducing fractional sampling blur.
        $popup[$prefix+'IconSize']=16
        $popup[$prefix+'IconY']=[int][Math]::Floor(($popup[$prefix+'Height']-16)/2.0)
        # Fluent paths are rasterized directly at the display size. Program
        # bitmaps retain their existing size instead of being stretched.
        $popup[$prefix+'FluentIconSize']=[int][Math]::Round(20*$Dpi/96)
        $popup[$prefix+'IconX']=[int][Math]::Round(4*$Dpi/96)
    }
    $popup.nPopupFolderItemOpenColor=$popup.nPopupFolderItemHoverColor
    # nPopup draws its window title behind its children unless its text brush is hidden.
    $popup.nPopupFontColor=$popup.nPopupColor;$popup.nPopupFontSize=1;$popup.nPopupFontStrokeWidth=0
    $popup.nPopupConfineToMonitor='true';$popup.nPopupConfineToWorkArea='true'
    foreach($prefix in @('nPopupItem','nPopupFolderItem','nPopupInfoItem')){foreach($state in @('','Hover','Open')){$popup[$prefix+$state+'FontColor']=$foreground;$popup[$prefix+$state+'FontStrokeWidth']=0}}
    $popup.nPopupSeparatorItemHeight=[Math]::Max(1,[int][Math]::Round($Dpi/96.0))
    $popup.nPopupSeparatorItemColor=$hover;$popup.nPopupSeparatorItemHoverColor=$hover
    $popup.nPopupSeparatorItemFontColor='#00000000';$popup.nPopupSeparatorItemHoverFontColor='#00000000'
    $popup.nPopupSeparatorItemText='""'
    foreach($key in $popup.Keys){$ModuleText=Set-TaskbarRCValue $ModuleText $key ([string]$popup[$key])}
    $ModuleText=[regex]::Replace($ModuleText,'(?ms)^; V1MediaBegin\r?\n.*?^; V1MediaEnd\r?\n?','')
    if($media){
        $items=@('; V1MediaBegin','*Popup "Media" Folder')
        foreach($pair in @(@('Play / pause','TogglePause'),@('Previous track','Previous'),@('Next track','Next'),@('Stop','Stop'),@('Volume up','VolumeUp'),@('Volume down','VolumeDown'),@('Mute','Mute'))){$items+='*Popup "'+$pair[0]+'" !DesktopAudioMedia '+$pair[1]}
        $items+=@('*Popup ~Folder','; V1MediaEnd')
        $menuRootMatch=[regex]::Match($ModuleText,'(?im)^\*Popup[^\r\n]*!New\s+!OriginalPopup[^\r\n]*\r?\n')
        if(-not $menuRootMatch.Success){throw 'The shared Applications menu is missing.'}
        $ModuleText=$ModuleText.Insert($menuRootMatch.Index+$menuRootMatch.Length,($items -join "`r`n")+"`r`n")
    }
    $ModuleText=ConvertTo-SuiteApplicationsOrder $ModuleText
    $ModuleText=[regex]::Replace($ModuleText,'(?im)^(\*Popup "[^"\r\n]*?)(?:  >)?(" (?:Folder|!PopupPrograms))\s*$', '$1  >$2')
    return $ModuleText
}

