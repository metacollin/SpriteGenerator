// Tile generator: terrain tiles with rich matching.
//
// A map gives every corner of its tiles a ground (an index into a stack of
// grounds, lowest first) and a code. A tile is named by the grounds and codes
// of its four corners and a variant: any two tiles that agree on the two
// corners of a shared edge fit together there, with stones, tufts and the
// border between two grounds running on from one into the other.
//
// Where the grounds lie is staged like everything else (see staged.hpp): the
// patch around a corner is all that corner's ground; along an edge between
// two different grounds the border crosses at a place and with a lean that the
// two corners decide; inside the tile the borders that come in through its
// edges are joined up, a corner that stands alone being rounded off as widely
// as there is room for. On top of that:
//
//   * a map can choose its codes so that every border leans into its turns
//     (fit_codes): coasts that run at a slant come out as wavy lines;
//   * under higher ground a border runs straight on, so that a path meets a
//     floor at its full width;
//   * a ground made of pieces (cobbles) shows whole pieces only: each lies
//     on the ground under its home;
//   * blades of grass reach over its border;
//   * light comes from the top left: higher ground has a lit and a shaded
//     rim and casts a shadow on what lies lower, in two steps, the outer
//     one broken where it falls on rough ground; banks shade the water;
//   * raised ground stands a few pixels above the rest: along its south
//     side it shows a face of that height (a cut through earth or rock,
//     the fronts of its stones, or the edge of a deck), and its shadow
//     falls down and to the right;
//   * water is shallow along its banks, in two bands, and laps at them: the
//     foam comes in and goes out with the wave that its ripples ride on
//     (see water_phase in materials.hpp), in a loop of a few frames; sand
//     and earth are wet beside it;
//   * molten rock has cooled to a line of crust along its banks, and the
//     ground beside it is scorched;
//   * a roof stands on a wall, which shows along its south side in the
//     shadow of the eaves; a rug has a fringe at either end.
//
// In side view the lowest ground is open air. Tiles are transparent there,
// and the outline of what stands against the air is smoothed with partial
// alpha, so that the tiles can be put over any background. A pixel at the
// surface that sees little open air (in a crevice, in the corner between a
// floor and a wall, under an overhang) is a tone or two darker.
//
// The picture of a tile is that of a map of one tile, drawn with a margin
// that covers what the tile knows of its neighbours, so that a map drawn in
// one piece and the same map put together from tiles are the same picture.
// The rules above read the grounds up to five pixels away and the picture is
// then smoothed: the staging must leave them that room (band - smooth >= 5,
// as for 32-pixel tiles). Faces and their shadows are not smoothed and read
// one pixel less far than the margin is wide: a face may hang band - 4 pixels
// below the border of its ground, with a shadow of three pixels below that,
// and cover band - 3 of the ground's own rows.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/staged.hpp"

