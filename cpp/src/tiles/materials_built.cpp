// Tile generator: more built grounds in full colour: a mosaic, a floor of
// glazed tiles, roofs of shingles, dressed stone (a paved floor, and a
// rampart with battlements) and the half-timbered wall of a house.
#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// ================================================================ mosaic ==
//
// Small stones, two pixels to a stone, laid in panels. A panel is as wide as
// a tile and has a corner of the map in its middle: a floor whose edges lie
// in the middle of tiles (a straight ground) is made of whole panels. Around
// each runs a line of dark stones, and where four panels meet there is a
// knot of colour. Inside the line a sandpile draws the figure:
//
//   * grains dropped on the middle of an empty table topple, four at a time
//     and one to each side, until no cell holds four: a rosette;
//   * or the table holds the identity of its sandpile group: a quilt of
//     squares within squares.
//
// The grains that a cell is left with are the colour of its stone. Which of
// a design's figures a panel shows is the panel's own (see Layout::box_id):
// on a map with several corner codes the panels of a floor differ.
//
// Every stone is a shade off its neighbours now and then, and its lower
// right pixel lies in the shadow of the joint.

namespace mosaic {
enum Ramps { kBed, kMarble, kBlack, kRed, kOchre, kBlue, kMoss };
enum Kinds : uint8_t { kGap = 0, kStone = 1 };
const int kPitch = 2;   // pixels to a stone
const int kCell = 16;   // stones to a panel, each way
const int kField = 12;  // of them to the figure
const int kFigures = 6; // figures to a design

struct Design {
    bool identity;          // the figure is the identity of the sandpile group; else grains dropped on the middle
    int size[kFigures];     // the side of the table (identity), or the number of grains: one of these to a panel
    uint8_t ramp[4];        // the stone of a cell with 0, 1, 2, 3 grains
    uint8_t frame;          // the line around a panel
    uint8_t knot;           // the stones where four panels meet
};

const Design kDesigns[] = {
    {false, {120, 150, 180, 210, 240, 280}, {kMarble, kBlack, kOchre, kRed}, kBlack, kRed},
    {true, {12, 10, 12, 8, 10, 12}, {kMarble, kBlack, kOchre, kRed}, kBlack, kOchre},
    {false, {140, 170, 200, 230, 260, 300}, {kMarble, kBlue, kRed, kOchre}, kBlue, kRed},
    {true, {12, 12, 10, 8, 12, 10}, {kBlack, kBlue, kMarble, kOchre}, kBlack, kBlue},
};
constexpr int kDesignCount = static_cast<int>(sizeof kDesigns / sizeof kDesigns[0]);

// The same for smaller tiles. 16: stones of a pixel, the panels and figures
// of 32. 24: stones of two pixels, panels of 12 and figures of 8, their
// sandpiles in proportion.
struct Dims {
    int pitch, cell, field;
};
Dims dims_of(const Scale& S) { return S.pick(Dims{1, kCell, kField}, Dims{kPitch, 12, 8}, Dims{kPitch, kCell, kField}); }

// The figures of a design: field x field cells of 0 to 3 grains (a field of 12 or 8).
const Grid& figure(int design, int which, int field) {
    const auto make = [](int n) {
        std::vector<std::vector<Grid>> out;
        for (const Design& d : kDesigns) {
            std::vector<Grid> figures;
            for (const int at12 : d.size) {
                if (!d.identity) {
                    figures.push_back(sandpile_drop(n, n, n == kField ? at12 : (at12 * n * n + kField * kField / 2) / (kField * kField)));
                    continue;
                }
                // a smaller table lies in the middle of the field
                const int size = n == kField ? at12 : std::max(4, (at12 * n + kField / 2) / kField);
                const Grid id = sandpile_identity(size, size);
                const int off = (n - size) / 2;
                Grid g(n, n);
                for (int y = 0; y < size; ++y)
                    for (int x = 0; x < size; ++x) g.at(off + x, off + y) = id.get(x, y);
                figures.push_back(std::move(g));
            }
            out.push_back(std::move(figures));
        }
        return out;
    };
    static const std::vector<std::vector<Grid>> of12 = make(kField), of8 = make(8);
    return (field == kField ? of12 : of8)[static_cast<std::size_t>(design)][static_cast<std::size_t>(which)];
}

const char* stone_name(uint8_t ramp) {
    static const char* const kNames[] = {"mortar", "marble", "black", "red", "ochre", "blue", "moss"};
    return kNames[ramp];
}
}  // namespace mosaic

const int kMosaicDesigns = mosaic::kDesignCount;

std::string mosaic_design(int design) {
    using namespace mosaic;
    const Design& d = kDesigns[((design % kDesignCount) + kDesignCount) % kDesignCount];
    const int lo = *std::min_element(d.size, d.size + kFigures), hi = *std::max_element(d.size, d.size + kFigures);
    std::string text = d.identity ? "the sandpile identity on tables of " + std::to_string(lo) + " to " + std::to_string(hi) + " cells a side"
                                  : "sandpiles of " + std::to_string(lo) + " to " + std::to_string(hi) + " grains dropped on the middle";
    return text + "; " + stone_name(d.ramp[1]) + ", " + stone_name(d.ramp[2]) + " and " + stone_name(d.ramp[3]) + " on " + stone_name(d.ramp[0]);
}

Inks mosaic_inks(const Tint& t) {
    const double j = hue_jitter(t, "mosaic_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.600, 0.030, 75));             // the bed of mortar
        k.add(ramp_of(t, Stuff::stone, 0.855, 0.030, 86 + j, 0.9));    // marble
        k.add(ramp_of(t, Stuff::stone, 0.360, 0.022, 268 + j, 0.9));   // black stone
        k.add(ramp_of(t, Stuff::brick, 0.560, 0.105, 36 + j, 0.9));    // red: fired clay
        k.add(ramp_of(t, Stuff::brick, 0.745, 0.100, 80 + j, 0.9));    // ochre
        k.add(ramp_of(t, Stuff::dye, 0.560, 0.075, 222 + j, 0.9));     // blue glass
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.570, 0.032, 64));
        k.add(ramp_of(t, Stuff::stone, 0.835, 0.034, 78 + j, 0.9));    // a warmer limestone
        k.add(ramp_of(t, Stuff::stone, 0.340, 0.026, 285 + j, 0.9));
        k.add(ramp_of(t, Stuff::brick, 0.520, 0.095, 28 + j, 0.9));
        k.add(ramp_of(t, Stuff::brick, 0.715, 0.090, 72 + j, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.540, 0.070, 198 + j, 0.9));     // sea-green glass
    }
    k.add(moss_ramp(t));
    return k;
}

