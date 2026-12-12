// Tile generator: houses (see buildings.hpp).
//
// A house is drawn for tiles of S.T pixels. Its lengths are those of a house
// on tiles of 32 pixels, scaled: storeys, doors and windows, the pitch of its
// roof, the courses of its roofing and walls. What is a pixel or two at 32
// (frames, sills, beams, the eaves) is chosen for each size, and a house on
// tiles of 16 is drawn simpler: frames of a pixel, no second row of shade
// under a course of shingles, shutters without a middle board.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace {

// A storey is this many pixels of front on tiles of 32; the ground floor has the plinth.
const int kGroundFloor = 64, kUpperFloor = 54;
int front_height(const Scale& S, int storeys) { return storeys == 2 ? S.px(kGroundFloor) + S.px(kUpperFloor) : S.px(kGroundFloor); }

// The pitch of the roofs, rise over run. A house is seen in one projection
// (see buildings.hpp): a point z pixels above the ground at a depth gy is
// drawn on row gy - z. A roof along the front shows its near slope and,
// above its ridge, (1 - p) / 2 of its depth of the far slope (the rows above
// ridge_top). A gable that faces the front rises kPitch times half the width
// of the walls above the eaves, its roof running straight back up the screen
// from it: the ridge from the apex, the side eaves from the corners.
const double kPitch = 0.9;

// A gable facing the front: how high it is, and how far back its roof runs,
// in rows, so that the back of the ridge is the top of the rectangle. The
// roof must run back a tile and a half (decided on tiles of 32, so the same
// at every size); where the rectangle does not give it that, the house has
// its gable along the front instead.
int facing_gable(const Scale& S, int w) { return static_cast<int>(std::lround(kPitch * (S.T * w / 2 - S.px(4)))); }
int facing_depth(const Scale& S, int w, int h, int storeys) { return S.T * h - front_height(S, storeys + 1) - facing_gable(S, w); }
bool facing_fits(int w, int h, int storeys) { return facing_depth(Scale{}, w, h, storeys) >= 48; }

// =========================================================== geometry ==

// Where the parts of a house lie, in the pixels of its rectangle.
struct Geo {
    int W = 0, H = 0;
    int ov = 4;          // the roof reaches this far beyond the walls on either side
    int R = 0;           // the roof's height on screen: the front starts here
    int eave = 0;        // a roof along the front covers rows [0, eave)
    int lip = 2;         // ... and its edge hangs this many rows below that
    int ridge_top = 0, ridge_bot = 0;
    int x0 = 0, x1 = 0;  // the walls
    int shape = 0;       // 0 gable along the front, 1 hipped, 2 gable facing the front
    int xi = 0;          // hipped: how far the ridge stops short of either end
    int ya = 0, Gh = 0, D = 0;  // a gable facing the front: its apex, its height, how far back its ridge runs on screen
    double fall = 0;     // ... and how steeply its barge boards fall: pixels down per pixel out
    int bb = 2;          // ... the rows of its barge boards below barge(x)
    // how far column x is from the middle of the house (the two middle columns: 0)
    int d(int x) const { return x < W / 2 ? W / 2 - 1 - x : x - W / 2; }
    // the lower edge of a roof whose gable faces the front
    int barge(int x) const { return ya + static_cast<int>(std::lround(d(x) * fall)); }
    // the first row of the front (its wall, or its gable) in column x
    int front_top(int x) const { return shape == 2 ? barge(x) + bb : R; }
    // hipped: in row y the hip at the left end reaches to this column (exclusive)
    int hip(int y) const {
        if (shape != 1) return 0;
        if (y < ridge_top) return xi * y / std::max(1, ridge_top);
        if (y < ridge_bot) return xi;
        if (y < eave) return xi * (eave - 1 - y) / std::max(1, eave - 1 - ridge_bot);
        return 0;
    }
};

Geo geometry(const Scale& S, const Building& s) {
    Geo g;
    g.W = S.T * s.w;
    g.H = S.T * s.h;
    g.ov = S.px(4);
    g.lip = S.small() ? 1 : 2;
    g.bb = S.small() ? 1 : 2;
    // (a gable asked to face the front where its roof has no room to run back has turned to the front: see facing_fits)
    g.shape = s.shape == 2 && !facing_fits(s.w, s.h, s.storeys) ? 0 : s.shape;
    g.R = g.H - front_height(S, s.storeys + 1);
    g.eave = g.R + S.px(2);
    g.ridge_top = std::clamp(g.R / 8, S.px(5), S.px(9));
    g.ridge_bot = g.ridge_top + S.px(5);
    g.x0 = g.ov;
    g.x1 = g.W - g.ov;
    if (g.shape == 1) g.xi = std::max(S.px(4), std::min((g.eave - g.ridge_bot) * 3 / 4, g.W / 2 - S.px(16)));
    if (g.shape == 2) {
        g.Gh = facing_gable(S, s.w);
        g.ya = g.R - g.Gh;
        g.D = g.ya;
        g.fall = static_cast<double>(g.Gh) / (g.W / 2 - 1 - g.x0);
    }
    return g;
}

// ============================================================ roofing ==

// The slopes of a roof.
enum Surface { kNearSlope = 0, kFarSlope = 1, kLeftHip = 3, kRightHip = 4, kLeftSlope = 5, kRightSlope = 6 };

