using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;

// Sets the Windows mixer volume of this helper's own audio (WebView2 plays sound from a child process).
// The SoundCloud widget only takes whole percent steps; the mixer takes any float, which the quiet
// in-game levels need (Master Volume 17 is about -50 dB).
static class SessionVolume
{
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator { }
    [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceEnumerator { int EnumAudioEndpoints(int flow, int state, out IMMDeviceCollection c); }
    [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceCollection { int GetCount(out int n); int Item(int i, out IMMDevice d); }
    [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDevice { int Activate(ref Guid iid, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
    [ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionManager2 { int GetAudioSessionControl(IntPtr a, int b, out IntPtr c); int GetSimpleAudioVolume(IntPtr a, int b, out IntPtr c); int GetSessionEnumerator(out IAudioSessionEnumerator e); }
    [ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionEnumerator { int GetCount(out int n); int GetSession(int i, [MarshalAs(UnmanagedType.IUnknown)] out object s); }
    [ComImport, Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioSessionControl2
    {
        int GetState(out int s); int GetDisplayName(out IntPtr n); int SetDisplayName(string n, ref Guid g); int GetIconPath(out IntPtr p); int SetIconPath(string p, ref Guid g);
        int GetGroupingParam(out Guid g); int SetGroupingParam(ref Guid g, ref Guid c); int RegisterAudioSessionNotification(IntPtr n); int UnregisterAudioSessionNotification(IntPtr n);
        int GetSessionIdentifier(out IntPtr s); int GetSessionInstanceIdentifier(out IntPtr s); int GetProcessId(out uint pid);
    }
    [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ISimpleAudioVolume { int SetMasterVolume(float v, ref Guid g); int GetMasterVolume(out float v); }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct PROCESSENTRY32 { public uint dwSize, cntUsage, th32ProcessID; public IntPtr th32DefaultHeapID; public uint th32ModuleID, cntThreads, th32ParentProcessID; public int pcPriClassBase; public uint dwFlags; [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string szExeFile; }
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr CreateToolhelp32Snapshot(uint flags, uint pid);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool Process32FirstW(IntPtr snap, ref PROCESSENTRY32 e);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool Process32NextW(IntPtr snap, ref PROCESSENTRY32 e);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);

    static readonly Dictionary<uint, string> Names = new Dictionary<uint, string>();

    static Dictionary<uint, uint> ParentMap()
    {
        var map = new Dictionary<uint, uint>();
        Names.Clear();
        IntPtr snap = CreateToolhelp32Snapshot(2, 0);
        var e = new PROCESSENTRY32 { dwSize = (uint)Marshal.SizeOf(typeof(PROCESSENTRY32)) };
        if (Process32FirstW(snap, ref e)) do { map[e.th32ProcessID] = e.th32ParentProcessID; Names[e.th32ProcessID] = e.szExeFile; } while (Process32NextW(snap, ref e));
        CloseHandle(snap);
        return map;
    }

    // WebView2 shares one browser process per profile, so the audio process may sit under another
    // DS2SoundCloud.exe (game and test at once). Any DS2SoundCloud ancestor counts.
    static bool IsOurs(uint pid, Dictionary<uint, uint> parents, uint self)
    {
        for (int depth = 0; depth < 6 && pid != 0; depth++)
        {
            if (pid == self || (BrowserPid != 0 && pid == BrowserPid) || (Names.TryGetValue(pid, out var n) && string.Equals(n, SelfName, StringComparison.OrdinalIgnoreCase))) return true;
            if (!parents.TryGetValue(pid, out var parent) || parent == pid) return false;
            pid = parent;
        }
        return false;
    }

    public static bool Debug;
    public static uint BrowserPid; // this helper's WebView2 browser process (set by PlayerForm)
    static readonly string SelfName = Process.GetCurrentProcess().ProcessName + ".exe";

    // Applies the volume to every audio session owned by this process or its children. Returns how many were set.
    public static int Apply(float volume)
    {
        volume = Math.Max(0f, Math.Min(1f, volume));
        int set = 0;
        try
        {
            var self = (uint)Process.GetCurrentProcess().Id;
            var parents = ParentMap();
            var en = (IMMDeviceEnumerator)new MMDeviceEnumerator();
            en.EnumAudioEndpoints(0, 1, out var devices);
            devices.GetCount(out int nd);
            for (int d = 0; d < nd; d++)
            {
                devices.Item(d, out var dev);
                var iid = typeof(IAudioSessionManager2).GUID;
                if (dev.Activate(ref iid, 1, IntPtr.Zero, out var mgr) != 0) continue;
                ((IAudioSessionManager2)mgr).GetSessionEnumerator(out var sessions);
                sessions.GetCount(out int n);
                for (int i = 0; i < n; i++)
                {
                    sessions.GetSession(i, out var s);
                    ((IAudioSessionControl2)s).GetProcessId(out uint pid);
                    if (Debug) Program.Log($"session dev{d} pid {pid} parent {(parents.TryGetValue(pid, out var pp) ? pp : 0)} self {self} ours {IsOurs(pid, parents, self)} map {parents.Count}");
                    if (!IsOurs(pid, parents, self)) continue;
                    var ctx = Guid.Empty;
                    ((ISimpleAudioVolume)s).SetMasterVolume(volume, ref ctx);
                    set++;
                }
            }
        }
        catch (Exception ex) { Program.Log("session volume failed: " + ex.Message); }
        return set;
    }
}
