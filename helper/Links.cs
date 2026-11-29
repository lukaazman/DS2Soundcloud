using System;
using System.Net.Http;
using System.Threading.Tasks;

// SoundCloud link clean-up: share links carry tracking params, mobile links use m.soundcloud.com,
// and the app's share button gives on.soundcloud.com short links.
static class Links
{
    static readonly HttpClient Http = new HttpClient(new HttpClientHandler { AllowAutoRedirect = true }) { Timeout = TimeSpan.FromSeconds(10) };

    // Canonical https://soundcloud.com/... (or the on.soundcloud.com short link as is), null if not SoundCloud.
    public static string Normalize(string raw)
    {
        if (string.IsNullOrWhiteSpace(raw)) return null;
        raw = raw.Trim();
        if (!raw.StartsWith("http://", StringComparison.OrdinalIgnoreCase) && !raw.StartsWith("https://", StringComparison.OrdinalIgnoreCase))
            raw = "https://" + raw;
        if (!Uri.TryCreate(raw, UriKind.Absolute, out var u)) return null;
        string host = u.Host.ToLowerInvariant();
        string path = u.AbsolutePath.TrimEnd('/');
        if (path.Length == 0) return null;
        if (host == "on.soundcloud.com") return "https://on.soundcloud.com" + path;
        if (host != "soundcloud.com" && host != "www.soundcloud.com" && host != "m.soundcloud.com") return null;
        return "https://soundcloud.com" + path; // query (?si=, utm_*) and fragment dropped; secret /s-XXXX is in the path
    }

    // Normalize, following on.soundcloud.com redirects to the full link. Null if invalid or unreachable.
    public static async Task<string> ResolveAsync(string raw)
    {
        var n = Normalize(raw);
        if (n == null || !n.StartsWith("https://on.soundcloud.com", StringComparison.Ordinal)) return n;
        try
        {
            using (var resp = await Http.GetAsync(n, HttpCompletionOption.ResponseHeadersRead))
            {
                var final = Normalize(resp.RequestMessage.RequestUri.ToString());
                return final != null && !final.StartsWith("https://on.soundcloud.com", StringComparison.Ordinal) ? final : null;
            }
        }
        catch { return null; }
    }
}
