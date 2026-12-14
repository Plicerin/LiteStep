using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

// Out-of-context notifications only: this hook neither injects code nor changes
// windows. The installing UI thread owns registration, callbacks and disposal.
internal sealed class DecorationWindowEvents:IDisposable {
    delegate void WinEventProc(IntPtr hook,uint kind,IntPtr window,int obj,int child,uint thread,uint time);
    [DllImport("user32.dll")] static extern IntPtr SetWinEventHook(uint first,uint last,IntPtr module,WinEventProc callback,uint process,uint thread,uint flags);
    [DllImport("user32.dll")] static extern bool UnhookWinEvent(IntPtr hook);
    readonly WinEventProc callback;readonly Action wake;readonly Func<IntPtr,bool> accepts;
    IntPtr objects,restore;bool disposed;
    internal bool Available {get{return objects!=IntPtr.Zero&&restore!=IntPtr.Zero;}}
    internal DecorationWindowEvents(Action signal,Func<IntPtr,bool> filter=null){
        wake=signal;accepts=filter??(w=>Native.Class(w)=="Notepad"||Native.Class(w)=="CabinetWClass");callback=OnEvent;
        objects=SetWinEventHook(0x8000,0x8003,IntPtr.Zero,callback,0,0,0);
        restore=SetWinEventHook(0x0017,0x0017,IntPtr.Zero,callback,0,0,0);
    }
    void OnEvent(IntPtr hook,uint kind,IntPtr window,int obj,int child,uint thread,uint time){
        if(disposed||window==IntPtr.Zero||obj!=0||child!=0)return;
        try{if(accepts(window))wake();}catch{/* Never propagate through a native callback. */}
    }
    public void Dispose(){if(disposed)return;disposed=true;if(objects!=IntPtr.Zero)UnhookWinEvent(objects);if(restore!=IntPtr.Zero)UnhookWinEvent(restore);objects=restore=IntPtr.Zero;GC.KeepAlive(callback);}
}