// The tone of a pixel of roofing from where it lies on its slope: v how far
// up from the eave, u along it. Courses run along the eave. In each the butt,
// toward the eave, catches the light, and the course above throws a shadow
// on its top (two rows of it where a course is high enough).
struct Roofing {
    int roof = 0;
    uint64_t seed = 0;
    int ch = 7, sw = 9;  // course height, shingle width
    int dash = 5;        // thatch: the rows of a dash of straw
    bool soft = true;    // a second, lighter row of shade under the course above
    const int* across = nullptr;  // pantiles: the tones across a tile, sw of them
    Grid patch;          // shingles of another age, in patches: a majority rule over the shingles
    Roofing(const Scale& S, const Building& b) : roof(b.roof), seed(b.seed) {
        ch = S.px(roof == 0 ? 7 : (roof == 1 ? 6 : (roof == 2 ? 8 : 9)));
        sw = S.px(roof == 0 ? 9 : (roof == 1 ? 10 : 8));
        dash = S.px(5);
        soft = ch >= 5;
        // a crest and a trough across each pantile: lit on its left flank, in shade on its right
        static const int k8[8] = {4, 5, 6, 7, 6, 5, 4, 3}, k6[6] = {4, 5, 7, 6, 5, 3}, k4[4] = {4, 6, 5, 3};
        across = sw >= 8 ? k8 : (sw >= 6 ? k6 : k4);
        patch = life_like(random_grid(64, 64, 0.42, FeatureRng(seed, salt("roof_patches"))), life_rule("B5678/S45678"), 6);
    }
    struct Spot {
        int course, shingle, rr, lu;
    };
    Spot where(int surf, int u, int v) const {
        const int course = v / ch, rr = ch - 1 - v % ch;  // rr: 0 just under the course above, ch - 1 the butt
        const int off = static_cast<int>(hash3(seed, course, surf) % static_cast<uint64_t>(sw)) + (course % 2) * (sw / 2);
        const int uu = u + off;
        const int shingle = floor_div(uu, sw);
        return {course, shingle, rr, uu - shingle * sw};
    }
    int tone(int surf, int u, int v) const {
        const Spot s = where(surf, u, v);
        const uint64_t r = hash3(seed, s.course * 1000 + surf, s.shingle);
        const int older = patch.get(s.shingle + 23 * surf, s.course) ? -1 : 0;
        const int shift = ((r & 7) == 0 ? -1 : ((r & 7) == 1 ? 1 : 0)) + older;
        if (roof == 3) {
            // thatch: straws down the slope in dashes, staggered from one
            // column to the next, and soft lines where the courses are tied
            const int stagger = static_cast<int>(hash3(seed, u, 7 + surf) % static_cast<uint64_t>(dash));
            const uint64_t q = hash3(seed, u, (v + stagger) / dash + surf * 100);
            if (s.rr == 0) return (q & 1) ? 3 : 4;
            return ((q & 3) == 0 ? 4 : ((q & 3) == 1 ? 6 : 5)) + older;
        }
        if (roof == 2) {
            int t = across[s.lu] + older;
            if (s.rr == 0) t = std::min(t, 2);
            else if (s.rr == 1 && soft) t -= 1;
            else if (s.rr == ch - 1) t += 1;
            return t;
        }
        if (s.rr == 0) return 2;
        if (s.rr == 1 && soft) return 3;
        if (s.lu == 0) return 2;
        if (s.lu == 1) return 6 + std::min(0, shift);
        if (s.rr == ch - 1) return 6 + shift;
        int t = 5 + shift;
        if (roof == 0 && s.lu >= 2 && (hash3(seed, u, s.course) % 7) == 0) t -= 1;  // the grain of the shakes
        return t;
    }
    // A shingle that has come away, on an old roof: the batten shows in the dark under it.
    bool missing(int surf, int u, int v) const {
        if (roof >= 2) return false;
        const Spot s = where(surf, u, v);
        return hash3(seed ^ 0x5151, s.course * 1000 + surf, s.shingle) % 61 == 0 && s.rr >= 1 && s.rr < ch - 1;
    }
};

// ============================================================== front ==

struct Opening {
    int cx;           // its middle
    int top, bottom;  // rows [top, bottom)
    int half;         // half the width of its frame
    bool door = false, shutters = false, box = false, lit = false;
};

void timber_member(Pic& p, int x0, int y0, int x1, int y1, bool upright) {
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            int tone = 4;
            if (upright) tone = x == x0 ? 5 : (x == x1 - 1 ? 2 : 4);
            else tone = y == y0 ? 5 : (y == y1 - 1 ? 2 : 4);
            p.put(x, y, kBeam, tone);
        }
}

// (Tiles of 32: a frame of two rings of a pixel, shutters of two boards with
// battens, a sill of two rows, a box of flowers three rows high. Smaller
// tiles: a frame of one ring on tiles of 16, shutters of one board, a sill of
// a row; the rest in proportion.)
void window(const Scale& S, Pic& p, const Opening& o, const Building& s, uint64_t id) {
    const int x0 = o.cx - o.half, x1 = o.cx + o.half;  // the frame: [x0, x1)
    const uint8_t frame = s.wall == 1 ? kStonePale : kBeam;
    const uint8_t paint = static_cast<uint8_t>(kGreen + s.paint);
    const int fw = S.small() ? 1 : 2;   // the frame's rings
    const int head = S.px(2);           // rows of glass in the shade of the head
    if (o.shutters) {
        const int sw = S.pick(4, 5, 7), batten = S.px(3);
        for (int side = 0; side < 2; ++side) {
            const int a = side == 0 ? x0 - sw : x1;
            for (int y = o.top; y < o.bottom; ++y)
                for (int x = a; x < a + sw; ++x) {
                    const int u = x - a, v = y - o.top, span = o.bottom - o.top;
                    int tone = u == 0 ? 6 : (u == sw - 1 || (sw >= 6 && u == sw / 2) ? 3 : 5);
                    if (y == o.top) tone = 6;
                    if (y == o.bottom - 1) tone = 3;
                    if (u > 0 && u < sw - 1 && (v == batten || v == span - 1 - batten)) tone = 6;  // the battens
                    p.put(x, y, paint, tone);
                }
        }
    }
    for (int y = o.top; y < o.bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            if (x == x0 || x == x1 - 1 || y == o.top || y == o.bottom - 1) {
                p.put(x, y, frame, (x == x0 || y == o.top) ? 6 : 3);
                continue;
            }
            if (fw == 2 && (x == x0 + 1 || x == x1 - 2 || y == o.top + 1 || y == o.bottom - 2)) {
                p.put(x, y, frame, (x == x0 + 1 || y == o.top + 1) ? 5 : 4);
                continue;
            }
            const int gx = x - (x0 + fw), gy = y - (o.top + fw), gw = x1 - x0 - 2 * fw, gh = o.bottom - o.top - 2 * fw;
            if (gx == gw / 2 || gy == gh / 2) {
                p.put(x, y, frame, o.lit ? 3 : 6);  // the bars
                continue;
            }
            if (o.lit) {
                // lit from within: brightest in the lower panes, where the lamp is
                p.put(x, y, kLamp, gy < head ? 5 : (gy < gh / 2 ? 6 : 7));
                continue;
            }
            int tone = 2;
            if (gy < head) tone = 1;                                // in the shade of the head
            else if (gx < gw / 2 && gy < gh / 2) tone = 3;          // the upper left pane catches the sky
            if (gx > 0 && gx < gw / 2 && gy >= head && gy < gh / 2 && (gx + gy) % 7 == 3) tone = 6;  // a streak of light
            if ((id & 3) == 0 && gx >= gw / 2 + 1 && gy >= head && gx - gw / 2 - 1 < (gh - gy) / 3) tone = 0;  // a curtain
            p.put(x, y, kGlass, tone);
        }
    const int reach = S.px(2), rows = S.small() ? 1 : 2;  // the sill: how far it reaches out, its rows
    for (int x = x0 - reach; x < x1 + reach; ++x) {
        p.put(x, o.bottom, frame, 7);
        if (rows == 2) p.put(x, o.bottom + 1, frame, 4);
        p.shade(x, o.bottom + rows, -1);
    }
    if (o.box) {
        const int bh = S.px(3);  // the box's rows
        for (int x = x0; x < x1; ++x) {
            for (int k = 0; k < bh; ++k) p.put(x, o.bottom - bh + k, paint, k == 0 ? 5 : (k == bh - 1 ? 3 : 4));
            const uint64_t r = hash3(id, x, 1);
            const int high = S.px(2) + static_cast<int>(r % static_cast<uint64_t>(S.px(3)));
            for (int k = 1; k <= high; ++k) p.put(x, o.bottom - bh - k, kLeaf, k == high ? 6 : (k == 1 ? 3 : 4 + static_cast<int>((r >> 4) & 1)));
            if ((r >> 8) % 3 == 0) p.put(x, o.bottom - bh - high, kBloom, (r >> 12) & 1 ? 7 : 5);
        }
    }
}

