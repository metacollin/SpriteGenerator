// Tile generator: tile sheets and baked maps, for use outside this library.
//
// A Tiler makes a tile when it is asked for one. A game that is not built on
// this library wants pictures and tables instead. There are two kinds:
//
//   * A static set holds every tile of pairs of grounds on one sheet, laid
//     out so that a tile is found by a formula. With one code per corner it
//     is the classic set of 16 tiles per pair: any two of its tiles fit
//     together, and stock editors can paint with it (see set_tsx). With more
//     codes it is a rich set: the game gives every corner of its map a code
//     as it likes (a hash of the position will do) and gets borders that
//     cross the edges of the tiles at different places, and stones and tufts
//     that run on from tile to tile.
//   * A baked map holds the tiles that one map needs, each once, a table
//     that says which lies where, and the detail layer of that map. Any map
//     can be baked, also one where three or four grounds meet in a tile,
//     which the static sets have no tiles for.
//
// The sheet of a static set. A unit is a row of 16 tiles: the 16 ways in
// which two grounds can share the four corners of a tile. Tile number
//
//     NE + 2 SE + 4 SW + 8 NW          (1 where the corner is the higher ground)
//
// of a unit has the higher ground at the corners counted in. A pair of
// grounds in one variant is a block of units: one for every combination of
// the codes at the corners,
//
//     ((NW * codes + NE) * codes + SW) * codes + SE,
//
// and all of those again for every frame of its loop, if it moves. So:
//
//     unit   = first unit of the block + frame * codes^4 + combination
//     column = 16 * (unit % span) + tile number
//     row    = unit / span
//
// (`span` units lie side by side in a row of the sheet: 1 unless the sheet
// would get too high.) A tile of one ground alone is tile 0 or tile 15 of
// every block that has this ground.
//
// A map to bake is written as text. Lines of `key value` come first, then
// one block of rows per layer, one character per corner of the tiles:
//
//     view top                 top or side
//     tile 16                  pixels to a tile: 16, 24 or 32 (if left out)
//     biome autumn             a built-in biome (temperate, pine coast, autumn,
//                              frost, savanna, swamp, ashlands, twilight,
//                              lagoon), one of the map's own, or one of the
//                              generator: `generated-42` (the biome that seed
//                              42 makes), `generated` (that of the map's own
//                              seed; see archetypes.hpp); temperate if left
//                              out
//     seed 7
//     style 12                 the style of seed 12 (see style.hpp), or
//                              `style classic`, or a style mixed by hand,
//                              `style mix lush:0.6 tidy:0.4` (see
//                              archetypes.hpp); that of the seed if left out
//     freedom 0.5              the loose mode (see archetypes.hpp): the biome
//                              and the style loosened, from 0 (as they are,
//                              if left out) to 1; `freedom 0.25 0.75` sets
//                              the biome's and the style's apart
//     weather 1                how old the built grounds are: 0 to 2
//     details 1                how much of the detail layer: 0 none, 1 as tuned
//     layer top                a stack (see stacks()); then its rows:
//     4444444
//     4441144                  0 to 7: the ground of the stack; a dot is 0
//     4411114
//     building house 1 0 5 6   a building (see buildings.hpp): its kind, its
//                              top left tile, its width and height in tiles,
//                              and any of its choices: `wall stone`, `roof
//                              thatch`, `storeys 2`, `seed 12` ...
//     architecture tall narrow the architecture of the buildings (see
//                              architecture.hpp): a built-in one, one of the
//                              map's own (`define architecture NAME ... end`),
//                              `generated-42` or `generated` (that of the
//                              map's seed); classic if left out. A building
//                              may name another, last on its line:
//                              `building house 1 0 5 6 architecture NAME`
//     object crate 4 7         an object (see objects.hpp): its kind, its top
//     object goods 9 7 2 2     left tile, its width and height in tiles if
//                              they are not the kind's own, and any of its
//                              choices: `stack 2`, `make iron`, `seed 5` ...
//     poles 1 9 12 9 12 2      poles with wires (see lines.hpp) along a path
//                              of tiles: column and row of each point
//     lines fence pickets      a line (see lines.hpp), after the layers of
//     ..######..               ground: its kind, and its design if it is
//     ..#....#..               not the first; then a row of characters per
//                              row of tiles, one per tile: # where the line
//                              is, a dot where it is not
//     define biome ember       a biome, archetype or axis of the map's own,
//     world temperate          anywhere among the other lines: the same text
//     grass hue 30             as in a file of records (see archetypes.hpp),
//     end                      so that a record can be pasted from one to the
//                              other
//
// A top-down map has one layer of ground, and may have lines over it,
// buildings, objects and poles standing on it. A side view may have several
// layers, drawn in the order given (a wall in the background, the terrain,
// platforms), all of one size. Lines that start with # are comments.
//
// A map's own records belong to it: two maps may each define a biome of one
// name, differently. A map may also name records of files that the reader is
// given (read_map's `known`); it then carries them (MapSpec::records), so
// that it is written with them and reads back on its own.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/staged.hpp"
#include "spritegen/tiles/lines.hpp"
#include "spritegen/tiles/objects.hpp"
#include "spritegen/tiles/terrain.hpp"

