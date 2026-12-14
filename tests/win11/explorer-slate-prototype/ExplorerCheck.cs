// Read-only Explorer preflight. No injected DLL, window writes, hooks, input,
// shell replacement, registry changes, or process termination.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Automation;
using System.Windows.Forms;
using System.Web.Script.Serialization;

internal static class Native {
    internal delegate bool EnumProc(IntPtr w, IntPtr p);
    [DllImport("user32.dll")] internal static extern bool EnumWindows(EnumProc cb, IntPtr p);
    [DllImport("user32.dll")] internal static extern bool EnumChildWindows(IntPtr root, EnumProc cb, IntPtr p);
    [DllImport("user32.dll")] internal static extern uint GetWindowThreadProcessId(IntPtr w, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] internal static extern int GetClassName(IntPtr w, StringBuilder text, int size);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] internal static extern int GetWindowText(IntPtr w, StringBuilder text, int size);
    [DllImport("user32.dll")] internal static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32.dll")] internal static extern bool IsIconic(IntPtr w);
    [DllImport("user32.dll")] internal static extern bool IsZoomed(IntPtr w);
    [DllImport("user32.dll")] internal static extern bool IsWindow(IntPtr w);
    [DllImport("user32.dll")] internal static extern IntPtr GetShellWindow();
    [DllImport("user32.dll")] internal static extern uint GetDpiForWindow(IntPtr w);
    [DllImport("user32.dll")] internal static extern IntPtr GetParent(IntPtr w);
    [DllImport("user32.dll")] internal static extern bool GetWindowRect(IntPtr w, out Rect r);
    [DllImport("user32.dll")] internal static extern bool SetProcessDpiAwarenessContext(IntPtr context);
    [StructLayout(LayoutKind.Sequential)] internal struct Rect { public int Left, Top, Right, Bottom; }
    internal static string Class(IntPtr w) { var text=new StringBuilder(256); GetClassName(w,text,text.Capacity); return text.ToString(); }
    internal static string Title(IntPtr w) { var text=new StringBuilder(2048); GetWindowText(w,text,text.Capacity); return text.ToString(); }
    internal static uint Pid(IntPtr w) { uint pid; GetWindowThreadProcessId(w,out pid); return pid; }
    internal static List<IntPtr> Windows() { var list=new List<IntPtr>(); EnumWindows((w,p)=>{list.Add(w); return true;},IntPtr.Zero); return list; }
}

internal sealed class Scope {
    public bool IdentityKnown, NewProcess, OwnsShell, UnexpectedWindow, NormalWindow;
    public int FolderWindows;
    public string Reject() {
        if(!IdentityKnown) return "The Explorer process identity could not be verified.";
        if(!NewProcess) return "Windows reused an existing Explorer process. No skin may attach to this test.";
        if(OwnsShell) return "This process also owns the Windows desktop or taskbar. No skin may attach.";
        if(FolderWindows!=1 || UnexpectedWindow) return "The process contains another window. Keep this test separate from working folders.";
        if(!NormalWindow) return "Restore the test folder to a normal, visible window and check again.";
        return null;
    }
}

internal sealed class CheckReport {
    public string Mode, Status, Reason, Utc, Target;
    public uint ProcessId;
    public long ProcessCreatedUtcTicks;
    public Scope Scope;
    public bool HeaderRecognized;
    public int TabCount;
    public long NativeInspectionMs,HeaderInspectionMs;
    public List<object> NativeChildren=new List<object>();
    public List<object> HeaderControls=new List<object>();
    public List<string> Frameworks=new List<string>();
    public uint ShellProcessId;
    public List<object> ShellCandidates=new List<object>();
}

