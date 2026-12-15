// Tile generator: what the files that draw things of records share (private;
// see craft.hpp, objects_things.cpp and objects_things_parts.cpp).
//
// A thing is planned from its record (its stacks, the parts of each, the
// forks, joins, arms and branches, what hangs and what is held), then built
// of solids by a Builder in the view of what stands, then finished as the
// hand-made kinds are; what is light and not solid (flames, sparks, arcs,
// water that drips or pours, smoke and steam) is drawn over it afterwards.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/tiles/craft.hpp"

namespace spritegen::tiles::building_detail {

int thing_cell(double v);

// The flicker of a flame and the hum of a bulb in the loop: a tone more or less in some frames.
extern const int kThingFlicker[kSmokeFrames];
extern const int kThingHum[kSmokeFrames];

// ------------------------------------------------------------ materials --

enum ThingMaterial : int { boards, staves, wicker, clay, stone, masonry, iron, plates, copper, brass, glass, cloth, coat };

struct Stuff {
    int material = stone;
    uint8_t ink = kOchre;  // of a coat, and of cloth
    int texture = 0;       // a colour of the biome: 0 plain, 1 courses, 2 rows, 3 weave
};

uint8_t paint_ink(std::string_view name);
uint8_t light_ink(std::string_view name);
bool glows(uint8_t ramp);
Stuff stuff_of(std::string_view of, const ObjectRecord& r);
// The ink of a liquid by its name (water, a colour, a paint, a light).
uint8_t liquid_ink(std::string_view of, const ObjectRecord& r);

// What a skin knows of the thing it paints.
struct Env {
    Scale S;
    Look look;
    uint64_t id = 1;
    Projection V;
    const Pic* pic = nullptr;  // what is drawn so far (glass shows it)
};

// A material at a point of a part (see objects_things.cpp).
Paint material_at(const Env& E, const Stuff& m, const Surf& f, double fu, double fv, bool round, double fold_phase = 0);
Paint dress_at(const Env& E, const Stuff& of, const Stuff& part, const Surf& f, double fu, double fv, bool round);

// ------------------------------------------------------------- automata --

using Cells = std::shared_ptr<const std::vector<uint8_t>>;
// `rows` generations of an elementary automaton on n cells round a ring, from the generation `from` on (see
// objects_things.cpp).
Cells automaton(int n, int rule, int start, bool free, int from, int rows);
// A field of n x m cells of a two-dimensional automaton, row by row: life-like (born and survive are bits over the counts
// of live neighbours, 0 to 8) or cyclic of `states` states (live: the lower half of the states), run `steps` from a
// start the bits of `start` seed; mirrored east and west unless `free`. Never empty, never full.
Cells field(int n, int m, int born, int survive, int states, int steps, int start, bool free);

// ---------------------------------------------------------------- dress --

struct DressSet {
    struct Band {
        double v0, v1;
        Stuff of;
    };
    struct Studs {
        int v, pitch, size;
        Stuff of;
    };
    struct Frieze {
        double v0, v1, x0;  // its rows; the west edge of its first cell
        int c, n, rows;     // the size of a cell, the cells across, the rows of cells
        Cells live;
        Stuff of;
        int relief = 0;     // 1 stands out, -1 is cut in
        bool top = false;   // it covers the top too
    };
    struct Panel {
        int kind;  // 0 panel, 1 louvres, 2 hatch, 3 seam, 4 battens, 5 straps
        int cols, rows;
        Cells live;  // empty: every cell
    };
    struct Glow {
        int kind;  // 0 slot, 1 band, 2 pane, 3 whole, 4 fire
        double u0, u1, v0, v1;
        uint8_t ink;
        int moves = 0;  // 1 flickers, 2 pulses
        int speed = 1;
    };
    struct Mark {
        int kind;  // 0 arrow, 1 bars, 2 glyph
        int way;   // an arrow: 1 east, -1 west
        int count;
        int c, n;  // a glyph: the size of a cell, the cells a side
        Cells live;
        Stuff of;
        int faces = 0;  // 0 the front, 1 the top, 2 both
        int relief = 0;
    };
    struct Gauge {
        double u, v, r;
        Stuff of;
        double needle;  // in turns
    };
    struct Screen {
        int kind;  // 0 text, 1 trace, 2 grid
        double u0, u1, v0, v1;
        uint8_t ink;
        Cells live;
        int cols, rows;
    };
    struct Keys {
        double v0, v1;
        int rows;
        uint8_t ink;
    };
    struct Bank {
        double u0, u1, v0, v1;
        int rows, cols;
        int rule;
        uint8_t ink;
        uint64_t bits;
    };
    std::vector<Band> bands;
    std::vector<Studs> studs;
    std::vector<Frieze> friezes, patterns;
    std::vector<Panel> panels;
    std::vector<Glow> glows;
    std::vector<Mark> marks;
    std::vector<Gauge> gauges;
    std::vector<Screen> screens;
    std::vector<Keys> keys;
    std::vector<Bank> banks;
    double turn = 0;      // a part that turns: how far round (its pattern and its material move with it), in pixels of arc
    double fold = 0;      // cloth that waves: the phase of its folds, in pixels
};

// A part as its skin sees it.
struct PartSkin {
    Env E;
    Stuff of;
    double x0 = 0, w = 1;      // its west edge and its width, at its widest
    double back = 0;           // its north edge on the ground
    double z0 = 0, h = 1;
    bool round = false;
    double cx = 0, cy = 0;     // its axis
    double rim = 0;            // a round top: its radius (0: no rim is drawn)
    double mouth = 0;          // the radius of its mouth, if it is open above
    bool fire = false;         // embers on its top
    bool lid = false;          // nothing of its dress but its material (a plate of a cage, a link)
    bool see_through = false;  // glass: what is drawn behind it shows through it
    uint8_t liquid = 0;        // the ink of the liquid that fills its mouth (0: none)
    int ripple = 0;            // ... how fast rings run across it (0: it is still)
    std::shared_ptr<const DressSet> dress;
};

Paint glow_at(const Env& E, uint8_t ink, int kind, const Surf& f, double rel, int moves = 0, int speed = 1);
// The surface of the liquid of a part, at (ex, ey) from its axis.
Paint liquid_at(const PartSkin& P, const Surf& f, double ex, double ey);
Paint part_paint(const PartSkin& P, const Surf& f);
Skin skin_of(const PartSkin& P);

// ------------------------------------------------------------- the plan --

struct Piece {
    int line = -1;            // of the record
    std::vector<int> dress;   // the lines that dress it (its `moves` lines among them)
    std::vector<int> holds;   // the parts it holds, by their lines (each followed by its dress in `held_dress`)
    std::vector<std::vector<int>> held_dress;
};
struct HangStack {
    int along_line = -1;  // the line of its first part, if that says `along`; -1: from the end (or the middle of a span)
    std::vector<Piece> parts;
};
struct ArmPlan {
    int line = -1;    // the arm or branch; -1: the beam of a frame
    int node = 0;     // the node of the part that holds it
    int on = 0;       // ... that part (an arm, a beam)
    int parent = -1;  // a branch: the arm that holds it
    int tip = -1;     // the line of its tip
    std::vector<HangStack> hung;
    std::vector<int> branches;
};
struct JoinPlan {
    int line = -1;
    int node = -1;  // the node whose copies it joins: -1 the stacks and the members; a fork's node its branches
    std::vector<HangStack> hung;
};
struct Node {
    std::vector<Piece> parts;
    std::vector<int> arms;  // the arms its parts hold, by their number in Plan::arms
    int fork = -1;          // the fork line after its last part: the parts after that stand in `child`
    int child = -1;         // the node of the parts after its fork
    int parent = -1;
};
struct StackPlan {
    int line = -1;  // its `stack` line (-1: the first, said by no line)
    int node = 0;   // its first node
};
struct Plan {
    std::vector<Node> nodes;
    std::vector<StackPlan> stacks;
    std::vector<ArmPlan> arms;
    std::vector<JoinPlan> joins;
    int group = -1;
    int made = -1;  // the line of `made`, if it is a hand-made kind opened
};
Plan plan_of(const ObjectRecord& r);

// ------------------------------------------------------------ what is built --

struct Rect {
    double x0, x1, y0, y1;
};

// A part as it was built: where it is, and where it touches what is below and above it.
struct Placed {
    int line = -1;
    bool hangs = false, floats = false;
    int carrier = -1;  // the spot it stands on; -1: the ground
    double cx = 0, cy = 0, z0 = 0, z1 = 0, w = 0;
    std::vector<Rect> feet, tops;
    Profile half;  // half its width at a height above its foot
    double top_x = 0;  // where what stands on it stands across (a horn's tip, a tusk's)
};

struct Flame {
    V3 mouth;
    double r = 1;
    uint8_t ink = kLamp;
    uint64_t id = 1;
    int rows = 0;  // how high it may rise (0: as its width says)
};

// What is light and not solid, drawn over a thing after it is finished.
struct Light {
    enum What : uint8_t { spark, arcs, drip, pour, steam, smoke, ripple } what = spark;
    V3 at;            // where it starts (a spark's middle, the mouth of a spout, the top of a coil)
    V3 to;            // where it ends (the surface a drip or a stream falls on)
    double r = 1;     // a spark's reach, the spread of arcs, a ripple's widest ring
    int points = 4;
    uint8_t ink = kCyan;
    uint64_t id = 1;
    int speed = 1;
};

struct PlantSpot {
    V3 mouth;
    std::string name;
    double scale = 1;
    int individual = 0;
};

struct Built {
    std::vector<Placed> spots;
    std::vector<Flame> flames;
    std::vector<Light> lights_over;
    std::vector<PlantSpot> plants;
    int lights = 0;
    bool flickers = false;  // a light that moves at dusk
    bool moves = false;     // something moves in every world
};

// Builds a thing of solids (objects_things.cpp).
class Builder {
public:
    Builder(const Scale& S, Solids& so, const ObjectRecord& r, const Look& look, Built& out);
    void build();