internal sealed class AppWindow {
    internal string App,Key,Reason;
    internal IntPtr Window;
    internal long Birth;
    internal int Pid;
}
internal sealed class WindowSnapshot {
    internal static uint Thread(IntPtr w){uint pid;return Native.GetWindowThreadProcessId(w,out pid);}
    internal static string Key(string app,string processKey,IntPtr window){return app=="Explorer"?processKey+"-"+window.ToInt64():processKey;}
    internal readonly HashSet<string> Live=new HashSet<string>();
    internal readonly List<AppWindow> Windows=new List<AppWindow>();
    // Explorer keeps hidden CabinetWClass frames after the last folder closes.
    // Minimized and cloaked windows retain WS_VISIBLE and still count.
    internal static bool Counts(string app,bool visible){return app!="Explorer"||visible;}
    [DllImport("kernel32.dll")] static extern Microsoft.Win32.SafeHandles.SafeProcessHandle OpenProcess(uint access,bool inherit,int pid);
    [DllImport("kernel32.dll")] static extern bool GetProcessTimes(Microsoft.Win32.SafeHandles.SafeProcessHandle p,out long created,out long exit,out long kernel,out long user);
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode)] static extern bool QueryFullProcessImageName(Microsoft.Win32.SafeHandles.SafeProcessHandle p,int flags,System.Text.StringBuilder path,ref int length);
    [DllImport("kernel32.dll")] static extern bool ProcessIdToSessionId(int pid,out uint session);
    [DllImport("kernel32.dll")] static extern int GetCurrentProcessId();
    // Limit process queries to candidate windows. Capture image and creation time
    // through one handle so PID reuse cannot mix identities between queries.
    internal static long Identity(int pid,string app,uint session){
        uint actual;
        if(!ProcessIdToSessionId(pid,out actual)||actual!=session)return 0;
        using(var process=OpenProcess(0x1000,false,pid)){
            long created,exit,kernel,user;
            if(process.IsInvalid||!GetProcessTimes(process,out created,out exit,out kernel,out user)||exit!=0)return 0;
            int size=1024;var path=new System.Text.StringBuilder(size);
            if(!QueryFullProcessImageName(process,0,path,ref size)||!String.Equals(Path.GetFileName(path.ToString()),app+".exe",StringComparison.OrdinalIgnoreCase))return 0;
            return DateTime.FromFileTimeUtc(created).Ticks;
        }
    }
    internal static WindowSnapshot Read(){return Read(Enumerable.Empty<AppWindow>());}
    internal static WindowSnapshot Read(IEnumerable<AppWindow> tracked){
        var result=new WindowSnapshot();uint session;
        if(!ProcessIdToSessionId(GetCurrentProcessId(),out session))throw new InvalidOperationException("Cannot identify the current session.");
        var candidates=new List<AppWindow>();
        var name=new System.Text.StringBuilder(32);
        foreach(var w in Native.Windows()){
            int length=Native.GetClassName(w,name,name.Capacity);
            if(length!="Notepad".Length&&length!="CabinetWClass".Length)continue;
            string cls=name.ToString();
            string app=cls=="Notepad"?"Notepad":cls=="CabinetWClass"?"Explorer":null;
            if(app!=null)candidates.Add(new AppWindow{App=app,Window=w,Pid=(int)Native.Pid(w)});
        }
        // A Notepad process can outlive its frame. Retain cleanup ownership
        // while it is windowless. Explorer entries are keyed by HWND instead.
        foreach(var previous in tracked)if(previous.App=="Notepad"&&!candidates.Any(w=>w.Pid==previous.Pid&&w.App==previous.App))
            candidates.Add(new AppWindow{Pid=previous.Pid,App=previous.App});
        foreach(var group in candidates.GroupBy(w=>new{w.Pid,w.App})){
            int pid=group.Key.Pid;string app=group.Key.App;
            long birth=Identity(pid,app,session);if(birth==0)continue;
            string key=pid+"-"+birth;result.Live.Add(key);
            var windows=group.Where(x=>x.Window!=IntPtr.Zero&&Native.Pid(x.Window)==pid).ToArray();
            foreach(var item in windows){
                var w=item.Window;bool visible=Native.IsWindowVisible(w);
                if(!Counts(app,visible))continue;
                uint thread=Thread(w);
                bool sameThread=app=="Explorer"&&windows.Any(other=>other.Window!=w&&Thread(other.Window)==thread);
                item.Birth=birth;item.Key=Key(app,key,w);result.Live.Add(item.Key);
                item.Reason=app!="Explorer"&&windows.Length!=1?"Native: multiple windows share this process.":sameThread?"Native: another folder shares this title-bar thread.":!visible||Native.IsIconic(w)||Native.IsZoomed(w)?"Waiting for a normal, visible window.":null;
                result.Windows.Add(item);
            }
        }
        return result;
    }
}
internal sealed class ProbeResult {public string Reason;public bool Compatible,Retryable;public long NativeInspectionMs,HeaderInspectionMs;}
internal static class AutomaticProbe {
    // A stopped Notepad adapter remains mapped. The previous controller's
    // acknowledgement must belong to this process lifetime and request.
    // Probe-only runs have no command. Scanning happens only in the probe
    // worker, never in the desktop's regular window-enumeration loop.
    internal static bool CleanNotepadHistory(string root,uint pid,long birth){
        string runs=Path.Combine(root,"runs");
        if(!Directory.Exists(runs))return false;
        string prefix=pid+"-"+birth+"-";
        long created=new DateTime(birth,DateTimeKind.Utc).ToFileTimeUtc();
        bool confirmed=false;
        foreach(string run in Directory.EnumerateDirectories(runs)){
            foreach(string session in Directory.EnumerateDirectories(run,prefix+"*")){
                Guid id;
                string leaf=Path.GetFileName(session);
                if(!leaf.StartsWith(prefix,StringComparison.Ordinal)||!Guid.TryParseExact(leaf.Substring(prefix.Length),"N",out id))continue;
                string command=Path.Combine(session,"command.txt");
                string state=Path.Combine(session,"preview-status.txt");
                if(!File.Exists(command)){
                    if(File.Exists(state)||File.Exists(Path.Combine(session,"visual-tree.log")))return false;
                    continue;
                }
                string ini=Path.Combine(session,"target.ini");
                if(Protocol.Ini(ini,"Automatic")!="1"||Protocol.Ini(ini,"Pid")!=pid.ToString()||
                   Protocol.Ini(ini,"Created")!=created.ToString())return false;
                string request=Protocol.Read(command).TrimEnd('\r','\n');
                string[] parts=request.Split(' ');
                if(parts.Length!=2||(parts[0]!="stop"&&parts[0]!="apply")||
                   !parts[1].StartsWith("combined-",StringComparison.Ordinal)||
                   !Guid.TryParseExact(parts[1].Substring(9),"N",out id)||
                   Protocol.State(Protocol.Read(state),request)!="stopped")return false;
                confirmed=true;
            }
        }
        return confirmed;
    }
    internal static bool MatchesAdapter(string root,string app,string file){
        var expected=Path.Combine(AutomaticSession.BinaryDirectory(root,app),"Slate"+app+"Tap.dll");
        return String.Equals(Path.GetFullPath(file),Path.GetFullPath(expected),StringComparison.OrdinalIgnoreCase);
    }
    internal static ProbeResult Read(IntPtr w,long birth){
        try{
            uint pid=Native.Pid(w);string cls=Native.Class(w);
            if(cls!="Notepad"&&cls!="CabinetWClass")throw new InvalidOperationException("Native: unsupported application.");
            using(var p=Process.GetProcessById((int)pid)){
                if(p.StartTime.ToUniversalTime().Ticks!=birth)throw new InvalidOperationException("Window identity changed.");
                string exe=p.MainModule.FileName;
                if(cls=="Notepad"&&(!String.Equals(Path.GetFileName(exe),"Notepad.exe",StringComparison.OrdinalIgnoreCase)||exe.IndexOf("Microsoft.WindowsNotepad_",StringComparison.OrdinalIgnoreCase)<0))throw new InvalidOperationException("Native: this is not the supported packaged Notepad.");
                bool framework=false;
                string root=AppDomain.CurrentDomain.BaseDirectory;
                foreach(ProcessModule m in p.Modules){
                    string name=m.ModuleName;
                    if(name.Equals("Microsoft.Internal.FrameworkUdk.dll",StringComparison.OrdinalIgnoreCase))framework=true;
                    if(!name.Equals("SlateNotepadTap.dll",StringComparison.OrdinalIgnoreCase)&&
                       !name.Equals("SlateExplorerTap.dll",StringComparison.OrdinalIgnoreCase)&&
                       !name.Equals("WindowDecorationsHook.dll",StringComparison.OrdinalIgnoreCase))continue;
                    if(cls=="CabinetWClass"&&MatchesAdapter(root,"Explorer",m.FileName)&&
                       Protocol.Read(Path.Combine(AutomaticSession.BinaryDirectory(root,"Explorer"),"adapter-protocol.txt")).Trim()=="2")continue;
                    if(cls=="Notepad"&&MatchesAdapter(root,"Notepad",m.FileName)){
                        if(DecorationSession.HasCaptionSurface(w,"Notepad")||!CleanNotepadHistory(root,pid,birth))
                            return new ProbeResult{Reason="Native: waiting for confirmed Notepad cleanup. If this persists, save your work and restart Notepad."};
                        continue;
                    }
                    throw new InvalidOperationException("Native: another adapter is loaded. Save your work and restart this application.");
                }
                if(!framework)return new ProbeResult{Reason="Waiting for the WinUI title bar.",Retryable=true};
            }
            if(Native.IsIconic(w)||Native.IsZoomed(w)||!Native.IsWindowVisible(w))return new ProbeResult{Reason="Waiting for a normal, visible window.",Retryable=true};
            if(cls!="CabinetWClass"&&Native.Windows().Count(x=>Native.Pid(x)==pid&&Native.Class(x)==cls)!=1)throw new InvalidOperationException("Native: multiple windows share this process.");
            long nativeMs=0,headerMs=0;
            if(cls=="CabinetWClass"){
                uint ignored;uint thread=Native.GetWindowThreadProcessId(w,out ignored);
                if(Native.Windows().Any(other=>other!=w&&Native.Pid(other)==pid&&Native.Class(other)==cls&&Native.GetWindowThreadProcessId(other,out ignored)==thread))throw new InvalidOperationException("Native: another folder shares this title-bar thread.");
                var report=Inspect.Read(w,new HashSet<int>(),DateTime.MinValue,true,true);
                nativeMs=report.NativeInspectionMs;headerMs=report.HeaderInspectionMs;
                if(report.Reason!=null){
                    if(report.Scope.Reject()==null&&!report.HeaderRecognized)return new ProbeResult{Reason="Waiting for the supported Explorer header.",Retryable=true};
                    throw new InvalidOperationException("Native: "+report.Reason);
                }
            }
            if(Native.Pid(w)!=pid)throw new InvalidOperationException("Window identity changed.");
            return new ProbeResult{Compatible=true,NativeInspectionMs=nativeMs,HeaderInspectionMs=headerMs};
        }catch(Exception e){return new ProbeResult{Reason=e.Message,Compatible=false};}
    }
}
internal sealed class AutomaticSession:DecorationSession {
    internal static string BinaryDirectory(string root,string app){return Path.Combine(root,"Automatic",app=="Explorer"?"Explorer-v2":app);}
    internal override bool CanReattach {get{return Name=="Explorer"||Name=="Notepad";}}
    readonly string binaries,controller;readonly AppWindow window;
    long preflightMs;
    internal AutomaticSession(string path,string root,AppWindow w):base(w.App,path){window=w;binaries=BinaryDirectory(root,w.App);controller=Path.Combine(root,"SlateDecorations.exe");Remember(w.Window);}
    protected override string Host {get{return Name=="Notepad"?"SlateNotepadPrototype.exe":"SlateExplorerAttach.exe";}}
    protected override string HostFile {get{return Path.Combine(binaries,Host);}}
    protected override string HostArguments {get{return "--attach-window "+target.ToInt64()+" --session "+Protocol.Quote(DirectoryPath);}}
    protected override Task OpenTarget(CancellationToken token){throw new InvalidOperationException("Automatic mode never opens applications.");}
    internal override async Task Apply(){
        var watch=Stopwatch.StartNew();preflightMs=0;RetryPreflight=false;
        await base.Apply();
        // No titles or document data. This measures attachment, not first paint.
        try{Protocol.Write(Here("startup-timing.json"),new JavaScriptSerializer().Serialize(new{Schema=2,ApplyMs=watch.ElapsedMilliseconds,PreflightMs=preflightMs,HostMs=HostMs,AcknowledgementMs=AcknowledgementMs,Applied=Applied,Retryable=RetryPreflight}));}catch{}
    }
    protected override async Task Preflight(CancellationToken token){
        var watch=Stopwatch.StartNew();
        string report=Here("compatibility.json");
        var info=new ProcessStartInfo(controller,"--probe "+target.ToInt64()+" "+window.Birth+" "+Protocol.Quote(report)){UseShellExecute=false,CreateNoWindow=true};
        using(var worker=Process.Start(info))using(token.Register(()=>{try{if(!worker.HasExited)worker.Kill();}catch{}})){
            if(!await Task.Run(()=>worker.WaitForExit(8000))){worker.Kill();await Task.Run(()=>worker.WaitForExit(3000));throw new InvalidOperationException("Native: compatibility inspection timed out.");}
            token.ThrowIfCancellationRequested();
            if(worker.ExitCode!=0)throw new InvalidOperationException("Native: compatibility inspection failed.");
        }
        var p=new JavaScriptSerializer().Deserialize<ProbeResult>(Protocol.Read(report));
        preflightMs=watch.ElapsedMilliseconds;RetryPreflight=p!=null&&p.Retryable;
        if(p==null||!p.Compatible)throw new InvalidOperationException(p==null?"Native: no compatibility report.":p.Reason);
        if(!SameTarget()||birth!=window.Birth)throw new InvalidOperationException("Window identity changed.");
        DescribeTarget("",true);
    }
}

