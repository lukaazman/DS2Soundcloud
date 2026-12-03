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
    Task<string[]> _titles;
    bool _pageReady;
    readonly Queue<string> _queue = new Queue<string>();

    public PlayerForm(uint gamePid)
    {
        SessionVolume.GamePid = gamePid;
        Text = "DS2 SoundCloud Walkman";
        Controls.Add(_wv);
        FormBorderStyle = FormBorderStyle.None;
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        Location = new Point(-32000, -32000);
        Size = new Size(320, 200);
        Load += async (s, e) => await InitAsync();
        // the helper lives in the game process: when the game quits, put the mixer back if the CLR gets the chance
        AppDomain.CurrentDomain.ProcessExit += (s, e) => { if (_gain >= 0) SessionVolume.Apply(true); };
        // Sessions appear asynchronously; the mixer moves both grouped sessions itself, this only catches up.
        var t = new Timer { Interval = 250 };
        t.Tick += (s, e) =>
        {
            if (_gain < 0) return;
            int n = SessionVolume.Apply();
            if (n != _sessions) { _sessions = n; Program.Log("gain " + _gain + " -> " + n + " session(s)"); }
        };
        t.Start();
    }

    float _gain = -1; // -1 = no gain from the mod yet: leave the mixer alone
    int _sessions = -1;

    protected override bool ShowWithoutActivation => true;

    // Restore the WebView2 session level that was present before the helper changed it.
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (_gain >= 0) SessionVolume.Apply(true);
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
            if (Program.SignIn)
            {
                var cookies = await _wv.CoreWebView2.CookieManager.GetCookiesAsync("https://soundcloud.com");
                if (!cookies.Any(c => c.Name == "oauth_token" && c.Value.Length > 0)) new SignInForm().Show();
                else Program.Log("signin: already signed in");
            }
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
        Program.Log("mod> " + (line.Contains("\"cmd\":\"load\"") ? "load (" + Sc.StringArray(line, "urls").Count + " links)" : line));
        if (line.Contains("\"cmd\":\"load\""))
        {
            // hand-edited soundcloud.txt may hold share links: clean them and expand on.soundcloud.com links
            _pageHold = true;
            var raw = Sc.StringArray(line, "urls");
            var urls = await Task.WhenAll(raw.Select(Links.ResolveAsync));
            for (int i = 0; i < urls.Length; i++)
                if (urls[i] == null) { Program.Log("bad link #" + (i + 1)); urls[i] = raw[i]; } // keep index; the page reports it as failed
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
                SendToPage("{\"cmd\":\"volume\",\"value\":" + SessionVolume.WidgetVolume(g).ToString("0.######", System.Globalization.CultureInfo.InvariantCulture) + "}");
                Program.Log("gain " + g + " -> " + SessionVolume.Apply() + " session(s)");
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
        if (json.Contains("\"ev\":\"hello\"")) FlushQueue();
        if (json.Contains("\"ev\":\"tracks\""))
        {
            Artwork.Queue(json);
            json = Sc.WithPlaylists(json, _titles != null ? await _titles : new string[0]);
        }
        Program.ToMod(json);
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
