// Tile generator: what the kinds of object share (private; see objects.hpp).
// The kinds live in files of their own (objects_everyday.cpp, objects_steam.cpp,
// objects_machine.cpp) and are listed in objects.cpp, which does what they
// share, as the buildings do.
//
// An object is drawn with solids (solids.hpp) on a Pic of its rectangle with
// its kind's reach around it, in the view of what stands (object_view): its
// tops at a half, anchored at the front edge of its rectangle, so that a tile
// of its rectangle is a metre across and two back. Lengths are given for
// tiles of 32 pixels, where a metre is 32 pixels, and scaled (S.d for the
// solids, S.px for whole pixels), or chosen for each size where a scaled one
// would not read (S.pick). A point of an object is placed in metres: x east
// from the west edge of its rectangle, y south on the ground (its front edge
// at y = S.T h, the back of its ground at y = -S.T h), z up; where it shows on
// the screen, how deep a run of the ground shows and what a row of the screen
// is on the ground are asked of the view, never worked out by hand. A pixel
// is a pixel of the screen: a line of a pixel, or a pattern of a few, that
// lies across a top (a rim, a seam, slats, the edge of a hatch) is as many
// rows of the screen, a run of the ground of view.run_of_rows of them, so that
// it reads as it did; sizes stay in metres.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/objects.hpp"

