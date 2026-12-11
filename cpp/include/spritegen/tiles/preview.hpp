// Tile generator: preview images and craft measures.
#pragma once

#include <cstdint>

#include "spritegen/image.hpp"
#include "spritegen/tiles/engine.hpp"

namespace spritegen::tiles {

// a material tiled n x n with pseudo-random variants (or one fixed variant)
Image swatch(const Ctx& c, const Palette& pal, int mat, int n, int fixed_variant, int frame);

// the 16 corner tiles of one layer over another, in a 4 x 4 block (tile b has
// the upper layer at the corners whose bits are set: 1 TL, 2 TR, 4 BL, 8 BR)
Image corner_sheet(TileSet& ts, int lo, int hi, uint32_t backdrop);

// share of pixels that touch none of their own colour (8 neighbours, wrapped)
double orphan_share(const Fill& f);

int count_colors(const Image& img);

}  // namespace spritegen::tiles
