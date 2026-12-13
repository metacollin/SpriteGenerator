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
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/rng.hpp"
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
// the size of the tiles.
void smoke(const Scale& S, Pic& p, int fx, int fy, int frame, bool heavy = false);

// ========================================================= the shadow ==

// The shadow of what stands, on the ground: all that has been drawn of a
// building in a rectangle of W x H pixels, moved right and a little down,
// in two steps, as far as the size of the tiles says.
void cast_shadow(const Scale& S, Pic& p, int W, int H);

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
    int plan = 0;             // block, ell, tee, you, tower
    std::vector<int> parts;   // the additions: kBehind, kAnnex, kPorch, kTurret
    std::vector<Volume> volumes;  // the main block first
    std::vector<Front> fronts;    // the one with the door first
    std::vector<Chimney> chimneys;  // the first is the one that smokes
    std::vector<Dormer> dormers;    // in a row from west to east: one on the axis of their front, or three and more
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
};
enum : int { kBehind = 0, kAnnex = 1, kPorch = 2, kTurret = 3 };
// The plan of a settled house.
HousePlan plan_house(const Building& b);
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
// Where the things of the detail layer may not stand near a settled house, in
// pixels of its rectangle on tiles of S.T pixels: every pixel it draws (but
// its smoke), its shadow and its step, as runs along the rows.
std::vector<Box> house_keep_out(const Scale& S, const Building& b);
// The pitch of the roofs of houses, the reach of their eaves and their thickness, in metres; the top of the walls of one
// storey and of two.
constexpr double kHousePitch = 0.9, kHouseOver = 0.125, kHouseThick = 3.0 / 32;
constexpr double kOneStorey = 2.0, kTwoStoreys = 2.0 + 54.0 / 32;
// How far above the main roof a wing behind shows at the least, in tiles of the screen.
constexpr double kHouseBehindShows = 0.875;
// The cap along a ridge or a hip: a round of this radius whose middle lies so far under the ridge, in metres: its top
// is the ridge, so it shows as a band along it, proud of the slopes, and the outline of a roof (and the room a plan
// takes on the screen) is what it was without it.
constexpr double kHouseCapR = 2.0 / 32, kHouseCapSink = kHouseCapR;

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