// (Tiles of 32: posts of three pixels and a head of four, planks of six, a
// step of four rows. Smaller tiles in proportion; planks of five on tiles of
// 16, two to a leaf.)
void door(const Scale& S, Pic& p, const Opening& o, const Building& s, int H) {
    const int x0 = o.cx - o.half, x1 = o.cx + o.half;  // the frame, outside
    const uint8_t frame = s.wall == 1 ? kStonePale : kBeam;
    const uint8_t leaf = s.wall == 2 || s.wall == 3 ? static_cast<uint8_t>(kGreen + s.paint) : static_cast<uint8_t>(kBoard);
    const int span = o.bottom - o.top;
    const int post = S.px(3), lintel = S.px(4), plank = S.pick(5, S.px(6), 6), hinge = S.px(12);
    for (int y = o.top; y < o.bottom; ++y)
        for (int x = x0; x < x1; ++x) {
            const int u = x - x0, v = y - o.top;
            if (u < post || u >= x1 - x0 - post || v < lintel) {
                int tone = u == 0 || v == 0 ? 6 : ((u == x1 - x0 - 1 || (v == lintel - 1 && u >= post && u < x1 - x0 - post)) ? 2 : 4);
                if (u == 1 && v > 0) tone = 5;
                p.put(x, y, frame, tone);
                continue;
            }
            const int lu = u - post, lw = x1 - x0 - 2 * post;
            int tone = lu % plank == plank - 1 ? 2 : (lu % plank == 0 ? 5 : 4);  // planks
            if (v < lintel + S.px(2)) tone -= 2;  // the shade under the head
            else if (v < lintel + S.px(4)) tone -= 1;
            if (lu < S.px(2)) tone -= 1;  // and beside the post on the left
            if ((v == hinge || v == span - hinge) && lu < lw * 2 / 3) p.put(x, y, kIron, lu == lw * 2 / 3 - 1 ? 5 : 3);  // the hinges
            else if ((v == hinge + 1 || v == span - hinge + 1) && lu < lw * 2 / 3) p.put(x, y, leaf, tone - 2);
            else p.put(x, y, leaf, tone);
            if (lu == lw - S.px(4) && (v == span / 2 || v == span / 2 + 1)) p.put(x, y, kIron, v == span / 2 ? 6 : 2);  // the latch
        }
    const int reach = S.px(2), rows = S.px(4);
    for (int x = x0 - reach; x < x1 + reach; ++x)  // a step of stone before the door, on the ground
        for (int k = 0; k < rows; ++k) p.put(x, H + k, kStonePale, k == 0 ? 7 : (k == rows - 1 ? (rows > 2 ? 2 : 3) : (k == 1 ? 5 : 4)));
}

// ============================================================== house ==

// The front of a house, laid out before anything is drawn: its places for
// windows, an odd number, the door in the middle one; one to a tile (in the
// middles of the tiles of a front that is an odd number of tiles wide, on
// their borders for an even number), none too near the ends. Which of them
// have windows, on either floor, are rows of a rule that keeps a row its own
// mirror image. (The places, and so which have windows, are the same in
// tiles at every size.)
struct Plan {
    std::vector<int> slot;
    int rule = 90;
    std::vector<Opening> open;  // the door first
};

// The rows of the windows, up from the foot of the front: those of the ground floor, of the upper floor.
const int kLowTop = 46, kLowBottom = 22, kHighTop = 100, kHighBottom = 78;

Plan plan_front(const Scale& S, const Building& s, const Geo& g, FeatureRng& rng, bool dusk) {
    Plan plan;
    const int W = g.W, H = g.H, R = g.R, T = S.T;
    for (int k = 0; k <= s.w; ++k) {
        const int cx = s.w % 2 ? T / 2 + T * k : T * k;
        if (cx - T / 2 >= g.x0 + S.px(2) && cx + T / 2 <= g.x1 - S.px(2)) plan.slot.push_back(cx);
    }
    const std::vector<int>& slot = plan.slot;
    const int n = static_cast<int>(slot.size());
    const int mid = n / 2;
    plan.rule = rng.chance(0.5) ? 90 : 150;
    const int steps1 = 1 + rng.below(4);
    const int steps2 = 2 + rng.below(4);
    const uint64_t bits1 = rng.next();
    const uint64_t bits2 = rng.next();
    std::vector<uint8_t> row = symmetric_row(n, plan.rule, steps1, bits1);
    const std::vector<uint8_t> row2 = symmetric_row(n, plan.rule, steps2, bits2);
    int windows = 0;
    for (int i = 0; i < n; ++i) windows += i != mid && row[static_cast<std::size_t>(i)];
    if (windows == 0) std::fill(row.begin(), row.end(), 1);
    const bool shutters = s.wall != 1 && rng.chance(0.6);
    const bool boxes = rng.chance(0.5);
    const uint64_t lamp_bits = rng.next();
    const std::vector<uint8_t> lamps = symmetric_row(n, 150, 2, lamp_bits);
    // the ground floor, the upper one, a window in a gable that faces the front
    // (narrower windows on tiles of 16, so that they and their shutters keep to a tile)
    const int half = S.pick(4, 7, 9);
    plan.open.push_back({slot[static_cast<std::size_t>(mid)], H - S.px(48), H, S.px(14), true});
    for (int i = 0; i < n; ++i)
        if (i != mid && row[static_cast<std::size_t>(i)])
            plan.open.push_back({slot[static_cast<std::size_t>(i)], H - S.px(kLowTop), H - S.px(kLowBottom), half, false, shutters, boxes,
                                 dusk && (lamps[static_cast<std::size_t>(i)] || i % 2 == 1)});
    if (s.storeys == 1)
        for (int i = 0; i < n; ++i)
            if (row2[static_cast<std::size_t>(i)] || i == mid)
                plan.open.push_back({slot[static_cast<std::size_t>(i)], H - S.px(kHighTop), H - S.px(kHighBottom), half, false, shutters, boxes && i != mid,
                                     dusk && !lamps[static_cast<std::size_t>(i)]});
    // (a gable that faces the front is 40 pixels high at least on tiles of 32: there is always room for its window)
    if (g.shape == 2) plan.open.push_back({W / 2, R - S.px(26), R - S.px(8), S.px(7), false, false, false, dusk});
    return plan;
}

