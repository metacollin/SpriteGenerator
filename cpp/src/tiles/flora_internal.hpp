// Tile generator: plants as records (see flora.hpp): what the files of the
// flora share with the detail layer (private).
//
// flora_grow.cpp grows the skeleton of an individual, in tiles and in three
// dimensions: stems, arms, pads and stilts, and where the parts sit.
// flora_draw.cpp shows it through a view at a tile size and paints it with
// the kit of details_trees.cpp (limbs as strokes, masses of leaf clumps,
// tiers of boughs, their shadows); flora_solids.cpp builds what is a solid
// (bodies with a cross-section, caps, shelves, plates, pods, tubes, bells,
// spikes, orbs, fins, bulbs, mounds) into the same picture, pixel by pixel
// at the painter's depth; flora_marks.cpp lays out the marks.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "details_internal.hpp"
#include "spritegen/tiles/flora.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles::detail {

// ------------------------------------------------------------- skeleton --

// A point of a plant, in tiles from its foot: across (east), depth (toward the viewer), height.
struct P3 {
    double x = 0, y = 0, z = 0;
};

struct LimbNode {
    P3 p;
    double r = 0;  // half the limb's thickness there
};

// A stem or an arm: a line of nodes from where it starts to its tip.
struct Limb {
    std::vector<LimbNode> path;
    int parent = -1;       // the limb it grows from (-1: from the ground)
    int stem = 0;          // the stem it is of
    int level = 0;         // 0 a stem, 1 an arm, 2 an arm of an arm ...
    int rings = 0;         // joints across it, at even steps
    bool roots = false;    // it stands on the ground where it starts: it widens into roots there
    bool roots_end = false;  // ... and where it ends (an arch, a stilt)
    bool forked = false;   // arms grow from its tip
    bool spike = false;    // not an arm: the upright axis of a stack of tiers over a top or a tip
    bool stilt = false;    // a stilt of the foot, from the stem to the ground
    bool stalk = false;    // the stalk of what hangs under a tip
    bool hidden = false;   // not drawn: the stem of a plant without a stem
    bool pad = false;      // a pad: a flat body along its path, as wide as the limb is thick
    double pad_thick = 0;  // ... its half thickness, in tiles
    double pad_face = 0;   // ... the way its face looks, in turns around the upright (0 east, a quarter toward the viewer)
    double length = 0;
};

// A mass of leaves: a body round across, with its middle and half its width, depth and height.
struct MassBody {
    P3 at;
    double wx = 0, wy = 0, wz = 0;
    int part = 0;       // the `bears` line it is of
    int limb = -1;      // the limb that bears it,
    P3 from;            // where on it,
    double from_r = 0;  // and half its thickness there
    bool grounded = false;  // it stands on the ground (a shrub's)
};

// Tiers around a limb (a stem, or the spike over a top or a tip), from `t0` of its length up to its end. Or one
// tier alone at a point of a limb (on an arm, on the back of an arch): from `tip` down to `end`, the `index`-th of
// `count` on that limb.
struct TierStack {
    int part = 0;
    int limb = 0;
    int count = 0;
    double t0 = 0;
    double half = 0;  // half the width of the widest tier
    bool lone = false;
    P3 tip, end;
    int index = 0;
};

// Wild arms on a stem (on its top; on the crest of an arch), from `at`, where the stem is `r` thick: grown by
// diffusion-limited aggregation in a field so tall and so wide to each side.
struct WildTop {
    int limb = 0;
    double tall = 0, half = 0;
    P3 at;
    double r = 0;
};

// A part of the other kinds (a cap, a shelf, a plate, a pod, a tube, a bell, a spike, an orb) as it is placed: one
// solid, standing on its base and running along its axis.
struct PartBody {
    int part = 0;       // its `bears` line
    int limb = -1;      // the limb that carries it (-1: the ground)
    P3 at;              // its base, on its axis (where it floats to, if it floats)
    P3 from;            // where it is carried
    P3 axis{0, 0, 1};   // the way it runs from its base (of length 1): up; out along an arm; down, for what hangs
    double turn = 0;    // which way round its axis it is turned (a shelf: the way out, which is its axis' level part)
    double wide = 0, tall = 0, deep = 0;  // in tiles, as grown (deep 0: as wide)
    int index = 0, count = 1;             // in its cluster or its row
};

