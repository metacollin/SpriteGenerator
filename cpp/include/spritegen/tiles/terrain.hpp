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
//     rim and casts a shadow on what lies lower; banks shade the water, and
//     the water laps at them.
//
// In side view the lowest ground is open air. Tiles are transparent there,
// and the outline of what stands against the air is smoothed with partial
// alpha, so that the tiles can be put over any background.
//
// The picture of a tile is that of a map of one tile, drawn with a margin
// that covers what the tile knows of its neighbours, so that a map drawn in
// one piece and the same map put together from tiles are the same picture.
// The rules above read the grounds up to five pixels away and the picture is
// then smoothed: the staging must leave them that room (band - smooth >= 5,
// as for 32-pixel tiles).
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/staged.hpp"

namespace spritegen::tiles {

// One layer of a stack. Where two grounds meet, the higher one (later in the
// stack) lies on the lower one and decides how the border runs.
struct Ground {
    const Material* material = nullptr;
    // The border against lower ground: straight along the middle of the tiles
    // (built things), or winding, with bays and bulges of up to this many
    // pixels on top of its course (0 to 4).
    bool straight = false;
    double wander = 2.0;
    bool teeth = false;    // single blades reach over the border
    // Tone steps on its pixels along a border with lower ground: on those
    // that face the light, and on those that face away from it.
    int rim_lit = 0, rim_dark = 0;
    int shadow = 0;        // pixels of lower ground that lie in its shadow: 0, 1 or 2
    bool water = false;    // lies below its banks: they shade it, and it laps at them
    int foam_ramp = -1;    // water: the ramp of its material that the foam is drawn in
    int damp = 0;          // tone steps on its pixels next to water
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
    // material's name: what a caller builds in the same way (the stones of the
    // cobbles, say) lies where the tiler draws it.
    Tiler(std::vector<Ground> stack, const Staging& g, const Tint& tint, uint64_t seed);
    ~Tiler();
    Tiler(const Tiler&) = delete;
    Tiler& operator=(const Tiler&) = delete;

    const Staging& staging() const;
    const Image& tile(const TileId& id);
    std::size_t tiles_made() const;
    // The map put together from its tiles, as a game would do it.
    Image assemble(const TileMap& m);
    // The map drawn in one piece. The same picture as assemble().
    Image render(const TileMap& m);
    // The ground of every pixel of the map.
    Grid grounds(const TileMap& m);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The top-down stack: 0 water, 1 sand, 2 dirt, 3 grass, 4 cobbles, 5 planks.
std::vector<Ground> top_grounds();

// Side view. The terrain: 0 air, 1 soil with turf, 2 deep soil, 3 rock,
// 4 brick. Two more layers are tile sets of their own, to be drawn behind and
// in front of it: a wall in the background (0 air, 1 wall) and platforms
// (0 air, 1 platform: a beam along the top of where the platform's corners lie).
std::vector<Ground> side_grounds();
std::vector<Ground> wall_grounds();
std::vector<Ground> platform_grounds();

}  // namespace spritegen::tiles