void draw_house(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame) {
    const Geo g = geometry(S, s);
    const int W = g.W, H = g.H, R = g.R, x0 = g.x0, x1 = g.x1, T = S.T;
    FeatureRng rng(s.seed, salt("house"));
    // the grids of the majority rules lie over the rectangle, read in
    // proportion on smaller tiles (the chimney's top, above it, reads them
    // around the torus)
    TorusLayout L = patches_of(s);
    const auto layout_at = [&](const Grid& grid, int x, int y) { return patch_at(S, grid, x, y); };
    const bool dusk = std::string_view(biome_of(tint).name) == "twilight";
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";

    const Plan plan = plan_front(S, s, g, rng, dusk);
    const std::vector<int>& slot = plan.slot;
    const int n = static_cast<int>(slot.size());
    const int rule = plan.rule;
    const int plinth = S.px(8);
    const int top_y = g.shape == 2 ? g.ya : R;  // the highest row of the front
    const auto in_front = [&](int x, int y) { return x >= x0 && x < x1 && y >= g.front_top(x) && y < H - plinth; };

    // ---- the wall
    const Grid masses = L.blobs(1, life_rule("B4678/S35678"), 0.42, 30);
    if (s.wall == 0) {
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x)
                if (in_front(x, y)) p.put(x, y, kPlaster, layout_at(masses, x, y) ? 5 : 6);
    } else if (s.wall == 1) {
        // courses of stone, from the foot up
        int y = H - plinth, course = 0;
        while (y > top_y) {
            const int ch = S.px(7) + static_cast<int>(hash3(s.seed, course, 99) % static_cast<uint64_t>(S.px(3)));
            const int top = std::max(top_y, y - ch);
            int x = x0 - static_cast<int>(hash3(s.seed, course, 7) % static_cast<uint64_t>(S.px(10))), stone = 0;
            while (x < x1) {
                const uint64_t r = hash3(s.seed, course, stone++);
                const int sw = S.px(10) + static_cast<int>(r % static_cast<uint64_t>(S.px(11)));
                const uint8_t ramp = (r >> 8) % 7 == 0 ? kStonePale : ((r >> 8) % 7 == 1 ? kStoneWarm : kStone);
                const int shift = static_cast<int>((r >> 16) % 3) - 1;
                for (int yy = top; yy < y; ++yy)
                    for (int xx = std::max(x, x0); xx < std::min(x + sw, x1); ++xx) {
                        if (!in_front(xx, yy)) continue;
                        if (yy == y - 1 || xx == x + sw - 1) {
                            p.put(xx, yy, kJoint, 3);
                            continue;
                        }
                        int tone = 5 + shift - (layout_at(masses, xx, yy) ? 1 : 0);
                        if (yy == top || !in_front(xx, yy - 1)) tone += 1;
                        else if (yy == y - 2) tone -= 1;
                        if (xx == x) tone += 1;
                        else if (xx == x + sw - 2) tone -= 1;
                        p.put(xx, yy, ramp, tone);
                    }
                x += sw;
            }
            y = top;
            ++course;
        }
        // quoins at the corners
        int qy = H - plinth, q = 0;
        while (qy > R) {
            const int top = std::max(R, qy - S.px(8));
            const int qw = q % 2 ? S.px(9) : S.px(15);
            for (int side = 0; side < 2; ++side)
                for (int yy = top; yy < qy; ++yy)
                    for (int k = 0; k < qw; ++k) {
                        const int xx = side == 0 ? x0 + k : x1 - 1 - k;
                        if (!in_front(xx, yy)) continue;
                        if (yy == qy - 1 || k == qw - 1) {
                            p.put(xx, yy, kJoint, 3);
                            continue;
                        }
                        int tone = yy == top ? 7 : (yy == qy - 2 ? 5 : 6);
                        if (k == 0) tone = side == 0 ? 7 : 4;
                        p.put(xx, yy, kStonePale, tone);
                    }
            qy = top;
            ++q;
        }
    } else if (s.wall == 2) {
        // (courses of four rows on tiles of 32, three on smaller ones; bricks in proportion)
        const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2;
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (!in_front(x, y)) continue;
                const int v = H - plinth - 1 - y;  // rows up from the plinth
                const int course = v / bc, lv = v % bc;
                const int u = x - x0 + (course % 2) * bond;
                const int brick = u / bl, lu = u % bl;
                if (lv == bc - 1 || lu == bl - 1) {
                    p.put(x, y, kMortar, 5);
                    continue;
                }
                const uint64_t r = hash3(s.seed, course, brick);
                const uint8_t ramp = r % 9 == 0 ? kBrickBurnt : (r % 9 == 1 ? kBrickOrange : kBrick);
                const int tone = (lv == bc - 2 ? 6 : (lv == 0 ? 4 : 5)) + ((r >> 8) % 3 == 0 ? -1 : 0) - (layout_at(masses, x, y) ? 1 : 0);
                p.put(x, y, ramp, tone);
            }
    } else {
        const int bh = S.px(6), gb = S.px(7), cb = S.px(4);  // a board; the gable's upright boards; the boards at the corners
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (!in_front(x, y)) continue;
                if (y < R) {
                    // the gable: upright boards with battens
                    const int lu = floor_mod(x - W / 2, gb);
                    p.put(x, y, kBoard, lu == 0 ? 6 : (lu == gb - 1 ? 3 : 5));
                    continue;
                }
                const int v = (H - plinth - 1 - y) % bh;  // from the foot of each board
                const int tone = v == bh - 1 ? 6 : (v == 0 ? 2 : (v == 1 && bh > 3 ? 4 : 5));
                const uint64_t r = hash3(s.seed, (H - plinth - 1 - y) / bh, x / S.px(40));
                p.put(x, y, (r & 3) == 0 ? kBoardPale : kBoard, tone - (layout_at(masses, x, y) && v > 1 ? 1 : 0));
            }
        for (int side = 0; side < 2; ++side)
            for (int y = R; y < H - plinth; ++y)
                for (int k = 0; k < cb; ++k) p.put(side == 0 ? x0 + k : x1 - cb + k, y, kBoardPale, k == 0 ? 6 : (k == cb - 1 ? 3 : 5));
    }
    {  // the plinth: a course of stones
        int x = x0, stone = 0;
        while (x < x1) {
            const uint64_t r = hash3(s.seed, 777, stone++);
            const int sw = S.px(9) + static_cast<int>(r % static_cast<uint64_t>(S.px(9)));
            for (int y = H - plinth; y < H; ++y)
                for (int xx = x; xx < std::min(x + sw, x1); ++xx) {
                    if (xx == x + sw - 1 || y == H - plinth) {
                        p.put(xx, y, kJoint, y == H - plinth ? 2 : 3);
                        continue;
                    }
                    int tone = y == H - plinth + 1 ? 6 : (y == H - 1 ? 3 : 5);
                    if (xx == x) tone += 1;
                    p.put(xx, y, kStone, tone - static_cast<int>((r >> 8) % 2));
                }
            x += sw;
        }
    }

    const std::vector<Opening>& open = plan.open;

    // ---- the frame of a framed house: posts, rails, braces
    if (s.wall == 0) {
        // corner posts, the others, the beams at the head and foot of a storey, the rails, the braces
        const int cp = S.px(4), ip = S.px(3), beam = S.px(4), rail = S.px(3), bt = S.px(3);
        const int sill_beam = H - plinth - beam;
        const int head = g.eave + g.lip;  // the first row under the eaves
        std::vector<int> posts = {x0, x1 - cp};
        for (int i = 0; i + 1 < n; ++i) posts.push_back((slot[static_cast<std::size_t>(i)] + slot[static_cast<std::size_t>(i + 1)]) / 2 - ip / 2);
        if (n > 0) {
            posts.push_back(slot.front() - T / 2 - ip / 2);
            posts.push_back(slot.back() + T / 2 - ip / 2);
        }
        std::sort(posts.begin(), posts.end());
        posts.erase(std::unique(posts.begin(), posts.end()), posts.end());
        posts.erase(std::remove_if(posts.begin(), posts.end(),
                                   [&](int x) { return x < x0 || x > x1 - cp || (x > x0 && x < x0 + S.px(6)) || (x < x1 - cp && x > x1 - S.px(10)); }),
                    posts.end());
        struct Storey {
            int top, bottom, lintel, sill;
        };
        std::vector<Storey> st;
        const int floor = H - S.px(kGroundFloor), jetty = S.px(5);  // the top of the ground floor; the beam the upper one stands on
        if (s.storeys == 0) st.push_back({head, sill_beam, H - S.px(kLowTop) - rail, H - S.px(kLowBottom)});
        else {
            st.push_back({floor, sill_beam, H - S.px(kLowTop) - rail, H - S.px(kLowBottom)});
            st.push_back({head, floor - jetty, H - S.px(kHighTop) - rail, H - S.px(kHighBottom)});
        }
        const auto brace = [&](int ax, int ay, int bx, int by) {
            const int len = std::max(std::abs(bx - ax), std::abs(by - ay));
            for (int k = 0; k <= len; ++k) {
                const int x = ax + (len ? (bx - ax) * k / len : 0), y = ay + (len ? (by - ay) * k / len : 0);
                for (int t = 0; t < bt; ++t)
                    if (in_front(x + t, y)) p.put(x + t, y, kBeam, t == 0 ? 5 : (t == bt - 1 ? 2 : 4));
            }
        };
        // which way the braces lean in each panel: two rows of the window's
        // rule, so that they are mirrored about the door as the windows are
        const int panels = static_cast<int>(posts.size()) - 1;
        const uint64_t brace_bits = rng.next();
        const std::vector<uint8_t> lean_a = symmetric_row(std::max(panels, 1), rule, 1, brace_bits);
        const std::vector<uint8_t> lean_b = symmetric_row(std::max(panels, 1), rule, 2, brace_bits >> 8);
        for (const Storey& f : st) {
            for (int k = 0; k < panels; ++k) {
                const int a = posts[static_cast<std::size_t>(k)] + (posts[static_cast<std::size_t>(k)] == x0 ? cp : ip), b = posts[static_cast<std::size_t>(k) + 1];
                bool has = false;
                for (const Opening& o : open) has = has || (o.cx >= a && o.cx < b && o.top < f.bottom && o.bottom > f.top);
                if (has) continue;
                const int code = lean_a[static_cast<std::size_t>(k)] * 2 + lean_b[static_cast<std::size_t>(k)];
                const bool left = (a + b) / 2 < W / 2;
                // 0: leaning out from the middle; 1: toward it; 2: a cross; 3: as 0
                const bool down_right = code == 1 ? !left : left;
                if (code == 2 || down_right) brace(a, f.top + beam, b - bt, f.bottom - 1);
                if (code == 2 || !down_right) brace(b - bt, f.top + beam, a, f.bottom - 1);
            }
            for (const int ry : {f.lintel, f.sill}) timber_member(p, x0, ry, x1, ry + rail, false);
            timber_member(p, x0, f.top, x1, f.top + beam, false);
        }
        if (s.storeys == 1) {
            timber_member(p, x0, floor - jetty, x1, floor, false);
            for (int x = x0 + S.px(5); x < x1 - S.px(5); x += S.px(8)) p.rect(x, floor - S.px(3), x + S.px(3), floor - 1, kBeam, 2);  // the ends of the joists
        }
        timber_member(p, x0, sill_beam, x1, sill_beam + beam, false);
        for (const int x : posts) timber_member(p, x, head, x + (x == x0 || x == x1 - cp ? cp : ip), sill_beam, true);
        if (g.shape == 2) {
            // the gable: a tie beam, a king post, and two struts out to the barge boards
            const int king = W / 2 - ip + 1;  // the king post's left column
            timber_member(p, x0, R, x1, R + beam, false);
            timber_member(p, king, g.ya, W / 2 + 1, R, true);
            const int q = (W / 2 - x0) / 2;
            brace(king - 1 - q, g.barge(W / 2 - 1 - q) + g.bb, king - bt + 1, R - 1);
            brace(W / 2 + q, g.barge(W / 2 + q) + g.bb, W / 2 + 1, R - 1);
        }
        // The plaster lies a little behind the timber, in its shade below it
        // and to its right. On an old house some has fallen away from the wattle.
        const Grid fallen = weather >= 2 ? L.blobs(2, life_rule("B4678/S35678"), 0.40, 30) : Grid(1, 1);
        for (int y = top_y; y < H - plinth; ++y)
            for (int x = x0; x < x1; ++x) {
                if (p.get(x, y).ramp != kPlaster) continue;
                if (weather >= 2 && layout_at(fallen, x, y)) {
                    const bool rim = p.get(x, y - 1).ramp != kWattle && p.get(x, y - 1).ramp == kPlaster;
                    p.put(x, y, kWattle, rim ? 2 : ((x + 2 * y) % 5 < 2 ? 3 : 5));
                    continue;
                }
                if (p.get(x, y - 1).ramp == kBeam || p.get(x - 1, y).ramp == kBeam) p.shade(x, y, -1);
            }
    }
    for (const Opening& o : open) {
        if (o.door) door(S, p, o, s, H);
        else window(S, p, o, s, hash3(s.seed, o.cx, o.top));
    }
    // ---- the roof
    const uint8_t r_main = s.roof == 0 ? kShake : (s.roof == 1 ? kSlate : (s.roof == 2 ? kClay : kThatch));
    const uint8_t r_dark = s.roof == 0 ? kShakeDark : (s.roof == 1 ? kSlateDark : (s.roof == 2 ? kClayDark : kThatchDark));
    const uint8_t board = s.roof == 3 ? r_dark : static_cast<uint8_t>(kBeam);
    const Roofing roofing(S, s);
    // which slope each pixel of the roof lies on, and where on it: for the moss
    Grid slope(W + 2 * p.M, H + 2 * p.M, 0);
    // Snow lies on the roofs in a hard winter, but for patches that the wind
    // has swept bare; the lines of the courses show through it faintly.
    const Grid swept = snowy ? L.blobs(5, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
    const Grid swept2 = snowy ? L.blobs(6, life_rule("B4678/S35678"), 0.42, 30) : Grid(1, 1);
    const Grid drifts = snowy ? L.blobs(7, life_rule("B4678/S35678"), 0.45, 30) : Grid(1, 1);
    const auto shingle = [&](int x, int y, int surf, int u, int v, int light) {
        if (snowy && !(layout_at(swept, x, y) && layout_at(swept2, x, y))) {
            const Roofing::Spot sp = roofing.where(surf, u, v);
            int tone = 6 + std::max(light, -1) - (layout_at(drifts, x, y) ? 1 : 0);
            if (sp.rr == 0) tone -= 1;  // the courses show through
            if (hash3(s.seed ^ 0x77, x, y) % 41 == 0) tone = 8;  // a glint
            p.put(x, y, light < 0 ? kSnowShade : kSnow, tone);
            return;
        }
        if (weather >= 2 && roofing.missing(surf, u, v)) {
            const Roofing::Spot sp = roofing.where(surf, u, v);
            p.put(x, y, r_dark, sp.rr == roofing.ch / 2 ? 4 : 2);
            return;
        }
        p.put(x, y, r_main, roofing.tone(surf, u, v) + light);
        slope.at(x + p.M, y + p.M) = static_cast<uint8_t>(1 + surf);
    };
    if (g.shape != 2) {
        const int band = g.ridge_bot - g.ridge_top;  // the rows of the ridge: five on tiles of 32
        for (int y = 0; y < g.eave; ++y)
            for (int x = 0; x < W; ++x) {
                const int hl = g.hip(y);
                if (x < hl) shingle(x, y, kLeftHip, y, x, 1);                       // in the light
                else if (W - 1 - x < hl) shingle(x, y, kRightHip, y, W - 1 - x, -1);  // in shade
                else if (y < g.ridge_top) shingle(x, y, kFarSlope, x, y, 1);         // it faces the sky
                else if (y >= g.ridge_bot) shingle(x, y, kNearSlope, x, g.eave - 1 - y, 0);
                else {
                    // the row of a ridge of five rows that this one shows: the first, the last, and between
                    const int rr = y - g.ridge_top, k = rr == band - 1 ? 4 : rr * 4 / std::max(1, band - 1);
                    if (snowy && !(layout_at(swept, x, y) && layout_at(swept2, x, y))) {
                        static const int snow[5] = {8, 8, 7, 6, 4};
                        p.put(x, y, k == 4 ? kSnowShade : kSnow, snow[k]);
                    } else if (s.roof == 2) {
                        // round ridge tiles, eight pixels long on tiles of 32
                        static const int across[8] = {5, 6, 7, 7, 6, 5, 4, 2};
                        const int per = S.px(8);
                        p.put(x, y, r_main, across[floor_mod(x + S.px(3), per) * 8 / per] - (k == 4 ? 3 : 0) + (k == 0 ? 1 : 0));
                    } else if (s.roof == 3) {
                        // a roll of straw along the ridge, held by rods laid crosswise
                        // (on tiles of 16, where the roll has a row between its top and its foot: a rod every fourth pixel)
                        static const int roll[5] = {6, 6, 5, 5, 2};
                        const int per = S.px(6);
                        const bool rod = band > 3 ? rr >= 1 && rr <= 3 && rr < band - 1 && (floor_mod(x + rr, per) == 0 || floor_mod(x - rr, per) == 0)
                                                  : rr == 1 && floor_mod(x, 4) == 0;
                        p.put(x, y, k == 4 ? r_dark : r_main, rod ? 7 : roll[k]);
                    } else {
                        static const int down[5] = {7, 6, 5, 4, 2};
                        p.put(x, y, r_main, down[k]);
                    }
                }
            }
        if (g.shape == 1)
            for (int side = 0; side < 2; ++side) {
                const auto mx = [&](int x) { return side == 0 ? x : W - 1 - x; };
                // the edges of the hips: a lit cap, and its shade on the slope beside it
                line(0, 0, g.xi, g.ridge_top, [&](int x, int y) { p.put(mx(x), y, r_main, side == 0 ? 7 : 5), p.put(mx(x), y + 1, r_main, side == 0 ? 6 : 2); });
                line(g.xi, g.ridge_bot - 1, 0, g.eave - 1, [&](int x, int y) { p.put(mx(x), y, r_main, side == 0 ? 7 : 6), p.put(mx(x + 1), y, r_main, side == 0 ? 3 : 2); });
            }
        if (g.shape == 0) {
            // the verge boards at the gable ends: three pixels on tiles of 32
            static const int lit[3] = {6, 5, 3}, dark[3] = {5, 4, 2};
            const int vw = S.px(3);
            for (int y = 0; y < g.eave; ++y)
                for (int k = 0; k < vw; ++k) {
                    const int i = vw == 3 ? k : (k == 0 ? 0 : 2);
                    p.put(k, y, board, lit[i]);
                    p.put(W - vw + k, y, board, dark[i]);
                }
        }
        if (s.roof == 3 && !snowy) {
            const int per = S.px(8);
            for (int x = g.xi; x < W - g.xi; ++x) {
                // the edge of the ridge roll is cut in points, one every eight pixels on tiles of 32
                const int depth = per / 2 - std::abs(floor_mod(x, per) - per / 2);
                for (int k = 0; k < depth; ++k) p.put(x, g.ridge_bot + k, k + 1 == depth ? r_dark : r_main, k + 1 == depth ? 2 : 5);
            }
        }
        // the eaves: the edge of the roof over the wall, and its shade on the
        // wall below; thatch ends in a thick, rounded edge
        for (int x = 0; x < W; ++x) {
            if (s.roof == 3) {
                for (int k = S.px(3); k >= 1; --k) p.put(x, g.eave - k, r_main, k == 1 ? 5 : 6);
                p.put(x, g.eave, r_main, 3);
                if (g.lip > 1) p.put(x, g.eave + 1, r_dark, 1);
                if (floor_mod(x * 7 + static_cast<int>(s.seed & 15), 11) < 4) p.put(x, g.eave + g.lip, r_dark, 2);
                continue;
            }
            p.put(x, g.eave - 1, r_main, 6);
            p.put(x, g.eave, r_dark, 2);
            if (g.lip > 1) p.put(x, g.eave + 1, r_dark, 1);
        }
        for (int y = g.eave + g.lip; y < g.eave + g.lip + S.px(6); ++y)
            for (int x = x0; x < x1; ++x) p.shade(x, y, y < g.eave + g.lip + S.px(3) ? -2 : -1);
        if (snowy) {
            // a lip of snow over the eaves, and icicles under it where a
            // chaotic rule (30) says, of a length that it says too
            std::vector<uint8_t> start(static_cast<std::size_t>(W), 0);
            for (int x = 0; x < W; ++x) start[static_cast<std::size_t>(x)] = static_cast<uint8_t>(hash3(s.seed, x, 31) & 1);
            const Grid rule30 = elementary(30, start, 6);
            for (int x = 0; x < W; ++x) {
                for (int k = S.px(2); k >= 1; --k) p.put(x, g.eave - k, kSnow, k == 1 ? 8 : 7);
                if (hash3(s.seed, x, 5) % 3) p.put(x, g.eave, kSnow, 6);
                if (x < x0 + 1 || x >= x1 - 1 || !rule30.get(x, 5) || rule30.get(x - 1, 5)) continue;
                int len = 0;
                for (int r = 0; r < 4; ++r) len += rule30.get(x, r);
                len = S.px(2) + len * T / 32;
                for (int k = 0; k < len; ++k) p.put(x, g.eave + g.lip + k, kIce, k == 0 ? 7 : (k + 1 == len ? 4 : 6));
            }
        }
    } else {
        // A gable facing the front. Its roof runs straight back up the screen
        // for D rows: the ridge from the apex, the side eaves from the corners,
        // and its back edges climb from the side eaves to the back of the
        // ridge. Each slope is a parallelogram: the one to the west, toward
        // the light, lit, the other in shade. Their courses run along the side
        // eaves, up the screen, their butts outward (v counts columns in from
        // the eave); the joints between the shingles of a course run up the
        // slope, as the barge boards do (u is the depth behind the front, the
        // same all along one).
        const int rw = S.small() ? 1 : 2;  // the ridge: columns on either side of the middle
        for (int x = 0; x < W; ++x) {
            const int b = g.barge(x);
            const bool left = x < W / 2;
            for (int y = std::max(0, b - g.D); y < b + g.bb; ++y) {
                if (y >= b - 1) {
                    p.put(x, y, board, y == b - 1 ? (left ? 6 : 5) : (y == b + g.bb - 1 ? 2 : (left ? 5 : 3)));  // the barge board
                    continue;
                }
                if (g.d(x) < rw) {
                    const int tone = left ? (g.d(x) == rw - 1 ? 7 : 6) : (g.d(x) == rw - 1 ? 2 : 4);
                    if (snowy) p.put(x, y, x < W / 2 ? kSnow : kSnowShade, tone + 1);
                    else p.put(x, y, r_main, tone);  // the ridge
                    continue;
                }
                const int v = left ? x : W - 1 - x;
                if (v < S.px(2)) {
                    p.put(x, y, r_main, left ? 6 : 2);  // the edge of the eaves
                    continue;
                }
                shingle(x, y, left ? kLeftSlope : kRightSlope, y - b, v, left ? 1 : -1);
            }
            for (int y = b + g.bb; y < b + g.bb + S.px(4); ++y)  // the barge board's shade on the gable
                if (x >= x0 && x < x1) p.shade(x, y, y < b + g.bb + S.px(2) ? -2 : -1);
        }
    }
    // Moss on a worn roof, in clumps that a majority rule grows, where the
    // damp stays: low on the slopes, near the eaves, and on the far slope and
    // the hip in shade, which the sun does not dry. On an old roof the clumps
    // are larger and reach further up.
    if (weather >= 1) {
        const Grid clumps = L.blobs(3, life_rule("B4678/S35678"), weather >= 2 ? 0.46 : 0.42, 30);
        const int reach = S.px(weather >= 2 ? 44 : 28);  // how far up from the eaves
        const auto moss_at = [&](int x, int y) {
            if (!p.in(x, y) || !layout_at(clumps, x, y)) return false;
            switch (slope.get(x + p.M, y + p.M)) {
                case 1 + kNearSlope: return g.eave - 1 - y < reach;
                case 1 + kLeftHip:
                case 1 + kLeftSlope: return x < reach / 2;  // in the sun: only by the eaves
                case 1 + kFarSlope:
                case 1 + kRightHip:
                case 1 + kRightSlope: return true;  // in shade
                default: return false;
            }
        };
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (!moss_at(x, y)) continue;
                const bool lit = !moss_at(x, y - 1) || !moss_at(x - 1, y), dark = !moss_at(x, y + 1) || !moss_at(x + 1, y);
                p.put(x, y, kMoss, lit && !dark ? 6 : (dark && !lit ? 3 : (hash3(s.seed, x, y) % 5 == 0 ? 4 : 5)));
            }
    }

    cast_shadow(S, p, W, H);
    // ---- the chimney: a box of brick under a cap of stone, seen as everything is: its front whole, and the top
    // of its cap from above, as deep as the box, the flue a dark hole in it. Its cap stands a little above the ridge.
    int flue_x, flue_y;
    {
        const int cw = S.px(12), cap = S.px(3), lid = S.px(8);  // its width; the rows of its cap's front; of its top, seen from above
        int cx, base, crown;  // its middle; the foot of its front, on the roof; its highest row, the back of its top
        if (g.shape == 2) {
            // on the slope in shade, halfway back
            cx = W / 2 + W / 6;
            base = g.barge(cx) - g.D / 2;
            crown = g.ya - g.D / 2 - S.px(10) - lid;
        } else {
            cx = rng.chance(0.5) ? W / 3 : W - W / 3;
            if (g.shape == 1) cx = std::clamp(cx, g.xi + S.px(8), W - g.xi - S.px(8));
            base = g.ridge_bot + S.px(10);
            crown = g.ridge_top - S.px(22);
        }
        const int a = cx - cw / 2, front = crown + lid;  // its left; the first row of its cap's front
        for (int y = crown + S.px(2) + S.px(6); y < base + S.px(6); ++y)
            for (int x = a + cw; x < a + cw + S.px(5); ++x) p.shade(x, y, x < a + cw + S.px(3) ? -2 : -1);  // its shade on the roof
        const int bc = S.pick(3, 3, 4), bl = S.pick(4, 5, 6);  // a course of its bricks (three rows on smaller tiles, as on the walls), a brick
        for (int y = front + cap; y < base; ++y)
            for (int x = a; x < a + cw; ++x) {
                const int v = y - (front + cap), u = x - a;
                const int course = v / bc, lv = v % bc;
                const int lu = (u + (course % 2) * (bl / 2)) % bl;
                if (lv == bc - 1 || lu == bl - 1) {
                    p.put(x, y, kMortar, 4);
                    continue;
                }
                int tone = lv == 0 ? 6 : 5;
                if (u < S.px(3)) tone += 1;
                else if (u >= cw - S.px(3)) tone -= 2;
                p.put(x, y, kBrick, tone);
            }
        for (int y = front; y < front + cap; ++y)
            for (int x = a - 1; x < a + cw + 1; ++x) {
                const int tone = y == front ? 7 : (y == front + cap - 1 ? 3 : 5);
                if (snowy && y == front) p.put(x, y, kSnow, 7);  // a lip of snow
                else p.put(x, y, kStonePale, tone);
            }
        // the top: lit, its back and its left edge lighter; the flue, the far side of its inside a little lighter
        // how far the flue lies in from the back and the front, from the sides (a slot, never a dot: wider on tiles of 16)
        const int in = S.px(2), side = S.pick(1, 2, 3);
        for (int y = crown; y < front; ++y)
            for (int x = a - 1; x < a + cw + 1; ++x) {
                if (y >= crown + in && y < front - in && x >= a + side && x < a + cw - side) {
                    p.put(x, y, kJoint, y == crown + in ? 2 : 0);
                    continue;
                }
                const bool rim = y == crown || x == a - 1;
                if (snowy) p.put(x, y, kSnow, rim ? 8 : 7);
                else p.put(x, y, kStonePale, rim ? 7 : (x == a + cw ? 5 : 6));
            }
        flue_x = cx;
        flue_y = crown + lid / 2;
    }

    if (s.smoke == 1) smoke(S, p, flue_x, flue_y, frame);
}


