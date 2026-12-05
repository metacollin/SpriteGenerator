// Minimal PNG encoder (8-bit RGBA). Uses zlib when available, otherwise
// falls back to uncompressed ("stored") deflate blocks.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/image.hpp"

namespace spritegen {

// level: zlib compression level 0..9 (ignored without zlib).
std::vector<uint8_t> encode_png(const Image& img, int level = 6);

// Returns false on I/O error.
bool write_png(const std::string& path, const Image& img, int level = 6);

bool png_has_zlib();

// Animated PNG. Every frame must have the size of the first one; delays are
// delay_num / delay_den seconds; loops = 0 repeats forever.
struct ApngFrame {
    const Image* img;
    uint16_t delay_num;
    uint16_t delay_den;
};
std::vector<uint8_t> encode_apng(const std::vector<ApngFrame>& frames, int loops = 0, int level = 6);

// Writes bytes to a file; false on error or empty data.
bool write_file(const std::string& path, const std::vector<uint8_t>& data);

}  // namespace spritegen
