// SoundCloud cover art in the Walkman: each SoundCloud row gets a private jacket texture built from the
// cached artwork image (helper downloads it to sd_music\.cache\scart). Original rows keep their jackets.
// Engine addresses below belong to DS2.exe v1.10.89 only; InstallArtworkHook checks the executable first.

#include "sc_art_core.h"

static bool ArtReadable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (uintptr_t)p + n <= (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
}

// Builds a 256x256 RGBA UITexture through the engine's own image path and registers it with the
// streaming system. Returns the streaming reference the jacket binding expects.
// shortcut: resources are retained for this game session, upgrade to eviction if track counts grow beyond the existing cap.
static void* ArtCreateJacket(const uint8_t* pixels) {
    __try {
        auto base = g_gameBase;
        void* graphics = *(void**)(base + 0x623fbd0);
        void* streaming = *(void**)(base + 0x6266938);
        if (!graphics || !streaming) return nullptr;
        struct ImageDesc { uint32_t width, height, format; } desc{256, 256, 0x0c};
        void* gpu = nullptr;
        using CreateGpu = void (*)(void*, void**, ImageDesc*, int, int, int, int, int, int);
        ((CreateGpu)(*(void***)graphics)[2])(graphics, &gpu, &desc, 0, 0x89, 1, 0, 0, 1);
        if (!gpu) return nullptr;
        ((void (*)(void*, uint64_t, const uint8_t*, uint32_t, uint32_t))(base + 0x20df2b0))(gpu, 0, pixels, 256 * 4, 0x0c);
        auto alloc = (void* (*)(void*))(base + 0x103de0);
        void* texture = alloc((void*)(base + 0x5e1f780));
        if (!texture) return nullptr;
        memset(texture, 0, 0x70);
        ((void (*)(void*, void*))(base + 0x24e5b20))((void*)(base + 0x5e1f780), texture);
        uint32_t origin[2] = {};
        ((void (*)(void*, void*, uint32_t*))(base + 0x24e5bf0))(texture, gpu, origin);
        void* ui = alloc((void*)(base + 0x6065810));
        if (!ui) return nullptr;
        ((void* (*)(void*, void*))(base + 0x270d680))(ui, texture);
        InterlockedIncrement((volatile LONG*)((uint8_t*)ui + 8));
        uint64_t uuid[2] = {};
        ((void* (*)(void*))(base + 0x2070190))(uuid);
        memcpy((uint8_t*)ui + 0x10, uuid, sizeof(uuid));
        void* reference = nullptr;
        using Register = void (*)(void*, void**, void*, int);
        ((Register)(*(void***)streaming)[4])(streaming, &reference, ui, 9);
        return reference;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("[COVER] private jacket creation failed with exception\n");
        return nullptr;
    }
}

// One jacket per artwork URL, created on first use; retried every 5 s while the image is not cached yet.
static void** ArtJacketFor(const CustomTrack& track) {
    std::string artwork = ScCurrentArtwork(track.scPlaylist, track.scIndex, track.scArtwork);
    if (artwork.empty()) return nullptr;
    static std::mutex lock;
    struct Entry { void* ref = nullptr; ULONGLONG retry = 0; };
    static std::unordered_map<std::string, Entry> refs;
    std::lock_guard<std::mutex> guard(lock);
    auto& entry = refs[artwork];
    if (entry.ref) return &entry.ref;
    ULONGLONG now = GetTickCount64();
    if (now < entry.retry) return nullptr;
    entry.retry = now + 5000;
    std::string path = std::string(g_gameDir) + "\\sd_music\\.cache\\scart\\" + ScArtworkKey(artwork) + ".img";
    FILE* file = fopen(path.c_str(), "rb");
    if (!file) return nullptr;
    fseek(file, 0, SEEK_END); long size = ftell(file); rewind(file);
    if (size <= 0 || size > 8 * 1024 * 1024) { fclose(file); return nullptr; }
    std::vector<uint8_t> bytes((size_t)size), pixels;
    size_t read = fread(bytes.data(), 1, bytes.size(), file); fclose(file);
    if (read != bytes.size() || !ScDecodeArtwork(bytes.data(), bytes.size(), pixels)) return nullptr;
    void* ref = ArtCreateJacket(pixels.data());
    Log("[COVER] private jacket %s: %s\n", ScArtworkKey(artwork).c_str(), ref ? "created" : "failed");
    if (!ref) return nullptr;
    entry.ref = ref;
    return &entry.ref;
}

// The list rows and the now-playing panel both bind track+0x50 through this function (property 0x7161cf16).
using ArtBindFn = uint8_t (*)(void*, void*, uint32_t*, void**);
static ArtBindFn g_artOriginalBind = nullptr;

static uint8_t ArtBindHook(void* context, void* node, uint32_t* property, void** jacket) {
    if (ArtReadable(property, sizeof(*property)) && *property == 0x7161cf16) {
        for (const auto& track : g_tracks) {
            if (track.scIndex >= 0 && track.pTrackResource && jacket == (void**)((uint8_t*)track.pTrackResource + 0x50)) {
                if (void** replacement = ArtJacketFor(track)) jacket = replacement;
                break;
            }
        }
    }
    return g_artOriginalBind(context, node, property, jacket);
}

static void InstallArtworkHook() {
    if (g_artOriginalBind) return;
    bool hasSoundCloud = false;
    for (const auto& track : g_tracks) if (track.scIndex >= 0) { hasSoundCloud = true; break; }
    if (!hasSoundCloud) return;
    auto* dos = (const IMAGE_DOS_HEADER*)g_gameBase;
    if (!ArtReadable(dos, sizeof(*dos)) || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x1000) return;
    auto* nt = (const IMAGE_NT_HEADERS64*)(g_gameBase + dos->e_lfanew);
    if (!ArtReadable(nt, sizeof(*nt)) || nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != 0x6a3dae46 ||
        nt->OptionalHeader.SizeOfImage != 0xb292000 || nt->OptionalHeader.CheckSum != 0x706d114) {
        Log("[COVER] artwork disabled: unsupported executable\n");
        return;
    }
    const uint8_t expected[] = {0x48, 0x89, 0x6c, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20};
    auto* address = (uint8_t*)(g_gameBase + 0x1489cd0);
    if (!ArtReadable(address, sizeof(expected)) || memcmp(address, expected, sizeof(expected)) != 0) {
        Log("[COVER] artwork disabled: unexpected code at the binding function\n");
        return;
    }
    g_artOriginalBind = (ArtBindFn)InstallHookMH(address, (void*)ArtBindHook, "artwork binding");
}
