// Tile generator: preview images and craft measures.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/engine.hpp"

namespace spritegen::tiles {

// ------------------------------------------------------ labelled sheets --
//
// A built-in 5 x 7 pixel font (ASCII), so that previews need no other tool.
// Glyphs are 5 * scale wide and advance by 6 * scale.
void draw_text(Image& img, int x, int y, std::string_view text, uint32_t colour, int scale = 1);
int text_width(std::string_view text, int scale = 1);

void fill_rect(Image& img, int x, int y, int w, int h, uint32_t colour);

// One picture of a sheet with the lines of text under it.
struct SheetItem {
    Image image;
    std::vector<std::string> caption;
    int zoom = 0;  // 0: the sheet's zoom
};

struct SheetOptions {
    int columns = 4;
    int zoom = 2;          // pictures are enlarged by this factor (nearest neighbour)
    int text_scale = 2;
    int gap = 12;
    uint32_t background = 0xFF2A2320u;
    uint32_t text = 0xFFE6E0DCu;
    uint32_t dim_text = 0xFFA89C96u;  // caption lines after the first
};

// Lays the items out in rows under a title.
Image make_sheet(std::string_view title, const std::vector<SheetItem>& items, const SheetOptions& o = {});

// `tile` repeated nx x ny times
Image repeat(const Image& tile, int nx, int ny);

// a material tiled n x n with pseudo-random variants (or one fixed variant)
Image swatch(const Ctx& c, const Palette& pal, int mat, int n, int fixed_variant, int frame);

// the 16 corner tiles of one layer over another, in a 4 x 4 block (tile b has
// the upper layer at the corners whose bits are set: 1 TL, 2 TR, 4 BL, 8 BR)
Image corner_sheet(TileSet& ts, int lo, int hi, uint32_t backdrop);

// share of pixels that touch none of their own colour (8 neighbours, wrapped)
double orphan_share(const Fill& f);

int count_colors(const Image& img);

}  // namespace spritegen::tiles
