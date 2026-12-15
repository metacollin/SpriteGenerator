// Tile generator: what the kinds of building share (private; see
// buildings.hpp). Each kind lives in a file of its own and is listed in
// buildings.cpp.
//
// The kinds are drawn for tiles of S.T pixels (16, 24 or 32; see Scale in
// layout.hpp). Their lengths are given for tiles of 32 pixels and scaled
// (S.px), or chosen for each size where a scaled one would not read
// (S.pick): at 32 every number is what it always was.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/architecture.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles::building_detail {

// =============================================================== inks ==

// The ramps of all buildings, in one set of inks.
enum : uint8_t {
    kAir, kShade, kShade2,                            // nothing; shadow on the ground, strong and light
    kThingShade, kThingShade2,                        // the shadow of an object, as things and poles cast it (thing_shadow)
    kPlaster, kBeam, kGlass, kLamp, kWattle,          // the framed wall; a window lit from within
    kStone, kStonePale, kStoneWarm, kJoint,           // stone
    kMortar, kBrick, kBrickOrange, kBrickBurnt,       // brick
    kBoard, kBoardPale,                               // boards
    kShake, kShakeDark, kSlate, kSlateDark, kClay, kClayDark, kThatch, kThatchDark,
    kIron, kGreen, kBlue, kRed, kOchre, kLeaf, kBloom, kMoss, kSmoke, kSmokeThin, kSnow, kSnowShade, kIce,
    // works and stations
    kTin, kTinDark, kTinRed, kTinGreen, kRust,                // sheet metal
    kCopper, kCopperBrown, kVerdigris, kBrass,                // copper and brass
    kPlate, kSoot,                                            // riveted iron; soot
    kHull, kHullDark, kHazard, kSolar,                        // the plating of a station; solar cells
    kCyan, kAmber, kLime, kCrimson,                           // lights
    kSmokeHeavy, kSmokeHeavyThin,                             // the smoke of a stack: coal
    // objects
    kWood, kWoodWorn, kWoodOld,                               // wood as the fences have it: new, worn, old
    kSack, kBulb, kWhite,                                     // hessian; the light of a bulb; white paint
    kGrime, kSky,                                             // grime and moss on objects, as they read in every biome; glass that shows the sky
    kSteel,                                                   // iron plate and bright steel: the drums of boilers, the rods of engines
    // the lines that run on into objects, in their own colours (the inlets of objects): a pipe of copper, turned
    // brown, turned green; one of iron, rusted; the casing of a conduit and its dark
    kPipeCopper, kPipeBrown, kPipeGreen, kPipeIron, kPipeRust, kConduitCase, kConduitDark,
    // water in the things of records (a basin, a fountain), as the water of the ground has it
    kThingWater,
};

// What is drawn that stands: not the air, not a shadow on the ground.
inline bool stands(uint8_t ramp) { return ramp > kThingShade2; }

inline Ramp with_alpha(Ramp r, uint32_t a) {
    for (uint32_t& c : r) c = (c & 0x00FFFFFFu) | (a << 24);
    return r;
}

// The inks of buildings: those of the grounds they are made of (the framed
// wall, dressed stone, brick, planks, shingles, thatch), so that a house is
// the colour of the street it stands in, and a few of their own.
Inks building_inks(const Tint& t);

// ============================================================ picture ==

// A building's canvas: its rectangle, with the reach around it. Coordinates
// are those of the rectangle: (0, 0) is its top left pixel.
struct Pic {
    Canvas c;
    int M;
    Pic(int W, int H, int margin) : c(W + 2 * margin, H + 2 * margin, Ink{kAir, 0, 0}, false), M(margin) {}
    bool in(int x, int y) const { return x + M >= 0 && y + M >= 0 && x + M < c.w && y + M < c.h; }
    std::size_t at(int x, int y) const { return static_cast<std::size_t>(y + M) * c.w + static_cast<std::size_t>(x + M); }
    void put(int x, int y, uint8_t ramp, int tone) {
        if (in(x, y)) c.px[at(x, y)] = Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), 1};
    }
    Ink get(int x, int y) const { return in(x, y) ? c.px[at(x, y)] : Ink{kAir, 0, 0}; }
    bool solid(int x, int y) const { return stands(get(x, y).ramp); }
    void shade(int x, int y, int d) {
        if (!in(x, y)) return;
        Ink& i = c.px[at(x, y)];
        if (stands(i.ramp)) i.tone = Canvas::moved(i.tone, d);
    }
    void rect(int x0, int y0, int x1, int y1, uint8_t ramp, int tone) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) put(x, y, ramp, tone);
    }
};