// Scheduling and preference reconciliation are independent of native attachment.
// Use a fresh session after cleanup. Native preflight validates resident
// adapters again before a new command can be published.
internal sealed class AutomaticManager {
    internal sealed class Entry {internal AppWindow Window;internal DecorationSession Session;internal string Mode,Reason;internal DateTime Retry,CleanupRetry;internal Task<bool> Cleanup;internal int ReadinessChecks,Recoveries;internal bool FastRetry;internal string Text {get{return Session.PendingCleanup||Session.Busy?Session.Status:Reason??Session.Status;}}}
    internal readonly Dictionary<string,Entry> Entries=new Dictionary<string,Entry>();
    internal bool Stopping;
    internal Action Changed=delegate{};
    readonly Func<AppWindow,DecorationSession> factory;readonly Func<string,string> theme;
    readonly Func<DateTime> utc;
    internal AutomaticManager(Func<AppWindow,DecorationSession> create,Func<string,string> themePath,Func<DateTime> clock=null){factory=create;theme=themePath;utc=clock??(()=>DateTime.UtcNow);}
    // Cleanup belongs to one window. Waiting for its acknowledgement must not
    // stall discovery/decoration of unrelated windows for the 60-second timeout.
    void PollCleanup(Entry e){
        if(e.Cleanup==null||!e.Cleanup.IsCompleted)return;
        bool clean=false;
        try{clean=e.Cleanup.GetAwaiter().GetResult();}catch(Exception error){e.Session.PendingCleanup=true;e.Session.Status="Cleanup unconfirmed: "+error.Message;}
        e.Cleanup=null;e.CleanupRetry=clean?DateTime.MinValue:utc().AddSeconds(15);
    }
    void RequestCleanup(Entry e){
        PollCleanup(e);
        if(e.Cleanup!=null||utc()<e.CleanupRetry)return;
        e.Cleanup=e.Session.Stop();PollCleanup(e);
    }
    internal int NextPollMilliseconds {get{int delay=1000;foreach(var e in Entries.Values)if(e.FastRetry&&!e.Session.Attempted)delay=Math.Min(delay,Math.Max(25,(int)Math.Ceiling((e.Retry-utc()).TotalMilliseconds)));return delay;}}
    internal async Task Tick(DecorationPreferences prefs,WindowSnapshot snapshot){
        foreach(var key in Entries.Keys.ToArray()){
            var e=Entries[key];PollCleanup(e);e.Session.Poll();
            bool wanted=prefs.Mode!="Off"&&(e.Window.App=="Notepad"?prefs.Notepad:prefs.Explorer);
            if(!wanted)e.FastRetry=false;
            var now=snapshot.Windows.FirstOrDefault(w=>w.Key==key&&w.Window==e.Window.Window);
            bool scopeChanged=now==null||(now.Reason!=null&&now.Reason.StartsWith("Native:",StringComparison.Ordinal));
            if(!wanted||e.Mode!=prefs.Mode||scopeChanged){
                if(e.Session.PendingCleanup||e.Session.Applied||e.Session.Busy)RequestCleanup(e);
                e.Reason=!wanted?"Off â€” native appearance.":scopeChanged?"Native: window scope changed.":"Restoring before switching designs.";
                if(e.Mode!=prefs.Mode||!wanted){
                    e.Recoveries=0;
                    if(e.Session.CanReattach&&e.Session.Attempted)e.Retry=DateTime.MinValue;
                }
            }
            else if(e.Session.CanReattach&&e.Session.Attempted&&!e.Session.Applied&&e.Session.PendingCleanup&&!e.Session.Busy)RequestCleanup(e);
            if(!snapshot.Live.Contains(key)&&e.Cleanup==null&&!e.Session.PendingCleanup&&!e.Session.Busy){e.Session.DisposeIdle();Entries.Remove(key);}
        }
        foreach(var w in snapshot.Windows.GroupBy(x=>x.Key).Select(g=>g.First())){
            if(Stopping)return;
            if(Entries.Count>=64&&!Entries.ContainsKey(w.Key))continue;
            Entry e;if(Entries.TryGetValue(w.Key,out e)&&!e.Session.Attempted&&e.Window.Window!=w.Window){e.Session.DisposeIdle();Entries.Remove(w.Key);}
            if(!Entries.TryGetValue(w.Key,out e)){e=new Entry{Window=w,Session=factory(w)};e.Session.Changed=()=>Changed();Entries.Add(w.Key,e);}
            if(e.Cleanup!=null)continue;
            bool on=prefs.Mode!="Off"&&(w.App=="Notepad"?prefs.Notepad:prefs.Explorer);
            if(!on){e.Reason="Off â€” native appearance.";continue;}
            if(w.Reason!=null){e.FastRetry=false;e.Reason=w.Reason;continue;}
            if(e.Session.Attempted){
                if(e.Session.Applied||e.Session.PendingCleanup||e.Session.Busy)continue;
                if(!e.Session.CanReattach){e.Reason="Native: adapter stopped. Restart this application process to attach again.";continue;}
                if(e.Recoveries>=3){e.Reason="Native: repeated attachment failures. See this window's session diagnostics.";continue;}
                if(utc()<e.Retry)continue;
                e.Session.DisposeIdle();e.Window=w;e.Session=factory(w);e.Session.Changed=()=>Changed();e.Recoveries++;e.ReadinessChecks=0;
            }
            if(utc()<e.Retry)continue;
            e.Session.Enabled=true;e.Session.ThemeFile=theme(prefs.Mode);e.Mode=prefs.Mode;e.Reason=null;
            await e.Session.Apply();
            if(e.Session.Applied)e.Recoveries=0;
            e.FastRetry=!e.Session.Attempted&&e.Session.RetryPreflight&&++e.ReadinessChecks<=8;
            e.Retry=utc().AddMilliseconds(e.FastRetry?Math.Min(1000,150*e.ReadinessChecks):15000);
            // Continue immediately to other new windows instead of waiting for
            // the next periodic tick. Every Apply still verifies live scope.
        }
    }
    async Task<bool> StopEntry(Entry e){
        // Join the in-flight cleanup; never queue another full wait behind it.
        var task=e.Cleanup??(e.Cleanup=e.Session.Stop());
        try{return await task;}finally{PollCleanup(e);}
    }
    internal async Task<bool> Stop(){var results=await Task.WhenAll(Entries.Values.Select(StopEntry));return results.All(x=>x);}
    internal void EmergencyStop(){foreach(var e in Entries.Values)e.Session.EmergencyStop();}
    internal void Release(){foreach(var e in Entries.Values)if(!e.Session.Busy&&!e.Session.PendingCleanup)e.Session.DisposeIdle();Entries.Clear();}
}

