using System;
using System.Collections.Generic;

// DS2SoundCloud.exe --selfcheck : offline assertions for link handling and config. Exit 0 = pass.
static class SelfCheck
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

        foreach (var f in Failures) Console.WriteLine("FAIL: " + f);
        Console.WriteLine(Failures.Count == 0 ? "SELFCHECK OK" : "SELFCHECK FAILED (" + Failures.Count + ")");
        return Failures.Count == 0 ? 0 : 1;
    }
}