    // ---- shared with objects_things_parts.cpp
    const ThingLine& line(int i) const { return r_.lines[static_cast<std::size_t>(i)]; }
    double even(double metres) const;
    double whole(double metres) const;
    static double centre(double cx, double w) { return w < 1.5 ? std::floor(cx) + 0.5 : std::round(cx); }
    PartSkin skin_base(const Stuff& of, double cx, double cy, double w, double d, double z0, double h, uint64_t id) const;
    std::shared_ptr<const DressSet> dress_of(const std::vector<int>& lines, double w, double h, double sc, double turn_arc);
    // the parts of objects_things_parts.cpp: false if `l` is none of them
    bool emit_new(const ThingLine& l, const std::vector<int>& dress, double cx, double cy, double z0, double sc, uint64_t id, PartSkin& P, Placed& sp);
    // what moves: how far a part that turns has turned in this frame (in turns), and a part that bobs or swings has moved
    double turned(const std::vector<int>& dress, double sc) const;
    double moved(const std::vector<int>& dress, const char* how, double sc) const;
    const ThingLine* motion(const std::vector<int>& dress, const char* how) const;

    const Scale& S_;
    Solids& so_;
    const ObjectRecord& r_;
    const Look& look_;
    Built& out_;
    Env env_;
    double T_, W_, Y_;
    Plan plan_;
    int mirror_ = 1;  // -1 in a branch of a fork to the west: its horns and its arms to one side are mirrored

private:
    struct Anchor {
        std::string key;  // which anchors are joined to one another: those of one key, in their order
        int order = 0;
        double x = 0, y = 0, z0 = 0, z1 = 0, sc = 1;
    };
    std::vector<std::pair<int, Anchor>> anchors_;  // by join