Canvas draw_mosaic(Layout& L, const Where& where) {
    using namespace mosaic;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const int which = static_cast<int>(where.design % static_cast<uint64_t>(kDesignCount));
    const Design& d = kDesigns[which];
    const Dims D = dims_of(L.scale());
    const int kPitch = D.pitch, kCell = D.cell, kField = D.field;  // (the lattice of this size of tile)
    const Grid chance = L.noise(1);
    // Weather. Where the damp stays the floor loses its stones, in patches:
    // on a sixteenth of a worn floor and an eighth of an old one. Around a
    // patch the stones are loose, and one is missing here and there. Moss
    // takes the bed in the middle of a patch. Away from the damp the floor
    // is stained.
    const int weather = std::clamp(where.weather, 0, 2);
    Weather W;
    Grid holes;
    if (weather > 0) {
        const LifeRule anneal = life_rule("B4678/S35678");
        W = weather_of(L, weather, L.blobs(3, anneal, 0.5, 30), 20);
        holes = L.blobs(4, anneal, 0.5, 30);
        const Grid fewer = L.blobs(5, anneal, 0.5, 30);
        for (std::size_t i = 0; i < holes.v.size(); ++i) holes.v[i] = holes.v[i] && fewer.v[i] && W.damp.v[i];
    }
    // the first pixel of the stone that pixel x (or y) belongs to
    const auto first_x = [&](int x) { return x - ((x + L.ox()) - floor_div(x + L.ox(), kPitch) * kPitch); };
    const auto first_y = [&](int y) { return y - ((y + L.oy()) - floor_div(y + L.oy(), kPitch) * kPitch); };
    const auto gone = [&](int x, int y) {
        if (weather == 0) return false;
        const int sx = first_x(x), sy = first_y(y);
        const bool beside = at(holes, sx - kPitch, sy) || at(holes, sx + kPitch, sy) || at(holes, sx, sy - kPitch) || at(holes, sx, sy + kPitch);
        return at(W.chance, sx, sy) < (at(holes, sx, sy) ? 236 : (beside ? (weather == 1 ? 64 : 96) : (weather == 1 ? 2 : 5)));
    };
    Canvas c(w, h, Ink{kBed, 3, kGap}, wrap);
    std::map<std::pair<int, int>, int> shown;  // per panel: which of the design's figures
    const int rim = (kCell - kField) / 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int sx = first_x(x), sy = first_y(y);
            const int lx = x - sx, ly = y - sy;  // position in the stone
            if (gone(x, y)) {
                // the bed, in the shadow of the stones that still stand above it and to its left
                const bool under = (ly == 0 && !gone(x, y - 1)) || (lx == 0 && !gone(x - 1, y));
                c.set(x, y, Ink{kBed, static_cast<uint8_t>(under ? 2 : 4), kGap});
                continue;
            }
            const int tx = floor_div(x + L.ox(), kPitch), ty = floor_div(y + L.oy(), kPitch);
            const int px = floor_div(tx + kCell / 2, kCell), py = floor_div(ty + kCell / 2, kCell);  // the panel
            const int cx = tx + kCell / 2 - px * kCell, cy = ty + kCell / 2 - py * kCell;            // position in it, in stones
            const int ring = std::min(std::min(cx, kCell - 1 - cx), std::min(cy, kCell - 1 - cy));
            uint8_t ramp = kMarble;
            if (ring == 0) {
                if ((cx == 0 || cx == kCell - 1) && (cy == 0 || cy == kCell - 1)) ramp = d.knot;
            } else if (ring < rim) {
                ramp = d.frame;
            } else {
                auto it = shown.find({px, py});
                if (it == shown.end()) {
                    // the figure fills a box around the corner of the map in the middle of the panel
                    const int bx = sx - (cx - rim) * kPitch, by = sy - (cy - rim) * kPitch;
                    const uint64_t id = L.box_id(2, bx, by, kField * kPitch, kField * kPitch);
                    it = shown.emplace(std::make_pair(px, py), static_cast<int>((id >> 8) % kFigures)).first;
                }
                ramp = d.ramp[figure(which, it->second, kField).get(cx - rim, cy - rim) & 3];
            }
            const int r = at(chance, sx, sy);
            int tone = kMidTone + (r < 36 ? -1 : (r >= 220 ? 1 : 0));
            if (kPitch > 1 && lx == kPitch - 1 && ly == kPitch - 1) tone -= 1;
            if (weather > 0 && at(W.stain, x, y) != 0) tone -= 1;
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kStone});
        }
    if (weather == 0) return c;
    // The moss, on the bed that it grows on.
    Grid green(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (gone(x, y) && gone(x - kPitch, y) && gone(x + kPitch, y) && gone(x, y - kPitch) && gone(x, y + kPitch)) {
                const int sx = first_x(x), sy = first_y(y);
                if (at(W.thick, sx, sy) != 0) green.v[static_cast<std::size_t>(y) * w + x] = 2;
                else if (at(W.swell, sx, sy) >= (weather == 1 ? 2 : 1)) green.v[static_cast<std::size_t>(y) * w + x] = 1;
            }
    const auto moss = [&](int x, int y) { return at(green, x, y) != 0; };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!moss(x, y) || !covered(x, y)) continue;  // (a detail shows wherever it is drawn: only on the floor, then)
            const bool lit = !moss(x - 1, y) || !moss(x, y - 1), dark = !moss(x + 1, y) || !moss(x, y + 1);
            c.set(x, y, Ink{kMoss, moss_tone(lit, dark, false, false, at(green, x, y) == 2, at(W.speckle, x, y)), kCrisp});
        }
    return c;
}

// ========================================================== glazed tiles ==
//
// A floor of square tiles, sixteen pixels with their joint: two to a tile of
// the map each way, counted from the world's origin. The figure on a tile is
// grown by an automaton in which a cell lives by the parity of its
// neighbours: Replicator (B1357/S1357, eight neighbours), or its kin on four
// neighbours and the cell itself (B13/S024V). Such a rule copies whatever it
// starts from in all directions; run from one cell, or from four or five,
// for three or six steps on a small table, it leaves an ornament with all
// the symmetries of the square. The table has a cell to a pixel, or to two
// (its middle row and column then keep to one: the figure keeps its axes).
//
// A design is one figure in two glazes. Every other tile may be plain fired
// clay, or have the two glazes changed over. Each tile is lit along its top
// and left edges and shaded along the others, a shade off its neighbours now
// and then, and some catch the light.