// A front drawn flat: the pixels of the screen that its wall shows, in pixels
// of the rectangle. (A front faces the south, so it is seen straight on: it is
// drawn flat first, and its wall's skin takes it from there.)
struct Flat {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<Ink> px;
    Flat() = default;
    Flat(int x0_, int y0_, int w_, int h_) : x0(x0_), y0(y0_), w(std::max(0, w_)), h(std::max(0, h_)), px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), Ink{kAir, 0, 0}) {}
    bool in(int x, int y) const { return x >= x0 && y >= y0 && x < x0 + w && y < y0 + h; }
    std::size_t at(int x, int y) const { return static_cast<std::size_t>(y - y0) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x - x0); }
    void put(int x, int y, uint8_t ramp, int tone) {
        if (in(x, y)) px[at(x, y)] = Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), 1};
    }
    Ink get(int x, int y) const { return in(x, y) ? px[at(x, y)] : Ink{kAir, 0, 0}; }
    void shade(int x, int y, int d) {
        if (!in(x, y)) return;
        Ink& i = px[at(x, y)];
        if (stands(i.ramp)) i.tone = Canvas::moved(i.tone, d);
    }
    void rect(int ax, int ay, int bx, int by, uint8_t ramp, int tone) {
        for (int y = ay; y < by; ++y)
            for (int x = ax; x < bx; ++x) put(x, y, ramp, tone);
    }
};

inline uint64_t hash3(uint64_t seed, int64_t a, int64_t b) { return mix64(seed ^ mix64(static_cast<uint64_t>(a) * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(b))); }
inline int floor_mod(int a, int b) { return ((a % b) + b) % b; }

// The grids of the majority rules (patches of tone, damp, moss, snow, rust)
// are grown over a building as it is on tiles of 32 pixels (patches_of), and
// a building drawn for smaller tiles reads them in proportion, so that its
// patches shrink with the tile as everything else does: the cell under pixel
// (x, y) of a picture for tiles of S.T pixels.
inline TorusLayout patches_of(const Building& b) { return TorusLayout(32 * b.w, 32 * b.h, b.seed); }
inline uint8_t patch_at(const Scale& S, const Grid& g, int x, int y) { return g.get(floor_div(x * 32, S.T), floor_div(y * 32, S.T)); }

// A row of n cells run by an elementary rule for `steps` steps from a start
// that is its own mirror image (the low bits of `bits`, mirrored), with
// nothing beyond either end. A rule that treats its left and right neighbour
// alike keeps the row a mirror image.
std::vector<uint8_t> symmetric_row(int n, int rule, int steps, uint64_t bits);

// Every pixel of a line from (x0, y0) to (x1, y1) once.
template <class F>
void line(int x0, int y0, int x1, int y1, F f) {
    const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        f(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) err += dy, x0 += sx;
        if (e2 <= dx) err += dx, y0 += sy;
    }
}

// ============================================================== smoke ==

// The loop of smoke from a flue at (fx, fy) (see buildings.cpp); heavy: the
// wider, darker smoke of coal from a stack. The plume and its puffs are of
// the size of the tiles; `high`, if above 0, is as high as the plume may rise
// (the room the picture has above the flue): it thins out below that.
void smoke(const Scale& S, Pic& p, int fx, int fy, int frame, bool heavy = false, int high = 0);

// ============================================================== kinds ==

