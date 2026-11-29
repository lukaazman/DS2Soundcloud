// SoundCloud bridge for the DS2 Walkman (included from ds2_musicplayer.cpp, after CustomTrack).
//
// <gameDir>\sd_music\soundcloud.txt : one SoundCloud URL per line (playlist, profile or track),
//                                      optional "volume=NN" (percent of the matched level, default 100), # comments.
// A helper exe (<gameDir>\Ds2ScHelper\DS2SoundCloud.exe, WebView2 + official SoundCloud widget)
// does the streaming. Each SoundCloud track becomes a normal custom Walkman entry whose Wwise media is a
// tiny silent PCM WEM of the exact length. When the game starts that entry we tell the helper to play
// the real track; when the Wwise voice stops or stalls we pause the helper.
//
// Track metadata (title/artist/duration, NOT audio) is cached in sd_music\.cache\soundcloud.tsv so the
// track list exists instantly at launch; the helper refreshes it in the background.

#include <atomic>
#include <mutex>

static wchar_t SC_PIPE[64] = L"\\\\.\\pipe\\ds2sc"; // becomes \\.\pipe\ds2sc_<pid> in ScAddTracks
static const uint32_t SC_SILENT_RATE = 8000; // silent WEM sample rate, stereo 16-bit = 32 KB/s

static HANDLE g_scPipe = INVALID_HANDLE_VALUE;
static std::mutex g_scWriteMx;
static std::atomic<bool> g_scConnected{false};
static std::atomic<bool> g_scPlaying{false};     // helper told to play and not yet paused
static std::atomic<int>  g_scCurrentIndex{-1};
static std::atomic<int>  g_scCurrentPlaylist{-1};
static std::atomic<int>  g_scHelperPos{-1};
static bool g_scRtpcLog = false;                 // sd_music\.rtpc_log: diagnostic logging      // last widget position reported by the helper (ms)
static std::atomic<bool> g_scFetchDone{false};
static std::vector<std::string> g_scUrls;
static std::vector<std::string> g_scPlaylistTitles; // index = playlist p
static int g_scVolume = 100;                     // volume= trim, applied on top of the Walkman slider
static std::atomic<float> g_scGameVolume{100.f}; // Walkman volume slider (RTPC, 0-100)
static std::atomic<float> g_scMasterVolume{100.f}; // Options > Audio > Master Volume (RTPC, 0-100)
static const uint32_t SC_MASTER_VOLUME_RTPC = 3284068560u;  // set at load with the menu value (17 seen for 17)
// Linear gain of SoundCloud audio at Walkman 100 / Master 100. The game's sliders rise fast at the low end
// (user report), so both use sqrt: 50 = -3 dB, 17 = -7.7 dB. Base set so Master 17 / Walkman 100 gives ~0.016,
// the level heard as closest to the OG tracks.
static const double SC_BASE_GAIN = 0.04;
static const uint32_t SC_WALKMAN_VOLUME_RTPC = 4110171568u; // found with sd_music\.rtpc_log

