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

struct Style;  // style.hpp

// What a material's inks are built from: the world's palette (its biome), a
// seed that shifts the hues a little, and a style (see style.hpp), which
// moves the colours of every family of stuffs and says how the grounds and
// the things are drawn. A tint is small and cheap to copy.
struct Tint {
    // The number of a biome: 0 to 8 the built-in ones, in the order of
    // builtin_biomes(); beyond them those registered (see register_biome in
    // archetypes.hpp).
    int biome = 0;
    uint64_t seed = 1;
    // -1: the style of the seed; 0: the classic style; k >= 1: the style of
    // seed k (so that a map can keep a look while its seed lays it out anew);
    // k <= -2: a registered style, one mixed by hand (see register_style).
    int64_t style = -1;
};

// A palette that a world can be painted in. The first two are the worlds
// whose colours were chosen one by one. Each of the others is one of those
// two with its colours turned, stuff by stuff: all that is grass goes one
// way, all that is stone another, and some stuffs are left as they are (the
// wool of the rugs, the glow of the lava). What is drawn stays the same,
// stone for stone and blade for blade: a tile of one biome can be told from
// the same tile of another by its colours alone. A biome has its own habits
// too: how much there is of each kind of small thing (see details.hpp),
// whether snow lies on what stands, whether its lamps are lit. A biome is a
// record (see archetypes.hpp): the built-in ones are read from a text, and
// one can write one's own.
struct Biome {
    const char* name;  // "temperate", "pine coast", "autumn" ... (the strings live as long as the program)
    const char* note;  // a line about it
    int world;         // which of the two worlds it is painted over: 0 or 1
    // a sky to go with it in side view: its colour high up, and low down
    uint32_t sky_high, sky_low;
    bool snow = false;   // snow lies on roofs, walls, objects and poles (frost)
    bool lamps = false;  // windows, lamps and screens are lit, as at dusk (twilight)
};
// The nine built-in biomes, in their order: temperate, pine coast, autumn,
// frost, savanna, swamp, ashlands, twilight, lagoon. The list is made once.
const std::vector<Biome>& builtin_biomes();
// The number of the built-in biome of that name; -1 if there is none. (A
// biome of one's own is found by its record: see archetypes.hpp.)
int find_biome(std::string_view name);
// The biome of a tint, built-in or registered. A number beyond them counts
// as the nearest: below 0 the first, above the last the last registered.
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
    // For a material that comes in several designs (the carpet, the mosaic,
    // the glazed tiles, the shingles): which one. Any number will do (see
    // Material::designs).
    uint64_t design = 0;
    // For a built material (cobbles, planks, brick, the wall, the mosaic, the
    // glazed tiles, shingles, dressed stone): how the weather has dealt with
    // it. 0: as it was laid. 1: worn: moss in the damp places, a crack here
    // and there, boards gone grey. 2: left to itself for years: moss over
    // half of it, grass in the joints. (A level beyond these counts as the
    // nearest of them.)
    int weather = 0;
    // True where the material is drawn as the face of raised ground (see
    // Ground::cut in terrain.hpp): seen from the front, in its own shade. A
    // material that looks different then draws that (the hedge: its leaves,
    // darker and in fewer tones; dressed stone: its courses); to the others
    // it is all one.
    bool front = false;
    // The style of the tile set (see style.hpp): how large the cobbles are,
    // how many tufts the grass has... Null: the classic style.
    const Style* style = nullptr;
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
// (0 to kWaterFrames - 1) that the water at a pixel of the world is in, for
// tiles of T pixels; it repeats every T pixels sideways and every T / 2 down,
// so that a tile of water is in step with every other.
constexpr int kWaterFrames = 8;
int water_phase(int wx, int wy, int frame, int T = 32);
Inks water_inks(const Tint& t);  // ramps: 0 the water, 1 the light on its ripples, 2 foam, 3 the shallows
Canvas draw_water(Layout& layout, const Where& where = {});
Inks cobble_inks(const Tint& t);
Canvas draw_cobble(Layout& layout, const Where& where = {});
// The stones of the cobbles: which stone every pixel belongs to (no joints).
// Of the Where only the style counts: it says how large they are.
Stones cobble_pieces(Layout& layout, const Where& where = {});
Inks planks_inks(const Tint& t);
Canvas draw_planks(Layout& layout, const Where& where = {});
// Dry clay, shrunk into plates.
Inks cracked_inks(const Tint& t);
Canvas draw_cracked(Layout& layout, const Where& where = {});
// Lava glows in a loop of kLavaFrames frames: bright fronts travel through
// it in rings and spirals. lava_phase gives the step of the loop (0 to
// kLavaFrames - 1; the front passes at the last) that the lava at a pixel of
// the world is in, for tiles of T pixels; it repeats every T pixels each way.
constexpr int kLavaFrames = 8;
int lava_phase(int wx, int wy, int frame, int T = 32);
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

