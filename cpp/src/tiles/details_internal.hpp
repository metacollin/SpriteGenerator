// Tile generator: what the files of the detail layer share (private).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles::detail {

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
Image finish(const Sprite& s, const Inks& inks, const Tint& tint);

// The ramps above for a world.
Inks inks(View view, const Tint& tint);

// A lump of w x h cells: an ellipse with `cuts` flats cut into it, its rim
// worn smooth by a majority automaton. One piece, without holes.
Grid lump(int w, int h, FeatureRng r, int cuts);

// Adds a sprite to a set: its picture is cut to what is drawn, with one clear
// pixel around it.
void add(std::vector<Made>& out, const Sprite& s, const Inks& inks, const Tint& tint, const char* kind_name, int kind, uint8_t dresses, int radius, bool flat);

// The things of each view. `kind` numbers index kinds_top() / kinds_side().
void make_top(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed);
void make_side(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed);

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
    int drift;       // which field of drifts it follows (0 to 7); below 0: it stands everywhere alike
    int drift_low;   // of 1024: the field's value below which there is none of it
    int order;       // where two things want the same room, the higher order stays
    // Side view: 0 stands on a floor, 1 hangs from a ceiling, 2 hangs over
    // the edge of a floor, down the wall beside it.
    int hangs = 0;
};
const std::vector<KindRule>& kinds_top();
const std::vector<KindRule>& kinds_side();

}  // namespace spritegen::tiles::detail
