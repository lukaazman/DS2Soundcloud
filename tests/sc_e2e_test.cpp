// End-to-end check of src/sc_bridge.inc against the real helper (no game needed):
// first-run fetch -> track list -> play track 0 -> pause. Needs network + WebView2.
// Usage: sc_e2e_test.exe <fakeGameDir> <url> [url2]   (fakeGameDir must contain Ds2ScHelper\DS2SoundCloud.dll)
#define SC_ALLOW_ANY_HOST
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdarg>
#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <algorithm>

static char g_gameDir[MAX_PATH] = ".";
static void Log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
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

int main(int argc, char** argv) {
    if (argc < 3) { printf("usage: sc_e2e_test <fakeGameDir> <url> [url2]\n"); return 2; }
    auto silence = ScMakeSilentWem(1000.0, 8000);
    if (!PlaySoundA((const char*)silence.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_LOOP | SND_NODEFAULT)) {
        printf("FAIL: could not create game audio session\n"); return 1;
    }
    strncpy(g_gameDir, argv[1], MAX_PATH - 1);
    char dir[MAX_PATH]; snprintf(dir, MAX_PATH, "%s\\sd_music", g_gameDir); CreateDirectoryA(dir, nullptr);
    char cfg[MAX_PATH]; snprintf(cfg, MAX_PATH, "%s\\sd_music\\soundcloud.txt", g_gameDir);
    FILE* f = fopen(cfg, "wb"); fprintf(f, "# test\n%s\n%s\nvolume=5\n", argv[2], argc > 3 ? argv[3] : ""); fclose(f);
    remove(ScCachePath().c_str()); // force the first-run path

    size_t n = ScAddTracks();
    printf("tracks added: %zu, g_tracks=%zu\n", n, g_tracks.size());
    if (n == 0) { printf("FAIL: no tracks\n"); return 1; }
    printf("first: \"%s\" by \"%s\" %.1fs wem=%zu bytes\n", g_tracks[0].title.c_str(), g_tracks[0].artist.c_str(),
           g_tracks[0].durationMs / 1000.0, g_tracks[0].wemBytes.size());

    for (auto& t : g_tracks)
        for (unsigned char c : t.title)
            if (c >= 0xF0) { printf("FAIL: 4-byte UTF-8 left in title \"%s\"\n", t.title.c_str()); return 1; }
    for (auto& t : g_tracks)
        if (t.title.find("Alone- Alan Walker") != std::string::npos) printf("normalized: \"%s\"\n", t.title.c_str());
    int lastP = g_tracks.back().scPlaylist;
    printf("groups: first=\"%s\" last=\"%s\" (p=%d) titles=%zu\n", g_tracks.front().artist.c_str(),
           g_tracks.back().artist.c_str(), lastP, g_scPlaylistTitles.size());
    if (argc > 3 && lastP != 1) { printf("FAIL: second playlist missing\n"); return 1; }
    if (g_scPlaylistTitles.empty() || g_scPlaylistTitles[0].empty()) { printf("FAIL: playlist titles missing\n"); return 1; } // oEmbed over HTTPS
    ScPlayTrack(lastP, 0);
    Sleep(6000);
    ScPause();
    Sleep(1500);
    ScResume();
    Sleep(3000);
    // switch back to the first playlist (full-length tracks), then position sync must seek
    ScPlayTrack(0, 1);
    Sleep(4000);
    ScWriteLine("{\"cmd\":\"sync\",\"pos\":60000}");
    Sleep(4000);
    printf("helper pos after sync: %d ms\n", (int)g_scHelperPos);
    if (g_scHelperPos < 58000) { printf("FAIL: sync did not seek\n"); return 1; }
    size_t artUrls = 0, cachedArt = 0;
    for (const auto& t : g_tracks) {
        if (t.scArtwork.empty()) continue;
        ++artUrls;
        std::string path = std::string(g_gameDir) + "\\sd_music\\.cache\\scart\\" + ScArtworkKey(t.scArtwork) + ".img";
        FILE* art = fopen(path.c_str(), "rb");
        if (art) {
            unsigned char header[2] = {};
            if (fread(header, 1, sizeof(header), art) == sizeof(header) &&
                ((header[0] == 0xff && header[1] == 0xd8) || (header[0] == 0x89 && header[1] == 'P')))
                ++cachedArt;
            fclose(art);
        }
    }
    printf("artwork: %zu urls, %zu cached images\n", artUrls, cachedArt);
    if (!artUrls || !cachedArt) { printf("FAIL: artwork not downloaded\n"); return 1; }
    printf("connected=%d playing=%d\n", (int)g_scConnected, (int)g_scPlaying);
    // closing the pipe must stop the helper (it runs in this process, as in the game)
    CloseHandle(g_scPipe);
    Sleep(3000);
    PlaySoundA(nullptr, nullptr, 0);
    printf("e2e done\n");
    return g_scConnected ? 1 : 0;
}