struct Kind {
    BuildingKind info;
    std::vector<BuildingChoice> choices;
    // Makes the choices left at -1, drawing from rng in a fixed order (the
    // same whether a choice is left or made, so that making one does not
    // change the others). They do not depend on the size of the tiles.
    void (*settle)(Building& b, FeatureRng& rng);
    // The kind's own reason to refuse a building that fits its sizes, on
    // tiles of S.T pixels; empty if none.
    std::string (*refuse)(const Scale& S, const Building& b);
    // Draws a settled building for tiles of S.T pixels. Part 0 is all of it;
    // a kind that has parts behind everything else (the far side of a town
    // wall) draws them as part 1 and the rest as part 2; the others draw
    // nothing as part 1.
    void (*draw)(const Scale& S, Pic& p, const Building& b, const Tint& tint, int weather, int frame, int part);
    bool has_back;
    // Its doors and windows, in pixels of its own rectangle, the door first.
    std::vector<BuildingOpening> (*openings)(const Scale& S, const Building& b);
    // The tiles it stands on, in tiles of its own rectangle.
    std::vector<Box> (*ground)(const Scale& S, const Building& b);
    // Does it move (smoke)?
    bool (*moves)(const Building& b);
};

// ============================================================= houses ==
//
// The plan of a settled house (see buildings_house.cpp): its volumes, the
// fronts that show and what is in them, its chimneys; in metres as houses are
// seen (standing_view in solids.hpp: a tile of the rectangle is a metre across
// and two metres of ground back), x east from its west edge, y south on the
// ground (the front edge of the rectangle at y = h, the ground of its top row
// at y = -h), z up. The same at every size of tile.
struct HousePlan {
    enum Role : uint8_t { main, wing, behind, annex, porch, tower };
    // Its roof: a gable whose ridge runs east and west or north and south, a
    // hip, a lean-to falling east or west, a cone or a pyramid over a tower.
    enum Top : uint8_t { gable_x, gable_y, hip, lean_e, lean_w, cone, pyramid };
    // What is over the windows of a front: nothing more than the wall (a frame of timber has its rails), a lintel of
    // stone, an arch of stone, a soldier course of brick, an arch of brick, a head of timber.
    enum Head : uint8_t { no_head, lintel, stone_arch, soldiers, brick_arch, timber_head };
    struct Volume {
        Role role = main;
        Top top = gable_x;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // its walls (a round tower: the square round it)
        double zw = 2;                          // the top of its walls; a lean-to: where it meets the wall it leans on
        double pitch = 0.9;
        double over = 0.125, thick = 0.09375;   // the reach of its eaves and the thickness of its roof, as its architecture has them
        int storeys = 1;
        int wall = 0, roof = 0;                 // its materials, as a house's choices name them
        int mirror = -1;                        // its mirror image about the axis of a house that is its own (itself on the axis)
        // how its front is dressed, by its wall and the seed: the heads of its windows; quoins of stone at its corners
        // (stone, and some brick); a string course between its storeys (stone and brick of two); a plinth of stone that
        // stands out under it (timber and boards; under stone and brick it is flush)
        Head head = no_head;
        bool quoins = false, course = false, plinth = false;
    };
    // A front that shows: the south face of a volume, and the places in it.
    struct Front {
        int volume = 0;
        double x0 = 0, x1 = 0;  // the span its openings keep to
        double axis = 0;        // they are laid out about it: its middle, or its door's
        bool door = false;
        int floors = 3;         // which floors of its volume it holds windows on: 1 the ground floor, 2 the upper, 3 both
        int rule = 90;
        std::vector<double> slot;              // the middles of its places for windows (tiles)
        std::vector<uint8_t> low, high;        // which have a window, on the ground floor and on the upper one
        std::vector<uint8_t> lit_low, lit_high;  // which are lit at dusk
        bool gable = false, gable_lit = false;  // a window in its gable (a gable that faces the south)
        bool shutters = false, boxes = false;
        int mirror = -1;  // the front that is its mirror image (itself on the axis)
    };
    struct Chimney {
        double x = 0, y = 0;   // its middle
        double foot = 0, top = 0;
        int volume = 0;
    };
    // A dormer on the south slope of a volume's roof: a small volume whose front stands on the slope, under a gable of
    // its own that runs back into the slope, with a window.
    struct Dormer {
        int volume = 0;
        double x0 = 0, x1 = 0;  // its cheeks
        double y0 = 0, y1 = 0;  // its back (inside the roof it stands on) and its front
        double foot = 0;        // where its front stands on the slope (the slope's outer surface there)
        double zw = 0;          // the top of its walls
        bool lit = false;       // its window lit at dusk
        int mirror = -1;        // its mirror image on a house that is its own (itself on the axis)
    };
    int w = 0, h = 0;
    int architecture = 0;     // the number of its architecture (see architecture.hpp)
    int plan = 0;             // block, ell, tee, you, tower
    std::vector<int> parts;   // the additions: kBehind, kAnnex, kPorch, kTurret
    std::vector<Volume> volumes;  // the main block first
    std::vector<Front> fronts;    // the one with the door first
    std::vector<Chimney> chimneys;  // the first is the one that smokes
    std::vector<Dormer> dormers;    // in a row from west to east about the axis of their front: one, or three and more (two, where `pairs`)
    double door = 0;          // the middle of the door, on the first front
    bool symmetric = false;   // the house is its own mirror image about x = axis
    double axis = 0;
    // The dress of the door: a hood on brackets, a small canopy, or neither (a porch has a roof of its own); one step
    // before it or two, of stone or of timber.
    enum Hood : uint8_t { no_hood, hood, canopy };
    Hood over_door = no_hood;
    int steps = 1;
    bool timber_steps = false;
    // Gutters along the eaves of the south slopes (not of thatch); downpipes at the corners of the main front that
    // show, from its gutter to the ground (bit 1 the west corner, bit 2 the east).
    bool gutters = false;
    int downpipes = 0;
    // The caps of every ridge and hip: a row of capping tiles, a roll of lead, a ridge of straw (thatch).
    enum Cap : uint8_t { tiles, lead, straw };
    Cap cap = tiles;
    // Sills under its windows (as its architecture has them: nearly always).
    bool sills = true;
    // It lets two of a kind stand alone as a pair: two dormers, two chimneys that are mirror images about the middle of
    // their ridge, two lit windows that are mirror images about the door (as often as its architecture says: never, in
    // the classic one).
    bool pairs = false;
    // Its door is set to one side of its front, whose places then fill the wall either side of it as far as each side
    // goes: the front is not its own mirror image (as often as its architecture says: never, in the classic one).
    bool aside = false;
};
enum : int { kBehind = 0, kAnnex = 1, kPorch = 2, kTurret = 3 };
// The plan of a settled house.
HousePlan plan_house(const Building& b);
// The rules a settled house keeps in every architecture (see architecture_rules.cpp: worked out anew from a plan, apart
// from the code that lays it out; the checks of houses assert them, and the generator of architectures tries what it
// makes on them), each as the first thing that breaks it in words ("" if nothing does):
//  * its volumes: the main block first, laid out as it was settled; every volume under a roof, inside the rectangle on
//    the ground and on the screen, its shadow within the reach to the east and to the south; a wing behind well above
//    the main roof; no volume overlapping another but where a part joins the main block; the tops of its chimneys on
//    the screen;
std::string house_volumes_broken(const Building& settled_house, const HousePlan& plan);
//  * its door: one, the first of its openings, on the street side of the main block or of a wing, on the foot of its
//    front and within it, nothing between it and the street;
std::string house_door_broken(const Building& settled_house, const HousePlan& plan, uint64_t map_seed);
//  * its fronts: the places of each inside its span, a bay apart at the least, and mirrored about its middle or its door
//    (but about a door that is set to one side: HousePlan::aside); on a house that is its own mirror image, its volumes
//    and fronts in mirrored pairs;
std::string house_mirror_broken(const HousePlan& plan);
//  * its lights: in no row of windows (a row of dormers too) are two lit alone that are mirror images about the door or
//    the middle of their front (but on a house that lets pairs stand: HousePlan::pairs);
std::string house_lights_broken(const HousePlan& plan);
//  * its dormers: one, or three and more (two only where the house lets pairs stand), no more than its architecture
//    has in a row; at one height, as far apart, about the axis of their front, within the south slope of the main roof
//    and under its ridge, clear of wings and towers.
std::string house_dormers_broken(const HousePlan& plan);
// All of them, of the plan of a settled house: the first one broken.
std::string house_rule_broken(const Building& settled_house, uint64_t map_seed);
// The highest row of the screen that a volume of a house h tiles high reaches, in tiles (0: the top of its rectangle),
// worked out from its roof: the highest of the corners of its eaves and the ends of its ridge (the point of a tower's).
// How far east the shadow of its roof reaches, in tiles from the west edge of the rectangle; and how far south, in
// tiles from the top of the rectangle (h: its front edge). How many windows of a plan are lit at dusk.
double house_screen_top(const HousePlan::Volume& v, int h);
double house_east_reach(const HousePlan::Volume& v);
double house_south_reach(const HousePlan::Volume& v, int h);
int house_lit_windows(const HousePlan& plan);
// What stands out of the fronts of a settled house on tiles of S.T pixels, as boxes in pixels of its rectangle in the
// view of houses (x east, y south on the ground, the front edge of the rectangle at y = S.T h; z up; see solids.hpp):
// the sills under its windows (the top of each at the foot of its hole), the string courses between storeys, the
// plinths that stand out under timber and boards, the steps before the door, a hood over it, the brackets under the hood
// or the canopy, and the canopy (the box of its slab: from the wall, x0 to x1, out to y1; its underside at the front at
// z0, against the wall at z1). Drawn so by draw_house; the checks see where each falls.
struct HouseBox {
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    int volume = 0;  // the volume whose front it stands out of (a dormer's: 100 and up)
};
struct HouseDress {
    std::vector<HouseBox> sills, courses, plinths, steps, hoods, brackets;
    bool canopy = false;
    HouseBox canopy_slab;
};
HouseDress house_dress(const Scale& S, const Building& s);
// Where the details of a settled house show, in pixels of its rectangle (see house_details).
std::vector<HouseDetail> house_details_of(const Scale& S, const Building& s);
// A settled house drawn on its picture as Kind::draw draws it; for the checks, without the shade that the light of the
// fronts casts (front_shade false), to see where it falls.
void draw_house_checked(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade);
// Where the things of the detail layer may not stand near a settled building,
// in pixels of its rectangle on tiles of S.T pixels: every pixel it draws (but
// its smoke), its shadow and its step, as runs along the rows.
std::vector<Box> drawn_keep_out(const Scale& S, const Building& b);
// The pitch of the roofs of houses, the reach of their eaves and their thickness, in metres; the top of the walls of one
// storey and of two: in the classic architecture (see architecture.hpp; a house has its own architecture's, and each
// volume of its plan says its pitch, its eaves and its thickness).
constexpr double kHousePitch = 0.9, kHouseOver = 0.125, kHouseThick = 3.0 / 32;
constexpr double kOneStorey = 2.0, kTwoStoreys = 2.0 + 54.0 / 32;
// How far above the main roof a wing behind shows at the least, in tiles of the screen.
constexpr double kHouseBehindShows = 0.875;
// The cap along a ridge or a hip: a round of this radius whose middle lies so far under the ridge, in metres: its top
// is the ridge, so it shows as a band along it, proud of the slopes, and the outline of a roof (and the room a plan
// takes on the screen) is what it was without it.
constexpr double kHouseCapR = 2.0 / 32, kHouseCapSink = kHouseCapR;
// The cap of a hip begins a step up the hip from its corner of the eaves, so that its end stays within the eaves: how
// far that is across the ground, each way, for a cap of radius cap_r under a roof of a pitch. A step of 1.5 of the
// cap's radius up the hip; and under a roof steeper than kHipCapSteep (the steepest of the classic architecture: the
// roof of a tower) as much more as keeps the rim of its flat end, which leans out with the hip, no further out of
// the eaves than it stands there: less than half a pixel at every size, so that it is never drawn beyond them.
constexpr double kHipCapSteep = 1.75;
inline double hip_cap_step(double cap_r, double pitch) {
    const double along = std::sqrt(2.0 + pitch * pitch);
    if (!(pitch > kHipCapSteep)) return 1.5 * cap_r / along;
    const double out = (std::sqrt(1.0 + kHipCapSteep * kHipCapSteep) - 1.5) / std::sqrt(2.0 + kHipCapSteep * kHipCapSteep);
    return cap_r * (std::sqrt(1.0 + pitch * pitch) / along - out);
}

