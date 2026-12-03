// SoundCloud bridge for the DS2 Walkman (included from ds2_musicplayer.cpp, after CustomTrack).
//
// <gameDir>\sd_music\soundcloud.txt : one SoundCloud URL per line (playlist, profile or track),
//                                      optional "volume=NN" (percent of the matched level, default 100), # comments.
// A helper (<gameDir>\Ds2ScHelper\DS2SoundCloud.dll, WebView2 + official SoundCloud widget), loaded into
// the game through the .NET Framework 4.8 CLR, does the streaming. Each SoundCloud track becomes a normal custom Walkman entry whose Wwise media is a
// tiny silent PCM WEM of the exact length. When the game starts that entry we tell the helper to play
// the real track; when the Wwise voice stops or stalls we pause the helper.
//
// Track metadata (title/artist/duration, NOT audio) is cached in sd_music\.cache\soundcloud.tsv so the
// track list exists instantly at launch; the helper refreshes it in the background.

#include <atomic>
#include <mutex>
#include <metahost.h>
#pragma comment(lib, "mscoree.lib")

static wchar_t SC_PIPE[64] = L"\\\\.\\pipe\\ds2sc"; // becomes \\.\pipe\ds2sc_<pid> in ScAddTracks
static const uint32_t SC_SILENT_RATE = 8000; // silent WEM sample rate, stereo 16-bit = 32 KB/s

static HANDLE g_scPipe = INVALID_HANDLE_VALUE;
static std::mutex g_scWriteMx;
static std::atomic<bool> g_scConnected{false};
static std::atomic<bool> g_scPlaying{false};     // helper told to play and not yet paused
static std::atomic<int>  g_scCurrentIndex{-1};
static std::atomic<int>  g_scCurrentPlaylist{-1};
static std::atomic<int>  g_scHelperPos{-1};      // last widget position reported by the helper (ms)
static std::atomic<bool> g_scFetchDone{false};
static std::vector<std::string> g_scUrls;
static std::vector<std::string> g_scPlaylistTitles; // index = playlist p
static bool g_scSignIn = false;                  // "signin" line: open the SoundCloud sign-in window (Go+)
static int g_scVolume = 100;                    // volume= trim, applied on top of the Walkman slider
static std::atomic<float> g_scGameVolume{100.f}; // Walkman volume slider (RTPC, 0-100)
static std::atomic<float> g_scMasterVolume{100.f}; // Options > Audio > Master Volume (RTPC, 0-100)
static const uint32_t SC_MASTER_VOLUME_RTPC = 3284068560u;  // set at load with the menu value (17 seen for 17)
// SoundCloud level at Master 100 / Walkman 75 (both curves at 0 dB). Set from an in-game loopback
// measurement (2026-12-02): original tracks were 2.2 dB louder than SoundCloud at 0.0484, at two slider positions.
static const double SC_BASE_GAIN = 0.0623;
static const uint32_t SC_WALKMAN_VOLUME_RTPC = 4110171568u; // Walkman volume slider, 0-100

// p = playlist index, index = position inside that playlist (widget skip() index)
struct ScMeta { int p = 0; int index = 0; std::string title, user, artwork; double durationMs = 0; };
static std::string ScArtworkKey(const std::string& url) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : url) { hash ^= c; hash *= 1099511628211ull; }
    char key[17]; snprintf(key, sizeof(key), "%016llx", (unsigned long long)hash);
    return key;
}
static std::vector<ScMeta> g_scMeta;
static std::mutex g_scMetaMx;
static void ScWriteStatus(const std::string& text);
static std::string ScStatusText(const std::vector<std::string>& titles, const std::vector<ScMeta>& meta);
static std::vector<ScMeta> g_scFresh; // list reported after injection (playlist changed since the cache)

static std::string ScCurrentArtwork(int playlist, int index, const std::string& cached) {
    std::lock_guard<std::mutex> lk(g_scMetaMx);
    for (const auto& old : g_scMeta) {
        if (old.p != playlist || old.index != index) continue;
        for (const auto& fresh : g_scFresh)
            if (fresh.p == playlist && fresh.title == old.title && fresh.user == old.user)
                return fresh.artwork;
        break;
    }
    return cached;
}

// ---- tiny JSON string helpers (only what the helper protocol needs) ----
static void ScAppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
}