namespace glazed {
enum Ramps { kGrout, kCream, kCobalt, kClay, kGreen, kOchre, kMoss };
enum Kinds : uint8_t { kJoint = 0, kFace = 1 };
const int kSlab = 16;        // a tile with its joint
const int kSide = kSlab - 1; // the tile

struct Design {
    const char* rule;
    uint8_t start;   // what the automaton starts from: 0 one cell, 1 a plus of five, 2 a ring of four, 3 a saltire of five
    uint8_t steps;
    uint8_t px;      // pixels to a cell: 1 or 2
    uint8_t ground, figure;
    uint8_t other;   // every other tile: 0 like the first, 1 plain (of ramp `plain`), 2 the two glazes changed over
    uint8_t plain;
};

const Design kDesigns[] = {
    {"B13/S024V", 2, 3, 2, kCream, kCobalt, 1, kClay},
    {"B1357/S1357", 1, 3, 1, kCream, kCobalt, 2, kClay},
    {"B1357/S1357", 0, 3, 2, kClay, kCream, 0, kClay},
    {"B13/S024V", 1, 6, 1, kCream, kGreen, 1, kClay},
    {"B13/S024V", 0, 3, 2, kCream, kGreen, 2, kClay},
    {"B13/S024V", 2, 3, 2, kClay, kOchre, 0, kClay},
};
constexpr int kDesignCount = static_cast<int>(sizeof kDesigns / sizeof kDesigns[0]);

const char* const kStarts[] = {"one cell", "a plus", "a ring", "a saltire"};
const char* const kGlazes[] = {"mortar", "cream", "cobalt", "clay", "green", "ochre", "moss"};

// The figure of a design, a pixel to a cell of the grid: kSide x kSide (on
// smaller tiles, side x side: 11 or 7; at 7 a cell is always a pixel).
Grid grow(const Design& d, int kSide) {
    const int px = kSide < 11 ? 1 : d.px;
    const int cells = px == 1 ? kSide : (kSide - 1) / 2;  // 15, or 7 with a margin of a pixel
    const int mid = cells / 2;
    static const int8_t kCells[4][5][2] = {
        {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}},
        {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}},
        {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 0}},
        {{0, 0}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}},
    };
    Grid table(cells, cells);
    for (const auto& cell : kCells[d.start]) table.at(mid + cell[0], mid + cell[1]) = 1;
    table = life_like(table, life_rule(d.rule), d.steps, false);
    // two pixels to a cell, one to the middle cell: 2 2 2 1 2 2 2, with a pixel clear at either end
    const auto cell_of = [&](int p) {
        if (px == 1) return p;
        if (p < 1 || p > kSide - 2) return -1;
        const int q = p - 1;
        return q < 2 * mid ? q / 2 : (q == 2 * mid ? mid : (q + 1) / 2);
    };
    Grid out(kSide, kSide);
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            const int cx = cell_of(x), cy = cell_of(y);
            out.at(x, y) = cx >= 0 && cy >= 0 && table.get(cx, cy) != 0;
        }
    return out;
}

const Grid& figure(int design, int side) {
    const auto make = [](int n) {
        std::vector<Grid> out;
        for (const Design& d : kDesigns) out.push_back(grow(d, n));
        return out;
    };
    static const std::vector<Grid> of15 = make(kSide), of11 = make(11), of7 = make(7);
    return (side == kSide ? of15 : (side == 11 ? of11 : of7))[static_cast<std::size_t>(design)];
}

// A crack from the left edge of a tile to the right: how far it lies below its row in each column.
const int8_t kCrack[3][kSide] = {
    {0, 0, 0, 1, 1, 1, 0, 0, -1, -1, 0, 0, 1, 1, 1},
    {0, 1, 1, 1, 2, 2, 3, 3, 3, 2, 2, 2, 3, 3, 4},
    {0, 0, -1, -1, -1, -2, -2, -1, -1, 0, 0, 0, -1, -1, -1},
};
}  // namespace glazed

const int kGlazedDesigns = glazed::kDesignCount;

std::string glazed_design(int design) {
    using namespace glazed;
    const Design& d = kDesigns[((design % kDesignCount) + kDesignCount) % kDesignCount];
    std::string text = std::string(d.rule) + " from " + kStarts[d.start] + ", " + std::to_string(d.steps) + " steps; " + kGlazes[d.figure] + " on " + kGlazes[d.ground];
    if (d.other == 1) text += std::string(", chequered with plain ") + kGlazes[d.plain];
    if (d.other == 2) text += ", and the two changed over on every other tile";
    return text;
}

Inks glazed_inks(const Tint& t) {
    const double j = hue_jitter(t, "glazed_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.420, 0.022, 60));             // the joints
        k.add(ramp_of(t, Stuff::dye, 0.870, 0.032, 92, 0.9));          // cream glaze
        k.add(ramp_of(t, Stuff::dye, 0.440, 0.105, 262 + j, 0.9));     // cobalt
        k.add(ramp_of(t, Stuff::brick, 0.585, 0.095, 40 + j, 0.9));    // fired clay, unglazed
        k.add(ramp_of(t, Stuff::dye, 0.520, 0.075, 165 + j, 0.9));     // copper green
        k.add(ramp_of(t, Stuff::dye, 0.750, 0.095, 82 + j, 0.9));      // ochre
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.400, 0.022, 50));
        k.add(ramp_of(t, Stuff::dye, 0.850, 0.036, 84, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.420, 0.095, 245 + j, 0.9));     // a greyer blue
        k.add(ramp_of(t, Stuff::brick, 0.545, 0.090, 30 + j, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.500, 0.070, 180 + j, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.720, 0.090, 74 + j, 0.9));
    }
    k.add(moss_ramp(t));
    return k;
}

