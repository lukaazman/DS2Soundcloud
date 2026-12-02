#include <cstdio>
#include <cstring>
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/single_header/stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../vendor/single_header/stb_image_resize2.h"
#undef STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../src/sc_art_core.h"

int main(int argc, char** argv) {
    // Two pixels, red then green; the 24-bit BMP scanline has two padding bytes.
    const uint8_t bmp[] = {
        0x42,0x4d,62,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,
        2,0,0,0,1,0,0,0,1,0,24,0,0,0,0,0,8,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,255,0,255,0,0,0
    };
    std::vector<uint8_t> pixels;
    if (!ScDecodeArtwork(bmp, sizeof(bmp), pixels) || pixels.size() != 256 * 256 * 4 ||
        pixels[3] != 0 || pixels[(128 * 256 + 16) * 4] < 200 ||
        pixels[(128 * 256 + 240) * 4 + 1] < 200 ||
        ScDecodeArtwork(bmp, 8, pixels) || !pixels.empty()) return 1;
    if (argc > 1) {
        FILE* file = fopen(argv[1], "rb");
        if (!file) return 1;
        fseek(file, 0, SEEK_END); long size = ftell(file); rewind(file);
        if (size <= 0 || size > 8 * 1024 * 1024) { fclose(file); return 1; }
        std::vector<uint8_t> bytes((size_t)size);
        size_t read = fread(bytes.data(), 1, bytes.size(), file); fclose(file);
        if (read != bytes.size() || !ScDecodeArtwork(bytes.data(), bytes.size(), pixels) || pixels.size() != 256 * 256 * 4) return 1;
    }
    puts("SC ARTWORK DECODE OK");
    return 0;
}
