// Pixel-art magnification filters. All of them only copy source colours, so
// the palette (and transparency) is preserved exactly.
#pragma once

#include <string>

#include "spritegen/image.hpp"

namespace spritegen {

enum class Filter : uint8_t { Nearest, Epx, Scale3x, Mmpx, Hd };

const char* filter_name(Filter f);
bool parse_filter(const std::string& s, Filter& out);

// Scale2x / EPX (A. Mazzoleni's Scale2x rules, equivalent to Eric Johnston's
// EPX). dst becomes 2x the size of src.
void scale2x(const Image& src, Image& dst);
// Scale3x (A. Mazzoleni). dst becomes 3x the size of src.
void scale3x(const Image& src, Image& dst);
// MMPX 2x magnification, implemented from the rules published in
// M. McGuire and M. Gagiu, "MMPX Style-Preserving Pixel-Art Magnification",
// Journal of Computer Graphics Techniques 10(2), 2021.
void mmpx2x(const Image& src, Image& dst);

// Magnifies by `factor` with the filter. Filters that only exist at 2x (and
// 3x) are applied repeatedly; any remaining factor uses nearest neighbour:
//   epx:     2^a * 3^b via Scale2x/Scale3x
//   scale3x: same as epx
//   mmpx:    2^a via MMPX, then 3^b via Scale3x
// Out-of-image pixels count as transparent. Returns false for Filter::Hd,
// which is a renderer rather than an image filter.
bool upscale_filtered(const Image& src, Filter filter, int factor, Image& dst);

}  // namespace spritegen
