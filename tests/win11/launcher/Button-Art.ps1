function New-SlateRaisedButtonBitmap([int]$Width,[int]$Height,[string]$Background,[string]$Face,[int]$Radius,[ValidateSet('Normal','Hover','Pressed')][string]$State='Normal'){
    if($Width -lt 8 -or $Height -lt 8 -or $Width -gt 2048 -or $Height -gt 512){throw 'Unsupported raised button size'}
    if($Background -notmatch '^0xFF[0-9a-fA-F]{6}$' -or $Face -notmatch '^0xFF[0-9a-fA-F]{6}$'){throw 'Invalid raised button palette'}
    Add-Type -AssemblyName System.Drawing
    $bitmap=[Drawing.Bitmap]::new($Width,$Height,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bitmap.SetResolution(96,96);$g=[Drawing.Graphics]::FromImage($bitmap)
    function Mix([Drawing.Color]$a,[Drawing.Color]$b,[double]$amount){
        [Drawing.Color]::FromArgb(255,[int]($a.R+($b.R-$a.R)*$amount),[int]($a.G+($b.G-$a.G)*$amount),[int]($a.B+($b.B-$a.B)*$amount))
    }
    function Layer([single]$x,[single]$y,[single]$w,[single]$h,[single]$r,[Drawing.Color]$top,[Drawing.Color]$bottom,$middle=$null){
        $path=[Drawing.Drawing2D.GraphicsPath]::new();$brush=$null
        try{
            $r=[Math]::Max(0,[Math]::Min($r,[Math]::Min($w,$h)/2));$d=2*$r
            if($r -gt 0){$path.AddArc($x,$y,$d,$d,180,90);$path.AddArc(($x+$w-$d),$y,$d,$d,270,90);$path.AddArc(($x+$w-$d),($y+$h-$d),$d,$d,0,90);$path.AddArc($x,($y+$h-$d),$d,$d,90,90);$path.CloseFigure()}
            else{$path.AddRectangle([Drawing.RectangleF]::new($x,$y,$w,$h))}
            $brush=[Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.PointF]::new(0,$y),[Drawing.PointF]::new(0,($y+$h)),$top,$bottom)
            if($null -ne $middle){$blend=[Drawing.Drawing2D.ColorBlend]::new(3);$blend.Colors=[Drawing.Color[]]@($top,$middle,$bottom);$blend.Positions=[single[]]@(0,.55,1);$brush.InterpolationColors=$blend}
            $g.FillPath($brush,$path)
        }finally{if($brush){$brush.Dispose()};$path.Dispose()}
    }
    try{
        $backgroundColor=[Drawing.ColorTranslator]::FromHtml('#'+$Background.Substring(4));$faceColor=[Drawing.ColorTranslator]::FromHtml('#'+$Face.Substring(4))
        $g.Clear($backgroundColor);$g.SmoothingMode='AntiAlias';$g.PixelOffsetMode='HighQuality'
        $unit=[Math]::Max(1,$Height/36.0);$radius=[Math]::Min($Radius,($Height-4*$unit)/2)
        # Same plate colors and lighting as the SlateStep/BrassKnob/GoldSeam
        # Start artwork. Translate color offsets for custom theme palettes.
        function Tone([string]$hex){
            $c=[Drawing.ColorTranslator]::FromHtml($hex)
            [Drawing.Color]::FromArgb(255,[Math]::Max(0,[Math]::Min(255,$faceColor.R+$c.R-0x35)),[Math]::Max(0,[Math]::Min(255,$faceColor.G+$c.G-0x43)),[Math]::Max(0,[Math]::Min(255,$faceColor.B+$c.B-0x59)))
        }
        $colors=switch($State){'Normal'{@('#323C4A','#252D39','#1B222C')};'Hover'{@('#45536A','#354359','#29344A')};'Pressed'{@('#1E2E42','#22405E','#294D70')}}
        $top=Tone $colors[0];$middle=Tone $colors[1];$bottom=Tone $colors[2]
        $rimAmount=switch($State){'Normal'{.22};'Hover'{.30};'Pressed'{.06}}
        $edge=[Drawing.ColorTranslator]::FromHtml('#0C1016')
        Layer ($unit/2) ($unit/2) ($Width-$unit) ($Height-$unit) $radius $edge $edge
        Layer (1.5*$unit) (1.5*$unit) ($Width-3*$unit) ($Height-3*$unit) ([Math]::Max(0,$radius-$unit)) (Mix $top ([Drawing.Color]::White) $rimAmount) (Mix $bottom ([Drawing.Color]::White) .08) (Mix $middle ([Drawing.Color]::White) .04)
        Layer (2.2*$unit) (2.2*$unit) ($Width-4.4*$unit) ($Height-4.4*$unit) ([Math]::Max(0,$radius-1.7*$unit)) $top $bottom $middle
        return ,$bitmap
    }catch{$bitmap.Dispose();throw}finally{$g.Dispose()}
}
function Get-SlateRaisedButtonImage([string]$Root,[int]$Width,[int]$Height,[string]$Background,[string]$Face,[int]$Radius,[ValidateSet('Normal','Hover','Pressed')][string]$State='Normal'){
    $folder=Join-Path $Root 'button-art'
    $path=Join-Path $folder ("raised-v2-${Width}x${Height}-${Radius}-${Background}-${Face}-${State}.png")
    if(Test-Path -LiteralPath $path){return $path}
    $bitmap=New-SlateRaisedButtonBitmap $Width $Height $Background $Face $Radius $State
    $temp=$path+'.'+[Guid]::NewGuid().ToString('N')+'.tmp'
    try{
        [void][IO.Directory]::CreateDirectory($folder)
        # The filename overload in GDI+ can reject the long, unique temporary path.
        $stream=[IO.File]::Create($temp)
        try{$bitmap.Save($stream,[Drawing.Imaging.ImageFormat]::Png)}finally{$stream.Dispose()}
        Move-Item -LiteralPath $temp -Destination $path -Force
    }
    finally{$bitmap.Dispose();if(Test-Path -LiteralPath $temp){Remove-Item -LiteralPath $temp}}
    return $path
}
function Get-SlateButtonSource([string]$Root,[ValidateSet('Default','SlateStep','BrassKnob','GoldSeam')][string]$Design='Default',[ValidateSet('Normal','Hover','Pressed')][string]$State='Normal'){
    $filename=if($State -eq 'Normal'){'litestep-metal-master.png'}else{'litestep-metal-'+$State.ToLowerInvariant()+'.png'}
    $relative=if($Design -eq 'Default'){'skins/v1/assets/'+$filename}else{
        $folder=@{SlateStep='slate-step';BrassKnob='brass-knob';GoldSeam='gold-seam'}[$Design]
        'skins/v1/assets/start-buttons/'+$folder+'/'+$filename
    }
    $source=Join-Path $Root $relative
    if(-not(Test-Path -LiteralPath $source)){throw "The $Design LiteStep button artwork is missing ($State)."}
    return $source
}
function Get-SlateMetalButtonImage([string]$Root,[int]$Width,[int]$Height,[string]$Background,[ValidateSet('Normal','Hover','Pressed')][string]$State='Normal',[ValidateSet('Default','SlateStep','BrassKnob','GoldSeam')][string]$Design='Default',[string]$SourcePath=''){
    if($Width -lt 8 -or $Height -lt 8 -or $Width -gt 1024 -or $Height -gt 512){throw 'Unsupported button image size'}
    if($Background -notmatch '^0xFF[0-9A-Fa-f]{6}$'){throw 'Invalid button background'}
    $source=if($SourcePath){$SourcePath}else{Get-SlateButtonSource $Root $Design $State}
    $hash=(Get-FileHash -LiteralPath $source).Hash.Substring(0,16)
    $folder=Join-Path $Root 'button-art'
    $path=Join-Path $folder ("metal-$hash-"+$Width+'x'+$Height+'-'+$Background.Substring(4)+'.png')
    if(Test-Path -LiteralPath $path){return $path}
    Add-Type -AssemblyName System.Drawing
    New-Item -ItemType Directory -Force $folder | Out-Null
    $sourceImage=[Drawing.Image]::FromFile($source)
    $bitmap=[Drawing.Bitmap]::new($Width,$Height,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bitmap.SetResolution(96,96)
    $graphics=[Drawing.Graphics]::FromImage($bitmap)
    $attributes=[Drawing.Imaging.ImageAttributes]::new()
    $temporary=$path+'.'+[Guid]::NewGuid().ToString('N')+'.tmp'
    try{
        $graphics.Clear([Drawing.ColorTranslator]::FromHtml('#'+$Background.Substring(4)))
        # Fit proportionally once into an exact physical-pixel canvas. The
        # native brush then displays it at 1:1, including on higher-DPI screens.
        $scale=[Math]::Min($Width/[double]$sourceImage.Width,$Height/[double]$sourceImage.Height)
        $w=[Math]::Max(1,[int][Math]::Round($sourceImage.Width*$scale))
        $h=[Math]::Max(1,[int][Math]::Round($sourceImage.Height*$scale))
        $rect=[Drawing.Rectangle]::new([int][Math]::Floor(($Width-$w)/2),[int][Math]::Floor(($Height-$h)/2),$w,$h)
        $graphics.InterpolationMode='HighQualityBicubic'
        $graphics.PixelOffsetMode='HighQuality'
        $graphics.CompositingQuality='HighQuality'
        $attributes.SetWrapMode([Drawing.Drawing2D.WrapMode]::TileFlipXY)
        $graphics.DrawImage($sourceImage,$rect,0,0,$sourceImage.Width,$sourceImage.Height,[Drawing.GraphicsUnit]::Pixel,$attributes)
        $stream=[IO.File]::Create($temporary)
        try{$bitmap.Save($stream,[Drawing.Imaging.ImageFormat]::Png)}finally{$stream.Dispose()}
        Move-Item -LiteralPath $temporary -Destination $path -Force
    }finally{
        $attributes.Dispose();$graphics.Dispose();$bitmap.Dispose();$sourceImage.Dispose()
        if(Test-Path -LiteralPath $temporary){Remove-Item -LiteralPath $temporary}
    }
    return $path
}
