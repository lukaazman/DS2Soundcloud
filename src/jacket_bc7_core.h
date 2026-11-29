#pragma once
// Shared between ds2_musicplayer.cpp and tools/jacket_dds_test.cpp. Keep
// this free of anything game-specific (no windows.h beyond what stb/bc7enc
// already need, no CustomTrack) so the standalone test tool can pull it in
// without dragging in the rest of the mod.
//
// The consuming .cpp is responsible for #define STB_IMAGE_IMPLEMENTATION /
// STB_IMAGE_RESIZE_IMPLEMENTATION before its own first include of those
// headers, same as this project already does for dr_mp3/dr_flac/dr_wav.

#include <cstdint>
#include <cstring>
#include <vector>

#include "stb_image.h"
#include "stb_image_resize2.h"
#include "bc7enc16.h"
#include "dds_defs.h"

// matches the in-game music jacket dst format (BC7_UNORM_SRGB, 1 mip),
// confirmed against research/RESEARCH.md's own runtime UITexture dumps.
static const int JACKET_W = 512;
static const int JACKET_H = 320;

inline void Bc7encInitOnce() {
    static bool done = false;
    if (!done) { bc7enc16_compress_block_init(); done = true; }
}

// letterboxes (or pillarboxes) src into a JACKET_W x JACKET_H canvas,
// centered, black bars on whichever axis doesn't fill. album covers are
// almost always square, stretching them to a 512x320 dst would distort
// them, so we scale-to-fit instead.
inline void LetterboxRgba(const uint8_t* src, int sw, int sh, std::vector<uint8_t>& canvas) {
    canvas.assign((size_t)JACKET_W * JACKET_H * 4, 0);

    double scaleW = (double)JACKET_W / sw;
    double scaleH = (double)JACKET_H / sh;
    double scale = scaleW < scaleH ? scaleW : scaleH;
    int dw = (int)(sw * scale + 0.5);
    int dh = (int)(sh * scale + 0.5);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    if (dw > JACKET_W) dw = JACKET_W;
    if (dh > JACKET_H) dh = JACKET_H;

    std::vector<uint8_t> scaled((size_t)dw * dh * 4);
    stbir_resize_uint8_srgb(src, sw, sh, 0, scaled.data(), dw, dh, 0, STBIR_RGBA);

    int ox = (JACKET_W - dw) / 2;
    int oy = (JACKET_H - dh) / 2;
    for (int y = 0; y < dh; y++) {
        memcpy(&canvas[((size_t)(oy + y) * JACKET_W + ox) * 4],
               &scaled[(size_t)y * dw * 4], (size_t)dw * 4);
    }
}

// BC7-encodes a JACKET_W x JACKET_H RGBA canvas into raw BC7_UNORM_SRGB
// blocks, 4x4 texels each, 16 bytes/block, row-major.
inline void EncodeCanvasToBc7(const std::vector<uint8_t>& canvas, std::vector<uint8_t>& outBc7) {
    Bc7encInitOnce();
    bc7enc16_compress_block_params params;
    bc7enc16_compress_block_params_init(&params);

    const int blocksX = JACKET_W / 4;
    const int blocksY = JACKET_H / 4;
    outBc7.resize((size_t)blocksX * blocksY * 16);

    uint8_t block[4 * 4 * 4];
    for (int by = 0; by < blocksY; by++) {
        for (int bx = 0; bx < blocksX; bx++) {
            for (int py = 0; py < 4; py++) {
                const uint8_t* row = &canvas[(((size_t)(by * 4 + py)) * JACKET_W + bx * 4) * 4];
                memcpy(&block[py * 16], row, 16);
            }
            bc7enc16_compress_block(&outBc7[((size_t)by * blocksX + bx) * 16], block, &params);
        }
    }
}

// full pipeline: raw image file bytes (jpg/png, whatever stb_image handles)
// in memory -> BC7 blocks at JACKET_W x JACKET_H. outW/outH are always
// JACKET_W/JACKET_H on success. false on decode failure.
inline bool EncodeImageBytesToBc7(const uint8_t* fileData, size_t fileSize,
                                   std::vector<uint8_t>& outBc7, uint32_t& outW, uint32_t& outH) {
    int w = 0, h = 0, comp = 0;
    uint8_t* rgba = stbi_load_from_memory(fileData, (int)fileSize, &w, &h, &comp, 4);
    if (!rgba) return false;

    std::vector<uint8_t> canvas;
    LetterboxRgba(rgba, w, h, canvas);
    stbi_image_free(rgba);

    EncodeCanvasToBc7(canvas, outBc7);
    outW = JACKET_W;
    outH = JACKET_H;
    return true;
}

// wraps JACKET_W x JACKET_H BC7 blocks in a valid DDS container (legacy
// header + DX10 extension, DXGI_FORMAT_BC7_UNORM_SRGB) so the result can be
// opened in RenderDoc, GIMP with the DDS plugin, or any other DDS-aware
// viewer without needing the game running at all.
inline void WrapBc7AsDds(const std::vector<uint8_t>& bc7, std::vector<uint8_t>& outDds) {
    DDSURFACEDESC2 header = {};
    header.dwSize = sizeof(DDSURFACEDESC2);
    header.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | DDSD_LINEARSIZE;
    header.dwHeight = JACKET_H;
    header.dwWidth = JACKET_W;
    header.dwLinearSize = (uint32_t)bc7.size();
    header.ddpfPixelFormat.dwSize = sizeof(DDPIXELFORMAT);
    header.ddpfPixelFormat.dwFlags = DDPF_FOURCC;
    header.ddpfPixelFormat.dwFourCC = PIXEL_FMT_FOURCC('D', 'X', '1', '0');
    header.ddsCaps.dwCaps = DDSCAPS_TEXTURE;

    DDS_HEADER_DXT10 dx10 = {};
    dx10.dxgiFormat = DXGI_FORMAT_BC7_UNORM_SRGB;
    dx10.resourceDimension = D3D10_RESOURCE_DIMENSION_TEXTURE2D;
    dx10.arraySize = 1;

    outDds.clear();
    outDds.reserve(4 + sizeof(header) + sizeof(dx10) + bc7.size());
    const uint32_t magic = cDDSFileSignature;
    outDds.insert(outDds.end(), (const uint8_t*)&magic, (const uint8_t*)&magic + 4);
    outDds.insert(outDds.end(), (const uint8_t*)&header, (const uint8_t*)&header + sizeof(header));
    outDds.insert(outDds.end(), (const uint8_t*)&dx10, (const uint8_t*)&dx10 + sizeof(dx10));
    outDds.insert(outDds.end(), bc7.begin(), bc7.end());
}