// parse a JSON string starting at s[pos]=='"'; returns pos after closing quote
static size_t ScParseString(const std::string& s, size_t pos, std::string& out) {
    out.clear();
    if (pos >= s.size() || s[pos] != '"') return pos;
    pos++;
    while (pos < s.size() && s[pos] != '"') {
        char c = s[pos++];
        if (c != '\\') { out += c; continue; }
        if (pos >= s.size()) break;
        char e = s[pos++];
        switch (e) {
            case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break;
            case 'b': out += '\b'; break; case 'f': out += '\f'; break;
            case 'u': {
                if (pos + 4 > s.size()) return s.size();
                uint32_t cp = (uint32_t)strtoul(s.substr(pos, 4).c_str(), nullptr, 16); pos += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && pos + 6 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                    uint32_t lo = (uint32_t)strtoul(s.substr(pos + 2, 4).c_str(), nullptr, 16);
                    if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); pos += 6; }
                }
                ScAppendUtf8(out, cp); break;
            }
            default: out += e; break;
        }
    }
    return pos < s.size() ? pos + 1 : pos;
}

// find "key": and return position of the value start, or npos
static size_t ScFindKey(const std::string& s, const char* key, size_t from) {
    std::string k = std::string("\"") + key + "\":";
    size_t p = s.find(k, from);
    return p == std::string::npos ? p : p + k.size();
}

static std::vector<ScMeta> ScParseTracksEvent(const std::string& line) {
    std::vector<ScMeta> v;
    size_t pos = ScFindKey(line, "tracks", 0);
    if (pos == std::string::npos) return v;
    std::vector<int> counts;
    while (true) {
        size_t pp = ScFindKey(line, "p", pos);
        if (pp == std::string::npos) break;
        ScMeta m;
        m.p = atoi(line.c_str() + pp);
        if (m.p < 0 || m.p >= 4096) break; // index into soundcloud.txt links; a bogus value must not size counts
        size_t t = ScFindKey(line, "title", pp);
        if (t == std::string::npos) break;
        size_t after = ScParseString(line, t, m.title);
        size_t u = ScFindKey(line, "user", after);
        if (u == std::string::npos) break;
        after = ScParseString(line, u, m.user);
        size_t d = ScFindKey(line, "duration", after);
        if (d == std::string::npos) break;
        m.durationMs = atof(line.c_str() + d);
        size_t end = line.find('}', d), a = ScFindKey(line, "artwork", d);
        if (a != std::string::npos && end != std::string::npos && a < end)
            ScParseString(line, a, m.artwork);
        if ((int)counts.size() <= m.p) counts.resize(m.p + 1, 0);
        m.index = counts[m.p]++;
        pos = d;
        v.push_back(std::move(m));
    }
    return v;
}

// titles from "playlists":[{"title":..},..], which comes before "tracks" in the event
static std::vector<std::string> ScParsePlaylistTitles(const std::string& line) {
    std::vector<std::string> v;
    size_t pos = ScFindKey(line, "playlists", 0);
    size_t stop = ScFindKey(line, "tracks", 0);
    if (pos == std::string::npos) return v;
    while (true) {
        size_t t = ScFindKey(line, "title", pos);
        if (t == std::string::npos || (stop != std::string::npos && t > stop)) break;
        std::string title;
        pos = ScParseString(line, t, title);
        v.push_back(title);
    }
    return v;
}

static std::string ScJsonEscape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((unsigned char)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += c;
    }
    return o;
}

// ---- config + metadata cache ----
// Same clean-up as the helper (helper/Links.cs): https, no www./m., no query, fragment, trailing slash or "# note".
// on.soundcloud.com short links are kept for the helper to expand. Empty = not a SoundCloud link.
static std::string ScNormalizeUrl(const char* raw) {
    std::string s = raw;
    size_t hash = s.find(" #"); if (hash != std::string::npos) s.resize(hash);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t scheme = s.find("://");
    std::string rest = scheme == std::string::npos ? s : s.substr(scheme + 3);
    size_t cut = rest.find_first_of("?#"); if (cut != std::string::npos) rest.resize(cut);
    while (!rest.empty() && rest.back() == '/') rest.pop_back();
    size_t slash = rest.find('/');
    if (slash == std::string::npos) return "";
    std::string host = rest.substr(0, slash), path = rest.substr(slash);
    for (auto& c : host) c = (char)tolower((unsigned char)c);
    if (host == "www.soundcloud.com" || host == "m.soundcloud.com") host = "soundcloud.com";
    if (host != "soundcloud.com" && host != "on.soundcloud.com") return "";
    return "https://" + host + path;
}

