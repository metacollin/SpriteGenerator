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
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

constexpr int kBaseReach = 5;
constexpr int kCrispReach = 8;

// What a material's inks are built from: the world's palette (its biome: one
// of biomes(), counted from 0) and a seed that shifts the hues a little.
struct Tint {
    int biome = 0;
    uint64_t seed = 1;
};

// A palette that a world can be painted in. The first two are the worlds
// whose colours were chosen one by one. Each of the others is one of those
// two with its colours turned, stuff by stuff: all that is grass goes one
// way, all that is stone another, and some stuffs are left as they are (the
// wool of the rugs, the glow of the lava). What is drawn stays the same,
// stone for stone and blade for blade: a tile of one biome can be told from
// the same tile of another by its colours alone. A biome has its own habits
// too: how much there is of each kind of small thing (see details.hpp).
struct Biome {
    const char* name;  // "temperate", "pine coast", "autumn" ...
    const char* note;  // a line about it
    int world;         // which of the two worlds it is painted over: 0 or 1
    // a sky to go with it in side view: its colour high up, and low down
    uint32_t sky_high, sky_low;
};
const std::vector<Biome>& biomes();
// The number of the biome of that name; -1 if there is none.
int find_biome(std::string_view name);
// A number beyond the list counts as the nearest in it.
const Biome& biome_of(const Tint& t);

// Where a material is drawn.
struct Where {
    // Nonzero where the material shows, on a grid of the layout's size; null:
    // everywhere. The ground is drawn in full either way. What stands on it
    // (tufts, flowers, glints) is drawn only where its foot is on the
    // material, and may then reach over the material's border. A built
    // thing may dress its edges: the band of a rug, the ridge of a roof.
    const Grid* cover = nullptr;
    // Side view: nonzero where there is open air, on a grid of the layout's
    // size; null: nowhere. A material dresses what faces the air: turf on
    // top of the soil, lit ledges, dark undersides.
    const Grid* air = nullptr;
    // For a material that moves: the frame of its loop, from 0 to
    // Material::frames - 1.
    int frame = 0;
    // For a material that comes in several designs (the carpet): which one.
    // Any number will do.
    uint64_t design = 0;
    // For a built material (cobbles, planks, brick, the wall): how the
    // weather has dealt with it. 0: as it was laid. 1: worn: moss in the
    // damp places, a crack here and there, boards gone grey. 2: left to
    // itself for years: moss over half of it, grass in the joints. (A level
    // beyond these counts as the nearest of them.)
    int weather = 0;
    // True where the material is drawn as the face of raised ground (see
    // Ground::cut in terrain.hpp): seen from the front, in its own shade. A
    // material that looks different then draws that (the hedge: its leaves,
    // darker and in fewer tones); to the others it is all one.
    bool front = false;
};

