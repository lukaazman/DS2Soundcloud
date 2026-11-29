using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;

// Small helpers for the pipe protocol and SoundCloud's public oEmbed endpoint.
static class Sc
{
    static readonly HttpClient Http = new HttpClient { Timeout = TimeSpan.FromSeconds(10) };

    public static string Quote(string s)
    {
        var b = new StringBuilder("\"");
        foreach (var c in s)
        {
            if (c == '"' || c == '\\') b.Append('\\').Append(c);
            else if (c < 0x20) b.Append("\\u").Append(((int)c).ToString("x4"));
            else b.Append(c);
        }
        return b.Append('"').ToString();
    }

    // string values of a JSON array field, e.g. "urls":["a","b"]
    public static List<string> StringArray(string json, string key)
    {
        var list = new List<string>();
        var m = Regex.Match(json, "\"" + key + "\"\\s*:\\s*\\[(.*?)\\]", RegexOptions.Singleline);
        if (!m.Success) return list;
        foreach (Match s in Regex.Matches(m.Groups[1].Value, "\"((?:[^\"\\\\]|\\\\.)*)\""))
            list.Add(Regex.Unescape(s.Groups[1].Value));
        return list;
    }

    public static string StringField(string json, string key)
    {
        var m = Regex.Match(json, "\"" + key + "\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"");
        return m.Success ? Regex.Unescape(m.Groups[1].Value) : null;
    }

    // Playlist title from oEmbed ("Name by User" -> "Name"); null when the link does not resolve.
    public static async Task<string> TitleAsync(string url)
    {
        try
        {
            var json = await Http.GetStringAsync("https://soundcloud.com/oembed?format=json&url=" + Uri.EscapeDataString(url));
            var title = StringField(json, "title");
            var author = StringField(json, "author_name");
            if (title != null && author != null && title.EndsWith(" by " + author))
                title = title.Substring(0, title.Length - author.Length - 4);
            return title;
        }
        catch { return null; }
    }

    public static async Task<string[]> TitlesAsync(IList<string> urls)
    {
        var tasks = new Task<string>[urls.Count];
        for (int i = 0; i < urls.Count; i++) tasks[i] = TitleAsync(urls[i]);
        return await Task.WhenAll(tasks);
    }

    // insert "playlists":[{"title":..}] in front of "tracks" in the page's tracks event
    public static string WithPlaylists(string tracksEvent, string[] titles)
    {
        var b = new StringBuilder("\"playlists\":[");
        for (int i = 0; i < titles.Length; i++)
        {
            if (i > 0) b.Append(',');
            b.Append("{\"title\":").Append(Quote(titles[i] ?? "")).Append('}');
        }
        b.Append("],");
        int at = tracksEvent.IndexOf("\"tracks\":[", StringComparison.Ordinal);
        return at < 0 ? tracksEvent : tracksEvent.Insert(at, b.ToString());
    }
}
