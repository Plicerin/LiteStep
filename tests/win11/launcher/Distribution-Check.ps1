# Read-only inventory check. Never starts services or repairs the installation.
function Get-SuiteDistributionReport([string]$Root) {
    $groups=[ordered]@{
        Launcher=@('LiteStep-Launcher.exe','LiteStep-Test.ps1','SlateLauncherFrame.dll','Theme-V1.ps1','Theme-Author.ps1','Theme-Package.ps1','Distribution-Check.ps1')
        Shell=@('litestep.exe','lsapi.dll','nCore.dll','nTask.dll','tray-session.exe')
        Desktop=@('desktop-menu-preview/popup-module-host.exe','desktop-menu-preview/native-shell-helper.exe','desktop-menu-preview/lsapi.dll','desktop-menu-preview/module-services.json','desktop-menu-preview/nCore-0.7.dll','desktop-menu-preview/nDesk-0.7.dll','desktop-menu-preview/nKey-0.7.dll','desktop-menu-preview/nLabel-0.7.dll','desktop-menu-preview/nTaskSwitch-0.7.dll','desktop-menu-preview/nPopup-compat.dll','desktop-menu-preview/nIcon-compat.dll','desktop-menu-preview/nClock-compat.dll','desktop-menu-preview/nTray-compat.dll','desktop-menu-preview/session-tray-service.dll')
        GlassMetrics=@('GlassMetrics.dll','GlassMetrics.exe')
        'Preview resources'=@('assets/glassmetrics-preview/manifest.json','assets/glassmetrics-preview/Dark/CPU.png','assets/glassmetrics-preview/Dark/Memory.png','assets/glassmetrics-preview/Dark/Disk.png','assets/glassmetrics-preview/Light/CPU.png','assets/glassmetrics-preview/Light/Memory.png','assets/glassmetrics-preview/Light/Disk.png')
        Dock=@('dock/Obsidian_SLATE_Dock_4.1.rmskin','dock/dock-manifest.json','Dock-Integration.ps1')
        Icons=@('assets/slate-icons/glass_metrics.svg','licenses/Fluent-System-Icons/LICENSE','licenses/Fluent-System-Icons/manifest.json')
        'Project licenses'=@('licenses/Project/MIT.txt','licenses/Project/CC0-1.0.txt','licenses/Project/SCOPE.md','licenses/Project/assets.json','licenses/components.json','licenses/LiteStep/license.txt')
        Decorations=@('decorations/Automatic/Notepad/SlateNotepadPrototype.exe','decorations/Automatic/Explorer-v2/SlateExplorerAttach.exe','decorations/SlateDecorations.exe','decorations/SlateDecorations.dll','decorations/Automatic/Notepad/SlateNotepadTap.dll','decorations/Automatic/Explorer-v2/SlateExplorerTap.dll','decorations/Automatic/Explorer-v2/adapter-protocol.txt','decorations/Themes/SLATE/decoration.ini','decorations/Themes/EMBER/decoration.ini','decorations/Themes/AERO/decoration.ini')
        Themes=@('skins/v1/slate/theme.rc','skins/v1/slate-light/theme.rc')
    }
    $checks=[Collections.Generic.List[object]]::new()
    $groups.Launcher+=@('Decoration-Status.ps1','Decoration-Status-UI.ps1','Decoration-Status-Worker.ps1','Decoration-Compatibility.ps1','Decoration-Compatibility.cs','Diagnostic-Timeline.ps1','Launcher-Accessibility.ps1')
    foreach($group in $groups.Keys){foreach($name in $groups[$group]){
        $path=Get-SuitePath $Root $name;$ok=[IO.File]::Exists($path) -and [IO.FileInfo]::new($path).Length -gt 0
        $checks.Add([pscustomobject]@{Component=$group;Path=$name;Status=$(if($ok){'Pass'}else{'Missing'});Message=$(if($ok){'Present'}else{'Missing or empty distribution file'})})
    }}
    foreach($design in @('Default','SlateStep','BrassKnob','GoldSeam')){foreach($state in @('Normal','Hover','Pressed')){
        $path=$null;try{$path=Get-SlateButtonSource $Root $design $state}catch{}
        $checks.Add([pscustomobject]@{Component='Button artwork';Path="$design/$state";Status=$(if($path){'Pass'}else{'Missing'});Message=$(if($path){'Present'}else{'Missing button state image'})})
    }}
    foreach($name in @('WindowDecorations.dll','WindowDecorationsHost.exe')){
        if(Test-Path -LiteralPath (Get-SuitePath $Root $name)){
            $checks.Add([pscustomobject]@{Component='Decorations';Path=$name;Status='Failed';Message='Withdrawn renderer in distribution'})
        }
    }
    $walls=Join-Path $Root 'wallpapers'
    $wallpapers=if(Test-Path -LiteralPath $walls){@(Get-ChildItem -LiteralPath $walls -File -Recurse|Where-Object Extension -in @('.png','.jpg','.jpeg'))}else{@()}
    $checks.Add([pscustomobject]@{Component='Wallpapers';Path='wallpapers';Status=$(if($wallpapers.Count -ge 2){'Pass'}else{'Missing'});Message="$($wallpapers.Count) bundled wallpaper images; expect at least dark and light"})
    foreach($item in @(@('Dock integrity','dock/dock-manifest.json','packageSha256','dock/Obsidian_SLATE_Dock_4.1.rmskin'),@('Host contract','desktop-menu-preview/module-services.json','HostSha256','desktop-menu-preview/popup-module-host.exe'))){
        $metadata=Get-SuitePath $Root $item[1]
        if(Test-Path -LiteralPath $metadata){
            try{
                $record=[IO.File]::ReadAllText($metadata)|ConvertFrom-Json -AsHashtable
                $hash=$record[$item[2]]
                if($hash -notmatch '^[A-Fa-f0-9]{64}$' -or (Get-FileHash -LiteralPath (Get-SuitePath $Root $item[3])).Hash -ne $hash){throw 'Recorded hash does not match the bundled file.'}
                $checks.Add([pscustomobject]@{Component=$item[0];Path=$item[1];Status='Pass';Message='Recorded SHA-256 verified'})
            }catch{$checks.Add([pscustomobject]@{Component=$item[0];Path=$item[1];Status='Failed';Message=$_.Exception.Message})}
        }
    }
    # Check release hashes when a sealed release manifest is present. Never alter it.
    $manifest=Join-Path $Root 'SUITE-RELEASE.json'
    if(Test-Path -LiteralPath $manifest){try{$null=Read-SuiteRelease $Root;$checks.Add([pscustomobject]@{Component='Integrity';Path='SUITE-RELEASE.json';Status='Pass';Message='Release checksums verified'})}catch{$checks.Add([pscustomobject]@{Component='Integrity';Path='SUITE-RELEASE.json';Status='Failed';Message=$_.Exception.Message})}}
    foreach($name in @('slate','slate-light')){
        $path=Join-Path $Root "skins/v1/$name/theme.rc"
        if(Test-Path -LiteralPath $path){$r=Get-ThemeValidationReport ([IO.File]::ReadAllText($path)) (Split-Path $path) $Root;$checks.Add([pscustomobject]@{Component='Theme validation';Path="skins/v1/$name/theme.rc";Status=$(if($r.Valid){'Pass'}else{'Failed'});Message=$(if($r.Valid){'Valid'}else{($r.Issues.Message -join '; ')})})}
    }
    $failed=@($checks|Where-Object Status -ne 'Pass').Count
    [pscustomobject]@{Root=[IO.Path]::GetFullPath($Root);Valid=($failed -eq 0);Failures=$failed;Checks=$checks.ToArray();Note='Inventory and manifest integrity only. Rainmeter installation and actual module startup require the later manual test.'}
}
