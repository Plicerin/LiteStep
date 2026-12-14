# Rasterize only the approved orthogonal step paths. Snap shared edges once at
# each target size so adjacent colors meet without antialiasing seams.
param([Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
[xml]$svg=Get-Content -Raw -LiteralPath "$PSScriptRoot/LiteStep.svg"
if ($svg.svg.viewBox -ne '0 0 44 38') { throw 'Unexpected logo coordinate system.' }
$paths=foreach ($node in $svg.svg.path) {
    if ($node.d -cnotmatch '^M(\d+) (\d+)(?:[HV]\d+)+Z$') { throw 'Expected an orthogonal path.' }
    $x=[int]$Matches[1]; $y=[int]$Matches[2]
    $points=[Collections.Generic.List[Drawing.Point]]::new()
    $points.Add([Drawing.Point]::new($x,$y))
    foreach ($segment in [regex]::Matches($node.d,'([HV])(\d+)')) {
        if ($segment.Groups[1].Value -eq 'H') { $x=[int]$segment.Groups[2].Value }
        else { $y=[int]$segment.Groups[2].Value }
        $points.Add([Drawing.Point]::new($x,$y))
    }
    [pscustomobject]@{Points=$points;Color=[Drawing.ColorTranslator]::FromHtml($node.fill)}
}
$sizes=16,20,24,28,30,32,36,40,42,48,60,64,72,80,96,128,256
$writer=[IO.BinaryWriter]::new([IO.File]::Create($Destination))
try {
    $writer.Write([uint16]0);$writer.Write([uint16]1);$writer.Write([uint16]$sizes.Count)
    $offset=6+16*$sizes.Count
    $frames=[Collections.Generic.List[byte[]]]::new()
    foreach ($size in $sizes) {
        $bmp=[Drawing.Bitmap]::new($size,$size)
        $g=[Drawing.Graphics]::FromImage($bmp)
        $png=[IO.MemoryStream]::new()
        try {
            foreach ($path in $paths) {
                $brush=[Drawing.SolidBrush]::new($path.Color)
                try {
                    [Drawing.Point[]]$vertices=foreach ($point in $path.Points) {
                        [Drawing.Point]::new([Math]::Round($point.X*$size/44),[Math]::Round(($point.Y+3)*$size/44))
                    }
                    $g.FillPolygon($brush,$vertices)
                } finally { $brush.Dispose() }
            }
            $bmp.Save($png,[Drawing.Imaging.ImageFormat]::Png)
            $frames.Add($png.ToArray())
            $side=[byte]($size % 256)
            $writer.Write($side);$writer.Write($side);$writer.Write([uint16]0)
            $writer.Write([uint16]1);$writer.Write([uint16]32)
            $writer.Write([uint32]$png.Length);$writer.Write([uint32]$offset)
            $offset+=$png.Length
        } finally { $png.Dispose(); $g.Dispose(); $bmp.Dispose() }
    }
    foreach ($frame in $frames) { $writer.Write($frame) }
} finally { $writer.Dispose() }