Canvas draw_glazed(Layout& L, const Where& where) {
    using namespace glazed;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const int which = static_cast<int>(where.design % static_cast<uint64_t>(kDesignCount));
    const Design& d = kDesigns[which];
    const Scale S = L.scale();
    const int kSlab = S.T / 2, kSide = kSlab - 1;  // (two to a tile of any size)
    const Grid& fig = figure(which, kSide);
    const Grid fleck = L.noise(1);
    // Weather. Tiles crack from side to side and lose their corners; one
    // that broke was replaced by a plain one. Where the damp stays, the
    // floor is stained, and moss grows out of the joints.
    const int weather = std::clamp(where.weather, 0, 2);
    Weather W;
    Grid green(w, h);  // moss: 0 none, 1 a cushion, 2 thick
    if (weather > 0) {
        W = weather_of(L, weather, L.blobs(3, life_rule("B4678/S35678"), 0.5, 30), 20);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const int wx = x + L.ox(), wy = y + L.oy();
                const int lx = wx - floor_div(wx, kSlab) * kSlab, ly = wy - floor_div(wy, kSlab) * kSlab;
                const int deep = lx == kSlab - 1 || ly == kSlab - 1 ? 0 : std::min(std::min(lx + 1, kSlab - 1 - lx), std::min(ly + 1, kSlab - 1 - ly));  // from the nearest joint
                if (moss_at(W, i, deep, moss_reach(W, i))) green.v[i] = W.thick.v[i] ? 2 : 1;
            }
    }
    const auto moss = [&](int x, int y) { return at(green, x, y) != 0; };
    Canvas c(w, h, Ink{kGrout, 2, kJoint}, wrap);
    std::map<std::pair<int, int>, uint64_t> ids;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int sx = floor_div(wx, kSlab), sy = floor_div(wy, kSlab);
            const int lx = wx - sx * kSlab, ly = wy - sy * kSlab;  // position in the tile: 15 x 15, then the joint
            if (lx == kSlab - 1 || ly == kSlab - 1) {
                // darker under a tile than beside one
                c.set(x, y, Ink{kGrout, static_cast<uint8_t>(ly == kSlab - 1 ? 2 : 3), kJoint});
                continue;
            }
            auto it = ids.find({sx, sy});
            if (it == ids.end()) it = ids.emplace(std::make_pair(sx, sy), L.box_id(1, x - lx, y - ly, kSlab, kSlab)).first;
            const uint64_t id = it->second;
            const bool odd = ((sx + sy) & 1) != 0;
            const uint64_t age = weather > 0 ? mix64(id ^ 0x9E3779B97F4A7C15ULL) : 0;
            const bool replaced = weather > 0 && static_cast<int>(age % 100) < (weather == 1 ? 5 : 12);
            const bool plain = replaced || (odd && d.other == 1);
            const bool on = !plain && fig.get(lx, ly) != 0;
            const uint8_t ramp = plain ? d.plain : ((odd && d.other == 2) != on ? d.figure : d.ground);
            const bool left = lx == 0, right = lx == kSide - 1, top = ly == 0, bottom = ly == kSide - 1;
            // a corner has broken off
            const int corner = static_cast<int>((id >> 40) & 3);
            if ((corner & 1 ? right : left) && (corner & 2 ? bottom : top) && static_cast<int>((id >> 30) % 100) < (weather == 0 ? 8 : (weather == 1 ? 22 : 40))) {
                c.set(x, y, Ink{kGrout, 3, kJoint});
                continue;
            }
            // one tile in eight is a tone lighter, one in eight a tone darker
            int tone = kMidTone + ((id >> 8) % 8 == 0 ? -1 : ((id >> 8) % 8 == 7 ? 1 : 0));
            const bool cracked = weather > 0 && static_cast<int>((age >> 8) % 100) < (weather == 1 ? 8 : 20) &&
                                 ly == S.px(4) + static_cast<int>((age >> 16) % static_cast<uint64_t>(S.px(6))) + kCrack[(age >> 24) % 3][lx * 15 / kSide] * kSide / 15;
            // the face: lit along the top and left, shaded along the bottom and right; a glazed one may catch the light
            if (cracked) tone -= 2;
            else if (top || (left && !bottom)) tone += 1;
            else if (bottom || right) tone -= 1;
            else if (ramp != kClay && (id >> 44) % 3 == 0 && lx + ly == S.px(5) && lx >= 1 && lx <= S.px(4)) tone += 2;
            else {
                // fired clay is mottled; a glaze has a pinhole here and there
                const int f = at(fleck, x, y);
                if (ramp == kClay) tone += f < 20 ? -1 : (f >= 244 ? 1 : 0);
                else if (f < 4) tone -= 1;
            }
            if (weather > 0) {
                if (at(W.stain, x, y) != 0 && !top && !cracked) --tone;  // damp
                if (moss(x - 1, y) || moss(x, y - 1)) --tone;            // in the shadow of the moss
            }
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kFace});
        }
    // The moss, on top of what it grows on.
    if (weather > 0)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!moss(x, y) || !covered(x, y)) continue;  // (a detail shows wherever it is drawn: only on the floor, then)
                const bool lit = !moss(x - 1, y) || !moss(x, y - 1), dark = !moss(x + 1, y) || !moss(x, y + 1);
                const bool joint = c.get(x, y).kind == kJoint;
                c.set(x, y, Ink{kMoss, moss_tone(lit, dark, joint, joint, at(green, x, y) == 2, at(W.speckle, x, y)), kCrisp});
            }
    return c;
}

// ============================================================== shingles ==
//
// A roof of shingles: split wood, slate, or fired clay. They lie in courses,
// every course half a shingle to the side of the one above it and over its
// upper part: one sees the lower end of each, lit along its edge, and the
// shadow that it throws on the course below. Pantiles are half-rounds that
// lie in columns instead, each over the end of the next.
//
// On two of the roofs some shingles are of another colour, and an automaton
// says which: every shingle takes after the two that lie on it, and holds
// their sum modulo 2 (slate: Pascal's triangle in odd and even, which is
// rule 90 read on the staggered courses) or modulo 4 (clay: three glazes).
// It starts from one shingle and runs down the roof on a ring four shingles
// wide: a pennant, and in the third course after its base all shingles add
// up to nothing, so that it starts again, a tile further down.
//
// The courses are counted like those of the thatch, so that the eaves of a
// roof on a wall nine pixels high are the lower edge of a course. A roof
// ends in a ridge along its top and in boards down its sides.

namespace shingles {
enum Ramps {
    kWoodDark, kWood, kWoodPale, kWoodOld,
    kSlateDark, kSlate, kSlatePale, kSlateOld, kSlateRed,
    kClayDark, kClay, kClayPale, kClayOld, kGreen, kYellow,
    kMoss
};
enum Kinds : uint8_t { kGap = 0, kShingle = 1 };
// (a shingle with the gap beside it is a quarter of a tile wide: 8 pixels at 32)
const int kRing = 4;   // shingles to a tile: the ring that a figure is grown on
const int kEaves = 5;  // (see the thatch)
enum Shape : uint8_t { kSquare, kRound, kPantile };

struct Design {
    const char* name;
    uint8_t first;    // of the ramps of its stuff: the dark under the shingles; three shades of shingle follow
    uint8_t h;        // rows to a course: 8 or 4
    Shape shape;      // of the lower end of a shingle
    bool grain;       // split wood: a dark line along the grain now and then
    uint8_t mod;      // the figure: 0 none; else a shingle holds the sum, modulo this, of the two that lie on it
    uint8_t ramp[3];  // the shingles that hold 1, 2, 3
};

const Design kDesigns[] = {
    {"shakes of split wood", kWoodDark, 8, kRound, true, 0, {0, 0, 0}},
    {"slates", kSlateDark, 4, kRound, false, 0, {0, 0, 0}},
    {"slates, with pennants of red slate (sums modulo 2)", kSlateDark, 4, kRound, false, 2, {kSlateRed, kSlateRed, kSlateRed}},
    {"clay tiles", kClayDark, 4, kRound, false, 0, {0, 0, 0}},
    {"clay tiles, some glazed green, yellow and brown (sums modulo 4)", kClayDark, 4, kRound, false, 4, {kGreen, kYellow, kClayDark}},
    {"pantiles", kClayDark, 8, kPantile, false, 0, {0, 0, 0}},
};
constexpr int kDesignCount = static_cast<int>(sizeof kDesigns / sizeof kDesigns[0]);

// What every shingle of the ring holds, course by course down one tile.
Grid grow(const Design& d) {
    const int courses = 32 / d.h;
    Grid g(kRing, courses);
    if (d.mod == 0) return g;
    g.at(1, 0) = 1;
    // (a course lies half a shingle to the right of the one above it, and the next to the left again)
    for (int row = 1; row < courses; ++row)
        for (int k = 0; k < kRing; ++k) g.at(k, row) = static_cast<uint8_t>((g.get(k, row - 1) + g.get(row & 1 ? k + 1 : k - 1, row - 1)) % d.mod);
    return g;
}

const Grid& figure(int design) {
    static const std::vector<Grid> all = [] {
        std::vector<Grid> out;
        for (const Design& d : kDesigns) out.push_back(grow(d));
        return out;
    }();
    return all[static_cast<std::size_t>(design)];
}
}  // namespace shingles

const int kShingleDesigns = shingles::kDesignCount;

std::string shingles_design(int design) {
    using namespace shingles;
    return kDesigns[((design % kDesignCount) + kDesignCount) % kDesignCount].name;
}