namespace spritegen::tiles {

// What raised ground shows along its south side.
enum class Face : uint8_t {
    cut,    // a cut through a side-view material (earth, rock, brickwork), lit along its top and dark at its foot
    front,  // the fronts of what the ground is made of: its own last rows, darker (cobbles, blocks)
    board,  // the edge of a deck: a board in shadow
    wall,   // the wall that a roof stands on: any material, in the shadow of the eaves along its top
    hedge,  // the front of a hedge: the leaves of its material `cut`, in shade, darker toward the ground
    // The front of a wall of its material `cut`, which lights and shades it
    // itself (see Where::front): only its foot and its end are darkened.
    // Where the material leaves a pixel without colour the face is not
    // drawn, and what lies behind it shows: the walk of a rampart, between
    // its battlements.
    masonry,
};

// One layer of a stack. Where two grounds meet, the higher one (later in the
// stack) lies on the lower one and decides how the border runs.
struct Ground {
    const Material* material = nullptr;
    // A variety of its material: all of its ground this many tones lighter
    // (darker below 0). Two grounds of one material are laid out alike, so
    // that what is drawn on one runs on into the other (deep water and
    // shallow: the same ripples). `label` names the variety; null: the
    // material's name.
    int tone = 0;
    const char* label = nullptr;
    // Which of its material's designs it shows, for a material that has
    // several (the carpet); below 0: the tile set's seed chooses.
    int design = -1;
    // How weathered it is, for a built material (see Where::weather): 0 to 2.
    int weather = 0;
    // The border against lower ground: straight along the middle of the tiles
    // (built things), or winding, with bays and bulges of up to this many
    // pixels on top of its course (0 to 4; the style of the tiler's tint
    // scales it, up to 4.5, but not that of a calm ground: see style.hpp).
    bool straight = false;
    double wander = 2.0;
    bool teeth = false;    // single blades reach over the border
    // Tone steps on its pixels along a border with lower ground: on those
    // that face the light, and on those that face away from it.
    int rim_lit = 0, rim_dark = 0;
    int shadow = 0;        // pixels of lower ground that lie in its shadow: 0, 1 or 2
    bool water = false;    // lies below its banks: they shade it, and it laps at them
    int foam_ramp = -1;    // water: the ramp of its material that the foam is drawn in
    int shallow_ramp = -1; // water: the ramp of its material for the pixels along the banks, where the ground shows through
    // Molten rock: nothing shades what glows. Where it meets other ground it
    // has cooled, to a line of crust in ramp `crust_ramp` of its material.
    bool molten = false;
    int crust_ramp = 0;
    // Tone steps on its pixels beside water or molten rock (wet, or
    // scorched): twice this at the edge (in place of the rim), once in a
    // band of two more pixels behind it, whose far side is broken.
    int damp = 0;
    // A rug: threads of this ramp of its material lie on the lower ground
    // above and below it, two pixels long, in every other column. -1: none.
    int fringe = -1;
    // Top-down: ground that stands this many pixels above the rest (0: none;
    // at most 2 * band - 7 of the staging, 9 for 32-pixel tiles; fronts: at
    // most band - 3). Along its south side it shows a face of that height:
    // up to band - 4 rows of a cut or a board hang below the border, over
    // the ground there, and the rest covers the ground's own last rows.
    // Blades of grass hang over the top of a cut and stand in front of its
    // foot. The shadow of raised ground falls down and to the right, in
    // place of `shadow`. A cut is one through the material `cut`, a wall is
    // built of it, and a hedge and masonry show it from the front (in the
    // design of the ground, if it has several); a board is drawn in ramp
    // `face_ramp` of the ground's own inks.
    int raised = 0;
    Face face = Face::cut;
    const Material* cut = nullptr;
    int face_ramp = 0;
    // Side view. Open air is the lowest ground of a stack: its tiles are
    // transparent there, and every material is told where it is, to dress
    // what faces it (see Where::air).
    bool air = false;
    // How a winding border crosses an edge and turns a corner: `sway` is the
    // share of its room along the edge that it uses (1: all of it; ground to
    // walk on wants less), `round` the widest rounding of a corner in pixels,
    // and a calm border runs level wherever it runs straight on (see
    // fit_codes).
    double sway = 1.0;
    double round = 64.0;
    bool calm = false;
};

// The grounds and codes at the corners of W x H tiles, and a variant per tile.
struct TileMap {
    int W = 0, H = 0;
    std::vector<uint8_t> ground;  // per corner: (W + 1) x (H + 1)
    CodeMap codes;                // does not wrap
    TileMap() = default;
    // every corner on ground 0; codes and variants from hashes of the positions
    TileMap(int W_, int H_, const Staging& g, uint64_t seed);
    uint8_t& at(int i, int j) { return ground[static_cast<std::size_t>(j) * (W + 1) + i]; }
    uint8_t get(int i, int j) const { return ground[static_cast<std::size_t>(j) * (W + 1) + i]; }
};

// What a tile is made from. Corners: 0 top left, 1 top right, 2 bottom left, 3 bottom right.
struct TileId {
    uint8_t ground[4] = {0, 0, 0, 0};
    uint8_t code[4] = {0, 0, 0, 0};
    uint8_t variant = 0;
    uint64_t key() const;
    bool operator==(const TileId& o) const { return key() == o.key(); }
};

TileId tile_id(const TileMap& m, int i, int j);

// Chooses the codes of the corners along winding borders so that every border
// leans into its turns: a coast that runs at a slant across the map then
// comes out as a wavy line, not as a flight of stairs. Where the border of a
// calm ground runs straight on, it is kept from leaning. All other corners
// keep their codes. It takes two codes to choose from, and three to meet
// every wish along a coast. Of the codes that serve a corner equally well it
// gets the one that fewest of the corners beside it have, so that what is
// drawn at two neighbouring corners is not alike; level ground asks for the
// codes at the two ends of an edge to be alike in thirds (0 and 3, 1 and 4),
// which leaves a choice from six codes on.
void fit_codes(TileMap& m, const std::vector<Ground>& stack, const Staging& g);

// Draws tiles and maps. Tiles are made when first asked for and kept.
class Tiler {
public:
    // The stack may hold up to 8 grounds. Each is laid out by the staged
    // layout of this staging and seed whose material key is the salt() of its
    // material's name, and drawn in the style of the tint (see Where::style):
    // what a caller builds in the same way and in that style (the stones of
    // the cobbles, say) lies where the tiler draws it.
    Tiler(std::vector<Ground> stack, const Staging& g, const Tint& tint, uint64_t seed);
    ~Tiler();
    Tiler(const Tiler&) = delete;
    Tiler& operator=(const Tiler&) = delete;

