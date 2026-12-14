using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

internal sealed class ExplorerPreviewForm : Form {
    readonly Label status=new Label();
    readonly Button open=new Button(),apply=new Button(),stop=new Button();
    readonly CancellationTokenSource closing=new CancellationTokenSource();
    HashSet<int> baseline; DateTime launched; string folder; IntPtr target;
    uint targetPid; long targetBirth; bool busy,attempted,attached,canStop;
    string activeRequest; readonly System.Windows.Forms.Timer monitor=new System.Windows.Forms.Timer();
    string Here(string leaf){return Path.Combine(Inspect.DirectoryPath,leaf);}
    void Status(string text){if(!IsDisposed&&!closing.IsCancellationRequested)status.Text=text;}
    void Buttons(){if(IsDisposed)return;open.Enabled=!busy&&!attached;apply.Enabled=!busy&&!attempted&&target!=IntPtr.Zero&&Native.IsWindow(target);stop.Enabled=!busy&&canStop;}
    bool SameTarget(){
        try { using(var p=Process.GetProcessById((int)targetPid))return Native.IsWindow(target)&&Native.Pid(target)==targetPid&&p.StartTime.ToUniversalTime().Ticks==targetBirth; }
        catch{return false;}
    }
    void Atomic(string leaf,string contents){
        string path=Here(leaf),temp=path+".tmp";File.WriteAllText(temp,contents,leaf=="target.ini"?Encoding.Unicode:new UTF8Encoding(false));
        for(int i=0;;++i)try {if(File.Exists(path))File.Replace(temp,path,null);else File.Move(temp,path);break;} catch(IOException){if(i>=99)throw;Thread.Sleep(10);}
    }
    string Command(string action){string request=action+" manual-"+Process.GetCurrentProcess().Id+"-"+Guid.NewGuid().ToString("N");Atomic("command.txt",request+"\n");return request;}
    async Task AwaitStatus(string request,string expected){
        var deadline=DateTime.UtcNow.AddSeconds(60);
        while(DateTime.UtcNow<deadline){
            closing.Token.ThrowIfCancellationRequested();
            if(!SameTarget()){if(expected=="stopped")return;throw new InvalidOperationException("The disposable Explorer window closed. No other window was selected.");}
            try {
                string text;using(var stream=new FileStream(Here("preview-status.txt"),FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))using(var reader=new StreamReader(stream))text=reader.ReadToEnd();
                var lines=text.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);
                if(lines.Length>=2&&lines[1]==request){if(lines[0]==expected)return;if(lines[0]=="failed")throw new InvalidOperationException("The adapter rejected this layout or could not finish cleanup. See visual-tree.log; close only the test folder before retrying.");}
            }catch(IOException){}
            await Task.Delay(100,closing.Token);
        }
        throw new InvalidOperationException("Explorer did not acknowledge this request within 60 seconds. Cleanup has been requested. Leave this window open so the log can be reviewed.");
    }
    async Task Open(){
        if(target!=IntPtr.Zero&&Native.IsWindow(target))throw new InvalidOperationException("Close the previous disposable test folder first. Your other folders can stay open.");
        target=IntPtr.Zero;attempted=attached=canStop=false;
        Command("stop");
        folder=Here(Path.Combine("TestFolders","SLATE-Explorer-Preview-"+Guid.NewGuid().ToString("N")));
        Directory.CreateDirectory(folder);Directory.CreateDirectory(Path.Combine(folder,"Test subfolder"));
        File.WriteAllText(Path.Combine(folder,"About this preview.txt"),"Disposable SLATE Explorer decoration test. Test tabs, navigation and resize here. No working files are needed. Use Stop skin to return this window to native appearance.");
        baseline=Inspect.ExplorerPids();launched=DateTime.UtcNow;
        using(var process=Process.Start(new ProcessStartInfo(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"explorer.exe"),"/separate,\""+folder+"\""){UseShellExecute=false})){}
        string marker=Path.GetFileName(folder);
        for(int i=0;i<100;++i){
            await Task.Delay(125,closing.Token);
            var found=Native.Windows().Where(w=>Native.Class(w)=="CabinetWClass"&&Native.Title(w).IndexOf(marker,StringComparison.Ordinal)>=0).ToList();
            if(found.Count==1){target=found[0];targetPid=Native.Pid(target);using(var p=Process.GetProcessById((int)targetPid))targetBirth=p.StartTime.ToUniversalTime().Ticks;break;}
        }
        if(target==IntPtr.Zero)throw new InvalidOperationException("The test folder was not identified. No skin was attached.");
        Status("The disposable folder is open. Leave its single tab selected, then click Apply skin. Your other Explorer windows stay native.");
    }
    async Task Apply(){
        if(!SameTarget())throw new InvalidOperationException("The test window changed. Open a fresh preview.");
        Status("Checking isolation, the single tab and Explorer's layout...");
        var report=await Task.Run(()=>Inspect.Read(target,baseline,launched));closing.Token.ThrowIfCancellationRequested();Inspect.Save(report);
        if(report.Reason!=null)throw new InvalidOperationException(report.Reason);
        if(report.ProcessCreatedUtcTicks!=targetBirth)throw new InvalidOperationException("Process identity changed.");
        uint pid;uint tid=Native.GetWindowThreadProcessId(target,out pid);
        using(var controller=Process.GetCurrentProcess()){
            Atomic("target.ini","[Target]\r\nWindow="+target.ToInt64()+"\r\nPid="+pid+"\r\nThread="+tid+"\r\nCreated="+new DateTime(targetBirth,DateTimeKind.Utc).ToFileTimeUtc()+"\r\nFolder="+folder+"\r\nControllerPid="+controller.Id+"\r\nControllerCreated="+controller.StartTime.ToUniversalTime().ToFileTimeUtc()+"\r\n");
        }
        Atomic("visual-tree.log","");Command("restore");attempted=canStop=true;
        Status("Attaching only to the isolated test folder...");
        var info=new ProcessStartInfo(Here("SlateExplorerAttach.exe"),"--attach-window "+target.ToInt64()){UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden,RedirectStandardOutput=true,RedirectStandardError=true};
        using(var host=Process.Start(info)){
            var stdout=host.StandardOutput.ReadToEndAsync();var stderr=host.StandardError.ReadToEndAsync();
            bool exited=await Task.Run(()=>host.WaitForExit(30000));closing.Token.ThrowIfCancellationRequested();
            if(!exited)throw new InvalidOperationException("The attach host timed out. Cleanup was requested; close only the test folder before retrying.");
            File.WriteAllText(Here("manual-attach.log"),(await stdout)+(await stderr));
            if(host.ExitCode!=0)throw new InvalidOperationException("The adapter could not attach. See manual-attach.log. The test folder can be closed; no other window was selected.");
        }
        closing.Token.ThrowIfCancellationRequested();
        Status("Applying SLATE to the title area; waiting for Explorer's acknowledgement...");
        string request=Command("apply");await AwaitStatus(request,"applied");activeRequest=request;attached=true;
        Status("SLATE is applied to this test window. Check tabs, +, navigation, dragging and resizing, then the three caption buttons. Stop skin restores native appearance.");
    }
    async Task Stop(){
        Status("Restoring native brushes and removing SLATE controls...");
        var request=Command("stop");await AwaitStatus(request,"stopped");attached=canStop=false;
        Status("Skin stopped. The test window is native again. Close only that test folder before starting another preview.");
    }
    async Task Run(int action){
        if(busy)return;busy=true;Buttons();
        try{if(action==0)await Open();else if(action==1)await Apply();else await Stop();}
        catch(OperationCanceledException){}
        catch(Exception ex){if(action!=0){try{Command("stop");}catch{}canStop=false;}Status(ex.Message);}
        finally{busy=false;Buttons();}
    }
    internal ExplorerPreviewForm(){
        Text="SLATE - Explorer decoration preview 4";ClientSize=new Size(660,350);StartPosition=FormStartPosition.CenterScreen;FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;Font=new Font("Segoe UI",10);
        var heading=new Label{Text="Explorer title bar and caption buttons",Location=new Point(22,20),Size=new Size(610,30),Font=new Font("Segoe UI",12,FontStyle.Bold)};
        var help=new Label{Text="Only the new disposable folder receives the skin. Keep working files out of\r\nthis test window. LiteStep stays stopped; other windows stay native.",Location=new Point(22,62),Size=new Size(610,65)};
        open.Text="1. Open test folder";open.SetBounds(22,140,195,40);open.Click+=async(s,e)=>await Run(0);
        apply.Text="2. Apply skin";apply.SetBounds(230,140,195,40);apply.Click+=async(s,e)=>await Run(1);
        stop.Text="Stop skin";stop.SetBounds(438,140,195,40);stop.Click+=async(s,e)=>await Run(2);
        status.Text="Open a fresh test folder when ready. The compatibility-check folder can be closed; it will not be reused.";status.SetBounds(22,210,610,110);
        Controls.AddRange(new Control[]{heading,help,open,apply,stop,status});Buttons();
        monitor.Interval=500;monitor.Tick+=(s,e)=>{
            if(busy||!attached)return;
            if(!SameTarget()){attached=canStop=false;Status("The test window closed. Its decoration session has ended.");Buttons();return;}
            try{
                string text;using(var stream=new FileStream(Here("preview-status.txt"),FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))using(var reader=new StreamReader(stream))text=reader.ReadToEnd();
                var lines=text.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);
                if(lines.Length>=2&&lines[1]==activeRequest&&(lines[0]=="stopped"||lines[0]=="failed")){
                    attached=canStop=false;Status("The adapter stopped after the test window's scope or layout changed. Close only the disposable folder before starting another preview. Details are in visual-tree.log.");Buttons();
                }
            }catch(IOException){}
        };monitor.Start();
        FormClosing+=(s,e)=>{monitor.Stop();monitor.Dispose();closing.Cancel();if(attempted)try{Command("stop");}catch{};};
    }
}
internal static class ExplorerPreview {
    [STAThread] static int Main(string[] args){
        Native.SetProcessDpiAwarenessContext(new IntPtr(-4));
        if(args.Length==1&&args[0]=="--check-package")return File.Exists(Path.Combine(Inspect.DirectoryPath,"SlateExplorerAttach.exe"))&&File.Exists(Path.Combine(Inspect.DirectoryPath,"SlateExplorerTap.dll"))?0:2;
        if(args.Length>0)return 2;
        bool fresh;using(var single=new Mutex(true,"Local\\LiteStep.Explorer.ManualDecorationPreview",out fresh)){
            if(!fresh){MessageBox.Show("An Explorer decoration preview is already open.");return 0;}
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);Application.Run(new ExplorerPreviewForm());
        }return 0;
    }
}
