using System;
using System.IO;
using System.Reflection;
using System.Text;
using System.Threading.Tasks;
using Microsoft.Web.WebView2.Core;

// WebView2 environment shared by the player and the sign-in window (same folder and options, so they share cookies).
static class Web
{
    public static readonly string UserData = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DS2SoundCloudWalkman", "webview2");

    public static Task<CoreWebView2Environment> CreateEnvAsync() =>
        CoreWebView2Environment.CreateAsync(null, UserData,
            new CoreWebView2EnvironmentOptions("--autoplay-policy=no-user-gesture-required"));

    // WebView2 looks for WebView2Loader.dll next to the game's exe unless told where it is
    public static void UseLoaderFrom(string dir) => CoreWebView2Environment.SetLoaderDllFolderPath(dir);

    public static bool RuntimeInstalled()
    {
        try { return !string.IsNullOrEmpty(CoreWebView2Environment.GetAvailableBrowserVersionString()); }
        catch { return false; }
    }

    public static string Resource(string name)
    {
        using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
        using (var r = new StreamReader(s, Encoding.UTF8))
            return r.ReadToEnd();
    }

    // page with sc.js inlined (NavigateToString pages cannot load local files)
    public static string Page(string name) => Resource(name).Replace("/*SCJS*/", Resource("sc.js"));
}
