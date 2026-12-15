// Tile generator: what the files of the detail layer share (private).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "solids.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles::detail {

// Top-down, the things that stand are seen in the view of what stands (see
// Projection in solids.hpp), as houses and objects are: a height shows as
// tall as it is, a run straight back on the ground half as long; their
// shadows fall by the view's light, 0.4 of the height of what casts them to
// the east and 0.2 of it to the south on the screen. (The view is anchored
// at a thing's foot: a thing is drawn from its foot up.) The side view sees
// no depth: its things are drawn as they were designed.
using building_detail::Projection;
using building_detail::V3;

// The ramps of the detail layer. Most are those of a material, so that a
// thing has the colours of the world it stands in.
enum Ramps : uint8_t {
    kNone,                                        // no colour: nothing there
    kStoneCool, kStoneWarm, kStoneSlate, kStoneSand,  // stone: the cobbles' (top-down), the rock's (side view)
    kGrass, kSunlit, kCool,                       // the three greens of the grass
    kWhite, kYellow, kPink,                       // its flowers
    kViolet, kRed,                                // two more
    kStraw,                                       // dry grass, seed heads
    kCattail,                                     // the heads of reeds; mushroom caps in brown
    kPad,                                         // lily pads
    kWater, kGlint,                               // a puddle, and the light on it
    kLeafGold, kLeafRust, kLeafBrown,             // fallen leaves
    kCapRed,                                      // mushrooms
    kMoss,
    kRoot,
    kLeaf, kLeafLit, kLeafDeep,                   // the foliage of trees and bushes: in plain light, in the sun, in shade
    kNeedle, kNeedleLit,                          // pines: their boughs, and the tips of the boughs
    kBark, kBarkPine, kBarkPale,                  // trunks: of broadleaved trees, of pines, of dead wood
    kFruit,                                       // what hangs in a tree
    kSnow, kSnowShade,                            // snow that lies on a thing: in the light, and turned from it
    // the colours of plants that are no trees (see flora.hpp): what glows from inside, crystal, the flesh of fungi
    kGlow, kCrystal, kFlesh,
    kRampCount
};

// Kinds of ink, from what lies lowest to what stands out: the smoothing puts
// its in-between pixels on the lower kind (see paint.hpp).
enum Kinds : uint8_t { kAir = 0, kUnder = 1, kBody = 2, kTop = 3, kOn = 4 };

// What a thing is drawn for: the ground its foot is on.
enum Dress : uint8_t {
    kBare,     // earth, sand: nothing before its foot
    kInGrass,  // blades of grass stand before its foot
    kInWater,  // a ripple around its foot
    kInSnow,   // snow lies on it, and is banked against its foot
    kDressCount
};

// A thing as it is drawn: in ink, with the steps of its shadow.
struct Sprite {
    Canvas c;
    Grid shade;  // its shadow on the ground: 0 none, 1 the fringe, 2 the core (only where the thing itself is not)
    int foot_x = 0, foot_y = 0;
    Sprite() = default;
    Sprite(int w, int h) : c(w, h, Ink{kNone, 0, kAir}, false), shade(w, h) {}
    int w() const { return c.w; }
    int h() const { return c.h; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < c.w && y < c.h; }
    // is anything drawn there? (nothing beyond the picture)
    bool solid(int x, int y) const { return inside(x, y) && c.px[static_cast<std::size_t>(y) * c.w + x].ramp != kNone; }
    void put(int x, int y, Ink ink) {
        if (inside(x, y)) c.set(x, y, ink);
    }
    Ink get(int x, int y) const { return inside(x, y) ? c.px[static_cast<std::size_t>(y) * c.w + x] : Ink{kNone, 0, kAir}; }
    // a step of shadow: the deeper one stays
    void shadow(int x, int y, int step) {
        if (inside(x, y) && shade.at(x, y) < step) shade.at(x, y) = static_cast<uint8_t>(step);
    }
};

