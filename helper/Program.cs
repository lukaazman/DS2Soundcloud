using System;
using System.IO;
using System.IO.Pipes;
using System.Text;
using System.Threading;
using System.Windows.Forms;

// DS2SoundCloud.exe
//   (no args)         SoundCloud sign-in window (only needed for Go+ tracks)
//   --pipe <name>     game mode: hidden player driven by the mod over a named pipe
//   --selfcheck       offline assertions, prints SELFCHECK OK
// Pipe protocol: one JSON object per line, UTF-8.
//   mod -> helper: load {urls}, play {p,index}, resume, pause, gain {value 0-1}, sync {pos}
//   helper -> mod: tracks {playlists,tracks}, play, pause, finish, progress {pos}, error {msg}
static class Program
{
    public static string InitError; // WebView2 failure, reported when the mod connects
    static StreamWriter _pipeOut;
    static readonly object PipeLock = new object();
    static PlayerForm _player;
    static readonly string LogPath = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "helper.log");

    public static void Log(string s)
    {
        try { File.AppendAllText(LogPath, DateTime.Now.ToString("HH:mm:ss.fff") + " " + s + "\n"); } catch { }
    }

    [STAThread]
    static int Main(string[] args)
    {
        string pipe = null;
        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "--selfcheck") return SelfCheck.Run();
            if (args[i] == "--pipe" && i + 1 < args.Length) pipe = args[++i];
        }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        if (pipe == null)
        {
            Application.Run(new SignInForm());
            return 0;
        }
        uint.TryParse(pipe.Substring(pipe.LastIndexOf('_') + 1), out uint gamePid);
        _player = new PlayerForm(gamePid);
        new Thread(() => PipeServer(pipe)) { IsBackground = true }.Start();
        Application.Run(_player);
        return 0;
    }

    // player page -> mod
    public static void ToMod(string json)
    {
        lock (PipeLock)
        {
            try { _pipeOut?.WriteLine(json); } catch { _pipeOut = null; }
        }
    }

    // pipe name is ds2sc_<game pid>: quit if the game is gone (it may die before it connects)
    static void WatchGame(string name)
    {
        if (!int.TryParse(name.Substring(name.LastIndexOf('_') + 1), out int pid)) return;
        new Thread(() =>
        {
            while (true)
            {
                Thread.Sleep(5000);
                try { if (System.Diagnostics.Process.GetProcessById(pid).HasExited) break; } catch (ArgumentException) { break; }
            }
            Log("game process gone, exiting");
            _player.BeginInvoke(new Action(Application.Exit));
        }) { IsBackground = true }.Start();
    }

    static void PipeServer(string name)
    {
        // only this Windows user (the game) may connect
        var security = new PipeSecurity();
        security.AddAccessRule(new PipeAccessRule(System.Security.Principal.WindowsIdentity.GetCurrent().User, PipeAccessRights.FullControl, System.Security.AccessControl.AccessControlType.Allow));
        using (var server = new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 0, 0, security))
        {
            WatchGame(name);
            server.WaitForConnection();
            Log("mod connected");
            var enc = new UTF8Encoding(false);
            var reader = new StreamReader(server, enc);
            lock (PipeLock) _pipeOut = new StreamWriter(server, enc) { AutoFlush = true };
            if (InitError != null) ToMod(InitError);
            string read;
            while ((read = reader.ReadLine()) != null)
            {
                var line = read; // own copy per message: the lambda runs later on the UI thread
                _player.BeginInvoke(new Action(() => _player.FromMod(line)));
            }
            Log("mod disconnected");
            lock (PipeLock) _pipeOut = null;
        }
        // game closed or crashed: quit so the helper never lingers
        _player.BeginInvoke(new Action(Application.Exit));
    }
}
