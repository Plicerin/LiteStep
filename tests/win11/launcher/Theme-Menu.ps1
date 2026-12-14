# popup2 grammar and action translation. Building a menu never invokes an action.
. (Join-Path $PSScriptRoot 'Module-Support.ps1')
function Split-ThemeTokens([string]$Text) {
    if($Text.Length -gt 32768 -or $Text -match '[\r\n\x00]'){throw 'Invalid configuration line length or control character.'}
    $list=[Collections.Generic.List[object]]::new();$i=0
    while($i -lt $Text.Length){
        while($i -lt $Text.Length -and [char]::IsWhiteSpace($Text[$i])){$i++}
        if($i -eq $Text.Length){break}
        $start=$i;$prefix=''
        if($Text.Substring($i).StartsWith('.icon=',[StringComparison]::OrdinalIgnoreCase)){$prefix='.icon=';$i+=6}
        if($i -lt $Text.Length -and $Text[$i] -in @([char]34,[char]39)){
            $quote=$Text[$i];$i++;$valueStart=$i
            while($i -lt $Text.Length -and $Text[$i] -ne $quote){$i++}
            if($i -eq $Text.Length){throw 'Unclosed quoted token.'}
            $value=$prefix+$Text.Substring($valueStart,$i-$valueStart);$i++
        }else{
            $valueStart=$i;while($i -lt $Text.Length -and -not [char]::IsWhiteSpace($Text[$i])){$i++}
            $value=$prefix+$Text.Substring($valueStart,$i-$valueStart)
        }
        $list.Add([pscustomobject]@{Value=$value;Start=$start;End=$i})
        if($list.Count -gt 256){throw 'Too many tokens.'}
    }
    return ,$list.ToArray()
}
function New-ThemeAction([string]$Status,[string]$Kind,[string]$Command='',[string]$Reason='') {
    return [pscustomobject]@{Status=$Status;Kind=$Kind;Command=$Command;Reason=$Reason;Capability='';RequiredServices=@()}
}
function Convert-ThemeAction([string]$Source,[string]$Runtime,$Menus=@{},$Containers=@(),[int]$Depth=0) {
    $text=$Source.Trim()
    try{$tokens=Split-ThemeTokens $text}catch{return New-ThemeAction 'deferred' 'unknown' '' $_.Exception.Message}
    if($tokens.Count -eq 1){$text=$tokens[0].Value}
    if($text -in @('!None','!Info')){return New-ThemeAction 'translated' 'info'}
    if($text -in @('!Separator','!PopupSeparator','!PopupSeperator')){return New-ThemeAction 'translated' 'separator'}
    $content=@('!PopupAdminTools','!PopupControlPanel','!PopupMyComputer','!PopupNetwork','!PopupPrinters','!PopupPrograms','!PopupRecentDocuments','!PopupRecycleBin','!PopupStartMenu')
    foreach($name in $content){if($text -eq $name){return New-ThemeAction 'translated' 'content' $name}}
    if($Menus.ContainsKey($text)){return New-ThemeAction 'translated' 'command' $Menus[$text]}
    if($text -match '^!LsBox(Show|Hide|Toggle)\s+(\S+)$'){
        $operation=$Matches[1];$name=$Matches[2];$matchesByName=@($Containers | Where-Object {$_.Name -eq $name})
        if($matchesByName.Count -eq 1 -and $matchesByName[0].ActionsReady){
            $bang=@{Show='!nShow';Hide='!nHide';Toggle='!nToggle'}[$operation]
            return New-ThemeAction 'translated' 'command' ($bang+' '+$matchesByName[0].Prefix)
        }
        return New-ThemeAction 'deferred' 'container' '' 'Container is missing, ambiguous, or has unbound child modules/controls.'
    }
    if($text -match '^!Execute\s+(.+)$'){
        if($Depth -ge 4){return New-ThemeAction 'deferred' 'chain' '' 'Command chain nesting limit reached.'}
        $tail=$Matches[1];$parts=[regex]::Matches($tail,'\[([^\[\]]*)\]')
        if($parts.Count -eq 0 -or $parts.Count -gt 16 -or ([regex]::Replace($tail,'\[[^\[\]]*\]','').Trim())){return New-ThemeAction 'deferred' 'chain' '' 'Unsupported command chain syntax.'}
        $translated=@();$services=@()
        foreach($part in $parts){
            $a=Convert-ThemeAction $part.Groups[1].Value $Runtime $Menus $Containers ($Depth+1)
            if($a.Status -ne 'translated' -or $a.Kind -ne 'command'){return New-ThemeAction 'deferred' 'chain' '' ('Entire chain deferred: '+$a.Reason)}
            $translated+='['+$a.Command+']'
            $services+=@($a.RequiredServices)
        }
        $chain=New-ThemeAction 'translated' 'command' ('!Execute '+($translated -join ''));$chain.RequiredServices=@($services | Select-Object -Unique);return $chain
    }
    $shared=Resolve-SuiteAction $text $Runtime
    if($shared){return $shared}
    if($text -match '^(explorer(?:\.exe)?|notepad(?:\.exe)?|calc(?:\.exe)?)$'){
        $name=$Matches[1] -replace '\.exe$',''
        $windows=[Environment]::GetFolderPath('Windows');$target=if($name -eq 'explorer'){Join-Path $windows 'explorer.exe'}else{Join-Path $windows ('System32/'+$name+'.exe')}
        if(Test-Path -LiteralPath $target -PathType Leaf){return New-ThemeAction 'translated' 'command' (Quote-AdapterValue $target)}
    }
    return New-ThemeAction 'deferred' 'unknown' '' 'No action contract for this command or its arguments; it was not enabled.'
}
function Convert-ThemePopupMenu($Plan,[string]$Runtime,[string]$Directory,$Containers=@()) {
    $roots=[Collections.Generic.List[object]]::new();$records=[Collections.Generic.List[object]]::new();$stack=[Collections.Generic.List[object]]::new();$aliases=@{}
    $lines=@($Plan.Configuration | Where-Object {$_.Key -eq '*Popup'})
    if($lines.Count -gt 4096){throw 'Too many menu records.'}
    $implicit=$null;$current=$null
    foreach($entry in $lines){
        $record=[pscustomobject]@{File=$entry.File;Line=$entry.Line;Source=$entry.Value;Status=$entry.State;Reason=''};$records.Add($record)
        if($entry.State -ne 'active'){continue}
        try{
            $tokens=Split-ThemeTokens $entry.Value
            if(-not $tokens.Count){throw 'Empty menu line.'}
            $at=0;$icon=''
            if($tokens[0].Value.StartsWith('.icon=',[StringComparison]::OrdinalIgnoreCase)){$icon=$tokens[0].Value.Substring(6);$at++}
            if($at -ge $tokens.Count){throw 'Icon has no following item.'}
            $first=$tokens[$at].Value
            if($first -eq '~Folder'){
                if($stack.Count -gt 1){$stack.RemoveAt($stack.Count-1);$record.Status='translated'}else{$record.Status='unhandled';$record.Reason='Unmatched folder terminator ignored.'};continue
            }
            if($first -eq '~New'){
                if(-not $current){throw 'Menu terminator has no open named menu.'}
                if($stack.Count -gt 1){throw 'Named menu closes before its child folders.'}
                $current=$null;$stack.Clear();$record.Status='translated';continue
            }
            $title='';$action=''
            if($first -eq '!New'){$action='!New'}elseif($first -in @('!Separator','!PopupSeparator','!PopupSeperator')){$action='!Separator'}elseif($first -eq '!Info'){$title=if($tokens.Count -gt $at+1){$tokens[$at+1].Value}else{''};$action='!None'}else{
                $title=$first;$at++
                if($at -ge $tokens.Count){throw 'Menu item has no action.'}
                $action=$entry.Value.Substring($tokens[$at].Start).Trim()
            }
            if($action -eq '!New' -or $action -match '^!New\s'){
                $bangIndex=if($first -eq '!New'){$at+1}else{$at+1}
                if($bangIndex -ge $tokens.Count -or $tokens[$bangIndex].Value -notmatch '^![A-Za-z][A-Za-z0-9_]*$'){throw 'Named menu needs a simple bang identifier.'}
                if($current -and $stack.Count -gt 0){throw 'Nested named menus are not supported.'}
                $alias=$tokens[$bangIndex].Value
                if($aliases.ContainsKey($alias)){throw 'Duplicate named menu.'}
                $root=[pscustomobject]@{Title=$title;Alias=$alias;Bang=('!ThemeMenu'+($roots.Count+1));Children=[Collections.Generic.List[object]]::new()}
                $roots.Add($root);$aliases[$alias]=$root.Bang;$current=$root;$stack.Add($root);$record.Status='translated';continue
            }
            if(-not $current){
                if(-not $implicit){$implicit=[pscustomobject]@{Title='Desktop';Alias='';Bang=('!ThemeMenu'+($roots.Count+1));Children=[Collections.Generic.List[object]]::new()};$roots.Add($implicit)}
                $current=$implicit;$stack.Add($implicit)
            }
            if($roots.Count -gt 64 -or $stack.Count -gt 32 -or $records.Count -gt 4096){throw 'Menu size or nesting limit reached.'}
            $kind=if($action -eq 'Folder'){'folder'}else{'item'}
            $node=[pscustomobject]@{Title=$title;Kind=$kind;Action=$action;Icon=$icon;Children=[Collections.Generic.List[object]]::new();Record=$record;Translation=$null}
            $stack[$stack.Count-1].Children.Add($node);$record.Status='translated'
            if($kind -eq 'folder'){$stack.Add($node)}
        }catch{$record.Status='unhandled';$record.Reason=$_.Exception.Message}
    }
    if($stack.Count -gt 1){$records.Add([pscustomobject]@{File='';Line=0;Source='';Status='unhandled';Reason='Unclosed folders were closed at end of generated menu.'})}
    $output=[Collections.Generic.List[string]]::new();$output.Add('; Generated popup2 menu. Unsupported actions are non-clickable information rows.')
    $requiredServices=[Collections.Generic.List[string]]::new()
    function Write-ThemeMenuNodes($Nodes){
        foreach($node in $Nodes){
            try{$caption=Quote-AdapterValue $node.Title}catch{$node.Record.Status='unhandled';$node.Record.Reason=$_.Exception.Message;continue}
            if($node.Kind -eq 'folder'){$output.Add('*Popup '+$caption+' Folder');Write-ThemeMenuNodes $node.Children;$output.Add('*Popup ~Folder');continue}
            $a=Convert-ThemeAction $node.Action $Runtime $aliases $Containers;$node.Translation=$a
            if($a.Status -eq 'translated'){foreach($service in $a.RequiredServices){$requiredServices.Add($service)}}
            $node.Record.Status=$a.Status;$node.Record.Reason=$a.Reason
            if($node.Icon){$node.Record.Reason+= ' Custom icon retained in model; appearance adapter currently hides icons.'}
            if($a.Status -eq 'deferred'){$output.Add('*Popup !Info '+(Quote-AdapterValue ($node.Title+' [unavailable]')))}
            elseif($a.Kind -eq 'separator'){$output.Add('*Popup !Separator')}
            elseif($a.Kind -eq 'info'){$output.Add('*Popup !Info '+$caption)}
            else{$output.Add('*Popup '+$caption+' '+$a.Command)}
        }
    }
    foreach($root in $roots){$output.Add('*Popup '+(Quote-AdapterValue $root.Title)+' !New '+$root.Bang);Write-ThemeMenuNodes $root.Children;$output.Add('*Popup ~New')}
    $path=Join-Path $Directory 'menu.rc';[IO.File]::WriteAllText($path,($output -join "`r`n")+"`r`n")
    return [pscustomobject]@{Config=$path;Menus=@($roots.ToArray());Coverage=@($records.ToArray());RequiredServices=@($requiredServices.ToArray() | Select-Object -Unique);CanActivate=$false}
}
