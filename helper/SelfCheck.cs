using System;
using System.Collections.Generic;
using System.Linq;

// Offline assertions for link handling and config; [SelfCheck]::Run() returns 0 on pass (tests\verify_helper.ps1, CI).
public static class SelfCheck
{
    static readonly List<string> Failures = new List<string>();

    static void Check(bool ok, string what) { if (!ok) Failures.Add(what); }

    public static int Run()
    {
        Check(Links.Normalize("https://soundcloud.com/a/sets/b?si=x&utm_source=y") == "https://soundcloud.com/a/sets/b", "strip query");
        Check(Links.Normalize("https://soundcloud.com/a/sets/b/s-AbC12?si=1") == "https://soundcloud.com/a/sets/b/s-AbC12", "keep secret token");
        Check(Links.Normalize("https://m.soundcloud.com/a/sets/b") == "https://soundcloud.com/a/sets/b", "mobile host");
        Check(Links.Normalize("  soundcloud.com/a/b/  ") == "https://soundcloud.com/a/b", "no scheme, spaces, trailing slash");
        Check(Links.Normalize("https://soundcloud.com/a#t=1:00") == "https://soundcloud.com/a", "strip fragment");
        Check(Links.Normalize("https://on.soundcloud.com/AbCd") == "https://on.soundcloud.com/AbCd", "short link kept for ResolveAsync");
        Check(Links.Normalize("https://example.com/x") == null, "reject other host");
        Check(Links.Normalize("https://soundcloud.com/") == null, "reject bare host");
        Check(Links.Normalize("") == null && Links.Normalize(null) == null, "reject empty");
        Check(Links.Normalize("https://evilsoundcloud.com/a") == null, "reject lookalike host");
        Check(Math.Abs(SessionVolume.WidgetVolume(0.0165f) - 1.65f) < 0.00001f, "fractional widget volume");
        Check(SessionVolume.WidgetVolume(2f) == 100f && SessionVolume.WidgetVolume(-1f) == 0f, "widget volume range");
        Check(Artwork.ValidUrl("https://i1.sndcdn.com/art.jpg") && !Artwork.ValidUrl("https://sndcdn.com.evil.example/a") && !Artwork.ValidUrl("http://sndcdn.com/a"), "artwork hosts");
        Check(Artwork.Key("hello") == "a430d84680aabd0b", "artwork cache key");
        Check(Artwork.LargeUrl("https://i1.sndcdn.com/x-large.jpg") == "https://i1.sndcdn.com/x-t500x500.jpg", "artwork size");
        Check(Artwork.Urls("{\"tracks\":[{\"artwork\":\"https://i1.sndcdn.com/a\"},{\"artwork\":\"https://example.com/a\"},{}]}").Count() == 1, "artwork metadata filtering");

        foreach (var f in Failures) Console.WriteLine("FAIL: " + f);
        Console.WriteLine(Failures.Count == 0 ? "SELFCHECK OK" : "SELFCHECK FAILED (" + Failures.Count + ")");
        return Failures.Count == 0 ? 0 : 1;
    }
}
