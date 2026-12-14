// Tile generator: plants as records (see flora.hpp): what the files of the
// flora share with the detail layer (private).
//
// flora_grow.cpp grows the skeleton of an individual, in tiles and in three
// dimensions: stems, arms, and where the parts sit. flora_draw.cpp shows it
// through a view at a tile size and paints it with the kit of
// details_trees.cpp: limbs as strokes of bark, masses of leaf clumps, tiers
// of boughs, their shadows.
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
    bool roots_end = false;  // ... and where it ends (an arch)
    bool forked = false;   // arms grow from its tip
    bool spike = false;    // not an arm: the upright axis of a stack of tiers over a top or a tip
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

struct Skeleton {
    std::vector<Limb> limbs;
    std::vector<MassBody> masses;
    std::vector<TierStack> tiers;
    std::vector<WildTop> wilds;
    double scale = 1;       // of this individual against one in the middle of its species
    double girth = 0;       // of its (first) stem at the foot, in tiles
    double span = 0;        // arches: the width of the round that holds all their feet
    bool dark = false;      // of a darker kind
    bool fruit = false;     // it bears fruit
    // what it reaches, in tiles from the foot (limbs with their thickness, masses, tiers)
    double left = 0, right = 0, top = 0, front = 0, back = 0;
};

// The individual `individual` of a species (0 to kIndividuals - 1: two small ones, four in the middle, two
// large). `size`: where in the range of heights it stands, 0 to 1; below 0, where its number puts it.
Skeleton grow_plant(const PlantRecord& rec, FeatureRng r, int individual, double size = -1);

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
void draw_crown(Sprite& s, const Crown& k, FeatureRng r, const Style& style, const Grid* before = nullptr);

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
void draw_tiers(const Scale& S, Sprite& s, Grid& body, FeatureRng r, const std::vector<TierShape>& tiers, int first, PlantRole role, double sag, const Style& style, bool snowy);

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

// ---------------------------------------------------------------- the set --

// The ramp of a bark.
uint8_t bark_ramp(PlantRole role);
// What shows of the inside of a close stack of tiers, between its boughs: the dark of their colour.
Ink tier_inside(PlantRole role);

// The species of a set: every individual in the dresses it is scattered in. `kind`: the number of the first
// species in the set's table of kinds.
void make_flora(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S, View view, const std::vector<FloraEntry>& flora, int kind);

// The rule by which a species is scattered, from its record (the strings are the record's own).
KindRule flora_rule(const PlantRecord& rec, View view);

// How large a species is, by the individuals of the set of the seed 0 and its largest one as it is grown: its
// picture so wide and so tall, in tiles (with kReachMargin for the leaves that reach beyond the bodies of its
// masses); and how many parts (masses and tiers) and limbs its largest individual has.
constexpr double kReachMargin = 0.3;
struct PlantReach {
    double wide = 0, tall = 0;
    int parts = 0, limbs = 0;
};
PlantReach plant_reach(const PlantRecord& rec);

// One individual, as a sprite (flora_draw.cpp).
struct PlantMeasures {
    int limbs = 0, limbs_drawn = 0, thinnest = 0, masses = 0, masses_drawn = 0, tiers = 0, tiers_drawn = 0;
    // what shows of it in the end: stems of which two pixels of bark show, masses of which five pixels show, tiers of
    // which three do; and its pixels of bark and of leaf
    int stems = 0, stems_clear = 0, masses_clear = 0, tiers_clear = 0, bark = 0, leaf = 0, fruit = 0;
    int arms = 0, arms_clear = 0;  // the arms that leave its stems, and those of which two pixels of bark show
    double height = 0;
    bool stands = false;  // something of it that stands on the ground is drawn there
};
Sprite draw_individual(const Scale& S, const PlantRecord& rec, const Skeleton& sk, FeatureRng r, View view, Dress dress, const Style& style, int* radius, PlantMeasures* measures);

}  // namespace spritegen::tiles::detail
