function Get-WorkspaceProfilePath([string]$Root,[guid]$Id){
    if($Id -eq [guid]::Empty){throw 'Choose a Windows desktop first.'}
    Join-Path $Root ('workspace-profiles/'+$Id.ToString('D')+'.rc')
}
function Read-WorkspaceProfile([string]$Root,[guid]$Id){
    $path=Get-WorkspaceProfilePath $Root $Id
    $source=if([IO.File]::Exists($path)){[IO.File]::ReadAllText($path)}else{''}
    $profile=@{Wallpaper='';IconFolder='';WallpaperSource='Default';WallpaperFit='10';Original=$source}
    foreach($line in ($source -split '\r?\n')){
        if(!$line.Trim()){continue}
        if($line -notmatch '^(Wallpaper|IconFolder|WallpaperSource|WallpaperFit) "([^"]*)"$'){throw 'Workspace profile could not be read.'}
        $profile[$Matches[1]]=$Matches[2]
    }
    if($source -notmatch '(?m)^WallpaperSource ' -and $profile.Wallpaper){$profile.WallpaperSource='Picture'}
    $profile
}
function Save-WorkspaceProfile([string]$Root,[guid]$Id,[string]$Wallpaper,[string]$IconFolder,[string]$Original,[string]$WallpaperSource='',[string]$WallpaperFit='10'){
    $wallpaper=$Wallpaper.Trim();$iconFolder=$IconFolder.Trim()
    if(!$WallpaperSource){$WallpaperSource=if($wallpaper){'Picture'}else{'Default'}}
    if($WallpaperSource -notin @('Default','Windows','Picture') -or $WallpaperFit -notin @('0','2','6','10','22')){throw 'Choose a valid wallpaper source and fit.'}
    if($WallpaperSource -eq 'Picture' -and !$wallpaper){throw 'Choose a picture for this workspace.'}
    foreach($value in @($wallpaper,$iconFolder)){
        if($value.Length -ge 260 -or $value -match '["\x00-\x1f]'){throw 'Choose a path shorter than 260 characters without quotes or line breaks.'}
    }
    if($wallpaper){
        if(![IO.Path]::IsPathFullyQualified($wallpaper) -or ![IO.File]::Exists($wallpaper)){throw 'Choose an existing wallpaper image.'}
        Add-Type -AssemblyName System.Drawing
        $image=[Drawing.Image]::FromFile($wallpaper)
        $image.Dispose()
    }
    if($iconFolder -and $iconFolder -ine 'Desktop' -and (![IO.Path]::IsPathFullyQualified($iconFolder) -or ![IO.Directory]::Exists($iconFolder))){throw 'Choose an existing icon folder.'}
    $path=Get-WorkspaceProfilePath $Root $Id
    $mutex=[Threading.Mutex]::new($false,('Local\LiteStepWorkspaceProfile-'+$Id.ToString('N')))
    $locked=$false
    $temp=$path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try{
        try{$locked=$mutex.WaitOne(3000)}catch [Threading.AbandonedMutexException]{$locked=$true}
        if(!$locked){throw 'Another window is saving this workspace.'}
        if((Read-WorkspaceProfile $Root $Id).Original -cne $Original){throw 'This workspace changed. Reopen its settings before saving.'}
        $text=('Wallpaper "'+$wallpaper+'"')+[Environment]::NewLine+('IconFolder "'+$iconFolder+'"')+[Environment]::NewLine
        $text+=('WallpaperSource "'+$WallpaperSource+'"')+[Environment]::NewLine+('WallpaperFit "'+$WallpaperFit+'"')+[Environment]::NewLine
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
        [IO.File]::WriteAllText($temp,$text)
        if([IO.File]::Exists($path)){[IO.File]::Replace($temp,$path,[NullString]::Value)}else{[IO.File]::Move($temp,$path)}
    }finally{
        if([IO.File]::Exists($temp)){[IO.File]::Delete($temp)}
        if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()
    }
}
function Resolve-WorkspaceId([byte[]]$Current,[byte[]]$Listed){
    # Never guess the first desktop. A stale ID could expose another workspace's icons.
    if($Current.Length -ne 16 -or !$Listed.Length -or $Listed.Length%16 -or $Listed.Length -gt 16384){return}
    $id=[guid]::new($Current)
    if($id -eq [guid]::Empty){return}
    for($i=0;$i -lt $Listed.Length;$i+=16){
        if([guid]::new([byte[]]$Listed[$i..($i+15)]) -eq $id){return $id}
    }
}
function Get-WorkspaceFallbackId {
    $base='Software\Microsoft\Windows\CurrentVersion\Explorer'
    $key=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("$base\VirtualDesktops")
    if(!$key){return}
    $sessionKey=$null
    try{
        $session=[Diagnostics.Process]::GetCurrentProcess()
        try{$number=$session.SessionId}finally{$session.Dispose()}
        $sessionKey=[Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("$base\SessionInfo\$number\VirtualDesktops")
        $current=if($sessionKey){$sessionKey.GetValue('CurrentVirtualDesktop')}
        if($null -eq $current){$current=$key.GetValue('CurrentVirtualDesktop')}
        Resolve-WorkspaceId $current $key.GetValue('VirtualDesktopIDs')
    }finally{
        if($sessionKey){$sessionKey.Dispose()}
        $key.Dispose()
    }
}
function New-WorkspaceService {
    [LiteStep.Workspaces.NativeDesktops]::new()
}
function Sync-WorkspaceProfile([string]$Root,$Watch,$State,[switch]$Requested,[long]$RuntimeId=0,[long]$Resume=0){
    if(!$State.Ready){return}
    $now=[DateTime]::UtcNow
    # The selector and workspace backgrounds have independent retry schedules.
    # On a host replacement, do not reuse a COM proxy from the previous shell.
    $hostKey="$($State.Modules[0].Id)/$($State.ModuleWindow)"
    $origin="$hostKey/$RuntimeId"
    if($Watch.NativeOrigin -ne $origin -or $Watch.Resume -ne $Resume){
        if($Watch.NativeOrigin -and $Watch.NativeOrigin -ne $origin -and $Watch.Service){
            $previous=$Watch.Service;$Watch.Service=$null
            try{$previous.Dispose()}catch{}
        }
        $Watch.NativeOrigin=$origin;$Watch.Resume=$Resume
        $Watch.NativeRetry=$null;$Watch.NativeDelay=0;$Watch.SurfaceRetry=$null
    }
    try{
        if(!('LiteStep.Workspaces.NativeDesktops' -as [type])){Add-Type -Path (Join-Path $Root 'Native-Workspaces.cs')}
        $id=$null
        if($Requested -or $Watch.Service -or !$Watch.NativeRetry -or $now -ge $Watch.NativeRetry){
            try{
                if(!$Watch.Service){$Watch.Service=New-WorkspaceService}
                $id=$Watch.Service.Current
                $ids=$Watch.Service.List()
                if($ids -notcontains $id){throw 'Windows is changing desktops. Try again.'}
                $selected=[LiteStep.Workspaces.NativeDesktops]::ApplySelector($State.ModuleWindow,$id,$ids)
                if($selected -gt 0){
                    $Watch.Service.SwitchTo($ids[$selected-1])
                    $id=$Watch.Service.Current
                }
                $Watch.NativeRetry=$null;$Watch.NativeDelay=0
                $Watch.NativeError=''
            }catch{
                $cause=$_.Exception.GetBaseException()
                $reason=$cause.Message
                if($Watch.Service){
                    $previous=$Watch.Service;$Watch.Service=$null
                    try{$previous.Dispose()}catch{}
                }
                # Only persistent unsupported/interface/registration failures back off.
                # Transient failures (including a desktop change) keep the short retry.
                if($cause.HResult -in 0x80004001,0x80004002,0x80040154){
                    $Watch.NativeDelay=[Math]::Min(300,[Math]::Max(5,2*[int]$Watch.NativeDelay))
                }else{$Watch.NativeDelay=0}
                $Watch.NativeRetry=$now.AddSeconds([Math]::Max(5,[int]$Watch.NativeDelay))
                $id=$null
                if($Watch.NativeError -ne $reason){
                    Add-Content (Join-Path $Root 'workspace-status.log') ($now.ToString('o')+' Desktop switcher unavailable. Checking the Windows workspace ID. '+$reason)
                    $Watch.NativeError=$reason
                }
            }
        }
        if(!$id){
            # Reading the saved profile does not require the shell's switching service.
            if($Watch.DisabledHost -ne $hostKey){
                [void][LiteStep.Workspaces.NativeDesktops]::ApplySelector($State.ModuleWindow,[guid]::Empty,[guid[]]@())
                $Watch.DisabledHost=$hostKey
            }
            if($Watch.SurfaceRetry -gt $now){return}
            $id=Get-WorkspaceFallbackId
            if(!$id){return}
        }else{$Watch.DisabledHost=$null}
        if($Watch.SurfaceRetry -gt $now){return}
        $path=Get-WorkspaceProfilePath $Root $id
        $source=if([IO.File]::Exists($path)){[IO.File]::ReadAllText($path)}else{''}
        $key="$($State.Modules[0].Id)/$($State.ModuleWindow)/$id/$source"
        if($Watch.Key -ceq $key -and (!$Watch.Retry -or $Watch.Retry -gt $now)){return}
        $result=[LiteStep.Workspaces.NativeDesktops]::ApplySurface($State.ModuleWindow,$id)
        if(!$result){throw 'Desktop components did not confirm the workspace layout.'}
        $Watch.Key=$key
        $Watch.SurfaceRetry=$null
        $Watch.Retry=if($result -eq 2){$now.AddSeconds(5)}else{$null}
        $Watch.Error=''
    }catch{
        $Watch.Key='';$Watch.SurfaceRetry=$now.AddSeconds(5)
        $reason=$_.Exception.GetBaseException().Message
        if($Watch.Error -ne $reason){Add-Content (Join-Path $Root 'workspace-status.log') ($now.ToString('o')+' '+$reason);$Watch.Error=$reason}
    }
}