Inks shingles_inks(const Tint& t) {
    const double j = hue_jitter(t, "shingles_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::wood, 0.300, 0.040, 40 + j));          // wood: the dark under the shakes
        k.add(ramp_of(t, Stuff::wood, 0.560, 0.070, 58 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.600, 0.060, 66 + j, 0.9));     // a paler shake
        k.add(ramp_of(t, Stuff::wood, 0.520, 0.062, 50 + j, 0.9));     // an older one
        k.add(ramp_of(t, Stuff::stone, 0.260, 0.025, 265));            // slate
        k.add(ramp_of(t, Stuff::stone, 0.500, 0.035, 262 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.535, 0.030, 250 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.465, 0.040, 275 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.500, 0.055, 15 + j, 0.9));    // red slate
        k.add(ramp_of(t, Stuff::brick, 0.300, 0.050, 25));             // clay
        k.add(ramp_of(t, Stuff::brick, 0.580, 0.115, 38 + j, 0.9));
        k.add(ramp_of(t, Stuff::brick, 0.620, 0.105, 46 + j, 0.9));
        k.add(ramp_of(t, Stuff::brick, 0.540, 0.110, 30 + j, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.470, 0.070, 158 + j, 0.9));     // green glaze
        k.add(ramp_of(t, Stuff::dye, 0.670, 0.100, 76 + j, 0.9));      // yellow glaze
    } else {
        k.add(ramp_of(t, Stuff::wood, 0.290, 0.030, 50 + j));          // wood, greyed by the weather
        k.add(ramp_of(t, Stuff::wood, 0.540, 0.045, 64 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.585, 0.038, 72 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.495, 0.040, 56 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.250, 0.022, 250));            // a greener slate
        k.add(ramp_of(t, Stuff::stone, 0.480, 0.030, 232 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.515, 0.026, 218 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.445, 0.034, 246 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.480, 0.050, 350 + j, 0.9));   // purple slate
        k.add(ramp_of(t, Stuff::brick, 0.290, 0.045, 20));
        k.add(ramp_of(t, Stuff::brick, 0.550, 0.100, 32 + j, 0.9));
        k.add(ramp_of(t, Stuff::brick, 0.590, 0.092, 40 + j, 0.9));
        k.add(ramp_of(t, Stuff::brick, 0.510, 0.096, 24 + j, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.450, 0.065, 176 + j, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.650, 0.092, 70 + j, 0.9));
    }
    k.add(moss_ramp(t));
    return k;
}

Canvas draw_shingles(Layout& L, const Where& where) {
    using namespace shingles;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const int which = static_cast<int>(where.design % static_cast<uint64_t>(kDesignCount));
    const Design& d = kDesigns[which];
    const Grid& fig = figure(which);
    // (smaller tiles: four shingles to a tile, as many courses, the eaves where their wall takes the roof)
    const Scale S = L.scale();
    const int kW = S.T / 4, kEaves = S.pick(2, 3, shingles::kEaves);
    const int H = d.h * S.T / 32;
    const bool pantile = d.shape == kPantile;
    // Weather. A shingle is gone here and there; where the damp stays the
    // roof is stained, and moss grows out from under the courses.
    const int weather = std::clamp(where.weather, 0, 2);
    Weather W;
    Grid green(w, h);  // moss: 0 none, 1 a cushion, 2 thick
    // position of a pixel in its shingle, and which shingle that is
    struct At {
        int row, col, lx, ly;
    };
    const auto place = [&](int x, int y) {
        const int wx = x + L.ox(), wy = y + L.oy();
        At a;
        a.row = floor_div(wy + kEaves, H);
        a.ly = wy + kEaves - a.row * H;
        const int shift = !pantile && (a.row & 1) ? kW / 2 : 0;
        a.col = floor_div(wx - shift, kW);
        a.lx = wx - shift - a.col * kW;
        return a;
    };
    if (weather > 0) {
        W = weather_of(L, weather, L.blobs(3, life_rule("B4678/S35678"), 0.5, 30), 20);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const At a = place(x, y);
                // (from under the course above, and out of the gaps)
                const int deep = a.lx == (pantile ? 0 : kW - 1) ? 0 : a.ly;
                if (moss_at(W, i, deep, moss_reach(W, i))) green.v[i] = W.thick.v[i] ? 2 : 1;
            }
    }
    const auto moss = [&](int x, int y) { return at(green, x, y) != 0; };
    Canvas c(w, h, Ink{d.first, 3, kGap}, wrap);
    std::map<std::pair<int, int>, uint64_t> ids;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const At a = place(x, y);
            auto it = ids.find({a.row, a.col});
            if (it == ids.end()) it = ids.emplace(std::make_pair(a.row, a.col), L.box_id(1, x - a.lx, y - a.ly, kW, H)).first;
            const uint64_t id = it->second;
            const uint64_t age = weather > 0 ? mix64(id ^ 0x9E3779B97F4A7C15ULL) : 0;
            if (weather > 0 && static_cast<int>(age % 100) < (weather == 1 ? 1 : 4)) {
                // gone: one sees the course under it, in the shadow of the course
                // above, and the gap between two of its shingles
                const bool seam = pantile ? a.lx == kW / 2 : a.lx == kW / 2 - 1;
                const int tone = a.ly == 0 ? 1 : (seam || a.ly == 1 ? 2 : 3);
                c.set(x, y, Ink{static_cast<uint8_t>(d.first + 1), static_cast<uint8_t>(tone), kGap});
                continue;
            }
            const int holds = fig.get(a.col, a.row);
            const int pick = static_cast<int>(id % 100), old = weather == 0 ? 80 : (weather == 1 ? 70 : 58);
            const uint8_t ramp = holds ? d.ramp[holds - 1] : static_cast<uint8_t>(d.first + (pick < 56 ? 1 : (pick < old ? 2 : 3)));
            // one shingle in ten is a tone lighter, one in ten a tone darker
            int tone = kMidTone + ((id >> 8) % 10 == 0 ? -1 : ((id >> 8) % 10 == 9 ? 1 : 0));
            if (holds && ramp == d.first) tone += 1;  // (the dark glaze is the ramp of the dark, lighter)
            bool gap = false;
            if (pantile) {
                // a half-round: lit on its left flank, in shade on its right; the valley between two
                static const int8_t kRound[8] = {0, 1, 1, 0, 0, -1, -1, -2};
                static const int8_t kRound24[6] = {0, 1, 0, 0, -1, -2};
                static const int8_t kRound16[4] = {0, 1, -1, -2};
                gap = a.lx == 0;
                tone += S.pick(kRound16, kRound24, kRound)[a.lx];
                if (a.ly == 0) tone -= 1;                             // under the end of the tile above
                else if (a.ly == H - 1 && a.lx <= kW / 2) tone += 1;  // its own thick end
            } else {
                gap = a.lx == kW - 1 || (d.shape == kRound && a.ly == H - 1 && (a.lx == 0 || a.lx == kW - 2));
                if (a.ly == 0) tone -= 2;                            // in the shadow of the course above
                else if (a.ly == 1 && H >= 6) tone -= 1;
                else if (a.ly == H - 1) tone += 1;                   // the lower edge catches the light
                else if (a.lx == 0 && H >= 6) tone += 1;
                else if (d.grain && a.lx > 1 && a.lx < kW - 2 && (id >> (16 + a.lx)) % 7 == 0) tone -= 1;
            }
            if (gap) {
                c.set(x, y, Ink{ramp, static_cast<uint8_t>(a.ly == 0 ? 1 : 2), kGap});
                continue;
            }
            if (weather > 0) {
                if (at(W.stain, x, y) != 0 && a.ly > 0) --tone;
                if (moss(x - 1, y) || moss(x, y - 1)) --tone;  // in the shadow of the moss
            }
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kShingle});
        }
    // Where the roof ends. Along its top runs the ridge: a row of capping
    // pieces, lit, with a joint every eight pixels and a shadow on the first
    // course. Down its sides run boards.
    if (where.cover) {
        const uint8_t dark = d.first, cap = static_cast<uint8_t>(d.first + 2), main = static_cast<uint8_t>(d.first + 1);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!covered(x, y)) continue;
                const int wx = x + L.ox(), q = S.T / 4;
                const bool joint = ((wx % q) + q) % q == S.px(3);
                const bool wide = !S.small();  // (small tiles: boards and a ridge a pixel narrower)
                if (!covered(x - 1, y)) c.set(x, y, Ink{dark, 4, kGap});
                else if (!covered(x + 1, y)) c.set(x, y, Ink{dark, 2, kGap});
                else if (wide && !covered(x - 2, y)) c.set(x, y, Ink{dark, 6, kGap});
                else if (wide && !covered(x + 2, y)) c.set(x, y, Ink{dark, 4, kGap});
                else if (!covered(x, y - 1)) c.set(x, y, joint ? Ink{dark, 4, kGap} : Ink{cap, 7, kShingle});
                else if (wide && !covered(x, y - 2)) c.set(x, y, joint ? Ink{dark, 3, kGap} : Ink{cap, 6, kShingle});
                else if (!covered(x, y - (wide ? 3 : 2))) c.set(x, y, Ink{main, 3, kShingle});
            }
    }
    // The moss, on top of what it grows on.
    if (weather > 0)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!moss(x, y) || !covered(x, y)) continue;  // (a detail shows wherever it is drawn: only on the roof, then)
                const bool lit = !moss(x - 1, y) || !moss(x, y - 1), dark = !moss(x + 1, y) || !moss(x, y + 1);
                const bool joint = c.get(x, y).kind == kGap;
                c.set(x, y, Ink{kMoss, moss_tone(lit, dark, joint, joint, at(green, x, y) == 2, at(W.speckle, x, y)), kCrisp});
            }
    return c;
}

