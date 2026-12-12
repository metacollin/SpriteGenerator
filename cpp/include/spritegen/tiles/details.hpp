// Tile generator: the detail layer.
//
// Small natural things that stand or lie on the terrain: boulders, tall
// grass, flowers, lily pads, reeds, puddles, fallen leaves; in side view
// vines, roots, hanging moss, mushrooms. They are not part of the tiles. Each
// is a picture of its own with alpha, to be drawn over the map wherever it is
// put, so that it may stand across the border of two tiles:
//
//   * its colours come from the ramps of the materials around it (a boulder
//     is of the stone of the cobbles, tall grass of the three greens of the
//     lawn), so that it belongs to its world;
//   * its outline is smoothed against whatever lies under it, with partial
//     alpha, by the same rule that smooths the tiles;
//   * its shadow falls down and to the right, like every shadow of the
//     terrain, in two steps of a dark colour with alpha;
//   * what stands in grass has blades of it before its foot.
//
// Where the things go is decided by the ground of every pixel (see
// Tiler::grounds): each kind has its habitat (reeds stand in the water along
// a bank, lily pads float further out, puddles lie on bare earth), keeps a
// distance from the border of its ground, and gathers in drifts that leave
// most of the map calm. Things keep out of each other's way, and none stands
// before one of another kind so as to hide it: a thicket leaves a stone its
// view. The choice at a place depends on the ground within a few tiles of it
// and on nothing else: a map that grows keeps what it has.
//
// How much there is of each kind belongs to the biome (see Tint): an autumn
// has leaves all over the lawn and the paving, a frost has no mushrooms and
// few flowers, a swamp has more of what likes the wet. The two worlds that
// the biomes are painted over have of everything as it was tuned.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/terrain.hpp"

namespace spritegen::tiles {

// The grounds a thing is drawn for (Detail::suits is a set of these).
enum : uint8_t {
    kOnBare = 1,   // earth, sand, stone: nothing before its foot
    kOnGrass = 2,  // blades of grass stand before its foot
    kOnWater = 4,  // it floats, or stands in the water
};

// How a thing is held.
enum class Hold : uint8_t {
    stands,  // on the ground; in side view on a floor
    hangs,   // side view: from a ceiling
    trails,  // side view: over the edge of a floor, down the wall beside it
};

// One thing of the detail layer.
struct Detail {
    std::string kind;  // "boulder", "tall grass", ...
    // Alpha is 0 where there is nothing, partial along the smoothed outline
    // and in the shadow.
    Image image;
    // The pixel of the picture that goes on the place the thing is put at:
    // the middle of what it stands on. What hangs is put on the lowest pixel
    // of the ceiling; what trails, in the air beside the edge of the floor.
    int foot_x = 0, foot_y = 0;
    // Lies on the ground (a puddle, leaves): drawn before all that stands.
    bool flat = false;
    uint8_t suits = 0;
    Hold hold = Hold::stands;
    // The room it takes: about half the width of what it stands on, in pixels.
    int radius = 0;
};

// A thing put on a map.
struct Placed {
    int detail = 0;    // which one: an index into DetailSet::details()
    int x = 0, y = 0;  // where its foot goes, in pixels of the map
};

struct ScatterOptions {
    // How much of everything: 1 as tuned, 0 nothing, 2 twice as many
    // candidates (things still keep their distances).
    double density = 1.0;
    // Where pixel (0, 0) of the grid lies in the world, for a map that is one
    // piece of a larger one: the pieces then agree on what stands where.
    int origin_x = 0, origin_y = 0;
};

enum class View : uint8_t { top, side };

// All the things of one world, drawn once and kept. The seed shapes them;
// the tint gives them their colours, and its biome says how many of each
// kind scatter() puts.
class DetailSet {
public:
    DetailSet(View view, const Tint& tint, uint64_t seed);
    ~DetailSet();
    DetailSet(const DetailSet&) = delete;
    DetailSet& operator=(const DetailSet&) = delete;

    View view() const;
    const std::vector<Detail>& details() const;
    // The kinds there are, each once, in the order of details().
    std::vector<std::string> kinds() const;

    // Where things go on a map: `grounds` gives the ground of every pixel
    // (Tiler::grounds) and `stack` says what each ground is. In drawing
    // order: what lies flat first, then what stands, from the back of the
    // map to the front.
    std::vector<Placed> scatter(const Grid& grounds, const std::vector<Ground>& stack, uint64_t seed, const ScatterOptions& o = {}) const;
    // Draws them over a picture of the map, in the order given.
    void draw(Image& map, const std::vector<Placed>& placed) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Draws `src` over `dst` with its top-left corner at (x, y), mixing where it
// is partly transparent; what falls outside `dst` is left out.
void over_at(Image& dst, const Image& src, int x, int y);

}  // namespace spritegen::tiles