void settle_house(Building& s, FeatureRng& rng) {
    const int H = 32 * s.h;
    if (s.storeys < 0) {
        // (a house asked for a gable facing the front has one storey where two would leave its roof no room to run back)
        const bool roomy = H - front_height(Scale{}, 2) >= 40 && !(s.shape == 2 && !facing_fits(s.w, s.h, 1));
        const double two = !roomy ? 0.0 : (s.h >= 6 ? 0.55 : 0.2);
        s.storeys = rng.chance(two) ? 1 : 0;
    } else {
        rng.next();
    }
    const double pick_shape = rng.uniform();
    if (s.shape < 0) {
        s.shape = pick_shape < 0.4 ? 0 : (pick_shape < 0.7 ? 1 : 2);
        if (s.shape == 2 && !facing_fits(s.w, s.h, s.storeys)) s.shape = 0;  // no room for its roof to run back: the gable along the front
    }
    const int wall = rng.below(4);
    if (s.wall < 0) s.wall = wall;
    const double pick_roof = rng.uniform();
    if (s.roof < 0) s.roof = pick_roof < 0.3 ? 0 : (pick_roof < 0.55 ? 1 : (pick_roof < 0.85 ? 2 : 3));
    const int paint = rng.below(4);
    if (s.paint < 0) s.paint = paint;
    const bool smoke = rng.chance(0.65);
    if (s.smoke < 0) s.smoke = smoke ? 1 : 0;
}

