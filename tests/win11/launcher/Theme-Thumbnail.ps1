# A neutral desktop scene for themes distributed without an author's screenshot.
function New-ThemeSampleDesktop($Theme,[string]$Root='',[string]$Directory='',[ValidateSet('Normal','Hover','Pressed')][string]$State='Normal',[ValidateSet('SLATE','EMBER','AERO')][string]$Decoration='SLATE') {
    Add-Type -AssemblyName System.Drawing
    $width=1440
    $height=810
    $bitmap=[Drawing.Bitmap]::new($width,$height)
    $g=[Drawing.Graphics]::FromImage($bitmap)
    $resources=[Collections.Generic.List[IDisposable]]::new()
    function ThemeBrush([string]$Key) {
        $color=[Drawing.ColorTranslator]::FromHtml('#'+$Theme[$Key].Substring(4))
        $brush=[Drawing.SolidBrush]::new($color)
        $resources.Add($brush)
        $brush
    }
    function Dip([string]$Key){[int]($Theme[$Key] -replace 'dip$','')}
    function MakeFont([int]$Size,[Drawing.FontStyle]$Style){
        $font=[Drawing.Font]::new($Theme.TaskbarButtonFont.Trim('"'),$Size,$Style,[Drawing.GraphicsUnit]::Pixel)
        $resources.Add($font)
        $font
    }
    function Label([string]$Text,$Brush,$Font,[int]$X,[int]$Y,[int]$W,[int]$H,[switch]$Center){
        $format.Alignment=if($Center){'Center'}else{'Near'}
        $g.DrawString($Text,$Font,$Brush,[Drawing.RectangleF]::new($X,$Y,$W,$H),$format)
    }
    function ShellIcon([int]$Id,[int]$X,[int]$Y,[int]$Size){
        $info=[LiteStepPreviewStockIcon+Info]::new()
        $info.Size=[Runtime.InteropServices.Marshal]::SizeOf($info)
        $flags=if($Size -le 16){0x101}else{0x100}
        if([LiteStepPreviewStockIcon]::SHGetStockIconInfo($Id,$flags,[ref]$info) -eq 0 -and $info.Icon -ne [IntPtr]::Zero){
            try{$icon=[Drawing.Icon]::FromHandle($info.Icon);$g.DrawIcon($icon,[Drawing.Rectangle]::new($X,$Y,$Size,$Size))}
            finally{[void][LiteStepPreviewStockIcon]::DestroyIcon($info.Icon)}
        }
    }
    try{
        if(!('LiteStepPreviewStockIcon' -as [type])){
            Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class LiteStepPreviewStockIcon {
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    public struct Info {
        public uint Size;
        public IntPtr Icon;
        public int SystemIndex, Index;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst=260)] public string Path;
    }
    [DllImport("shell32.dll")] public static extern int SHGetStockIconInfo(int id,uint flags,ref Info info);
    [DllImport("user32.dll")] public static extern bool DestroyIcon(IntPtr icon);
}
'@
        }
        $format=[Drawing.StringFormat]::new()
        $resources.Add($format)
        $format.LineAlignment='Center'
        $format.FormatFlags='NoWrap'
        $format.Trimming='EllipsisCharacter'
        $g.TextRenderingHint='AntiAliasGridFit'
        $g.InterpolationMode='HighQualityBicubic'
        $g.Clear([Drawing.Color]::FromArgb(48,74,100))
        $wallpaper=Join-Path $env:SystemRoot 'Web/Wallpaper/Windows/img0.jpg'
        if($Root){
            $variant=if([Convert]::ToInt32($Theme.TaskbarColor.Substring(4,2),16) -gt 160){'Light'}else{'Dark'}
            $bundled=Join-Path $Root "wallpapers/SLATE/Strata $variant.png"
            if(Test-Path -LiteralPath $bundled){$wallpaper=$bundled}
        }
        if($Directory){
            . (Join-Path $PSScriptRoot 'Theme-Package.ps1')
            $resourcesList=@(Read-ThemeResources $Directory)
            $wall=@($resourcesList|Where-Object role -eq 'wallpaper')
            if($wall.Count){$wallpaper=Get-SuitePath $Directory $wall[0].path}
        }
        if([IO.File]::Exists($wallpaper)){
            $background=[Drawing.Image]::FromFile($wallpaper)
            try{
                $scale=[Math]::Max($width/$background.Width,$height/$background.Height)
                $w=[int]($background.Width*$scale);$h=[int]($background.Height*$scale)
                $g.DrawImage($background,[Drawing.Rectangle]::new(($width-$w)/2,($height-$h)/2,$w,$h))
            }finally{$background.Dispose()}
        }
        $style=if([int]$Theme.TaskbarButtonFontWeight -ge 600){'Bold'}else{'Regular'}
        $font=MakeFont (Dip TaskbarButtonFontSize) $style
        $ink=ThemeBrush TaskbarButtonTextColor
        $bar=ThemeBrush TaskbarColor
        $button=ThemeBrush TaskbarButtonColor
        $active=ThemeBrush TaskbarButtonActiveColor
        $menu=ThemeBrush PopupColor
        $highlight=ThemeBrush PopupHoverColor
        $brand=ThemeBrush PopupBrandColor
        $brandInk=ThemeBrush PopupBrandTextColor
        $desktopInk=ThemeBrush DesktopIconTextColor
        $barH=Dip TaskbarHeight
        $top=$Theme.TaskbarPosition -eq 'Top'
        $barY=if($top){0}else{$height-$barH}
        $deskY=if($top){$barH+20}else{20}
        foreach($item in @(@('This PC',94),@('Documents',3),@('Recycle Bin',31))){
            ShellIcon $item[1] 33 $deskY 32
            Label $item[0] ([Drawing.Brushes]::Black) $font 2 ($deskY+32) 96 24 -Center
            Label $item[0] $desktopInk $font 1 ($deskY+31) 96 24 -Center
            $deskY+=84
        }
        $g.FillRectangle($bar,0,$barY,$width,$barH)
        $appW=Dip ApplicationsWidth
        $appX=if($Theme.ClockStyle -eq 'Button'){Dip TaskbarButtonSpacing}else{0}
        if($Theme.ApplicationsStyle -eq 'Metal'){
            . (Join-Path $PSScriptRoot 'Button-Art.ps1')
            $artRoot=if(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'skins/v1/assets')){$PSScriptRoot}else{Join-Path $PSScriptRoot '..'}
            $design=if($Theme.ApplicationsButtonDesign){$Theme.ApplicationsButtonDesign}else{'Default'}
            if($Root){$artRoot=$Root}
            $asset=''
            if($Directory){$custom=@($resourcesList|Where-Object role -eq ('start-'+$State.ToLowerInvariant()));if($custom.Count){$asset=Get-SuitePath $Directory $custom[0].path}}
            if(!$asset){$asset=Get-SlateButtonSource $artRoot $design $State}
            if($asset){
                $plate=[Drawing.Image]::FromFile($asset)
                try{
                    $slot=$appW-(Dip TaskbarButtonSpacing);$plateHeight=$barH-12
                    $scale=[Math]::Min($slot/[double]$plate.Width,$plateHeight/[double]$plate.Height)
                    $w=[int][Math]::Round($plate.Width*$scale);$h=[int][Math]::Round($plate.Height*$scale)
                    $g.DrawImage($plate,[Drawing.Rectangle]::new(($appX+[int][Math]::Floor(($slot-$w)/2)),($barY+6+[int][Math]::Floor(($plateHeight-$h)/2)),$w,$h))
                }finally{$plate.Dispose()}
            }
        }elseif($Theme.ApplicationsStyle -eq 'Brand'){
            $brandFont=MakeFont ([Math]::Min((Dip PopupBrandFontSize),$barH-20)) 'Bold'
            $g.FillRectangle($brand,$appX,($barY+6),($appW-(Dip TaskbarButtonSpacing)),($barH-12))
            Label $Theme.PopupBrandText.Trim('"') $brandInk $brandFont $appX $barY ($appW-(Dip TaskbarButtonSpacing)) $barH -Center
        }else{
            Label $Theme.ApplicationsText.Trim('"') $ink $font ($appX+6) $barY ($appW-12) $barH -Center
        }
        $x=$appW+$appX
        $taskW=Dip TaskbarButtonWidth
        $iconSize=Dip TaskbarButtonIconSize
        foreach($item in @(@('File Explorer',3),@('Notes',0))){
            $fill=if($x -eq $appW+$appX){$active}else{$button}
            $radius=Dip TaskbarButtonCornerRadius
            if($radius -gt 0){
                $path=[Drawing.Drawing2D.GraphicsPath]::new()
                $smoothing=$g.SmoothingMode
                try{
                    $d=2*$radius;$y=$barY+6;$h=$barH-12
                    $path.AddArc($x,$y,$d,$d,180,90)
                    $path.AddArc(($x+$taskW-$d),$y,$d,$d,270,90)
                    $path.AddArc(($x+$taskW-$d),($y+$h-$d),$d,$d,0,90)
                    $path.AddArc($x,($y+$h-$d),$d,$d,90,90)
                    $path.CloseFigure()
                    $g.SmoothingMode='AntiAlias'
                    $g.FillPath($fill,$path)
                }finally{$g.SmoothingMode=$smoothing;$path.Dispose()}
            }else{$g.FillRectangle($fill,$x,($barY+6),$taskW,($barH-12))}
            ShellIcon $item[1] ($x+10) ($barY+($barH-$iconSize)/2) $iconSize
            Label $item[0] $ink $font ($x+$iconSize+20) $barY ($taskW-$iconSize-30) $barH
            $x+=$taskW+(Dip TaskbarButtonSpacing)
        }
        $clockW=Dip TaskbarClockWidth
        $bellW=if($Theme.NotificationsEnabled -ne 'false'){32}else{0}
        $volumeW=if($Theme.VolumeEnabled -ne 'false'){32}else{0}
        $workspaceW=if($Theme.WorkspaceSelectorEnabled -ne 'false'){32}else{0}
        $trayX=$width-$clockW-(Dip TaskbarTrayWidth)-$bellW-$volumeW-$workspaceW+8
        foreach($id in @(17,40,16)){
            ShellIcon $id $trayX ($barY+($barH-$iconSize)/2) $iconSize
            $trayX+=$iconSize+8
        }
        if($bellW){
            $bellFont=New-Object Drawing.Font('Segoe Fluent Icons',18,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
            try{Label ([string][char]0xE7F4) $ink $bellFont ($width-$clockW-$bellW) $barY $bellW $barH -Center}finally{$bellFont.Dispose()}
        }
        if($volumeW){
            $volumeFont=New-Object Drawing.Font('Segoe Fluent Icons',18,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
            try{Label ([string][char]0xE767) $ink $volumeFont ($width-$clockW-$bellW-$volumeW) $barY $volumeW $barH -Center}finally{$volumeFont.Dispose()}
        }
        if($workspaceW){
            $workspaceFont=New-Object Drawing.Font('Segoe Fluent Icons',18,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
            try{Label ([string][char]0xE7C4) $ink $workspaceFont ($width-$clockW-$bellW-$volumeW-$workspaceW) $barY $workspaceW $barH -Center}finally{$workspaceFont.Dispose()}
        }
        $clock=if($Theme.ClockFormat -eq '12h'){'10:24 AM   Tue 12 May'}else{'10:24   Tue 12 May'}
        $clockTextW=$clockW
        if($Theme.ClockStyle -eq 'Button'){
            $clockTextW-=(Dip TaskbarButtonSpacing)
            . (Join-Path $PSScriptRoot 'Button-Art.ps1')
            $radius=Dip TaskbarButtonCornerRadius;$cx=$width-$clockW;$cy=$barY+6;$ch=$barH-12
            $clockArt=New-SlateRaisedButtonBitmap $clockTextW $ch $Theme.TaskbarColor $Theme.TaskbarButtonHoverColor $radius $State
            try{$g.DrawImageUnscaled($clockArt,$cx,$cy)}finally{$clockArt.Dispose()}
        }
        Label $clock $ink $font ($width-$clockW) $barY $clockTextW $barH -Center
        if($Root){
            . (Join-Path $PSScriptRoot 'Button-Art.ps1')
            . (Join-Path $PSScriptRoot 'Theme-Package.ps1')
            . (Join-Path $PSScriptRoot 'Theme-Scene.ps1')
            Draw-ThemeScene $g $Theme $Root $Directory $State $Decoration
        }
        $items=@('Programs  >','Recently used apps  >','Places  >')
        if($Theme.MediaControls -eq 'true'){$items+='Media  >'}
        $items+=@('','File Explorer','Run...','Capture area','Calendar','Task Manager','Notepad','','Windows settings','Desktop settings','Desktop controls','','Session  >')
        $row=Dip PopupItemHeight
        $brandW=Dip PopupBrandWidth
        $menuW=(Dip PopupWidth)+$brandW
        $menuH=12
        foreach($entry in $items){$menuH+=if($entry){$row+2}else{4}}
        $menuX=$appX
        $menuY=if($top){$barH}else{$barY-$menuH}
        $g.FillRectangle($menu,$menuX,$menuY,$menuW,$menuH)
        if($brandW){
            $g.FillRectangle($brand,$menuX,$menuY,$brandW,$menuH)
            $saved=$g.Save()
            try{
                $g.TranslateTransform($menuX,$menuY+$menuH)
                $g.RotateTransform(-90)
                Label $Theme.PopupBrandText.Trim('"') $brandInk (MakeFont (Dip PopupBrandFontSize) Bold) 12 0 ($menuH-24) $brandW
            }finally{$g.Restore($saved)}
        }
        $y=$menuY+6
        $left=$menuX+$brandW+6
        foreach($entry in $items){
            if(!$entry){$g.FillRectangle($highlight,$left,($y+1),($menuW-$brandW-12),1);$y+=4;continue}
            if($entry -like 'Programs*'){$g.FillRectangle($highlight,$left,$y,($menuW-$brandW-12),$row)}
            Label $entry $ink $font ($left+30) $y ($menuW-$brandW-45) $row
            $y+=$row+2
        }
        return $bitmap
    }catch{$bitmap.Dispose();throw}
    finally{foreach($resource in $resources){$resource.Dispose()};$g.Dispose()}
}