    double depth_of(const ThingLine& l) const;
    double node_depth(int node) const;
    // A node of a stack on the ground at (gx, gy), its first part standing on z (or on the spot `carrier`), `sc` times its size.
    double node_at(int node, double gx, double gy, double z, double sc, int carrier, const std::string& key, uint64_t salt, double lean_from);
    // An arm (or a branch) from the point `from` of the part `on`, to the way (dx, dy) on the ground; its path.
    std::vector<V3> arm_at(int arm, const Placed& on, V3 from, double dx, double dy, double sc, uint64_t id);
    void hang_stacks(const std::vector<HangStack>& stacks, const std::vector<V3>& path, double drop, const Stuff& of, double sc, uint64_t id, bool from_end);
    void hang_stack(const HangStack& h, V3 at, double drop, const Stuff& of, double sc, uint64_t id);
    void joins();
    Placed emit(const ThingLine& l, const std::vector<int>& dress, double cx, double cy, double z, bool hangs, double sc, uint64_t id);
    void lugs(const std::vector<int>& dress, const Placed& sp, double sc, uint64_t id);
    void extras(const std::vector<int>& dress, const Placed& sp, double sc, uint64_t id, const PartSkin& P);
};

// A bent tube along the points of a path, `r` round (or radii point by point): the solid that crooks, hooks, rings,
// handles and hoops are made of.
int bent(Solids& so, const std::vector<V3>& path, double r, const Skin& skin);
// The points of an arc round c in the plane of the unit ways e1, e2: from the turn a0 to a1 (in turns), radius R.
std::vector<V3> arc_points(V3 c, V3 e1, V3 e2, double R, double a0, double a1, int n);

// Light over a finished thing: flames, sparks, arcs, drips, streams, ripples, steam and smoke.
void flames(Pic& p, const Solids& so, const Flame& f, const Look& look);
void lights_over(const Scale& S, Pic& p, const Solids& so, const Light& l, const Look& look);
void flame_size(const Flame& f, int& columns, int& rows);
// How far a light over a thing may reach beyond what is drawn, in any frame (for the hard limits): its box.
void light_box(const Scale& S, const Projection& V, const Light& l, double& x0, double& y0, double& x1, double& y1);

// The hand-made kind of a record that says `made`, its machine's grammar, and the recolouring of what it draws.
const ObjectDef* made_def(const ObjectRecord& r);
MachineStyle machine_style(const ObjectRecord& r);
void recolour_made(Pic& p, const ObjectRecord& r);

}  // namespace spritegen::tiles::building_detail