namespace spritegen::tiles::building_detail {

// Where a line runs on into an object (see ObjectInlet in objects.hpp), in
// pixels of the object's rectangle on tiles of the size it is drawn for.
struct Inlet {
    uint8_t side = 0;      // the side of the rectangle it comes in by: kLineN (from the north), kLineE, kLineS or kLineW
    double at = 0;         // where along that side: the x of its axis (north, south), or the row of the ground it runs along (east, west)
    bool conduit = false;  // a conduit; else a pipe
    int design = 0;        // the line's design: a pipe of iron (0) or copper (1); a conduit cyan (0) or amber (1)
};

// A picture drawn over an object after it is rendered (a plant in a pot of a
// thing: see craft.hpp), at (x, y) of the object's rectangle.
struct Overlay {
    Image image;
    int x = 0, y = 0;
};

// The world an object is drawn in.
struct Look {
    int weather = 0;  // 0 new, 1 worn, 2 old
    int frame = 0;    // 0 to kSmokeFrames - 1
    bool snowy = false, dusk = false;
    uint64_t seed = 1;  // the object's own
    int tile = 32;      // the pixels to a tile it is drawn for (the grain of its rust and flaking)
    std::vector<Inlet> inlets;  // the lines that run on into it
    const Tint* tint = nullptr;              // the world's colours, for what is drawn over it (null: nothing is)
    std::vector<Overlay>* overlays = nullptr;  // where what is drawn over it goes
};

// The view an object is drawn in: the view of what stands, anchored at the
// front edge of its rectangle (row S.T h of its picture).
inline Projection object_view(const Scale& S, const Building& b) { return standing_view(static_cast<double>(S.T) * b.h); }

// A round thing of an object, where the screen shows it, in pixels of its
// rectangle (for the checks that nothing looks back like a face): a wheel or
// a valve, the top of an upright drum, the end of a drum, a hatch, a lamp.
struct Round {
    enum What : uint8_t { wheel, top, end, hatch, lamp } what = wheel;
    double x = 0, y = 0, r = 0;  // its middle and its radius across, on the screen
    double ry = 0;               // its radius up and down the screen: a level circle (a top) half its radius, what faces the south its radius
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
    // Its own reason to refuse a size its ranges allow (null: none): an
    // antenna or a coil is square.
    std::string (*refuse)(const Building& b);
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
const ObjectDef& console_def();
const ObjectDef& rack_def();
const ObjectDef& antenna_def();
const ObjectDef& coil_def();
// The kind of object of that name; null if there is none.
const ObjectDef* object_def(std::string_view name);
// A thing of a record, by the number it is registered by (see craft.hpp and objects_things.cpp); null if there is none.
const ObjectDef* thing_def(int number);
// The kind of an object: the thing of a record it names by its number, or else the hand-made kind of its name.
inline const ObjectDef* def_of(const Building& b) { return b.thing >= 0 ? thing_def(b.thing) : object_def(b.kind); }
// A settled object drawn alone for tiles of S.T pixels, on a picture of its
// rectangle with its kind's reach around it, with the inlets of the lines that
// run on into it.
Image drawn_object(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame, const std::vector<Inlet>& inlets = {});
// The round things of a settled object in a frame, for tiles of S.T pixels.
std::vector<Round> round_things(const Scale& S, const Building& s, int frame);

// ------------------------------------------------- what the kinds share --

// Is a point of a level disc of radius r (u east and v south of its middle,
// in pixels of the ground) within w pixels of its edge on the screen? The
// disc shows as an ellipse, r across and view.rows_back(r) deep, and its rim
// is w columns wide at its sides and w rows deep at its front and back.
bool on_rim(const Projection& view, double u, double v, double r, double w);
// A level ring round c (at its height), of radius r on the ground and as wide
// as w pixels of the screen all round (w columns at its sides, w rows at its
// front and back): a ring rail. Drawn as a disc that is open but for the ring,
// to the rays and to the light. Returns the shape's number.
int level_ring(Solids& so, V3 c, double r, double w, const Skin& skin);

// The ramp of wood in the weather: new, worn (greyer), old (grey).
inline uint8_t wood_of(const Look& look) { return static_cast<uint8_t>(kWood + std::clamp(look.weather, 0, 2)); }
// The ramp of a paint: 0 green, 1 blue, 2 red, 3 ochre.
inline uint8_t coat_of(int paint) { return static_cast<uint8_t>(kGreen + std::clamp(paint, 0, 3)); }
// After the shapes [first, count) of an object are drawn: the shade one casts
// on another, an outline against the ground, and the shadow on the ground (of
// the shapes [first, shadow_to); all of them if it is below 0).
void finish(Solids& so, int first, int shadow_to = -1);
// The inlets of the lines that run on into an object (look.inlets): each the
// line itself carried on from the edge of the rectangle, where the line's own
// tile ends, to where the object hides it (its face, or under it), so that the
// line meets what it runs into with no ground between; a pipe of the line's
// radius at its height, a conduit's casing. Drawn after the object's shapes,
// before finish(). What lies beyond the edge is drawn only to meet the line
// there and is cut off at the edge on the screen; it casts no shadow of its
// own (the line casts it): returns the number of the first such shape, to
// give finish() as `shadow_to`.
int inlets(const Scale& S, Solids& so, const Building& b, const Look& look);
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
// metres east and south of the north-west corner of its ground: a tile is a
// metre across and two back, and its cell, a metre square, is (floor(x),
// floor(y)), of w across and goods_rows back), on how much, and what it is.
struct Good {
    int what;     // 0 a crate, 1 a barrel, 2 a sack
    double x, y;  // metres
    int level;    // how many crates of its cell are under it
    int make, paint;
    uint64_t id;
};
// The cells of a pile of goods: a metre square, as many across as its
// rectangle is tiles wide and twice as many back as it is tiles deep.
inline int goods_rows(const Building& b) { return 2 * b.h; }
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
// Steam let off from a valve whose mouth is at `mouth` (where the view of
// `so` shows it): puffs that rise, swell and thin out, a new one every half of
// the loop of kSmokeFrames frames, so that frame kSmokeFrames is frame 0.
// Drawn in the inks of the smoke; it casts no shadow. Its puffs are round
// clouds on the screen over the valve, in the upright plane through its mouth
// that faces the south, bulging toward the viewer as a ball does: where a
// solid of `so` stands nearer than a puff, the puff is hidden behind it.
void steam(const Scale& S, Pic& p, V3 mouth, int frame, const Solids& so);

// The side of a cell of a machine's face, in tiles (see kMachineCell).
constexpr double kMachineCellSize = 0.25;

// The machine of a seed (see objects.hpp): its volumes and the cells of its
// faces, in metres (a tile of its rectangle a metre across and two back), so
// the same at every size of tile. x runs east from the west edge of the
// rectangle, y south on the ground of the view (from -h at its back edge to h
// at its front edge), z up; the middle of the machine is x = w / 2.
struct MachinePlan {
    enum Kind : uint8_t { box, upright, lying, dome, cone, hopper, stack, dish, wheel };
    enum Role : uint8_t { body, side, top, plinth, housing };
    struct Volume {
        Kind kind = box;
        Role role = body;
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0, z0 = 0, z1 = 0;  // the box round it
        int mirror = -1;  // the volume that is its mirror image (itself if it stands on the middle)
    };
    // What a cell of a face holds (a fan and a light only in a craft's grammar).
    enum Cell : uint8_t { panel, louvres, meter, hatch, valve, rivets, pipe, core, fan, light };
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
    // The look of a station (make station): plating and lights instead of
    // paint and brass, and a core on the middle that glows: its face, its
    // first row and column and how many of each it covers (a slot, upright
    // on the middle, or a band across it; never round). No core: core_face -1.
    bool station = false;
    int core_face = -1, core_row = 0, core_rows = 0, core_col = 0, core_cols = 0;
    // In a craft's grammar: the cell's size, whether its faces are mirrored, the ink of its lights, whether its wheel
    // and its fans turn.
    double cell = kMachineCellSize;
    bool styled = false, mirrored = true, turning = false;
    uint8_t light_ink = kCyan;
};
// The grammar of a machine as a craft has it (see craft.hpp): how often its body
// is a box, an upright drum or a drum that lies, what stands on top, how often
// it is its own mirror image, its proportions, the automaton of its faces, its
// lights, its pipes, what turns. A machine without one is drawn as it always
// was.
struct MachineStyle {
    double box = 1, upright = 1, lying = 1;
    double tops[8] = {2, 1, 1, 1, 1, 1, 0, 0};  // none, dome, cone, hopper, housing, stack, dish, wheel
    double mirror = 1, tall = 1, wide = 0.75, deep = 0.8, sides = 0.5, plinth = 0.3;
    int rule = 90;
    bool free = false;
    double cell = 0.25;
    int lights = 0;
    double core = 0;
    uint8_t light = kCyan;
    int pipes = 1;
    double wheel = 0, fan = 0;
};
// The plan of a settled machine (its choices made), in a craft's grammar if one is given.
MachinePlan plan_machine(const Building& b, const MachineStyle* style = nullptr);
// A settled machine drawn in a craft's grammar (see draw of machine_def()).
void draw_machine_styled(const Scale& S, Pic& p, const Building& b, const Look& look, const MachineStyle& style);
int machine_height_styled(const Scale& S, const Building& b, const MachineStyle& style);
bool machine_moves_styled(const Building& b, const MachineStyle& style);
// The cell of a quarter of a tile, the side of a cell of a machine's face.
constexpr double kMachineCell = 0.25;
// ---------------------------------------------------- the station's kinds --

// The lights of the banks of a rack's cabinets (one cabinet, or three and
// more): the width of the ring that rule 30 or 110 runs on, as wide as the
// room of a door allows where the rule has orbits there (else narrower: see
// `room`), and for each cabinet the generations of the orbit of its start,
// a period of 8, 4 or 2 long. Row k of a bank in frame f shows generation
// f + k, so the bank scrolls a row a frame and frame kSmokeFrames is frame 0.
// Laid out in tiles: the same at every size.
struct RackBank {
    int width = 4, rule = 30, period = 8;
    int room = 4;      // the lights a row of a door has room for, at 16 pixels a pixel and a gap each
    int cabinets = 1;
    std::vector<std::vector<std::vector<uint8_t>>> gens;  // [cabinet][generation][light]
    bool lit(int cabinet, int row, int light, int frame) const;
};
constexpr int kBankRows = 8;
int rack_cabinets(int w);
RackBank rack_bank(const Building& b);
// Where a rack's cabinets and banks lie in its picture on tiles of S.T
// pixels (in pixels of its rectangle): the columns of each cabinet, the first
// column of each bank and the row of the top of the banks; a light is lw x lh
// pixels, px across and py down from the next.
struct RackPixels {
    double x0 = 0, x1 = 0, y0 = 0, y1 = 0, H = 0;
    int top = 0;  // the first row of the screen of the face of its cabinets
    int n = 1;
    double cw = 0;
    int lw = 1, lh = 1, px = 2, py = 2;
    std::vector<std::pair<int, int>> cabinet_x;
    std::vector<int> bx0;
    int by0 = 0;
};
RackPixels rack_pixels(const Scale& S, const Building& b);
RackPixels rack_pixels(const Scale& S, const Building& b, const Projection& view);
// The screens of a settled console (their columns, [x0, x1), on tiles of S.T
// pixels): one wide one, or three and more; and its keys, row by row, 1 where
// one is lit.
std::vector<std::pair<int, int>> console_screens(const Scale& S, const Building& b);
std::vector<std::vector<uint8_t>> console_keys(const Scale& S, const Building& b);
// The rows of the screen its keys lie in, first and last (of its rectangle).
std::pair<int, int> console_key_rows(const Scale& S, const Building& b);

// The glowing core of a machine of the station: a cyclic automaton of
// kSmokeFrames states on a torus of 16 x 8 cells (cells of a sixteenth of a
// tile), run from a start the seed gives until every cell has come to move on
// a state at every step: so frame f shows each cell's state plus f, and frame
// kSmokeFrames is frame 0. (If no start settled so, waves in step from one
// corner to the other: not reached in practice.) `settled` says whether it did.
Grid core_waves(uint64_t seed, bool* settled = nullptr);
// The tone of a cell of a core in state s (0 to kSmokeFrames - 1) at dusk:
// 6 to 8, a shimmer with no dark marks in it (by day two less).
int core_tone(int state);

}  // namespace spritegen::tiles::building_detail
