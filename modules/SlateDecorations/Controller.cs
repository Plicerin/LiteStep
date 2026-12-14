using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

internal sealed class DecorationsForm:Form {
    readonly DecorationSession[] sessions;
    readonly Label[] statuses=new Label[2];readonly CheckBox[] enabled=new CheckBox[2];
    readonly Button[] opens=new Button[2],applies=new Button[2],stops=new Button[2];
    readonly Button stopAll=new Button();readonly Label footer=new Label();
    readonly ComboBox design=new ComboBox();string[] themeFiles;
    readonly System.Windows.Forms.Timer timer=new System.Windows.Forms.Timer();
    readonly string directory,preferencePath;readonly EventWaitHandle ownerStop;readonly Process owner;readonly long ownerBirth;
    bool exiting,allowClose,stopping,settingDesign;int selectedDesign;
    internal DecorationsForm(string path,Process parent,long created,EventWaitHandle stop,string preferences){
        directory=path;owner=parent;ownerBirth=created;ownerStop=stop;preferencePath=preferences;
        DecorationPreferences saved;string preferenceError=null;try{saved=DecorationPreferences.Load(preferencePath);}catch(Exception e){saved=new DecorationPreferences();preferenceError=e.Message;}
        sessions=new DecorationSession[]{new NotepadSession(Path.Combine(path,"Notepad")),new ExplorerSession(Path.Combine(path,"Explorer"))};
        Text="LiteStep decorations";ClientSize=new Size(760,555);MinimumSize=Size;MaximumSize=Size;MaximizeBox=false;
        StartPosition=FormStartPosition.CenterScreen;Font=new Font("Segoe UI",10);BackColor=Color.FromArgb(32,42,53);ForeColor=Color.FromArgb(232,237,242);
        var heading=new Label{Text="LiteStep window decorations",AutoSize=true,Location=new Point(22,16),Font=new Font("Segoe UI",14,FontStyle.Bold)};
        var help=new Label{Text="Enable an adapter, open its disposable test window, then apply the skin.\r\nBoth can run together. This panel does not start the LiteStep desktop.",Location=new Point(22,54),Size=new Size(710,48)};
        Controls.AddRange(new Control[]{heading,help});
        var designLabel=new Label{Text="Decoration design",Location=new Point(22,112),Size=new Size(190,30)};Controls.Add(designLabel);
        design.DropDownStyle=ComboBoxStyle.DropDownList;design.BackColor=SystemColors.Window;design.ForeColor=SystemColors.WindowText;design.SetBounds(235,109,315,32);Controls.Add(design);
        themeFiles=Directory.GetFiles(Path.Combine(path,"Themes"),"decoration.ini",SearchOption.AllDirectories).OrderBy(f=>Path.GetFileName(Path.GetDirectoryName(f))=="SLATE"?0:1).ThenBy(f=>f).ToArray();
        design.Items.Add("Off");foreach(var file in themeFiles)design.Items.Add(Path.GetFileName(Path.GetDirectoryName(file)));
        design.SelectedItem=saved.Mode;if(design.SelectedIndex<0)design.SelectedIndex=0;selectedDesign=design.SelectedIndex;
        for(int i=0;i<2;++i){var session=sessions[i];int y=175+i*132;
            enabled[i]=new CheckBox{Text="Enable "+session.Name,Location=new Point(22,y),Size=new Size(205,30),Checked=i==0?saved.Notepad:saved.Explorer};
            opens[i]=MakeButton("Open test window",235,y,160);applies[i]=MakeButton("Apply skin",405,y,145);stops[i]=MakeButton("Stop skin",560,y,170);
            statuses[i]=new Label{Location=new Point(22,y+43),Size=new Size(708,75)};
            Controls.Add(enabled[i]);Controls.Add(statuses[i]);
            enabled[i].CheckedChanged+=async(s,e)=>{UpdateSelection();if(!session.Enabled)await session.Stop();};
            opens[i].Click+=async(s,e)=>await session.Open();
            applies[i].Click+=async(s,e)=>{if(session.Name=="Notepad"&&MessageBox.Show(this,"Use only the disposable SLATE document and empty test tabs. Continue?","Notepad test",MessageBoxButtons.OKCancel,MessageBoxIcon.Information)!=DialogResult.OK)return;await session.Apply();};
            stops[i].Click+=async(s,e)=>await session.Stop();session.Changed=RefreshRows;
        }
        stopAll.Text="Stop all decorations";stopAll.SetBounds(22,448,225,38);StyleButton(stopAll);stopAll.Click+=async(s,e)=>await StopAll(false);Controls.Add(stopAll);
        var save=MakeButton("Save preferences",265,448,225);save.Click+=(s,e)=>{try{new DecorationPreferences{Mode=(string)design.SelectedItem,Notepad=enabled[0].Checked,Explorer=enabled[1].Checked}.Save(preferencePath);footer.Text="Preferences saved for the launcher and the next test. No desktop restart.";}catch(Exception error){footer.Text=error.Message;}};
        footer.SetBounds(22,493,710,50);footer.Text=preferenceError??"Off restores this panel's decorations. Other designs require fresh test windows. Nothing is applied automatically.";Controls.Add(footer);
        design.SelectedIndexChanged+=async(s,e)=>{
            if(settingDesign)return;
            if(design.SelectedIndex>0&&sessions.Any(x=>x.PendingCleanup||(x.Attempted&&x.SameTarget()))){settingDesign=true;design.SelectedIndex=selectedDesign;settingDesign=false;footer.Text="Stop and close both test windows before switching designs.";return;}
            selectedDesign=design.SelectedIndex;UpdateSelection();if(selectedDesign==0)await StopAll(false);
        };UpdateSelection();
        timer.Interval=500;timer.Tick+=async(s,e)=>{
            foreach(var session in sessions)session.Poll();
            if(!exiting&&owner!=null){bool gone;try{gone=owner.HasExited||owner.StartTime.ToUniversalTime().ToFileTimeUtc()!=ownerBirth||ownerStop.WaitOne(0);}catch{gone=true;}
                if(gone)await StopAll(true);
            }
        };timer.Start();
        FormClosing+=async(s,e)=>{if(allowClose)return;e.Cancel=true;await StopAll(true);};
        FormClosed+=(s,e)=>{timer.Stop();timer.Dispose();foreach(var session in sessions)session.EmergencyStop();};RefreshRows();
    }
    Button MakeButton(string text,int x,int y,int width){var b=new Button{Text=text};b.SetBounds(x,y,width,32);StyleButton(b);Controls.Add(b);return b;}
    static void StyleButton(Button b){b.FlatStyle=FlatStyle.Flat;b.BackColor=Color.FromArgb(44,65,84);b.ForeColor=Color.White;b.FlatAppearance.BorderColor=Color.FromArgb(81,107,131);}
    void UpdateSelection(){for(int i=0;i<2;++i){sessions[i].Enabled=design.SelectedIndex>0&&enabled[i].Checked;sessions[i].ThemeFile=design.SelectedIndex>0?themeFiles[design.SelectedIndex-1]:null;if(!sessions[i].Attempted&&!sessions[i].Busy)sessions[i].Status=sessions[i].Enabled?"Ready. Open a disposable test window, then apply the selected design.":"Off for this application. Nothing has been changed.";}RefreshRows();}
    void RefreshRows(){if(IsDisposed)return;for(int i=0;i<2;++i){var s=sessions[i];statuses[i].Text=s.Status;enabled[i].Enabled=design.SelectedIndex>0&&!s.Busy&&!stopping&&!exiting;opens[i].Enabled=s.Enabled&&!s.Busy&&!s.PendingCleanup&&!stopping&&!exiting;applies[i].Enabled=s.Enabled&&!s.Busy&&!s.Attempted&&s.SameTarget()&&!stopping&&!exiting;stops[i].Enabled=!s.Busy&&s.PendingCleanup&&!stopping;}
        stopAll.Enabled=!stopping;design.Enabled=!stopping&&!exiting&&sessions.All(s=>!s.Busy);
    }
    async Task StopAll(bool close){
        if(stopping)return;stopping=true;exiting=close;footer.Text="Restoring both applications; waiting for cleanup acknowledgements...";RefreshRows();
        bool[] results=await Task.WhenAll(sessions.Select(s=>s.Stop()));stopping=false;
        bool done=results.All(x=>x);Protocol.Write(Path.Combine(directory,"controller-status.txt"),done?"stopped; both sessions clean\n":"cleanup pending; at least one session has not acknowledged\n");
        if(done&&close){allowClose=true;Close();return;}
        exiting=false;footer.Text=done?"Both adapters stopped. The applications remain open and native.":"Cleanup is not confirmed. Close only the affected test window, then click Stop all again.";RefreshRows();
    }
}
internal static class DecorationsController {
    [STAThread] static int Main(string[] args){
        string root=AppDomain.CurrentDomain.BaseDirectory;
        if(args.Length==2&&args[0]=="--audit"){
            try{var snapshot=WindowSnapshot.Read();var report=snapshot.Windows.Select(w=>new{App=w.App,Pid=w.Pid,Window=w.Window.ToInt64(),Birth=w.Birth,Thread=WindowSnapshot.Thread(w.Window),Reason=w.Reason,CaptionSurface=DecorationSession.HasCaptionSurface(w.Window,w.App)}).ToArray();Protocol.Write(args[1],new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(report));return 0;}catch{return 2;}
        }
        if(args.Length==4&&args[0]=="--probe"){
            try{Native.SetProcessDpiAwarenessContext(new IntPtr(-4));var report=AutomaticProbe.Read(new IntPtr(long.Parse(args[1])),long.Parse(args[2]));Protocol.Write(args[3],new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(report));return 0;}catch{return 2;}
        }
        if(args.Length==1&&args[0]=="--check-package"){
            string[] files={"SlateDecorations.dll","DecorationThemeTool.exe","THEME-SPEC-v1.md","Themes/SLATE/decoration.ini","Themes/EMBER/decoration.ini","Themes/AERO/decoration.ini","Notepad/SlateNotepadTap.dll","Notepad/SlateNotepadPrototype.exe","Notepad/preview.ini","Notepad/SLATE-Notepad-Prototype-B.txt","Explorer/SlateExplorerTap.dll","Explorer/SlateExplorerAttach.exe"};
            files=files.Concat(new[]{"Automatic/Notepad/SlateNotepadPrototype.exe","Automatic/Notepad/SlateNotepadTap.dll","Automatic/Explorer-v2/SlateExplorerAttach.exe","Automatic/Explorer-v2/SlateExplorerTap.dll"}).ToArray();
            files=files.Concat(new[]{"Automatic/Explorer-v2/adapter-protocol.txt"}).ToArray();
            return files.All(f=>File.Exists(Path.Combine(root,f)))?0:2;
        }
        Process parent=null;EventWaitHandle stop=null,ready=null;long birth=0;
        try{
            string preferences=Path.Combine(root,"decoration-preferences.json");var pointer=Path.Combine(root,"preferences-path.txt");if(File.Exists(pointer))preferences=Path.GetFullPath(Protocol.Read(pointer).Trim());
            bool automatic=args.Length==3&&args[0]=="--automatic"&&args[1]=="--preferences";
            if(automatic)preferences=Path.GetFullPath(args[2]);
            else if(args.Length==2&&args[0]=="--preferences")preferences=Path.GetFullPath(args[1]);
            else if(args.Length!=0){if(args.Length!=5||args[0]!="--module")return 2;
                parent=Process.GetProcessById(int.Parse(args[1]));birth=long.Parse(args[2]);if(parent.HasExited||parent.StartTime.ToUniversalTime().ToFileTimeUtc()!=birth)return 3;
                stop=EventWaitHandle.OpenExisting(args[3]);ready=EventWaitHandle.OpenExisting(args[4]);
            }
            bool fresh;using(var single=new Mutex(true,"Local\\LiteStep.SlateDecorations.Combined",out fresh)){
                if(!fresh){
                    int joined=automatic||parent!=null?ControllerCoordinator.Join(root,preferences,parent,birth,parent==null?null:args[3],parent==null?null:args[4]):4;
                    if(joined==4){Protocol.Write(Path.Combine(root,"controller-conflict.txt"),"An older/manual decoration controller is already running, or belongs to another host. Stop and restore it before updating. No application was closed.");if(parent==null)MessageBox.Show("A decoration controller is already open. Use its Stop and restore all button before updating; your applications can stay open.","SLATE decorations");}
                    return joined;
                }
                // Retain the accepted previews' singleton boundaries too: old
                // controllers must not compete for the process-wide diagnostics.
                bool npFresh,exFresh;using(var np=new Mutex(true,"Local\\LiteStep.Notepad.ManualPreview.Controller",out npFresh))using(var ex=new Mutex(true,"Local\\LiteStep.Explorer.ManualDecorationPreview",out exFresh)){
                    if(!npFresh||!exFresh){if(parent==null)MessageBox.Show("Close the earlier Notepad and Explorer preview controllers first. Their test windows may remain open until you save and close them.","SLATE decorations");return 5;}
                    Native.SetProcessDpiAwarenessContext(new IntPtr(-4));Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
                    if(parent!=null){
                        using(var watcher=new AutomaticForm(root,preferences,parent,birth,stop))
                            watcher.RunBackground(ready);
                    }else{
                        using(Form form=automatic?(Form)new AutomaticForm(root,preferences,null,0,null):new DecorationsForm(root,null,0,null,preferences))
                            Application.Run(form);
                    }
                    return 0;
                }
            }
        }catch(Exception e){try{Protocol.Write(Path.Combine(root,"controller-error.txt"),e.ToString());}catch{}return 1;}
        finally{if(ready!=null)ready.Dispose();if(stop!=null)stop.Dispose();if(parent!=null)parent.Dispose();}
    }
}