namespace spritegen::tiles {

// How long a frame of the loops (water, lava) is shown, in milliseconds.
constexpr int kFrameMs = 120;

// ------------------------------------------------------------ stacks ----

struct StackInfo {
    const char* name;  // "top", "raised", "village", "badlands", "woods"; "side", "wall", "platform"
    View view;
    const char* note;  // its grounds, in words
};
const std::vector<StackInfo>& stacks();
// The grounds of the stack of that name; empty if there is none.
std::vector<Ground> stack_of(std::string_view name);
// How many frames the loop of a tile has: the longest loop of the grounds at
// its corners; 1 if none of them moves.
int frames_of(const std::vector<Ground>& stack, const TileId& id);

// ------------------------------------------------------- static sets ----

struct SetOptions {
    // The pairs of grounds to make blocks for, as indices into the stack;
    // empty: every pair of the stack.
    std::vector<std::pair<int, int>> pairs;
    // Interiors per tile, each in blocks of its own: 1 to Staging::variants.
    int variants = 1;
    // Units side by side in a row of the sheet.
    int span = 1;
};

// The units of one pair of grounds in one variant.
struct SetBlock {
    int low = 0, high = 0;  // the grounds: indices into the stack, low < high
    int variant = 0;
    int unit = 0;           // its first unit
    int frames = 1;         // of its loop: the block has frames * codes^4 units
};

// What a cell of the sheet shows.
struct SetCell {
    int block = -1;  // an index into StaticSet::blocks(); -1: the cell is empty
    int frame = 0;
    TileId id;
};

class StaticSet {
public:
    // `stack` is the tiler's own; the tiler must outlive the set. Its staging
    // says how many codes a corner can have.
    StaticSet(Tiler& tiler, std::vector<Ground> stack, const SetOptions& o = {});

    int tile_size() const { return T_; }
    int codes() const { return codes_; }
    int variants() const { return variants_; }
    int span() const { return span_; }
    int units() const { return units_; }
    int columns() const { return 16 * span_; }
    int rows() const { return (units_ + span_ - 1) / span_; }
    int frames() const;  // the longest loop of a block
    const std::vector<SetBlock>& blocks() const { return blocks_; }
    const std::vector<Ground>& stack() const { return stack_; }