// top-down
Inks grass_inks(const Tint& t);
Canvas draw_grass(Layout& layout, const Where& where = {});
Inks dirt_inks(const Tint& t);
Canvas draw_dirt(Layout& layout, const Where& where = {});
Inks sand_inks(const Tint& t);
Canvas draw_sand(Layout& layout, const Where& where = {});
// Water moves in a loop of kWaterFrames frames: its ripples ride on a wave
// that travels down and to the right. water_phase gives the step of the loop
// (0 to kWaterFrames - 1) that the water at a pixel of the world is in; it
// repeats every 32 pixels sideways and every 16 down, so that a tile of water
// is in step with every other.
constexpr int kWaterFrames = 8;
int water_phase(int wx, int wy, int frame);
Inks water_inks(const Tint& t);  // ramps: 0 the water, 1 the light on its ripples, 2 foam, 3 the shallows
Canvas draw_water(Layout& layout, const Where& where = {});
Inks cobble_inks(const Tint& t);
Canvas draw_cobble(Layout& layout, const Where& where = {});
// The stones of the cobbles: which stone every pixel belongs to (no joints).
Stones cobble_pieces(Layout& layout);
Inks planks_inks(const Tint& t);
Canvas draw_planks(Layout& layout, const Where& where = {});
// Dry clay, shrunk into plates.
Inks cracked_inks(const Tint& t);
Canvas draw_cracked(Layout& layout, const Where& where = {});
// Lava glows in a loop of kLavaFrames frames: bright fronts travel through
// it in rings and spirals. lava_phase gives the step of the loop (0 to
// kLavaFrames - 1; the front passes at the last) that the lava at a pixel of
// the world is in; it repeats every 32 pixels each way.
constexpr int kLavaFrames = 8;
int lava_phase(int wx, int wy, int frame);
Inks lava_inks(const Tint& t);  // ramps: 0 the crust, 1 the glow, 2 crust in the light of the glow
Canvas draw_lava(Layout& layout, const Where& where = {});
// A roof of straw in courses; rule 30 frays the lower edge of each.
Inks thatch_inks(const Tint& t);
Canvas draw_thatch(Layout& layout, const Where& where = {});
// A woven rug: a field of diamonds, and a band of figures along the edge of
// where it shows. One-dimensional automata draw both (rule 90 and its kin).
// It comes in kCarpetDesigns designs (see Where::design); carpet_design says
// which automata draw one of them: "border: rule 150; field: code 420".
extern const int kCarpetDesigns;
std::string carpet_design(int design);
Inks carpet_inks(const Tint& t);  // ramps: 0 red, 1 yellow, 2 undyed wool, 3 blue, 4 green
Canvas draw_carpet(Layout& layout, const Where& where = {});

// The greens of trees, bushes and hedges. Ramps: 0 foliage in plain light,
// 1 in the sun, 2 in shade; 3 the boughs of pines, 4 their tips.
Inks foliage_inks(const Tint& t);
// The floor of a forest: old leaves on dark earth, moss in patches grown by
// the Coral rule, twigs, ferns, flecks of sun. Trees stand thick on it (see
// details.hpp).
Inks forest_inks(const Tint& t);
Canvas draw_forest(Layout& layout, const Where& where = {});
// The leaves of a hedge, in clumps of flat tones; the same leaves, darker,
// are its front (see Face::hedge in terrain.hpp).
Inks hedge_inks(const Tint& t);
Canvas draw_hedge(Layout& layout, const Where& where = {});

// side view
Inks air_inks(const Tint& t);  // one ramp without colour: transparent
Canvas draw_air(Layout& layout, const Where& where = {});
Inks soil_inks(const Tint& t);
Canvas draw_soil(Layout& layout, const Where& where = {});  // with turf where the air is above it
Inks deep_inks(const Tint& t);
Canvas draw_deep(Layout& layout, const Where& where = {});
Inks rock_inks(const Tint& t);
Canvas draw_rock(Layout& layout, const Where& where = {});
// The boulders of the rock: which boulder every pixel belongs to.
Stones rock_pieces(Layout& layout);
Inks brick_inks(const Tint& t);
Canvas draw_brick(Layout& layout, const Where& where = {});  // with a cornice where the air is above it
Inks wall_inks(const Tint& t);
Canvas draw_wall(Layout& layout, const Where& where = {});   // a brick wall in the background
Inks cavern_inks(const Tint& t);
Canvas draw_cavern(Layout& layout, const Where& where = {});  // the rock at the back of a cave, in the dark
Inks platform_inks(const Tint& t);
Canvas draw_platform(Layout& layout, const Where& where = {});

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
    // Some of its pixels have no colour: the air, the space under a platform.
    bool open = false;
    // How many frames its loop has: 1 if it does not move.
    int frames = 1;
};

// All materials, and one by name; null if there is none of that name.
// Top-down: "grass", "dirt", "sand", "water", "cobble", "planks", "cracked",
// "lava", "thatch", "carpet", "forest", "hedge".
// Side view: "air", "soil", "deep", "rock", "brick", "wall", "platform".
const std::vector<Material>& materials();
const Material* find_material(std::string_view name);

}  // namespace spritegen::tiles