// What a foot adds: fins, a bulb, a mound, around the foot of a stem.
struct FootBody {
    int stem = 0;
    P3 at;              // the foot of the stem
    double r = 0;       // half the stem's thickness there
    double size = 0;    // fins: how tall; a bulb, a mound: how wide (tiles)
    int n = 0;          // fins
    double turn = 0;    // where the first fin stands, in turns
};

struct Skeleton {
    std::vector<Limb> limbs;
    std::vector<MassBody> masses;
    std::vector<TierStack> tiers;
    std::vector<WildTop> wilds;
    std::vector<PartBody> bodies;
    std::vector<FootBody> feet;
    double scale = 1;       // of this individual against one in the middle of its species
    double girth = 0;       // of its (first) stem at the foot, in tiles
    double span = 0;        // arches: the width of the round that holds all their feet
    double lift = 0;        // it floats so high over the ground (tiles)
    bool dark = false;      // of a darker kind
    bool fruit = false;     // it bears fruit
    // what it reaches, in tiles from the foot (limbs with their thickness, masses, tiers, parts, feet)
    double left = 0, right = 0, top = 0, front = 0, back = 0;
};

// The individual `individual` of a species (0 to kIndividuals - 1: two small ones, four in the middle, two
// large). `size`: where in the range of heights it stands, 0 to 1; below 0, where its number puts it.
Skeleton grow_plant(const PlantRecord& rec, FeatureRng r, int individual, double size = -1);

// How far a part of the other kinds reaches from its base, in tiles, for its sizes: across its axis (half), and
// along it. (The measure of a kind's size: see flora_solids.cpp.)
void part_reach(PlantPartKind kind, int form, double wide, double tall, double deep, double& across, double& along);
// The height a kind of part has where the record leaves it out, in shares of its width.
double part_tall(PlantPartKind kind, int form);

// ------------------------------------------------- the kit (details_trees) --

// How light a clump of foliage (a bough of a tier) is: a ramp and a tone on it.
struct Level {
    uint8_t ramp, tone;
};

struct Clump {
    double x = 0, y = 0;  // its middle
    double r = 4;         // half its width; it is flatter than wide
    double z = 0;         // of two that overlap, the higher lies on top
    int level = 3;
    int lobes = 6;        // scallops around its rim
    double turn = 0;      // where the first of them lies, in turns
    int bough = 0;        // the bough it is of
    int mass = 0;         // the mass it is of
    uint8_t role = 0;     // its colours (a PlantRole)
    bool snow = false;    // snow lies on it
    bool lit = false;     // it glows, at dusk (a mass of the glow role)
};

// What a mass is asked to be.
struct CrownPlan {
    double cx = 0, cy = 0;  // its middle
    double rx = 16, ry = 13;
    double cell = 4.6;      // clumps lie about this far apart
    double fill = 0.82;     // of the outline that the growth takes
    double flat_from = 2.0; // rows below cy / ry from which it is cut off (a bush stands on the ground): above 1, not at all
    double flat_above = 2.0;  // ... and above cy
    double shape = 2.0;     // the exponent of its outline, a superellipse: 1 a diamond, 2 round, more a square
    double hollow = 0.0;    // the share of its middle that stays open
    double gap = 0.0;       // a hollow one: the share of its round over which it is open,
    double gap_at = 0.25;   // around this direction, in turns (0 east, a quarter below, a half west)
    double boughs = 2.8;    // boughs lie about this many clumps apart
    double light_u = -0.50, light_v = -0.62;  // where the light comes from: the left, and above
    int bias = 0;           // all its clumps so many levels lighter
    // How many rows of the screen a row of the mass as it is designed shows in the view: its clumps are laid out
    // and lit as designed, and their middles then lie so much nearer cy; each keeps its size.
    double squeeze = 1.0;
    // How far its leaves reach beyond its outline, in pixels, across and up and down: its clumps are spread, or
    // drawn together, until the mass is so wide and so tall (0: they lie as they grew).
    double over_x = 0.0, over_y = 0.0;
};