// ============================================================== halls ==
//
// The plan of a settled hall of a works (see buildings_works.cpp), in metres
// as what stands is seen (standing_view: a tile of the rectangle is a metre
// across and two metres of ground back), x east from its west edge, y south
// on the ground (the front edge of the rectangle at y = h, the ground of its
// top row at y = -h), z up. The same at every size of tile.
struct HallPlan {
    enum Role : uint8_t { main, office, lean, entrance };
    // Its roof: a gable whose ridge runs east and west (along the front) or north and south (its gable to the street), a
    // hip, a lean-to falling east or west, a sawtooth of north lights (teeth whose slopes face the south, their glazing,
    // upright, the north).
    enum Top : uint8_t { gable_x, gable_y, hip, lean_e, lean_w, saw };
    struct Volume {
        Role role = main;
        Top top = gable_x;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        double zw = 3;      // the top of its walls; a lean-to: where it meets the wall it leans on
        double pitch = 0.5;
        int wall = 0;       // 0 brick, 1 riveted iron, 2 corrugated sheet
        int roof = 0;       // 0 corrugated tin, 1 copper, 2 slate
        int teeth = 0;      // a sawtooth: how many teeth, each (y1 - y0) / teeth deep
        int floors = 1;     // the floors of windows of an office
    };
    // A front that shows: the south face of a volume (or a span of it that nothing stands before), and its bays.
    struct Front {
        int volume = 0;
        double x0 = 0, x1 = 0;  // the span its bays keep to
        double axis = 0;        // they are laid out about it: the door's, or the middle of its volume
        bool door = false;
        std::vector<double> slot;          // the middles of its bays
        std::vector<uint8_t> window, lit;  // which bays have a window (the rest a louvred vent), which are lit at dusk
        bool lunette = false, lunette_lit = false;  // a half-round window on the axis of a gable that faces the street
        int mirror = -1;        // the front that is its mirror image about the door (itself on the axis)
    };
    // The monitor of a lantern roof: a low box of louvres along the ridge of the main hall, under a gable of its own.
    struct Lantern {
        bool has = false;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0, zw = 0;
    };
    // The stack: a round chimney of brick banded with stone, on the main roof (on its ridge; on its west or east slope
    // near the back where the gable faces the street; on the slope of the back tooth of a sawtooth): its axis, its
    // radii, its foot (the lowest point of the roof under its front) and its top; the plane of the slope it stands on,
    // z = pz + sx (x - px) + sy (y - py).
    struct Stack {
        double x = 0, y = 0, r = 0, crown = 0, flue = 0, crown_h = 0, foot = 0, top = 0;
        double px = 0, py = 0, pz = 0, sx = 0, sy = 0;
    };
    // A loading canopy over the door, on brackets: a slab from the wall (y0) out to y1, x0 to x1; its underside at the
    // wall at z1, at its front z0.
    struct Canopy {
        bool has = false;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0, z0 = 0, z1 = 0;
    };
    int w = 0, h = 0;
    int architecture = 0;         // the number of its architecture (see architecture.hpp)
    std::vector<int> parts;       // the additions: kOffice, kLeanTo, kEntrance, kCanopy
    std::vector<Volume> volumes;  // the main hall first
    std::vector<Front> fronts;    // the one with the door first
    Lantern lantern;
    Stack stack;
    Canopy canopy;
    double door = 0;              // the middle of the door, at the foot of the first front
    double door_w = 1.5, door_h = 2.1875;
    bool symmetric = false;       // the hall is its own mirror image about x = door
    int downpipes = 0;            // at the corners of the main front: bit 1 the west, bit 2 the east
};
enum : int { kOffice = 0, kLeanTo = 1, kEntrance = 2, kCanopy = 3 };
HallPlan plan_hall(const Building& b);
// The names of the parts of a hall (its additions), as building_parts gives them.
const char* hall_part_name(int part);
// A settled hall drawn on its picture as Kind::draw draws it; for the checks, without the shade that the light of the
// fronts casts (front_shade false), to see where it falls.
void draw_hall_checked(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade);

