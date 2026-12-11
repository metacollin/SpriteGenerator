// Tile generator: materials in full colour, tuned for 32-pixel tiles.
//
// Each material is a set of ramps (its inks) and a drawing function that
// turns a layout into a picture in those inks.
#pragma once

#include <cstdint>

#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

// What a material's inks are built from: the world's palette (biome) and a
// seed that shifts the hues a little.
struct Tint {
    int biome = 0;
    uint64_t seed = 1;
};

// top-down
Inks grass_inks(const Tint& t);
Canvas draw_grass(Layout& layout);
Inks cobble_inks(const Tint& t);
Canvas draw_cobble(Layout& layout);
Inks water_inks(const Tint& t);
Canvas draw_water(Layout& layout);

// side view
Inks brick_inks(const Tint& t);
Canvas draw_brick(Layout& layout);  // the layout's size must be a multiple of 16

}  // namespace spritegen::tiles