// One finished thing and what the scattering needs to know of it.
struct Made {
    Detail detail;
    int kind = 0;         // index into the view's table of kinds
    uint8_t dresses = 0;  // bit d: it suits Dress d
    int radius = 0;       // of what it stands on, in pixels: how much room it takes
};
constexpr uint8_t dress_bit(Dress d) { return static_cast<uint8_t>(1u << d); }
constexpr uint8_t kAnyDress = 7;

// The picture of a sprite: its ink in colour and smoothed, the outline
// against the air with partial alpha, and its shadow under it.
Image finish(const Scale& S, const Sprite& s, const Inks& inks, const Tint& tint);

// The ramps above for a world.
Inks inks(View view, const Tint& tint);

// A lump of w x h cells: an ellipse with `cuts` flats cut into it, its rim
// worn smooth by a majority automaton. One piece, without holes.
Grid lump(int w, int h, FeatureRng r, int cuts);

// Adds a sprite to a set: its picture is cut to what is drawn, with one clear
// pixel around it.
void add(const Scale& S, std::vector<Made>& out, const Sprite& s, const Inks& inks, const Tint& tint, const char* kind_name, int kind, uint8_t dresses, int radius, bool flat);

// The kinds of each view, in the order of kinds_top() / kinds_side(): that
// of the lottery for a place. What is tall comes last: a place is a small
// thing first, and only then a tree.
// (The plants come after these: one kind to a species that the biome of the set grows. See flora.hpp.)
enum TopKind { kBoulder, kStone, kTallGrass, kDryGrass, kFlowers, kLilyPads, kReeds, kPuddle, kLeaves, kMushrooms, kTopKinds };
enum SideKind { kTuft, kSideFlowers, kToadstools, kSideStone, kVine, kRoots, kHangingMoss, kCreeper, kStalactite, kStalagmite, kSideKinds };

// The things of each view. `kind` numbers index kinds_top() / kinds_side().
// They are drawn for tiles of S.T pixels: sizes are tuned for 32 and scaled;
// top-down, in the view V.
void make_top(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S, const Projection& V);
void make_side(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S);
// (The tall ones, trees and bushes and whatever else a biome grows, are made from their records: make_flora in
// flora_internal.hpp.)

// Blades of grass before the foot of a thing that stands in it: each rises
// from the ground just below the thing and covers a pixel or two of it (one
// or two, on small tiles). `count` tries, in the columns x0 to x1.
void blades_before(const Scale& S, Sprite& s, FeatureRng r, int x0, int x1, int count);

// How a kind is scattered.
struct KindRule {
    const char* name;
    // Top-down: the materials its foot may stand on, as a list of names
    // separated by spaces. Side view: the materials it grows from.
    const char* on;
    // How far its foot keeps from the border of its ground, at least; and at
    // most (0: no limit).
    int inside_min, inside_max;
    int per_mille;   // of the candidates on its ground that become one of it where its drift is full
    int drift;       // which field of drifts it follows (0 and up); below 0: it stands everywhere alike
    int drift_low;   // of 1024: the field's value below which there is none of it
    int order;       // where two things want the same room, the higher order stays
    // Side view: 0 stands on a floor, 1 hangs from a ceiling, 2 hangs over
    // the edge of a floor, down the wall beside it.
    int hangs = 0;
    // Top-down: the materials on which it stands thick (a list like `on`):
    // three times as many of it, and nearly everywhere, not in its drifts
    // alone. (Trees on the floor of a forest.)
    const char* thick = "";
    // Side view: it grows under the open sky alone: not in a doorway, not
    // under an overhang. (Trees.)
    bool sky = false;
    // A plant: what it is, by which a style has more or fewer of it: 1 a tree that bears masses of leaves, 2 one
    // that bears tiers, 3 a shrub, 4 a tree that bears nothing. (0: no plant.)
    int family = 0;
};
// The small kinds of each view: those every set has, before its plants.
const std::vector<KindRule>& kinds_top();
const std::vector<KindRule>& kinds_side();

}  // namespace spritegen::tiles::detail
