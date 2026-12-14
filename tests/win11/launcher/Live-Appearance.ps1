# Shared v1 appearance transaction. Processes, desktop ownership, notification
# registrations and keyboard hooks remain alive throughout this operation.
function Initialize-SuiteAppearanceNative {
    if('SuiteAppearanceNative' -as [type]){return}
    Add-Type @'
using System;using System.Runtime.InteropServices;
public static class SuiteAppearanceNative {
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct Bang {
  public uint Size;public IntPtr Caller;
  [MarshalAs(UnmanagedType.ByValTStr,SizeConst=64)]public string Command;
  [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)]public string Arguments;
 }
 [StructLayout(LayoutKind.Sequential)]struct Copy {public IntPtr Type;public int Size;public IntPtr Data;}
 [DllImport("user32.dll",SetLastError=true)]static extern IntPtr SendMessageTimeout(IntPtr w,uint m,IntPtr a,IntPtr b,uint flags,uint time,out IntPtr result);
 public static bool RefreshModules(IntPtr w){IntPtr result;return SendMessageTimeout(w,0x8060,IntPtr.Zero,IntPtr.Zero,2,10000,out result)!=IntPtr.Zero&&result!=IntPtr.Zero;}
 public static bool RefreshTaskbar(IntPtr w){
  var bang=new Bang();bang.Size=(uint)Marshal.SizeOf(typeof(Bang));bang.Command="!Refresh";bang.Arguments="";
  IntPtr data=Marshal.AllocHGlobal((int)bang.Size),packet=Marshal.AllocHGlobal(Marshal.SizeOf(typeof(Copy)));
  try{Marshal.StructureToPtr(bang,data,false);var copy=new Copy{Type=new IntPtr(33284),Size=(int)bang.Size,Data=data};Marshal.StructureToPtr(copy,packet,false);IntPtr result;return SendMessageTimeout(w,0x4a,IntPtr.Zero,packet,2,10000,out result)!=IntPtr.Zero&&result!=IntPtr.Zero;}
  finally{Marshal.FreeHGlobal(packet);Marshal.FreeHGlobal(data);}
 }
}
'@
}
function Write-SuiteAppearanceFile([string]$Path,[string]$Text){
    $temp=$Path+'.'+$PID+'.appearance.tmp'
    $backup=$temp+'.backup'
    try{[IO.File]::WriteAllText($temp,$Text);if(Test-Path -LiteralPath $Path){[IO.File]::Replace($temp,$Path,$backup)}else{[IO.File]::Move($temp,$Path)}}finally{foreach($file in @($temp,$backup)){if(Test-Path -LiteralPath $file){Remove-Item -LiteralPath $file}}}
}
function Invoke-SuiteLiveAppearance([string]$Root,[string]$Config){
    . (Join-Path $PSScriptRoot 'Module-Support.ps1')
    Assert-SuiteCapabilities $Root @('live-appearance-v1')
    $state=Get-DesktopSession $Root
    if($state.Stopped){return 'Settings saved. Start LiteStep to use them.'}
    if(-not $state.Ready -or $state.Generated){throw 'Live appearance requires the running v1 desktop.'}
    if((Get-TaskbarRCValue ([IO.File]::ReadAllText($Config)) 'ThemeFormatVersion' '') -ne '1'){throw 'Live appearance currently supports v1 themes. Legacy previews still need Reload.'}
    if([LiteStepSessionNative]::GetProp($state.ModuleWindow,'LiteStep.LiveAppearanceReady') -eq [IntPtr]::Zero){throw 'The running desktop needs the updated appearance service.'}
    $mutex=New-Object Threading.Mutex($false,'Local\LiteStepAppearanceUpdate');$locked=$false;$before=[ordered]@{};$changed=$false
    try{
        try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true};if(-not $locked){throw 'Another appearance update is running.'}
        $real=Test-TraySessionActive $Root
        $activeModules=Join-Path $Root $(if($real){'desktop-menu-preview/tray-session.rc'}else{'desktop-menu-preview/step.rc'})
        if((Get-TaskbarRCValue ([IO.File]::ReadAllText($activeModules)) 'DesktopThemeFormatVersion' '') -ne '1'){throw 'Start a v1 theme before applying appearance live.'}
        $plan=Sync-SuiteTrayLayout $Root $Config -PlanOnly
        $taskPath=if($real){Join-Path $Root 'tray-taskbar.rc'}else{
            $ledger=Get-Content -LiteralPath (Join-Path $Root 'preview-session.json') -Raw | ConvertFrom-Json
            [string]$ledger.Config
        }
        if(-not $taskPath -or -not(Test-Path -LiteralPath $taskPath)){throw 'The active taskbar configuration is unavailable.'}
        $base=[IO.Path]::GetFullPath($Root).TrimEnd('\')+'\';$taskPath=[IO.Path]::GetFullPath($taskPath)
        if(-not $taskPath.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw 'The active configuration is outside this LiteStep installation.'}
        if((Get-TaskbarRCValue ([IO.File]::ReadAllText($taskPath)) 'GlassMetricsEnabled' 'false') -ne
           (Get-TaskbarRCValue $plan.Taskbar 'GlassMetricsEnabled' 'false')){throw 'Changing GlassMetricsEnabled requires a desktop reload.'}
        if((Get-TaskbarRCValue ([IO.File]::ReadAllText($taskPath)) 'WindowDecorationsEnabled' 'false') -ne
           (Get-TaskbarRCValue $plan.Taskbar 'WindowDecorationsEnabled' 'false')){throw 'Changing WindowDecorationsEnabled requires a desktop reload.'}
        if((Get-TaskbarRCValue ([IO.File]::ReadAllText($taskPath)) 'WindowSkinEnabled' 'false') -ne
           (Get-TaskbarRCValue $plan.Taskbar 'WindowSkinEnabled' 'false')){throw 'Changing WindowSkinEnabled requires a desktop reload.'}
        $files=[ordered]@{};$files[$plan.ModulePath]=$plan.Modules;$files[$plan.TaskbarPath]=$plan.Taskbar;$files[$taskPath]=$plan.Taskbar
        $files[(Join-Path $Root 'session-theme.rc')]=[IO.File]::ReadAllText($Config)
        if($real){
            . (Join-Path $PSScriptRoot 'Desktop-Tools.ps1')
            $moduleText=ConvertTo-SuiteSessionHotkeys $plan.Modules $Root
            $moduleText=Set-TaskbarRCValue $moduleText 'SampleTrayOverflowAction' $(if((Get-TaskbarRCValue $plan.Taskbar 'TaskbarY' '') -match '100%'){'SizeUp'}else{'SizeDown'})
            $files[$activeModules]=$moduleText
        }
        # The bounded v1 profile keeps the loaded module set unchanged. A font,
        # palette or geometry update cannot turn into a shell replacement.
        $current=[IO.File]::ReadAllText($activeModules)
        foreach($key in @('DesktopPreviewClock','DesktopPreviewLabel','DesktopPreviewIcon','DesktopPreviewTray','DesktopPreviewKeyboard','DesktopPreviewAudioMedia')){
            if((Get-TaskbarRCValue $current $key '') -ne (Get-TaskbarRCValue $plan.Modules $key '')){throw "Changing $key requires a normal reload; appearance was not changed."}
        }
        foreach($path in $files.Keys){$before[$path]=if(Test-Path -LiteralPath $path){[IO.File]::ReadAllText($path)}else{$null}}
        Initialize-SuiteAppearanceNative
        $core=[LiteStepSessionNative]::Find($state.Taskbar[0].Id,'TApplication')
        if($core -eq [IntPtr]::Zero){throw 'The active LiteStep core could not be found.'}
        foreach($path in $files.Keys){$changed=$true;Write-SuiteAppearanceFile $path $files[$path]}
        if(-not [SuiteAppearanceNative]::RefreshTaskbar($core) -or -not [SuiteAppearanceNative]::RefreshModules($state.ModuleWindow)){throw 'A component did not acknowledge the appearance update.'}
        $after=Get-DesktopSession $Root
        if($after.Taskbar[0].Id -ne $state.Taskbar[0].Id -or $after.Modules[0].Id -ne $state.Modules[0].Id){throw 'The desktop changed while applying appearance.'}
        return 'Appearance applied. LiteStep stayed running.'
    }catch{
        $problem=$_.Exception.Message
        if($changed){
            try{foreach($path in $before.Keys){if($null -ne $before[$path]){Write-SuiteAppearanceFile $path $before[$path]}elseif(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path}};[void][SuiteAppearanceNative]::RefreshTaskbar($core);[void][SuiteAppearanceNative]::RefreshModules($state.ModuleWindow);$problem+=' Previous appearance restored.'}catch{$problem+=' Appearance recovery failed: '+$_.Exception.Message}
        }
        throw $problem
    }finally{if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()}
}