static void ScLoadConfig() {
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\sd_music\\soundcloud.txt", g_gameDir);
    FILE* f = fopen(path, "rb");
    if (!f) {
        // first launch: leave a short how-to for the user
        if ((f = fopen(path, "wb")) != nullptr) {
            fputs("# SoundCloud links for the DS2 Walkman. One link per line: playlist, profile or track.\r\n"
                  "# Restart the game after editing. Results are in soundcloud_status.txt.\r\n"
                  "# Master Volume and the Walkman volume slider control these tracks.\r\n"
                  "# Optional: volume=50 makes them quieter, volume=200 louder (default 100).\r\n"
                  "# Go+: add a line signin to open the SoundCloud sign-in window at game start.\r\n", f);
            fclose(f);
        }
        return;
    }
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r' || line[n-1] == ' ' || line[n-1] == '\t')) line[--n] = 0;
        char* p = line; while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '#') continue;
        if (_strnicmp(p, "volume=", 7) == 0) { { int v = atoi(p + 7); g_scVolume = v < 0 ? 0 : (v > 400 ? 400 : v); } continue; }
        if (_stricmp(p, "signin") == 0) { g_scSignIn = true; continue; }
        std::string u = ScNormalizeUrl(p);
        if (!u.empty() && std::find(g_scUrls.begin(), g_scUrls.end(), u) == g_scUrls.end())
            g_scUrls.push_back(u);
    }
    fclose(f);
}

static std::string ScCachePath() {
    char p[MAX_PATH];
    snprintf(p, MAX_PATH, "%s\\sd_music\\.cache\\soundcloud.tsv", g_gameDir);
    return p;
}

static std::string ScJoinUrls() {
    std::string j;
    for (size_t i = 0; i < g_scUrls.size(); i++) { if (i) j += '\t'; j += g_scUrls[i]; }
    return j;
}

// cache format: line 1 = URLs joined by tabs; "P\t<p>\t<title>" per playlist;
// "T\t<p>\t<durationMs>\t<user>\t<title>\t<artwork>" per track. Old cache rows may omit artwork.
static void ScSaveCache(const std::vector<ScMeta>& v) {
    char dir[MAX_PATH]; snprintf(dir, MAX_PATH, "%s\\sd_music\\.cache", g_gameDir);
    CreateDirectoryA(dir, nullptr);
    FILE* f = fopen(ScCachePath().c_str(), "wb");
    if (!f) return;
    auto clean = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; };
    fprintf(f, "%s\n", ScJoinUrls().c_str());
    for (size_t i = 0; i < g_scPlaylistTitles.size(); i++) fprintf(f, "P\t%zu\t%s\n", i, clean(g_scPlaylistTitles[i]).c_str());
    for (auto& m : v) fprintf(f, "T\t%d\t%.0f\t%s\t%s\t%s\n", m.p, m.durationMs, clean(m.user).c_str(), clean(m.title).c_str(), clean(m.artwork).c_str());
    fclose(f);
}

// returns the cached tracks and fills g_scPlaylistTitles; empty when the cache belongs to other URLs
static std::vector<ScMeta> ScLoadCache() {
    std::vector<ScMeta> v;
    FILE* f = fopen(ScCachePath().c_str(), "rb");
    if (!f) return v;
    char line[4096];
    bool first = true;
    std::vector<std::string> titles;
    std::vector<int> counts;
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (first) {
            first = false;
            if (ScJoinUrls() != line) { fclose(f); return {}; }
            continue;
        }
        std::vector<char*> col;
        for (char* p = line; ; ) { col.push_back(p); char* t = strchr(p, '\t'); if (!t) break; *t = 0; p = t + 1; }
        if (col[0][0] == 'P' && col.size() >= 3) {
            size_t i = (size_t)atoi(col[1]);
            if (i >= 4096) continue; // same bound as ScParseTracksEvent: a damaged cache must not size vectors
            if (titles.size() <= i) titles.resize(i + 1);
            titles[i] = col[2];
        } else if (col[0][0] == 'T' && col.size() >= 5) {
            ScMeta m; m.p = atoi(col[1]); m.durationMs = atof(col[2]); m.user = col[3]; m.title = col[4];
            if (col.size() >= 6) m.artwork = col[5];
            if (m.p < 0 || m.p >= 4096) continue;
            if ((int)counts.size() <= m.p) counts.resize(m.p + 1, 0);
            m.index = counts[m.p]++;
            v.push_back(std::move(m));
        }
    }
    fclose(f);
    g_scPlaylistTitles = titles;
    return v;
}

