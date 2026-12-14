# Original 5imple artwork is adapted for the archived nModules renderer.
function Resize-5implePanelFrame($Source,[Drawing.Rectangle]$Crop,[int]$Width,[int]$Height,[uint32]$Dpi) {
    if(-not ('FiveSimpleFramePainter' -as [type])){
        $references=@([Drawing.Bitmap].Assembly.Location,[Drawing.Rectangle].Assembly.Location) | Select-Object -Unique
        Add-Type -ReferencedAssemblies $references @'
using System;using System.Drawing;
public static class FiveSimpleFramePainter {
    static int Map(int p,int[] source,int[] target){
        for(int i=1;i<target.Length;++i)if(p<target[i])
            return source[i-1]+Math.Min(source[i]-source[i-1]-1,
                (int)(((p-target[i-1])+0.5)*(source[i]-source[i-1])/(target[i]-target[i-1])));
        throw new ArgumentOutOfRangeException("p");
    }
    public static Bitmap Resize(Bitmap source,Rectangle crop,int width,int height,uint dpi){
        int integerScale=Math.Max(1,(int)(dpi/96));
        int[] sx={0,12,crop.Width-12,crop.Width};
        int[] dx={0,12*integerScale,width-12*integerScale,width};
        // Keep the clock/header boundary aligned with its original layout while
        // enlarging corner pixels only by an integer factor, never fractionally.
        int[] sy={0,12,28,crop.Height-10,crop.Height};
        int[] dy={0,12*integerScale,(int)Math.Round(28*dpi/96.0),height-10*integerScale,height};
        var result=new Bitmap(width,height);result.SetResolution(96,96);
        for(int y=0;y<height;++y)for(int x=0;x<width;++x)
            result.SetPixel(x,y,source.GetPixel(crop.X+Map(x,sx,dx),crop.Y+Map(y,sy,dy)));
        return result;
    }
}
'@
    }
    return [FiveSimpleFramePainter]::Resize($Source,$Crop,$Width,$Height,$Dpi)
}
function Get-5impleAudioControls {
    # Name, panel-relative x/y, width/height, author's normal/hover/pressed art.
    return @(
        @('VolumeUp',208,42,11,11,'vol_more','vol_more3','vol_more3'),
        @('VolumeDown',183,44,11,7,'vol_less','vol_less3','vol_less3'),
        @('Mute',194,40,15,15,'vol_mute','vol_mute','vol_mute3'),
        @('Previous',85,11,16,15,'amp_previous','amp_previous3','amp_previous2'),
        @('Stop',103,11,16,15,'amp_stop','amp_stop3','amp_stop2'),
        @('Pause',121,11,16,15,'amp_pause','amp_pause3','amp_pause2'),
        @('Play',139,11,16,15,'amp_play','amp_play3','amp_play2'),
        @('Next',157,11,16,15,'amp_next','amp_next3','amp_next2')
    )
}
function Reset-5impleLeftPanel([string]$ModuleText) {
    $ModuleText=[regex]::Replace($ModuleText,'(?ms)^; Suite5impleLeftBegin\r?\n.*?^; Suite5impleLeftEnd\r?\n?','')
    if($ModuleText -match '(?m)^; Suite5impleOriginalLabel ([A-Za-z0-9+/=]+)\r?$'){
        $original=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Matches[1]))
        $ModuleText=[regex]::Replace($ModuleText,'(?m)^; Suite5impleOriginalLabel [^\r\n]*\r?\n?','')
        $ModuleText=$ModuleText.TrimEnd()+"`r`n"+$original
    }
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreview5impleSystemMonitor' 'false'
    $ModuleText=Set-TaskbarRCValue $ModuleText 'SampleTrayMaxRows' '0'
    return Set-TaskbarRCValue $ModuleText 'DesktopPreview5impleLeftPanel' 'false'
}
function Add-5impleLeftPanel([string]$ModuleText,[string]$Root,[uint32]$Dpi,[int]$Y) {
    # Keep the generic label's settings intact for a later skin switch.
    $pattern='(?im)^\*nLabel\s+PreviewLabel\s*\r?\n'
    $original=([regex]::Matches($ModuleText,$pattern) | ForEach-Object {$_.Value}) -join ''
    $ModuleText=[regex]::Replace($ModuleText,$pattern,'')
    if($original){$ModuleText+="`r`n; Suite5impleOriginalLabel $([Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($original)))`r`n"}
    $s=$Dpi/96.0;$art=@{}
    Add-Type -AssemblyName System.Drawing
    $controls=Get-5impleAudioControls
    $names=@('mainbarleft.png','lsf_button.png','lsf_button2.png','lsf_button3.png')
    foreach($control in $controls){foreach($index in @(5,6,7)){$names+=($control[$index]+'.png')}}
    foreach($name in @($names | Select-Object -Unique)){
        $sourcePath=Join-Path $Root ('skins/5imple/'+$name)
        $hash=(Get-FileHash -LiteralPath $sourcePath).Hash
        $cache=Join-Path $Root ('skins/companion-cache/5imple-left-v6-'+$Dpi+'-'+$hash)
        New-Item -ItemType Directory -Force $cache | Out-Null
        $path=Join-Path $cache $name;$art[$name]=$path
        if(Test-Path -LiteralPath $path){continue}
        $source=[Drawing.Bitmap]::new($sourcePath)
        # The last 26 pixels belong to the adjoining center frame. Leave that
        # frame to nTask; the original task buttons begin at x=240.
        $w=if($name -eq 'mainbarleft.png'){234}else{$source.Width}
        if($name -eq 'mainbarleft.png'){
            $bitmap=Resize-5implePanelFrame $source ([Drawing.Rectangle]::new(0,0,$w,$source.Height)) ([int][Math]::Round($w*$s)) ([int][Math]::Round($source.Height*$s)) $Dpi
            try{$bitmap.Save($path,[Drawing.Imaging.ImageFormat]::Png)}finally{$bitmap.Dispose();$source.Dispose()}
            continue
        }
        $source.MakeTransparent([Drawing.Color]::Magenta)
        $targetW=$w;$targetH=$source.Height
        # Original volume +/- bitmaps are larger than their authored xLabel
        # rectangles. Preserve those hitboxes, including all states.
        foreach($control in $controls){if(@(($control[5]+'.png'),($control[6]+'.png'),($control[7]+'.png')) -contains $name){$targetW=$control[3];$targetH=$control[4];break}}
        $bitmap=[Drawing.Bitmap]::new([int][Math]::Round($targetW*$s),[int][Math]::Round($targetH*$s))
        try{
            $bitmap.SetResolution(96,96);$g=[Drawing.Graphics]::FromImage($bitmap)
            try{
                $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
                $g.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half
                $destination=[Drawing.Rectangle]::new(0,0,$bitmap.Width,$bitmap.Height)
                if($name -match '^(amp_(previous|stop|pause|play|next)[23]?|vol_(more3?|less3?|mute3?))\.png$'){
                    # Tiny pixel-art controls must not gain uneven duplicated
                    # columns/rows at fractional DPI. Keep integral enlargement
                    # centered in the unchanged, DPI-scaled button rectangle.
                    $integerScale=[Math]::Floor([Math]::Min($bitmap.Width/[double]$w,$bitmap.Height/[double]$source.Height))
                    # At 100% the author's +/- images exceed their hitboxes;
                    # retain the original reduction there rather than clip art.
                    if($integerScale -ge 1){
                        $drawW=[int]($w*$integerScale);$drawH=[int]($source.Height*$integerScale)
                        $destination=[Drawing.Rectangle]::new([int][Math]::Floor(($bitmap.Width-$drawW)/2),[int][Math]::Floor(($bitmap.Height-$drawH)/2),$drawW,$drawH)
                    }
                }
                $g.DrawImage($source,$destination,0,0,$w,$source.Height,[Drawing.GraphicsUnit]::Pixel)
            }finally{$g.Dispose()}
            $bitmap.Save($path,[Drawing.Imaging.ImageFormat]::Png)
        }finally{$bitmap.Dispose();$source.Dispose()}
    }
    $values=[ordered]@{
        FiveSimplePanelX=0;FiveSimplePanelY=$Y;FiveSimplePanelWidth=[int][Math]::Round(234*$s);FiveSimplePanelHeight=[int][Math]::Round(84*$s);
        FiveSimplePanelAlwaysOnTop='true';FiveSimplePanelBrushType='Image';FiveSimplePanelImage=('"'+$art['mainbarleft.png']+'"');FiveSimplePanelImageScalingMode='Stretch';FiveSimplePanelText='""';
        FiveSimpleMenuX=[int][Math]::Round(25*$s);FiveSimpleMenuY=[int][Math]::Round(6*$s);FiveSimpleMenuWidth=[int][Math]::Round(34*$s);FiveSimpleMenuHeight=[int][Math]::Round(22*$s);
        FiveSimpleMenuBrushType='Image';FiveSimpleMenuImage=('"'+$art['lsf_button.png']+'"');FiveSimpleMenuImageScalingMode='Stretch';FiveSimpleMenuText='""';
        FiveSimpleMenuHoverImage=('"'+$art['lsf_button2.png']+'"');FiveSimpleMenuPressedImage=('"'+$art['lsf_button3.png']+'"')
    }
    $lines=@('; Suite5impleLeftBegin','*nLabel FiveSimplePanel','*FiveSimplePanelOverlayLabel FiveSimpleMenu')
    foreach($control in $controls){
        $prefix='FiveSimple'+$control[0];$lines+='*FiveSimplePanelOverlayLabel '+$prefix
        $values[$prefix+'X']=[int][Math]::Round($control[1]*$s);$values[$prefix+'Y']=[int][Math]::Round($control[2]*$s)
        $values[$prefix+'Width']=[int][Math]::Round($control[3]*$s);$values[$prefix+'Height']=[int][Math]::Round($control[4]*$s)
        $values[$prefix+'BrushType']='Image';$values[$prefix+'ImageScalingMode']='Stretch';$values[$prefix+'Text']='""'
        $i=5;foreach($state in @('','Hover','Pressed')){$values[$prefix+$state+'Image']='"'+$art[$control[$i]+'.png']+'"';$i++}
        $lines+='*'+$prefix+'On LeftClickUp None !DesktopAudioMedia '+$control[0]
    }
    $lines+='*FiveSimplePanelOverlayLabel FiveSimpleVolumeText'
    $values.FiveSimpleVolumeTextX=[int][Math]::Round(185*$s);$values.FiveSimpleVolumeTextY=[int][Math]::Round(55*$s)
    $values.FiveSimpleVolumeTextWidth=[int][Math]::Round(35*$s);$values.FiveSimpleVolumeTextHeight=[int][Math]::Round(16*$s)
    $values.FiveSimpleVolumeTextColor='#00000000';$values.FiveSimpleVolumeTextText='"--"'
    $values.FiveSimpleVolumeTextFont='"Tahoma"';$values.FiveSimpleVolumeTextFontSize=9*$s
    $values.FiveSimpleVolumeTextFontColor='#FF314465';$values.FiveSimpleVolumeTextTextAlign='Center';$values.FiveSimpleVolumeTextTextVerticalAlign='Middle'
    foreach($key in $values.Keys){$lines+=$key+' '+$values[$key]}
    $lines+='*FiveSimpleMenuOn LeftClickUp None !LabelPreviewMenu'
    $lines+='; Suite5impleLeftEnd'
    $ModuleText=$ModuleText.TrimEnd()+"`r`n"+($lines -join "`r`n")+"`r`n"
    return Set-TaskbarRCValue $ModuleText 'DesktopPreview5impleLeftPanel' 'true'
}
function Get-5impleScreenSize {
    if(-not ('FiveSimpleScreen' -as [type])){
        Add-Type @'
using System;using System.Runtime.InteropServices;
public static class FiveSimpleScreen {
 [DllImport("user32.dll")]static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
 [DllImport("user32.dll")]static extern int GetSystemMetrics(int n);
 public static int[] Read(){var old=SetThreadDpiAwarenessContext(new IntPtr(-4));try{return new[]{GetSystemMetrics(0),GetSystemMetrics(1)};}finally{SetThreadDpiAwarenessContext(old);}}
}
'@
    }
    return [FiveSimpleScreen]::Read()
}
function Get-5implePanelImages([string]$Root,[uint32]$Dpi,[bool]$ClockEnabled) {
    Add-Type -AssemblyName System.Drawing
    $sourcePath=Join-Path $Root 'skins/5imple/mainbarright.png'
    $hash=(Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash
    $cache=Join-Path $Root ('skins/companion-cache/5imple-v3-'+$hash+'-'+$Dpi+'-'+$ClockEnabled)
    New-Item -ItemType Directory -Force $cache | Out-Null
    $result=@{}
    $source=[Drawing.Bitmap]::new($sourcePath)
    $frame=Resize-5implePanelFrame $source ([Drawing.Rectangle]::new(352,0,180,84)) ([int][Math]::Round(180*$Dpi/96)) ([int][Math]::Round(84*$Dpi/96)) $Dpi
    try{
        foreach($kind in @('Tray','Clock')){
            $height=if($kind -eq 'Tray'){84}else{28}
            $path=Join-Path $cache ($kind+'.png');$result[$kind]=$path
            if(Test-Path -LiteralPath $path){continue}
            $bitmap=[Drawing.Bitmap]::new([int][Math]::Round(180*$Dpi/96),[int][Math]::Round($height*$Dpi/96))
            try{
                $bitmap.SetResolution(96,96)
                # Split one resized frame so clock/tray share the same edge
                # pixels, without filtering the semi-transparent corners again.
                for($y=0;$y -lt $bitmap.Height;$y++){
                    if($kind -eq 'Tray' -and $ClockEnabled -and $y -lt [int][Math]::Round(28*$Dpi/96)){continue}
                    for($x=0;$x -lt $bitmap.Width;$x++){$bitmap.SetPixel($x,$y,$frame.GetPixel($x,$y))}
                }
                $bitmap.Save($path,[Drawing.Imaging.ImageFormat]::Png)
            }finally{$bitmap.Dispose()}
        }
    }finally{$frame.Dispose();$source.Dispose()}
    return $result
}
function Get-5impleCenterImage([string]$Root,[bool]$MonitorEnabled=$false) {
    # The side panels supply their own translucent frames. A full-width center
    # image beneath them doubles their alpha and shows through rounded corners.
    Add-Type -AssemblyName System.Drawing
    $sourcePath=Join-Path $Root 'skins/5imple/mainbar.png'
    $hash=(Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash
    $rightPath=Join-Path $Root 'skins/5imple/mainbarright.png'
    $rightHash=if($MonitorEnabled){(Get-FileHash -LiteralPath $rightPath -Algorithm SHA256).Hash}else{'off'}
    $cache=Join-Path $Root ('skins/companion-cache/5imple-center-v2-'+$hash.Substring(0,16)+'-'+$rightHash)
    $path=Join-Path $cache 'mainbar.png'
    if(-not (Test-Path -LiteralPath $path)){
        New-Item -ItemType Directory -Force $cache | Out-Null
        $source=[Drawing.Bitmap]::new($sourcePath)
        $rightWidth=if($MonitorEnabled){532}else{180}
        $bitmap=[Drawing.Bitmap]::new(234+$source.Width+$rightWidth,$source.Height)
        try{
            $bitmap.SetResolution(96,96)
            # This strip is only four pixels wide. Copy exact RGBA values to
            # avoid GDI+ rounding semi-transparent colors through premultiplication.
            for($y=0;$y -lt $source.Height;$y++){
                for($x=0;$x -lt $source.Width;$x++){$bitmap.SetPixel(234+$x,$y,$source.GetPixel($x,$y))}
            }
            if($MonitorEnabled){
                $right=[Drawing.Bitmap]::new($rightPath)
                try{
                    for($y=0;$y -lt $source.Height;$y++){
                        for($x=0;$x -lt 352;$x++){$bitmap.SetPixel(234+$source.Width+$x,$y,$right.GetPixel($x,$y))}
                    }
                }finally{$right.Dispose()}
            }
            $bitmap.Save($path,[Drawing.Imaging.ImageFormat]::Png)
        }finally{$bitmap.Dispose();$source.Dispose()}
    }
    return $path
}
function ConvertTo-5impleCompanions([string]$TaskbarText,[string]$ModuleText,[string]$Root,[uint32]$Dpi,[double]$Padding,[double]$Height,[bool]$Bottom,[bool]$ClockEnabled) {
    $s=$Dpi/96.0;$width=[int][Math]::Round(180*$s);$heightPx=[int][Math]::Round(84*$s)
    $art=Get-5implePanelImages $Root $Dpi $ClockEnabled
    # Legacy nTray evaluates its overflow anchor with parent size zero. Resolve
    # percentages here so added icon rows cannot move the panel off-screen.
    $screen=Get-5impleScreenSize
    $y=if($Bottom){$screen[1]-$heightPx}else{0}
    $ModuleText=Add-5impleLeftPanel $ModuleText $Root $Dpi $y
    $monitor=(Get-TaskbarRCValue $TaskbarText 'TaskbarSystemMonitor' 'true') -eq 'true'
    $values=[ordered]@{
        DesktopPreviewFloatingPanels='false';DesktopPreviewFloatingPanelControls='false';DesktopPreviewApplicationsButton='false';
        DesktopPreview5impleSystemMonitor=([string]$monitor).ToLowerInvariant();
        DesktopPreviewClockInTrayHeader=([string]$ClockEnabled).ToLowerInvariant();
        DesktopPreviewTrayFollowTaskbar='true';DesktopPreviewClockFollowTaskbar=([string]$ClockEnabled).ToLowerInvariant();
        SampleTrayX=($screen[0]-$width);SampleTrayY=$y;SampleTrayWidth=$width;SampleTrayHeight=$heightPx;
        SampleTrayBrushType='Image';SampleTrayImage=('"'+$art.Tray+'"');SampleTrayColor='#00000000';SampleTrayImageScalingMode='Edges';SampleTrayImageTitle='""';
        SampleTrayImageEdgesTop=[int][Math]::Round(32*$s);SampleTrayImageEdgesBottom=[int][Math]::Round(10*$s);
        SampleTrayImageEdgesLeft=[int][Math]::Round(12*$s);SampleTrayImageEdgesRight=[int][Math]::Round(12*$s);
        SampleTrayPaddingTop=[int][Math]::Round(35*$s);SampleTrayPaddingBottom=[int][Math]::Round(13*$s);
        SampleTrayPaddingLeft=[int][Math]::Round(12*$s);SampleTrayPaddingRight=[int][Math]::Round(12*$s);
        SampleTrayIconSize=[int][Math]::Round(16*$s);SampleTrayColumnSpacing=[int][Math]::Round(2*$s);SampleTrayRowSpacing=[int][Math]::Round(2*$s);
        SampleTrayPrimaryDirection='Horizontal';SampleTrayStart='TopRight';SampleTrayMaxRows=2;SampleTrayOverflowAction=$(if($Bottom){'SizeUp'}else{'SizeDown'})
    }
    if($ClockEnabled){
        $values.PreviewClockX=$values.SampleTrayX;$values.PreviewClockY=$y
        $values.PreviewClockWidth=$width;$values.PreviewClockHeight=[int][Math]::Round(28*$s)
        $values.PreviewClockBrushType='Image';$values.PreviewClockImage='"'+$art.Clock+'"';$values.PreviewClockImageScalingMode='Stretch';$values.PreviewClockColor='#00000000'
        $values.PreviewClockFont='"Tahoma"';$values.PreviewClockFontSize=11*$s;$values.PreviewClockFontWeight='Bold';$values.PreviewClockFontColor='#FFFFFFFF'
        $values.PreviewClockTextOffsetLeft=[int][Math]::Round(24*$s);$values.PreviewClockTextOffsetRight=[int][Math]::Round(24*$s)
        $values.PreviewClockTextOffsetTop=[int][Math]::Round(7*$s);$values.PreviewClockTextOffsetBottom=[int][Math]::Round(4*$s)
    }
    foreach($key in $values.Keys){$ModuleText=Set-TaskbarRCValue $ModuleText $key ([string]$values[$key])}
    $TaskbarText=Set-TaskbarRCValue $TaskbarText 'TaskbarPaddingRight' (Format-TaskbarDip ($Padding+180))
    $TaskbarText=Set-TaskbarRCValue $TaskbarText 'TaskbarPaddingLeft' '240dip'
    $TaskbarText=Set-TaskbarRCValue $TaskbarText 'TaskbarImage' ('"'+(Get-5impleCenterImage $Root $monitor)+'"')
    $TaskbarText=Set-TaskbarRCValue $TaskbarText 'TaskbarImageLeftEdge' '234'
    $TaskbarText=Set-TaskbarRCValue $TaskbarText 'TaskbarImageRightEdge' $(if($monitor){'532'}else{'180'})
    return [pscustomobject]@{Taskbar=$TaskbarText;Modules=$ModuleText;Dpi=$Dpi;TrayWidth=$width;ClockWidth=$width;ReservedDip=180;TrayHeight=$heightPx;IconSize=$values.SampleTrayIconSize;Bottom=$Bottom}
}