internal static class Inspect {
    internal static string DirectoryPath=AppDomain.CurrentDomain.BaseDirectory;
    internal static string ReportPath { get { return Path.Combine(DirectoryPath,"explorer-check.json"); } }
    internal static HashSet<int> ExplorerPids() {
        var result=new HashSet<int>();
        foreach(var process in Process.GetProcessesByName("explorer")) using(process) result.Add(process.Id);
        return result;
    }
    internal static bool ShellSurface(string cls, bool actualShell, bool visible, bool desktopView, int width, int height, uint dpi) {
        if(actualShell || desktopView || cls=="Shell_TrayWnd" || cls=="Shell_SecondaryTrayWnd" || cls=="Progman") return true;
        // Explorer also creates a small hidden WorkerW helper in separate
        // folder processes. The class name alone does not establish shell
        // ownership. Only that bounded, hidden, view-free helper is exempt.
        return cls=="WorkerW" && (visible || dpi==0 || width<0 || height<0 || (long)width*96>256L*dpi || (long)height*96>128L*dpi);
    }
    internal static CheckReport Read(IntPtr window, HashSet<int> before, DateTime started, bool visibleFoldersOnly=false, bool threadScoped=false) {
        var timing=Stopwatch.StartNew();
        var report=new CheckReport { Mode=before==null?"Read-only existing-window audit":"Manual disposable-window preflight", Utc=DateTime.UtcNow.ToString("o"), Target="0x"+window.ToInt64().ToString("X"), ProcessId=Native.Pid(window), Scope=new Scope() };
        var scope=report.Scope;
        if(!Native.IsWindow(window) || Native.Class(window)!="CabinetWClass") throw new InvalidOperationException("The selected Explorer window no longer exists.");
        using(var process=Process.GetProcessById((int)report.ProcessId)) {
            report.ProcessCreatedUtcTicks=process.StartTime.ToUniversalTime().Ticks;
            scope.IdentityKnown=String.Equals(process.MainModule.FileName,Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe"),StringComparison.OrdinalIgnoreCase);
            scope.NewProcess=before!=null && !before.Contains(process.Id) && report.ProcessCreatedUtcTicks>=started.Ticks;
            foreach(ProcessModule module in process.Modules)
                if(module.ModuleName.IndexOf("Xaml",StringComparison.OrdinalIgnoreCase)>=0 || module.ModuleName.IndexOf("FrameworkUdk",StringComparison.OrdinalIgnoreCase)>=0)
                    report.Frameworks.Add(module.FileName);
        }
        scope.NormalWindow=Native.IsWindowVisible(window) && !Native.IsIconic(window) && !Native.IsZoomed(window);
        var shellWindow=Native.GetShellWindow(); report.ShellProcessId=Native.Pid(shellWindow);
        if(shellWindow==IntPtr.Zero || report.ShellProcessId==0) scope.IdentityKnown=false;
        if(report.ShellProcessId==report.ProcessId) scope.OwnsShell=true;
        foreach(var candidate in Native.Windows()) if(Native.Pid(candidate)==report.ProcessId) {
            var cls=Native.Class(candidate);
            bool desktopView=false;
            if(cls=="WorkerW") Native.EnumChildWindows(candidate,(child,p)=>{ if(Native.Class(child)=="SHELLDLL_DefView")desktopView=true; return true; },IntPtr.Zero);
            Native.Rect bounds; Native.GetWindowRect(candidate,out bounds);
            var visible=Native.IsWindowVisible(candidate);
            bool shellSurface=ShellSurface(cls,candidate==shellWindow,visible,desktopView,bounds.Right-bounds.Left,bounds.Bottom-bounds.Top,Native.GetDpiForWindow(candidate));
            if(shellSurface) scope.OwnsShell=true;
            if(shellSurface || cls=="WorkerW") report.ShellCandidates.Add(new { Class=cls, Visible=visible, DesktopView=desktopView, Width=bounds.Right-bounds.Left, Height=bounds.Bottom-bounds.Top, BlocksAttachment=shellSurface });
            uint ignored;bool sameThread=Native.GetWindowThreadProcessId(candidate,out ignored)==Native.GetWindowThreadProcessId(window,out ignored);
            if(cls=="CabinetWClass" || cls=="ExploreWClass") {if(threadScoped?sameThread:!visibleFoldersOnly||visible||candidate==window)++scope.FolderWindows;}
            else if(candidate!=window && Native.IsWindowVisible(candidate)&&(!threadScoped||sameThread)) scope.UnexpectedWindow=true;
        }
        Native.Rect root; Native.GetWindowRect(window,out root);
        Native.EnumChildWindows(window,(child,p)=>{
            if(Native.GetParent(child)!=window) return true;
            Native.Rect r; Native.GetWindowRect(child,out r);
            report.NativeChildren.Add(new { Class=Native.Class(child), X=r.Left-root.Left, Y=r.Top-root.Top, Width=r.Right-r.Left, Height=r.Bottom-r.Top, Visible=Native.IsWindowVisible(child) }); return true;
        },IntPtr.Zero);
        // Read control structure and geometry only: never capture names, tab
        // titles, address values, file lists, document text or screenshots.
        // Fetch each sibling group's structural properties in one provider call.
        // This cache lives only for this inspection: it cannot authorize a
        // later attachment or reuse a previous window's layout.
        report.NativeInspectionMs=timing.ElapsedMilliseconds;timing.Restart();
        var cache=new CacheRequest { TreeScope=TreeScope.Element, TreeFilter=Automation.RawViewCondition };
        cache.Add(AutomationElement.ClassNameProperty);
        cache.Add(AutomationElement.AutomationIdProperty);
        cache.Add(AutomationElement.ControlTypeProperty);
        cache.Add(AutomationElement.BoundingRectangleProperty);
        var automation=AutomationElement.FromHandle(window).GetUpdatedCache(cache);
        var childrenCache=cache.Clone();childrenCache.TreeScope=TreeScope.Children;
        var queue=new Queue<Tuple<AutomationElement,int,bool>>();
        queue.Enqueue(Tuple.Create(automation,0,false));
        int count=0, tabViews=0, addButtons=0; bool navigation=false, commands=false;
        while(queue.Count>0 && count++<600) {
            var item=queue.Dequeue(); var element=item.Item1; var info=element.Cached;
            var rect=info.BoundingRectangle;
            bool tabRoot=info.ClassName=="Microsoft.UI.Xaml.Controls.TabView" && info.AutomationId=="TabView";
            bool inTabs=item.Item3||tabRoot;
            if(tabRoot) ++tabViews;
            if(inTabs && info.ControlType==ControlType.TabItem) ++report.TabCount;
            if(inTabs && info.AutomationId=="AddButton") ++addButtons;
            if(info.AutomationId=="NavigationCommands") navigation=true;
            if(info.AutomationId=="FileExplorerCommandBar") commands=true;
            if(rect.IsEmpty || rect.Top>=root.Top+220 || item.Item2>13) continue;
            report.HeaderControls.Add(new { Depth=item.Item2, Class=info.ClassName, Id=info.AutomationId, Type=info.ControlType==null?"Unspecified":info.ControlType.ProgrammaticName, InTabs=inTabs, X=rect.Left-root.Left, Y=rect.Top-root.Top, Width=rect.Width, Height=rect.Height });
            // Folder content is never traversed, even if it moves into the band.
            if(info.ClassName=="DUIViewWndClassName" || info.ClassName=="ShellTabWindowClass" || info.ClassName=="UIItemsView") continue;
            foreach(AutomationElement child in element.GetUpdatedCache(childrenCache).CachedChildren) queue.Enqueue(Tuple.Create(child,item.Item2+1,inTabs));
        }
        report.HeaderRecognized=queue.Count==0 && tabViews==1 && addButtons==1 && navigation && commands && (threadScoped?report.TabCount>=1:report.TabCount==1);
        report.HeaderInspectionMs=timing.ElapsedMilliseconds;
        // Recheck identity after the asynchronous automation reads. This report
        // is evidence only, never a reusable authorization token for injection.
        if(!Native.IsWindow(window) || Native.Pid(window)!=report.ProcessId) throw new InvalidOperationException("The test window changed during inspection.");
        report.Reason=before==null?"Existing window inspected read-only; no disposable launch baseline was supplied.":scope.Reject();
        if(report.Reason==null && !report.HeaderRecognized) report.Reason=threadScoped?"The supported Explorer tab header was not recognized. No skin may attach.":"The expected single-tab Explorer header was not recognized. No skin may attach.";
        report.Status=report.Reason==null?"Isolated layout captured; decoration not installed":"No attachment: "+report.Reason;
        return report;
    }
    internal static void Save(CheckReport report) {
        string temp=ReportPath+".tmp"; File.WriteAllText(temp,new JavaScriptSerializer().Serialize(report),new UTF8Encoding(false));
        if(File.Exists(ReportPath)) File.Replace(temp,ReportPath,null); else File.Move(temp,ReportPath);
    }
}

internal sealed class CheckForm : Form {
    readonly Label status=new Label(); readonly Button open=new Button(), check=new Button();
    HashSet<int> before; DateTime started; string folder; IntPtr target; bool busy;
    internal CheckForm() {
        Text="SLATE - Explorer compatibility check"; ClientSize=new Size(620,325); FormBorderStyle=FormBorderStyle.FixedDialog; MaximizeBox=false;
        Font=new Font("Segoe UI",10); StartPosition=FormStartPosition.CenterScreen;
        var heading=new Label { Text="Prepare one isolated Explorer test window", Location=new Point(22,20), Size=new Size(575,30), Font=new Font("Segoe UI",12,FontStyle.Bold) };
        var explanation=new Label { Text="This checks Explorer's process and tab layout. It does not apply a skin.\r\nYour other folders can stay open. LiteStep stays stopped.",Location=new Point(22,60),Size=new Size(575,60) };
        open.Text="1. Open test folder"; open.SetBounds(22,135,275,40); open.Click+=async(s,e)=>await Run(true);
        check.Text="2. Check compatibility"; check.SetBounds(315,135,275,40); check.Enabled=false; check.Click+=async(s,e)=>await Run(false);
        status.Text="Open the test folder when convenient. Leave it on its initial single tab, then check compatibility."; status.SetBounds(22,200,570,100);
        Controls.AddRange(new Control[]{heading,explanation,open,check,status});
        // There is no injected state to detach. Closing must remain available
        // even if an external accessibility provider takes too long to answer.
    }
    async Task Run(bool start) {
        if(busy)return; busy=true; open.Enabled=check.Enabled=false;
        status.Text=start?"Opening only the disposable test folder...":"Reading Explorer's window and tab structure...";
        try {
            if(start) {
                if(target!=IntPtr.Zero && Native.IsWindow(target)) throw new InvalidOperationException("The test folder is already open. Check compatibility, or close that test folder before opening another.");
                folder=Path.Combine(Inspect.DirectoryPath,"TestFolders","SLATE-Explorer-Preview-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss-fff"));
                Directory.CreateDirectory(folder);
                File.WriteAllText(Path.Combine(folder,"About this test.txt"),"Disposable Explorer compatibility check. No skin is applied. No working files are needed. Close this window when finished.");
                before=Inspect.ExplorerPids(); started=DateTime.UtcNow;
                using(var child=Process.Start(new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe"),"/separate,\""+folder+"\""){UseShellExecute=false})) {}
                string marker=Path.GetFileName(folder);
                target=await Task.Run(()=>{
                    for(int i=0;i<80;++i) {
                        var hits=Native.Windows().Where(w=>Native.Class(w)=="CabinetWClass" && Native.Title(w).IndexOf(marker,StringComparison.Ordinal)>=0).ToList();
                        if(hits.Count==1)return hits[0]; Thread.Sleep(125);
                    }
                    return IntPtr.Zero;
                });
                if(target==IntPtr.Zero)throw new InvalidOperationException("The test window was not identified. Nothing was changed. Close the test folder before retrying.");
                status.Text="The test folder is open. Keep its initial single tab and click Check compatibility. The window still has its native appearance.";
            } else {
                var report=await Task.Run(()=>Inspect.Read(target,before,started)); Inspect.Save(report);
                status.Text=report.Status+"\r\nReport saved as explorer-check.json next to this program.";
            }
        } catch(Exception ex) {status.Text="No skin was attached. "+ex.Message;}
        finally {busy=false; open.Enabled=true; check.Enabled=target!=IntPtr.Zero && Native.IsWindow(target);}
    }
}

