using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;

// Keeps this helper's audio (WebView2 plays it from a child process) inside the game's mixer entry.
// Sessions that share the game's grouping GUID show as one slider in both Windows mixers, and that slider
// sets every grouped session to the same value. So the SoundCloud level lives in the widget volume and
// the helper's sessions only mirror the game session's volume and mute.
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
        int GetState(out int s); int GetDisplayName(out IntPtr n); int SetDisplayName([MarshalAs(UnmanagedType.LPWStr)] string n, ref Guid g);
        int GetIconPath(out IntPtr p); int SetIconPath([MarshalAs(UnmanagedType.LPWStr)] string p, ref Guid g);
        int GetGroupingParam(out Guid g); int SetGroupingParam(ref Guid g, ref Guid c); int RegisterAudioSessionNotification(IntPtr n); int UnregisterAudioSessionNotification(IntPtr n);
        int GetSessionIdentifier(out IntPtr s); int GetSessionInstanceIdentifier(out IntPtr s); int GetProcessId(out uint pid);
    }
    [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ISimpleAudioVolume { int SetMasterVolume(float v, ref Guid g); int GetMasterVolume(out float v); int SetMute(bool mute, ref Guid g); int GetMute(out bool mute); }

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
        if (pid == GamePid && GamePid != 0) return false;
        for (int depth = 0; depth < 6 && pid != 0; depth++)
        {
            if (pid == self || (BrowserPid != 0 && pid == BrowserPid) || (Names.TryGetValue(pid, out var n) && string.Equals(n, SelfName, StringComparison.OrdinalIgnoreCase))) return true;
            if (!parents.TryGetValue(pid, out var parent) || parent == pid) return false;
            pid = parent;
        }
        return false;
    }

    public static uint BrowserPid; // this helper's WebView2 browser process (set by PlayerForm)
    public static uint GamePid;
    static readonly string SelfName = Process.GetCurrentProcess().ProcessName + ".exe";
    static Guid _context = new Guid("6f1d2c1e-3b0a-4d8e-9a57-d52c0a5e11b3"); // tags this helper's own mixer changes
    sealed class SessionState { public float Volume; public bool Muted; public Guid Group; }
    static readonly Dictionary<string, SessionState> States = new Dictionary<string, SessionState>();
    sealed class GameLevel { public float Volume; public bool Muted; public Guid Group; }

    // Widget volume in percent for a 0..1 gain; the widget accepts fractions.
    public static float WidgetVolume(float gain) => Math.Max(0f, Math.Min(1f, gain)) * 100f;

    static GameLevel FindGame(IAudioSessionEnumerator sessions)
    {
        GameLevel found = null;
        sessions.GetCount(out int count);
        for (int i = 0; i < count; i++)
        {
            sessions.GetSession(i, out var s);
            ((IAudioSessionControl2)s).GetProcessId(out uint pid);
            if (pid == GamePid && GamePid != 0 && found == null)
            {
                found = new GameLevel();
                ((ISimpleAudioVolume)s).GetMasterVolume(out found.Volume);
                ((ISimpleAudioVolume)s).GetMute(out found.Muted);
                ((IAudioSessionControl2)s).GetGroupingParam(out found.Group);
            }
            Marshal.ReleaseComObject(s);
        }
        return found;
    }

    // Name and icon of the game, so the shared mixer entry reads as the game whichever session Windows shows.
    static string _gameName, _gameIcon;
    static void Describe(IAudioSessionControl2 control)
    {
        if (_gameName == null)
        {
            try
            {
                string path = Process.GetProcessById((int)GamePid).MainModule.FileName;
                var info = FileVersionInfo.GetVersionInfo(path);
                _gameName = !string.IsNullOrWhiteSpace(info.FileDescription) ? info.FileDescription : System.IO.Path.GetFileNameWithoutExtension(path);
                _gameIcon = path + ",0";
            }
            catch (Exception) { _gameName = ""; _gameIcon = ""; }
        }
        if (_gameName.Length > 0) control.SetDisplayName(_gameName, ref _context);
        if (_gameIcon.Length > 0) control.SetIconPath(_gameIcon, ref _context);
    }

    // Mirrors the game's level onto every audio session owned by this process or its children, or puts
    // back what they had before (restore). Returns how many sessions were handled.
    public static int Apply(bool restore = false)
    {
        int set = 0;
        try
        {
            var self = (uint)Process.GetCurrentProcess().Id;
            var parents = ParentMap();
            var en = (IMMDeviceEnumerator)new MMDeviceEnumerator();
            en.EnumAudioEndpoints(0, 1, out var devices);
            devices.GetCount(out int nd);
            GameLevel anyGame = null;
            for (int d = 0; d < nd && anyGame == null; d++)
            {
                devices.Item(d, out var device);
                var managerId = typeof(IAudioSessionManager2).GUID;
                if (device.Activate(ref managerId, 1, IntPtr.Zero, out var manager) == 0)
                {
                    ((IAudioSessionManager2)manager).GetSessionEnumerator(out var gameSessions);
                    anyGame = FindGame(gameSessions);
                    Marshal.ReleaseComObject(gameSessions); Marshal.ReleaseComObject(manager);
                }
                Marshal.ReleaseComObject(device);
            }
            for (int d = 0; d < nd; d++)
            {
                devices.Item(d, out var dev);
                var iid = typeof(IAudioSessionManager2).GUID;
                if (dev.Activate(ref iid, 1, IntPtr.Zero, out var mgr) != 0) { Marshal.ReleaseComObject(dev); continue; }
                ((IAudioSessionManager2)mgr).GetSessionEnumerator(out var sessions);
                sessions.GetCount(out int n);
                var game = FindGame(sessions);        // grouping only joins sessions of the same device
                var level = game ?? anyGame;          // no game session anywhere: stay silent
                for (int i = 0; i < n; i++)
                {
                    sessions.GetSession(i, out var s);
                    var control = (IAudioSessionControl2)s;
                    control.GetProcessId(out uint pid);
                    if (IsOurs(pid, parents, self))
                    {
                        var audio = (ISimpleAudioVolume)s;
                        audio.GetMasterVolume(out float volume);
                        audio.GetMute(out bool muted);
                        control.GetGroupingParam(out Guid group);
                        control.GetSessionInstanceIdentifier(out IntPtr id);
                        string key = Marshal.PtrToStringUni(id);
                        Marshal.FreeCoTaskMem(id);
                        if (!States.TryGetValue(key, out var state))
                        {
                            if (restore) { Marshal.ReleaseComObject(s); continue; }
                            States[key] = state = new SessionState { Volume = volume, Muted = muted, Group = group };
                            Describe(control);
                        }
                        float wantVolume = restore ? state.Volume : level?.Volume ?? 0f;
                        bool wantMuted = restore ? state.Muted : level?.Muted ?? true;
                        Guid wantGroup = restore ? state.Group : game?.Group ?? group;
                        if (group != wantGroup) control.SetGroupingParam(ref wantGroup, ref _context);
                        if (Math.Abs(volume - wantVolume) > 0.0001f) audio.SetMasterVolume(wantVolume, ref _context);
                        if (muted != wantMuted) audio.SetMute(wantMuted, ref _context);
                        if (restore) { control.SetDisplayName("", ref _context); control.SetIconPath("", ref _context); }
                        set++;
                    }
                    Marshal.ReleaseComObject(s);
                }
                Marshal.ReleaseComObject(sessions);
                Marshal.ReleaseComObject(mgr);
                Marshal.ReleaseComObject(dev);
            }
            Marshal.ReleaseComObject(devices);
            Marshal.ReleaseComObject(en);
            if (restore) States.Clear();
        }
        catch (Exception ex) { Program.Log("session volume failed: " + ex.Message); }
        return set;
    }
}
