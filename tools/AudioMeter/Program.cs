using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;

// Dev tool: per-process audio level from Windows audio-session peak meters.
// AudioMeter.exe <seconds>  -> prints mean and p90 peak (dBFS) per process with audio.
static class Program
{
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator { }
    [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMMDeviceEnumerator { int EnumAudioEndpoints(int flow, int state, out IMMDeviceCollection c); int GetDefaultAudioEndpoint(int flow, int role, out IMMDevice dev); }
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
    [ComImport, Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IAudioMeterInformation { int GetPeakValue(out float v); }
    [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ISimpleAudioVolume { int SetMasterVolume(float v, ref Guid g); int GetMasterVolume(out float v); int SetMute(bool m, ref Guid g); int GetMute(out bool m); }

    static int Main(string[] args)
    {
        double seconds = args.Length > 0 ? double.Parse(args[0], System.Globalization.CultureInfo.InvariantCulture) : 5;
        var en = (IMMDeviceEnumerator)new MMDeviceEnumerator();
        var meters = new List<(string name, IAudioMeterInformation m)>();
        en.EnumAudioEndpoints(0, 1, out var col); // all active render devices
        col.GetCount(out int nd);
        for (int d = 0; d < nd; d++)
        {
        col.Item(d, out var dev);
        var iid = typeof(IAudioSessionManager2).GUID;
        dev.Activate(ref iid, 1, IntPtr.Zero, out var o);
        ((IAudioSessionManager2)o).GetSessionEnumerator(out var se);
        se.GetCount(out int n);
        for (int i = 0; i < n; i++)
        {
            se.GetSession(i, out var s);
            ((IAudioSessionControl2)s).GetProcessId(out uint pid);
            string name; try { name = Process.GetProcessById((int)pid).ProcessName + ":" + pid; } catch { name = "pid" + pid; }
            ((ISimpleAudioVolume)s).GetMasterVolume(out float sv); ((ISimpleAudioVolume)s).GetMute(out bool mute);
            name += $" dev{d} (mixer {sv * 100:F0}%{(mute ? " muted" : "")})";
            meters.Add((name, (IAudioMeterInformation)s));
        }
        }
        var samples = meters.ToDictionary(m => m.name, m => new List<float>());
        var end = DateTime.Now.AddSeconds(seconds);
        while (DateTime.Now < end)
        {
            foreach (var m in meters) { m.m.GetPeakValue(out float v); samples[m.name].Add(v); }
            Thread.Sleep(20);
        }
        Func<double, double> db = x => x <= 1e-6 ? -120 : 20 * Math.Log10(x);
        foreach (var kv in samples)
        {
            var live = kv.Value.Where(v => v > 1e-4f).OrderBy(v => v).ToList();
            if (live.Count < 5) continue;
            Console.WriteLine($"{kv.Key,-44} mean {db(live.Average()):F1} dBFS  p90 {db(live[(int)(live.Count * 0.9)]):F1} dBFS  active {100.0 * live.Count / kv.Value.Count:F0}%");
        }
        return 0;
    }
}
