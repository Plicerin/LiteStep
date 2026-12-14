# Shared layout is optional for older test packages.
if(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'Tray-Layout.ps1')) {
    . (Join-Path $PSScriptRoot 'Taskbar-Controls.ps1')
    . (Join-Path $PSScriptRoot 'Tray-Layout.ps1')
}
# Windows PowerShell 5.1; native preview hosts, one user-facing session.
if (-not ('LiteStepSessionNative' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class LiteStepSessionNative {
    delegate bool EnumProc(IntPtr window,IntPtr parameter);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc callback,IntPtr parameter);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window,out uint pid);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr window,StringBuilder text,int length);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr window,string name);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window,uint message,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(uint access,bool inherit,uint pid);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle,uint timeout);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr handle,out uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    public static IntPtr Find(uint pid,string cls) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((window,p)=>{uint owner;GetWindowThreadProcessId(window,out owner);
            if(owner==pid){var text=new StringBuilder(128);GetClassName(window,text,128);if(text.ToString()==cls){found=window;return false;}}
            return true;},IntPtr.Zero);return found;
    }
    public static bool IsCurrent(IntPtr window,uint pid,string cls,bool module) {
        uint owner;
        if(window==IntPtr.Zero || GetWindowThreadProcessId(window,out owner)==0 || owner!=pid)return false;
        var name=new StringBuilder(128);
        if(GetClassName(window,name,128)==0 || name.ToString()!=cls)return false;
        return module ? GetProp(window,"LiteStepPreviewReady")!=IntPtr.Zero : IsWindowVisible(window);
    }
    public static bool WaitClean(IntPtr process) {
        try {uint code;return process!=IntPtr.Zero&&WaitForSingleObject(process,10000)==0&&GetExitCodeProcess(process,out code)&&code==0;}
        finally {if(process!=IntPtr.Zero)CloseHandle(process);}
    }
}
'@
}
function Test-DesktopModulesInstalled([string]$Directory) {
    Test-Path -LiteralPath (Join-Path $Directory 'desktop-menu-preview') -PathType Container
}
function Test-VWMPreviewInstalled([string]$Directory) {
    # Keep the optional module installed while allowing single-desktop sessions.
    (Test-Path -LiteralPath (Join-Path $Directory 'vwm-preview') -PathType Container) -and
        -not (Test-Path -LiteralPath (Join-Path $Directory 'vwm-preview/DISABLED'))
}
function Get-DesktopSession([string]$Directory) {
    $taskPath=Join-Path $Directory 'litestep.exe'
    $modulePath=Join-Path $Directory 'desktop-menu-preview/popup-module-host.exe'
    $vwmPath=Join-Path $Directory 'vwm-preview/vwm-test-host.exe'
    $vwm=@(Get-Process vwm-test-host -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $vwmPath})
    $vwmWindow=[IntPtr]::Zero
    if($vwm.Count -eq 1){$vwmWindow=[LiteStepSessionNative]::Find($vwm[0].Id,'LiteStepVWMPreview')}
    $task=@(Get-Process litestep -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $taskPath})
    $modules=@(Get-Process popup-module-host -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $modulePath})
    $taskWindow=[IntPtr]::Zero;$moduleWindow=[IntPtr]::Zero
    if($task.Count -eq 1){$taskWindow=[LiteStepSessionNative]::Find($task[0].Id,'LSnPane')}
    if($modules.Count -eq 1){$moduleWindow=[LiteStepSessionNative]::Find($modules[0].Id,'LiteStepOriginalPopupTest')}
    $generated=$moduleWindow -ne [IntPtr]::Zero -and [LiteStepSessionNative]::GetProp($moduleWindow,'LiteStepGeneratedPreview') -ne [IntPtr]::Zero
    $ready=$taskWindow -ne [IntPtr]::Zero -and [LiteStepSessionNative]::IsWindowVisible($taskWindow)
    if(Test-DesktopModulesInstalled $Directory){
        $ready=$ready -and $moduleWindow -ne [IntPtr]::Zero -and [LiteStepSessionNative]::GetProp($moduleWindow,'LiteStepPreviewReady') -ne [IntPtr]::Zero
    }
    if($generated){
        $ready=[LiteStepSessionNative]::GetProp($moduleWindow,'LiteStepPreviewReady') -ne [IntPtr]::Zero
        if([LiteStepSessionNative]::GetProp($moduleWindow,'LiteStepGeneratedTaskbar') -ne [IntPtr]::Zero){$ready=$ready -and $taskWindow -ne [IntPtr]::Zero -and [LiteStepSessionNative]::IsWindowVisible($taskWindow)}
    }
    if(-not $generated -and (Test-VWMPreviewInstalled $Directory)){
        $ready=$ready -and $vwmWindow -ne [IntPtr]::Zero -and [LiteStepSessionNative]::GetProp($vwmWindow,'LiteStepPreviewReady') -ne [IntPtr]::Zero
    }
    [pscustomobject]@{VWM=$vwm;VWMWindow=$vwmWindow;Taskbar=$task;Modules=$modules;TaskWindow=$taskWindow;ModuleWindow=$moduleWindow;Generated=$generated;Ready=$ready;Stopped=($task.Count -eq 0 -and $modules.Count -eq 0 -and $vwm.Count -eq 0)}
}
function Wait-DesktopSession([string]$Directory) {
    $deadline=[DateTime]::UtcNow.AddSeconds(15)
    do {
        $state=Get-DesktopSession $Directory
        if($state.Ready){return $state}
        Start-Sleep -Milliseconds 100
    } while([DateTime]::UtcNow -lt $deadline)
    throw 'The desktop preview did not become ready. See session-taskbar.log, session-modules.log and session-vwm.log.'
}
function Stop-DesktopSessionCore([string]$Directory) {
    # Rediscover the current module PID: its own Reload modules button replaces it.
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    do {
        $state=Get-DesktopSession $Directory
        foreach($process in $state.VWM) {
            $window=[LiteStepSessionNative]::Find($process.Id,'LiteStepVWMPreview')
            if($window -ne [IntPtr]::Zero) {
                $watch=[LiteStepSessionNative]::OpenProcess(0x101000,$false,$process.Id)
                [void][LiteStepSessionNative]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
                if(-not [LiteStepSessionNative]::WaitClean($watch)){throw 'The virtual desktop preview did not exit cleanly.'}
            }
        }
        foreach($process in $state.Modules) {
            $window=[LiteStepSessionNative]::Find($process.Id,'LiteStepOriginalPopupTest')
            if($window -ne [IntPtr]::Zero) {
                $watch=[LiteStepSessionNative]::OpenProcess(0x101000,$false,$process.Id)
                [void][LiteStepSessionNative]::PostMessage($window,0x10,[IntPtr]::Zero,[IntPtr]::Zero)
                if(-not [LiteStepSessionNative]::WaitClean($watch)){throw 'The module preview did not exit cleanly.'}
            }
        }
        foreach($process in $state.Taskbar) {
            $window=[LiteStepSessionNative]::Find($process.Id,'TApplication')
            if($window -eq [IntPtr]::Zero){throw 'Cannot find the owned taskbar control window.'}
            $watch=[LiteStepSessionNative]::OpenProcess(0x101000,$false,$process.Id)
            # LiteStep's existing !Quit route is LM_RECYCLE / LR_QUIT, not shell shutdown.
            [void][LiteStepSessionNative]::PostMessage($window,9260,[IntPtr]2,[IntPtr]::Zero)
            if(-not [LiteStepSessionNative]::WaitClean($watch)){throw 'The taskbar preview did not exit cleanly.'}
        }
        if((Get-DesktopSession $Directory).Stopped){return}
        Start-Sleep -Milliseconds 100
    } while([DateTime]::UtcNow -lt $deadline)
    throw 'A preview replacement is still starting; try Stop again.'
}
function Test-DesktopSessionConfig([string]$Directory,[string]$Config) {
    & (Join-Path $Directory 'Assert-PreviewBuild.ps1') -Directory $Directory
    if((Test-DesktopModulesInstalled $Directory) -and -not (Test-Path -LiteralPath (Join-Path $Directory 'desktop-menu-preview/popup-module-host.exe'))){throw 'Desktop modules are not installed.'}
    if(Test-VWMPreviewInstalled $Directory){
        foreach($file in @('vwm-test-host.exe','nVWM-preview.dll','vwm-recovery.exe','lsapi.dll','step.rc')){
            if(-not (Test-Path -LiteralPath (Join-Path $Directory ('vwm-preview/'+$file)))){throw ('Virtual desktop preview is incomplete: '+$file)}
        }
    }
    $info=New-Object System.Diagnostics.ProcessStartInfo
    $info.FileName=Join-Path $Directory 'litestep.exe';$info.WorkingDirectory=$Directory
    $info.UseShellExecute=$false;$info.CreateNoWindow=$true
    $info.Arguments='-previewcheck "'+$Config+'"'
    $check=[System.Diagnostics.Process]::Start($info)
    try {
        if(-not $check.WaitForExit(10000)){ $check.Kill();throw 'Taskbar preflight timed out.' }
        if($check.ExitCode -ne 0){throw "Taskbar preflight refused this configuration (code $($check.ExitCode))."}
    } finally {$check.Dispose()}
}
function Test-TraySessionActive([string]$Directory) {
    $path=Join-Path $Directory 'tray-session.exe'
    foreach($p in @(Get-Process tray-session -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $path})){
        $w=[LiteStepSessionNative]::Find($p.Id,'LiteStepTraySessionControl')
        if($w -ne [IntPtr]::Zero -and [LiteStepSessionNative]::GetProp($w,'LiteStepTraySessionActive') -ne [IntPtr]::Zero){return $true}
    }
    return $false
}
function Invoke-DesktopSession([ValidateSet('Start','Reload','Stop')][string]$Action,[string]$Directory,[string]$Config,[string]$GeneratedPreview='') {
    $Directory=(Resolve-Path -LiteralPath $Directory).Path
    if($Action -ne 'Stop' -and (Test-Path (Join-Path $Directory 'settings-restore-journal.json'))){throw 'Recover the interrupted settings restore before starting or reloading LiteStep.'}
    if($Action -ne 'Stop' -and (Test-TraySessionActive $Directory)){throw 'Use Return to Explorer in the real tray session before starting or reloading the preview.'}
    $sha=[Security.Cryptography.SHA256]::Create()
    try {$key=[BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Directory.ToLowerInvariant()))).Replace('-','')}finally{$sha.Dispose()}
    $mutex=New-Object Threading.Mutex($false,('Local\LiteStepDesktopSession-'+$key))
    $locked=$false
    try {
        try {$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
        if(-not $locked){throw 'Another preview start, reload or stop is in progress.'}
        if($Action -eq 'Stop'){
            $stopRequest=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,'Local\LiteStepSessionStopRequested')
            try{[void]$stopRequest.Set()}finally{$stopRequest.Dispose()}
            if(Test-TraySessionActive $Directory){
                foreach($p in @(Get-Process tray-session -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq (Join-Path $Directory 'tray-session.exe')})){
                    $w=[LiteStepSessionNative]::Find($p.Id,'LiteStepTraySessionControl')
                    if($w -ne [IntPtr]::Zero){[void][LiteStepSessionNative]::PostMessage($w,0x111,[IntPtr]2,[IntPtr]::Zero)}
                }
                $deadline=[DateTime]::UtcNow.AddSeconds(45)
                while(Test-TraySessionActive $Directory){if([DateTime]::UtcNow -ge $deadline){throw 'Explorer recovery is still running. See the real tray controller.'};Start-Sleep -Milliseconds 200}
            }
            Stop-DesktopSessionCore $Directory;return
        }
        $state=Get-DesktopSession $Directory
        if($Action -eq 'Start' -and $state.Ready -and -not $state.Generated -and -not $GeneratedPreview){return $state}
        $foreign=@(Get-Process litestep -ErrorAction SilentlyContinue | Where-Object {$_.Path -ne (Join-Path $Directory 'litestep.exe')})
        if($foreign.Count){throw 'Another LiteStep installation is running. Close it before starting this preview.'}
        # Verify the installed binaries before interrupting an existing session.
        & (Join-Path $Directory 'Assert-PreviewBuild.ps1') -Directory $Directory
        $generated=$null
        if($GeneratedPreview){
            . (Join-Path $Directory 'Theme-Preview.ps1')
            $generated=Read-ThemePreview $Directory $GeneratedPreview;$Config=$generated.TaskConfig
        }else{
            if(-not (Test-Path -LiteralPath $Config)){throw 'Taskbar configuration is missing.'}
            if(Get-Command Sync-SuiteTrayLayout -ErrorAction SilentlyContinue){$Config=Sync-SuiteTrayLayout $Directory $Config}
        }
        if(-not $state.Stopped){Stop-DesktopSessionCore $Directory}
        # LiteStep preflight shares the native singleton mutex; it must run after Stop.
        if($Config){Test-DesktopSessionConfig $Directory $Config}
        try {
            if($Config){
            $info=New-Object System.Diagnostics.ProcessStartInfo
            $info.FileName=Join-Path $Directory 'litestep.exe';$info.WorkingDirectory=$Directory
            $info.UseShellExecute=$false;$info.CreateNoWindow=$true
            $info.Arguments='-preview -nostartup "'+$Config+'"'
            $info.EnvironmentVariables['LITESTEP_TRACE_FILE']=Join-Path $Directory 'session-taskbar.log'
            $process=[System.Diagnostics.Process]::Start($info);$process.Dispose()
            }
            if(Test-DesktopModulesInstalled $Directory){
            $folder=Join-Path $Directory 'desktop-menu-preview'
            $arguments=if($generated){'--generated-preview "'+$generated.ModuleConfig+'"'}else{'--preview-desktop'}
            $process=Start-Process (Join-Path $folder 'popup-module-host.exe') -ArgumentList $arguments -WorkingDirectory $folder -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $Directory 'session-modules.log') -RedirectStandardError (Join-Path $Directory 'session-modules-error.log')
            $process.Dispose()
            }
            if(-not $generated -and (Test-VWMPreviewInstalled $Directory)){
                $folder=Join-Path $Directory 'vwm-preview'
                $process=Start-Process (Join-Path $folder 'vwm-test-host.exe') -WorkingDirectory $folder -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $Directory 'session-vwm.log') -RedirectStandardError (Join-Path $Directory 'session-vwm-error.log')
                $process.Dispose()
            }
            $ready=Wait-DesktopSession $Directory
            $ledger=Join-Path $Directory 'preview-session.json'
            [IO.File]::WriteAllText(($ledger+'.tmp'),(@{Config=$Config;GeneratedPreview=$GeneratedPreview} | ConvertTo-Json))
            Move-Item -LiteralPath ($ledger+'.tmp') -Destination $ledger -Force
            return $ready
        } catch {
            $problem=$_.Exception.Message
            try {Stop-DesktopSessionCore $Directory}catch {$problem+=' Cleanup: '+$_.Exception.Message}
            throw $problem
        }
    } finally {if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()}
}
