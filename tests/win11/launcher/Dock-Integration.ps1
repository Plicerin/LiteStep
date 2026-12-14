function ConvertTo-SlateDockIntegration([string]$Text){
    # Preserve artwork, crop rectangles, animation and unrelated skin options.
    $links=[ordered]@{Home='home';Web='web';Files='files';Docs='documents';Music='music';Video='media';Settings='settings';Notes='notes';RecycleBin='recycle'}
    foreach($name in $links.Keys){
        $pattern='(?ms)(\['+[regex]::Escape($name)+'Image\][^\[]*?LeftMouseUpAction=)[^\r\n]*'
        # Actions contain brackets, so bound each section by the next header.
        $section='(?ms)(\['+[regex]::Escape($name)+'Image\]\r?\n)(.*?)(?=^\[|\z)'
        $action='LeftMouseUpAction=[!CommandMeasure Motion "Release('''+$name+''')"]["#@#LiteStepDock.exe" "--dock" "'+$links[$name]+'"]'
        $m=[regex]::Match($Text,$section);if(-not $m.Success){throw "Missing dock meter: $name"}
        $body=[regex]::Replace($m.Groups[2].Value,'(?m)^LeftMouseUpAction=[^\r\n]*',$action)
        $Text=$Text.Substring(0,$m.Index)+$m.Groups[1].Value+$body+$Text.Substring($m.Index+$m.Length)
    }
    $Text=[regex]::Replace($Text,'(?m)^DynamicVariables=1\r?\n','')
    $Text=[regex]::Replace($Text,'(?m)^(ImageName=[^\r\n]*)','$1'+"`r`nDynamicVariables=1")
    if($Text -notmatch '(?m)^LiteStepLease='){$Text=$Text.Replace('[Variables]',"[Variables]`r`nLiteStepLease=0`r`nLiteStepHidden=0")}
    if($Text -notmatch '(?m)^ContextTitle6='){
        $extra="ContextTitle6=Windows background`r`nContextAction6=[`"#@#LiteStepDock.exe`" `"--dock`" `"background`"]`r`nContextTitle7=Sound settings`r`nContextAction7=[`"#@#LiteStepDock.exe`" `"--dock`" `"sound`"]`r`nContextTitle8=Network settings`r`nContextAction8=[`"#@#LiteStepDock.exe`" `"--dock`" `"network`"]`r`n`r`n"
        $Text=$Text.Replace('[Variables]',$extra+'[Variables]')
    }
    return $Text
}
function ConvertTo-SlateDockMotion([string]$Text){
    if($Text.Contains('-- LiteStep session lease')){return $Text}
    $needle='function PlaceDock()'
    if(-not $Text.Contains($needle)){throw 'Dock placement function is missing'}
    $patch=@'
-- LiteStep session lease: restore normal Rainmeter placement after Stop/crash.
function LeaveLiteStep()
    if tonumber(SKIN:GetVariable('LiteStepHidden', '0')) == 1 then SKIN:Bang('!Show') end
    SKIN:Bang('!KeepOnScreen', '1')
    SKIN:Bang('!SetVariable', 'LiteStepHidden', '0')
    previousX, previousY = nil, nil
end
function PlaceDock()
    if tonumber(SKIN:GetVariable('LiteStepLease', '0')) >= os.time() then liteStepWasManaged = true; return end
    if liteStepWasManaged then LeaveLiteStep(); liteStepWasManaged = false end
    if tonumber(SKIN:GetVariable('LiteStepHidden', '0')) == 1 then LeaveLiteStep() end
'@
    return $Text.Replace($needle,$patch)
}
