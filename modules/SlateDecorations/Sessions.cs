using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

internal static class Protocol {
    internal static void Write(string path,string text,bool unicode=false){
        string temp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        File.WriteAllText(temp,text,unicode?Encoding.Unicode:new UTF8Encoding(false));
        try { for(int i=0;;++i)try {if(File.Exists(path))File.Replace(temp,path,null);else File.Move(temp,path);return;}catch(IOException){if(i>=49)throw;Thread.Sleep(10);} }
        finally {if(File.Exists(temp))File.Delete(temp);}
    }
    internal static string Read(string path){try {using(var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))using(var r=new StreamReader(f))return r.ReadToEnd();}catch(IOException){return "";}}
    internal static string State(string text,string request){var lines=text.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);return lines.Length==2&&lines[1]==request?lines[0]:null;}
    internal static string Quote(string value){var b=new StringBuilder("\"");int slash=0;foreach(char c in value){if(c=='\\'){slash++;continue;}b.Append('\\',c=='"'?slash*2+1:slash);slash=0;b.Append(c);}b.Append('\\',slash*2);return b.Append('"').ToString();}
    internal static string Ini(string path,string key){foreach(var line in Read(path).Split('\n')){var s=line.Trim();int eq=s.IndexOf('=');if(eq>0&&s.Substring(0,eq).Equals(key,StringComparison.OrdinalIgnoreCase))return s.Substring(eq+1);}return "";}
}