std::vector<Clump> grow_crown(FeatureRng r, const CrownPlan& p);

// The masses of a plant as they are drawn: which clump shows at every pixel.
struct Crown {
    int w = 0, h = 0;
    std::vector<Clump> clumps;
    std::vector<int> own;  // per pixel: the clump that shows there, or -1
    int at(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? -1 : own[static_cast<std::size_t>(y) * w + x]; }
    bool leaf(int x, int y) const { return at(x, y) >= 0; }
};
Crown lay_crown(int w, int h, std::vector<Clump> clumps);
// Draws the clumps; where `before` is set, something stands before the leaves: they are there, and not painted.
// `dusk`: what glows is a step brighter.
void draw_crown(Sprite& s, const Crown& k, FeatureRng r, const Style& style, const Grid* before = nullptr, bool dusk = false);

// A blot of shadow on the screen: its middle, and its reach across and down.
struct Blot {
    double x, y, rx, ry;
};
void cast_blots(Sprite& s, const std::vector<Blot>& blots, double fringe);

// One tier of boughs around a stem, on the screen.
struct TierShape {
    double ax = 0;       // the column of its tip (the stem's, there)
    int y0 = 0, y1 = 0;  // its top and the lower edge in its middle
    double wide = 0;     // half its width
    bool plate = false;  // a flat plate of leaf (then y0 to y1 is its thickness and `rows` its depth on the screen)
    double rows = 0;     // a plate: half the rows its disc shows
};
// Draws tiers (the first is the top one) over what is there, and marks `body` (1 + the tier's number, counted on
// from `first`) where each shows. `sag`: how far the lower edge of a tier of boughs sags in its middle, in
// shares of the tier's height.
void draw_tiers(const Scale& S, Sprite& s, Grid& body, FeatureRng r, const std::vector<TierShape>& tiers, int first, PlantRole role, double sag, const Style& style, bool snowy, bool dusk = false);

// Wild arms: the cells of a field of gw x gh cells, grown from the lowest cell in its middle column.
Grid grow_wild(FeatureRng r, int gw, int gh);
// ... drawn from the grid, a cell being `cell` pixels, the lowest in the middle column at (x, y); `width`: the
// width of the stem below; twigs shorter than `twig` cells are shed. Marks `mine` where it draws.
void draw_wild(const Scale& S, Sprite& s, Grid& mine, const Grid& g, int x, int y, int cell, int width, int twig, uint8_t ramp);
// ... and what it would be drawn with: how many tips, and how many cells it spans across and up.
struct WildSpan {
    int tips = 0, wide = 0, tall = 0;
};
WildSpan wild_span(const Grid& g, int twig);
// ... and its twigs: for every tip, the cells (row * width + column) from the tip down to where the limb forks.
std::vector<std::vector<int>> wild_twigs(const Grid& g, int twig);

// ---------------------------------------------------------------- roles --

// The ramps of a role: in shade, in plain light, in the sun (one ramp for most roles; the leaf and the needle turn
// their hue with the light).
struct RoleRamps {
    uint8_t shade, plain, sun;
};
RoleRamps role_ramps(PlantRole role);
// The ink of a role at a tone of the bands of the light (2, turned away, to 7, toward it; 8 a glint).
Ink role_ink(PlantRole role, int band, uint8_t kind);
// The ramp of a bark (the colour of a body).
uint8_t bark_ramp(PlantRole role);
// What shows of the inside of a close stack of tiers, between its boughs: the dark of their colour.
Ink tier_inside(PlantRole role);

// ---------------------------------------------------------------- the set --

// The species of a set: every individual in the dresses it is scattered in. `kind`: the number of the first
// species in the set's table of kinds.
void make_flora(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S, View view, const std::vector<FloraEntry>& flora, int kind);

// The rule by which a species is scattered, from its record (the strings are the record's own).
KindRule flora_rule(const PlantRecord& rec, View view);