// (Counted on tiles of 32: the same in tiles at every size.)
std::string refuse_house(const Scale&, const Building& b) {
    if (b.storeys == 1 && 32 * b.h - front_height(Scale{}, 2) < 40)
        return "a house of two storeys needs 5 tiles of height at least, and this one has " + std::to_string(b.h);
    if (b.shape == 2) {
        // (storeys left to the seed: one, as settling makes it for a gable that faces the front)
        const int storeys = std::max(b.storeys, 0);
        if (!facing_fits(b.w, b.h, storeys)) {
            int need = b.h;
            while (!facing_fits(b.w, need, storeys)) ++need;
            return "a house " + std::to_string(b.w) + " tiles wide" + (storeys ? " of two storeys" : "") + " needs " + std::to_string(need) +
                   " tiles of height at least for its gable to face the front and its roof to run back from it, and this one has " + std::to_string(b.h);
        }
    }
    return "";
}

void draw_house_part(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part != 1) draw_house(S, p, s, tint, weather, frame);
}

std::vector<BuildingOpening> house_openings(const Scale& S, const Building& s) {
    const Geo g = geometry(S, s);
    FeatureRng rng(s.seed, salt("house"));
    const Plan plan = plan_front(S, s, g, rng, false);
    std::vector<BuildingOpening> out;
    for (const Opening& o : plan.open) out.push_back({o.door, o.cx - o.half, o.top, o.cx + o.half, o.bottom});
    return out;
}

std::vector<Box> house_ground(const Scale&, const Building& b) { return {{0, 0, b.w, b.h}}; }

bool house_moves(const Building& b) { return b.smoke == 1; }

}  // namespace

const Kind& house_kind() {
    static const Kind kind = {
        {"house", 3, 4, 12, 10, "a house of one or two storeys, its door in the middle of its front"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"timber", "stone", "brick", "boards"}},
            {"roof", {"shakes", "slate", "pantiles", "thatch"}},
            {"shape", {"gable", "hip", "facing"}},
            {"paint", {"green", "blue", "red", "ochre"}},
            {"smoke", {"no", "yes"}},
        },
        settle_house,
        refuse_house,
        draw_house_part,
        false,
        house_openings,
        house_ground,
        house_moves,
    };
    return kind;
}

}  // namespace spritegen::tiles::building_detail
