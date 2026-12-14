# Module contracts consume source-backed plans, never theme names or preset RCs.
. (Join-Path $PSScriptRoot 'Theme-Menu.ps1')
. (Join-Path $PSScriptRoot 'Theme-Layout.ps1')
. (Join-Path $PSScriptRoot 'Theme-Children.ps1')
. (Join-Path $PSScriptRoot 'Theme-Surfaces.ps1')
function New-ThemeAdapterContext($Plan,$Import,[string]$Family,[string]$Directory) {
    $settings=@{}
    foreach($entry in $Plan.Configuration){if($entry.State -eq 'active' -and -not $settings.ContainsKey($entry.Key)){$settings[$entry.Key]=$entry}}
    return [pscustomobject]@{Plan=$Plan;Import=$Import;Family=$Family;Directory=$Directory;Settings=$settings;Used=@{};Coverage=[Collections.Generic.List[object]]::new();Notes=[Collections.Generic.List[string]]::new();Assets=[Collections.Generic.List[object]]::new()}
}
function Get-AdapterValue($Context,[string]$Key,[string]$Default='') {
    if($Context.Settings.ContainsKey($Key)){
        $e=$Context.Settings[$Key]
        if(-not $Context.Used.ContainsKey($Key)){$Context.Coverage.Add([pscustomobject]@{Key=$Key;Value=$e.Value;Status='translated';File=$e.File;Line=$e.Line})}
        $Context.Used[$Key]=$true
        if($e.FirstValue -ne $null){return [string]$e.FirstValue}
        return [LiteStepTheme.Reader]::Token($e.Value)
    }
    if(-not $Context.Used.ContainsKey($Key)){$Context.Coverage.Add([pscustomobject]@{Key=$Key;Value=$Default;Status='adapter-default';File='';Line=0});$Context.Used[$Key]=$true}
    return $Default
}
function Get-AdapterInteger($Context,[string]$Key,[int]$Default,[int]$Min,[int]$Max) {
    $text=Get-AdapterValue $Context $Key ([string]$Default)
    [int]$value=0
    if($text -notmatch '^-?[0-9]+$' -or -not [int]::TryParse($text,[ref]$value) -or $value -lt $Min -or $value -gt $Max){throw "$Key must be an integer from $Min to $Max; found '$text'."}
    return $value
}
function Get-AdapterColor($Context,[string]$Key,[string]$Default) {
    $text=Get-AdapterValue $Context $Key $Default
    if($text -notmatch '^(?:#|0x)?([0-9A-Fa-f]{6})$'){throw "$Key must be a six-digit RGB color."}
    return $Matches[1].ToUpperInvariant()
}
function Quote-AdapterValue([string]$Value) {
    if($Value -match '["\r\n\x00]'){throw 'Generated setting contains an invalid quote or control character.'}
    return '"'+$Value+'"'
}
function Get-AdapterFont($Context,[string]$Key,[string]$Default='Tahoma') {
    Add-Type -AssemblyName System.Drawing
    $name=Get-AdapterValue $Context $Key $Default
    $fonts=[Drawing.Text.InstalledFontCollection]::new()
    try{$present=@($fonts.Families | Where-Object Name -eq $name).Count -gt 0}finally{$fonts.Dispose()}
    if(-not $present){$Context.Notes.Add("Font '$name' is not installed; this component uses Tahoma.");$name='Tahoma'}
    return Quote-AdapterValue $name
}
function Open-AdapterImage($Context,[string]$Key,[bool]$Required=$false) {
    $value=Get-AdapterValue $Context $Key ''
    if(-not $value -or $value -eq '.none'){
        if($Required){throw "Required artwork setting $Key is missing."}
        return $null
    }
    $e=$Context.Settings[$Key]
    $folder=if($Context.Settings.ContainsKey('LSImageFolder')){$Context.Settings['LSImageFolder'].FirstValue}else{''}
    $resolved=Resolve-ThemeArtwork $value $Context.Import.Source (Split-Path (Join-Path $Context.Import.Source $Context.Plan.Entry)) $e.File $folder
    if($resolved.Status -ne 'resolved'){throw "$Key artwork is $($resolved.Status): $value"}
    $path=Get-ThemeContainedPath $Context.Import.Source $resolved.Paths[0]
    Add-Type -AssemblyName System.Drawing
    $image=[Drawing.Bitmap]::new($path)
    if($image.Width -gt 8192 -or $image.Height -gt 8192 -or [long]$image.Width*$image.Height -gt 16777216){$image.Dispose();throw "$Key image exceeds adapter dimensions."}
    $Context.Assets.Add([pscustomobject]@{Key=$Key;Source=$resolved.Paths[0];Sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash;Width=$image.Width;Height=$image.Height})
    return $image
}
function New-AdapterBitmap([int]$Width,[int]$Height) {
    if($Width -lt 1 -or $Height -lt 1 -or $Width -gt 8192 -or $Height -gt 8192 -or [long]$Width*$Height -gt 16777216){throw 'Generated image dimensions are unsupported.'}
    $b=[Drawing.Bitmap]::new($Width,$Height);$b.SetResolution(96,96);return $b
}
function Resize-AdapterBitmap($Bitmap,[double]$Scale=1) {
    # The old module contracts use magenta transparency. Preserve source files.
    $copy=$Bitmap.Clone([Drawing.Rectangle]::new(0,0,$Bitmap.Width,$Bitmap.Height),[Drawing.Imaging.PixelFormat]::Format32bppArgb)
    try{
        $copy.MakeTransparent([Drawing.Color]::Magenta)
        $scaled=New-AdapterBitmap ([int][Math]::Round($copy.Width*$Scale)) ([int][Math]::Round($copy.Height*$Scale))
        try{
            $g=[Drawing.Graphics]::FromImage($scaled)
            try{$g.InterpolationMode='NearestNeighbor';$g.PixelOffsetMode='Half';$g.CompositingMode='SourceCopy';$g.DrawImage($copy,[Drawing.Rectangle]::new(0,0,$scaled.Width,$scaled.Height),0,0,$copy.Width,$copy.Height,[Drawing.GraphicsUnit]::Pixel)}finally{$g.Dispose()}
            return $scaled
        }catch{$scaled.Dispose();throw}
    }finally{$copy.Dispose()}
}
function Save-AdapterBitmap($Bitmap,[string]$Path,[double]$Scale=1) {
    $scaled=Resize-AdapterBitmap $Bitmap $Scale
    try{
        # Stream overload avoids the legacy GDI+ MAX_PATH filename limitation.
        $stream=[IO.File]::Open($Path,[IO.FileMode]::Create,[IO.FileAccess]::Write)
        try{$scaled.Save($stream,[Drawing.Imaging.ImageFormat]::Png)}finally{$stream.Dispose()}
    }finally{$scaled.Dispose()}
}
function Copy-AdapterPixels($Destination,$Source,[int]$OffsetX,[int]$OffsetY) {
    # Exact RGBA copy, including partially transparent authored pixels.
    for($py=0;$py -lt $Source.Height;$py++){for($px=0;$px -lt $Source.Width;$px++){$Destination.SetPixel($OffsetX+$px,$OffsetY+$py,$Source.GetPixel($px,$py))}}
}
function Merge-AdapterPixel($Destination,[int]$X,[int]$Y,$Pixel) {
    if($Pixel.A -eq 0 -or $Pixel.ToArgb() -eq [Drawing.Color]::Magenta.ToArgb()){return}
    $under=$Destination.GetPixel($X,$Y)
    $a=$Pixel.A/255.0;$b=if($under.ToArgb() -eq [Drawing.Color]::Magenta.ToArgb()){0.0}else{$under.A/255.0}
    $alpha=$a+$b*(1-$a)
    $channels=@('R','G','B') | ForEach-Object {[int][Math]::Round(($Pixel.$_*$a+$under.$_*$b*(1-$a))/$alpha)}
    $Destination.SetPixel($X,$Y,[Drawing.Color]::FromArgb([int][Math]::Round($alpha*255),$channels[0],$channels[1],$channels[2]))
}
function Write-AdapterRC($Settings,[string]$Path,[string]$Header) {
    $lines=@(('; '+$Header),'; Generated component fragment. Only explicitly translated actions are enabled; original startup commands are omitted.')
    foreach($key in $Settings.Keys){$lines+=$key+' '+[string]$Settings[$key]}
    [IO.File]::WriteAllText($Path,($lines -join "`r`n")+"`r`n")
}
function Complete-AdapterCoverage($Context,[string]$Prefix) {
    $seen=@{}
    foreach($e in $Context.Plan.Configuration){
        if($e.Key -notmatch ('(?i)^\*?'+[regex]::Escape($Prefix))){continue}
        if($e.State -ne 'active'){$status=$e.State}
        elseif($e.Key.StartsWith('*')){$status='deferred-action'}
        elseif($seen.ContainsKey($e.Key)){$status='shadowed'}
        elseif(-not $Context.Used.ContainsKey($e.Key)){$status='unhandled'}else{$seen[$e.Key]=$true;continue}
        $Context.Coverage.Add([pscustomobject]@{Key=$e.Key;Value=$e.Value;Status=$status;File=$e.File;Line=$e.Line})
        if($e.State -eq 'active'){$seen[$e.Key]=$true}
    }
}
function Convert-Popup2Component($Context) {
    $c=$Context;$images=@{};$generated=@{};$s=$c.Plan.Display.Dpi/96.0
    try{
        foreach($pair in @(@('Title','PopupTitlePix'),@('Normal','PopupEntryPix'),@('Selected','PopupSelEntryPix'),@('Bottom','PopupBottomPix'),@('Separator','PopupSeparatorPix'),@('Arrow','PopupArrowImage'),@('SelectedArrow','PopupSelArrowImage'))){
            $images[$pair[0]]=Open-AdapterImage $c $pair[1] ($pair[0] -in @('Title','Normal','Selected','Bottom'))
        }
        $width=$images.Normal.Width;$row=$images.Normal.Height;$top=$images.Title.Height;$bottom=$images.Bottom.Height
        foreach($kind in @('Title','Selected','Bottom','Separator')){if($images[$kind] -and $images[$kind].Width -ne $width){throw "popup2 $kind artwork width differs from the entry image; mixed-width composition is not implemented."}}
        if($images.Selected.Height -ne $row){throw 'popup2 selected and normal rows have different heights.'}
        $left=Get-AdapterInteger $c 'PopupBorderLeft' 0 0 ($width-1)
        $right=Get-AdapterInteger $c 'PopupBorderRight' 0 0 ($width-1)
        if($left+$right -ge $width){throw 'Popup horizontal borders leave no stretchable center.'}
        $min=Get-AdapterInteger $c 'PopupMinWidth' $width $width 4096
        $max=Get-AdapterInteger $c 'PopupMaxWidth' $min $min 8192
        $font=Get-AdapterFont $c 'PopupFontFace'
        $fontSize=Get-AdapterInteger $c 'PopupFontHeight' 11 5 72
        $entryFontSize=Get-AdapterInteger $c 'PopupEntryFontHeight' $fontSize 5 72
        $normalColor=Get-AdapterColor $c 'PopupEntryColor' '000000'
        $selectedColor=Get-AdapterColor $c 'PopupSelEntryColor' 'FFFFFF'
        $offset=Get-AdapterInteger $c 'PopupTextOffset' 10 0 ($min-1)
        $declaredRow=Get-AdapterInteger $c 'PopupSubmenuHeight' $row 1 512
        $declaredTop=Get-AdapterInteger $c 'PopupTitleHeight' $top 1 512
        if($declaredRow -ne $row -or $declaredTop -ne $top){throw 'popup2 explicit row/header height differs from artwork; resampling that layout is not implemented.'}
        $arrowWidth=[Math]::Max($(if($images.Arrow){$images.Arrow.Width}else{0}),$(if($images.SelectedArrow){$images.SelectedArrow.Width}else{0}))
        $c.Notes.Add('Image-backed popup2 appearance fragment. Menu content and supported actions are emitted separately; title text, icons, timing and placement remain unhandled.')
        $c.Notes.Add('Absent border/width/font settings use documented adapter defaults shown in coverage. Arrow inset is 4 source pixels; no theme-specific positioning is used.')
        foreach($kind in @('Frame','Normal','Selected','Separator','Folder','FolderSelected')){
            $height=if($kind -eq 'Frame'){$top+$row+$bottom}elseif($kind -eq 'Separator' -and $images.Separator){$images.Separator.Height}else{$row}
            $bitmap=if($kind -eq 'Frame'){
                # Round each segment once, matching the emitted physical-pixel edges.
                # Scaling the complete frame can move a title/footer boundary by a pixel.
                New-AdapterBitmap ([int][Math]::Round($width*$s)) ([int][Math]::Round($top*$s)+[int][Math]::Round($row*$s)+[int][Math]::Round($bottom*$s))
            }else{New-AdapterBitmap $width $height}
            try{
                if($kind -eq 'Frame'){
                    $offsetY=0
                    foreach($segment in @('Title','Normal','Bottom')){
                        $part=Resize-AdapterBitmap $images[$segment] $s
                        try{Copy-AdapterPixels $bitmap $part 0 $offsetY;$offsetY+=$part.Height}finally{$part.Dispose()}
                    }
                }else{
                    $src=if($kind -in @('Selected','FolderSelected')){$images.Selected}elseif($kind -eq 'Separator' -and $images.Separator){$images.Separator}else{$images.Normal}
                    Copy-AdapterPixels $bitmap $src 0 0
                    if($kind -like 'Folder*'){
                        $arrow=if($kind -eq 'FolderSelected' -and $images.SelectedArrow){$images.SelectedArrow}else{$images.Arrow}
                        if($arrow){
                            if($arrow.Width+4 -ge $width -or $arrow.Height -gt $row){throw 'Popup arrow does not fit inside the menu row.'}
                            $ax=$width-$arrow.Width-4;$ay=[int][Math]::Floor(($row-$arrow.Height)/2)
                            for($y=0;$y -lt $arrow.Height;$y++){for($x=0;$x -lt $arrow.Width;$x++){
                                $pixel=$arrow.GetPixel($x,$y)
                                Merge-AdapterPixel $bitmap ($ax+$x) ($ay+$y) $pixel
                            }}
                        }
                    }
                }
                $target=Join-Path $c.Directory ($kind+'.png');Save-AdapterBitmap $bitmap $target $(if($kind -eq 'Frame'){1}else{$s});$generated[$kind]=$target
            }finally{$bitmap.Dispose()}
        }
        $values=[ordered]@{
            nPopupWidth=[int][Math]::Round($min*$s);nPopupMaxWidth=[int][Math]::Round($max*$s);
            nPopupPaddingLeft=0;nPopupPaddingRight=0;nPopupPaddingTop=[int][Math]::Round($top*$s);nPopupPaddingBottom=[int][Math]::Round($bottom*$s);nPopupItemSpacing=0;
            nPopupNoIcons='true';nPopupBrushType='Image';nPopupImage=(Quote-AdapterValue $generated.Frame);nPopupImageScalingMode='Edges';
            nPopupImageEdgesLeft=[int][Math]::Round($left*$s);nPopupImageEdgesRight=[int][Math]::Round($right*$s);nPopupImageEdgesTop=[int][Math]::Round($top*$s);nPopupImageEdgesBottom=[int][Math]::Round($bottom*$s);
            nPopupConfineToMonitor='true';nPopupConfineToWorkArea='true'
        }
        foreach($item in @('Item','FolderItem','InfoItem','SeparatorItem')){
            $p='nPopup'+$item
            $height=if($item -eq 'SeparatorItem' -and $images.Separator){$images.Separator.Height}else{$row}
            $values[$p+'Height']=[int][Math]::Round($height*$s);$values[$p+'Font']=$font;$values[$p+'FontSize']=[int][Math]::Round($entryFontSize*$s)
            $values[$p+'TextAlign']='Left';$values[$p+'TextVerticalAlign']='Middle';$values[$p+'TextOffsetLeft']=[int][Math]::Round($offset*$s)
            $values[$p+'TextOffsetRight']=[int][Math]::Round(($arrowWidth+8)*$s)
            $values[$p+'TextOffsetTop']=0;$values[$p+'TextOffsetBottom']=0
            foreach($state in @('','Hover','Open')){
                $key=$p+$state
                $kind=if($item -eq 'SeparatorItem'){'Separator'}elseif($item -eq 'FolderItem'){if($state){'FolderSelected'}else{'Folder'}}elseif($state){'Selected'}else{'Normal'}
                $values[$key+'BrushType']='Image';$values[$key+'Image']=Quote-AdapterValue $generated[$kind];$values[$key+'ImageScalingMode']='Edges'
                # Keep composed arrows intact even when popup2 specifies no right border.
                $edge=if($item -eq 'FolderItem' -and $arrowWidth){[Math]::Max($right,$arrowWidth+8)}else{$right}
                if($left+$edge -ge $width){throw 'Popup borders and arrow exceed row width.'}
                $values[$key+'ImageEdgesLeft']=[int][Math]::Round($left*$s);$values[$key+'ImageEdgesRight']=[int][Math]::Round($edge*$s)
                $values[$key+'ImageEdgesTop']=0;$values[$key+'ImageEdgesBottom']=0
                $values[$key+'FontColor']='#FF'+$(if($state){$selectedColor}else{$normalColor})
            }
        }
        $rc=Join-Path $c.Directory 'popup.rc';Write-AdapterRC $values $rc 'popup2 appearance translated to nPopup'
        return [pscustomobject]@{Config=$rc;Settings=$values;Images=$generated;Metrics=[pscustomobject]@{Width=$width;Row=$row;Top=$top;Bottom=$bottom}}
    }finally{foreach($image in $images.Values){if($image){$image.Dispose()}}}
}
function Convert-Taskbar3Component($Context) {
    $c=$Context;$images=@{};$generated=@{}
    try{
        $images.Background=Open-AdapterImage $c 'TaskbarSkin' $true
        foreach($state in @('Normal','Active','Minimized')){
            foreach($part in @('Left','Center','Right')){$images[$state+$part]=Open-AdapterImage $c ('Taskbar'+$state+'Skin'+$part) ($state -eq 'Normal')}
        }
        $normalHeight=$images.NormalCenter.Height
        foreach($state in @('Normal','Active','Minimized')){
            $present=@(@('Left','Center','Right') | Where-Object {$images[$state+$_]})
            if($present.Count -gt 0 -and $present.Count -ne 3){throw "Taskbar $state artwork has an incomplete left/center/right triplet."}
            if($present.Count -eq 0){$c.Notes.Add("$state has no separate artwork; it inherits Normal.");continue}
            foreach($part in @('Left','Center','Right')){if($images[$state+$part].Height -ne $normalHeight){throw 'Taskbar slices have different heights.'}}
            $w=$images[$state+'Left'].Width+$images[$state+'Center'].Width+$images[$state+'Right'].Width
            $bitmap=New-AdapterBitmap $w $normalHeight
            try{
                $x=0;foreach($part in @('Left','Center','Right')){Copy-AdapterPixels $bitmap $images[$state+$part] $x 0;$x+=$images[$state+$part].Width}
                $target=Join-Path $c.Directory ($state+'.png');Save-AdapterBitmap $bitmap $target;$generated[$state]=$target
            }finally{$bitmap.Dispose()}
        }
        $background=Join-Path $c.Directory 'Background.png';Save-AdapterBitmap $images.Background $background;$generated.Background=$background
        $border=@(0,0,0,0)
        if($c.Settings.ContainsKey('TaskbarBorder')){
            $raw=$c.Settings['TaskbarBorder'].Value.Trim('"');$tokens=$raw -split '\s+'
            if($tokens.Count -ne 4 -or @($tokens | Where-Object {$_ -notmatch '^\d+$' -or [double]$_ -gt 128}).Count){throw 'TaskbarBorder requires four nonnegative bounded integers.'}
            $null=Get-AdapterValue $c 'TaskbarBorder';$border=@($tokens | ForEach-Object {[int]$_})
            $c.Notes.Add('TaskbarBorder is interpreted as left, top, right, bottom in this adapter subset.')
        }
        $height=Get-AdapterInteger $c 'TaskbarHeight' ([Math]::Max($images.Background.Height,$normalHeight+$border[1]+$border[3])) 8 512
        $width=Get-AdapterInteger $c 'TaskbarWidth' $c.Plan.Display.Width 32 32768
        $x=Get-AdapterInteger $c 'TaskbarX' 0 -32768 32768;$y=Get-AdapterInteger $c 'TaskbarY' 0 -32768 32768
        $font=Get-AdapterFont $c 'TaskbarNormalFontFace'
        $fontSize=Get-AdapterInteger $c 'TaskbarNormalFontHeight' 11 5 72
        $color=Get-AdapterColor $c 'TaskbarNormalFontColor' 'FFFFFF'
        if($normalHeight+$border[1]+$border[3] -gt $height){throw 'Taskbar button and borders exceed bar height.'}
        $c.Notes.Add('Absent bar dimensions are inferred from artwork and display width. Legacy numeric coordinates become DIP; a missing width becomes 100%. Button maximum width is the adapter default 240 DIP.')
        $c.Notes.Add('Taskbar3 skin/typography subset only. Icon placement (5 DIP inset, centered 16 DIP icon) and label offsets are adapter defaults. Click behavior and legacy shift settings are not translated.')
        $values=[ordered]@{
            '*nTaskbar'='Taskbar';TaskbarX=$(if($x -lt 0){'100%-'+(-$x)+'dip'}else{[string]$x+'dip'});TaskbarY=$(if($y -lt 0){'100%-'+(-$y)+'dip'}else{[string]$y+'dip'});
            TaskbarWidth=$(if($c.Settings.ContainsKey('TaskbarWidth')){[string]$width+'dip'}else{'100%'});TaskbarHeight=([string]$height+'dip');
            TaskbarColor='0x00000000';TaskbarImage=(Quote-AdapterValue $background);
            TaskbarPaddingLeft=([string]$border[0]+'dip');TaskbarPaddingTop=([string]$border[1]+'dip');TaskbarPaddingRight=([string]$border[2]+'dip');TaskbarPaddingBottom=([string]$border[3]+'dip');
            TaskbarColumnSpacing='0dip';TaskbarRowSpacing='0dip';TaskbarButtonWidth='180dip';TaskbarButtonMaxWidth='240dip';TaskbarButtonHeight=([string]$normalHeight+'dip');
            TaskbarButtonIconSize='16dip';TaskbarButtonIconX='5dip';TaskbarButtonIconY='50%-8dip';TaskbarButtonTextOffsetLeft='27dip';TaskbarButtonTextOffsetRight='12dip';
            TaskbarButtonTextOffsetTop='0';TaskbarButtonTextOffsetBottom='0';TaskbarButtonFont=$font;TaskbarButtonFontSize=([string]$fontSize+'dip');
            TaskbarButtonFontWeight=400;TaskbarButtonFontStyle='normal';TaskbarButtonTextColor=('0xFF'+$color);TaskbarButtonTextShadowColor='0x00000000';
            TaskbarButtonTextAlign='left';TaskbarButtonVerticalAlign='center';TaskbarButtonTextEllipsis='true'
        }
        foreach($state in @('Normal','Active','Minimized')){
            $targetState=if($state -eq 'Normal'){''}else{$state}
            $p='TaskbarButton'+$targetState;$values[$p+'Color']='0x00000000'
            $artState=if($generated.ContainsKey($state)){$state}else{'Normal'}
            $values[$p+'Image']=Quote-AdapterValue $generated[$artState]
            $values[$p+'ImageLeftEdge']=$images[$artState+'Left'].Width;$values[$p+'ImageRightEdge']=$images[$artState+'Right'].Width
            $values[$p+'ImageTopEdge']=0;$values[$p+'ImageBottomEdge']=0
            if($state -ne 'Normal'){
                $values[$p+'TextColor']='0xFF'+(Get-AdapterColor $c ('Taskbar'+$state+'FontColor') $color)
            }
            # No invented hover appearance. Use the same source state artwork.
            $hp=$p+'Hover';$values[$hp+'Color']='0x00000000';$values[$hp+'Image']=$values[$p+'Image'];$values[$hp+'ImageLeftEdge']=$values[$p+'ImageLeftEdge'];$values[$hp+'ImageRightEdge']=$values[$p+'ImageRightEdge']
        }
        $rc=Join-Path $c.Directory 'taskbar.rc';Write-AdapterRC $values $rc 'taskbar3 skin and typography translated to nTask Rewrite'
        return [pscustomobject]@{Config=$rc;Settings=$values;Images=$generated;Metrics=[pscustomobject]@{Width=$width;Height=$height;ButtonHeight=$normalHeight}}
    }finally{foreach($image in $images.Values){if($image){$image.Dispose()}}}
}
function Convert-LsBoxComponent($Context) {
    $layout=Convert-ThemeBoxLayout $Context.Plan $Context.Import $Context.Directory
    $layout=Bind-ThemeBoxChildren $Context.Plan $Context.Import $layout $Context.Directory $Context.Runtime
    $lines=@('; Floating frames with supported native child bindings.')
    foreach($box in $layout.Boxes){$lines+='Include '+(Quote-AdapterValue $box.Config)}
    $config=Join-Path $Context.Directory 'frames.rc';[IO.File]::WriteAllText($config,($lines -join "`r`n")+"`r`n")
    $Context.Notes.Add('LSBox frames support tray, clock/Run and image-control child bindings. See each child for coverage; dragging and saved positions remain unimplemented.')
    return [pscustomobject]@{Config=$config;Layout=$layout}
}
function Build-SuiteThemeComponents([string]$Library,[string]$Id,[string]$Entry,[string]$Runtime,[int]$Width=1920,[int]$Height=1080,[int]$Dpi=96) {
    $plan=Get-SuiteThemePlan $Library $Id $Entry $Runtime $Width $Height $Dpi
    $import=Read-SuiteThemeImport $Library $Id
    $build=Get-ThemeContainedPath $import.Directory ('builds/b-'+[guid]::NewGuid().ToString('N').Substring(0,12))
    New-Item -ItemType Directory -Path $build -Force | Out-Null
    $components=[Collections.Generic.List[object]]::new()
    $registry=Get-SuiteAdapterCatalog
    $families=@($plan.Dependencies | Where-Object {$_.Use -eq 'load' -and $_.State -eq 'active'} | Select-Object -ExpandProperty Family -Unique)
    foreach($family in $families){
        if(-not $registry.ContainsKey($family)){continue}
        $contract=$registry[$family];$directory=Join-Path $build $family;New-Item -ItemType Directory -Path $directory | Out-Null
        $context=New-ThemeAdapterContext $plan $import $family $directory;$output=$null;$errorText=''
        $context | Add-Member -NotePropertyName Runtime -NotePropertyValue $Runtime
        try{
            $requests=@($plan.Dependencies | Where-Object {$_.Family -eq $family -and $_.Use -eq 'load' -and $_.State -eq 'active'})
            if(@($requests | Where-Object {$contract.Versions -notcontains $_.Version}).Count){throw 'Requested module version is outside this adapter subset.'}
            if(@($requests | Where-Object {$_.Version -eq ''}).Count){$context.Notes.Add('Original module version is unspecified; generated settings are an appearance preview, not a version-compatibility claim.')}
            $output=& $contract.Function $context
        }catch{$errorText=$_.Exception.Message;foreach($record in $context.Coverage){if($record.Status -eq 'translated'){$record.Status='read-before-error'}}}
        Complete-AdapterCoverage $context $contract.Prefix
        if($family -eq 'lsbox' -and $output){
            foreach($coverage in $context.Coverage | Where-Object Key -eq '*LsBoxCreate'){
                $mapped=$output.Layout.Coverage | Where-Object {$_.File -eq $coverage.File -and $_.Line -eq $coverage.Line} | Select-Object -First 1
                if($mapped){$coverage.Status=$mapped.Status}
            }
        }
        $component=[pscustomobject]@{Family=$family;AdapterVersion=$(if($family -eq 'lsbox'){3}else{2});Status=$(if($output){'generated-partial'}else{'blocked'});CanActivate=$false;Error=$errorText;Output=$output;Coverage=@($context.Coverage.ToArray());Notes=@($context.Notes.ToArray());SourceAssets=@($context.Assets.ToArray())}
        $components.Add($component)
    }
    $menu=$null
    $popupRequests=@($plan.Dependencies | Where-Object {$_.Family -eq 'popup2' -and $_.Use -eq 'load' -and $_.State -eq 'active'})
    if($popupRequests.Count -and -not @($popupRequests | Where-Object {$registry.popup2.Versions -notcontains $_.Version}).Count){
        try{
            $containers=@($components | Where-Object {$_.Family -eq 'lsbox' -and $_.Output} | ForEach-Object {$_.Output.Layout.Boxes})
            $menuDir=Join-Path $build 'menu';New-Item -ItemType Directory -Path $menuDir | Out-Null
            $menu=Convert-ThemePopupMenu $plan $Runtime $menuDir $containers
            foreach($component in $components | Where-Object Family -eq popup2){
                foreach($coverage in $component.Coverage | Where-Object Key -eq '*Popup'){
                    $translated=$menu.Coverage | Where-Object {$_.File -eq $coverage.File -and $_.Line -eq $coverage.Line} | Select-Object -First 1
                    if($translated){$coverage.Status=$translated.Status}
                }
            }
        }catch{$menu=[pscustomobject]@{Error=$_.Exception.Message;Config='';Menus=@();Coverage=@();CanActivate=$false}}
    }
    # Resolve the authored !Popup only when the generated root is unambiguous.
    foreach($component in $components | Where-Object {$_.Family -eq 'shortcut2' -and $_.Output}){
        foreach($surface in $component.Output.Surfaces | Where-Object ActionSource -eq '!Popup'){
            if($menu -and $menu.Menus.Count -eq 1){
                $surface.Settings['*'+$surface.Prefix+'On']=Get-ThemeSurfaceMenuAction $surface $menu.Menus[0].Bang
                $surface.ActionNote='Opens the generated root menu below this button.'
                $surface.ActionsReady=$true
                Write-AdapterRC $surface.Settings $surface.Config 'Generated shortcut with translated root-menu action.'
            }
        }
    }
    $result=[pscustomobject]@{Schema=2;ThemeId=$Id;Entry=$Entry;Display=$plan.Display;BuildDirectory=$build;CanActivate=$false;Components=@($components.ToArray());Menu=$menu;ModuleSupport=$plan.ModuleSupport;RemainingModules=@($families | Where-Object {-not $registry.ContainsKey($_)});SourceArchiveSha256=$import.Sha256}
    [IO.File]::WriteAllText((Join-Path $build 'components.json'),($result | ConvertTo-Json -Depth 100))
    [IO.File]::WriteAllText((Join-Path $build 'components.txt'),(Format-SuiteThemeComponents $result))
    return $result
}
function Format-SuiteThemeComponents($Result) {
    $lines=[Collections.Generic.List[string]]::new();$lines.Add('Generated module components — partial translation')
    $lines.Add('These are reviewable component fragments. Original-theme activation remains unavailable.')
    if($Result.PSObject.Properties['ModuleSupport']){$lines.Add((Format-SuiteModuleSupport $Result.ModuleSupport))}
    foreach($c in $Result.Components){
        $lines.Add('');$lines.Add($c.Family+': '+$c.Status)
        if($c.Error){$lines.Add('  '+$c.Error)}
        if($c.Output){$lines.Add('  Settings: '+$c.Output.Config)}
        if($c.Output -and $c.Output.PSObject.Properties['Records']){foreach($record in $c.Output.Records){$lines.Add(('  [{0}] {1}: {2}' -f $record.Status,$record.Key,$record.Reason))}}
        if($c.Family -eq 'lsbox' -and $c.Output){
            foreach($box in $c.Output.Layout.Boxes){
                $r=$box.Rectangle;$bound=@($box.Children | Where-Object Status -eq 'bound-partial').Count
                $lines.Add(('  Floating {0}: {1},{2}, {3} x {4}; {5}/{6} child bindings generated.' -f $box.Name,$r.X,$r.Y,$r.Width,$r.Height,$bound,$box.Children.Count))
                foreach($child in $box.Children){$lines.Add(('    [{0}] {1}: {2}' -f $child.Status,$child.Family,$child.Reason))}
            }
            foreach($issue in $c.Output.Layout.Coverage | Where-Object Status -eq blocked){$lines.Add(('  [blocked] {0}:{1}: {2}' -f $issue.File,$issue.Line,$issue.Reason))}
        }
        foreach($note in $c.Notes){$lines.Add('  '+$note)}
        foreach($entry in $c.Coverage | Where-Object {$_.Status -in @('unhandled','deferred-action')}){$lines.Add(('  [{0}] {1} ({2}:{3})' -f $entry.Status,$entry.Key,$entry.File,$entry.Line))}
    }
    if($Result.Menu){
        $lines.Add('');$lines.Add('Menu structure and actions: '+$Result.Menu.Menus.Count+' menus generated.')
        if($Result.Menu.Config){$lines.Add('  Settings: '+$Result.Menu.Config)}
        if($Result.Menu.PSObject.Properties['Error']){$lines.Add('  '+$Result.Menu.Error)}
        foreach($entry in $Result.Menu.Coverage | Where-Object {$_.Status -in @('unhandled','deferred')}){$lines.Add(('  [{0}] {1}:{2}: {3}' -f $entry.Status,$entry.File,$entry.Line,$entry.Reason))}
    }
    $lines.Add('');$lines.Add('Modules without adapters: '+($Result.RemainingModules -join ', '));$lines.Add('Output folder: '+$Result.BuildDirectory)
    return $lines -join "`r`n"
}
