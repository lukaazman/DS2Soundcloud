using System;
using System.Diagnostics;
using System.IO;
using System.Media;
using System.Runtime.InteropServices;
using System.Threading;

static class Program
{
    public static void Log(string message) { Console.WriteLine(message); }
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class Enumerator { }
    [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IEnum { int EnumAudioEndpoints(int flow, int state, out ICollection c); }
    [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ICollection { int GetCount(out int n); int Item(int i, out IDevice d); }
    [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IDevice { int Activate(ref Guid id, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
    [ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IManager { int A(IntPtr a, int b, out IntPtr c); int B(IntPtr a, int b, out IntPtr c); int GetSessionEnumerator(out ISessions s); }
    [ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ISessions { int GetCount(out int n); int GetSession(int i, [MarshalAs(UnmanagedType.IUnknown)] out object s); }
    [ComImport, Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IControl { int A(out int x); int B(out IntPtr x); int C(string x, ref Guid y); int D(out IntPtr x); int E(string x, ref Guid y); int F(out Guid x); int G(ref Guid x, ref Guid y); int H(IntPtr x); int I(IntPtr x); int J(out IntPtr x); int K(out IntPtr x); int GetProcessId(out uint pid); }
    [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IVolume { int SetMasterVolume(float v, ref Guid g); int GetMasterVolume(out float v); int SetMute(bool v, ref Guid g); int GetMute(out bool v); }
    static bool Session(uint pid, Action<IVolume> action)
    {
        var en = (IEnum)new Enumerator(); en.EnumAudioEndpoints(0, 1, out var devices); devices.GetCount(out int nd);
        bool found = false;
        for (int d = 0; d < nd; d++)
        {
            devices.Item(d, out var dev); var id = typeof(IManager).GUID;
            if (dev.Activate(ref id, 1, IntPtr.Zero, out var obj) != 0) { Marshal.ReleaseComObject(dev); continue; }
            ((IManager)obj).GetSessionEnumerator(out var sessions); sessions.GetCount(out int n);
            for (int i = 0; i < n; i++) { sessions.GetSession(i, out var s); ((IControl)s).GetProcessId(out uint p); if (p == pid) { action((IVolume)s); found = true; } Marshal.ReleaseComObject(s); }
            Marshal.ReleaseComObject(sessions); Marshal.ReleaseComObject(obj); Marshal.ReleaseComObject(dev);
        }
        Marshal.ReleaseComObject(devices); Marshal.ReleaseComObject(en);
        return found;
    }

    static Guid Group(uint pid) { Guid g = Guid.Empty; Session(pid, v => ((IControl)v).F(out g)); return g; }

    static MemoryStream Silence()
    {
        var m = new MemoryStream(); var w = new BinaryWriter(m);
        w.Write(System.Text.Encoding.ASCII.GetBytes("RIFF")); w.Write(16036); w.Write(System.Text.Encoding.ASCII.GetBytes("WAVEfmt "));
        w.Write(16); w.Write((short)1); w.Write((short)1); w.Write(8000); w.Write(16000); w.Write((short)2); w.Write((short)16);
        w.Write(System.Text.Encoding.ASCII.GetBytes("data")); w.Write(16000); w.Write(new byte[16000]); m.Position = 0; return m;
    }

    static int Main(string[] args)
    {
        using (var audio = new SoundPlayer(Silence()))
        {
            audio.PlayLooping();
            if (args.Length != 0) { Thread.Sleep(30000); return 0; }
            string childPath = Path.Combine(Path.GetDirectoryName(Process.GetCurrentProcess().MainModule.FileName), "fakegame.exe");
            File.Copy(Process.GetCurrentProcess().MainModule.FileName, childPath, true);
            using (var child = Process.Start(childPath, "child"))
            try
            {
                uint game = (uint)child.Id, self = (uint)Process.GetCurrentProcess().Id; SessionVolume.GamePid = game;
                bool ready = false;
                for (int i = 0; i < 50 && !ready; i++) { Thread.Sleep(100); ready = Session(game, v => { }); }
                if (!ready || !Session(self, v => { })) throw new Exception("audio sessions unavailable");
                var ctx = Guid.Empty;
                Session(self, v => { v.SetMute(false, ref ctx); v.SetMasterVolume(0.8f, ref ctx); });
                Guid selfGroup = Group(self), gameGroup = Group(game);
                if (selfGroup == gameGroup) throw new Exception("control: sessions already grouped");
                Session(game, v => { v.SetMute(false, ref ctx); v.SetMasterVolume(0.25f, ref ctx); });
                if (SessionVolume.Apply() < 1) throw new Exception("helper session not found");
                if (Group(self) != gameGroup) throw new Exception("session not grouped with the game");
                float actual = -1; Session(self, v => v.GetMasterVolume(out actual));
                if (Math.Abs(actual - 0.25f) > 0.002f) throw new Exception("game volume not mirrored: " + actual);
                Session(game, v => v.SetMasterVolume(0.5f, ref ctx)); SessionVolume.Apply();
                Session(self, v => v.GetMasterVolume(out actual));
                if (Math.Abs(actual - 0.5f) > 0.002f) throw new Exception("game volume change not followed: " + actual);
                bool muted = false;
                Session(game, v => v.SetMute(true, ref ctx)); SessionVolume.Apply();
                Session(self, v => v.GetMute(out muted));
                if (!muted) throw new Exception("game mute not mirrored");
                SessionVolume.Apply(true);
                Session(self, v => { v.GetMasterVolume(out actual); v.GetMute(out muted); });
                if (Math.Abs(actual - 0.8f) > 0.002f || muted || Group(self) != selfGroup) throw new Exception("restore failed: " + actual + " " + muted);
                Console.WriteLine("AUDIO SESSION TEST OK"); return 0;
            }
            finally { if (!child.HasExited) child.Kill(); child.WaitForExit(); }
        }
    }
}