// ---- pipe I/O (overlapped: one handle is read by a thread and written by others) ----
// The game's own RTPC curves (Init bank, game v1.10.89), as linear gain (Wwise dB scaling stores gain - 1).
// Master Volume: Sine 0 -> 1 over 0..100, then linear to +2.2 dB at 110 (FX share set on the master bus).
static double ScMasterCurve(float v) {
    if (v <= 0) return 0.0;
    if (v <= 100) return sin(v / 100.0 * 1.5707963267948966);
    if (v <= 105) return 1.0 + 0.109 * (v - 100) / 5.0;
    return v >= 110 ? 1.292 : 1.109 + 0.183 * (v - 105) / 5.0;
}
// Walkman slider on the music buses: Exp1 (t^1.41) 0 -> 1 over 0..75, then linear to +2.2 dB at 100.
static double ScWalkmanCurve(float v) {
    if (v <= 0) return 0.0;
    if (v <= 75) return pow(v / 75.0, 1.41);
    return v >= 100 ? 1.292 : 1.0 + 0.292 * (v - 75) / 25.0;
}
// Linear gain for the helper: base level x Master curve x Walkman curve x volume= (percent).
static double ScEffectiveGain(int trim, float walkman, float master) {
    double g = SC_BASE_GAIN * ScMasterCurve(master) * ScWalkmanCurve(walkman) * (trim < 0 ? 0 : trim) / 100.0;
    return g > 1.0 ? 1.0 : g;
}

static bool ScWriteLine(const std::string& jsonLine);
static void ScSendGain() {
    static std::atomic<int> last{-1};
    double g = ScEffectiveGain(g_scVolume, g_scGameVolume, g_scMasterVolume);
    int key = (int)(g * 1e6 + 0.5);              // send only real changes
    if (last.exchange(key) == key) return;
    char buf[64]; snprintf(buf, sizeof(buf), "{\"cmd\":\"gain\",\"value\":%.6f}", g);
    ScWriteLine(buf);
}