// How large a species is, by the individuals of the set of the seed 0 and its largest one as it is grown: its
// picture so wide and so tall, in tiles (with kReachMargin for the leaves that reach beyond the bodies of its
// masses); and how many parts (masses, tiers and the other kinds) and limbs its largest individual has.
constexpr double kReachMargin = 0.3;
struct PlantReach {
    double wide = 0, tall = 0;
    int parts = 0, limbs = 0;
};
PlantReach plant_reach(const PlantRecord& rec);

// ---------------------------------------------------------------- painting --

// Where a point of the plant shows.
struct Lens {
    double T = 32;         // pixels to a tile
    double a = 0.5;        // what depth counts for
    double fx = 0, fy = 0; // the foot: the middle of its column, and the ground under it (the lower edge of its row)
    double col(const P3& p) const { return fx + p.x * T; }
    double row(const P3& p) const { return fy + (a * p.y - p.z) * T; }
    double ground(const P3& p) const { return fy + a * p.y * T; }
    double near(const P3& p) const { return p.y + a * p.z; }
};

// Whose a pixel is (for the measures of what shows of each).
enum Whose : int16_t { kWhoNone = -1, kWhoBody = 0, kWhoArm = 1, kWhoFoot = 2, kWhoFruit = 3, kWhoPart = 10 };

