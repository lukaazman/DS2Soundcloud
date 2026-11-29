using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Web.WebView2.WinForms;

// Hidden window hosting player.html (official SoundCloud widget). WebView2 needs a real HWND,
// so the window exists off-screen and never shows in the taskbar.
class PlayerForm : Form
{
    readonly WebView2 _wv = new WebView2 { Dock = DockStyle.Fill };
    readonly string _selftest;
    Task<string[]> _titles;
    bool _pageReady;
    readonly Queue<string> _queue = new Queue<string>();

    public PlayerForm(string selftest)
    {
        _selftest = selftest;
        Text = "DS2 SoundCloud Walkman";
        Controls.Add(_wv);
        FormBorderStyle = FormBorderStyle.None;
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        Location = new Point(-32000, -32000);
        Size = new Size(320, 200);
        Load += async (s, e) => await InitAsync();
        // WebView2 creates its audio session only when sound starts: re-apply the gain every 2 s
        var t = new Timer { Interval = 2000 };
        t.Tick += (s, e) =>
        {
            if (_gain < 0) return;
            SessionVolume.Debug = _sessions <= 0 && _debugTicks++ < 6;
            int n = SessionVolume.Apply(_gain);
            if (n != _sessions) { _sessions = n; Program.Log("gain " + _gain + " -> " + n + " session(s)"); }
        };
        t.Start();
    }

    float _gain = -1; // -1 = no gain from the mod yet (selftest), leave the mixer alone
    int _sessions = -1, _debugTicks;

    protected override bool ShowWithoutActivation => true;

    // Windows remembers per-app mixer levels: give the shared WebView2 audio its full level back on exit.
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (_gain >= 0) SessionVolume.Apply(1f);
        base.OnFormClosing(e);
    }

    async Task InitAsync()
    {
        try
        {
            await _wv.EnsureCoreWebView2Async(await Web.CreateEnvAsync());
            SessionVolume.BrowserPid = _wv.CoreWebView2.BrowserProcessId;
            _wv.CoreWebView2.WebMessageReceived += (s, e) => OnPage(e.TryGetWebMessageAsString());
            _wv.CoreWebView2.NavigateToString(Web.Page("player.html"));
        }
        catch (Exception ex)
        {
            Program.Log("init failed: " + ex);
            Program.InitError = "{\"ev\":\"error\",\"msg\":\"webview2 init failed\"}"; // sent once the mod connects
            Program.ToMod(Program.InitError);
        }
    }

    // mod -> page; a load also starts the playlist-title lookup
    public async void FromMod(string line)
    {
        Program.Log("mod> " + line);
        if (line.Contains("\"cmd\":\"load\""))
        {
            // hand-edited soundcloud.txt may hold share links: clean them and expand on.soundcloud.com links
            _pageHold = true;
            var raw = Sc.StringArray(line, "urls");
            var urls = await Task.WhenAll(raw.Select(Links.ResolveAsync));
            for (int i = 0; i < urls.Length; i++)
                if (urls[i] == null) { Program.Log("bad link: " + raw[i]); urls[i] = raw[i]; } // keep index; the page reports it as failed
            _titles = Sc.TitlesAsync(urls);
            line = "{\"cmd\":\"load\",\"urls\":[" + string.Join(",", urls.Select(Sc.Quote)) + "]}";
            _pageHold = false;
            SendToPage(line);
            while (_held.Count > 0) SendToPage(_held.Dequeue());
            return;
        }
        if (line.Contains("\"cmd\":\"gain\""))
        {
            var m = System.Text.RegularExpressions.Regex.Match(line, "\"value\":([0-9.eE+-]+)");
            if (m.Success && float.TryParse(m.Groups[1].Value, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var g))
            {
                _gain = g;
                Program.Log("gain " + g + " -> " + SessionVolume.Apply(_gain) + " session(s)");
            }
            return;
        }
        if (_pageHold) { _held.Enqueue(line); return; } // keep command order while the load is resolving
        SendToPage(line);
    }

    bool _pageHold;
    readonly Queue<string> _held = new Queue<string>();

    async void OnPage(string json)
    {
        if (json == null) return;
        bool progress = json.Contains("\"ev\":\"progress\"");
        if (!progress) Program.Log("page> " + (json.Length > 150 ? json.Substring(0, 150) : json));
        if (json.Contains("\"ev\":\"hello\""))
        {
            FlushQueue();
            if (_selftest != null)
                FromMod("{\"cmd\":\"load\",\"urls\":[" + string.Join(",", _selftest.Split('|').Select(Sc.Quote)) + "]}");
        }
        if (json.Contains("\"ev\":\"tracks\""))
        {
            json = Sc.WithPlaylists(json, _titles != null ? await _titles : new string[0]);
            if (_selftest != null)
            {
                Program.Log("tracks> " + json);
                SendToPage("{\"cmd\":\"play\",\"p\":0,\"index\":0}");
                var t = new Timer { Interval = 30000 };
                t.Tick += (s, e) => Application.Exit();
                t.Start();
            }
        }
        if (_selftest == null) Program.ToMod(json);
    }

    // commands that arrive before the page has said hello are queued, not dropped
    public void SendToPage(string json)
    {
        if (!_pageReady) { _queue.Enqueue(json); return; }
        _wv.CoreWebView2.PostWebMessageAsString(json);
    }

    void FlushQueue()
    {
        _pageReady = true;
        while (_queue.Count > 0) _wv.CoreWebView2.PostWebMessageAsString(_queue.Dequeue());
    }
}
