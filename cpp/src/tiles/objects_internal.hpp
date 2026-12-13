// Tile generator: what the kinds of object share (private; see objects.hpp).
// The kinds live in files of their own (objects_everyday.cpp, objects_steam.cpp,
// objects_machine.cpp) and are listed in objects.cpp, which does what they
// share, as the buildings do.
//
// An object is drawn with solids (solids.hpp) on a Pic of its rectangle with
// its kind's reach around it. Lengths are given for tiles of 32 pixels, where
// a metre is 32 pixels, and scaled (S.d for the solids, S.px for whole
// pixels), or chosen for each size where a scaled one would not read
// (S.pick).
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
    int tile = 32;      // the pixels to a tile it is drawn for (the grain of its rust and flaking)
};

// A round thing of an object, where the screen shows it, in pixels of its
// rectangle (for the checks that nothing looks back like a face): a wheel or
// a valve, the top of an upright drum, the end of a drum, a hatch, a lamp.
struct Round {
    enum What : uint8_t { wheel, top, end, hatch, lamp } what = wheel;
    double x = 0, y = 0, r = 0;  // its middle and its radius on the screen
    bool plain = true;           // a top or an end: no hole, cap or dot in its middle
    int spokes = 0;              // a wheel: its spokes, and how far they are turned (in turns)
    double turn = 0;
    double rim = 0;              // a wheel: the width of its rim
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
    // Its round things in a frame, where the screen shows them (null: none).
    std::vector<Round> (*rounds)(const Scale& S, const Building& b, int frame);
};

const ObjectDef& crate_def();
const ObjectDef& barrel_def();
const ObjectDef& lamp_def();
const ObjectDef& sign_def();
const ObjectDef& goods_def();
const ObjectDef& boiler_def();
const ObjectDef& tank_def();
const ObjectDef& engine_def();
const ObjectDef& machine_def();
// The kind of object of that name; null if there is none.
const ObjectDef* object_def(std::string_view name);
// A settled object drawn alone for tiles of S.T pixels, on a picture of its
// rectangle with its kind's reach around it.
Image drawn_object(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame);
// The round things of a settled object in a frame, for tiles of S.T pixels.
std::vector<Round> round_things(const Scale& S, const Building& s, int frame);

// ------------------------------------------------- what the kinds share --

// The ramp of wood in the weather: new, worn (greyer), old (grey).
inline uint8_t wood_of(const Look& look) { return static_cast<uint8_t>(kWood + std::clamp(look.weather, 0, 2)); }
// The ramp of a paint: 0 green, 1 blue, 2 red, 3 ochre.
inline uint8_t coat_of(int paint) { return static_cast<uint8_t>(kGreen + std::clamp(paint, 0, 3)); }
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