// p = playlist index, index = position inside that playlist (widget skip() index)
struct ScMeta { int p = 0; int index = 0; std::string title, user; double durationMs = 0; };
static std::vector<ScMeta> g_scMeta;
static std::mutex g_scMetaMx;
static void ScWriteStatus(const std::vector<std::string>& titles, const std::vector<ScMeta>& meta);
static void ScWriteStatusLine(const char* msg);
static std::vector<ScMeta> g_scFresh; // list reported after injection (playlist changed since the cache)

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
        if (m.p < 0) m.p = 0;
        size_t t = ScFindKey(line, "title", pp);
        if (t == std::string::npos) break;
        size_t after = ScParseString(line, t, m.title);
        size_t u = ScFindKey(line, "user", after);
        if (u == std::string::npos) break;
        after = ScParseString(line, u, m.user);
        size_t d = ScFindKey(line, "duration", after);
        if (d == std::string::npos) break;
        m.durationMs = atof(line.c_str() + d);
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
                  "# Optional: volume=50 makes them quieter, volume=200 louder (default 100).\r\n", f);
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
// "T\t<p>\t<durationMs>\t<user>\t<title>" per track, in playlist order. Tabs/newlines in names become spaces.
static void ScSaveCache(const std::vector<ScMeta>& v) {
    char dir[MAX_PATH]; snprintf(dir, MAX_PATH, "%s\\sd_music\\.cache", g_gameDir);
    CreateDirectoryA(dir, nullptr);
    FILE* f = fopen(ScCachePath().c_str(), "wb");
    if (!f) return;
    auto clean = [](std::string s) { for (auto& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; };
    fprintf(f, "%s\n", ScJoinUrls().c_str());
    for (size_t i = 0; i < g_scPlaylistTitles.size(); i++) fprintf(f, "P\t%zu\t%s\n", i, clean(g_scPlaylistTitles[i]).c_str());
    for (auto& m : v) fprintf(f, "T\t%d\t%.0f\t%s\t%s\n", m.p, m.durationMs, clean(m.user).c_str(), clean(m.title).c_str());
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
            if (titles.size() <= i) titles.resize(i + 1);
            titles[i] = col[2];
        } else if (col[0][0] == 'T' && col.size() >= 5) {
            ScMeta m; m.p = atoi(col[1]); m.durationMs = atof(col[2]); m.user = col[3]; m.title = col[4];
            if (m.p < 0) m.p = 0;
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
// Linear gain for the helper: base level x sqrt(Walkman slider) x sqrt(Master Volume) x volume= (percent).
static double ScEffectiveGain(int trim, float walkman, float master) {
    auto unit = [](float v) { return v <= 0 ? 0.0 : v >= 100 ? 1.0 : v / 100.0; };
    double w = unit(walkman), m = unit(master);
    double g = SC_BASE_GAIN * sqrt(w) * sqrt(m) * (trim < 0 ? 0 : trim) / 100.0;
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
        size_t nl;
        while ((nl = acc.find('\n')) != std::string::npos) {
            std::string line = acc.substr(0, nl); acc.erase(0, nl + 1);
            while (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.find("\"ev\":\"tracks\"") != std::string::npos) {
                auto v = ScParseTracksEvent(line);
                auto titles = ScParsePlaylistTitles(line);
                Log("[SC] helper reported %zu tracks in %zu playlist(s)\n", v.size(), titles.size());
                ScWriteStatus(titles, v);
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
                if (line.find("webview2") != std::string::npos)
                    ScWriteStatusLine("SoundCloud cannot play: Microsoft Edge WebView2 Runtime is missing. Get it from https://go.microsoft.com/fwlink/p/?LinkId=2124703");
                g_scFetchDone = true;
            } else if (line.find("\"ev\":\"progress\"") != std::string::npos) {
                size_t at = ScFindKey(line, "pos", 0);
                if (at != std::string::npos) g_scHelperPos = atoi(line.c_str() + at);
            } else {
                Log("[SC] helper: %s\n", line.c_str());
            }
        }
    }
    CloseHandle(ov.hEvent);
    g_scConnected = false;
    g_scFetchDone = true;
    Log("[SC] helper pipe closed\n");
}

static bool ScLaunchAndConnect() {
    char exe[MAX_PATH];
    snprintf(exe, MAX_PATH, "%s\\Ds2ScHelper\\DS2SoundCloud.exe", g_gameDir);
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) {
        Log("[SC] helper not found: %s\n", exe);
        ScWriteStatusLine("SoundCloud cannot play: the Ds2ScHelper folder is missing next to DS2.exe. Unzip the mod again.");
        g_scFetchDone = true;
        return false;
    }
    wchar_t wexe[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, exe, -1, wexe, MAX_PATH);
    wchar_t cmd[MAX_PATH + 64]; swprintf(cmd, MAX_PATH + 64, L"\"%s\" --pipe ds2sc_%lu", wexe, GetCurrentProcessId());
    swprintf(SC_PIPE, 64, L"\\\\.\\pipe\\ds2sc_%lu", GetCurrentProcessId());
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        Log("[SC] CreateProcess failed: %lu\n", GetLastError());
        ScWriteStatusLine("SoundCloud cannot play: Ds2ScHelper\\DS2SoundCloud.exe did not start. An antivirus may be blocking it.");
        g_scFetchDone = true;
        return false;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    for (int i = 0; i < 100; i++) { // up to ~20 s
        g_scPipe = CreateFileW(SC_PIPE, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (g_scPipe != INVALID_HANDLE_VALUE) break;
        Sleep(200);
    }
    if (g_scPipe == INVALID_HANDLE_VALUE) {
        Log("[SC] could not connect to helper pipe\n");
        ScWriteStatusLine("SoundCloud cannot play: the helper did not answer. Restart the game.");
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
    if (!g_scConnected || g_scPlaying.exchange(true)) return;
    ScWriteLine("{\"cmd\":\"resume\"}");
    Log("[SC] resume\n");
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
            if (g_scRtpcLog && tick % 10 == 0) Log("[SC] monitor pid=%u alive=%d ms=%d\n", pid, (int)alive, ms);
            if (g_scRtpcLog) tick++;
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
                   ". Sign in to hear Go+ tracks in full: run Ds2ScHelper\\DS2SoundCloud.exe";
        out += "\n";
    }
    return out;
}

static void ScWriteStatusLine(const char* msg) {
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\sd_music\\soundcloud_status.txt", g_gameDir);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "Checked %04d-%02d-%02d %02d:%02d.\n\n%s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, msg);
    fclose(f);
}

