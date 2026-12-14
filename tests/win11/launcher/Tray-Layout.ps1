# Shared taskbar/tray layout for the Explorer-hosted suite. Windows PowerShell 5.1.
if(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Popup-Layout.ps1')){. (Join-Path $PSScriptRoot 'Popup-Layout.ps1')}
. (Join-Path $PSScriptRoot '5imple-Layout.ps1')
function Get-SuitePrimaryDpi {
    if (-not ('SuiteTrayDpi' -as [type])) {
        Add-Type @'
using System;using System.Runtime.InteropServices;
public static class SuiteTrayDpi {
 [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr CreateWindowEx(int ex,string cls,string title,int style,int x,int y,int w,int h,IntPtr parent,IntPtr menu,IntPtr instance,IntPtr data);
 [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr window);
 [DllImport("user32.dll")] static extern bool DestroyWindow(IntPtr window);
 public static uint Read(){var old=SetThreadDpiAwarenessContext(new IntPtr(-4));IntPtr w=IntPtr.Zero;try{w=CreateWindowEx(0,"STATIC","",0,0,0,1,1,IntPtr.Zero,IntPtr.Zero,IntPtr.Zero,IntPtr.Zero);uint dpi=GetDpiForWindow(w);if(dpi==0)throw new Exception("Cannot read primary display DPI");return dpi;}finally{if(w!=IntPtr.Zero)DestroyWindow(w);SetThreadDpiAwarenessContext(old);}}
}
'@
    }
    return [SuiteTrayDpi]::Read()
}
function Get-SuiteTrayLengthPixels([string]$Value,[double]$ParentPixels,[double]$Scale) {
    # Match Rewrite NLENGTH units without evaluating RC text as PowerShell code.
    $expression=$Value -replace '\s',''
    if($expression -notmatch '^[+-]?[0-9]+(?:\.[0-9]+)?(?:dip|px|%)?(?:[+-][0-9]+(?:\.[0-9]+)?(?:dip|px|%)?)*$'){throw "Unsupported tray alignment length: $Value"}
    $result=0.0
    foreach($term in [regex]::Matches($expression,'([+-]?[0-9]+(?:\.[0-9]+)?)(dip|px|%)?')) {
        $number=[double]::Parse($term.Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)
        switch($term.Groups[2].Value){'dip'{$result+=$number*$Scale};'%'{$result+=$number*$ParentPixels/100};default{$result+=$number}}
    }
    return $result
}
function Get-SuiteColorKeyImage([string]$Image,[string]$ColorKey,[string]$Root) {
    if(-not $ColorKey){return $Image}
    if($ColorKey -notmatch '^0x[0-9a-fA-F]{6}$'){throw 'Companion ImageColorKey must be a six-digit RGB value.'}
    # Legacy nCore reads PNG alpha, but does not interpret a magenta color key.
    # Adapt the bitmap for that renderer in a cache; never rewrite author artwork.
    $sha=[Security.Cryptography.SHA256]::Create()
    try{$hash=[BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($Image))).Replace('-','')}finally{$sha.Dispose()}
    $cache=Join-Path $Root 'skins/companion-cache'
    $target=Join-Path $cache ($hash+'-'+$ColorKey.Substring(2).ToUpperInvariant()+'.png')
    if(-not (Test-Path -LiteralPath $target)){
        Add-Type -AssemblyName System.Drawing
        New-Item -ItemType Directory -Force $cache | Out-Null
        $bitmap=[Drawing.Bitmap]::new($Image)
        try{
            $rgb=[Convert]::ToInt32($ColorKey.Substring(2),16)
            $bitmap.MakeTransparent([Drawing.Color]::FromArgb(255,($rgb -shr 16)-band 255,($rgb -shr 8)-band 255,$rgb-band 255))
            $bitmap.Save($target,[Drawing.Imaging.ImageFormat]::Png)
        }finally{$bitmap.Dispose()}
    }
    return $target
}
function Get-SuitePanelImage([string]$Image,[int]$Width,[int]$Height,[string]$HideImage='') {
    # Normalize source DPI metadata and scale once. Edged brushes use physical pixels.
    Add-Type -AssemblyName System.Drawing
    $suffix=if($HideImage){'-hide-'+(Get-FileHash -LiteralPath $HideImage -Algorithm SHA256).Hash}else{''}
    $sha=[Security.Cryptography.SHA256]::Create()
    try{$key=[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Image+('-panel-v2-{0}x{1}{2}' -f $Width,$Height,$suffix)))).Replace('-','')}finally{$sha.Dispose()}
    $target=Join-Path (Split-Path $Image) ('panel-'+$key+'.png')
    if(-not (Test-Path -LiteralPath $target)){
        $source=[Drawing.Bitmap]::new($Image);$scaled=[Drawing.Bitmap]::new($Width,$Height)
        try{
            if($HideImage){
                $button=[Drawing.Bitmap]::new($HideImage)
                try{
                    $button.MakeTransparent([Drawing.Color]::Magenta)
                    $g=[Drawing.Graphics]::FromImage($source)
                    try{$g.DrawImage($button,[Drawing.Rectangle]::new($source.Width-22,4,15,15),0,0,15,15,[Drawing.GraphicsUnit]::Pixel)}finally{$g.Dispose()}
                }finally{$button.Dispose()}
            }
            $scaled.SetResolution(96,96)
            $g=[Drawing.Graphics]::FromImage($scaled)
            try{
                $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
                $g.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half
                $g.DrawImage($source,[Drawing.Rectangle]::new(0,0,$Width,$Height),0,0,$source.Width,$source.Height,[Drawing.GraphicsUnit]::Pixel)
            }finally{$g.Dispose()}
            $scaled.Save($target,[Drawing.Imaging.ImageFormat]::Png)
        }finally{$source.Dispose();$scaled.Dispose()}
    }
    return $target
}
function ConvertTo-SuiteIconBounds([string]$ModuleText) {
    # Migrate only the old integrated-preview reservation. Keep custom geometry
    # and the existing origin, so saved icon positions do not jump.
    if((Get-TaskbarRCValue $ModuleText 'DesktopPreviewSurface' 'false') -eq 'true' -and
       (Get-TaskbarRCValue $ModuleText 'PreviewIconsParent' '') -eq 'nDesk' -and
       (Get-TaskbarRCValue $ModuleText 'PreviewIconsX' '') -eq '24' -and
       (Get-TaskbarRCValue $ModuleText 'PreviewIconsWidth' '') -eq '100%-352'){
        $ModuleText=Set-TaskbarRCValue $ModuleText 'PreviewIconsWidth' '100%-24'
        $ModuleText=$ModuleText.Replace('; The right column is reserved for controls; nIcon uses the remaining width.',
            "; Keep the left inset; the icon surface extends to the desktop's right edge.")
    }
    return $ModuleText
}
function ConvertTo-SuiteTrayLayout([string]$TaskbarText,[string]$ModuleText,[string]$Root,[uint32]$Dpi) {
    $ModuleText=ConvertTo-SuiteIconBounds $ModuleText
    $ModuleText=Reset-5impleLeftPanel $ModuleText
    if($Dpi -lt 96 -or $Dpi -gt 480){throw 'Unsupported desktop DPI.'}
    if($TaskbarText -match '(?im)^\s*(?:\*?Include|If|Else|EndIf)\b'){throw 'Shared tray layout requires a standalone taskbar skin.'}
    if((Get-TaskbarRCValue $TaskbarText 'TaskbarX' '0') -ne '0' -or (Get-TaskbarRCValue $TaskbarText 'TaskbarWidth' '100%') -ne '100%'){throw 'Shared tray layout requires a full-width taskbar at X=0.'}
    $height=Get-TaskbarDipValue $TaskbarText 'TaskbarHeight' '48dip'
    $y=Get-TaskbarRCValue $TaskbarText 'TaskbarY' '0'
    $bottom=$y -eq ('100%-'+(Format-TaskbarDip $height))
    if($y -ne '0' -and -not $bottom){throw 'Shared tray layout requires a top- or bottom-anchored taskbar.'}
    $icon=[Math]::Min((Get-TaskbarDipValue $TaskbarText 'TaskbarButtonIconSize' '20dip'),$height-8)
    if($icon -lt 8 -or $height -gt 160){throw 'Unsupported tray dimensions.'}
    if((Get-TaskbarRCValue $TaskbarText 'TaskbarCompanionSkin' '') -eq 'Enhanced'){
        return ConvertTo-EnhancedCompanions $TaskbarText $ModuleText $Root $Dpi $height $bottom
    }
    $clockEnabled=(Get-TaskbarRCValue $ModuleText 'DesktopPreviewClock' 'false') -eq 'true'
    $floating=(Get-TaskbarRCValue $TaskbarText 'TaskbarCompanionLayout' 'Docked') -eq 'Floating'
    $fiveSimple=(Get-TaskbarRCValue $TaskbarText 'TaskbarCompanionSkin' '') -eq '5imple'
    $panelControls=$floating -and (Get-TaskbarRCValue $TaskbarText 'TaskbarPopupSkin' '') -eq 'NoOS'
    $clockFont=Get-TaskbarDipValue $TaskbarText 'TaskbarButtonFontSize' '13dip'
    $trayWidth=Get-TaskbarDipValue $TaskbarText 'TaskbarTrayWidth' '96dip'
    $clockBaseWidth=Get-TaskbarDipValue $TaskbarText 'TaskbarClockWidth' '184dip'
    $clockWidth=if($clockEnabled){[Math]::Ceiling($clockBaseWidth*[Math]::Max(1,$clockFont/13))}else{0}
    $reserve=$trayWidth+$clockWidth
    $notificationWidth=0
    $volumeWidth=0
    $workspaceWidth=0
    if(-not $floating -and $clockEnabled -and (Get-TaskbarRCValue $TaskbarText 'ThemeFormatVersion' '') -eq '1' -and (Get-TaskbarRCValue $TaskbarText 'WorkspaceSelectorEnabled' 'true') -eq 'true'){
        . (Join-Path $PSScriptRoot 'Module-Support.ps1')
        if((Get-SuiteHostServices $Root) -contains 'native-workspace-selector-v1'){$workspaceWidth=32;$reserve+=$workspaceWidth}
    }
    if(-not $floating -and $clockEnabled -and (Get-TaskbarRCValue $TaskbarText 'ThemeFormatVersion' '') -eq '1' -and (Get-TaskbarRCValue $TaskbarText 'VolumeEnabled' 'true') -eq 'true'){
        . (Join-Path $PSScriptRoot 'Module-Support.ps1')
        if((Get-SuiteHostServices $Root) -contains 'native-volume-v1'){$volumeWidth=32;$reserve+=$volumeWidth}
    }
    if(-not $floating -and $clockEnabled -and (Get-TaskbarRCValue $TaskbarText 'ThemeFormatVersion' '') -eq '1' -and (Get-TaskbarRCValue $TaskbarText 'NotificationsEnabled' 'true') -eq 'true'){
        . (Join-Path $PSScriptRoot 'Module-Support.ps1')
        if((Get-SuiteHostServices $Root) -contains 'native-notifications-v1'){$notificationWidth=32;$reserve+=$notificationWidth}
    }
    if($floating){$reserve=0;$clockWidth=if($clockEnabled){$clockBaseWidth}else{0}}
    $padding=Get-TaskbarDipValue $TaskbarText 'TaskbarPaddingRight' '4dip'
    if($TaskbarText -match '(?m)^; SuiteTrayOriginalPaddingRight ([0-9.]+)dip\r?$'){$padding=[double]::Parse($Matches[1],[Globalization.CultureInfo]::InvariantCulture)}
    $TaskbarText=[regex]::Replace($TaskbarText,'(?m)^; SuiteTrayOriginalPaddingRight [^\r\n]*\r?\n?','')
    $TaskbarText=Set-TaskbarRCValue $TaskbarText 'TaskbarPaddingRight' (Format-TaskbarDip ($reserve+$padding))
    $TaskbarText+="`r`n; SuiteTrayOriginalPaddingRight $(Format-TaskbarDip $padding)`r`n"
    $scale=$Dpi/96.0
    $pixelHeight=[int][Math]::Round($height*$scale)
    $pixelWidth=[int][Math]::Round($trayWidth*$scale)
    $pixelClockWidth=[int][Math]::Round($clockWidth*$scale)
    $pixelNotificationWidth=[int][Math]::Round($notificationWidth*$scale)
    $pixelVolumeWidth=[int][Math]::Round($volumeWidth*$scale)
    $pixelWorkspaceWidth=[int][Math]::Round($workspaceWidth*$scale)
    $pixelIcon=[int][Math]::Round($icon*$scale)
    # The skin may deliberately offset its icon inside the button (NoOS does).
    # Align to that row, not to the center of the entire taskbar background.
    if((Get-TaskbarRCValue $TaskbarText 'TaskbarPrimaryDirection' 'Horizontal') -ne 'Horizontal'){throw 'Shared tray alignment requires horizontal task buttons.'}
    $buttonHeight=Get-SuiteTrayLengthPixels (Get-TaskbarRCValue $TaskbarText 'TaskbarButtonHeight' '36dip') $pixelHeight $scale
    $buttonTop=Get-SuiteTrayLengthPixels (Get-TaskbarRCValue $TaskbarText 'TaskbarPaddingTop' '0') $pixelHeight $scale
    if((Get-TaskbarRCValue $TaskbarText 'TaskbarStart' 'TopLeft') -in @('BottomLeft','BottomRight')) {
        $buttonTop=$pixelHeight-$buttonHeight-(Get-SuiteTrayLengthPixels (Get-TaskbarRCValue $TaskbarText 'TaskbarPaddingBottom' '0') $pixelHeight $scale)
    }
    $iconTop=$buttonTop+(Get-SuiteTrayLengthPixels (Get-TaskbarRCValue $TaskbarText 'TaskbarButtonIconY' '0') $buttonHeight $scale)
    $pixelIconTop=[int][Math]::Round($iconTop)
    if($pixelIconTop -lt 0 -or $pixelIconTop+$pixelIcon -gt $pixelHeight){throw 'Taskbar icon position falls outside the shared tray.'}
    $color=Get-TaskbarRCValue $TaskbarText 'TaskbarColor' '0xFF182231'
    if($color -notmatch '^0x[0-9A-Fa-f]{8}$'){throw 'Shared tray layout requires an ARGB taskbar color.'}
    $image=(Get-TaskbarRCValue $TaskbarText 'TaskbarImage' '""').Trim('"')
    if($image){
        $image=$image.Replace('$LiteStepDir$',($Root.TrimEnd('\','/')+'\'))
        if($image.Contains('$') -or -not (Test-Path -LiteralPath $image -PathType Leaf)){throw 'Cannot resolve the taskbar background image.'}
        foreach($edge in @('Left','Right','Top','Bottom')){if(-not $fiveSimple -and (Get-TaskbarRCValue $TaskbarText ('TaskbarImage'+$edge+'Edge') '0') -ne '0'){throw 'Shared tray layout does not yet support edged taskbar backgrounds.'}}
    }
    $values=[ordered]@{
        DesktopPreviewTrayCompatibility='true';DesktopPreviewTrayFollowTaskbar='true';DesktopPreviewClockFollowTaskbar=([string]$clockEnabled).ToLowerInvariant();DesktopNotificationButtonWidth=$pixelNotificationWidth;DesktopVolumeButtonWidth=$pixelVolumeWidth;DesktopWorkspaceButtonWidth=$pixelWorkspaceWidth;SampleTrayX=('100%-'+($pixelWidth+$pixelClockWidth+$pixelNotificationWidth+$pixelVolumeWidth+$pixelWorkspaceWidth));SampleTrayY=$(if($bottom){'100%-'+$pixelHeight}else{'0'});
        SampleTrayWidth=$pixelWidth;SampleTrayHeight=$pixelHeight;SampleTrayAlwaysOnTop=(Get-TaskbarRCValue $TaskbarText 'TaskbarTrayAlwaysOnTop' 'true');SampleTrayColor=('#'+$color.Substring(2));
        SampleTrayIconSize=$pixelIcon;SampleTrayPaddingLeft=[int][Math]::Round(8*$scale);SampleTrayPaddingRight=[int][Math]::Round(8*$scale);
        SampleTrayPaddingTop=$pixelIconTop;SampleTrayPaddingBottom=($pixelHeight-$pixelIcon-$pixelIconTop);
        SampleTrayOverflowAction='SizeRight';SampleTrayText='""';SampleTrayBrushType=$(if($image){'Image'}else{'SolidColor'});
        SampleTrayImage=('"'+$image+'"');SampleTrayImageScalingMode='Stretch';SampleTrayImageTitle='""'
    }
    if($clockEnabled){
        $textColor=Get-TaskbarRCValue $TaskbarText 'TaskbarButtonTextColor' '0xFFFFFFFF'
        if($textColor -notmatch '^0x[0-9A-Fa-f]{8}$'){throw 'Shared clock layout requires an ARGB text color.'}
        $weight=Get-TaskbarRCValue $TaskbarText 'TaskbarButtonFontWeight' '400'
        $clockValues=[ordered]@{
            PreviewClockX=('100%-'+$pixelClockWidth);PreviewClockY=$values.SampleTrayY;
            PreviewClockWidth=$pixelClockWidth;PreviewClockHeight=$pixelHeight;PreviewClockAlwaysOnTop='true';
            PreviewClockColor=$values.SampleTrayColor;PreviewClockBrushType=$values.SampleTrayBrushType;
            PreviewClockImage=$values.SampleTrayImage;PreviewClockImageScalingMode='Stretch';PreviewClockOutlineWidth=0;
            PreviewClockFont=(Get-TaskbarRCValue $TaskbarText 'TaskbarButtonFont' '"Segoe UI"');
            PreviewClockFontSize=($clockFont*$scale).ToString('0.###',[Globalization.CultureInfo]::InvariantCulture);
            PreviewClockFontColor=('#'+$textColor.Substring(2));PreviewClockFontWeight=$(if($weight -in @('700','bold')){'Bold'}else{'Regular'});
            PreviewClockFontStyle=(Get-TaskbarRCValue $TaskbarText 'TaskbarButtonFontStyle' 'normal');PreviewClockFontStrokeWidth=0;
            PreviewClockTextAlign='Center';PreviewClockTextVerticalAlign='Middle';
            PreviewClockTextOffsetLeft=[int][Math]::Round(8*$scale);PreviewClockTextOffsetRight=[int][Math]::Round(8*$scale);
            PreviewClockTextOffsetTop=[Math]::Max(0,2*$pixelIconTop+$pixelIcon-$pixelHeight);
            PreviewClockTextOffsetBottom=[Math]::Max(0,$pixelHeight-2*$pixelIconTop-$pixelIcon)
        }
        foreach($key in $clockValues.Keys){$values[$key]=$clockValues[$key]}
    }
    # Optional companion artwork uses ordinary step.rc prefixes. Resolve the same
    # skin paths as the task buttons and keep the original PNG bytes untouched.
    $values.DesktopPreviewFloatingPanels=([string]$floating).ToLowerInvariant()
    $values.DesktopPreviewFloatingPanelControls=([string]$panelControls).ToLowerInvariant()
    $values.DesktopPreviewClockInTrayHeader='false'
    $values.SampleTrayPrimaryDirection='Horizontal';$values.SampleTrayStart='TopLeft'
    if($floating){
        $pixelHeight=[int][Math]::Round(47*$scale)
        $pixelClockWidth=[int][Math]::Round($clockWidth*$scale)
        $values.DesktopPreviewTrayFollowTaskbar='false';$values.DesktopPreviewClockFollowTaskbar='false'
        $values.SampleTrayX=[int][Math]::Round(6*$scale)
        # Start below a top taskbar; otherwise near the top edge, like the original theme.
        $values.SampleTrayY=[int][Math]::Round($(if($bottom){6}else{$height+12})*$scale)
        $values.SampleTrayHeight=$pixelHeight;$values.SampleTrayOverflowAction='SizeDown'
        $values.PreviewClockX=('50%-'+[int][Math]::Round($pixelClockWidth/2))
        $values.PreviewClockY=$values.SampleTrayY;$values.PreviewClockHeight=$pixelHeight
        $values.PreviewClockWidth=$pixelClockWidth
    }
    foreach($part in @('Tray','Clock')){
        if($part -eq 'Clock' -and -not $clockEnabled){continue}
        $art=(Get-TaskbarRCValue $TaskbarText ('Taskbar'+$part+'Image') '""').Trim('"')
        if(-not $art){continue}
        $art=$art.Replace('$LiteStepDir$',($Root.TrimEnd('\','/')+'\'))
        if($art.Contains('$') -or -not (Test-Path -LiteralPath $art -PathType Leaf)){throw "Cannot resolve $part skin image."}
        $art=Get-SuiteColorKeyImage $art (Get-TaskbarRCValue $TaskbarText ('Taskbar'+$part+'ImageColorKey') '') $Root
        $prefix=if($part -eq 'Tray'){'SampleTray'}else{'PreviewClock'}
        $values[$prefix+'BrushType']='Image';$values[$prefix+'Image']='"'+$art+'"';$values[$prefix+'ImageScalingMode']='Stretch'
        if($floating){
            $hideImage=if($panelControls){Join-Path $Root 'skins/NoOS/button3a.png'}else{''}
            $width=if($part -eq 'Tray'){$pixelWidth}else{$pixelClockWidth}
            $art=Get-SuitePanelImage $art $width $pixelHeight $hideImage
            $values[$prefix+'Image']='"'+$art+'"'
        }
        if($floating -and $part -eq 'Tray'){
            $values.SampleTrayImage='"'+$art+'"';$values.SampleTrayImageScalingMode='Edges'
            $values.SampleTrayImageEdgesLeft=[int][Math]::Round(5*$scale)
            $values.SampleTrayImageEdgesRight=[int][Math]::Round(5*$scale)
            $values.SampleTrayImageEdgesTop=[int][Math]::Round(26*$scale)
            $values.SampleTrayImageEdgesBottom=[int][Math]::Round(5*$scale)
            $values.SampleTrayRowSpacing=[int][Math]::Round(3*$scale)
            $values.SampleTrayColumnSpacing=[int][Math]::Round(3*$scale)
            $title=Get-TaskbarRCValue $TaskbarText 'TaskbarTrayTitle' '""'
            if($title.Trim('"')){
                $values.SampleTrayImageTitle=$title
                $values.SampleTrayImageTitleFont=Get-TaskbarRCValue $TaskbarText 'TaskbarTrayTitleFont' '"Tahoma"'
                $values.SampleTrayImageTitleFontSize=(Get-TaskbarDipValue $TaskbarText 'TaskbarTrayTitleFontSize' '10dip')*$scale
                foreach($metric in @('Left','Top','Right','Bottom','BackgroundX')){
                    $value=Get-TaskbarDipValue $TaskbarText ('TaskbarTrayTitle'+$metric) '0dip'
                    $values['SampleTrayImageTitle'+$metric]=[int][Math]::Round($value*$scale)
                }
            }
        }
        $contentTop=[int][Math]::Round((Get-SuiteTrayLengthPixels (Get-TaskbarRCValue $TaskbarText ('Taskbar'+$part+'ContentTop') '0') $pixelHeight $scale))
        $contentBottom=[int][Math]::Round((Get-SuiteTrayLengthPixels (Get-TaskbarRCValue $TaskbarText ('Taskbar'+$part+'ContentBottom') '0') $pixelHeight $scale))
        $contentHeight=$pixelHeight-$contentTop-$contentBottom
        if($contentTop -lt 0 -or $contentBottom -lt 0 -or $contentHeight -lt 8){throw "Invalid $part skin content area."}
        if($part -eq 'Tray'){
            $pixelIcon=[Math]::Min($pixelIcon,$contentHeight)
            $values.SampleTrayIconSize=$pixelIcon
            $values.SampleTrayPaddingTop=$contentTop+[int][Math]::Floor(($contentHeight-$pixelIcon)/2)
            $values.SampleTrayPaddingBottom=$pixelHeight-$values.SampleTrayPaddingTop-$pixelIcon
        }else{
            $values.PreviewClockTextOffsetTop=$contentTop;$values.PreviewClockTextOffsetBottom=$contentBottom
            $values.PreviewClockFontSize=[Math]::Min($clockFont*$scale,$contentHeight).ToString('0.###',[Globalization.CultureInfo]::InvariantCulture)
        }
    }
    foreach($key in $values.Keys){$ModuleText=Set-TaskbarRCValue $ModuleText $key ([string]$values[$key])}
    if($fiveSimple){return ConvertTo-5impleCompanions $TaskbarText $ModuleText $Root $Dpi $padding $height $bottom $clockEnabled}
    return [pscustomobject]@{Taskbar=$TaskbarText;Modules=$ModuleText;Dpi=$Dpi;TrayWidth=$pixelWidth;ClockWidth=$pixelClockWidth;ReservedDip=$reserve;TrayHeight=$pixelHeight;IconSize=$pixelIcon;Bottom=$bottom}
}
function Sync-SuiteTrayLayout([string]$Directory,[string]$Config,[switch]$PlanOnly) {
    $modulePath=Join-Path $Directory 'desktop-menu-preview/step.rc'
    if(-not (Test-Path -LiteralPath (Join-Path $Directory 'desktop-menu-preview/nTray-compat.dll'))){return $Config}
    $taskSource=[IO.File]::ReadAllText($Config)
    $preferences=@{}
    if(Test-Path (Join-Path $PSScriptRoot 'Module-Preferences.ps1')){
        . (Join-Path $PSScriptRoot 'Module-Preferences.ps1')
        $preferences=Read-SuiteModulePreferences $Directory
        $taskSource=ConvertTo-SuiteModuleTaskbar $taskSource $preferences
    }
    . (Join-Path $PSScriptRoot 'Decoration-Preferences.ps1')
    $taskSource=ConvertTo-SuiteDecorationTaskbar $taskSource $Directory
    $layout=ConvertTo-SuiteTrayLayout $taskSource ([IO.File]::ReadAllText($modulePath)) $Directory (Get-SuitePrimaryDpi)
    if(Get-Command ConvertTo-SuitePopupLayout -ErrorAction SilentlyContinue){$layout.Modules=ConvertTo-SuitePopupLayout $taskSource $layout.Modules $Directory $layout.Dpi}
    . (Join-Path $PSScriptRoot 'Theme-Library.ps1')
    . (Join-Path $PSScriptRoot 'Theme-Adapters.ps1')
    $layout.Modules=[regex]::Replace($layout.Modules,'(?ms)^; V1MediaBegin\r?\n.*?^; V1MediaEnd\r?\n?','')
    $layout.Modules=Set-TaskbarRCValue $layout.Modules 'DesktopPreviewLabelFollowTaskbar' 'false'
    if((Get-TaskbarRCValue $taskSource 'ThemeFormatVersion' '') -eq '1'){
        . (Join-Path $PSScriptRoot 'Theme-V1.ps1')
        $layout.Modules=[regex]::Replace($layout.Modules,'(?ms)^; BEGIN GENERATED SURFACES\r?\n.*?^; END GENERATED SURFACES\r?\n?','')
        $layout.Modules=ConvertTo-ThemeV1Modules $taskSource $layout.Modules $Directory $layout.Dpi
    }else{$layout.Modules=ConvertTo-SuiteThemeSurfaces $taskSource $layout.Modules $Directory $layout.Dpi}
    if(Get-Command ConvertTo-SuiteModuleCompanions -ErrorAction SilentlyContinue){$layout.Modules=ConvertTo-SuiteModuleCompanions $layout.Modules $preferences}
    $output=Join-Path $Directory 'suite-taskbar-preview.rc'
    if($PlanOnly){return [pscustomobject]@{Modules=$layout.Modules;Taskbar=$layout.Taskbar;ModulePath=$modulePath;TaskbarPath=$output}}
    if(-not (Test-Path -LiteralPath ($modulePath+'.before-tray-layout'))){Copy-Item -LiteralPath $modulePath -Destination ($modulePath+'.before-tray-layout')}
    [IO.File]::WriteAllText($modulePath,$layout.Modules)
    [IO.File]::WriteAllText($output,$layout.Taskbar)
    return $output
}