// ========================================================= dressed stone ==
//
// Stone cut to blocks. From above it is a floor of square flags, sixteen
// pixels with their joint, every row half a flag to the side of the last.
// From the front (as the face of raised ground) it is a wall in courses four
// pixels high, in its own shade.
//
// The second design is a rampart: the same stone with battlements. Merlons
// eight pixels wide stand eight apart, counted so that a wall whose ends lie
// in the middle of tiles (a straight ground) has half a merlon at either
// end, where the next side takes it up. Along the north side one sees their
// tops and their backs, along the two others their tops and their south
// faces. The south side is the front of the wall: there the merlons stand
// against the wall-walk, and the material leaves the gaps between them
// without colour, for the walk behind them to show (see Face::masonry in
// terrain.hpp). The rows of the front are counted for a wall nine pixels
// high.

namespace ashlar {
enum Ramps { kJoint, kStone, kPale, kWarm, kMoss, kNone, kShade };
enum Kinds : uint8_t { kGap = 0, kBlock = 1 };
const int kFlag = 16;    // a flag with its joint
// (a block of the front with its joint is half a tile long: 16 pixels at 32)
const int kCourse = 4;   // rows to a course of the front
// (A face nine pixels high begins on row 11 of every tile, at 32: the tops of its merlons; two rows below, the sills
// of the gaps between them. The battlements are the first course, five rows.)
// Where along a side a pixel is: 0 to 7 on a merlon, 8 to 15 in a gap (for
// 32-pixel tiles; for others a merlon and a gap are each a quarter of a tile).
inline int along(int at, int q = 16) { return (((at + q / 4) % q) + q) % q; }

// The rows and lengths of other sizes of tile. A face is as high as raised
// ground of that size stands (see terrain.hpp): its battlements are smaller.
struct Dims {
    int flag, len, course;  // a flag, a block of the front, a course
    int top, wall, end;     // the first row of the face, the sills of the gaps, the first row below the battlements
    int q;                  // a merlon and a gap
    int crown, back, side;  // seen from above: rows of a merlon's top and of its back, columns of one down a side
};
Dims dims_of(const Scale& S) {
    const int cover = S.pick(2, 3, 5), top = S.T / 2 - cover;
    const int wall = top + S.pick(1, 2, 2);
    return {S.T / 2, S.T / 2, S.pick(2, 3, kCourse), top, wall, wall + S.pick(1, 2, 3), S.T / 2, S.pick(1, 2, 2), S.pick(1, 1, 2), S.pick(2, 2, 3)};
}

// a crack down a flag: how far it lies to the right of its column in each row
const int8_t kCrack[3][kFlag - 1] = {
    {0, 0, 1, 1, 0, 0, -1, -1, 0, 0, 1, 1, 1, 0, 0},
    {0, 1, 1, 2, 2, 3, 3, 3, 2, 2, 3, 4, 4, 4, 5},
    {0, -1, -1, -2, -1, -1, -2, -3, -3, -2, -3, -3, -4, -4, -4},
};
}  // namespace ashlar

const int kAshlarDesigns = 2;

std::string ashlar_design(int design) { return (design & 1) ? "a rampart: the same stone with battlements where it ends" : "a floor of flags"; }

Inks ashlar_inks(const Tint& t) {
    const double j = hue_jitter(t, "ashlar_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.360, 0.020, 265));            // the joints
        k.add(ramp_of(t, Stuff::stone, 0.680, 0.020, 250 + j, 0.9));   // grey stone
        k.add(ramp_of(t, Stuff::stone, 0.720, 0.018, 240 + j, 0.9));   // a paler block
        k.add(ramp_of(t, Stuff::stone, 0.690, 0.018, 85 + j, 0.9));    // a warmer one
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.370, 0.030, 50));
        k.add(ramp_of(t, Stuff::stone, 0.700, 0.042, 78 + j, 0.9));    // sandstone
        k.add(ramp_of(t, Stuff::stone, 0.740, 0.038, 84 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.690, 0.050, 64 + j, 0.9));
    }
    k.add(moss_ramp(t));
    k.add(Ramp{});  // no colour: between the battlements of a front
    // the stone of a front, in its own shade
    k.add(world_of(t) == 0 ? ramp_of(t, Stuff::stone, 0.530, 0.030, 262 + j, 0.9) : ramp_of(t, Stuff::stone, 0.540, 0.050, 62 + j, 0.9));
    return k;
}