static bool ScWriteLine(const std::string& jsonLine) {
    std::lock_guard<std::mutex> lk(g_scWriteMx);
    if (g_scPipe == INVALID_HANDLE_VALUE) return false;
    std::string data = jsonLine + "\n";
    OVERLAPPED ov = {}; ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD wrote = 0;
    BOOL ok = WriteFile(g_scPipe, data.data(), (DWORD)data.size(), nullptr, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(g_scPipe, &ov, &wrote, TRUE);
    CloseHandle(ov.hEvent);
    return ok != 0;
}

static void ScHandleLine(const std::string& line) {
    if (line.find("\"ev\":\"tracks\"") != std::string::npos) {
        auto v = ScParseTracksEvent(line);
        auto titles = ScParsePlaylistTitles(line);
        Log("[SC] helper reported %zu tracks in %zu playlist(s)\n", v.size(), titles.size());
        ScWriteStatus(ScStatusText(titles, v));
        if (!v.empty()) {
            std::lock_guard<std::mutex> lk(g_scMetaMx);
            bool first = g_scMeta.empty();
            auto keep = g_scPlaylistTitles;
            g_scPlaylistTitles = titles;
            ScSaveCache(v);                         // refreshed list is used on the next launch
            if (first) g_scMeta = v; else { g_scPlaylistTitles = keep; g_scFresh = v; } // session keeps what it injected
        }
        g_scFetchDone = true;
    } else if (line.find("\"ev\":\"error\"") != std::string::npos) {
        Log("[SC] helper error: %s\n", line.c_str());
        // other errors (one bad link, one blocked track) still end with a tracks event
        if (line.find("webview2") != std::string::npos) {
            ScWriteStatus("SoundCloud cannot play: Microsoft Edge WebView2 Runtime is missing. Get it from https://go.microsoft.com/fwlink/p/?LinkId=2124703");
            g_scFetchDone = true;
        }
    } else if (line.find("\"ev\":\"progress\"") != std::string::npos) {
        size_t at = ScFindKey(line, "pos", 0);
        if (at != std::string::npos) g_scHelperPos = atoi(line.c_str() + at);
    } else {
        Log("[SC] helper: %s\n", line.c_str());
    }
}

static void ScEventLoop() {
    std::string acc;
    char buf[8192];
    OVERLAPPED ov = {}; ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    while (g_scConnected) {
        ResetEvent(ov.hEvent);
        DWORD got = 0;
        BOOL ok = ReadFile(g_scPipe, buf, sizeof(buf), nullptr, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(g_scPipe, &ov, &got, TRUE);
        else if (ok) GetOverlappedResult(g_scPipe, &ov, &got, TRUE);
        if (!ok || got == 0) break;
        acc.append(buf, got);
        if (acc.size() > 16 * 1024 * 1024) { Log("[SC] helper line too long, disconnecting\n"); break; }
        size_t nl;
        while ((nl = acc.find('\n')) != std::string::npos) {
            std::string line = acc.substr(0, nl); acc.erase(0, nl + 1);
            while (!line.empty() && line.back() == '\r') line.pop_back();
            ScHandleLine(line);
        }
    }
    CloseHandle(ov.hEvent);
    g_scConnected = false;
    g_scFetchDone = true;
    Log("[SC] helper pipe closed\n");
}

// Runs Program.Start(arg) of the helper DLL in the game's default AppDomain (.NET Framework 4.8 CLR).
static bool ScStartHelper(const wchar_t* dll, const wchar_t* arg) {
    ICLRMetaHost* meta = nullptr; ICLRRuntimeInfo* info = nullptr; ICLRRuntimeHost* host = nullptr;
    DWORD ret = 1;
    HRESULT hr = CLRCreateInstance(CLSID_CLRMetaHost, IID_PPV_ARGS(&meta));
    if (SUCCEEDED(hr)) hr = meta->GetRuntime(L"v4.0.30319", IID_PPV_ARGS(&info));
    if (SUCCEEDED(hr)) hr = info->GetInterface(CLSID_CLRRuntimeHost, IID_PPV_ARGS(&host));
    if (SUCCEEDED(hr)) hr = host->Start();
    if (SUCCEEDED(hr)) hr = host->ExecuteInDefaultAppDomain(dll, L"Program", L"Start", arg, &ret);
    if (FAILED(hr)) Log("[SC] helper load failed: 0x%08lX\n", (unsigned long)hr);
    if (host) host->Release();
    if (info) info->Release();
    if (meta) meta->Release();
    return SUCCEEDED(hr) && ret == 0;
}

static bool ScLaunchAndConnect() {
    char dll[MAX_PATH];
    snprintf(dll, MAX_PATH, "%s\\Ds2ScHelper\\DS2SoundCloud.dll", g_gameDir);
    if (GetFileAttributesA(dll) == INVALID_FILE_ATTRIBUTES) {
        Log("[SC] helper not found: %s\n", dll);
        ScWriteStatus("SoundCloud cannot play: the Ds2ScHelper folder is missing next to DS2.exe. Reinstall the mod.");
        g_scFetchDone = true;
        return false;
    }
    wchar_t wdll[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, dll, -1, wdll, MAX_PATH);
    wchar_t arg[64]; swprintf(arg, 64, L"ds2sc_%lu%s", GetCurrentProcessId(), g_scSignIn ? L" signin" : L"");
    swprintf(SC_PIPE, 64, L"\\\\.\\pipe\\ds2sc_%lu", GetCurrentProcessId());
    if (!ScStartHelper(wdll, arg)) {
        ScWriteStatus("SoundCloud cannot play: the SoundCloud helper did not start. Check that .NET Framework 4.8 is installed.");
        g_scFetchDone = true;
        return false;
    }
    for (int i = 0; i < 100; i++) { // up to ~20 s
        g_scPipe = CreateFileW(SC_PIPE, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (g_scPipe != INVALID_HANDLE_VALUE) break;
        Sleep(200);
    }
    if (g_scPipe == INVALID_HANDLE_VALUE) {
        Log("[SC] could not connect to helper pipe\n");
        ScWriteStatus("SoundCloud cannot play: the helper did not answer. Restart the game.");
        g_scFetchDone = true;
        return false;
    }
    g_scConnected = true;
    CreateThread(nullptr, 0, [](LPVOID) -> DWORD { ScEventLoop(); return 0; }, nullptr, 0, nullptr);
    ScSendGain();
    std::string load = "{\"cmd\":\"load\",\"urls\":[";
    for (size_t i = 0; i < g_scUrls.size(); i++) { if (i) load += ","; load += "\"" + ScJsonEscape(g_scUrls[i]) + "\""; }
    ScWriteLine(load + "]}");
    Log("[SC] helper connected, loading %zu playlist(s)\n", g_scUrls.size());
    return true;
}

// ---- playback control ----
// The Walkman entries come from the cache; if the playlist changed on SoundCloud, find the same track
// (playlist, title, uploader) in the refreshed list so the right song plays.
static int ScRemapIndex(int p, int index) {
    std::lock_guard<std::mutex> lk(g_scMetaMx);
    if (g_scFresh.empty()) return index;
    const ScMeta* old = nullptr;
    for (auto& m : g_scMeta) if (m.p == p && m.index == index) { old = &m; break; }
    if (!old) return index;
    for (auto& m : g_scFresh) if (m.p == p && m.title == old->title && m.user == old->user) return m.index;
    return index;
}

static void ScPlayTrack(int p, int index) {
    if (!g_scConnected) return;
    index = ScRemapIndex(p, index);
    g_scCurrentPlaylist = p;
    g_scCurrentIndex = index;
    g_scPlaying = true;
    ScWriteLine("{\"cmd\":\"play\",\"p\":" + std::to_string(p) + ",\"index\":" + std::to_string(index) + "}");
    Log("[SC] play p=%d index=%d\n", p, index);
}
static void ScPause() {
    if (!g_scConnected || !g_scPlaying.exchange(false)) return;
    ScWriteLine("{\"cmd\":\"pause\"}");
    Log("[SC] pause\n");
}
static void ScResume() {
    if (!g_scConnected || g_scCurrentIndex < 0 || g_scPlaying.exchange(true)) return;
    ScWriteLine("{\"cmd\":\"resume\"}");
    Log("[SC] resume\n");
}
// A local sd_music track replaced the SoundCloud one. Its voice also advances, so the monitor must stop following.
static void ScStop() {
    g_scCurrentIndex = -1;
    ScPause();
}

// Follow the silent Wwise voice: position advancing -> helper plays, stalled/gone -> helper paused.
// Uses g_lastCustomPlayingId + g_getSourcePlayPosition (declared later in the main file; resolved lazily).
// Re-read only volume= from soundcloud.txt when the file changes.
static void ScReloadVolume() {
    static FILETIME seen = {};
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\sd_music\\soundcloud.txt", g_gameDir);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return;
    if (CompareFileTime(&a.ftLastWriteTime, &seen) == 0) return;
    bool first = seen.dwLowDateTime == 0 && seen.dwHighDateTime == 0;
    seen = a.ftLastWriteTime;
    if (first) return;
    int before = g_scVolume;
    g_scVolume = 100;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        char* p = line; while (*p == ' ' || *p == '\t') p++;
        if (_strnicmp(p, "volume=", 7) == 0) { int v = atoi(p + 7); g_scVolume = v < 0 ? 0 : (v > 400 ? 400 : v); }
    }
    fclose(f);
    if (g_scVolume != before) { Log("[SC] volume= %d (live)\n", g_scVolume); if (g_scConnected) ScSendGain(); }
}

static void ScStartMonitor(uint32_t (*getPlayingId)(), int (*getPosMs)(uint32_t pid, int* outMs)) {
    static uint32_t (*s_pid)() = nullptr; static int (*s_pos)(uint32_t, int*) = nullptr;
    s_pid = getPlayingId; s_pos = getPosMs;
    CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
        int last = -1, stalled = 0, tick = 0, fileTick = 0;
        while (true) {
            Sleep(300);
            if (++fileTick % 10 == 0) ScReloadVolume(); // ~3 s: volume= edits apply without a restart
            if (!g_scConnected || g_scCurrentIndex < 0) { last = -1; stalled = 0; continue; }
            uint32_t pid = s_pid();
            int ms = -1;
            bool alive = pid != 0 && s_pos(pid, &ms) == 1;
            if (!alive) { stalled = 0; last = -1; ScPause(); continue; }
            if (ms != last) {
                stalled = 0; last = ms; ScResume();
                if (++tick % 10 == 0) ScWriteLine("{\"cmd\":\"sync\",\"pos\":" + std::to_string(ms) + "}"); // ~3 s
            }
            else if (++stalled >= 3) ScPause(); // ~0.9 s without progress: paused/menu
        }
        return 0;
    }, nullptr, 0, nullptr);
}

