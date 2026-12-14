# Display inventory excludes work areas: reserving our own bar must not trigger a reload.
function Get-SuiteDisplaySignature {
    if(-not ('SuiteDisplayInventory' -as [type])){
        Add-Type @'
using System;using System.Collections.Generic;using System.Runtime.InteropServices;
public static class SuiteDisplayInventory {
 [StructLayout(LayoutKind.Sequential)] struct Rect {public int Left,Top,Right,Bottom;}
 [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct Info {
  public int Size;public Rect Bounds,Work;public uint Flags;
  [MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)]public string Device;
 }
 delegate bool MonitorProc(IntPtr monitor,IntPtr dc,IntPtr rect,IntPtr data);
 [DllImport("user32.dll")]static extern bool EnumDisplayMonitors(IntPtr dc,IntPtr clip,MonitorProc proc,IntPtr data);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern bool GetMonitorInfo(IntPtr monitor,ref Info info);
 [DllImport("user32.dll")]static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr CreateWindowEx(int ex,string cls,string title,int style,int x,int y,int w,int h,IntPtr parent,IntPtr menu,IntPtr instance,IntPtr data);
 [DllImport("user32.dll")]static extern uint GetDpiForWindow(IntPtr window);
 [DllImport("user32.dll")]static extern bool DestroyWindow(IntPtr window);
 public static string Read(){
  var old=SetThreadDpiAwarenessContext(new IntPtr(-4));var entries=new List<string>();
  try {
   bool ok=EnumDisplayMonitors(IntPtr.Zero,IntPtr.Zero,(m,dc,r,p)=>{
    var info=new Info();info.Size=Marshal.SizeOf(typeof(Info));if(!GetMonitorInfo(m,ref info))return false;
    var b=info.Bounds;if(b.Right<=b.Left||b.Bottom<=b.Top)return false;
    var w=CreateWindowEx(0,"STATIC","",0,b.Left+(b.Right-b.Left)/2,b.Top+(b.Bottom-b.Top)/2,1,1,IntPtr.Zero,IntPtr.Zero,IntPtr.Zero,IntPtr.Zero);
    uint dpi=0;try{if(w!=IntPtr.Zero)dpi=GetDpiForWindow(w);}finally{if(w!=IntPtr.Zero)DestroyWindow(w);}
    if(dpi==0)return false;
    entries.Add(info.Device+":"+b.Left+","+b.Top+","+b.Right+","+b.Bottom+":"+info.Flags+":"+dpi);return true;
   },IntPtr.Zero);
   if(!ok||entries.Count==0)throw new Exception("Display information is temporarily unavailable");
   entries.Sort(StringComparer.Ordinal);return string.Join(";",entries.ToArray());
  }finally{SetThreadDpiAwarenessContext(old);}
 }
}
'@
    }
    [SuiteDisplayInventory]::Read()
}
function New-SuiteDisplayWatch {
    @{Session='';Applied='';Candidate='';Since=0L;Failed='';Attempts=0;RetryAt=0L}
}
function Test-SuiteDisplayRefresh($Watch,[string]$Signature,[string]$Session,[long]$Now) {
    if(-not $Signature){$Watch.Candidate='';return $false}
    # A manual start/stop or replacement establishes a new baseline. Never restart
    # a stopped desktop merely because its display changed in the meantime.
    if(-not $Session -or $Session -ne $Watch.Session){
        $Watch.Session=$Session;$Watch.Applied=$Signature;$Watch.Candidate='';$Watch.Failed='';$Watch.Attempts=0;$Watch.RetryAt=0L;return $false
    }
    if($Signature -eq $Watch.Applied){$Watch.Candidate='';$Watch.Failed='';$Watch.Attempts=0;$Watch.RetryAt=0L;return $false}
    if($Signature -ne $Watch.Failed){$Watch.Attempts=0;$Watch.RetryAt=0L}
    if($Signature -eq $Watch.Failed -and ($Watch.Attempts -ge 3 -or $Now -lt $Watch.RetryAt)){return $false}
    if($Signature -ne $Watch.Candidate){$Watch.Candidate=$Signature;$Watch.Since=$Now;return $false}
    if($Now-$Watch.Since -lt 2000){return $false}
    # Driver changes can briefly reject a refresh even after the geometry settles.
    # Retry twice, with backoff, then wait for a new layout or manual restart.
    $Watch.Failed=$Signature
    ++$Watch.Attempts;$Watch.RetryAt=$Now+$(if($Watch.Attempts -eq 1){5000L}else{15000L})
    return $true
}
function Get-SuiteDisplaySessionKey($State,[bool]$Real) {
    if(-not $State.Ready){return ''}
    return ('{0}:{1}:{2}' -f $Real,$State.Taskbar[0].Id,($State.Modules.Id -join ','))
}
function Wait-SuiteDisplaySupervisor {
    # Stop waits for recovery; also wait for its PowerShell supervisor to release
    # the launcher mutex before dispatching the new real session.
    $mutex=New-Object Threading.Mutex($false,'Local\LiteStepTraySessionLauncher')
    try{
        try{$locked=$mutex.WaitOne(15000)}catch [Threading.AbandonedMutexException]{$locked=$true}
        if(-not $locked){throw 'The previous desktop session is still finishing recovery.'}
        $mutex.ReleaseMutex()
    }finally{$mutex.Dispose()}
}
function Restart-SuiteDisplayLayout([string]$Root,[string]$Config,[bool]$Real,[int]$TimeoutSeconds=40) {
    if(-not $Real){return Invoke-DesktopSession Reload $Root $Config}
    Invoke-DesktopSession Stop $Root
    Wait-SuiteDisplaySupervisor
    try{
        & (Join-Path $Root 'Start-Tray-Session.ps1') -Root $Root -Config $Config -Start
        $deadline=[DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
        do{
            $state=Get-DesktopSession $Root
            if($state.Ready -and (Test-TraySessionActive $Root)){return $state}
            Start-Sleep -Milliseconds 200
        }while([DateTime]::UtcNow -lt $deadline)
        throw 'The desktop did not become ready after the display change.'
    }catch{
        Invoke-DesktopSession Stop $Root
        throw
    }
}