Canvas draw_ashlar(Layout& L, const Where& where) {
    using namespace ashlar;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const bool rampart = (where.design & 1) != 0;
    const Grid fleck = L.noise(1);
    const Scale S = L.scale();
    const Dims D = dims_of(S);
    const int kFlag = D.flag, kLen = D.len, kCourse = D.course, kTop = D.top, kWall = D.wall, q = D.q;  // (of this size of tile)
    std::map<std::pair<int, int>, uint64_t> ids;
    // a block's stone, and its tone: one in eight is a tone lighter, one in eight a tone darker
    const auto stone = [](uint64_t id) { return static_cast<uint8_t>(id % 100 < 70 ? kStone : (id % 100 < 92 ? kPale : kWarm)); };
    const auto shift_of = [](uint64_t id) { return (id >> 8) % 8 == 0 ? -1 : ((id >> 8) % 8 == 7 ? 1 : 0); };
    if (where.front) {
        // The front: courses, every other one half a block to the side.
        Canvas c(w, h, Ink{kJoint, 2, kGap}, wrap);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int wx = x + L.ox(), wy = y + L.oy();
                const int fy = ((wy % S.T) + S.T) % S.T;
                if (rampart && fy >= kTop && fy < D.end) {
                    // The battlements. A merlon: the edge of its top, in the
                    // light, and its front, lit on the left and dark on the
                    // right. A gap: the walk shows through it; then the
                    // edge of the sill, and the front under it, in the
                    // shadow of the merlon to its left.
                    const int m = along(wx, q);
                    if (m < q / 2) {
                        if (fy == kTop) c.set(x, y, Ink{kPale, 7, kBlock});
                        else c.set(x, y, Ink{kShade, static_cast<uint8_t>(m == 0 ? 6 : (m == q / 2 - 1 ? 3 : 5)), kBlock});
                    } else if (fy < kWall) {
                        c.set(x, y, Ink{kNone, kMidTone, kGap});
                    } else if (fy == kWall) {
                        c.set(x, y, Ink{kStone, static_cast<uint8_t>(m == q / 2 ? 4 : 6), kBlock});
                    } else {
                        c.set(x, y, Ink{kShade, static_cast<uint8_t>(m == q / 2 ? 4 : 5), kBlock});
                    }
                    continue;
                }
                const int row = floor_div(wy - kWall, kCourse), ly = wy - kWall - row * kCourse;
                const int shift = (row & 1) ? kLen / 2 : 0;
                const int col = floor_div(wx - shift, kLen), lx = wx - shift - col * kLen;
                if (ly == kCourse - 1) continue;  // the joint under the course
                if (lx == kLen - 1) {
                    c.set(x, y, Ink{kJoint, 3, kGap});
                    continue;
                }
                auto it = ids.find({row, col});
                if (it == ids.end()) it = ids.emplace(std::make_pair(row, col), L.box_id(2, x - lx, y - ly, kLen, kCourse)).first;
                const uint64_t id = it->second;
                // lit along its upper edge
                const int tone = kMidTone + shift_of(id) + (ly == 0 ? 1 : 0) + (lx == kLen - 2 ? -1 : 0);
                c.set(x, y, Ink{kShade, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kBlock});
            }
        return c;
    }
    // Weather. Flags crack; where the damp stays they are stained, and moss
    // grows out of the joints.
    const int weather = std::clamp(where.weather, 0, 2);
    Weather W;
    Grid green(w, h);  // moss: 0 none, 1 a cushion, 2 thick
    struct At {
        int row, col, lx, ly;
    };
    const auto place = [&](int x, int y) {
        const int wx = x + L.ox(), wy = y + L.oy();
        At a;
        a.row = floor_div(wy, kFlag);
        a.ly = wy - a.row * kFlag;
        const int shift = (a.row & 1) ? kFlag / 2 : 0;
        a.col = floor_div(wx - shift, kFlag);
        a.lx = wx - shift - a.col * kFlag;
        return a;
    };
    if (weather > 0) {
        W = weather_of(L, weather, L.blobs(3, life_rule("B4678/S35678"), 0.5, 30), 20);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const At a = place(x, y);
                const int deep = a.lx == kFlag - 1 || a.ly == kFlag - 1 ? 0 : std::min(std::min(a.lx + 1, kFlag - 1 - a.lx), std::min(a.ly + 1, kFlag - 1 - a.ly));
                if (moss_at(W, i, deep, moss_reach(W, i))) green.v[i] = W.thick.v[i] ? 2 : 1;
            }
    }
    const auto moss = [&](int x, int y) { return at(green, x, y) != 0; };
    Canvas c(w, h, Ink{kStone, 2, kGap}, wrap);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const At a = place(x, y);
            if (a.lx == kFlag - 1 || a.ly == kFlag - 1) {
                // the joints are fine: a line of shade, darker under a flag than beside one
                c.set(x, y, Ink{kStone, static_cast<uint8_t>(a.ly == kFlag - 1 ? 2 : 3), kGap});
                continue;
            }
            auto it = ids.find({a.row, a.col});
            if (it == ids.end()) it = ids.emplace(std::make_pair(a.row, a.col), L.box_id(1, x - a.lx, y - a.ly, kFlag, kFlag)).first;
            const uint64_t id = it->second;
            const uint64_t age = weather > 0 ? mix64(id ^ 0x9E3779B97F4A7C15ULL) : 0;
            const bool left = a.lx == 0, right = a.lx == kFlag - 2, top = a.ly == 0, bottom = a.ly == kFlag - 2;
            // a corner has broken off
            const int corner = static_cast<int>((id >> 40) & 3);
            if ((corner & 1 ? right : left) && (corner & 2 ? bottom : top) && static_cast<int>((id >> 30) % 100) < (weather == 0 ? 10 : (weather == 1 ? 24 : 40))) {
                c.set(x, y, Ink{kStone, 2, kGap});
                continue;
            }
            int tone = kMidTone + shift_of(id);
            const bool cracked = weather > 0 && static_cast<int>((age >> 8) % 100) < (weather == 1 ? 10 : 24) &&
                                 a.lx == S.px(5) + static_cast<int>((age >> 16) % static_cast<uint64_t>(S.px(5))) + kCrack[(age >> 24) % 3][a.ly * 15 / (kFlag - 1)] * (kFlag - 1) / 15;
            // the flag: lit along the top and left, shaded along the bottom and right, pitted here and there
            if (cracked) tone -= 2;
            else if (top || (left && !bottom)) tone += 1;
            else if (bottom || right) tone -= 1;
            else if (at(fleck, x, y) < 10) tone -= 1;
            if (weather > 0) {
                if (at(W.stain, x, y) != 0 && !top && !cracked) --tone;  // damp
                if (moss(x - 1, y) || moss(x, y - 1)) --tone;            // in the shadow of the moss
            }
            c.set(x, y, Ink{stone(id), static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kBlock});
        }
    // The battlements of a rampart, where it ends: along the north side and
    // down the two others. (Its south side is a front.) They stand on the
    // flags, and their shadow falls on the walk.
    if (rampart && where.cover)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!covered(x, y)) continue;
                const int wx = x + L.ox(), wy = y + L.oy();
                // how far it is to the edge: 1 on the outermost pixel, 0 if the edge is not near
                // (at 32: two rows of a merlon's top and two of its back, three columns down a side; fewer on smaller tiles)
                const int deep = D.crown + D.back;  // the rows of a merlon seen from above
                int north = 0, west = 0, east = 0;
                for (int k = deep + 1; k >= 1; --k)
                    if (!covered(x, y - k)) north = k;
                for (int k = D.side + 1; k >= 1; --k)
                    if (!covered(x - k, y)) west = k;
                for (int k = D.side; k >= 1; --k)
                    if (!covered(x + k, y)) east = k;
                const bool side = (west >= 1 && west <= D.side) || east >= 1;
                if (north >= 1 && north <= deep) {
                    // a merlon: its top, and its back; a gap: the sill, lower and in the shade of the merlons, and its back
                    const int m = side ? 3 * q / 16 : along(wx, q);
                    if (m < q / 2) {
                        if (north <= D.crown) c.set(x, y, Ink{kPale, static_cast<uint8_t>(north == 1 ? 7 : 6), kBlock});
                        else c.set(x, y, Ink{kShade, static_cast<uint8_t>((north == D.crown + 1 ? 6 : 5) + (m == 0 ? 1 : (m == q / 2 - 1 ? -1 : 0))), kBlock});
                    } else if (north <= D.crown) {
                        c.set(x, y, Ink{kStone, static_cast<uint8_t>(m == q / 2 ? 4 : 5), kBlock});
                    } else if (north == D.crown + 1) {
                        c.set(x, y, Ink{kShade, 5, kBlock});
                    } else {
                        c.tone(x, y, -1);  // (the shadow of the sill)
                    }
                } else if (side) {
                    // a merlon: its top; a gap: the south face of the merlon above it, then the sill
                    const int m = along(wy, q);
                    const bool lit = west == 1 || east == D.side;  // the column on the side of the light
                    if (m < q / 2) c.set(x, y, Ink{kPale, static_cast<uint8_t>(lit ? 7 : 6), kBlock});
                    else c.set(x, y, m < q / 2 + D.crown ? Ink{kShade, 5, kBlock} : Ink{kStone, static_cast<uint8_t>(lit ? 6 : 5), kBlock});
                } else if (north == deep + 1 ? along(wx, q) < q / 2 : west == D.side + 1) {
                    c.tone(x, y, -1);  // the shadow of the battlements on the walk
                }
            }
    // The moss, on top of what it grows on.
    if (weather > 0)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!moss(x, y) || !covered(x, y)) continue;  // (a detail shows wherever it is drawn: only on the stone, then)
                const bool lit = !moss(x - 1, y) || !moss(x, y - 1), dark = !moss(x + 1, y) || !moss(x, y + 1);
                const bool joint = c.get(x, y).kind == kGap;
                c.set(x, y, Ink{kMoss, moss_tone(lit, dark, joint, joint, at(green, x, y) == 2, at(W.speckle, x, y)), kCrisp});
            }
    return c;
}

