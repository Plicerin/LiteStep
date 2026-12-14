param([switch]$CheckOnly,[switch]$AutoStart,[string]$RenderPath,[switch]$FramePreview)
if(Test-Path (Join-Path $PSScriptRoot 'STAGING-ONLY.json')){
 if($AutoStart){throw 'Staging cannot start a desktop.'}
 $FramePreview=$true
}
if($FramePreview -and $AutoStart){throw 'Frame preview cannot start the desktop.'}
$ErrorActionPreference='Stop';$root=$PSScriptRoot
. (Join-Path $root 'Background-Process.ps1')
if($CheckOnly){foreach($name in @('Start-Tray-Session.ps1','Desktop-Session.ps1','Theme-Author-UI.ps1','Slate-Dock.ps1','Launcher-Services.ps1','Launcher-UI.ps1','Launcher-Accessibility.ps1','Launcher-Readiness-UI.ps1','Launcher-Readiness.ps1','First-Run.ps1','Settings-Backup.ps1','Theme-Portability.ps1','Theme-Package.ps1','Stability-Report.ps1','Release-Checklist.ps1','Diagnostic-Timeline.ps1','Launcher-Frame.ps1','Launcher-Frame.cs','SlateLauncherFrame.dll','Module-Preferences.ps1','Decoration-Preferences.ps1','Decoration-Status.ps1','Decoration-Status-UI.ps1','Decoration-Status-Worker.ps1','Decoration-Compatibility.ps1','Decoration-Compatibility.cs','Suite-Update.ps1')){if(-not(Test-Path (Join-Path $root $name))){throw "Missing launcher component: $name"}};return}
if($PSVersionTable.PSVersion.Major -lt 7){if($AutoStart){throw 'Sign-in startup requires PowerShell 7'};$previewArg=if($FramePreview){' -FramePreview'}else{''};$null=Start-SuiteBackgroundProcess "$env:ProgramFiles/PowerShell/7/pwsh.exe" ('-NoProfile -STA -File "'+$PSCommandPath+'"'+$previewArg) $root;return}
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
. "$root/Desktop-Session.ps1"
. "$root/Theme-V1.ps1"
. "$root/Slate-Dock.ps1"
Add-Type @'
using System;using System.Runtime.InteropServices;
public static class LiteStepLauncherWindow {
 delegate bool EnumProc(IntPtr window,IntPtr parameter);
 [DllImport("user32.dll")]static extern bool EnumWindows(EnumProc callback,IntPtr parameter);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr GetProp(IntPtr w,string name);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern bool SetProp(IntPtr w,string name,IntPtr value);
 public static IntPtr FindLauncher(){IntPtr found=IntPtr.Zero;EnumWindows((w,p)=>{if(GetProp(w,"LiteStep.MainLauncher.1")!=IntPtr.Zero){found=w;return false;}return true;},IntPtr.Zero);return found;}
 [DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr w,int command);
 [DllImport("user32.dll")]public static extern bool SetForegroundWindow(IntPtr w);
}
'@
. "$root/Launcher-Services.ps1"
. "$root/Launcher-UI.ps1"
$mutexName=if($FramePreview){'Local\LiteStepLauncherFramePreview'}else{'Local\LiteStepMainLauncher'}
$mutex=[Threading.Mutex]::new($false,$mutexName);$locked=$false
try{
 if(-not $RenderPath){
  try{$locked=$mutex.WaitOne(0)}catch [Threading.AbandonedMutexException]{$locked=$true}
  if(-not $locked){if(-not $AutoStart -and -not $FramePreview){$w=[LiteStepLauncherWindow]::FindLauncher();if($w -ne [IntPtr]::Zero){[void][LiteStepLauncherWindow]::ShowWindow($w,9);[void][LiteStepLauncherWindow]::SetForegroundWindow($w)}};return}
 }
 Show-LiteStepLauncher $root -AutoStart:$AutoStart -RenderPath $RenderPath -FramePreview:$FramePreview
}finally{if($locked){$mutex.ReleaseMutex()};$mutex.Dispose()}
