// Standalone verification for the album-art BC7 encode pipeline. Not part
// of the mod build, just a way to see what BuildCustomJacketBc7 actually
// produces without booting the game.
//
// Build (from repo root, in a "Developer Command Prompt for VS 2022" or
// after running vcvars64.bat):
//   cl /nologo /std:c++17 /EHsc /I vendor\single_header /I vendor\bc7enc16 ^
//      tools\jacket_dds_test.cpp vendor\bc7enc16\bc7enc16.c /Fe:jacket_dds_test.exe
//
// Run:
//   jacket_dds_test.exe cover.jpg out.dds
// Open out.dds in RenderDoc, GIMP (with the DDS plugin), or any other
// DDS-aware viewer and confirm it's a real, recognizable 512x320 image
// rather than a solid-color mess (which is what garbage BC7 blocks look
// like, see research/RESEARCH.md section 4's BC7 notes).

#include <cstdio>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"
#undef STB_IMAGE_RESIZE_IMPLEMENTATION
// jacket_bc7_core.h re-includes both headers for declarations only, the
// #undefs above stop the impl blocks from compiling twice in this TU
#include "../src/jacket_bc7_core.h"

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <input image> <output.dds>\n", argv[0]);
        return 1;
    }

    FILE* f = fopen(argv[1], "rb");
    if (!f) {
        fprintf(stderr, "can't open %s\n", argv[1]);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> fileData((size_t)sz);
    fread(fileData.data(), 1, fileData.size(), f);
    fclose(f);

    std::vector<uint8_t> bc7;
    uint32_t w = 0, h = 0;
    if (!EncodeImageBytesToBc7(fileData.data(), fileData.size(), bc7, w, h)) {
        fprintf(stderr, "decode/encode failed, is %s a real jpg/png?\n", argv[1]);
        return 1;
    }

    std::vector<uint8_t> dds;
    WrapBc7AsDds(bc7, dds);

    FILE* out = fopen(argv[2], "wb");
    if (!out) {
        fprintf(stderr, "can't write %s\n", argv[2]);
        return 1;
    }
    fwrite(dds.data(), 1, dds.size(), out);
    fclose(out);

    printf("wrote %s: %ux%u BC7, %zu bytes\n", argv[2], w, h, dds.size());
    return 0;
}
