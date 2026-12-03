// Offline self-check for the pure parts of src/sc_bridge.inc (JSON event parsing, silent WEM).
// Build: see tests\run_tests.bat
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cassert>
#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <algorithm>

static char g_gameDir[MAX_PATH] = ".";
static void Log(const char*, ...) {}
struct CustomTrack {
    std::string artist, title, album, filepath;
    std::vector<uint8_t> wemBytes;
    uint32_t stableId = 0; uint16_t durationSec = 0; double durationMs = 0;
    uint16_t channels = 2; uint32_t sampleRate = 0; uint16_t bitsPerSample = 16;
    bool isReady = false; int scIndex = -1; int scPlaylist = -1; std::string scArtwork;
};
static std::vector<CustomTrack> g_tracks;
static uint32_t StableTrackIdFromName(const std::string&) { return 0xAD000001u; }

#include <unordered_map>
#include <cmath>
static void* InstallHookMH(void*, void*, const char*) { return nullptr; }
#include "../src/sc_bridge.inc"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main() {
    // escapes, \u, surrogate pair (U+1F3B5 = 🎵), quotes
    std::string ev = R"({"ev":"tracks","playlists":[{"title":"Mix A"},{"title":"B \"x\""}],"tracks":[{"p":0,"title":"A \"q\" čš","user":"Flume","duration":30000},)"
                     R"({"p":1,"title":"Note 🎵","user":"X\\Y","duration":215500.5}]})";
    auto v = ScParseTracksEvent(ev);
    CHECK(v.size() == 2);
    CHECK(v[0].p == 0 && v[1].p == 1);
    auto titles = ScParsePlaylistTitles(ev);
    CHECK(titles.size() == 2 && titles[0] == "Mix A" && titles[1] == "B \"x\"");
    CHECK(v[0].title == "A \"q\" \xC4\x8D\xC5\xA1");   // "A "q" čš"
    CHECK(v[0].user == "Flume" && v[0].durationMs == 30000);
    CHECK(v[1].title == "Note \xF0\x9F\x8E\xB5");        // musical note emoji
    CHECK(v[1].user == "X\\Y" && v[1].durationMs > 215500 && v[1].durationMs < 215501);
    CHECK(ScParseTracksEvent("{\"ev\":\"play\"}").empty());
    CHECK(ScParseTracksEvent(R"({"ev":"tracks","tracks":[{"p":2147483647,"title":"A","user":"u","duration":1}]})").empty()); // bogus index
    auto artwork = ScParseTracksEvent(R"({"ev":"tracks","tracks":[{"p":0,"title":"A","user":"u","duration":1,"artwork":"https://i1.sndcdn.com/art.jpg"},{"p":0,"title":"B","user":"u","duration":2}]})");
    CHECK(artwork.size() == 2 && artwork[0].artwork == "https://i1.sndcdn.com/art.jpg" && artwork[1].artwork.empty());
    auto laterArtwork = ScParseTracksEvent(R"({"tracks":[{"p":0,"title":"A","user":"u","duration":1},{"p":0,"title":"B","user":"u","duration":2,"artwork":"https://i1.sndcdn.com/b.jpg"}]})");
    CHECK(laterArtwork.size() == 2 && laterArtwork[0].artwork.empty() && laterArtwork[1].artwork == "https://i1.sndcdn.com/b.jpg");

    // silent WEM: header 68 bytes + frames*4, RIFF size consistent
    auto w = ScMakeSilentWem(2000.0, 8000);       // 2 s -> 16000 frames -> 64000 bytes
    CHECK(w.size() == 68 + 64000);
    CHECK(memcmp(w.data(), "RIFF", 4) == 0 && memcmp(&w[8], "WAVE", 4) == 0);
    uint32_t riff; memcpy(&riff, &w[4], 4); CHECK(riff == w.size() - 8);
    uint32_t data; memcpy(&data, &w[64], 4); CHECK(data == 64000);
    CHECK(memcmp(&w[60], "data", 4) == 0);

    CHECK(ScJsonEscape("a\"b\\c") == "a\\\"b\\\\c");
    CHECK(ScArtworkKey("hello") == "a430d84680aabd0b");

    // cache round trip keeps playlist index, playlist titles, durations
    strcpy(g_gameDir, "..\\obj\\cachetest");
    CreateDirectoryA("..\\obj\\cachetest", nullptr);
    CreateDirectoryA("..\\obj\\cachetest\\sd_music", nullptr);
    g_scUrls = { "https://soundcloud.com/a/sets/x", "https://soundcloud.com/b" };
    g_scPlaylistTitles = titles;
    ScSaveCache(v);
    g_scPlaylistTitles.clear();
    auto back = ScLoadCache();
    CHECK(back.size() == 2 && back[1].p == 1 && back[1].title == v[1].title && back[1].durationMs > 215499 && back[1].durationMs < 215502);
    CHECK(g_scPlaylistTitles.size() == 2 && g_scPlaylistTitles[1] == "B \"x\"");
    ScSaveCache(artwork);
    auto artBack = ScLoadCache();
    CHECK(artBack.size() == 2 && artBack[0].artwork == artwork[0].artwork && artBack[1].artwork.empty());
    FILE* oldCache = fopen(ScCachePath().c_str(), "wb");
    CHECK(oldCache != nullptr);
    fprintf(oldCache, "%s\nT\t0\t123\tArtist\tOld track\n", ScJoinUrls().c_str());
    fclose(oldCache);
    auto oldBack = ScLoadCache();
    CHECK(oldBack.size() == 1 && oldBack[0].title == "Old track" && oldBack[0].artwork.empty());
    FILE* badCache = fopen(ScCachePath().c_str(), "wb");
    fprintf(badCache, "%s\nP\t-1\tx\nT\t2147483647\t1\tu\tt\nT\t0\t123\tArtist\tGood\n", ScJoinUrls().c_str());
    fclose(badCache);
    auto badBack = ScLoadCache();                  // damaged rows are skipped, not sized into vectors
    CHECK(badBack.size() == 1 && badBack[0].title == "Good");
    g_scUrls = { "https://soundcloud.com/other" };
    CHECK(ScLoadCache().empty()); // different playlists: cache ignored

    // engine cap: 142 custom tracks shared by local files and SoundCloud
    std::vector<ScMeta> twenty(20, v[0]);
    CHECK(ScCapTracks(130, twenty) == 8 && twenty.size() == 12);
    std::vector<ScMeta> five(5, v[0]);
    CHECK(ScCapTracks(0, five) == 0 && five.size() == 5);
    std::vector<ScMeta> some(3, v[0]);
    CHECK(ScCapTracks(150, some) == 3 && some.empty());
    // status file body: one line per link, previews and failures called out
    g_scUrls = { "https://soundcloud.com/a/sets/x", "https://soundcloud.com/b", "https://soundcloud.com/c" };
    std::vector<std::string> st = { "Mix A", "B" };
    std::vector<ScMeta> sm(3);
    sm[0].p = 0; sm[0].title = "t1"; sm[0].durationMs = 200000;
    sm[1].p = 1; sm[1].title = "t2"; sm[1].durationMs = 30000;
    sm[2].p = 1; sm[2].title = "";   sm[2].durationMs = 0;      // unavailable track
    std::string body = ScStatusText(st, sm);
    CHECK(body == "Mix A: 1 track\n"
                  "B: 1 track, 1 plays as a 30 s preview. Sign in to hear Go+ tracks in full: add a line signin to soundcloud.txt and restart the game\n"
                  "https://soundcloud.com/c: could not load. Check that the link is public and opens in a browser.\n");

    // Gain follows the game's RTPC curve points (values worked out by hand from the bank, not from the code).
    auto same = [](double a, double b) { return fabs(a - b) < 1e-5; };
    CHECK(same(ScEffectiveGain(100, 75.0f, 100.0f), SC_BASE_GAIN));                // both curves at 0 dB
    CHECK(same(ScEffectiveGain(100, 100.0f, 100.0f), SC_BASE_GAIN * 1.292));       // Walkman max = +2.2 dB
    CHECK(same(ScEffectiveGain(100, 37.5f, 100.0f), SC_BASE_GAIN * 0.376310));     // Exp1: 0.5^1.41
    CHECK(same(ScEffectiveGain(100, 75.0f, 50.0f), SC_BASE_GAIN * 0.707107));      // Sine: sin(pi/4)
    CHECK(same(ScEffectiveGain(100, 100.0f, 17.0f), 0.021239));                    // Master 17 / Walkman 100
    CHECK(same(ScEffectiveGain(200, 75.0f, 100.0f), SC_BASE_GAIN * 2.0));          // volume=200 = +6 dB
    CHECK(same(ScEffectiveGain(100, 0.0f, 100.0f), 0.0) && same(ScEffectiveGain(100, -5.0f, 100.0f), 0.0));
    CHECK(same(ScEffectiveGain(100, 75.0f, 0.0f), 0.0));
    CHECK(same(ScEffectiveGain(100, 150.0f, 150.0f), SC_BASE_GAIN * 1.292 * 1.292));
    CHECK(ScEffectiveGain(100000, 100.0f, 100.0f) <= 1.0);                   // never above full scale
    CHECK(g_scVolume == 100);

    // first launch: a missing soundcloud.txt is created with instructions and no links
    strcpy(g_gameDir, "..\\obj\\cfgtest");
    CreateDirectoryA("..\\obj\\cfgtest", nullptr);
    CreateDirectoryA("..\\obj\\cfgtest\\sd_music", nullptr);
    remove("..\\obj\\cfgtest\\sd_music\\soundcloud.txt");
    g_scUrls.clear();
    ScLoadConfig();
    CHECK(g_scUrls.empty());
    FILE* tf = fopen("..\\obj\\cfgtest\\sd_music\\soundcloud.txt", "rb");
    CHECK(tf != nullptr);
    char head[64] = {}; fread(head, 1, 63, tf); fclose(tf);
    CHECK(strncmp(head, "# SoundCloud links", 18) == 0);

    // review fixes: link clean-up and duplicate links
    CHECK(ScNormalizeUrl("https://soundcloud.com/a/sets/b?si=x") == "https://soundcloud.com/a/sets/b");
    CHECK(ScNormalizeUrl("https://M.SoundCloud.com/a/ # my note") == "https://soundcloud.com/a");
    CHECK(ScNormalizeUrl("soundcloud.com/a/sets/b/s-XyZ") == "https://soundcloud.com/a/sets/b/s-XyZ");
    CHECK(ScNormalizeUrl("https://on.soundcloud.com/Ab12") == "https://on.soundcloud.com/Ab12");
    CHECK(ScNormalizeUrl("https://example.com/a").empty() && ScNormalizeUrl("https://soundcloud.com").empty());
    FILE* cf = fopen("..\\obj\\cfgtest\\sd_music\\soundcloud.txt", "wb");
    fputs("https://soundcloud.com/a/sets/b?si=1\nhttps://soundcloud.com/a/sets/b?si=2\nhttps://example.com/x\n  SignIn \n", cf); fclose(cf);
    g_scUrls.clear(); ScLoadConfig();
    CHECK(g_scUrls.size() == 1 && g_scUrls[0] == "https://soundcloud.com/a/sets/b");
    CHECK(g_scSignIn);                              // "signin" line opens the sign-in window, it is not a link

    // review fix: a playlist that changed since the cache still plays the track the Walkman shows
    g_scMeta.clear(); g_scFresh.clear();
    ScMeta a; a.p = 0; a.index = 0; a.title = "A"; a.user = "u";
    ScMeta b = a; b.index = 1; b.title = "B";
    g_scMeta = { a, b };
    CHECK(ScRemapIndex(0, 1) == 1);                 // no refresh: unchanged
    ScMeta nb = b; nb.index = 2;                    // a track was inserted before B on SoundCloud
    g_scFresh = { a, ScMeta{}, nb };
    CHECK(ScRemapIndex(0, 1) == 2 && ScRemapIndex(0, 0) == 0);
    CHECK(ScCurrentArtwork(0, 1, "cached") == "");
    g_scFresh[2].artwork = "https://i1.sndcdn.com/new.jpg";
    CHECK(ScCurrentArtwork(0, 1, "cached") == "https://i1.sndcdn.com/new.jpg");
    CHECK(ScCurrentArtwork(0, 5, "cached") == "cached");

    // a local sd_music track after a SoundCloud one: SoundCloud stops and the monitor may not resume it
    g_scConnected = true; g_scCurrentIndex = 3; g_scPlaying = true;
    ScStop();
    CHECK(g_scCurrentIndex == -1 && !g_scPlaying);
    ScResume();
    CHECK(!g_scPlaying);
    g_scConnected = false;

    // first launch waits for the track list: one bad link must not end the wait, a missing WebView2 must
    g_scFetchDone = false;
    ScHandleLine(R"({"ev":"error","msg":"could not load playlist 0"})");
    ScHandleLine(R"({"ev":"error","msg":"widget error"})");
    CHECK(!g_scFetchDone);
    ScHandleLine(R"({"ev":"error","msg":"webview2 init failed"})");
    CHECK(g_scFetchDone);

    printf("sc_bridge_test OK\n");
    return 0;
}