internal abstract class DecorationSession {
    internal readonly string Name,DirectoryPath;
    internal string ThemeFile;
    internal bool Enabled,Busy,Attempted,Applied,PendingCleanup;
    internal bool RetryPreflight;
    internal long HostMs,AcknowledgementMs;
    internal virtual bool CanReattach {get{return false;}}
    internal string Status="Disabled. No application has been changed.";
    internal Action Changed=delegate{};
    protected IntPtr target;
    protected uint pid,tid;
    protected long birth;
    readonly SemaphoreSlim serial=new SemaphoreSlim(1,1);
    CancellationTokenSource operation=new CancellationTokenSource();
    string applyRequest;
    readonly HashSet<string> requests=new HashSet<string>();
    protected string Here(string leaf){return Path.Combine(DirectoryPath,leaf);}
    protected DecorationSession(string name,string folder){Name=name;DirectoryPath=folder;}
    internal virtual bool SameTarget(){try{using(var p=Process.GetProcessById((int)pid))return Native.IsWindow(target)&&Native.Pid(target)==pid&&p.StartTime.ToUniversalTime().Ticks==birth;}catch{return false;}}
    internal static bool HasCaptionSurface(IntPtr window,string app){
        bool found=false;string cls=app=="Explorer"?"LiteStep.Explorer.CaptionControls.1":"LiteStep.Notepad.CaptionControls.3";
        Native.EnumChildWindows(window,(w,p)=>{if(Native.Class(w)==cls&&Native.GetParent(w)==window)found=true;return !found;},IntPtr.Zero);return found;
    }
    protected virtual bool HasLiveSurface(){return HasCaptionSurface(target,Name);}
    protected void Remember(IntPtr w){target=w;tid=Native.GetWindowThreadProcessId(w,out pid);using(var p=Process.GetProcessById((int)pid))birth=p.StartTime.ToUniversalTime().Ticks;}
    protected string Command(string action){string request=action+" combined-"+Guid.NewGuid().ToString("N");Protocol.Write(Here("command.txt"),request+"\n");requests.Add(request);return request;}
    bool Stopped(){string text=Protocol.Read(Here("preview-status.txt"));return requests.Any(r=>Protocol.State(text,r)=="stopped");}
    protected void DescribeTarget(string folder,bool automatic=false){using(var p=Process.GetCurrentProcess())Protocol.Write(Here("target.ini"),"[Target]\r\nWindow="+target.ToInt64()+"\r\nPid="+pid+"\r\nThread="+tid+"\r\nCreated="+new DateTime(birth,DateTimeKind.Utc).ToFileTimeUtc()+"\r\nControllerPid="+p.Id+"\r\nControllerCreated="+p.StartTime.ToUniversalTime().ToFileTimeUtc()+"\r\nAutomatic="+(automatic?"1":"0")+"\r\nFolder="+folder+"\r\n",true);}
    protected abstract Task OpenTarget(CancellationToken token);
    protected abstract Task Preflight(CancellationToken token);
    protected abstract string Host {get;}
    protected virtual string HostFile {get{return Here(Host);}}
    protected virtual string HostArguments {get{return "--attach-window "+target.ToInt64();}}
    // These exit paths in the bundled native hosts return BEFORE calling
    // InitializeXamlDiagnosticsEx. A diagnostics-call failure is ambiguous:
    // Explorer 7 and Notepad 10 must retain cleanup ownership.
    internal static bool RejectedBeforeInjection(string app,int code){
        if(app=="Explorer")return code>=1&&code<=6||code==14;
        if(app=="Notepad")return code==1||code>=4&&code<=9||code>=11&&code<=14;
        return false;
    }
    protected async Task Wait(string request,string expected,CancellationToken token){
        var until=DateTime.UtcNow.AddSeconds(60);
        while(DateTime.UtcNow<until){token.ThrowIfCancellationRequested();if(!SameTarget()){if(expected=="stopped")return;throw new InvalidOperationException("The test window closed or changed identity.");}
            if(expected=="stopped"&&Stopped())return;
            string state=Protocol.State(Protocol.Read(Here("preview-status.txt")),request);
            if(expected=="applied"&&state=="stopped"){
                PendingCleanup=false;
                throw new InvalidOperationException("Adapter stopped and acknowledged before applying; the window remains native. No cleanup is pending.");
            }
            if(state==expected)return;if(state=="failed")throw new InvalidOperationException("The adapter reported a failure. Close only its disposable window; cleanup is not confirmed.");
            await Task.Delay(100,token);
        }throw new TimeoutException("No cleanup/application acknowledgement within 60 seconds. Close only this adapter's test window, then retry Stop.");
    }
    internal async Task Open(){await Run(async token=>{
        if(!Enabled)throw new InvalidOperationException("Enable this adapter first.");
        if(SameTarget()||PendingCleanup)throw new InvalidOperationException("Close the previous test window and finish Stop before opening another.");
        Attempted=Applied=false;target=IntPtr.Zero;requests.Clear();Command("restore");Protocol.Write(Here("visual-tree.log"),"");
        await OpenTarget(token);Status="Test window opened. Select its initial test tab, then Apply skin.";
    });}
    internal virtual async Task Apply(){await Run(async token=>{
        HostMs=AcknowledgementMs=0;RetryPreflight=false;
        if(!Enabled||!SameTarget()||Attempted)throw new InvalidOperationException("Open a fresh disposable window first. Each test process supports one attachment.");
        Status="Checking application and window identity...";Changed();await Preflight(token);token.ThrowIfCancellationRequested();
        if(String.IsNullOrEmpty(ThemeFile)||!File.Exists(ThemeFile))throw new InvalidOperationException("Select an installed decoration design first.");
        // One immutable data snapshot per attachment; the host validates it
        // before injection and the adapter validates it before any styling.
        File.Copy(ThemeFile,Here("decoration.ini"),true);
        // Publish the authorized request before attachment so the owning UI
        // thread can apply as soon as its initial tree is ready. The helper
        // still validates identity/scope before loading the adapter; failure
        // owns cleanup only once a helper could have loaded the adapter.
        Attempted=true;applyRequest=Command("apply");
        var info=new ProcessStartInfo(HostFile,HostArguments){UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden,RedirectStandardOutput=true,RedirectStandardError=true};
        var hostTiming=Stopwatch.StartNew();
        var started=Process.Start(info);if(started==null)throw new InvalidOperationException("Attach helper did not start. No adapter was loaded.");
        PendingCleanup=true;
        using(var host=started)using(token.Register(()=>{try{if(!host.HasExited)host.Kill();}catch{}})){
            var stdout=host.StandardOutput.ReadToEndAsync();var stderr=host.StandardError.ReadToEndAsync();
            bool done=await Task.Run(()=>host.WaitForExit(30000));
            if(!done){host.Kill();await Task.Run(()=>host.WaitForExit(3000));throw new TimeoutException("Attach helper timed out. Restoration is requested; the application was not terminated.");}
            // A matching adapter response contradicts a pre-load rejection:
            // stay conservative if a changed helper ever reports both.
            bool rejected=RejectedBeforeInjection(Name,host.ExitCode)&&Protocol.State(Protocol.Read(Here("preview-status.txt")),applyRequest)==null;
            if(rejected)PendingCleanup=false;
            File.WriteAllText(Here("manual-attach.log"),(await stdout)+(await stderr));
            token.ThrowIfCancellationRequested();
            // Notepad exit 7 is strictly before InitializeXamlDiagnosticsEx:
            // its framework module snapshot was not ready. Re-run full
            // preflight on the normal bounded readiness schedule. Never reset
            // ownership after an ambiguous diagnostics call or a native reply.
            if(rejected&&Name=="Notepad"&&host.ExitCode==7&&SameTarget()&&!HasLiveSurface()){
                Attempted=false;RetryPreflight=true;requests.Remove(applyRequest);applyRequest=null;
                throw new InvalidOperationException("Waiting for Notepad's WinUI framework; retrying compatibility checks. No adapter was loaded.");
            }
            if(host.ExitCode!=0)throw new InvalidOperationException(rejected?
                "Attachment rejected before loading the adapter. No cleanup is needed. See manual-attach.log.":
                "Attachment did not complete; restoration is still required. See manual-attach.log.");
        }
        HostMs=hostTiming.ElapsedMilliseconds;
        Status="Applying selected design; waiting for the application...";Changed();
        var acknowledgementTiming=Stopwatch.StartNew();
        await Wait(applyRequest,"applied",token);Applied=true;
        AcknowledgementMs=acknowledgementTiming.ElapsedMilliseconds;
        Status="Decoration applied. Test tabs, hover, resizing and caption buttons. Stop restores the native appearance.";
    });}
    async Task Run(Func<CancellationToken,Task> action){
        await serial.WaitAsync();operation.Dispose();operation=new CancellationTokenSource();Busy=true;Changed();
        try{await action(operation.Token);}catch(OperationCanceledException){Status=PendingCleanup?"Operation cancelled; restoration requested.":"Operation cancelled. No adapter cleanup is pending.";if(PendingCleanup)try{Command("stop");}catch{}}catch(Exception e){Status=e.Message;if(PendingCleanup)try{Command("stop");}catch{}}
        finally{Busy=false;Changed();serial.Release();}
    }
    internal virtual async Task<bool> Stop(){
        operation.Cancel();await serial.WaitAsync();Busy=true;Changed();
        try{
            if(!Attempted||(!PendingCleanup&&!Applied)||!SameTarget()||Stopped()){Applied=PendingCleanup=false;Status="Stopped. Native appearance; no active decoration session.";return true;}
            Status="Restoring native appearance and disconnecting the adapter...";Changed();
            string request=Command("stop");await Wait(request,"stopped",CancellationToken.None);
            Applied=PendingCleanup=false;Status=CanReattach?"Cleanup confirmed. Native appearance restored.":"Stopped and acknowledged. Close this test window before another attachment.";return true;
        }catch(Exception e){PendingCleanup=true;Status="Cleanup unconfirmed: "+e.Message;return false;}
        finally{Busy=false;Changed();serial.Release();}
    }
    internal virtual void Poll(){
        if(Busy||!Attempted)return;
        if(!SameTarget()){Applied=PendingCleanup=false;Status="Test window closed. Decoration session ended.";Changed();return;}
        if(PendingCleanup&&Stopped()){Applied=PendingCleanup=false;Status=CanReattach?"Cleanup confirmed. Native appearance restored.":"Adapter cleanup acknowledged. Close the test window before another attachment.";Changed();return;}
        if(Applied){var state=Protocol.State(Protocol.Read(Here("preview-status.txt")),applyRequest);if(state=="stopped"||state=="failed"){Applied=false;PendingCleanup=state!="stopped";Status=state=="stopped"?(CanReattach?"Cleanup confirmed. Waiting for a supported window.":"Adapter stopped after its scope changed. Open a fresh test window."):"Adapter reported a cleanup failure. Close only this test window.";Changed();}
            else if(!HasLiveSurface()){Applied=false;Status="Decoration surface is missing. Restoration is still owned by this controller; the old applied acknowledgement is not current.";Changed();}}
    }
    internal void EmergencyStop(){if(PendingCleanup)try{Command("stop");}catch{} }
    internal void DisposeIdle(){if(Busy||PendingCleanup)throw new InvalidOperationException("Session still owns cleanup");operation.Dispose();serial.Dispose();}
}

