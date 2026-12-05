// Minimal PNG encoder (8-bit RGBA). Uses zlib when available, otherwise
// falls back to uncompressed ("stored") deflate blocks.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/generator.hpp"

namespace spritegen {

// level: zlib compression level 0..9 (ignored without zlib).
std::vector<uint8_t> encode_png(const Image& img, int level = 6);

// Returns false on I/O error.
bool write_png(const std::string& path, const Image& img, int level = 6);

bool png_has_zlib();

}  // namespace spritegen