// ---- silent PCM WEM of an exact length (same WAVE_FORMAT_EXTENSIBLE layout as WritePcmWemFile) ----
static std::vector<uint8_t> ScMakeSilentWem(double durationMs, uint32_t rate, uint16_t channels = 2) {
    uint64_t frames = (uint64_t)(durationMs / 1000.0 * rate);
    uint32_t blockAlign = channels * 2, dataBytes = (uint32_t)(frames * blockAlign);
    std::vector<uint8_t> v(68 + dataBytes, 0);
    auto u16 = [&](size_t o, uint16_t x) { memcpy(&v[o], &x, 2); };
    auto u32 = [&](size_t o, uint32_t x) { memcpy(&v[o], &x, 4); };
    memcpy(&v[0], "RIFF", 4); u32(4, 60 + dataBytes); memcpy(&v[8], "WAVE", 4);
    memcpy(&v[12], "fmt ", 4); u32(16, 40); u16(20, 0xFFFE); u16(22, channels); u32(24, rate);
    u32(28, rate * blockAlign); u16(32, (uint16_t)blockAlign); u16(34, 16); u16(36, 22); u16(38, 16);
    u32(40, channels == 1 ? 0x4 : 0x3);
    static const uint8_t PCM[16] = { 1,0,0,0, 0,0, 0x10,0, 0x80,0, 0,0xAA,0,0x38,0x9B,0x71 };
    memcpy(&v[44], PCM, 16);
    memcpy(&v[60], "data", 4); u32(64, dataBytes);
    return v;
}

