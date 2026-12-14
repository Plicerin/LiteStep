# Standalone legacy labels and Shortcut2 artwork. Source files remain immutable.
function Get-ThemeSurfaceScale($Display) {
    # Baked glyphs cannot be enlarged by 1.25 without uneven pixel rows/columns.
    # Keep the entire legacy surface coordinate system on the same integral grid.
    return [double][Math]::Max(1,[Math]::Floor($Display.Dpi/96.0))
}
function Test-ThemeHorizontalStrip($Bitmap) {
    if($Bitmap.Width -lt 8*$Bitmap.Height -or $Bitmap.Height -gt 64){return $false}
    for($y=0;$y -lt $Bitmap.Height;$y++){
        $first=$Bitmap.GetPixel(0,$y);$min=@($first.R,$first.G,$first.B);$max=@($first.R,$first.G,$first.B)
        for($x=0;$x -lt $Bitmap.Width;$x++){
            $p=$Bitmap.GetPixel($x,$y)
            if($p.A -ne 255 -or ($p.R -eq 255 -and $p.G -eq 0 -and $p.B -eq 255)){return $false}
            $rgb=@($p.R,$p.G,$p.B)
            for($i=0;$i -lt 3;$i++){
                $min[$i]=[Math]::Min($min[$i],$rgb[$i]);$max[$i]=[Math]::Max($max[$i],$rgb[$i])
                # Allow one level of bitmap quantization, never lettering or artwork.
                if($max[$i]-$min[$i] -gt 1){return $false}
            }
        }
    }
    return $true
}
function Get-ThemeSurfaceCoordinate([string]$Value,[int]$Extent,[double]$Scale) {
    if($Value -notmatch '^(-?\d{1,5})(c?)$'){throw "Unsupported desktop coordinate: $Value"}
    $offset=[int]$Matches[1];$center=$Matches[2] -eq 'c'
    $origin=if($center){$Extent/2.0}elseif($offset -lt 0){$Extent}else{0}
    return [int][Math]::Round($origin+$offset*$Scale)
}
function New-ThemeSurfaceSettings($Context,[string]$Prefix,[string]$Module,[string]$X,[string]$Y,[int]$Width,[int]$Height) {
    $d=$Context.Plan.Display;$s=Get-ThemeSurfaceScale $d
    if($Width -lt 1 -or $Height -lt 1 -or $Width -gt 8192 -or $Height -gt 8192){throw 'Unsupported surface size.'}
    $px=Get-ThemeSurfaceCoordinate $X $d.Width $s;$py=Get-ThemeSurfaceCoordinate $Y $d.Height $s
    $w=[int][Math]::Round($Width*$s);$h=[int][Math]::Round($Height*$s)
    if($px+$w -le 0 -or $py+$h -le 0 -or $px -ge $d.Width -or $py -ge $d.Height){throw 'Surface is outside the selected screen.'}
    $v=[ordered]@{};$v['*'+$Module]=$Prefix
    foreach($pair in @(@('X',$px),@('Y',$py),@('Width',$w),@('Height',$h),@('Text','""'),@('Color','#00000000'),@('AlwaysOnTop','false'))){$v[$Prefix+$pair[0]]=$pair[1]}
    return $v
}
function Save-ThemeSurface($Context,[string]$Prefix,$Values,[string]$Module,[string]$Source,[string]$Action='',[string]$Reason='') {
    $path=Join-Path $Context.Directory ($Prefix+'.rc');Write-AdapterRC $Values $path 'Generated standalone legacy surface.'
    return [pscustomobject]@{Name=$Source;Prefix=$Prefix;ActionsReady=$true;Config=$path;Settings=$Values;RequiredModules=@($Module);RequiredServices=@();Children=@();ActionSource=$Action;ActionNote=$Reason}
}
function Get-ThemeSurfaceMenuAction($Surface,[string]$Bang) {
    if($Bang -notmatch '^!(OriginalPopup|ThemeMenu[0-9]+)$'){throw 'Unsupported surface menu target.'}
    $p=$Surface.Prefix;$v=$Surface.Settings
    # nPopup interprets a point as a 2px rectangle, positioning at x+1,y-1.
    # Use the button's lower left corner, independent of previous desktop clicks.
    $x=[int]$v[$p+'X']-1;$y=[int]$v[$p+'Y']+[int]$v[$p+'Height']+1
    return ('LeftClickUp None '+$Bang+' '+$x+' '+$y)
}
function Convert-Shortcut2Surfaces($Context) {
    $c=$Context;$surfaces=[Collections.Generic.List[object]]::new();$records=[Collections.Generic.List[object]]::new();$index=0
    $entries=@($c.Plan.Configuration | Where-Object {$_.Key -eq '*Shortcut' -and $_.State -eq 'active'})
    if($entries.Count -gt 256){throw 'Too many desktop shortcuts.'}
    # Noninteractive decoration is created first, below clickable controls.
    $entries=@($entries | Sort-Object @{Expression={if($_.Value -match '(?i)(?:!none|\.none)\s*$'){0}else{1}}},Line)
    foreach($e in $entries){
        $index++;$images=@{};$p='ThemeShortcut'+$index
        $record=[pscustomobject]@{Key=$e.Key;File=$e.File;Line=$e.Line;Status='unhandled';Reason=''};$records.Add($record)
        try{
            $t=Split-ThemeTokens $e.Value
            if($t.Count -lt 7){throw 'Incomplete Shortcut2 declaration.'}
            $action=$e.Value.Substring($t[6].Start).Trim()
            # Optional empty working directory before a no-op is used by decoration.
            if($action -match '^(?i)\.none\s+!none$'){$action='!None'}
            if($action -eq '.none'){$action='!None'}
            $translated=Convert-ThemeAction $action $c.Runtime
            if($translated.Status -ne 'translated' -and $action -ne '!Popup'){
                $record.Status='unavailable';$record.Reason='Control omitted: '+$translated.Reason;continue
            }
            foreach($state in @(@('',3),@('Hover',4),@('Pressed',5))){
                $key='Shortcut'+$index+$state[0]+'Image';$value=$t[$state[1]].Value
                $c.Settings[$key]=[pscustomobject]@{Value=$value;FirstValue=$value;File=$e.File;Line=$e.Line}
                $images[$state[0]]=Open-AdapterImage $c $key ($state[0] -eq '')
            }
            $normal=$images[''];$v=New-ThemeSurfaceSettings $c $p 'nLabel' $t[1].Value $t[2].Value $normal.Width $normal.Height
            foreach($state in @('','Hover','Pressed')){
                # Missing state artwork inherits the normal bitmap; never erase a button on hover.
                $b=if($images[$state]){$images[$state]}else{$normal}
                if($b.Width -ne $normal.Width -or $b.Height -ne $normal.Height){throw 'Shortcut state image dimensions differ.'}
                $path=Join-Path $c.Directory ($p+$state+'.png');Save-AdapterBitmap $b $path (Get-ThemeSurfaceScale $c.Plan.Display)
                $v[$p+$state+'BrushType']='Image';$v[$p+$state+'Image']=Quote-AdapterValue $path;$v[$p+$state+'ImageScalingMode']='Center'
            }
            if($translated.Status -eq 'translated' -and $translated.Kind -eq 'command'){$v['*'+$p+'On']='LeftClickUp None '+$translated.Command}
            $note=if($translated.Status -eq 'translated'){$translated.Reason}else{'Artwork only; click unavailable: '+$translated.Reason}
            $surface=Save-ThemeSurface $c $p $v 'nLabel-0.7.dll' $t[0].Value $action $note
            $surface.ActionsReady=$translated.Status -eq 'translated'
            $surface.RequiredServices=@($translated.RequiredServices)
            $surface | Add-Member Authored ([pscustomobject]@{X=$t[1].Value;Y=$t[2].Value;Width=$normal.Width;Height=$normal.Height})
            $surface | Add-Member HorizontalStrip ($action -eq '!None' -and (Test-ThemeHorizontalStrip $normal))
            $surfaces.Add($surface)
            $record.Status='generated-partial';$record.Reason=$note
        }catch{$record.Reason=$_.Exception.Message}finally{foreach($b in $images.Values){if($b){$b.Dispose()}}}
    }
    # A plain band adjoining a left cap and an edge-anchored right cap can tile
    # under both. Extend only that verified plain image, never the detailed caps.
    $bands=[Collections.Generic.List[object]]::new()
    foreach($surface in $surfaces | Where-Object HorizontalStrip){
        $p=$surface.Prefix;$v=$surface.Settings;$x=$v[$p+'X'];$y=$v[$p+'Y'];$h=$v[$p+'Height']
        if($surface.Authored.X -notmatch '^\d+$' -or $x -le 0 -or $y -ne 0){continue}
        $left=@($surfaces | Where-Object {$_.ActionSource -eq '!None' -and $_.Authored.X -eq '0' -and $_.Settings[$_.Prefix+'Y'] -eq 0 -and $_.Settings[$_.Prefix+'Width'] -eq $x})
        $right=@($surfaces | Where-Object {$_.ActionSource -eq '!None' -and $_.Authored.X -match '^-\d+$' -and $_.Settings[$_.Prefix+'Y'] -ge 0 -and $_.Settings[$_.Prefix+'Y'] -lt $h -and $_.Settings[$_.Prefix+'X']+$_.Settings[$_.Prefix+'Width'] -eq $c.Plan.Display.Width})
        if($left.Count -ne 1 -or $right.Count -ne 1){continue}
        $v[$p+'Width']=$c.Plan.Display.Width-$x
        foreach($state in @('','Hover','Pressed')){$v[$p+$state+'ImageScalingMode']='Tile'}
        $surface.ActionNote='Plain connecting band tiled to the screen edge behind the authored caps.'
        Write-AdapterRC $v $surface.Config $surface.ActionNote
        $bands.Add($surface)
    }
    $ordered=[Collections.Generic.List[object]]::new()
    foreach($band in $bands){$ordered.Add($band)}
    foreach($surface in $surfaces){if(-not $bands.Contains($surface)){$ordered.Add($surface)}}
    $c.Notes.Add('Legacy desktop artwork and labels share an integer pixel scale; fractional Windows DPI does not stretch baked lettering. Verified plain connecting bands tile behind their edge caps.')
    return Complete-ThemeSurfaces $c $ordered $records
}
function Convert-LegacyLabelText([string]$Text) {
    # Deliberately bounded expression translation, never pass unknown expressions to nCore.
    $clock=$false
    $map=@{'ii'='%I';'hh'='%H';'nn'='%M';'ss'='%S';'dd'='%d';'mmmm'='%B';'mmm'='%b';'mm'='%m';'yyyy'='%Y';'yy'='%y'}
    $matches=[regex]::Matches($Text,"(?i)\[(time|date)\('([^']*)'\)\]")
    foreach($m in $matches){
        $format=$m.Groups[2].Value;$out='';$pos=0
        while($pos -lt $format.Length){
            $token=[regex]::Match($format.Substring($pos),'^(?i)(yyyy|mmmm|mmm|ii|hh|nn|ss|dd|mm|yy)')
            if($token.Success){$out+=$map[$token.Value.ToLowerInvariant()];$pos+=$token.Length}
            elseif($format[$pos] -match '[ .:/-]'){$out+=$format[$pos];$pos++}
            else{throw 'Unsupported legacy date/time format.'}
        }
        $converted=(Convert-ThemeClockText $out).Trim('"');$Text=$Text.Replace($m.Value,$converted);$clock=$true
    }
    $Text=$Text.Replace('[username]',[Environment]::UserName)
    $remaining=[regex]::Replace($Text,"\[Time\('[^']*'\)\]",'')
    if($remaining -match '[\[\]$]'){return [pscustomobject]@{Text='';Clock=$false;Note='Dynamic label expression is unsupported.'}}
    return [pscustomobject]@{Text=$Text;Clock=$clock;Note=''}
}
function Convert-LabelSurfaces($Context) {
    $c=$Context;$surfaces=[Collections.Generic.List[object]]::new();$records=[Collections.Generic.List[object]]::new();$index=0
    $names=(Get-AdapterValue $c 'Labels' '') -split '[,\s]+' | Where-Object {$_}
    if(@($names).Count -gt 128){throw 'Too many desktop labels.'}
    foreach($name in $names){
        $index++;$p='ThemeText'+$index;$b=$null
        $record=[pscustomobject]@{Key=$name;File='';Line=0;Status='unhandled';Reason=''};$records.Add($record)
        try{
            if($name -notmatch '^[a-zA-Z][a-zA-Z0-9_]{0,63}$'){throw 'Unsupported label name.'}
            $text=Convert-LegacyLabelText (Get-AdapterValue $c ($name+'Text') '')
            if($text.Note){$record.Status='unavailable';$record.Reason='Label omitted: '+$text.Note;continue}
            $module=if($text.Clock){'nClock'}else{'nLabel'}
            $v=New-ThemeSurfaceSettings $c $p $module (Get-AdapterValue $c ($name+'X') '0') (Get-AdapterValue $c ($name+'Y') '0') (Get-AdapterInteger $c ($name+'Width') 100 1 8192) (Get-AdapterInteger $c ($name+'Height') 20 1 8192)
            $v[$p+'Text']=Quote-AdapterValue $text.Text;$v[$p+'Font']=Get-AdapterFont $c ($name+'Font')
            $v[$p+'FontSize']=[int][Math]::Round((Get-AdapterInteger $c ($name+'FontHeight') 10 5 72)*(Get-ThemeSurfaceScale $c.Plan.Display))
            $v[$p+'FontColor']='#FF'+(Get-AdapterColor $c ($name+'FontColor') 'FFFFFF')
            $align=Get-AdapterValue $c ($name+'Justify') 'left';if($align -notin @('left','center','right')){throw 'Unsupported label alignment.'}
            $v[$p+'TextAlign']=$align;$v[$p+'TextVerticalAlign']='Middle'
            $b=Open-AdapterImage $c ($name+'Image')
            if($b){$path=Join-Path $c.Directory ($p+'.png');Save-AdapterBitmap $b $path (Get-ThemeSurfaceScale $c.Plan.Display);$v[$p+'BrushType']='Image';$v[$p+'Image']=Quote-AdapterValue $path;$v[$p+'ImageScalingMode']=$(if(Test-ThemeHorizontalStrip $b){'Tile'}else{'Center'})}
            if($text.Clock){$v[$p+'UpdateRate']=1000;foreach($hand in @('Hour','Minute','Second')){$v[$p+$hand+'HandLength']=0;$v[$p+$hand+'HandColor']='#00000000'}}
            $surfaces.Add((Save-ThemeSurface $c $p $v ($module+'-0.7.dll') $name '' $text.Note));$record.Status='generated-partial';$record.Reason=$text.Note
            Complete-AdapterCoverage $c $name
        }catch{$record.Reason=$_.Exception.Message}finally{if($b){$b.Dispose()}}
    }
    return Complete-ThemeSurfaces $c $surfaces $records
}
function Complete-ThemeSurfaces($Context,$Surfaces,$Records) {
    $config=Join-Path $Context.Directory 'surfaces.rc'
    $lines=@('; Standalone surfaces, source coordinates and original artwork.')
    foreach($surface in $Surfaces){$lines+='Include '+(Quote-AdapterValue $surface.Config)}
    [IO.File]::WriteAllText($config,($lines -join "`r`n")+"`r`n")
    $Context.Notes.Add('Partial desktop surfaces. Unmapped actions and dynamic expressions are reported; original programs, startup commands and virtual desktops are not executed.')
    return [pscustomobject]@{Config=$config;Surfaces=@($Surfaces.ToArray());Records=@($Records.ToArray())}
}
function ConvertTo-SuiteThemeSurfaces([string]$TaskbarText,[string]$ModuleText,[string]$Root,[int]$Dpi) {
    # Presets can opt into source-backed surfaces. The same adapters power Theme library.
    $ModuleText=[regex]::Replace($ModuleText,'(?ms)^; BEGIN GENERATED SURFACES\r?\n.*?^; END GENERATED SURFACES\r?\n?','')
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewSurfaces' 'false'
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewSurfaceClock' 'false'
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewAudioMedia' 'false'
    if($ModuleText -notmatch '(?im)^\*nClock\s+PreviewClock\s*$'){$ModuleText+="`r`n*nClock PreviewClock`r`n"}
    if($ModuleText -notmatch '(?im)^\*nLabel\s+PreviewLabel\s*$'){$ModuleText+="`r`n*nLabel PreviewLabel`r`n"}
    $id=(Get-TaskbarRCValue $TaskbarText 'TaskbarSurfaceThemeId' '').Trim('"')
    if(-not $id){return $ModuleText}
    $library=Join-Path $Root 'theme-library'
    if(-not (Test-Path -LiteralPath (Join-Path $library $id))){return $ModuleText}
    $import=Read-SuiteThemeImport $library $id
    $size=Get-5impleScreenSize
    $build=Build-SuiteThemeComponents $library $id $import.Entries[0] $Root $size[0] $size[1] $Dpi
    [IO.File]::WriteAllText((Join-Path $Root 'active-theme-support.txt'),(Format-SuiteThemeComponents $build))
    $surfaces=@($build.Components | Where-Object {$_.Family -in @('shortcut2','label') -and $_.Output} | Sort-Object @{Expression={if($_.Family -eq 'shortcut2'){0}else{1}}} | ForEach-Object {$_.Output.Surfaces})
    $surfaces=@($surfaces | Where-Object {$_.ActionsReady -or $_.ActionSource -eq '!Popup'})
    $region=Get-TaskbarRCValue $TaskbarText 'TaskbarSurfaceRegion' 'all'
    if($region -eq 'top'){$surfaces=@($surfaces | Where-Object {$_.Settings[$_.Prefix+'Y'] -lt $size[1]/2})}
    elseif($region -ne 'all'){throw 'Unsupported surface region.'}
    $clock=(Get-TaskbarRCValue $ModuleText 'DesktopPreviewClock' 'false') -eq 'true'
    if(-not $clock){$surfaces=@($surfaces | Where-Object {$_.RequiredModules -notcontains 'nClock-0.7.dll'})}
    if(-not $surfaces.Count){return $ModuleText}
    $hasClock=@($surfaces | Where-Object {$_.RequiredModules -contains 'nClock-0.7.dll'}).Count -gt 0
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewSurfaces' 'true'
    $audio=@($surfaces.RequiredServices | Where-Object {$_ -in @('media-playback','audio-volume')}).Count -gt 0
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewAudioMedia' $audio.ToString().ToLowerInvariant()
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewSurfaceClock' $hasClock.ToString().ToLowerInvariant()
    if($hasClock){$ModuleText=[regex]::Replace($ModuleText,'(?im)^\*nClock\s+PreviewClock\s*\r?\n?','')}
    if((Get-TaskbarRCValue $ModuleText 'DesktopPreviewApplicationsButton' 'true') -eq 'false'){$ModuleText=[regex]::Replace($ModuleText,'(?im)^\*nLabel\s+PreviewLabel\s*\r?\n?','')}
    $lines=@('; BEGIN GENERATED SURFACES')
    foreach($surface in $surfaces){
        # The existing session already owns its menu; only the popup shortcut changes target.
        if($surface.ActionSource -eq '!Popup'){
            $surface.Settings['*'+$surface.Prefix+'On']=Get-ThemeSurfaceMenuAction $surface '!OriginalPopup'
            Write-AdapterRC $surface.Settings $surface.Config 'Source-backed surface using the active session menu.'
        }
        $lines+='Include '+(Quote-AdapterValue $surface.Config)
    }
    $lines+='; END GENERATED SURFACES'
    return $ModuleText+"`r`n"+($lines -join "`r`n")+"`r`n"
}