// ============================================================ modules ==
//
// The plan of a settled module of a station (see buildings_station.cpp), in
// metres as a hall's.
struct ModulePlan {
    enum Role : uint8_t { main, wing, airlock };
    struct Volume {
        Role role = main;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        double zw = 2;  // the top of its walls (its flat roof), under the rim
    };
    // A front that shows, laid out about its axis: its places for windows, and which are lit at dusk (by day their glass
    // is dark). A band runs the length of the front, one window; the lit windows of a front are never two alone, mirror
    // images about the door or its axis.
    struct Front {
        int volume = 0;
        double x0 = 0, x1 = 0, axis = 0;
        bool door = false;
        bool band = false;  // its windows are one band of glass from end to end
        std::vector<double> slot;
        std::vector<uint8_t> window, lit;
        int mirror = -1;
    };
    // What stands on a roof: a vent (a box of grilles), a hatch, a panel of solar cells tilted to the south, a dome (on
    // the axis of the main module, alone), a mast with its beacon (at an end).
    struct Kit {
        enum What : uint8_t { vent, hatch, cells, dome, mast } what = vent;
        int volume = 0;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // its footprint on the roof (a dome, a mast: the square round it)
        double h = 0;                           // how high it stands over the roof (a mast: to its beacon)
    };
    int w = 0, h = 0;
    int architecture = 0;    // the number of its architecture (see architecture.hpp)
    std::vector<int> parts;  // the additions: kWing, kAirlock, kDome, kMast
    std::vector<Volume> volumes;  // the main module first
    std::vector<Front> fronts;    // the one with the door first
    std::vector<Kit> kit;
    double door = 0, door_w = 0.8125, door_h = 1.625;
    bool symmetric = false;
};
enum : int { kWing = 0, kAirlock = 1, kDome = 2, kMast = 3 };
ModulePlan plan_module(const Building& b);
const char* module_part_name(int part);
// A settled module drawn as Kind::draw draws it; for the checks, without the shade of the light of the fronts.
void draw_module_checked(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, bool front_shade);

