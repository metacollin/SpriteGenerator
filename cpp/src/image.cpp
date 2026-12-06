#include "spritegen/image.hpp"

#include <algorithm>

#include <cstring>

#include "spritegen/rng.hpp"

namespace spritegen {

uint32_t pack_rgba8(const Color& c) {
    const auto to8 = [](float v) {
        const double x = std::clamp(static_cast<double>(v), 0.0, 1.0);
        return static_cast<uint32_t>(x * 255.0 + 0.5);
    };
    return to8(c.r) | (to8(c.g) << 8) | (to8(c.b) << 16) | (to8(c.a) << 24);
}

uint32_t Image::get(int x, int y) const {
    uint32_t v;
    std::memcpy(&v, pixel(x, y), 4);
    return v;
}

void Image::set(int x, int y, uint32_t rgba32) { std::memcpy(pixel(x, y), &rgba32, 4); }

Image upscale(const Image& src, int factor) {
    if (factor <= 1) return src;
    Image out;
    out.resize(src.width * factor, src.height * factor);
    for (int y = 0; y < src.height; ++y) {
        uint8_t* row = out.pixel(0, y * factor);
        for (int x = 0; x < src.width; ++x) {
            const uint8_t* p = src.pixel(x, y);
            for (int k = 0; k < factor; ++k) std::memcpy(row + (x * factor + k) * 4, p, 4);
        }
        for (int k = 1; k < factor; ++k)
            std::memcpy(out.pixel(0, y * factor + k), row, static_cast<std::size_t>(out.width) * 4);
    }
    return out;
}

void blit(Image& dst, const Image& src, int x, int y) {
    for (int row = 0; row < src.height; ++row)
        std::memcpy(dst.pixel(x, y + row), src.pixel(0, row), static_cast<std::size_t>(src.width) * 4);
}

uint64_t image_hash(const Image& img) {
    uint64_t h = mix64((static_cast<uint64_t>(static_cast<uint32_t>(img.width)) << 32) |
                       static_cast<uint32_t>(img.height));
    const uint8_t* p = img.rgba.data();
    const std::size_t n = img.rgba.size();
    std::size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        std::memcpy(&w, p + i, 8);
        h = (h ^ w) * 0x9E3779B97F4A7C15ULL;
        h ^= h >> 29;
    }
    for (; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ULL;
    return mix64(h ^ n);
}

}  // namespace spritegen
