#include <cstdio>
#include <cstring>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG // artwork comes from the network: no rarely used decoders
#define STBI_ONLY_PNG
#include "../vendor/single_header/stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../vendor/single_header/stb_image_resize2.h"
#undef STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../src/sc_art_core.h"

int main(int argc, char** argv) {
    // Two pixels, red then green, as a PNG (the decoder only accepts JPEG and PNG).
    const uint8_t png[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
        0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00, 0x00, 0x7b, 0x40, 0xe8, 0xdd, 0x00, 0x00, 0x00,
        0x0f, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xc0, 0xf0, 0x9f, 0x01, 0x00, 0x07, 0xff,
        0x01, 0xff, 0x01, 0x7f, 0x89, 0xa7, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82
    };
    std::vector<uint8_t> pixels;
    if (!ScDecodeArtwork(png, sizeof(png), pixels) || pixels.size() != 256 * 256 * 4 ||
        pixels[3] != 0 || pixels[(128 * 256 + 16) * 4] < 200 ||
        pixels[(128 * 256 + 240) * 4 + 1] < 200 ||
        ScDecodeArtwork(png, 8, pixels) || !pixels.empty()) return 1;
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
