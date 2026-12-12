// Tile generator: what the kinds of object share (private; see objects.hpp).
// The kinds live in files of their own (objects_everyday.cpp) and are listed
// in objects.cpp, which does what they share, as the buildings do.
//
// An object is drawn with solids (solids.hpp) on a Pic of its rectangle with
// object_reach around it. Lengths are given for tiles of 32 pixels, where a
// metre is 32 pixels, and scaled (S.d for the solids, S.px for whole pixels),
// or chosen for each size where a scaled one would not read (S.pick).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/objects.hpp"

namespace spritegen::tiles::building_detail {

// The world an object is drawn in.
struct Look {
    int weather = 0;  // 0 new, 1 worn, 2 old
    int frame = 0;    // 0 to kSmokeFrames - 1
    bool snowy = false, dusk = false;
    uint64_t seed = 1;  // the object's own
};

struct ObjectDef {
    ObjectKind info;
    // Its choices, and the field of the Building that keeps each.
    struct Choice {
        BuildingChoice choice;
        int Building::*field;
    };
    std::vector<Choice> choices;
    // Makes the choices left at -1, drawing from rng in a fixed order (the
    // same whether a choice is left or made). They do not depend on the size
    // of the tiles.
    void (*settle)(Building& b, FeatureRng& rng);
    // Draws a settled object for tiles of S.T pixels: its rectangle is (0, 0)
    // to (S.T w, S.T h) of the picture, its ground at z = 0.
    void (*draw)(const Scale& S, Pic& p, const Building& b, const Look& look);
    // How high it stands, in pixels of tiles of S.T pixels: what it draws
    // above its rectangle reaches no higher.
    int (*height)(const Scale& S, const Building& b);
    // Does it move in this world?
    bool (*moves)(const Building& b, const Look& look);
};

const ObjectDef& crate_def();
const ObjectDef& barrel_def();
const ObjectDef& lamp_def();
const ObjectDef& sign_def();
const ObjectDef& goods_def();
// The kind of object of that name; null if there is none.
const ObjectDef* object_def(std::string_view name);
// A settled object drawn alone for tiles of S.T pixels, on a picture of its
// rectangle with object_reach around it.
Image drawn_object(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame);

// ------------------------------------------------- what the kinds share --

// The ramp of wood in the weather: new, worn (greyer), old (grey).
inline uint8_t wood_of(const Look& look) { return static_cast<uint8_t>(kWood + std::clamp(look.weather, 0, 2)); }
// After the shapes [first, count) of an object are drawn: the shade one casts
// on another, an outline against the ground, and the shadow on the ground.
void finish(Solids& so, int first);
// A crate of side c whose north-west corner at its foot is `at`: of boards
// (make 0) or bound with iron (make 1); `top` says whether its top shows (no
// crate stands on it), and so may carry snow.
void crate(const Scale& S, Solids& so, V3 at, double c, int make, uint64_t id, const Look& look, bool top);
// A barrel standing on `foot` (the middle of its base): of staves with hoops
// (make 0), or an iron drum (make 1) painted (paint 0 to 3).
void barrel(const Scale& S, Solids& so, V3 foot, int make, int paint, uint64_t id, const Look& look);
// A sack sitting on `foot`, tied at its neck.
void sack(const Scale& S, Solids& so, V3 foot, uint64_t id, const Look& look);
// The size of a crate, of a barrel (across, high) and of a sack, in pixels.
double crate_side(const Scale& S);

// One thing of a pile of goods: where it stands (the middle of its foot, in
// tiles of the rectangle), on how much, and what it is.
struct Good {
    int what;     // 0 a crate, 1 a barrel, 2 a sack
    double x, y;  // tiles
    int level;    // how many crates of its cell are under it
    int make, paint;
    uint64_t id;
};
// The goods of a settled object of kind goods (see objects.hpp), cell by
// cell in the order the growth took them, each from the ground up: the same
// at every size of tile.
std::vector<Good> plan_goods(const Building& b);

}  // namespace spritegen::tiles::building_detail