    const Staging& staging() const;
    // How many frames the tiles have: 1, or the length of the loop of the
    // grounds that move (water). Frame numbers count around the loop. A tile
    // without such a ground at any corner is the same picture in every frame.
    int frames() const;
    const Image& tile(const TileId& id, int frame = 0);
    std::size_t tiles_made() const;  // counting every frame of a tile that moves
    // The map put together from its tiles, as a game would do it.
    Image assemble(const TileMap& m, int frame = 0);
    // The map drawn in one piece. The same picture as assemble().
    Image render(const TileMap& m, int frame = 0);
    // The ground of every pixel of the map.
    Grid grounds(const TileMap& m);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The top-down stack: 0 deep water, 1 water, 2 sand, 3 dirt, 4 grass,
// 5 cobbles, 6 planks.
std::vector<Ground> top_grounds();
// The same with raised ground: the cobbles are a terrace, the planks a deck,
// and 7 is a plateau: grass that stands higher, on a bank of earth.
std::vector<Ground> raised_grounds();
// A village: 0 water, 1 dirt, 2 grass, 3 cobbles, 4 planks, 5 and 6 rugs
// (of two designs that the seed chooses), 7 a roof of thatch on a wall of
// boards.
std::vector<Ground> village_grounds();
// Badlands: 0 lava, 1 dirt, 2 cracked earth, 3 cobbles, 4 a mesa: lighter
// dirt that stands higher, on a cut through the earth.
std::vector<Ground> badlands_grounds();
// Woods and gardens: 0 water, 1 dirt, 2 forest floor (trees stand thick on
// it: see details.hpp), 3 grass, 4 cobbles, 5 a hedge: clipped leaves that
// stand higher, with a front of leaves in shade.
std::vector<Ground> woods_grounds();
// A walled town: 0 water, 1 dirt, 2 grass, 3 cobbles, 4 a mosaic, 5 glazed
// tiles (the designs of both, and of the roofs, are the seed's), 6 a
// rampart of dressed stone with battlements, 7 a roof of shingles on a
// half-timbered wall.
std::vector<Ground> town_grounds();
// Winter: 0 water, 1 ice, 2 dirt, 3 grass, 4 snow, 5 cobbles.
std::vector<Ground> winter_grounds();
// Works: 0 water (a canal, with straight banks), 1 dirt, 2 concrete, 3 tread
// plate, 4 a grating, 5 riveted iron, 6 a shed (a roof of sheet metal on
// cast walls), 7 a hall (a roof of copper on walls of riveted iron).
std::vector<Ground> works_grounds();
// A station: 0 a grating, 1 the plating of a hull, 2 a deck with loops of
// lights (it moves), 3 tread plate, 4 a bulkhead (plating that stands
// higher, on a front of its own panels).
std::vector<Ground> station_grounds();
// What a ground is called: its label, or the name of its material.
const char* name_of(const Ground& ground);

// Side view. The terrain: 0 air, 1 soil with turf, 2 deep soil, 3 rock,
// 4 brick. Two more layers are tile sets of their own, to be drawn behind and
// in front of it: what stands in the background (0 air, 1 a brick wall, 2 the
// rock at the back of a cave) and platforms (0 air, 1 platform: a beam along
// the top of where the platform's corners lie).
std::vector<Ground> side_grounds();
std::vector<Ground> wall_grounds();
std::vector<Ground> platform_grounds();

// The same stack with all that is built in it weathered to `level` (0 to 2;
// see Where::weather). What is laid out is the same: the same stones, boards
// and bricks, older.
std::vector<Ground> weathered(std::vector<Ground> stack, int level);

}  // namespace spritegen::tiles