// What is drawn of the limbs, the tiers and the solids, pixel by pixel.
struct Layer {
    int w = 0, h = 0;
    std::vector<float> near;   // how near the viewer what shows there is
    std::vector<int16_t> limb; // 1 + the limb that shows there (0: none)
    Grid tier;                 // 1 + the tier that shows there
    Grid core;                 // where the limbs cast their shadow on the ground
    std::vector<int16_t> who;  // whose it is (Whose)
    Grid marked;               // drawn in the colour of a mark
    Grid tether;               // the gap over which something floats by design: no ink, but it holds the plant together
    Layer(int w_, int h_)
        : w(w_), h(h_), near(static_cast<std::size_t>(w_) * h_, -1e9f), limb(static_cast<std::size_t>(w_) * h_, 0), tier(w_, h_), core(w_, h_), who(static_cast<std::size_t>(w_) * h_, kWhoNone),
          marked(w_, h_), tether(w_, h_) {}
    std::size_t idx(int x, int y) const { return static_cast<std::size_t>(y) * w + x; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
};

// The nearest point of a solid at a pixel, for its shading (see flora_solids.cpp).
struct SolidHit {
    int16_t owner = -1;      // the solid (-1: none)
    uint8_t face = 0;        // the face of it, where it is faceted
    uint8_t inner = 0;       // 1: the inside of a hollow; 2: its floor, deep down
    float nx = 0, ny = 0, nz = 1;  // its outward normal
    float u = 0, v = 0;      // where on its surface, in pixels: around it, along it
};

// A solid of a picture, as it is shaded.
struct SolidItem {
    PlantRole role = PlantRole::bark;
    PlantMark mark;
    int16_t whose = kWhoBody;
    int limb = -1;           // a body: its limb (its pixels are that limb's)
    bool faceted = false;    // its faces are flat (a square, a ribbed or a flat body, a spike): one tone each
    bool streaks = false;    // the streaks of the bark run along it
    int rings = 0;           // joints across it at even steps
    double length = 0;       // along it, in pixels
    double around = 0;       // round it, in pixels (where the marks wrap)
    bool inside_set = false; // the inside of a hollow has a colour of its own
    PlantRole inside = PlantRole::bark;
    bool caster = false;     // it throws its shade on what lies under it (a cap, a plate, a shelf)
    uint64_t seed = 0;       // of its marks
};

// The painter of solids: they are built of their surfaces, sampled finer than a pixel and put where they are nearer
// than what is drawn (the painter's own depth: Layer::near), so that painted limbs and solids hide each other
// rightly; their shading is done when all are put (shade_solids), from the normal of what shows.
class SolidPainter {
public:
    SolidPainter(const Lens& lens, Layer& L, std::vector<SolidHit>& hits, std::vector<SolidItem>& items, bool shadow);
    // A new solid; returns its number.
    int item(const SolidItem& it);
    // A body along a path: its nodes (with their half thickness), its cross-section, and how it ends: at its first
    // node it is closed if `closed_start`; at its last, by `top`. Its pixels are those of the limb `limb` (or of no
    // limb, -1). A hollow body is open from its top down to its foot; `cup` opens a closed one at its top, so deep.
    void body(int owner, const std::vector<LimbNode>& path, const BodySection& section, double turn, StemTop top, bool closed_start, double cup = 0);
    // A pad: a flat ellipsoid along a path from its foot to its tip, as wide as the path's nodes say.
    void pad(int owner, const P3& foot, const P3& tip, double half_wide, double half_thick, double face);
    // A part of the other kinds, as it is placed.
    void part(int owner, const PartBody& b, const PlantPart& kind, FeatureRng r, double detail);
    // Fins, a bulb, a mound.
    void foot(int owner, const FootBody& f, FootKind kind);
    // One point of a surface: where it is, its normal, where on the surface.
    void put(int owner, const P3& p, double nx, double ny, double nz, double u, double v, int face, int inner);
    // A line of threads (an orb): one pixel wide, at its depth.
    void thread(int owner, const P3& a, const P3& b);

private:
    // A cross-section (an outline: 0 round, 1 square, 2 flat, 3 ribbed, 4 a polygon of n faces, 5 a half round) swept
    // along a path; `hollow`: the share of it that is open (0: none); `squash`: how deep it is, in shares of its width.
    void sweep(int owner, const std::vector<LimbNode>& path, int shape, int n, double k, double hollow, double twist, double turn, StemTop top, double cup, double squash);
    const Lens& lens_;
    Layer& L_;
    std::vector<SolidHit>& hits_;
    std::vector<SolidItem>& items_;
    bool shadow_;
    double step_;  // between two samples, in tiles
};

// Shades the solids that show: their tones by the light (a glow by its middle, a crystal face by face), their marks,
// the streaks and joints of a bark; then thorns on their outlines. `dusk`: what glows is brighter.
// `a`: what depth counts for in the view (the way to the viewer).
void shade_solids(const Scale& S, Sprite& s, Layer& L, const std::vector<SolidHit>& hits, const std::vector<SolidItem>& items, const Style& style, bool dusk, double a);

// ---------------------------------------------------------------- marks --

// The layout of a mark over a surface w x h pixels (around it, along it), 1 where the mark's colour shows: streaks
// by the streak automaton, rings and ribs at even steps, bands by an elementary rule, spots by a majority rule run a
// few steps, scales in offset rows, veins by aggregation. (Thorns are drawn on outlines: none here.)
Grid mark_layout(const PlantMark& m, int w, int h, const Scale& S, FeatureRng r);
// Thorns on the outline of the pixels of `whose` (a part or a body): short spikes outward, in the mark's colour.
void thorns(const Scale& S, Sprite& s, Layer& L, int16_t whose, const PlantMark& m, FeatureRng r);

// One individual, as a sprite (flora_draw.cpp).
struct PlantMeasures {
    int limbs = 0, limbs_drawn = 0, thinnest = 0, masses = 0, masses_drawn = 0, tiers = 0, tiers_drawn = 0, bodies = 0, bodies_drawn = 0;
    // what shows of it in the end: stems of which two pixels of bark show, masses of which five pixels show, tiers of
    // which three do; and its pixels of bark and of leaf
    int stems = 0, stems_clear = 0, masses_clear = 0, tiers_clear = 0, bark = 0, leaf = 0, fruit = 0;
    int arms = 0, arms_clear = 0;  // the arms that leave its stems, and those of which two pixels of bark show
    int body_px = 0, arm_px = 0, foot_px = 0, mark_px = 0;
    std::vector<int> part_px;
    int pieces = 0;       // with what floats by design held to what carries it
    bool floats = false;
    double height = 0;
    bool stands = false;  // something of it that stands on the ground is drawn there (or it floats by design)
};
Sprite draw_individual(const Scale& S, const PlantRecord& rec, const Skeleton& sk, FeatureRng r, View view, Dress dress, const Style& style, int* radius, PlantMeasures* measures, bool dusk = false);

}  // namespace spritegen::tiles::detail