// One line per link in soundcloud.txt: track count, Go+ previews (exactly 30 s), or a load failure.
static std::string ScStatusText(const std::vector<std::string>& titles, const std::vector<ScMeta>& meta) {
    std::string out;
    for (size_t p = 0; p < g_scUrls.size(); p++) {
        int count = 0, previews = 0;
        for (auto& m : meta)
            if (m.p == (int)p && !m.title.empty() && m.durationMs > 0) { count++; if (m.durationMs == 30000) previews++; }
        std::string name = p < titles.size() && !titles[p].empty() ? titles[p] : g_scUrls[p];
        if (count == 0) { out += name + ": could not load. Check that the link is public and opens in a browser.\n"; continue; }
        out += name + ": " + std::to_string(count) + (count == 1 ? " track" : " tracks");
        if (previews)
            out += ", " + std::to_string(previews) + (previews == 1 ? " plays as a 30 s preview" : " play as 30 s previews") +
                   ". Sign in to hear Go+ tracks in full: add a line signin to soundcloud.txt and restart the game";
        out += "\n";
    }
    return out;
}

static void ScWriteStatus(const std::string& text) {
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\sd_music\\soundcloud_status.txt", g_gameDir);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "Checked %04d-%02d-%02d %02d:%02d. After editing soundcloud.txt, restart the game.\n\n%s\n",
            t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, text.c_str());
    fclose(f);
}

// The Walkman volume slider and Options > Master Volume are global RTPCs set through SetRTPCValue.
typedef int32_t (__cdecl* ScSetRtpcFn)(uint32_t id, float value, uint64_t obj, int32_t ms, int32_t curve, bool bypass);
static ScSetRtpcFn g_scOrigSetRtpc = nullptr;

static int32_t __cdecl ScHookSetRtpc(uint32_t id, float v, uint64_t obj, int32_t ms, int32_t curve, bool bypass) {
    if (id == SC_WALKMAN_VOLUME_RTPC || id == SC_MASTER_VOLUME_RTPC) {
        (id == SC_WALKMAN_VOLUME_RTPC ? g_scGameVolume : g_scMasterVolume) = v;
        if (g_scConnected) ScSendGain();
    }
    return g_scOrigSetRtpc(id, v, obj, ms, curve, bypass);
}

static void ScInstallHooks(HMODULE exe) {
    if (void* a = (void*)GetProcAddress(exe, "?SetRTPCValue@SoundEngine@AK@@YA?AW4AKRESULT@@IM_KHW4AkCurveInterpolation@@_N@Z"))
        g_scOrigSetRtpc = (ScSetRtpcFn)InstallHookMH(a, (void*)ScHookSetRtpc, "SetRTPCValue");
}

// Music-engine position of a playing ID (AK::MusicEngine::GetPlayingSegmentInfo). 1 = AK_Success.
typedef int32_t (__cdecl* ScSegInfoFn)(uint32_t playingId, void* segmentInfo, bool extrapolate);
static ScSegInfoFn g_scSegInfo = nullptr;
static int ScSegmentPosMs(uint32_t pid, int* outMs) {
    if (!g_scSegInfo) return 0;
    int32_t info[16] = {};                     // AkSegmentInfo: iCurrentPosition first, ~36 bytes
    int32_t r = g_scSegInfo(pid, info, true);
    *outMs = info[0];
    return r;
}