    // The cell of a tile in a frame: row * columns() + column. A tile's
    // variant counts modulo variants(), a frame modulo the loop. -1 if the
    // set has no such tile: its corners are of three grounds or more, or of
    // a pair that has no block.
    int cell(const TileId& id, int frame = 0) const;
    SetCell at(int cell) const;
    // The sheet: every tile of the set drawn in its cell.
    Image sheet() const;

private:
    Tiler* tiler_;
    std::vector<Ground> stack_;
    std::vector<SetBlock> blocks_;
    int T_ = 32, codes_ = 1, variants_ = 1, span_ = 1, per_frame_ = 1, units_ = 0;
};

// --------------------------------------------------------- baked maps ----

// One layer of a map to bake: a stack by name and the ground at every
// corner, (W + 1) x (H + 1) of them, row by row.
struct MapLayer {
    std::string stack;
    std::vector<uint8_t> ground;
};

struct MapSpec {
    View view = View::top;
    int tile = 32;         // pixels to a tile: 16, 24 or 32 (see staging_for)
    std::string biome = "temperate";  // a built-in biome, or one of `records`
    uint64_t seed = 1;
    // -1: the style of the seed; 0: the classic style; k >= 1: the style of
    // seed k (see Tint::style).
    int64_t style = -1;
    // A style mixed by hand (see archetypes.hpp): with parts, it is the map's
    // style, and `style` says nothing.
    StyleMix mix;
    // The loose mode (see archetypes.hpp): how far the biome and the style
    // are loosened; none, today's look.
    Freedom freedom;
    // The biomes, archetypes and axes that the map carries (see
    // archetypes.hpp): its own, and those of files that it uses.
    Records records;
    // The architecture of its buildings, by name (see architecture.hpp): a
    // built-in one, one of `records`, `generated-N`, or `generated` (that of
    // the map's seed). Each building holds the number of its own
    // (Building::architecture): read_map and set_architecture give it.
    std::string architecture = "classic";
    int weather = 0;       // 0 to 2
    int codes = 0;         // values a corner code can take; 0: four top-down, six in side view
    double details = 1.0;  // density of the detail layer; 0: none
    int W = 0, H = 0;      // tiles
    std::vector<MapLayer> layers;
    // Top-down maps: what stands on the ground, buildings and objects (see
    // objects.hpp), drawn together from north to south; no two of them may
    // stand on one tile.
    std::vector<Building> buildings;
    std::vector<Building> objects;
    // Top-down maps: lines over the ground, each in a layer of its own,
    // drawn in the order given after the ground and before what stands;
    // and poles with wires, drawn after what stands.
    std::vector<MapLines> lines;
    std::vector<PoleLine> poles;
    // The craft of its things (see craft.hpp): the line `craft NAME`. An object whose kind is a role (`container`,
    // `light 2`) is a thing of that craft's catalogue; one whose kind is the name of a thing is that thing.
    std::string craft;
};

// Says what is wrong with a map, if anything is.
bool check_map(const MapSpec& spec, std::string& error);
// Reads a map from text (the format is described at the top). False, and an
// error that names the line, if the text is not a map. `known`: records of
// files (see archetypes.hpp) that the map may name, and may not define
// otherwise; the map then carries those it names.
bool read_map(std::string_view text, MapSpec& spec, std::string& error, const Records* known = nullptr);
// The map as text; with the records it carries, so that it reads back on its
// own.
std::string write_map(const MapSpec& spec);
// Puts into the map the records of `known` that it names and does not carry
// yet: its biome, and the archetypes of its mix and of its own axes. False,
// and why, if it carries a record of such a name that is another one.
bool carry_records(MapSpec& spec, const Records& known, std::string& error);
// The sample maps as maps to bake: "coast", "raised", "village", "badlands",
// "woods", "maze" (top-down); "side", "cave" (side view, three layers each).
// False if there is none of that name.
const std::vector<std::string>& sample_names();
bool sample_map(std::string_view name, uint64_t seed, MapSpec& spec);

// How a map is baked, for those who want to do the same by hand: tiles of
// this staging (staging_for(spec.tile), with the codes of the map); a layer's corners get their codes from hashes of the seed,
// fitted to the borders of its grounds (fit_codes); its tiler is
// Tiler(weathered(stack_of(layer.stack), spec.weather), staging_of(spec),
// tint_of(spec), spec.seed). The detail layer is scattered over the grounds of
// the main layer: the only one of a top-down map, the first of stack "side"
// in side view.
Staging staging_of(const MapSpec& spec);
// {the number of its biome, spec.seed, spec.style}: a biome of the map's own
// or of the generator is registered (see register_biome), and so is a mix
// (see register_style), whose number is then the style. With freedom (see
// MapSpec::freedom) the style is the loose style of the seed (loose_style),
// registered, and the biome the loose biome of the map's biome
// (loose_biome_number), repaired for that style.
Tint tint_of(const MapSpec& spec);
// The record of the biome a map names (built in, its own, or of the
// generator), before freedom; null if it names none.
const BiomeRecord* map_biome_record(const MapSpec& spec);
TileMap tile_map(const MapSpec& spec, std::size_t layer);
// A line of the map as the baker draws it: its tiles, with the fittings that
// fit_fittings() chooses for them (the map's seed, the line's number for
// its salt); with LineDrawer(look) for the look {kind, design, tint_of(spec),
// spec.weather, spec.tile, spec.seed}. A pipe or a conduit meets the objects
// it ends beside: a tile of it with one neighbour on it, next to the ground
// of an object that takes such a line (object_takes_line: a pipe a boiler, a
// tank, an engine or a machine; a conduit a console, a rack, a coil or a
// machine), runs on into it (LineGrid::into) straight on if it stands there,
// else on the first of east, south, west and north where one does; so the
// line reaches the edge of the object's ground, and the object, drawn after
// the lines, carries it on from there to its face (see map_inlets).
LineGrid line_grid(const MapSpec& spec, std::size_t line);
// Where the lines of a map run on into its objects (LineGrid::into of each),
// for draw_standing and object_keep_out: the objects draw an inlet there.
std::vector<ObjectInlet> map_inlets(const MapSpec& spec);
int main_layer(const MapSpec& spec);  // -1 if there is none

struct BakedTile {
    TileId id;
    std::vector<int> cells;  // its cell on the sheet in every frame of its loop (one, if it does not move)
};

struct BakedLayer {
    std::string name;                  // the stack's name (with a number, if two layers share a stack), a line's kind, "standing" or "poles"
    // A layer cut from what is drawn whole: what stands (the buildings and
    // the objects), or the poles (`poles` is set as well). Its tiles have no
    // grounds (their TileId is all zeros).
    bool whole = false, poles = false;
    // A layer of a line: its tiles are those of the kind (see lines.hpp),
    // and `line` holds the shape and fitting of each entry of `tiles`.
    bool is_line = false;
    std::string kind, design;          // of a line layer: its kind and design
    std::vector<LineTile> line;
    std::vector<std::string> grounds;  // what the grounds of the stack are called
    int columns = 0;                   // cells in a row of the sheet; cell c lies at column c % columns, row c / columns
    Image sheet;
    std::vector<BakedTile> tiles;      // every tile the layer needs that shows something, once
    // W x H, row by row: the tile at each place, as an index into `tiles`; -1
    // where the tile shows nothing in any frame (the open air of a side view).
    std::vector<int> index;
};

// One of the things of the detail layer that the map uses.
struct BakedThing {
    std::string kind;
    int x = 0, y = 0, w = 0, h = 0;  // where it is on the sheet of things
    int foot_x = 0, foot_y = 0;      // the pixel of it that goes on the place it is put at
    bool flat = false;               // lies on the ground
};

struct BakedPlaced {
    int thing = 0;     // an index into Baked::thing
    int x = 0, y = 0;  // where its foot goes, in pixels of the map
};

struct Baked {
    View view = View::top;
    int T = 32, W = 0, H = 0;
    int frames = 1;    // the loop of the whole map: the longest loop of a tile in it (1: nothing moves)
    std::string biome;
    uint64_t seed = 1;
    int64_t style = -1;  // as the map said (see MapSpec::style)
    StyleMix mix;        // as the map said (see MapSpec::mix)
    Freedom freedom;     // as the map said (see MapSpec::freedom)
    std::string architecture = "classic";  // as the map said (see MapSpec::architecture), and its number
    int architecture_number = 0;
    int weather = 0, codes = 0;
    Tint tint;           // what it is drawn in (see tint_of)
    std::vector<BakedLayer> layers;  // in drawing order: the ground, the lines, what stands, the poles
    std::vector<Building> buildings;   // with all their choices made (see settled())
    std::vector<Building> objects;     // with all their choices made (see settled_object())
    std::vector<PoleLine> poles;
    // The detail layer: drawn after layer `things_after` (-1: there is none),
    // in the order of `placed`.
    int things_after = -1;
    Image things;  // the sheet of the things used
    std::vector<BakedThing> thing;
    std::vector<BakedPlaced> placed;

