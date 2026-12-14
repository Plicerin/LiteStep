# Reusable child bindings use native nCore Parent relationships, not separate windows.
function New-ThemeChildSettings($Child,[string]$Parent,[string]$Prefix,[string]$Module) {
    $r=$Child.Local
    $v=[ordered]@{};$v['*'+$Module]=$Prefix
    foreach($pair in @(@('Parent',$Parent),@('X',$r.X),@('Y',$r.Y),@('Width',$r.Width),@('Height',$r.Height),@('Text','""'),@('Color','#00000000'))){$v[$Prefix+$pair[0]]=$pair[1]}
    return $v
}
function Convert-ThemeClockText([string]$Format) {
    if(-not $Format -or $Format.Length -gt 256 -or $Format -match '[\[\]''"\\\x00-\x1F]'){throw 'Clock format cannot be represented as a literal Time argument.'}
    if(([regex]::Replace($Format,'%#?[aAbBcdHIjmMpSUwWxXyYZ%]','')).Contains('%')){throw 'Clock format contains an unsupported strftime directive.'}
    return Quote-AdapterValue ("[Time('"+$Format+"')]")
}
function New-ThemeChildContext($Plan,$Import,$Box,[string]$Directory) {
    return New-ThemeAdapterContext $Plan $Import 'child' $Directory
}
function Bind-ThemeBoxChildren($Plan,$Import,$Layout,[string]$Directory,[string]$Runtime) {
    $pending=[Collections.Generic.List[object]]::new()
    foreach($box in $Layout.Boxes){
        $box | Add-Member -NotePropertyName RequiredModules -NotePropertyValue @() -Force
        $box | Add-Member -NotePropertyName RequiredServices -NotePropertyValue @() -Force
        $index=0
        foreach($child in $box.Children){
            $index++
            $child | Add-Member -NotePropertyName Prefix -NotePropertyValue ($box.Prefix+'Child'+$index) -Force
            $child | Add-Member -NotePropertyName Binding -NotePropertyValue $null -Force
            if($child.State -ne 'active' -or $child.Status -ne 'positioned-unbound'){continue}
            $prefix=$child.Prefix;$values=$null;$ctx=$null;$target='';$notes=@()
            try{
                $ctx=New-ThemeChildContext $Plan $Import $box (Split-Path $box.Config)
                if($child.Kind -eq '*WharfModule' -and $child.Arguments.Count -ne 5){throw 'Additional WharfModule flags are not supported by this child contract.'}
                if($child.Family -eq 'systray2'){
                    $values=New-ThemeChildSettings $child $box.Prefix $prefix 'nTray';$target='nTray-compat.dll'
                    $icon=Get-AdapterInteger $ctx 'SystrayIconSize' 16 8 128;$scale=$Plan.Display.Dpi/96.0;$size=[int][Math]::Round($icon*$scale)
                    $sx=[int][Math]::Round((Get-AdapterInteger $ctx 'SystraySpacingX' 2 0 128)*$scale)
                    $sy=[int][Math]::Round((Get-AdapterInteger $ctx 'SystraySpacingY' 2 0 128)*$scale)
                    $px=[int][Math]::Round((Get-AdapterInteger $ctx 'SystrayBorderX' 0 0 128)*$scale)
                    $py=[int][Math]::Round((Get-AdapterInteger $ctx 'SystrayBorderY' 0 0 128)*$scale)
                    if($size+2*$px -gt $child.Local.Width -or $size+2*$py -gt $child.Local.Height){throw 'Tray icon and borders do not fit the authored slot.'}
                    $columns=[int][Math]::Floor(($child.Local.Width-2*$px+$sx)/($size+$sx));$rows=[int][Math]::Floor(($child.Local.Height-2*$py+$sy)/($size+$sy))
                    if($rows -gt 20 -or $columns*$rows -lt 2){throw 'Tray needs room for at least two cells to support overflow paging.'}
                    foreach($pair in @(@('IconSize',$size),@('ColumnSpacing',$sx),@('RowSpacing',$sy),@('PaddingLeft',$px),@('PaddingRight',$px),@('PaddingTop',$py),@('PaddingBottom',$py),@('MaxRows',$rows),@('OverflowAction','SizeDown'),@('Start','TopLeft'),@('PrimaryDirection','Horizontal'),@('Color',('#FF'+(Get-AdapterColor $ctx 'SystrayBGColor' 'D2D2D2'))))){$values[$prefix+$pair[0]]=$pair[1]}
                    $notes+= 'Tray stays inside its authored slot; overflow uses the existing page control. Legacy autosizing/dragging settings are not applied.'
                    $box.RequiredServices+='tray-notifications'
                    Complete-AdapterCoverage $ctx 'Systray'
                }elseif($child.Family -eq 'lsxwharf'){
                    $values=New-ThemeChildSettings $child $box.Prefix $prefix 'nClock';$target='nClock-0.7.dll'
                    $format=Get-AdapterValue $ctx 'CommandTime' '%H:%M'
                    $values[$prefix+'Text']=Convert-ThemeClockText $format
                    $values[$prefix+'Font']=Get-AdapterFont $ctx 'CommandTextFontFace' 'Tahoma'
                    $values[$prefix+'FontSize']=[int][Math]::Round((Get-AdapterInteger $ctx 'CommandTextSize' 12 5 72)*$Plan.Display.Dpi/96.0)
                    $values[$prefix+'FontColor']='#FF'+(Get-AdapterColor $ctx 'CommandTextColor' '000000')
                    $values[$prefix+'Color']='#FF'+(Get-AdapterColor $ctx 'CommandBGColor' 'D2D2D2')
                    $values[$prefix+'TextVerticalAlign']='Middle';$values[$prefix+'TextAlign']='Left';$values[$prefix+'UpdateRate']=1000
                    foreach($hand in @('Hour','Minute','Second')){$values[$prefix+$hand+'HandLength']=0;$values[$prefix+$hand+'HandColor']='#00000000'}
                    $run=Convert-ThemeAction '!Run' $Runtime
                    if($run.Status -ne 'translated'){throw 'Command child requires the suite Run helper.'}
                    $values['*'+$prefix+'On']='LeftClickUp None '+$run.Command
                    $box.RequiredServices+=@($run.RequiredServices)
                    $notes+='LSX bridge: authored clock format/font/colors with click-to-Run. Inline command editing, history, completion and focus behavior remain unimplemented.'
                    Complete-AdapterCoverage $ctx 'Command'
                }elseif($child.Family -eq 'shortcut'){
                    if($child.Arguments.Count -lt 7 -or $child.Arguments[6].StartsWith('#')){throw 'Shortcut group/hidden/drag-drop flags need a separate contract.'}
                    $values=New-ThemeChildSettings $child $box.Prefix $prefix 'nLabel';$target='nLabel-0.7.dll'
                    foreach($state in @(@('',3),@('Hover',4),@('Pressed',5))){
                        $value=$child.Arguments[$state[1]]
                        if($value -eq '.none'){
                            # Preserve an explicitly absent image, instead of inventing a pressed state.
                            $values[$prefix+$state[0]+'BrushType']='SolidColor';$values[$prefix+$state[0]+'Color']='#00000000';continue
                        }
                        $setting='Shortcut'+$state[0]+'Image'
                        $ctx.Settings[$setting]=[pscustomobject]@{Value=$value;FirstValue=$value;File=$child.File;Line=$child.Line}
                        $image=Open-AdapterImage $ctx $setting $true
                        try{
                            if($image.Width -ne $child.SourceSize.Width -or $image.Height -ne $child.SourceSize.Height){throw 'Shortcut state dimensions differ; placement would change between states.'}
                            $path=Join-Path (Split-Path $box.Config) ($prefix+$state[0]+'.png');Save-AdapterBitmap $image $path ($Plan.Display.Dpi/96.0)
                        }finally{$image.Dispose()}
                        $values[$prefix+$state[0]+'BrushType']='Image';$values[$prefix+$state[0]+'Image']=Quote-AdapterValue $path;$values[$prefix+$state[0]+'ImageScalingMode']='Stretch'
                    }
                }else{throw 'No child binding for this module family; virtual desktop modules remain paused.'}
                $child.Binding=[pscustomobject]@{Module=$target;Parent=$box.Prefix;Config=(Join-Path (Split-Path $box.Config) ($prefix+'.rc'));Settings=$values;Coverage=@($ctx.Coverage.ToArray());SourceAssets=@($ctx.Assets.ToArray());Notes=@($ctx.Notes.ToArray())+$notes}
                if($child.Family -eq 'shortcut'){$child.Status='binding-pending-action';$pending.Add([pscustomobject]@{Box=$box;Child=$child})}else{$child.Status='bound-partial';$child.Reason=($notes -join ' ');$box.RequiredModules+=$target}
            }catch{$child.Status='unbound';$child.Reason=$_.Exception.Message;$child.Binding=$null}
        }
    }
    # Optimistically bind complete dependency cycles (e.g. a close button hiding its own
    # panel), then remove panels with unsupported actions until the graph stabilizes.
    foreach($box in $Layout.Boxes){$box.ActionsReady=(@($box.Children | Where-Object {$_.State -eq 'active' -and $_.Status -notin @('bound-partial','binding-pending-action')}).Count -eq 0)}
    foreach($group in $Layout.Boxes | Group-Object Name | Where-Object Count -gt 1){foreach($box in $group.Group){$box.ActionsReady=$false}}
    do{
        $changed=$false
        foreach($item in $pending){
            if($item.Child.Status -eq 'unbound'){continue}
            $action=Convert-ThemeAction $item.Child.ActionSource $Runtime @{} $Layout.Boxes
            if($action.Status -ne 'translated' -or $action.Kind -notin @('command','info')){
                $item.Child.Status='unbound';$item.Child.Reason='Shortcut action unavailable: '+$action.Reason;$item.Child.Binding=$null
                if($item.Box.ActionsReady){$item.Box.ActionsReady=$false;$changed=$true}
            }
        }
    }while($changed)
    foreach($item in $pending | Where-Object {$_.Child.Status -eq 'binding-pending-action'}){
        $action=Convert-ThemeAction $item.Child.ActionSource $Runtime @{} $Layout.Boxes
        if($action.Kind -eq 'command'){$item.Child.Binding.Settings['*'+$item.Child.Prefix+'On']='LeftClickUp None '+$action.Command}
        $item.Child.Status='bound-partial';$item.Child.Reason='Image control bound to a supported action; optional group/drag behavior is not implemented.';$item.Box.RequiredModules+='nLabel-0.7.dll'
        $item.Box.RequiredServices+=@($action.RequiredServices)
    }
    foreach($box in $Layout.Boxes){
        foreach($child in $box.Children | Where-Object {$_.Status -eq 'bound-partial'}){Write-AdapterRC $child.Binding.Settings $child.Binding.Config 'Generated child binding. Only the translated click action is enabled.'}
        $lines=@('; Floating parent frame and supported native children.');$lines+=Get-Content -LiteralPath $box.Config
        foreach($child in $box.Children | Where-Object {$_.Status -eq 'bound-partial'}){$lines+='Include '+(Quote-AdapterValue $child.Binding.Config)}
        [IO.File]::WriteAllText($box.Config,($lines -join "`r`n")+"`r`n")
        $box.RequiredModules=@($box.RequiredModules | Select-Object -Unique);$box.RequiredServices=@($box.RequiredServices | Select-Object -Unique)
        $box.Notes+=@('Children use native Parent relationships: parent move/hide/show applies to all bound children.','See child records for partial bindings and required services.')
    }
    [IO.File]::WriteAllText((Join-Path $Directory 'layout.json'),($Layout | ConvertTo-Json -Depth 30))
    return $Layout
}
