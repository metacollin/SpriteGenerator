// Basic image types shared by the generator, renderers and encoders.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace spritegen {

struct Color {
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
};

// Tightly packed 8-bit RGBA image (bytes R, G, B, A per pixel; as a
// little-endian uint32 that is 0xAABBGGRR).
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;

    void resize(int w, int h) {
        width = w;
        height = h;
        rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
    }
    uint8_t* pixel(int x, int y) { return rgba.data() + (static_cast<std::size_t>(y) * width + x) * 4; }
    const uint8_t* pixel(int x, int y) const {
        return rgba.data() + (static_cast<std::size_t>(y) * width + x) * 4;
    }
    uint32_t get(int x, int y) const;
    void set(int x, int y, uint32_t rgba32);
};

// A colour as 8-bit RGBA, rounded as Godot stores it (round(clamp(v) * 255)).
uint32_t pack_rgba8(const Color& c);

// Returns `src` scaled up by an integer factor (nearest neighbour).
Image upscale(const Image& src, int factor);

// Copies `src` into `dst` with its top-left corner at (x, y). Must fit.
void blit(Image& dst, const Image& src, int x, int y);

// Fast 64-bit hash of dimensions and pixels (not cryptographic).
uint64_t image_hash(const Image& img);

}  // namespace spritegen
