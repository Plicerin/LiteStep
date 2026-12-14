# LSBox document intake and independent floating-container placement.
function Get-ThemeRectangle([int]$X,[int]$Y,[int]$Width,[int]$Height,$Display) {
    if($X -lt 0 -or $Y -lt 0){throw 'Negative LSBox anchoring is not defined by this adapter; position remains unhandled.'}
    if($Width -lt 1 -or $Height -lt 1 -or $Width -gt 8192 -or $Height -gt 8192){throw 'Unsupported container size.'}
    $s=$Display.Dpi/96.0;$w=[int][Math]::Round($Width*$s);$h=[int][Math]::Round($Height*$s)
    if($w -gt $Display.Width -or $h -gt $Display.Height){throw 'Container is larger than the selected display.'}
    $px=[int][Math]::Round($X*$s);$py=[int][Math]::Round($Y*$s)
    $cx=[Math]::Max(0,[Math]::Min($px,$Display.Width-$w));$cy=[Math]::Max(0,[Math]::Min($py,$Display.Height-$h))
    return [pscustomobject]@{X=$cx;Y=$cy;Width=$w;Height=$h;Clamped=($cx -ne $px -or $cy -ne $py)}
}
function Get-ThemeBoxFlag($Context,[string]$Key,[bool]$Default=$false) {
    if(-not $Context.Settings.ContainsKey($Key)){return $Default}
    $value=Get-AdapterValue $Context $Key
    if($value -in @('','true','on','yes','1')){return $true}
    if($value -in @('false','off','no','0')){return $false}
    throw "$Key must be a boolean flag."
}
function Convert-ThemeBoxLayout($Plan,$Import,[string]$Directory) {
    $boxes=[Collections.Generic.List[object]]::new();$records=[Collections.Generic.List[object]]::new();$documents=[Collections.Generic.List[object]]::new()
    $refs=@($Plan.Configuration | Where-Object Key -eq '*LsBoxCreate')
    if($refs.Count -gt 128){throw 'Too many LSBox declarations.'}
    $number=0
    foreach($ref in $refs){
        $record=[pscustomobject]@{File=$ref.File;Line=$ref.Line;Source=$ref.Value;Status=$ref.State;Reason=''};$records.Add($record)
        if($ref.State -ne 'active'){continue}
        $number++;$ctx=$null;$bitmap=$null
        try{
            $resolved=Resolve-ThemeArtwork $ref.FirstValue $Import.Source (Split-Path (Join-Path $Import.Source $Plan.Entry)) $ref.File ''
            if($resolved.Status -ne 'resolved'){throw ('Box file is '+$resolved.Status)}
            $path=Get-ThemeContainedPath $Import.Source $resolved.Paths[0]
            if([IO.Path]::GetExtension($path) -ne '.box'){throw 'LSBox creation must reference a .box document.'}
            $environment=[Collections.Generic.Dictionary[string,string]]::new([StringComparer]::OrdinalIgnoreCase)
            foreach($e in $Plan.Configuration){if($e.State -eq 'active' -and -not $e.Key.StartsWith('*') -and -not $environment.ContainsKey($e.Key) -and $e.Key -notlike 'LsBox*'){$environment[$e.Key]=[string]$e.FirstValue}}
            $environment['ResolutionX']=[string]$Plan.Display.Width;$environment['ResolutionY']=[string]$Plan.Display.Height
            $environment['WinNT']='true';$environment['Win9x']='false';$environment['Win64']='true'
            foreach($legacy in @('Win95','Win98','WinME','WinNT4','Win2000','WinXP','WinVista','Win7','Win8','Win81','Win2003','Win2008','Win2008R2','Win2012','Win2012R2')){$environment[$legacy]='false'}
            $reader=[LiteStepTheme.Reader]::new($Import.Source,(Join-Path $Import.Source $Plan.Entry),$environment);$parsed=$reader.Inspect($path)
            foreach($doc in $parsed.Documents){$documents.Add($doc)}
            # Unresolved includes/branches must not silently omit child modules.
            if(@($parsed.Issues | Where-Object {$_.Code -notin @('duplicate-setting','host-variable')}).Count){throw ('Box configuration has unresolved input: '+(($parsed.Issues | ForEach-Object {$_.Message}) -join '; '))}
            $boxDir=Join-Path $Directory ('box-'+$number);New-Item -ItemType Directory -Path $boxDir | Out-Null
            $boxPlan=[pscustomobject]@{Entry=$Plan.Entry;Display=$Plan.Display;Configuration=@($parsed.Entries)+@($Plan.Configuration | Where-Object {$_.Key -notlike 'LsBox*'})}
            $ctx=New-ThemeAdapterContext $boxPlan $Import 'lsbox' $boxDir
            $name=Get-AdapterValue $ctx 'LsBoxName' 'LsBox';if(-not $name -or $name.Length -gt 128){throw 'Invalid box name.'};$null=Quote-AdapterValue $name
            if(-not $ctx.Settings.ContainsKey('LsBoxBackground')){throw 'An explicit LSBox background is required by this appearance adapter.'}
            $bitmap=Open-AdapterImage $ctx 'LsBoxBackground' $true
            $w=Get-AdapterInteger $ctx 'LsBoxWidth' $bitmap.Width 1 8192;$h=Get-AdapterInteger $ctx 'LsBoxHeight' $bitmap.Height 1 8192
            $x=Get-AdapterInteger $ctx 'LsBoxX' 0 -32768 32768;$y=Get-AdapterInteger $ctx 'LsBoxY' 0 -32768 32768
            $rect=Get-ThemeRectangle $x $y $w $h $Plan.Display
            $hidden=Get-ThemeBoxFlag $ctx 'LsBoxStartHidden';$top=Get-ThemeBoxFlag $ctx 'LsBoxAlwaysOnTop'
            if($ctx.Settings.ContainsKey('LsBoxZOrder')){$order=Get-AdapterValue $ctx 'LsBoxZOrder';if($order -notin @('NORMAL','STAYONTOP')){throw 'Unsupported LSBox z-order.'};$top=$order -eq 'STAYONTOP'}
            $edges=@(0,0,0,0)
            if($ctx.Settings.ContainsKey('LsBoxBackgroundOffs')){
                $raw=$ctx.Settings['LsBoxBackgroundOffs'].Value.Trim('"');$parts=@(Split-ThemeTokens $raw)
                if($parts.Count -ne 4 -or @($parts | Where-Object {$_.Value -notmatch '^\d+$' -or [double]$_.Value -gt 8192}).Count){throw 'LSBox background offsets need four bounded integers.'}
                $edges=@($parts | ForEach-Object {[int]$_.Value});$null=Get-AdapterValue $ctx 'LsBoxBackgroundOffs'
                if($edges[0]+$edges[2] -ge $bitmap.Width -or $edges[1]+$edges[3] -ge $bitmap.Height){throw 'Background offsets leave no stretchable image center.'}
            }
            $s=$Plan.Display.Dpi/96.0;$art=Join-Path $boxDir 'Background.png';Save-AdapterBitmap $bitmap $art $s
            $prefix='ThemeBox'+$number
            $values=[ordered]@{'*nLabel'=$prefix}
            foreach($pair in @(@('X',$rect.X),@('Y',$rect.Y),@('Width',$rect.Width),@('Height',$rect.Height),@('AlwaysOnTop',$top.ToString().ToLowerInvariant()),@('Hidden',$hidden.ToString().ToLowerInvariant()),@('Text','""'),@('BrushType','Image'),@('Image',(Quote-AdapterValue $art)),@('ImageScalingMode','Edges'))){$values[$prefix+$pair[0]]=$pair[1]}
            for($i=0;$i -lt 4;$i++){$values[$prefix+'ImageEdges'+@('Left','Top','Right','Bottom')[$i]]=[int][Math]::Round($edges[$i]*$s)}
            $children=[Collections.Generic.List[object]]::new()
            foreach($entry in $parsed.Entries | Where-Object {$_.Key -in @('*WharfModule','*Shortcut')}){
                $child=[pscustomobject]@{Kind=$entry.Key;File=$entry.File;Line=$entry.Line;Source=$entry.Value;State=$entry.State;Status='unhandled';Reason='Child module/control has no runtime binding yet.';Local=$null;Screen=$null;Module='';Family='';Arguments=@();ActionSource='';SourceSize=$null}
                $children.Add($child);if($entry.State -ne 'active'){$child.Status=$entry.State;continue}
                try{
                    $t=Split-ThemeTokens $entry.Raw
                    $child.Arguments=@($t | ForEach-Object {$reader.Expand($_.Value)})
                    if($entry.Key -eq '*WharfModule'){
                        if($t.Count -lt 5){throw 'Incomplete WharfModule declaration.'}
                        $n=@();for($i=0;$i -lt 4;$i++){if($t[$i].Value -notmatch '^\d{1,5}$'){throw 'Unsupported child rectangle.'};$n+=[int]$t[$i].Value}
                        if($n[2] -lt 1 -or $n[3] -lt 1 -or $n[0]+$n[2] -gt $w -or $n[1]+$n[3] -gt $h){throw 'Wharf child does not fit inside its container.'}
                        $child.Module=$reader.Expand($t[4].Value)
                        # Host path placeholders identify legacy modules only; they are never loaded.
                        $identity=$child.Module -replace '(?i)^\$(LiteStepDir|ModulesDir)\$',''
                        $child.Family=([IO.Path]::GetFileName($identity) -replace '(?i)\.dll$','').ToLowerInvariant()
                        # Round both boundaries, not independent widths, to prevent fractional-DPI seams.
                        $left=[int][Math]::Round($n[0]*$s);$upper=[int][Math]::Round($n[1]*$s)
                        $right=[int][Math]::Round(($n[0]+$n[2])*$s);$lower=[int][Math]::Round(($n[1]+$n[3])*$s)
                        $child.Local=[pscustomobject]@{X=$left;Y=$upper;Width=$right-$left;Height=$lower-$upper}
                        $child.Screen=[pscustomobject]@{X=$rect.X+$left;Y=$rect.Y+$upper;Width=$right-$left;Height=$lower-$upper}
                        $child.Status='positioned-unbound'
                    }else{
                        if($t.Count -lt 7 -or $t[1].Value -notmatch '^\d{1,5}$' -or $t[2].Value -notmatch '^\d{1,5}$'){throw 'Unsupported shortcut placement or declaration.'}
                        $child.ActionSource=$reader.Expand($entry.Raw.Substring($t[6].Start))
                        $imageValue=$reader.Expand($t[3].Value)
                        $folder=if($ctx.Settings.ContainsKey('LSImageFolder')){$ctx.Settings['LSImageFolder'].FirstValue}else{''}
                        $resolvedImage=Resolve-ThemeArtwork $imageValue $Import.Source (Split-Path (Join-Path $Import.Source $Plan.Entry)) $entry.File $folder
                        if($resolvedImage.Status -ne 'resolved'){throw ('Shortcut artwork is '+$resolvedImage.Status)}
                        $imagePath=Get-ThemeContainedPath $Import.Source $resolvedImage.Paths[0];$shortcut=[Drawing.Bitmap]::new($imagePath)
                        try{
                            $child.SourceSize=[pscustomobject]@{Width=$shortcut.Width;Height=$shortcut.Height}
                            $sx=[int]$t[1].Value;$sy=[int]$t[2].Value
                            if($shortcut.Width -gt 8192 -or $shortcut.Height -gt 8192 -or $sx+$shortcut.Width -gt $w -or $sy+$shortcut.Height -gt $h){throw 'Shortcut artwork does not fit inside its container.'}
                            $left=[int][Math]::Round($sx*$s);$upper=[int][Math]::Round($sy*$s)
                            $right=[int][Math]::Round(($sx+$shortcut.Width)*$s);$lower=[int][Math]::Round(($sy+$shortcut.Height)*$s)
                            $child.Local=[pscustomobject]@{X=$left;Y=$upper;Width=$right-$left;Height=$lower-$upper}
                            $child.Screen=[pscustomobject]@{X=$rect.X+$left;Y=$rect.Y+$upper;Width=$right-$left;Height=$lower-$upper}
                            $child.Family='shortcut';$child.Status='positioned-unbound'
                            $ctx.Assets.Add([pscustomobject]@{Key='*Shortcut';Source=$resolvedImage.Paths[0];Sha256=(Get-FileHash -LiteralPath $imagePath).Hash;Width=$shortcut.Width;Height=$shortcut.Height})
                        }finally{$shortcut.Dispose()}
                    }
                }catch{$child.Reason=$_.Exception.Message}
            }
            $config=Join-Path $boxDir 'frame.rc';Write-AdapterRC $values $config 'LSBox floating background frame.'
            Complete-AdapterCoverage $ctx 'LsBox'
            $boxes.Add([pscustomobject]@{Name=$name;Prefix=$prefix;Source=$resolved.Paths[0];Status='generated-partial';ActionsReady=(@($children | Where-Object State -eq active).Count -eq 0);Authored=[pscustomobject]@{X=$x;Y=$y;Width=$w;Height=$h};Rectangle=$rect;Hidden=$hidden;AlwaysOnTop=$top;Image=$art;Config=$config;Settings=$values;Children=@($children.ToArray());Coverage=@($ctx.Coverage.ToArray());SourceAssets=@($ctx.Assets.ToArray());Notes=@('Independent floating frame; no taskbar docking or work-area reservation.','Coordinates scale from 96 DPI; off-screen frames are clamped to the selected display.','Dragging, saved positions, docking and effects remain unimplemented.')})
            $record.Status='generated-partial'
        }catch{$record.Status='blocked';$record.Reason=$_.Exception.Message}finally{if($bitmap){$bitmap.Dispose()}}
    }
    foreach($group in $boxes | Group-Object Name | Where-Object Count -gt 1){foreach($box in $group.Group){$box.ActionsReady=$false;$box.Notes+='Duplicate box name prevents action binding.'}}
    $result=[pscustomobject]@{Status='generated-partial';Boxes=@($boxes.ToArray());Coverage=@($records.ToArray());Documents=@($documents.ToArray());CanActivate=$false}
    [IO.File]::WriteAllText((Join-Path $Directory 'layout.json'),($result | ConvertTo-Json -Depth 16));return $result
}
