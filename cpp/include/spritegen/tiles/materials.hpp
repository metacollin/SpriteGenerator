// Tile generator: materials in full colour, tuned for 32-pixel tiles.
//
// Each material is a set of ramps (its inks) and a drawing function that
// turns a layout into a picture in those inks.
//
// Drawing is local, and the rules keep to a budget so that a tile can be
// drawn from what it knows of the world around it (see staged.hpp):
//
//   * What decides the ink of a pixel lies within kBaseReach pixels of it.
//     Crisp details are not smoothed afterwards and may look further:
//     kCrispReach pixels.
//   * An element stamped at an anchor draws inside its footprint only, and
//     whether it is drawn at all is decided by the layout under it.
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

constexpr int kBaseReach = 5;
constexpr int kCrispReach = 8;

// What a material's inks are built from: the world's palette (biome) and a
// seed that shifts the hues a little.
struct Tint {
    int biome = 0;
    uint64_t seed = 1;
};

// Where a material is drawn.
struct Where {
    // Nonzero where the material shows, on a grid of the layout's size; null:
    // everywhere. The ground is drawn in full either way. What stands on it
    // (tufts, flowers, glints) is drawn only where its foot is on the
    // material, and may then reach over the material's border.
    const Grid* cover = nullptr;
};

// top-down
Inks grass_inks(const Tint& t);
Canvas draw_grass(Layout& layout, const Where& where = {});
Inks dirt_inks(const Tint& t);
Canvas draw_dirt(Layout& layout, const Where& where = {});
Inks sand_inks(const Tint& t);
Canvas draw_sand(Layout& layout, const Where& where = {});
Inks water_inks(const Tint& t);
Canvas draw_water(Layout& layout, const Where& where = {});
Inks cobble_inks(const Tint& t);
Canvas draw_cobble(Layout& layout, const Where& where = {});
// The stones of the cobbles: which stone every pixel belongs to (no joints).
Stones cobble_pieces(Layout& layout);
Inks planks_inks(const Tint& t);
Canvas draw_planks(Layout& layout, const Where& where = {});

// side view
Inks brick_inks(const Tint& t);
Canvas draw_brick(Layout& layout, const Where& where = {});

struct Material {
    const char* name;
    Inks (*inks)(const Tint&);
    Canvas (*draw)(Layout&, const Where&);
    // For a material that is made of pieces and shows whole pieces only
    // (cobbles): the piece of every pixel. Null for the others.
    Stones (*pieces)(Layout&);
    // The material's lattice, if it has one (boards, bricks): the picture
    // repeats its structure every so many pixels, counted from the world's
    // origin. 1 for materials without a lattice.
    int period_x, period_y;
};

// All materials, and one by name ("grass", "dirt", "sand", "water", "cobble",
// "planks", "brick"); null if there is none of that name.
const std::vector<Material>& materials();
const Material* find_material(std::string_view name);

}  // namespace spritegen::tiles