internal static class Program {
    static int SelfTest() {
        Func<Scope> good=()=>new Scope{IdentityKnown=true,NewProcess=true,NormalWindow=true,FolderWindows=1};
        var cases=new List<Scope>{good()};
        var c=good();c.IdentityKnown=false;cases.Add(c);
        c=good();c.NewProcess=false;cases.Add(c);
        c=good();c.OwnsShell=true;cases.Add(c);
        c=good();c.FolderWindows=2;cases.Add(c);
        c=good();c.FolderWindows=0;cases.Add(c);
        c=good();c.UnexpectedWindow=true;cases.Add(c);
        c=good();c.NormalWindow=false;cases.Add(c);
        for(int i=0;i<cases.Count;++i)if((cases[i].Reject()==null)!=(i==0))return 20+i;
        if(!NativeShellCases())return 30;
        File.WriteAllText(Path.Combine(Inspect.DirectoryPath,"self-test.json"),"{\"scopeCases\":8,\"shellSurfaceCases\":12,\"passed\":true,\"windowInteraction\":false}"); return 0;
    }
    static bool NativeShellCases() {
        return Inspect.ShellSurface("Shell_TrayWnd",false,false,false,0,0,96)
            && Inspect.ShellSurface("Shell_SecondaryTrayWnd",false,false,false,0,0,96)
            && Inspect.ShellSurface("Progman",false,false,false,0,0,96)
            && Inspect.ShellSurface("OtherShell",true,false,false,0,0,96)
            && Inspect.ShellSurface("WorkerW",false,true,false,133,38,96)
            && Inspect.ShellSurface("WorkerW",false,false,true,133,38,96)
            && Inspect.ShellSurface("WorkerW",false,false,false,3440,1440,96)
            && Inspect.ShellSurface("WorkerW",false,false,false,133,38,0)
            && Inspect.ShellSurface("WorkerW",false,false,false,-1,38,96)
            && !Inspect.ShellSurface("WorkerW",false,false,false,133,38,96)
            && !Inspect.ShellSurface("WorkerW",false,false,false,166,47,120)
            && !Inspect.ShellSurface("CabinetWClass",false,true,false,1212,651,120);
    }
    [STAThread] static int Main(string[] args) {
        try {
            Native.SetProcessDpiAwarenessContext(new IntPtr(-4));
            if(args.Length==1 && args[0]=="--self-test")return SelfTest();
            if(args.Length==2 && args[0]=="--audit-window") {
                var report=Inspect.Read(new IntPtr(Convert.ToInt64(args[1],16)),null,DateTime.MinValue); Inspect.Save(report); return report.HeaderRecognized?0:3;
            }
            if(args.Length!=0)return 2;
            bool fresh; using(var single=new Mutex(true,"Local\\LiteStep.Explorer.CompatibilityCheck",out fresh)) {
                if(!fresh){MessageBox.Show("An Explorer compatibility check is already open.");return 0;}
                Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new CheckForm());
            }
            return 0;
        } catch(Exception ex) {File.WriteAllText(Path.Combine(Inspect.DirectoryPath,"check-error.txt"),ex.ToString()); return 1;}
    }
}