static const size_t SC_MAX_CUSTOM = 142; // music engine cap after the mod's 200-slot relocation (58 OG tracks)

// Drop playable SoundCloud tracks that do not fit next to localCount local files. Returns how many were dropped.
static size_t ScCapTracks(size_t localCount, std::vector<ScMeta>& meta) {
    size_t room = localCount >= SC_MAX_CUSTOM ? 0 : SC_MAX_CUSTOM - localCount;
    size_t kept = 0, dropped = 0;
    std::vector<ScMeta> out;
    for (auto& m : meta) {
        bool playable = !m.title.empty() && m.durationMs > 0;
        if (playable && kept >= room) { dropped++; continue; }
        if (playable) kept++;
        out.push_back(m);
    }
    meta.swap(out);
    return dropped;
}

// Called from ScanMusicFolder: adds SoundCloud tracks to g_tracks. Returns number added.
static size_t ScAddTracks() {
    // the ASI is also loaded into crs-handler.exe and other child processes: only the game may stream
#ifndef SC_ALLOW_ANY_HOST
    char exePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    const char* base = strrchr(exePath, '\\');
    if (_stricmp(base ? base + 1 : exePath, "DS2.exe") != 0) return 0;
#endif
    ScLoadConfig();
    if (g_scUrls.empty()) return 0;
    Log("[SC] soundcloud.txt: %zu playlist(s), volume %d\n", g_scUrls.size(), g_scVolume);

    auto cached = ScLoadCache();
    bool haveCache = !cached.empty();
    if (haveCache) { std::lock_guard<std::mutex> lk(g_scMetaMx); g_scMeta = cached; }

    // start helper on its own thread so a slow WebView2 start never blocks init when we have a cache
    std::thread([]() { ScLaunchAndConnect(); }).detach();

    if (!haveCache) {
        // first launch: no cache yet, wait (bounded) for the helper's track list
        for (int i = 0; i < 300 && !g_scFetchDone; i++) Sleep(100); // up to 30 s
        bool none; { std::lock_guard<std::mutex> lk(g_scMetaMx); none = g_scMeta.empty(); }
        Log("[SC] first-run fetch %s\n", none ? "FAILED (tracks will appear after restart)" : "ok");
    }

    std::vector<ScMeta> meta; std::vector<std::string> titles;
    { std::lock_guard<std::mutex> lk(g_scMetaMx); meta = g_scMeta; titles = g_scPlaylistTitles; }
    if (size_t dropped = ScCapTracks(g_tracks.size(), meta))
        Log("[SC] cap: dropped %zu tracks (limit %zu custom tracks)\n", dropped, SC_MAX_CUSTOM);
    size_t added = 0;
    std::unordered_map<std::string, int> idCounts;
    for (auto& m : meta) {
        // unavailable/blocked entries arrive empty: skip them, their widget index stays reserved
        if (m.title.empty() || m.durationMs <= 0) continue;
        std::string group = (m.p < (int)titles.size() && !titles[m.p].empty()) ? titles[m.p]
                          : (m.user.empty() ? "SoundCloud" : m.user);
        CustomTrack t;
        t.artist = group;   // Walkman heading = playlist title
        t.title = m.title;
        t.album = group;
        t.filepath = "soundcloud:" + std::to_string(m.p) + ":" + std::to_string(m.index);
        std::string key = "soundcloud|" + group + "|" + m.user + "|" + m.title;
        int seenCount = idCounts[key]++;                // same track twice (or duplicate links): distinct ids
        t.stableId = StableTrackIdFromName(seenCount ? key + "#" + std::to_string(seenCount) : key);
        t.scPlaylist = m.p;
        t.scIndex = m.index;
        t.scArtwork = m.artwork;
        t.channels = 2; t.sampleRate = SC_SILENT_RATE; t.bitsPerSample = 16;
        t.durationMs = m.durationMs;
        t.durationSec = (uint16_t)((m.durationMs / 1000.0) > 65535.0 ? 65535.0 : (m.durationMs / 1000.0));
        t.wemBytes = ScMakeSilentWem(m.durationMs, SC_SILENT_RATE);
        t.isReady = t.durationSec > 0;
        Log("[SC] track p%d/%d: \"%s\" in \"%s\" %.1fs\n", m.p, m.index, t.title.c_str(), group.c_str(), m.durationMs / 1000.0);
        g_tracks.push_back(std::move(t));
        added++;
    }
    return added;
}
