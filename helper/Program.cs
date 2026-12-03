using System;
using System.IO;
using System.IO.Pipes;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

// DS2SoundCloud.dll, loaded into the game by ds2_musicplayer.asi through the .NET Framework 4.8 CLR.
// Program.Start("ds2sc_<pid>[ signin]") runs a hidden player (official SoundCloud widget in WebView2) on its own
// UI thread and serves the mod over a named pipe; "signin" also opens the SoundCloud sign-in window (Go+ tracks).
// Pipe protocol: one JSON object per line, UTF-8.
//   mod -> helper: load {urls}, play {p,index}, resume, pause, gain {value 0-1}, sync {pos}
//   helper -> mod: tracks {playlists,tracks}, play, pause, finish, progress {pos}, error {msg}
public static class Program
{
    public static string InitError; // WebView2 failure, reported when the mod connects
    public static bool SignIn;      // open the sign-in window if not signed in yet
    public static readonly string Dir = Path.GetDirectoryName(typeof(Program).Assembly.Location);
    static StreamWriter _pipeOut;
    static readonly object PipeLock = new object();
    static PlayerForm _player;
    static readonly string LogPath = Path.Combine(Dir, "helper.log");

    public static void Log(string s)
    {
        try { File.AppendAllText(LogPath, DateTime.Now.ToString("HH:mm:ss.fff") + " " + s + "\n"); } catch { }
    }

    // CLR host entry point (ICLRRuntimeHost::ExecuteInDefaultAppDomain): returns at once, the player runs on its own thread.
    public static int Start(string arg)
    {
        // the default AppDomain probes the game folder: resolve WebView2 assemblies from this folder
        AppDomain.CurrentDomain.AssemblyResolve += (s, e) =>
        {
            string path = Path.Combine(Dir, new AssemblyName(e.Name).Name + ".dll");
            return File.Exists(path) ? Assembly.LoadFrom(path) : null;
        };
        // a native host has no 4.8 target framework, so HttpClient would default to TLS 1.0 and fail on SoundCloud
        System.Net.ServicePointManager.SecurityProtocol |= System.Net.SecurityProtocolType.Tls12;
        var parts = (arg ?? "").Split(' ');
        SignIn = Array.IndexOf(parts, "signin") > 0;
        var ui = new Thread(() => Run(parts[0])) { IsBackground = true, Name = "DS2SoundCloud UI" };
        ui.SetApartmentState(ApartmentState.STA);
        ui.Start();
        return 0;
    }

    static void Run(string pipe)
    {
        try
        {
            // an exception here runs inside the game: log it instead of taking the game down
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
            Application.ThreadException += (s, e) => Log("error: " + e.Exception);
            Web.UseLoaderFrom(Dir);
            Application.EnableVisualStyles();
            uint.TryParse(pipe.Substring(pipe.LastIndexOf('_') + 1), out uint gamePid);
            _player = new PlayerForm(gamePid);
            new Thread(() => PipeServer(pipe)) { IsBackground = true }.Start();
            Application.Run(_player);
        }
        catch (Exception ex) { Log("helper stopped: " + ex); }
    }

    // player page -> mod
    public static void ToMod(string json)
    {
        lock (PipeLock)
        {
            try { _pipeOut?.WriteLine(json); } catch { _pipeOut = null; }
        }
    }

    static void PipeServer(string name)
    {
        try
        {
            // only this Windows user (the game) may connect
            var security = new PipeSecurity();
            security.AddAccessRule(new PipeAccessRule(System.Security.Principal.WindowsIdentity.GetCurrent().User, PipeAccessRights.FullControl, System.Security.AccessControl.AccessControlType.Allow));
            using (var server = new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous, 0, 0, security))
            {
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
            // the mod closed the pipe: stop the player
            _player.BeginInvoke(new Action(Application.Exit));
        }
        catch (Exception ex) { Log("pipe stopped: " + ex.Message); }
    }
}