// =========================================================== ramparts ==
//
// The plan of a settled rampart (see buildings_walls.cpp), in metres as a
// hall's: walls round a court, each with a walk on top and merlons along its
// outer edge; towers at the corners and, on long walls, between them; a
// gatehouse in the middle of the south wall.
struct RampartPlan {
    double t = 2;    // the thickness of the walls, on the ground
    double zw = 3;   // the height of the walls (their walks)
    double yn = 0;   // the outer (north) face of the north wall; its inner face at yn + t
    double ys = 0;   // the inner face of the south wall; its outer face at ys + t, a little behind the front edge (y = h)
    // A tower: square (its half width each way) or round (its radius), standing zw high; on top battlements round a
    // platform, or a roof (a pyramid over a square, a cone over a round one). Part 1 is drawn behind what stands in the
    // court, part 2 in front of it.
    struct Tower {
        enum Role : uint8_t { corner, wall, gate } role = corner;  // at a corner, between the corners on a long wall, beside the gate
        double x = 0, y = 0, half = 1.25, zw = 4;
        bool round = false, roofed = false;
        int part = 1;
        double pitch = 0;  // of its roof: that of the towers of its architecture's houses, or as steep as its shadow lets it be
    };
    std::vector<Tower> towers;
    // The gatehouse: a block that stands out before the south wall and rises above it, the gateway through it under an
    // arch; flanked by two towers (twin) or one block with battlements (and a roof of its own, or none).
    struct Gate {
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0, zw = 0;
        double arch_w = 1.5, arch_h = 2.125;
        bool twin = false, roofed = false;
    } gate;
    int w = 0, h = 0;
    int architecture = 0;  // the number of its architecture (see architecture.hpp)
};
RampartPlan plan_rampart(const Building& b);

const Kind& house_kind();
const Kind& rampart_kind();
const Kind& hall_kind();
const Kind& module_kind();
// The kind of building of that name; null if there is none.
const Kind* kind_of(std::string_view name);
// The scale of tiles of `tile` pixels; a size that is not one of 16, 24 and
// 32 counts as the nearest of them.
Scale scale_of(int tile);
// A settled building, or a part of it (see Kind::draw), drawn alone for tiles
// of S.T pixels on a picture of its rectangle with building_reach around it.
Image drawn(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame, int part);

}  // namespace spritegen::tiles::building_detail
