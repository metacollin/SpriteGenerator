// Tile generator: the detail layer.
//
// Natural things that stand or lie on the terrain: boulders, tall grass,
// flowers, lily pads, reeds, puddles, fallen leaves, and what has height:
// the plants that the biome grows (see flora.hpp: a plant is a record, a
// skeleton that bears parts; a biome that says nothing of its plants grows
// trees, pines, dead trees and bushes); in side view vines, roots, hanging
// moss, mushrooms, the same plants on the turf, and dripstone in the rock of
// a cave. They are not part of the tiles. Each is a picture of its own with
// alpha, to be drawn over the map wherever it is put, so that it may stand
// across the border of two tiles:
//
//   * its colours come from the ramps of the materials around it (a boulder
//     is of the stone of the cobbles, tall grass of the three greens of the
//     lawn, a tree has the leaves of the hedges, dripstone is the rock it
//     hangs from), so that it belongs to its world;
//   * its outline is smoothed against whatever lies under it, with partial
//     alpha, by the same rule that smooths the tiles;
//   * its shadow falls down and to the right, like every shadow of the
//     terrain, in two steps of a dark colour with alpha;
//   * what stands in grass has blades of it before its foot;
//   * a mass of leaves is built of clusters, each of one flat tone, the lit
//     ones over the shaded: no shading runs smoothly over it. Eden growth
//     on a coarse grid lays the clusters out; wild limbs (those of a dead
//     tree) are grown by diffusion-limited aggregation.
//
// Where the things go is decided by the ground of every pixel (see
// Tiler::grounds): each kind has its habitat (reeds stand in the water along
// a bank, lily pads float further out, puddles lie on bare earth), keeps a
// distance from the border of its ground, and gathers in drifts that leave
// most of the map calm. Things keep out of each other's way, and none stands
// before one of another kind so as to hide it: a thicket leaves a stone its
// view, and nothing small is put behind the crown of a tree. The choice at a
// place depends on the ground within a few tiles of it and on nothing else:
// a map that grows keeps what it has.
//
// Plants stand in groves on a lawn, and those whose record says so stand
// thick on the floor of a forest (the ground of the material "forest": see
// woods_grounds in terrain.hpp), which is how a map says where its woods
// are. Every species has a field of drifts of its own, by its name, so that
// where its groves lie does not depend on what else the biome grows. In
// side view a tree grows under the open sky alone: it looks up 192 pixels
// from its foot, or to the top of the map, and stands only where all of
// that is air; so there is none in a doorway or in a cave. Dripstone hangs
// from ceilings of rock and stands on floors of it.
//
// How much there is of each kind belongs to the biome (see Tint): an autumn
// has leaves all over the lawn and the paving, a frost has no mushrooms and
// few flowers, a swamp has more of what likes the wet. So with the plants:
// pines on the pine coast, dead trees in a frost and a swamp and nothing
// else in the ashlands, no pines in a savanna; and a biome of one's own
// grows the species it names (`grows`, see archetypes.hpp). The two worlds
// that the biomes are painted over have of everything as it was tuned.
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
    kOnBare = 1,   // earth, sand, stone, the floor of a forest: nothing before its foot
    kOnGrass = 2,  // blades of grass stand before its foot
    kOnWater = 4,  // it floats, or stands in the water
    kOnSnow = 8,   // snow lies on it, and is banked against its foot
};

// How a thing is held.
enum class Hold : uint8_t {
    stands,  // on the ground; in side view on a floor
    hangs,   // side view: from a ceiling
    trails,  // side view: over the edge of a floor, down the wall beside it
};

// One thing of the detail layer.
struct Detail {
    std::string kind;  // "boulder", "tall grass", ...; a plant: the name of its species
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
    // `tile`: the size of the tiles of the maps it is for (16, 24 or 32): its
    // things are drawn at that scale, and scattered as far apart. Top-down
    // they are seen in the view of what stands (a height as tall as it is, a
    // run back on the ground half as long).
    DetailSet(View view, const Tint& tint, uint64_t seed, int tile = 32);
    ~DetailSet();
    DetailSet(const DetailSet&) = delete;
    DetailSet& operator=(const DetailSet&) = delete;

    View view() const;
    int tile() const;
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

// Every kind of thing the detail layer knows whatever the biome grows, in
// both views, each once: those of the top-down view, then those of the side
// view alone (the four known plants among them). A biome says how much
// there is of each (see Habit in archetypes.hpp). The other plants are kinds
// by their names: the built-in species (builtin_plants in flora.hpp), those
// of a seed (generated-N) and those of one's own.
const std::vector<std::string>& detail_kinds();

// Draws `src` over `dst` with its top-left corner at (x, y), mixing where it
// is partly transparent; what falls outside `dst` is left out.
void over_at(Image& dst, const Image& src, int x, int y);

// The colour of the shadow of a thing (its alpha left out), which a style
// makes darker or lighter (see Style::shadow). A shadow is that colour in two
// steps of alpha, the same in every style: 92 under the thing, 46 around it.
uint32_t thing_shadow(const Tint& tint);

}  // namespace spritegen::tiles
