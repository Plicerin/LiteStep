using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
namespace LiteStep.Staging {
 public sealed class WindowMetadata {
  public long Window, Created; public int ProcessId; public uint ThreadId;
  public string ClassName, App, ImagePath;
  public bool Accessible, Minimized, Maximized, Visible, CaptionSurface;
  delegate bool EnumProc(IntPtr w, IntPtr p);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb,IntPtr p);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent,EnumProc cb,IntPtr p);
  [DllImport("user32.dll")] static extern IntPtr GetParent(IntPtr w);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr w);
  [DllImport("user32.dll")] static extern bool IsIconic(IntPtr w);
  [DllImport("user32.dll")] static extern bool IsZoomed(IntPtr w);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out int p);
  [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr w,StringBuilder s,int n);
  [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode)] static extern bool QueryFullProcessImageName(IntPtr p,uint flags,StringBuilder name,ref int size);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr p);
  [DllImport("kernel32.dll")] static extern bool GetProcessTimes(IntPtr p,out long created,out long exited,out long kernel,out long user);
  public static WindowMetadata Identity(int pid){
   var r=new WindowMetadata{ProcessId=pid,App="Unknown",ImagePath=""};
   IntPtr handle=OpenProcess(0x1000,false,pid);
   if(handle!=IntPtr.Zero){try{
    var path=new StringBuilder(32768);int size=path.Capacity;long exited,kernel,user;
    if(QueryFullProcessImageName(handle,0,path,ref size)&&GetProcessTimes(handle,out r.Created,out exited,out kernel,out user)){
     r.ImagePath=path.ToString();r.App=System.IO.Path.GetFileNameWithoutExtension(r.ImagePath);r.Accessible=true;
    }
   }finally{CloseHandle(handle);}}
   return r;
  }
  public static WindowMetadata[] Read(){
   var rows=new List<WindowMetadata>();
   EnumWindows((w,p)=>{
    if(rows.Count>=512)return false;
    bool visible=IsWindowVisible(w);
    var cls=new StringBuilder(256);GetClassName(w,cls,cls.Capacity);
    // Hidden app frames still matter for shared-process/thread compatibility.
    if(!visible&&cls.ToString()!="Notepad"&&cls.ToString()!="CabinetWClass")return true;
    int pid;uint tid=GetWindowThreadProcessId(w,out pid);
    var r=Identity(pid);r.Window=w.ToInt64();r.ThreadId=tid;r.Minimized=IsIconic(w);r.Maximized=IsZoomed(w);r.Visible=visible;r.ClassName=cls.ToString();
    string surface=r.App.Equals("Notepad",StringComparison.OrdinalIgnoreCase)&&r.ClassName=="Notepad"?"LiteStep.Notepad.CaptionControls.3":r.App.Equals("explorer",StringComparison.OrdinalIgnoreCase)&&r.ClassName=="CabinetWClass"?"LiteStep.Explorer.CaptionControls.1":null;
    if(surface!=null)EnumChildWindows(w,(child,unused)=>{var name=new StringBuilder(128);GetClassName(child,name,name.Capacity);if(GetParent(child)==w&&name.ToString()==surface)r.CaptionSurface=true;return !r.CaptionSurface;},IntPtr.Zero);
    rows.Add(r);return true;
   },IntPtr.Zero);
   return rows.ToArray();
  }
 }
}