static void ScWriteStatus(const std::vector<std::string>& titles, const std::vector<ScMeta>& meta) {
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\sd_music\\soundcloud_status.txt", g_gameDir);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "Checked %04d-%02d-%02d %02d:%02d. After editing soundcloud.txt, restart the game.\n\n%s",
            t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, ScStatusText(titles, meta).c_str());
    fclose(f);
}

// ---- Wwise RTPC / volume hooks ----
// Diagnostic (sd_music\.rtpc_log present): log every RTPC change, to find the Walkman volume RTPC.
typedef int32_t (__cdecl* ScSetRtpcFn)(uint32_t id, float value, uint64_t objOrPlayingId, int32_t ms, int32_t curve, bool bypass);
typedef int32_t (__cdecl* ScSetRtpcByPidFn)(uint32_t id, float value, uint32_t playingId, int32_t ms, int32_t curve, bool bypass);
typedef int32_t (__cdecl* ScSetOutputVolumeFn)(uint64_t device, float volume);
static ScSetRtpcFn g_scOrigSetRtpc = nullptr;
static ScSetRtpcByPidFn g_scOrigSetRtpcByPid = nullptr;
static ScSetOutputVolumeFn g_scOrigSetOutputVolume = nullptr;

static void ScOnRtpc(const char* kind, uint32_t id, float v, uint64_t target) {
    if (strcmp(kind, "rtpc") == 0 && (id == SC_WALKMAN_VOLUME_RTPC || id == SC_MASTER_VOLUME_RTPC)) {
        (id == SC_WALKMAN_VOLUME_RTPC ? g_scGameVolume : g_scMasterVolume) = v;
        if (g_scConnected) ScSendGain();
    }
    if (!g_scRtpcLog) return;
    static std::mutex mx; static std::unordered_map<uint32_t, float> last;
    std::lock_guard<std::mutex> lk(mx);
    auto it = last.find(id);
    if (it != last.end() && fabsf(it->second - v) < 0.0005f) return;
    last[id] = v;
    Log("[SC] %s id=%u value=%.4f target=%llu\n", kind, id, v, (unsigned long long)target);
}
static int32_t __cdecl ScHookSetRtpc(uint32_t id, float v, uint64_t obj, int32_t ms, int32_t curve, bool bypass) {
    ScOnRtpc("rtpc", id, v, obj);
    return g_scOrigSetRtpc(id, v, obj, ms, curve, bypass);
}
static int32_t __cdecl ScHookSetRtpcByPid(uint32_t id, float v, uint32_t pid, int32_t ms, int32_t curve, bool bypass) {
    ScOnRtpc("rtpc-pid", id, v, pid);
    return g_scOrigSetRtpcByPid(id, v, pid, ms, curve, bypass);
}
static int32_t __cdecl ScHookSetOutputVolume(uint64_t device, float volume) {
    ScOnRtpc("output-volume", 0, volume, device);
    return g_scOrigSetOutputVolume(device, volume);
}

static void ScInstallHooks(HMODULE exe) {
    char flag[MAX_PATH]; snprintf(flag, MAX_PATH, "%s\\sd_music\\.rtpc_log", g_gameDir);
    g_scRtpcLog = GetFileAttributesA(flag) != INVALID_FILE_ATTRIBUTES;
    // always: the Walkman volume slider is a global RTPC set through SetRTPCValue
    if (void* a = (void*)GetProcAddress(exe, "?SetRTPCValue@SoundEngine@AK@@YA?AW4AKRESULT@@IM_KHW4AkCurveInterpolation@@_N@Z"))
        g_scOrigSetRtpc = (ScSetRtpcFn)InstallHookMH(a, (void*)ScHookSetRtpc, "SetRTPCValue");
    if (!g_scRtpcLog) return;
    if (void* a = (void*)GetProcAddress(exe, "?SetRTPCValueByPlayingID@SoundEngine@AK@@YA?AW4AKRESULT@@IMIHW4AkCurveInterpolation@@_N@Z"))
        g_scOrigSetRtpcByPid = (ScSetRtpcByPidFn)InstallHookMH(a, (void*)ScHookSetRtpcByPid, "SetRTPCValueByPlayingID");
    if (void* a = (void*)GetProcAddress(exe, "?SetOutputVolume@SoundEngine@AK@@YA?AW4AKRESULT@@_KM@Z"))
        g_scOrigSetOutputVolume = (ScSetOutputVolumeFn)InstallHookMH(a, (void*)ScHookSetOutputVolume, "SetOutputVolume");
    Log("[SC] rtpc log on\n");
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