// A floor of small stones, two pixels to a stone, in panels a tile wide; each
// panel has a corner of the map in its middle, a line of dark stones around
// it, and a figure inside it that a sandpile draws: grains dropped on the
// middle of a table topple into a rosette, or the table holds the identity of
// its sandpile group, a quilt of squares. The grains left in a cell are the
// colour of its stone. It comes in kMosaicDesigns designs (see Where::design);
// mosaic_design says what one of them shows: "rosettes of 140 to 260 grains".
extern const int kMosaicDesigns;
std::string mosaic_design(int design);
Inks mosaic_inks(const Tint& t);  // ramps: 0 the bed, 1 marble, 2 black, 3 red, 4 ochre, 5 blue glass, 6 moss
Canvas draw_mosaic(Layout& layout, const Where& where = {});
// A floor of glazed tiles, two to a tile of the map each way. The figure on a
// tile is grown by a Life-like rule in which a cell lives by the parity of its
// neighbours (Replicator, B1357/S1357, and its kin on four neighbours), run
// for a few steps from a few cells: such a rule copies what it starts from
// in all directions, and what it has after three or six steps is an
// ornament with all the symmetries of the square. It comes in
// kGlazedDesigns designs; glazed_design says which rule draws one of them:
// "B13/S024V from a ring, 3 steps; chequered with plain clay".
extern const int kGlazedDesigns;
std::string glazed_design(int design);
Inks glazed_inks(const Tint& t);  // ramps: 0 the joints, 1 cream, 2 cobalt, 3 clay, 4 green, 5 ochre, 6 moss
Canvas draw_glazed(Layout& layout, const Where& where = {});
// A roof of shingles, in designs: split wood, slate, clay tiles, pantiles;
// on two of them some shingles are of another colour, as an automaton says
// (see materials_built.cpp).
extern const int kShingleDesigns;
std::string shingles_design(int design);
Inks shingles_inks(const Tint& t);  // ramps: wood (0 the dark, 1 to 3 shakes), slate (4 the dark, 5 to 7, 8 red), clay (9 the dark, 10 to 12, 13 green and 14 yellow glaze), 15 moss
Canvas draw_shingles(Layout& layout, const Where& where = {});
// Dressed stone. Design 0: a floor of flags. Design 1: a rampart, with
// battlements where it ends; drawn as a front (Where::front) it is a wall in
// courses, and the gaps between its battlements have no colour.
extern const int kAshlarDesigns;
std::string ashlar_design(int design);
Inks ashlar_inks(const Tint& t);  // ramps: 0 the joints, 1 stone, 2 a paler block, 3 a warmer one, 4 moss, 5 no colour, 6 stone in the shade of a front
Canvas draw_ashlar(Layout& layout, const Where& where = {});
// The half-timbered wall of a house: beams and plaster, with windows. Made
// to be the wall under a roof.
Inks framed_inks(const Tint& t);  // ramps: 0 plaster, 1 beams, 2 window panes
Canvas draw_framed(Layout& layout, const Where& where = {});
// Surfaces of the machine age. Their lattices are those of the tiles moved
// by half a tile: seams lie in the middle of tiles, where straight borders
// run, so that a floor with straight edges is made of whole slabs and plates.
// Concrete: slabs a tile wide; from the front, a cast wall.
Inks concrete_inks(const Tint& t);  // ramps: 0 concrete, 1 a darker batch, 2 oil and damp, 3 the joints, 4 weeds
Canvas draw_concrete(Layout& layout, const Where& where = {});
// Tread plate: steel with raised bars in a herringbone, plates bolted at their corners.
Inks tread_inks(const Tint& t);  // ramps: 0 steel, 1 a lighter steel, 2 rust, 3 the seams
Canvas draw_tread(Layout& layout, const Where& where = {});
// A grating over a dark pit, the cables under the floor showing through it.
Inks grating_inks(const Tint& t);  // ramps: 0 the bars, 1 the pit, 2 cables, 3 rust
Canvas draw_grating(Layout& layout, const Where& where = {});
// Corrugated sheet metal: a roof, with a capped ridge and flashing where it
// ends (given a cover); from the front, a wall of the same sheets.
extern const int kTinDesigns;
std::string tin_design(int design);
Inks tin_inks(const Tint& t);  // ramps: 0 dark, 1 galvanized, 2 red paint, 3 green paint, 4 a newer sheet, 5 rust
Canvas draw_tin(Layout& layout, const Where& where = {});
// Riveted iron plates, bare or painted, the same from above and from the front.
extern const int kIronDesigns;
std::string iron_design(int design);
Inks iron_inks(const Tint& t);  // ramps: 0 iron, 1 a warmer plate, 2 rust, 3 the seams, 4 green paint
Canvas draw_iron(Layout& layout, const Where& where = {});
// Copper or brass sheet with standing seams: a roof (with a ridge and
// flashing, given a cover) that turns brown and then green with the years.
extern const int kCopperDesigns;
std::string copper_design(int design);
Inks copper_inks(const Tint& t);  // ramps: 0 new copper, 1 brown, 2 and 3 verdigris, 4 dark, 5 brass, 6 brass darkened
Canvas draw_copper(Layout& layout, const Where& where = {});
// Sci-fi: the plating of a hull, panels cut from each cell and dressed with
// vents, grilles, hazard stripes and lights: plating to walk on, or the
// busier housing of a machine.
extern const int kHullDesigns;
std::string hull_design(int design);
Inks hull_inks(const Tint& t);  // ramps: 0 hull, 1 a darker panel, 2 hazard stripes, 3 a light, 4 soot
Canvas draw_hull(Layout& layout, const Where& where = {});
// A deck with loops of lights in it: circuits of Wireworld, in a loop of
// kDeckFrames frames (see Where::frame).
constexpr int kDeckFrames = 8;
Inks deck_inks(const Tint& t);  // ramps: 0 deck, 1 light, 2 dark glass, 3 grime
Canvas draw_deck(Layout& layout, const Where& where = {});
// Winter grounds: snow in drifts, and the ice of a pond with rime and cracks
// on it.
Inks snow_inks(const Tint& t);  // ramps: 0 snow, 1 snow in shade, 2 twigs
Canvas draw_snow(Layout& layout, const Where& where = {});
Inks ice_inks(const Tint& t);  // ramps: 0 ice, 1 rime, 2 ice over deeper water
Canvas draw_ice(Layout& layout, const Where& where = {});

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
Stones rock_pieces(Layout& layout, const Where& where = {});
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
    // (cobbles): the piece of every pixel, in the style of the Where. Null
    // for the others.
    Stones (*pieces)(Layout&, const Where&);
    // The material's lattice, if it has one (boards, bricks): the picture
    // repeats its structure every so many pixels, counted from the world's
    // origin. 1 for materials without a lattice.
    int period_x, period_y;
    // Some of its pixels have no colour: the air, the space under a platform.
    bool open = false;
    // How many frames its loop has: 1 if it does not move.
    int frames = 1;
    // How many designs it comes in (see Where::design; a number beyond them
    // counts around), and a line about each: null if there is one only.
    int designs = 1;
    std::string (*design)(int) = nullptr;
};

// All materials, and one by name; null if there is none of that name.
// Top-down: "grass", "dirt", "sand", "water", "cobble", "planks", "cracked",
// "lava", "thatch", "carpet", "forest", "hedge", "mosaic", "glazed",
// "shingles", "ashlar", "framed", "snow", "ice", "concrete", "tread",
// "grating", "tin", "iron", "copper", "hull", "deck".
// Side view: "air", "soil", "deep", "rock", "brick", "wall", "platform".
const std::vector<Material>& materials();
const Material* find_material(std::string_view name);

}  // namespace spritegen::tiles
