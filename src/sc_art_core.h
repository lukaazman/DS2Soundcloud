#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include "stb_image.h"
#include "stb_image_resize2.h"

// Decode before handing pixels to the game's renderer; reject oversized images before allocation.
inline bool ScDecodeArtwork(const uint8_t* bytes, size_t count, std::vector<uint8_t>& out) {
    constexpr int side = 256;
    int w = 0, h = 0, channels = 0;
    out.clear();
    if (!bytes || count == 0 || count > 8 * 1024 * 1024 ||
        !stbi_info_from_memory(bytes, (int)count, &w, &h, &channels) ||
        w <= 0 || h <= 0 || w > 4096 || h > 4096 || (uint64_t)w * h > 16 * 1024 * 1024) return false;
    uint8_t* pixels = stbi_load_from_memory(bytes, (int)count, &w, &h, &channels, 4);
    if (!pixels) return false;
    int dw = w >= h ? side : (int)((int64_t)w * side / h);
    int dh = h >= w ? side : (int)((int64_t)h * side / w);
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    std::vector<uint8_t> scaled((size_t)dw * dh * 4);
    stbir_resize_uint8_srgb(pixels, w, h, 0, scaled.data(), dw, dh, 0, STBIR_RGBA);
    stbi_image_free(pixels);
    out.assign((size_t)side * side * 4, 0);
    int x = (side - dw) / 2, y = (side - dh) / 2;
    for (int row = 0; row < dh; row++)
        memcpy(out.data() + ((size_t)(y + row) * side + x) * 4, scaled.data() + (size_t)row * dw * 4, (size_t)dw * 4);
    return true;
}
