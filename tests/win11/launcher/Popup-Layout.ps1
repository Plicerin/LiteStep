# NoOS popup2 artwork adapted to the original x64 nPopup brush settings.
. (Join-Path $PSScriptRoot 'Windows-Settings.ps1')
. (Join-Path $PSScriptRoot 'Desktop-Tools.ps1')
. (Join-Path $PSScriptRoot 'Enhanced-Layout.ps1')
function Get-NoOSPopupImages([string]$Root,[uint32]$Dpi) {
    Add-Type -AssemblyName System.Drawing
    $names=@('Popuptop.png','PopupNormal.png','PopupSelect.png','PopupBottom.png','PopupSpacer.png','PopupArrow1.png','PopupArrow2.png')
    $images=@{};$hashes='popup-v2-'+$Dpi
    $sha=[Security.Cryptography.SHA256]::Create()
    try{
        foreach($name in $names){$path=Join-Path $Root ('skins/NoOS/'+$name);$hashes+=[BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($path)));$images[$name]=[Drawing.Bitmap]::new($path)}
        $hash=[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($hashes))).Replace('-','')
        $cache=Join-Path $Root ('skins/companion-cache/popup-'+$hash)
        New-Item -ItemType Directory -Force $cache | Out-Null
        $result=@{}
        foreach($kind in @('Frame','Normal','Selected','Separator','Folder','FolderSelected')){
            $target=Join-Path $cache ($kind+'.png');$result[$kind]=$target
            if(Test-Path -LiteralPath $target){continue}
            $height=if($kind -eq 'Frame'){58}else{20}
            $bitmap=[Drawing.Bitmap]::new(150,$height)
            try{
                $g=[Drawing.Graphics]::FromImage($bitmap)
                try{
                    if($kind -eq 'Frame'){
                        $g.DrawImage($images['Popuptop.png'],[Drawing.Rectangle]::new(0,0,150,30),0,0,150,30,[Drawing.GraphicsUnit]::Pixel)
                        $g.DrawImage($images['PopupNormal.png'],[Drawing.Rectangle]::new(0,30,150,20),0,0,150,20,[Drawing.GraphicsUnit]::Pixel)
                        $g.DrawImage($images['PopupBottom.png'],[Drawing.Rectangle]::new(0,50,150,8),0,0,150,8,[Drawing.GraphicsUnit]::Pixel)
                    }else{
                        $base=switch($kind){'Selected'{'PopupSelect.png'};'FolderSelected'{'PopupSelect.png'};'Separator'{'PopupSpacer.png'};default{'PopupNormal.png'}}
                        $g.DrawImage($images[$base],[Drawing.Rectangle]::new(0,0,150,20),0,0,150,20,[Drawing.GraphicsUnit]::Pixel)
                        if($kind -like 'Folder*'){
                            $arrow=if($kind -eq 'FolderSelected'){'PopupArrow2.png'}else{'PopupArrow1.png'}
                            $g.DrawImage($images[$arrow],[Drawing.Rectangle]::new(130,2,16,16),0,0,16,16,[Drawing.GraphicsUnit]::Pixel)
                        }
                    }
                }finally{$g.Dispose()}
                $bitmap.MakeTransparent([Drawing.Color]::Magenta)
                $scaled=[Drawing.Bitmap]::new([int][Math]::Round(150*$Dpi/96),[int][Math]::Round($height*$Dpi/96))
                try{
                    $g=[Drawing.Graphics]::FromImage($scaled)
                    try{$g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::NearestNeighbor;$g.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half;$g.DrawImage($bitmap,[Drawing.Rectangle]::new(0,0,$scaled.Width,$scaled.Height))}finally{$g.Dispose()}
                    $scaled.Save($target,[Drawing.Imaging.ImageFormat]::Png)
                }finally{$scaled.Dispose()}
            }finally{$bitmap.Dispose()}
        }
        return $result
    }finally{foreach($bitmap in $images.Values){$bitmap.Dispose()};$sha.Dispose()}
}
function ConvertTo-SuitePopupLayout([string]$TaskbarText,[string]$ModuleText,[string]$Root,[uint32]$Dpi) {
    $ModuleText=ConvertTo-SuiteDesktopToolsMenu $ModuleText $Root
    $ModuleText=ConvertTo-SuiteWindowsSettingsMenu $ModuleText $Root
    # Replace only our generated menu block; preserve the user's existing commands.
    $ModuleText=[regex]::Replace($ModuleText,'(?ms)^; SuitePanelControlsBegin\r?\n.*?^; SuitePanelControlsEnd\r?\n?','')
    $pattern='(?im)^nPopup[^\r\n]*\r?\n?'
    # Restore the pre-adaptation appearance before applying a skin or switching away.
    if($ModuleText -match '(?m)^; SuitePopupOriginal ([A-Za-z0-9+/=]+)\r?$'){
        $original=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Matches[1]))
        $ModuleText=[regex]::Replace($ModuleText,$pattern,'')
        $ModuleText=[regex]::Replace($ModuleText,'(?m)^; SuitePopupOriginal [^\r\n]*\r?\n?','')
        $ModuleText=$ModuleText.TrimEnd()+"`r`n"+$original
    }
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewPopupSkin' 'false'
    $ModuleText=Set-TaskbarRCValue $ModuleText 'DesktopPreviewApplicationsButton' (Get-TaskbarRCValue $TaskbarText 'TaskbarApplicationsButton' 'true')
    $skin=Get-TaskbarRCValue $TaskbarText 'TaskbarPopupSkin' ''
    if($skin -notin @('NoOS','Enhanced')){return $ModuleText}
    $original=([regex]::Matches($ModuleText,$pattern) | ForEach-Object {$_.Value.TrimEnd()+"`r`n"}) -join ''
    $ModuleText=([regex]::Replace($ModuleText,$pattern,'')).TrimEnd()+"`r`n"+$original
    $ModuleText+="`r`n; SuitePopupOriginal $([Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($original)))`r`n"
    $art=if($skin -eq 'Enhanced'){Get-EnhancedPopupImages $Root $Dpi}else{Get-NoOSPopupImages $Root $Dpi}
    $s=$Dpi/96.0
    $values=[ordered]@{
        DesktopPreviewPopupSkin='true';DesktopPreviewApplicationsButton='false';nPopupWidth=[int](200*$s);nPopupMaxWidth=[int](280*$s);
        nPopupPaddingLeft=0;nPopupPaddingRight=0;nPopupPaddingTop=[int](30*$s);nPopupPaddingBottom=[int](8*$s);nPopupItemSpacing=0;
        nPopupNoIcons='true';nPopupFont='"Tahoma"';nPopupFontSize=([int](11*$s));nPopupFontColor='#FFFFFFFF';
        nPopupTextAlign='Left';nPopupTextVerticalAlign='Top';nPopupTextOffsetLeft=[int](10*$s);nPopupTextOffsetTop=[int](8*$s);
        nPopupTextOffsetRight=[int](28*$s);nPopupConfineToMonitor='true';nPopupConfineToWorkArea='true';
        nPopupBrushType='Image';nPopupImage=('"'+$art.Frame+'"');nPopupImageScalingMode='Edges';
        nPopupImageEdgesLeft=[int](30*$s);nPopupImageEdgesRight=[int](80*$s);nPopupImageEdgesTop=[int](30*$s);nPopupImageEdgesBottom=[int](8*$s)
    }
    foreach($item in @('Item','FolderItem','InfoItem','SeparatorItem')){
        $prefix='nPopup'+$item
        $values[$prefix+'Height']=[int](20*$s)
        $values[$prefix+'Font']='"Tahoma"';$values[$prefix+'FontSize']=[int](11*$s)
        $values[$prefix+'TextOffsetLeft']=[int](23*$s);$values[$prefix+'TextOffsetRight']=[int](24*$s)
        $values[$prefix+'TextOffsetTop']=0;$values[$prefix+'TextOffsetBottom']=0
        $values[$prefix+'TextAlign']='Left';$values[$prefix+'TextVerticalAlign']='Middle'
        foreach($state in @('','Hover','Open')){
            $kind=if($item -eq 'SeparatorItem'){'Separator'}elseif($item -eq 'FolderItem'){if($state){'FolderSelected'}else{'Folder'}}elseif($state){'Selected'}else{'Normal'}
            $p=$prefix+$state
            $values[$p+'BrushType']='Image';$values[$p+'Image']='"'+$art[$kind]+'"';$values[$p+'ImageScalingMode']='Edges'
            $values[$p+'ImageEdgesLeft']=[int](30*$s);$values[$p+'ImageEdgesRight']=[int](80*$s)
            $values[$p+'ImageEdgesTop']=0;$values[$p+'ImageEdgesBottom']=0
            $values[$p+'FontColor']=if($state){'#FF000000'}else{'#FF5A5A5A'}
        }
    }
    if($skin -eq 'Enhanced'){
        # This host flag attaches the NoOS close-button hit area. Enhanced has
        # no close button, and its shorter header puts a menu row in that area.
        $values.DesktopPreviewPopupSkin='false'
        $values.nPopupWidth=[int](220*$s);$values.nPopupMaxWidth=[int](300*$s)
        $values.nPopupPaddingTop=[int](18*$s);$values.nPopupPaddingBottom=[int](18*$s)
        $values.nPopupImageEdgesTop=[int](18*$s);$values.nPopupImageEdgesBottom=[int](18*$s)
        $values.nPopupImageEdgesLeft=[int](32*$s);$values.nPopupImageEdgesRight=[int](16*$s)
        foreach($item in @('Item','FolderItem','InfoItem','SeparatorItem')){
            $prefix='nPopup'+$item
            $values[$prefix+'Height']=[int](18*$s)
            $values[$prefix+'TextOffsetLeft']=[int](34*$s)
            foreach($state in @('','Hover','Open')){
                $p=$prefix+$state
                $values[$p+'ImageEdgesLeft']=[int](32*$s);$values[$p+'ImageEdgesRight']=[int](16*$s)
                $values[$p+'FontColor']=if($state){'#FFFFFFFF'}else{'#FF000000'}
            }
        }
    }
    foreach($key in $values.Keys){$ModuleText=Set-TaskbarRCValue $ModuleText $key ([string]$values[$key])}
    if($skin -eq 'NoOS' -and (Get-TaskbarRCValue $TaskbarText 'TaskbarCompanionLayout' '') -eq 'Floating'){
        $lines=@('; SuitePanelControlsBegin','*Popup "NoOS panels" Folder')
        foreach($part in @(@('SysTRAY','SampleTray','DesktopPreviewTray'),@('Command','PreviewClock','DesktopPreviewClock'))){
            if((Get-TaskbarRCValue $ModuleText $part[2] 'false') -ne 'true'){continue}
            $lines+='*Popup "'+$part[0]+'" Folder'
            $lines+='*Popup "Show" !nShow '+$part[1]
            $lines+='*Popup "Hide" !nHide '+$part[1]
            $lines+='*Popup "Always on top" !nSetAlwaysOnTop '+$part[1]+' true'
            $lines+='*Popup "Normal stacking" !nSetAlwaysOnTop '+$part[1]+' false'
            $lines+='*Popup ~Folder'
        }
        $lines+=@('*Popup ~Folder','; SuitePanelControlsEnd')
        $block=($lines -join "`r`n")+"`r`n"
        # Insert inside the named desktop root, never inside an unrelated menu.
        $rootPattern='(?im)^\*Popup\s+"[^"]*"\s+!New\s+!OriginalPopup\s*\r?\n'
        $rootMatch=[regex]::Match($ModuleText,$rootPattern)
        if($rootMatch.Success){$ModuleText=$ModuleText.Insert($rootMatch.Index+$rootMatch.Length,$block)}
    }
    return $ModuleText
}