// The metals of machines: the three a machine may be made of, then bright
// steel and iron plate (a lighter iron, for drums and rods).
enum class Metal : uint8_t { iron, copper, brass, steel };
// A point of bare metal in the weather: its tone from the band (and `extra`),
// a hard highlight where it turns the light toward the viewer; iron and steel
// rust in patches, copper browns and then greens along what faces up, brass
// darkens.
Paint metal_at(Metal m, const Surf& f, uint64_t id, const Look& look, int extra = 0);
// A point of a painted surface in the weather: the paint in its band (and
// `extra`), flaking with the years to show the metal under it.
Paint paint_at(uint8_t coat, Metal under, const Surf& f, uint64_t id, const Look& look, int extra = 0);
// Grime at the foot of what stands, with the years: is there some at a point
// `up` pixels above the ground? (Its ink, kGrime, reads as moss or dirt in
// every biome.)
bool grimy(const Scale& S, double up, double u, uint64_t id, const Look& look);
// A row of rivets along a seam: is there one at `along` pixels (on tiles of 16
// they are left out, the seam alone shows)?
bool rivet_at(const Scale& S, double along, double pitch);
// The tone of a point of the round side of a drum lying east and west, in
// finer bands than light_band gives (a drum turns through every angle from
// its top to its foot, and in the bands of a flat thing it would read as a
// box): 7 on its top, 6, 5, 4 on its front, 3 and 2 under it; and its line of
// highlight, where it turns the light toward the viewer, a step above 7.
int drum_tone(const Surf& f);
bool drum_shine(const Surf& f);
// A point of a drum lying east and west, its band in those finer steps (and
// one more on its line of highlight), for the skins that take f.band.
Surf on_drum(const Surf& f);
// A spoked wheel standing in a plane that faces the south, so a circle on the
// screen: `c` the middle of its south face, R its radius, t its thickness
// (north to south); `spokes` spokes turned `turn` turns from the top, clockwise
// on the screen, meeting in the middle with no hub of their own; its rim
// `rim` pixels wide. Between the spokes it is open: what lies behind it shows.
// Returns the shape's number.
int spoked_wheel(Solids& so, V3 c, double R, double t, int spokes, double turn, double rim, double spoke, const Skin& metal);
// Steam let off from a valve whose mouth is at (fx, fy) on the screen: puffs
// that rise, swell and thin out, a new one every half of the loop of
// kSmokeFrames frames, so that frame kSmokeFrames is frame 0. Drawn over what
// is there, in the inks of the smoke; it casts no shadow.
void steam(const Scale& S, Pic& p, double fx, double fy, int frame);

// The machine of a seed (see objects.hpp): its volumes and the cells of its
// faces, in tiles of its rectangle (a tile a metre), so the same at every
// size of tile. x runs east from the west edge of the rectangle, y south from
// its north edge, z up; the middle of the machine is x = w / 2.
struct MachinePlan {
    enum Kind : uint8_t { box, upright, lying, dome, cone, hopper, stack };
    enum Role : uint8_t { body, side, top, plinth, housing };
    struct Volume {
        Kind kind = box;
        Role role = body;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0, z0 = 0, z1 = 0;  // the box round it
        int mirror = -1;  // the volume that is its mirror image (itself if it stands on the middle)
    };
    // What a cell of a face holds.
    enum Cell : uint8_t { panel, louvres, meter, hatch, valve, rivets, pipe };
    // A face that shows, cut into cells: the south face of a box, the front of
    // an upright drum (its columns along the arc from the front), the south
    // side of a drum lying east and west (its rows along the arc from the
    // top). `u0` and `u1` bound its columns (east of the west edge of the
    // rectangle on a box and a lying drum; along the arc from the front, the
    // east positive, on an upright drum), `v0` and `v1` its rows (up from the
    // foot on a box and an upright drum; down the arc from the top on a lying
    // drum).
    struct Face {
        int volume = 0;
        double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
        int cols = 0, rows = 0;
        std::vector<uint8_t> cells;  // rows x cols, the top row first
        int mirror = -1;             // the face that is its mirror image (itself if it stands on the middle)
        uint8_t at(int row, int col) const { return cells[static_cast<std::size_t>(row) * cols + col]; }
    };
    double w = 1, h = 1;  // the rectangle, in tiles
    int rule = 90;        // the automaton of the cells
    std::vector<Volume> volumes;
    std::vector<Face> faces;
    // A pipe joining two volumes: a drum lying east and west from x0 to x1 at
    // (y, z), of radius r, in tiles.
    struct Pipe {
        double x0, x1, y, z, r;
        int mirror;
    };
    std::vector<Pipe> pipes;
    // The valve, if there is one: the face, row and column of its cell.
    int valve_face = -1, valve_row = -1, valve_col = -1;
};
// The plan of a settled machine (its choices made).
MachinePlan plan_machine(const Building& b);
// The cell of a quarter of a tile, the side of a cell of a machine's face.
constexpr double kMachineCell = 0.25;

}  // namespace spritegen::tiles::building_detail
