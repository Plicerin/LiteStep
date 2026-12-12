using System;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace LiteStep.Slate {
 public sealed class LauncherForm : Form {
  [StructLayout(LayoutKind.Sequential)] struct Rect { public int Left,Top,Right,Bottom; }
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate IntPtr CreateDelegate(IntPtr window);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int StateDelegate(IntPtr context);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int DispatchDelegate(IntPtr context,uint message,IntPtr a,IntPtr b,out IntPtr result);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void PaintDelegate(IntPtr context,IntPtr dc);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void LayoutDelegate(IntPtr context);
  [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int ContentDelegate(IntPtr context,out Rect rect);
  static IntPtr library;
  static CreateDelegate create;
  static StateDelegate attach,release,moving,attached;
  static DispatchDelegate dispatch;
  static PaintDelegate paint;
  static LayoutDelegate layout;
  static ContentDelegate content;
  IntPtr context;
  bool arranging;
  public Panel Content {get; private set;}
  public string FrameError {get; private set;} = "";
  public bool FrameAttached {get {return context!=IntPtr.Zero && attached(context)!=0;}}
  [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr DefWindowProc(IntPtr w,int message,IntPtr a,IntPtr b);
  static T Export<T>(string name) where T:Delegate {return Marshal.GetDelegateForFunctionPointer<T>(NativeLibrary.GetExport(library,name));}
  public static void Configure(string dll) {
   if(library!=IntPtr.Zero)return;
   library=NativeLibrary.Load(Path.GetFullPath(dll));
   create=Export<CreateDelegate>("SlateFrameCreate");attach=Export<StateDelegate>("SlateFrameAttach");release=Export<StateDelegate>("SlateFrameRelease");moving=Export<StateDelegate>("SlateFrameMoving");
   attached=Export<StateDelegate>("SlateFrameAttached");
   dispatch=Export<DispatchDelegate>("SlateFrameDispatch");paint=Export<PaintDelegate>("SlateFramePaint");layout=Export<LayoutDelegate>("SlateFrameLayout");content=Export<ContentDelegate>("SlateFrameContent");
   // Keep this small code module loaded for the process lifetime. Each form's
   // native context is released on its own UI thread at WM_NCDESTROY.
  }
  [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr LoadImage(IntPtr module,IntPtr id,uint type,int width,int height,uint flags);
  [DllImport("user32.dll")] static extern bool DestroyIcon(IntPtr icon);
  public static Icon LoadMark(int pixels) {
   if(library==IntPtr.Zero)return null;
   IntPtr image=LoadImage(library,new IntPtr(101),1,pixels,pixels,0);
   if(image==IntPtr.Zero)return null;
   try{using(var handle=System.Drawing.Icon.FromHandle(image))return (Icon)handle.Clone();}
   finally{DestroyIcon(image);}
  }
  readonly Icon mark;
  protected override void Dispose(bool disposing) {
   base.Dispose(disposing);
   if(disposing)mark?.Dispose();
  }
  public LauncherForm() {
   mark=LoadMark(SystemInformation.IconSize.Width);
   if(mark!=null)Icon=mark;
   SetStyle(ControlStyles.UserPaint|ControlStyles.AllPaintingInWmPaint|ControlStyles.OptimizedDoubleBuffer,true);
   Content=new Panel();Content.BackColor=Color.Transparent;Controls.Add(Content);
   AutoScaleMode=AutoScaleMode.Dpi;
  }
  public void SetContentSize(int width,int height) {
   int dpi=DeviceDpi;
   ClientSize=new Size(width+8*dpi/96,height+42*dpi/96);
   ArrangeFrame();
  }
  protected override void OnHandleCreated(EventArgs e) {
   base.OnHandleCreated(e);
   if(library==IntPtr.Zero){FrameError="SLATE renderer was not loaded.";return;}
   context=create(Handle);
   if(context==IntPtr.Zero){FrameError="SLATE frame allocation failed.";return;}
   // Publish context before attaching: reframe reenters this WndProc.
   if(attach(context)==0){FrameError="SLATE frame could not attach. The native frame is retained.";if(release(context)!=0)context=IntPtr.Zero;}
   ArrangeFrame();
  }
  void ArrangeFrame() {
   if(arranging||Content==null||!IsHandleCreated)return;
   arranging=true;
   try {
    Rect rect;
    if(context!=IntPtr.Zero && content(context,out rect)!=0){Content.SetBounds(rect.Left,rect.Top,Math.Max(0,rect.Right-rect.Left),Math.Max(0,rect.Bottom-rect.Top));layout(context);}
    else Content.Bounds=ClientRectangle;
    Invalidate();
   }finally{arranging=false;}
  }
  protected override void OnResize(EventArgs e){base.OnResize(e);ArrangeFrame();}
  protected override void OnDpiChanged(DpiChangedEventArgs e){base.OnDpiChanged(e);ArrangeFrame();}
  protected override void OnPaint(PaintEventArgs e) {
   base.OnPaint(e);
   if(context!=IntPtr.Zero){IntPtr dc=e.Graphics.GetHdc();try{paint(context,dc);}finally{e.Graphics.ReleaseHdc(dc);}}
  }
  protected override void WndProc(ref Message m) {
   if(FrameAttached && m.Msg==0x317){
    // DrawToBitmap requests a native nonclient title as well. Our real title
    // is client content; print it and its children without a second caption.
    m.Result=DefWindowProc(m.HWnd,m.Msg,m.WParam,new IntPtr(m.LParam.ToInt64() & ~2L));return;
   }
   if(FrameAttached && m.Msg==0x318){
    using(Graphics graphics=Graphics.FromHdc(m.WParam))using(PaintEventArgs e=new PaintEventArgs(graphics,ClientRectangle)){OnPaintBackground(e);OnPaint(e);}
    m.Result=IntPtr.Zero;return;
   }
   IntPtr result;
   if(context!=IntPtr.Zero && dispatch(context,(uint)m.Msg,m.WParam,m.LParam,out result)!=0){m.Result=result;return;}
   base.WndProc(ref m);
   if(m.Msg==0x82 && context!=IntPtr.Zero){if(release(context)!=0)context=IntPtr.Zero;}
   if(m.Msg==0x47 && context!=IntPtr.Zero && moving(context)!=0){Update();Content.Update();}
  }
 }
}