internal sealed class AutomaticForm:Form {
    readonly string root,preferences;readonly ControllerCoordinator coordinator;
    readonly AutomaticManager manager;readonly System.Windows.Forms.Timer timer=new System.Windows.Forms.Timer();
    readonly Func<WindowSnapshot> readSnapshot;readonly Func<IntPtr,bool> eventFilter;
    ListView list;Label status;Button stop;
    string message="";
    void SetStatus(string text){message=text;if(status!=null)status.Text=text;}
    DecorationWindowEvents windowEvents;bool scanPending,scanPosted;
    bool busy,closing,allowClose,reconciling;string lastReport="",lastSelection="";
    internal AutomaticForm(string path,string prefs,Process parent,long birth,EventWaitHandle stopEvent,Func<WindowSnapshot> snapshot=null,Func<AppWindow,DecorationSession> create=null,Func<IntPtr,bool> filter=null){
        root=path;preferences=prefs;coordinator=new ControllerCoordinator(path,prefs,parent,birth,stopEvent);
        eventFilter=filter;
        string run=Path.Combine(root,"runs",Guid.NewGuid().ToString("N"));Directory.CreateDirectory(run);
        manager=new AutomaticManager(create??(w=>{string folder=Path.Combine(run,w.Key+"-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(folder);return new AutomaticSession(folder,root,w);}),mode=>Path.Combine(root,"Themes",mode,"decoration.ini"));
        readSnapshot=snapshot??(()=>WindowSnapshot.Read(manager.Entries.Values.Select(e=>e.Window)));
        manager.Changed=RefreshRows;
        timer.Interval=1000;timer.Tick+=async(s,e)=>await Tick();
        Shown+=(s,e)=>StartWatcher();
        FormClosing+=async(s,e)=>{
            if(allowClose)return;
            e.Cancel=true;
            if(coordinator.ModuleOwned && e.CloseReason==CloseReason.UserClosing){Hide();return;}
            await Shutdown();
        };
        FormClosed+=(s,e)=>{if(windowEvents!=null)windowEvents.Dispose();timer.Stop();timer.Dispose();manager.EmergencyStop();manager.Release();coordinator.Dispose();};
    }
    // The module owns a message pump and an invisible HWND. No Show(),
    // minimize or taskbar entry is needed to process hooks or owner shutdown.
    internal void RunBackground(EventWaitHandle ready){
        using(var context=new ApplicationContext()){
            FormClosed+=(s,e)=>context.ExitThread();
            var dispatch=Handle;
            BeginInvoke(new Action(()=>{StartWatcher();ready.Set();}));
            Application.Run(context);
        }
    }
    void StartWatcher(){
        if(windowEvents!=null||closing)return;
        windowEvents=new DecorationWindowEvents(QueueScan,eventFilter);
        timer.Start();
        FirstScan();
    }
    async void FirstScan(){await Tick();}
    protected override void OnHandleCreated(EventArgs e){
        base.OnHandleCreated(e);
        if(coordinator!=null)coordinator.DebugWindow=Handle;
    }
    protected override void WndProc(ref Message m){
        if(m.Msg==ControllerCoordinator.OpenDebugPanel){
            if(!closing){
                if(!Visible)Show();
                if(WindowState==FormWindowState.Minimized)WindowState=FormWindowState.Normal;
                RefreshRows();Activate();
            }
            return;
        }
        base.WndProc(ref m);
    }
    protected override void OnLoad(EventArgs e){
        if(list==null)BuildPanel();
        base.OnLoad(e);
    }
    void BuildPanel(){
        list=new ListView();status=new Label{Text=message};stop=new Button{Enabled=!closing};
        Text="LiteStep â€” automatic decorations";ClientSize=new Size(900,435);MinimumSize=new Size(740,400);Font=new Font("Segoe UI",10);BackColor=Color.FromArgb(32,42,53);ForeColor=Color.White;StartPosition=FormStartPosition.CenterScreen;
        var help=new Label{Text="Uses saved launcher choices. Supported windows are decorated as they open.\r\nShared processes and unsupported layouts remain native. No applications are opened or closed.",Location=new Point(18,15),Size=new Size(860,55),Anchor=AnchorStyles.Top|AnchorStyles.Left|AnchorStyles.Right};Controls.Add(help);
        list.SetBounds(18,80,864,250);list.Anchor=AnchorStyles.Top|AnchorStyles.Bottom|AnchorStyles.Left|AnchorStyles.Right;list.View=View.Details;list.FullRowSelect=true;list.BackColor=BackColor;list.ForeColor=ForeColor;list.Columns.Add("Application",150);list.Columns.Add("Process",95);list.Columns.Add("Compatibility / status",590);Controls.Add(list);
        status.SetBounds(18,340,864,43);status.Anchor=AnchorStyles.Bottom|AnchorStyles.Left|AnchorStyles.Right;Controls.Add(status);
        stop.Text="Stop and restore all";stop.SetBounds(18,389,235,32);stop.Anchor=AnchorStyles.Bottom|AnchorStyles.Left;stop.Click+=async(s,e)=>await Shutdown();Controls.Add(stop);
    }
    void QueueScan(){
        if(closing||IsDisposed||!IsHandleCreated)return;scanPending=true;
        if(busy||scanPosted||reconciling)return;
        scanPosted=true;BeginInvoke(new Action(async()=>{scanPosted=false;if(closing||IsDisposed)return;scanPending=false;await Tick();}));
    }
    void RefreshRows(){if(IsDisposed||list==null||!Visible)return;list.BeginUpdate();list.Items.Clear();foreach(var e in manager.Entries.Values){var row=new ListViewItem(e.Window.App);row.SubItems.Add(e.Window.Pid.ToString());row.SubItems.Add(e.Text);list.Items.Add(row);}list.EndUpdate();}
    internal static string StatusReport(AutomaticManager manager){
        // PendingCleanup means ownership of eventual restoration, including a
        // healthy applied skin. It does not by itself mean Stop is in progress.
        using(var self=Process.GetCurrentProcess())return new JavaScriptSerializer().Serialize(manager.Entries.Values.Select(e=>new{
            Version=2,ControllerPid=self.Id,ControllerCreated=self.StartTime.ToUniversalTime().ToFileTimeUtc(),
            App=e.Window.App,Pid=e.Window.Pid,Created=e.Window.Birth>=DateTime.FromFileTimeUtc(0).Ticks?new DateTime(e.Window.Birth,DateTimeKind.Utc).ToFileTimeUtc():0,
            Window=e.Window.Window.ToInt64(),Mode=e.Mode,Status=e.Text,Applied=e.Session.Applied,Busy=e.Session.Busy,
            CleanupPending=e.Session.PendingCleanup,Restoring=e.Session.Status.StartsWith("Restoring native appearance",StringComparison.Ordinal)||e.Session.Status.StartsWith("Cleanup unconfirmed:",StringComparison.Ordinal),
            SessionDirectory=e.Session.DirectoryPath}).ToArray());
    }
    async Task Tick(){
        if(closing)return;coordinator.Pulse();if(coordinator.OwnerGone){await Shutdown();return;}if(reconciling)return;
        DecorationPreferences p;string error=null;try{p=DecorationPreferences.Load(preferences);}catch(Exception e){p=new DecorationPreferences();error=e.Message;}
        string selection=p.Mode+"/"+p.Notepad+"/"+p.Explorer;
        if(busy){if(lastSelection!=selection){reconciling=true;manager.Stopping=true;await manager.Stop();while(busy)await Task.Delay(50);if(!closing)manager.Stopping=false;reconciling=false;}return;}
        busy=true;lastSelection=selection;
        try{
            await manager.Tick(p,readSnapshot());
            SetStatus(error!=null?"Invalid preferences: "+error:p.Mode=="Off"?"Off. Watching preferences; restoration requested for all owned decorations.":p.Mode+" â€” Explorer and Notepad can reconnect after cleanup is confirmed.");
            RefreshRows();
            // Give read-only launcher reports identities they can verify. PID or
            // HWND alone can be reused after an application/controller exits.
            string report=StatusReport(manager);
            if(report!=lastReport){Protocol.Write(Path.Combine(root,"automatic-status.json"),report);lastReport=report;}
        }catch(Exception e){SetStatus(e.Message);}finally{busy=false;if(!closing&&!IsDisposed){timer.Interval=manager.NextPollMilliseconds;if(scanPending)QueueScan();}}
    }
    async Task Shutdown(){
        if(closing)return;closing=true;coordinator.Pulse(true);manager.Stopping=true;timer.Stop();if(windowEvents!=null)windowEvents.Dispose();if(stop!=null)stop.Enabled=false;SetStatus("Restoring native appearance and waiting for cleanup...");
        bool done=await manager.Stop();while(busy)await Task.Delay(50);
        // A tick that was inside Apply must finish before the final sweep.
        done=await manager.Stop()&&done;
        if(done){Protocol.Write(Path.Combine(root,"automatic-status.json"),"[]");allowClose=true;Close();return;}
        closing=false;if(stop!=null)stop.Enabled=true;SetStatus("Cleanup is pending. Retry Stop to finish restoring windows.");timer.Start();
    }
}
