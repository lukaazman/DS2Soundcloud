using System;
using System.Collections.Generic;
using System.Collections.Concurrent;
using System.IO;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;

static class Artwork
{
    static readonly HttpClient Http = new HttpClient(new HttpClientHandler { AllowAutoRedirect = false })
        { Timeout = TimeSpan.FromSeconds(15), MaxResponseContentBufferSize = 8 * 1024 * 1024 };
    static readonly SemaphoreSlim Slots = new SemaphoreSlim(4);
    static readonly ConcurrentDictionary<string, byte> Pending = new ConcurrentDictionary<string, byte>();

    public static bool ValidUrl(string value) => value != null && value.Length <= 2048 && Uri.TryCreate(value, UriKind.Absolute, out var u) &&
        u.Scheme == Uri.UriSchemeHttps && u.IsDefaultPort && string.IsNullOrEmpty(u.UserInfo) &&
        (u.Host.Equals("sndcdn.com", StringComparison.OrdinalIgnoreCase) || u.Host.EndsWith(".sndcdn.com", StringComparison.OrdinalIgnoreCase));

    public static string Key(string value)
    {
        ulong hash = 14695981039346656037UL;
        foreach (byte b in Encoding.UTF8.GetBytes(value)) { hash ^= b; hash = unchecked(hash * 1099511628211UL); }
        return hash.ToString("x16");
    }

    public static string LargeUrl(string url) => url.EndsWith("-large.jpg", StringComparison.OrdinalIgnoreCase)
        ? url.Substring(0, url.Length - "-large.jpg".Length) + "-t500x500.jpg" : url;

    public static IEnumerable<string> Urls(string json)
    {
        var root = new JavaScriptSerializer { MaxJsonLength = 8 * 1024 * 1024 }.DeserializeObject(json) as Dictionary<string, object>;
        if (root == null || !root.TryGetValue("tracks", out var value) || !(value is object[] tracks)) yield break;
        foreach (var item in tracks)
            if (item is Dictionary<string, object> track && track.TryGetValue("artwork", out var art) && art is string url && ValidUrl(url))
                yield return url;
    }

    public static void Queue(string json)
    {
        try { foreach (string url in Urls(json)) if (Pending.TryAdd(url, 0)) _ = SaveAsync(url); }
        catch (Exception ex) { Program.Log("artwork list failed: " + ex.Message); }
    }

    static async Task SaveAsync(string url)
    {
        await Slots.WaitAsync().ConfigureAwait(false);
        try
        {
            string dir = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "..", "sd_music", ".cache", "scart");
            Directory.CreateDirectory(dir);
            string path = Path.Combine(dir, Key(url) + ".img");
            if (File.Exists(path)) return;
            string large = LargeUrl(url);
            using (var response = await Http.GetAsync(large).ConfigureAwait(false))
            {
                byte[] bytes;
                if (response.IsSuccessStatusCode) bytes = await response.Content.ReadAsByteArrayAsync().ConfigureAwait(false);
                else if (large != url) bytes = await Http.GetByteArrayAsync(url).ConfigureAwait(false);
                else return;
                if (bytes.Length == 0 || bytes.Length > 8 * 1024 * 1024) return;
                string tmp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try { File.WriteAllBytes(tmp, bytes); if (!File.Exists(path)) File.Move(tmp, path); }
                finally { if (File.Exists(tmp)) File.Delete(tmp); }
            }
        }
        catch (Exception ex) { Program.Log("artwork download failed: " + ex.Message); }
        finally { Slots.Release(); Pending.TryRemove(url, out _); }
    }
}