    // The cell of the tile at place (i, j) of a layer in a frame; -1 where
    // nothing is drawn.
    int cell(std::size_t layer, int i, int j, int frame = 0) const;
    // The map as a game draws it from the sheets and tables alone: the
    // layers in order, each tile from its cell, and the things. Transparent
    // where nothing is (the open air of a side view).
    Image picture(int frame = 0) const;
    // All the things by themselves, on an empty picture of the map's size.
    Image things_layer() const;
};

// The map must be one that check_map() passes.
Baked bake(const MapSpec& spec);
// The same map as one picture, drawn whole and not baked: the picture of the
// baked map, bake(spec).picture(frame), sooner.
Image render_map(const MapSpec& spec, int frame = 0);

// --------------------------------------------------------------- files ----

struct SetInfo {
    std::string image;  // the file the sheet is written to, as the other files should name it
    std::string stack;  // its name
    std::string biome;
    uint64_t seed = 1;
    int64_t style = -1;  // as the set's tint has it (see Tint::style); a registered style says how it was made
    int weather = 0;
};
// What a game needs to know of a static set, as JSON: the size of the tiles,
// the grounds, the blocks and the numbers of the formula.
std::string set_json(const StaticSet& set, const SetInfo& info);
// A classic set (one code) as a Tiled tileset: a terrain set of the corner
// kind with one colour per ground, so that Tiled's terrain brush paints with
// the set, and the animations of the tiles that move. `sheet` is the set's
// sheet (for the colours that stand for the grounds).
std::string set_tsx(const StaticSet& set, const Image& sheet, const SetInfo& info);

// ------------------------------------------------------- line sets ----
//
// A static set of a kind of line (see lines.hpp): the 16 shapes of a tile,
// mask 0 (no line, an empty cell) to 15; then the fittings of straight
// tiles, variant k of mask 5 and of mask 10 side by side; then the patterns
// of the middle of straight tiles without a fitting (of a kind that has
// them: the wall), pattern p of mask 5 and of mask 10 side by side; then all
// of that again for every other frame of its loop, a frame starting a row:
//
//     index = mask                                             (variant 0, pattern 0)
//           = 16 + 2 * (variant - 1) + (1 if mask is 10)       (variant k of 5 or 10)
//           = 16 + 2 * F + 2 * (pattern - 1) + (1 if mask is 10)  (pattern p of 5 or 10,
//                                                               F the number of fittings)
//     cell  = frame * cells_per_frame + index
//     column = cell % 16, row = cell / 16
class LineSet {
public:
    explicit LineSet(LineDrawer& drawer);
    int tile_size() const;
    int columns() const { return 16; }
    int frames() const;
    int cells_per_frame() const { return per_frame_; }
    int rows() const { return frames() * per_frame_ / 16; }
    // The cell of a tile in a frame (counting around the loop); -1 for a
    // fitting or a pattern the kind has not (on a straight tile), for one of
    // a tile that is not straight, or for a pattern with a fitting.
    int cell(LineTile t, int frame = 0) const;
    // What a cell shows, and in which frame; mask -1 for a cell that is not used.
    struct Cell {
        int mask = -1, variant = 0, pattern = 0, frame = 0;
    };
    Cell at(int cell) const;
    Image sheet() const;
    LineDrawer& drawer() const { return *drawer_; }

private:
    LineDrawer* drawer_;
    int per_frame_ = 16;
};
// The set as JSON: the size of the tiles, every tile with its mask, variant,
// pattern and cells, and the formula. `info.stack` is unused.
std::string line_set_json(const LineSet& set, const SetInfo& info);
// The set as a Tiled tileset: an edge set (wangset type "edge") with one
// colour, the line, so that Tiled's terrain brush draws lines; the fittings
// are tiles of their own shape, less likely than the plain ones; and the
// animations of a line that moves.
std::string line_set_tsx(const LineSet& set, const Image& sheet, const SetInfo& info);

// The files of a baked map are named after a base: the sheet of a layer is
// <base>_<layer>.png, its Tiled tileset <base>_<layer>.tsx, the sheet of
// things <base>_things.png, and all the things on one picture
// <base>_things_layer.png. The JSON says which style the map is drawn in
// (`"style"`: the number of the seed whose style it is, or a mix as the map
// says it: "mix lush:0.6 tidy:0.4") unless it is the classic one, which has
// no such line; and the freedom of a loose map (`"freedom": {"biome": 0.5,
// "style": 0.5}`), which a map without it does not say. Likewise the
// architecture (`"architecture": "tall narrow"`): a map in the classic one
// has no such line, and a building says its own only if it is another than
// the map's.
std::string baked_json(const Baked& b, const std::string& base);
std::string baked_tsx(const Baked& b, std::size_t layer, const std::string& base);
// The map for Tiled: its tile layers, and the detail layer as one picture
// over them.
std::string baked_tmx(const Baked& b, const std::string& base);

}  // namespace spritegen::tiles
