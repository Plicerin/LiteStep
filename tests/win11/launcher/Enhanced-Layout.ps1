# LiteStep Enhanced uses independent, titleless panels. Do not attach the NoOS
# title-strip drag handler: it would swallow clicks on this theme's tray icons.
function Get-EnhancedRaster([string]$Root,[string]$Name,[int]$Width,[int]$Height) {
    Add-Type -AssemblyName System.Drawing
    $sourcePath=Join-Path $Root ('skins/Enhanced/'+$Name)
    $hash=(Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash.Substring(0,16)
    $cache=Join-Path $Root 'skins/companion-cache'
    $target=Join-Path $cache ('eh-'+$hash+'-'+$Width+'x'+$Height+'.png')
    if(-not(Test-Path -LiteralPath $target)){
        New-Item -ItemType Directory -Force $cache | Out-Null
        $source=[Drawing.Bitmap]::new($sourcePath);$bitmap=[Drawing.Bitmap]::new($Width,$Height)
        try{
            $source.MakeTransparent([Drawing.Color]::Magenta);$bitmap.SetResolution(96,96)
            $g=[Drawing.Graphics]::FromImage($bitmap)
            try{
                $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
                $g.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half
                $g.DrawImage($source,[Drawing.Rectangle]::new(0,0,$Width,$Height),0,0,$source.Width,$source.Height,[Drawing.GraphicsUnit]::Pixel)
            }finally{$g.Dispose()}
            $bitmap.Save($target,[Drawing.Imaging.ImageFormat]::Png)
        }finally{$source.Dispose();$bitmap.Dispose()}
    }
    return $target
}
function Get-EnhancedPopupImages([string]$Root,[uint32]$Dpi) {
    $art=@{}
    foreach($kind in @('Frame','Normal','Selected','Separator','Folder','FolderSelected')){
        $height=if($kind -eq 'Frame'){54}else{18}
        $art[$kind]=Get-EnhancedRaster $Root ('Popup'+$kind+'.png') ([int][Math]::Round(178*$Dpi/96)) ([int][Math]::Round($height*$Dpi/96))
    }
    return $art
}
function ConvertTo-EnhancedCompanions([string]$TaskbarText,[string]$ModuleText,[string]$Root,[uint32]$Dpi,[double]$Height,[bool]$Bottom) {
    $s=$Dpi/96.0;$width=[int][Math]::Round(204*$s);$artHeight=[int][Math]::Round(25*$s)
    $inset=[int][Math]::Ceiling(2*$s);$trayHeight=$artHeight+2*$inset
    $clockEnabled=(Get-TaskbarRCValue $ModuleText 'DesktopPreviewClock' 'false') -eq 'true'
    $screen=Get-5impleScreenSize
    # Keep the authored border at its original scale; nine-slice only the plain interior.
    $art=Get-EnhancedRaster $Root 'systray.bmp' $width $artHeight
    # Resolve physical coordinates before nTray's overflow calculation (which
    # does not resolve percentage anchors against the screen).
    $values=[ordered]@{
        DesktopPreviewTrayCompatibility='true';DesktopPreviewTrayFollowTaskbar='false';DesktopPreviewClockFollowTaskbar='false';
        DesktopPreviewFloatingPanels='false';DesktopPreviewFloatingPanelControls='false';DesktopPreviewClockInTrayHeader='false';
        DesktopPreviewApplicationsButton='false';
        SampleTrayX=($screen[0]-$width);SampleTrayY=$(if($Bottom){$screen[1]-[int][Math]::Round($Height*$s)-$trayHeight}else{[int][Math]::Round($Height*$s)});
        SampleTrayWidth=$width;SampleTrayHeight=$trayHeight;SampleTrayAlwaysOnTop=(Get-TaskbarRCValue $TaskbarText 'TaskbarTrayAlwaysOnTop' 'true');SampleTrayColor='#00000000';
        SampleTrayBrushType='Image';SampleTrayImage=('"'+$art+'"');SampleTrayImageScalingMode='Edges';SampleTrayImageTitle='""';SampleTrayText='""';
        SampleTrayImageEdgesLeft=[int][Math]::Round(48*$s);SampleTrayImageEdgesRight=[int][Math]::Round(7*$s);
        SampleTrayImageEdgesTop=[int][Math]::Round(4*$s);SampleTrayImageEdgesBottom=[int][Math]::Round(5*$s);
        SampleTrayPaddingLeft=([int][Math]::Round(48*$s)+$inset);SampleTrayPaddingRight=([int][Math]::Round(7*$s)+$inset);
        SampleTrayPaddingTop=([int][Math]::Round(4*$s)+$inset);SampleTrayPaddingBottom=($trayHeight-[int][Math]::Round(4*$s)-$inset-[int][Math]::Round(16*$s));
        SampleTrayIconSize=[int][Math]::Round(16*$s);SampleTrayColumnSpacing=[int][Math]::Round(6*$s);SampleTrayRowSpacing=0;
        SampleTrayPrimaryDirection='Horizontal';SampleTrayStart='TopRight';SampleTrayMaxRows=1;SampleTrayOverflowAction=$(if($Bottom){'SizeUp'}else{'SizeDown'})
    }
    if($clockEnabled){
        # Keep the user's 12/24-hour/date text. This wider original blank clock
        # background accommodates that text without baking letters into the skin.
        $clockWidth=[int][Math]::Round(220*$s);$clockHeight=[int][Math]::Round(32*$s)
        $clockArt=Get-EnhancedRaster $Root 'timeback2.bmp' $clockWidth $clockHeight
        $values.PreviewClockX=[int][Math]::Round(15*$s)
        $values.PreviewClockY=$(if($Bottom){[int][Math]::Round(3*$s)}else{[int][Math]::Round(($Height+3)*$s)})
        $values.PreviewClockWidth=$clockWidth;$values.PreviewClockHeight=$clockHeight;$values.PreviewClockAlwaysOnTop='true'
        $values.PreviewClockBrushType='Image';$values.PreviewClockImage='"'+$clockArt+'"';$values.PreviewClockImageScalingMode='Stretch';$values.PreviewClockColor='#00000000'
        $values.PreviewClockFont='"Tahoma"';$values.PreviewClockFontSize=11*$s;$values.PreviewClockFontWeight='Regular';$values.PreviewClockFontStyle='normal';$values.PreviewClockFontColor='#FFFFFFFF'
        $values.PreviewClockFontStrokeWidth=0;$values.PreviewClockOutlineWidth=0
        $values.PreviewClockTextAlign='Center';$values.PreviewClockTextVerticalAlign='Middle'
        $values.PreviewClockTextOffsetLeft=[int][Math]::Round(5*$s);$values.PreviewClockTextOffsetRight=[int][Math]::Round(5*$s)
        $values.PreviewClockTextOffsetTop=0;$values.PreviewClockTextOffsetBottom=0
    }
    foreach($key in $values.Keys){$ModuleText=Set-TaskbarRCValue $ModuleText $key ([string]$values[$key])}
    return [pscustomobject]@{Taskbar=$TaskbarText;Modules=$ModuleText;Dpi=$Dpi;TrayWidth=$width;ClockWidth=$(if($clockEnabled){$clockWidth}else{0});ReservedDip=0;TrayHeight=$trayHeight;IconSize=$values.SampleTrayIconSize;Bottom=$Bottom}
}
