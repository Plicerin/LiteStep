using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
using System.Web.Script.Serialization;

// One renderer owns the adapters. A module can adopt an existing automatic
// controller instead of starting a competing renderer or stopping working apps.
internal sealed class ControllerRecord {
    public int Version,Pid;
    public long Created;
    public long DebugWindow;
    public string Preferences,Kind,State,Utc,Request;
}
internal sealed class ControllerRequest {
    public int Pid;
    public long Created;
    public string Stop,Ready,Preferences;
}
internal sealed class ControllerCoordinator:IDisposable {
    readonly string root,preferences;readonly ControllerRecord record;
    Process owner;EventWaitHandle stop;long ownerBirth;bool disposed;
    internal ControllerCoordinator(string path,string prefs,Process parent,long birth,EventWaitHandle stopEvent){
        root=path;preferences=Path.GetFullPath(prefs);
        using(var self=Process.GetCurrentProcess())record=new ControllerRecord{Version=1,Pid=self.Id,Created=self.StartTime.ToUniversalTime().ToFileTimeUtc(),Preferences=preferences,Kind="automatic",State="running"};
        if(parent!=null){owner=Process.GetProcessById(parent.Id);ownerBirth=birth;stop=stopEvent;}
    }
    internal static bool SamePreferences(string a,string b){return String.Equals(Path.GetFullPath(a),Path.GetFullPath(b),StringComparison.OrdinalIgnoreCase);}
    internal static bool ValidEvents(string stopName,string readyName){
        const string prefix="Local\\LiteStep.SlateDecorations.";Guid id;
        return stopName!=null&&readyName!=null&&stopName.StartsWith(prefix+"Stop.",StringComparison.Ordinal)&&
            Guid.TryParse(stopName.Substring((prefix+"Stop.").Length),out id)&&readyName==prefix+"Ready."+stopName.Substring((prefix+"Stop.").Length);
    }
    internal bool ModuleOwned {get{return owner!=null;}}
    internal IntPtr DebugWindow {set{record.DebugWindow=value.ToInt64();}}
    internal const int OpenDebugPanel=0x8000+0x4D1;
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool PostMessage(IntPtr window,int message,IntPtr w,IntPtr l);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool ShowWindowAsync(IntPtr window,int command);
    // Only explicit launcher requests come here, after verifying process,
    // creation time, preferences and heartbeat. A module join stays silent.
    static int RequestPanel(ControllerRecord r){
        if(r.DebugWindow!=0){
            var window=new IntPtr(r.DebugWindow);
            return Native.Pid(window)==r.Pid && PostMessage(window,OpenDebugPanel,IntPtr.Zero,IntPtr.Zero)?0:4;
        }
        // A controller started before this update has no debug message handler.
        foreach(var w in Native.Windows()){
            if(Native.Pid(w)==r.Pid && Native.Title(w)=="LiteStep — automatic decorations"){
                ShowWindowAsync(w,9);break;
            }
        }
        return 0;
    }
    internal bool OwnerGone {get{if(owner==null)return false;try{return owner.HasExited||owner.StartTime.ToUniversalTime().ToFileTimeUtc()!=ownerBirth||stop.WaitOne(0);}catch{return true;}}}
    internal void Pulse(bool closing=false){
        if(disposed)return;
        if(!closing&&!OwnerGone)AcceptRequest();
        record.State=closing?"restoring":"running";record.Utc=DateTime.UtcNow.ToString("o");
        try{Protocol.Write(Path.Combine(root,"controller-live.json"),new JavaScriptSerializer().Serialize(record));}
        catch(IOException){}catch(UnauthorizedAccessException){} // Status I/O must not tear down adapters.
    }
    void AcceptRequest(){
        string text=Protocol.Read(Path.Combine(root,"controller-request.json"));if(String.IsNullOrWhiteSpace(text))return;
        Process candidate=null;EventWaitHandle candidateStop=null;
        try{
            var r=new JavaScriptSerializer().Deserialize<ControllerRequest>(text);
            if(r==null||r.Ready==record.Request||!SamePreferences(r.Preferences,preferences)||!ValidEvents(r.Stop,r.Ready))return;
            candidate=Process.GetProcessById(r.Pid);
            if(candidate.HasExited||candidate.StartTime.ToUniversalTime().ToFileTimeUtc()!=r.Created)return;
            // Never steal a live lease from another module host.
            if(owner!=null)return;
            candidateStop=EventWaitHandle.OpenExisting(r.Stop);
            if(candidateStop.WaitOne(0))return;
            using(var ready=EventWaitHandle.OpenExisting(r.Ready)){
                if(owner!=null)owner.Dispose();if(stop!=null)stop.Dispose();
                owner=candidate;candidate=null;stop=candidateStop;candidateStop=null;ownerBirth=r.Created;
                record.Request=r.Ready;ready.Set();
            }
        }catch(ArgumentException){}catch(IOException){}catch(InvalidOperationException){}catch(UnauthorizedAccessException){}catch(WaitHandleCannotBeOpenedException){}
        finally{if(candidate!=null)candidate.Dispose();if(candidateStop!=null)candidateStop.Dispose();}
    }
    // Runs in the module's small proxy process. The existing UI-thread owner
    // acknowledges adoption; this proxy stays alive until cleanup completes.
    static int Refuse(string root,string why){try{Protocol.Write(Path.Combine(root,"controller-join-error.txt"),why);}catch{}return 4;}
    internal static int Join(string root,string preferences,Process parent,long birth,string stopName,string readyName){
        try{
            // A second launch can race the first publication or a file replacement.
            // Only a missing read gets a short grace period. Never reinterpret
            // a restoring, stale or mismatched owner as an available renderer.
            var heartbeat=Path.Combine(root,"controller-live.json");
            string text=Protocol.Read(heartbeat);
            for(int i=0;i<10&&text.Length==0;i++){
                Thread.Sleep(25);
                text=Protocol.Read(heartbeat);
            }
            var r=new JavaScriptSerializer().Deserialize<ControllerRecord>(text);
            DateTime utc;
            if(r==null||r.Version!=1||r.Kind!="automatic"||r.State!="running")return Refuse(root,"No running automatic controller heartbeat.");
            if(!SamePreferences(r.Preferences,preferences))return Refuse(root,"The controller uses another preferences file.");
            if(!DateTime.TryParse(r.Utc,out utc)||Math.Abs((DateTime.UtcNow-utc.ToUniversalTime()).TotalSeconds)>10)return Refuse(root,"The controller heartbeat is stale.");
            using(var server=Process.GetProcessById(r.Pid)){
                // Retain the handle before it exits; reopening by PID after
                // cleanup can fail or observe an unrelated recycled process.
                var handle=server.Handle;
                if(server.HasExited)return Refuse(root,"The recorded controller exited.");
                long created=server.StartTime.ToUniversalTime().ToFileTimeUtc();
                if(created!=r.Created)return Refuse(root,"Controller process identity changed: "+created+" != "+r.Created);
                if(parent==null)return RequestPanel(r);
                using(var ready=EventWaitHandle.OpenExisting(readyName))using(var stop=EventWaitHandle.OpenExisting(stopName)){
                    if(!ValidEvents(stopName,readyName)||stop.WaitOne(0))return 4;
                    var request=new ControllerRequest{Pid=parent.Id,Created=birth,Stop=stopName,Ready=readyName,Preferences=preferences};
                    Protocol.Write(Path.Combine(root,"controller-request.json"),new JavaScriptSerializer().Serialize(request));
                    if(!ready.WaitOne(5000))return Refuse(root,"The existing controller did not acknowledge ownership within five seconds.");
                    while(!server.WaitForExit(250)){}
                    return server.ExitCode;
                }
            }
        }catch(Exception e){try{Protocol.Write(Path.Combine(root,"controller-join-error.txt"),e.ToString());}catch{}return 4;}
    }
    public void Dispose(){
        if(disposed)return;disposed=true;
        record.State="stopped";record.Utc=DateTime.UtcNow.ToString("o");
        try{Protocol.Write(Path.Combine(root,"controller-live.json"),new JavaScriptSerializer().Serialize(record));}catch{}
        if(owner!=null)owner.Dispose();if(stop!=null)stop.Dispose();
    }
}
