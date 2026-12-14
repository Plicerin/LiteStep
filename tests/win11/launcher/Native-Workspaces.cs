// Windows workspace bridge. The internal manager is acquired only by its exact
// interface IID. Never substitute a guessed vtable for a new Windows build.
// Interface layout reference: MScholtes/VirtualDesktop, VirtualDesktop11-24H2.cs.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace LiteStep.Workspaces {
    [ComImport, Guid("6D5140C1-7436-11CE-8034-00AA006009FA"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ShellServices {
        [return: MarshalAs(UnmanagedType.IUnknown)]
        object QueryService(ref Guid service, ref Guid iid);
    }

    [ComImport, Guid("3F07F4BE-B107-441A-AF0F-39D82529072C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface Desktop {
        void IsViewVisible(IntPtr view, out int visible);
        Guid GetId();
    }

    [ComImport, Guid("92CA9DCD-5622-4BBA-A805-5E9F541BD8C9"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ObjectArray {
        uint GetCount();
        void GetAt(uint index, ref Guid iid, [MarshalAs(UnmanagedType.Interface)] out Desktop item);
    }

    [ComImport, Guid("53F5CA0B-158F-4124-900C-057158060B27"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface DesktopService {
        uint GetCount();
        void MoveViewToDesktop(IntPtr view, Desktop desktop);
        void CanViewMoveDesktops(IntPtr view, out int yes);
        Desktop GetCurrentDesktop();
        ObjectArray GetDesktops();
        void GetAdjacentDesktop(Desktop desktop, int direction, out Desktop adjacent);
        void SwitchDesktop(Desktop desktop);
        void SwitchDesktopAndMoveForegroundView(Desktop desktop);
        Desktop CreateDesktop();
    }

    // Documented interface used for our own picker and disposable test windows.
    [ComImport, Guid("A5CD92FF-29BE-454C-8D04-D82879FB3F1B"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface WindowManager {
        [return: MarshalAs(UnmanagedType.Bool)] bool IsWindowOnCurrentVirtualDesktop(IntPtr window);
        Guid GetWindowDesktopId(IntPtr window);
        void MoveWindowToDesktop(IntPtr window, ref Guid id);
    }

    public sealed class NativeDesktops : IDisposable {
        private object shell;
        private DesktopService manager;
        private WindowManager windows;
        static void Release(object obj) { if (obj != null) Marshal.ReleaseComObject(obj); }

        public NativeDesktops() {
            try {
                shell = Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("C2F03A33-21F5-47FA-B4BB-156362A2F239")));
                var service = new Guid("C5E0CDCA-7B6E-41B2-9FC4-D93975CC467B");
                var iid = typeof(DesktopService).GUID;
                manager = (DesktopService)((ShellServices)shell).QueryService(ref service, ref iid);
                windows = (WindowManager)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("AA509086-5CA9-4C25-8F95-589D3C07B48A")));
            } catch { Dispose(); throw; }
        }

        public Guid Current {
            get {
                var desktop = manager.GetCurrentDesktop();
                try { return desktop.GetId(); }
                finally { Release(desktop); }
            }
        }

        public Guid[] List() {
            var desktops = manager.GetDesktops();
            try {
                uint count = desktops.GetCount();
                if (count < 1 || count > 1024) throw new InvalidOperationException("Unexpected Windows desktop count.");
                var result = new List<Guid>();
                var iid = typeof(Desktop).GUID;
                for (uint i = 0; i < count; i++) {
                    Desktop desktop;
                    desktops.GetAt(i, ref iid, out desktop);
                    try {
                        Guid id = desktop.GetId();
                        if (id == Guid.Empty || result.Contains(id)) throw new InvalidOperationException("Invalid Windows desktop identity.");
                        result.Add(id);
                    } finally { Release(desktop); }
                }
                return result.ToArray();
            } finally { Release(desktops); }
        }

        public void SwitchTo(Guid target) {
            var desktops = manager.GetDesktops();
            try {
                var iid = typeof(Desktop).GUID;
                uint count = desktops.GetCount();
                if (count > 1024) throw new InvalidOperationException("Unexpected Windows desktop count.");
                for (uint i = 0; i < count; i++) {
                    Desktop desktop;
                    desktops.GetAt(i, ref iid, out desktop);
                    try {
                        if (desktop.GetId() == target) { manager.SwitchDesktop(desktop); return; }
                    } finally { Release(desktop); }
                }
                throw new InvalidOperationException("Windows no longer lists that desktop.");
            } finally { Release(desktops); }
        }

        public Guid Create() {
            var desktop = manager.CreateDesktop();
            try { return desktop.GetId(); }
            finally { Release(desktop); }
        }
        [StructLayout(LayoutKind.Sequential)]
        struct CopyPacket { public IntPtr Type; public int Size; public IntPtr Data; }
        [DllImport("user32.dll", SetLastError=true)]
        static extern IntPtr SendMessageTimeout(IntPtr window, uint message, IntPtr sender,
            ref CopyPacket packet, uint flags, uint timeout, out IntPtr result);
        public static int ApplySurface(IntPtr host, Guid desktop) {
            IntPtr data=Marshal.AllocHGlobal(16);
            try {
                Marshal.Copy(desktop.ToByteArray(),0,data,16);
                var packet=new CopyPacket { Type=new IntPtr(0x4C535750), Size=16, Data=data };
                IntPtr result;
                if(SendMessageTimeout(host,0x4A,IntPtr.Zero,ref packet,2,3000,out result)==IntPtr.Zero)return 0;
                return result.ToInt32();
            } finally { Marshal.FreeHGlobal(data); }
        }
        public Guid WindowDesktop(IntPtr window) { return windows.GetWindowDesktopId(window); }
        // Result indexes THIS snapshot, never an earlier UI ordering. The host
        // matches the user's saved GUID before returning a one-based index.
        public static int ApplySelector(IntPtr host, Guid current, Guid[] desktops) {
            if(desktops == null || desktops.Length > 1024)throw new ArgumentException("Invalid desktop snapshot.");
            int size=20+16*desktops.Length;
            IntPtr data=Marshal.AllocHGlobal(size);
            try {
                Marshal.Copy(current.ToByteArray(),0,data,16);
                Marshal.WriteInt32(data,16,desktops.Length);
                for(int i=0;i<desktops.Length;i++)Marshal.Copy(desktops[i].ToByteArray(),0,IntPtr.Add(data,20+16*i),16);
                var packet=new CopyPacket { Type=new IntPtr(0x4C535753), Size=size, Data=data };
                IntPtr result;
                if(SendMessageTimeout(host,0x4A,IntPtr.Zero,ref packet,2,1000,out result)==IntPtr.Zero)return 0;
                long selected=result.ToInt64();
                return selected>0 && selected<=desktops.Length ? (int)selected : 0;
            } finally { Marshal.FreeHGlobal(data); }
        }
        public bool OnCurrentDesktop(IntPtr window) { return windows.IsWindowOnCurrentVirtualDesktop(window); }
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
        [DllImport("kernel32.dll")] static extern uint GetCurrentProcessId();
        public void MoveOwnWindow(IntPtr window, Guid target) {
            uint pid;
            if (GetWindowThreadProcessId(window, out pid) == 0 || pid != GetCurrentProcessId())
                throw new InvalidOperationException("Only this process's own window may be moved.");
            windows.MoveWindowToDesktop(window, ref target);
        }

        public void Dispose() {
            Release(windows); windows = null;
            Release(manager); manager = null;
            Release(shell); shell = null;
        }
    }
}