internal sealed class NotepadSession:DecorationSession {
    internal NotepadSession(string path):base("Notepad",path){}
    protected override string Host {get{return "SlateNotepadPrototype.exe";}}
    protected override async Task OpenTarget(CancellationToken token){
        var processes=Process.GetProcessesByName("Notepad");bool running=processes.Length!=0;foreach(var p in processes)p.Dispose();
        if(running)throw new InvalidOperationException("Save and close Notepad yourself before starting its disposable test. Explorer can stay open.");
        string snapshot=Protocol.Ini(Here("preview.ini"),"SessionSnapshot");
        if(!Protocol.Read(Path.Combine(snapshot,"session-status.txt")).Contains("isolated;"))throw new InvalidOperationException("The preserved Notepad session is not isolated. No recovery files were moved and no application was opened.");
        string exe=Protocol.Ini(Here("preview.ini"),"NotepadPath"),doc=Here("SLATE-Notepad-Prototype-B.txt");
        using(var p=Process.Start(new ProcessStartInfo(exe,Protocol.Quote(doc)){UseShellExecute=false})){}
        for(int i=0;i<100;++i){await Task.Delay(150,token);var windows=Native.Windows().Where(w=>Native.Class(w)=="Notepad").ToArray();if(windows.Length==1&&Native.Title(windows[0]).Contains("SLATE-Notepad-Prototype-B.txt")){Remember(windows[0]);return;}}
        throw new InvalidOperationException("A unique disposable Notepad window was not found. Nothing was attached.");
    }
    protected override Task Preflight(CancellationToken token){
        if(!SameTarget()||Native.IsIconic(target)||Native.IsZoomed(target)||!Native.Title(target).Contains("SLATE-Notepad-Prototype-B.txt"))throw new InvalidOperationException("Select the SLATE test tab in a normal, nonmaximized Notepad window.");
        DescribeTarget("");return Task.FromResult(0);
    }
}
internal sealed class ExplorerSession:DecorationSession {
    HashSet<int> baseline;DateTime launched;string folder;
    internal ExplorerSession(string path):base("Explorer",path){}
    protected override string Host {get{return "SlateExplorerAttach.exe";}}
    protected override async Task OpenTarget(CancellationToken token){
        folder=Here(Path.Combine("TestFolders","SLATE-Explorer-Preview-"+Guid.NewGuid().ToString("N")));
        Directory.CreateDirectory(Path.Combine(folder,"Test subfolder"));File.WriteAllText(Path.Combine(folder,"About this preview.txt"),"Disposable SLATE decoration test. No working files are needed.");
        baseline=Inspect.ExplorerPids();launched=DateTime.UtcNow;
        using(var p=Process.Start(new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe"),"/separate,"+Protocol.Quote(folder)){UseShellExecute=false})){}
        string marker=Path.GetFileName(folder);
        for(int i=0;i<100;++i){await Task.Delay(150,token);var windows=Native.Windows().Where(w=>Native.Class(w)=="CabinetWClass"&&Native.Title(w).Contains(marker)).ToArray();if(windows.Length==1){Remember(windows[0]);return;}}
        throw new InvalidOperationException("The separate Explorer test folder was not identified. Nothing was attached.");
    }
    protected override async Task Preflight(CancellationToken token){
        var report=await Task.Run(()=>Inspect.Read(target,baseline,launched));token.ThrowIfCancellationRequested();
        File.WriteAllText(Here("explorer-check.json"),new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(report));
        if(report.Reason!=null)throw new InvalidOperationException(report.Reason);
        if(report.ProcessCreatedUtcTicks!=birth)throw new InvalidOperationException("Explorer process identity changed.");DescribeTarget(folder);
    }
}