// ================================================= a half-timbered wall ==
//
// The wall of a house: a frame of dark beams filled in with plaster. Posts
// stand sixteen pixels apart, and a sill beam runs under every storey. Some
// panels have a window, and some a brace from the sill to a post. It is
// made to be the wall under a roof (the face of raised ground): the rows are
// counted so that a wall nine pixels high stands on a sill and shows the
// lower half of a storey, windows and all.

namespace framed {
enum Ramps { kPlaster, kBeam, kPane };
enum Kinds : uint8_t { kWall = 0, kTimber = 1 };
// (half a tile from post to post, and from sill to sill; the first row of a panel an eighth of a tile down, a sill in
// the rows above it: 16 and 4 pixels at 32)
}  // namespace framed

Inks framed_inks(const Tint& t) {
    const double j = hue_jitter(t, "framed_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.860, 0.032, 88, 0.9));        // plaster
        k.add(ramp_of(t, Stuff::wood, 0.380, 0.050, 45 + j, 0.9));     // beams
        k.add(ramp_of(t, Stuff::dye, 0.400, 0.045, 245, 0.9));         // window panes
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.820, 0.045, 72, 0.9));        // a warmer plaster
        k.add(ramp_of(t, Stuff::wood, 0.400, 0.035, 55 + j, 0.9));     // beams gone grey
        k.add(ramp_of(t, Stuff::dye, 0.380, 0.040, 225, 0.9));
    }
    return k;
}

Canvas draw_framed(Layout& L, const Where&) {
    using namespace framed;
    const int w = L.w(), h = L.h();
    // (Smaller tiles: posts and sills a pixel thick on the smallest, two bays
    // to a tile, the rows counted for the wall of that size, smaller windows.)
    const Scale S = L.scale();
    const int kBay = S.T / 2, kFoot = S.T / 8, post = S.small() ? 1 : 2, sill = post;
    const int inner_w = kBay - post, inner_h = kBay - sill;
    struct Window {
        int x0, x1, y0, y1, glint;
    };
    const Window win = S.pick(Window{1, 5, 3, 6, 6}, Window{3, 7, 5, 9, 11}, Window{4, 9, 7, 12, 14});
    const Read at{L.wrap()};
    const Grid fleck = L.noise(1);
    // Large scale: the plaster is stained in patches.
    const Grid stained = L.blobs(2, life_rule("B5678/S45678"), 0.44, 10);
    Canvas c(w, h, Ink{kPlaster, kMidTone, kWall}, L.wrap());
    std::map<std::pair<int, int>, uint64_t> ids;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int bay = floor_div(wx + 1, kBay), lx = wx + 1 - bay * kBay;       // 0 and 1: the post
            const int storey = floor_div(wy - kFoot, kBay), r = wy - kFoot - storey * kBay;  // 0 to 13: the panel; 14 and 15: the sill
            if (r >= inner_h) {
                c.set(x, y, Ink{kBeam, static_cast<uint8_t>(r == inner_h ? 5 : 3), kTimber});
                continue;
            }
            if (lx < post) {
                c.set(x, y, Ink{kBeam, static_cast<uint8_t>(lx == 0 ? 5 : 4), kTimber});
                continue;
            }
            const int px = lx - post;  // 0 to 13
            auto it = ids.find({storey, bay});
            if (it == ids.end()) it = ids.emplace(std::make_pair(storey, bay), L.box_id(1, x - px, y - r, inner_w, inner_h)).first;
            const uint64_t id = it->second;
            const int pick = static_cast<int>(id % 100);
            if (pick >= 40 && pick < 70 && px >= win.x0 && px <= win.x1 && r >= win.y0 && r <= win.y1) {
                // a window: a frame, and panes that are dark but for the light on them
                if (px == win.x0 || px == win.x1 || r == win.y0 || r == win.y1) c.set(x, y, Ink{kBeam, static_cast<uint8_t>(r == win.y1 ? 5 : 4), kTimber});
                else c.set(x, y, Ink{kPane, static_cast<uint8_t>(px + r == win.glint || px + r == win.glint + 1 ? 6 : 3), kTimber});
                continue;
            }
            if ((pick >= 70 && pick < 85 && px == inner_w - 1 - r) || (pick >= 85 && px == r)) {
                c.set(x, y, Ink{kBeam, 4, kTimber});  // a brace
                continue;
            }
            // plaster: in the shadow of the post to its left and of the sill over it
            int tone = kMidTone;
            if (px == 0 || r == 0) tone -= 1;
            else if (at(stained, x, y) != 0) tone -= 1;
            else if (at(fleck, x, y) < 10) tone -= 1;
            c.set(x, y, Ink{kPlaster, static_cast<uint8_t>(tone), kWall});
        }
    return c;
}

}  // namespace spritegen::tiles
