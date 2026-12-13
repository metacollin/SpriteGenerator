// Tile generator: lines that stand up (see lines.hpp): a fence of posts and
// rails or of painted pickets, an iron railing on a kerb, a low wall of dry
// stone.
//
// The node of a tile lies low in it, so that a post standing on it stays in
// the tile. A run from west to east shows its front, and its top half as
// deep as it is (a kerb, the capstones of a wall); a run from north to south
// shows its top as wide as it is, and what stands in it overlaps on the
// screen, the nearer in front: posts and pickets one behind the other, their
// tops in a column, at the rows of the ground the line runs over. Everything
// is drawn from the back to the front.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "lines_internal.hpp"

namespace spritegen::tiles::line_detail {

namespace {

// ================================================================ fence ==
//
// Posts at every node and halfway between two nodes, and two rails behind
// them; or white pickets between posts at the nodes. A run from north to
// south shows the tops of its rails beside its posts (they are nailed to
// their west side). Wood greys with the weather, paint flakes off pickets,
// and moss climbs the foot of old posts.

enum FenceInk : uint8_t { kFWood = 1, kFWoodWorn, kFWoodOld, kFBoard, kFMoss, kFSnow, kFPaint };

Inks fence_inks(const Tint& t, int) {
    Inks k;
    k.add(Ramp{});
    for (int w = 0; w < 3; ++w) k.add(wood_ramp(t, w));
    k.add(wood_ramp(t, 0, 0.08));  // a sign board
    k.add(moss_ramp(t));
    k.add(snow_ramp(t));
    k.add(ramp_of(t, Stuff::dye, 0.800, 0.018, 95, 0.9));  // white paint
    return k;
}

struct Fence {
    int pw, hp;         // a post: its width, its height (z 0 to hp - 1)
    int up, lo;         // the rails: the z of the top of each
    int rail;           // rows to a rail (and columns to its top, from north to south)
    int per, pick, hk;  // pickets: their period, width and height
};

Fence fence_of(const LineCtx& c) {
    const Scale& S = c.S;
    return Fence{S.pick(2, 2, 3), S.pick(11, 16, 21), S.pick(8, 12, 17), S.pick(4, 6, 8), S.pick(1, 2, 2), S.pick(2, 3, 4), S.pick(1, 2, 3), S.pick(9, 13, 17)};
}

void fence_geometry(LineCtx& c) {
    c.nx = c.T / 2;
    c.ny = c.S.pick(12, 19, 25);
}

uint8_t wood(const LineCtx& c) { return static_cast<uint8_t>(kFWood + std::clamp(c.weather, 0, 2)); }

// The ramp of a painted board: the paint, or where it has flaked off with the years, grey wood.
uint8_t painted(const LineCtx& c, int which) {
    if (c.weather == 0) return kFPaint;
    const uint64_t s = spot(c, 14, which, 0) & 7;
    return s < static_cast<uint64_t>(c.weather == 1 ? 1 : 3) ? uint8_t{kFWoodOld} : uint8_t{kFPaint};
}

// A post whose columns are cx - 1 to cx - 2 + w, h high, at ground row gy;
// with a cap if `cap`, and painted if the fence is.
void post(Pen& p, int cx, int gy, int w, int h, bool cap) {
    const LineCtx& c = p.c;
    const uint8_t r = c.design == 1 ? uint8_t{kFPaint} : wood(c);
    static const int kTone2[2] = {6, 4}, kTone3[3] = {6, 5, 3}, kTone4[4] = {7, 6, 5, 3};
    const int* tones = w <= 2 ? kTone2 : (w == 3 ? kTone3 : kTone4);
    for (int z = 0; z < h; ++z)
        for (int k = 0; k < w; ++k) {
            const int x = cx - 1 + k;
            int tone = tones[std::min(k, 3)];
            if (z == h - 1) tone = k == 0 ? 8 : (k + 1 < w ? 7 : 5);  // the end grain at the top, in the light
            else if (z == 0) tone -= 1;
            // a knot or a split here and there
            if (z > 1 && z < h - 2 && (spot(c, 11, k, z) & 31) == 0) tone -= 1;
            uint8_t ramp = r;
            // moss at the foot of a worn post, on the side away from the light
            if (c.weather >= 1 && z < (c.weather == 2 ? 3 : 1) + c.S.pick(0, 1, 1) && (k + 1 == w || (spot(c, 12, k, z) & 3) == 0)) ramp = kFMoss, tone = 4;
            p.put(x, gy, z, ramp, tone);
        }
    if (cap) {
        // a cap: a board over the top, wider than the post
        for (int k = -1; k <= w; ++k) p.put(cx - 1 + k, gy, h, r, k < 0 ? 6 : (k == w ? 4 : 7));
        if (c.snowy)
            for (int k = 0; k < w; ++k) p.put(cx - 1 + k, gy, h + 1, kFSnow, 7, false);
    } else if (c.snowy) {
        for (int k = 0; k < w; ++k) p.put(cx - 1 + k, gy, h, kFSnow, k == 0 ? 8 : 7, false);
    }
}

// A rail from west to east, x0 to x1 (inclusive), its top at z; darker if it lies behind pickets.
void rail_ew(Pen& p, int x0, int x1, int gy, int z, const Fence& f, bool behind) {
    const LineCtx& c = p.c;
    const uint8_t r = c.design == 1 ? uint8_t{kFPaint} : wood(c);
    for (int x = x0; x <= x1; ++x)
        for (int k = 0; k < f.rail; ++k) {
            int tone = f.rail == 1 ? 5 : (k == 0 ? 6 : 4);
            if (behind) tone -= 2;
            uint8_t ramp = r;
            if (c.weather == 2 && k == 0 && !behind && (spot(c, 13, x, z) & 7) == 0) ramp = kFMoss, tone = 5;  // lichen
            p.put(x, gy, z - k, ramp, tone);
        }
    if (c.snowy && !behind)
        for (int x = x0; x <= x1; ++x) p.put(x, gy, z + 1, kFSnow, 7, false);
}

// A picket at column x (its middle), standing at ground row gy: seen from the front, or edge on (from north to south).
void picket(Pen& p, int x, int gy, const Fence& f, int which, bool edge_on) {
    const LineCtx& c = p.c;
    const uint8_t r = painted(c, which);
    if (edge_on) {
        for (int z = 0; z < f.hk; ++z) p.put(x, gy, z, r, z == f.hk - 1 ? 8 : (z == 0 ? 4 : 6));
        if (c.snowy) p.put(x, gy, f.hk, kFSnow, 8, false);
        return;
    }
    static const int kTone[3] = {7, 6, 4};
    for (int z = 0; z < f.hk; ++z)
        for (int i = 0; i < f.pick; ++i) {
            int t = f.pick == 1 ? 6 : (f.pick == 2 ? (i == 0 ? 7 : 5) : kTone[i]);
            if (z == 0) t -= 1;
            // a pointed top: the middle stands a pixel higher
            if (f.pick == 3 && z == f.hk - 1 && i != 1) continue;
            p.put(x - (f.pick - 1) / 2 + i, gy, z, r, z == f.hk - 1 ? 8 : t);
        }
    if (f.pick == 3) p.put(x, gy, f.hk, r, 8);
    if (c.snowy) p.put(x, gy, f.hk + (f.pick == 3 ? 1 : 0), kFSnow, 8, false);
}

void fence_run(Pen& p, bool vertical) {
    const LineCtx& c = p.c;
    const Fence f = fence_of(c);
    const int T = c.T, nx = c.nx, ny = c.ny;
    const bool pickets = c.design == 1;
    if (!vertical) {
        // from the post at (nx, ny) to the one at (nx + T, ny): rails behind, then what stands in front
        const int x0 = nx - 1 + f.pw, x1 = nx + T - 2;
        rail_ew(p, x0, x1, ny, f.up, f, pickets);
        rail_ew(p, x0, x1, ny, f.lo, f, pickets);
        if (!pickets) {
            post(p, nx + T / 2, ny, f.pw, f.hp, false);
            return;
        }
        for (int k = 1; k < T / f.per; ++k) picket(p, nx + k * f.per, ny, f, k, false);
        return;
    }
    // from north to south, back to front: the tops of the rails beside the posts, the post halfway; or the pickets, edge on
    const uint8_t r = pickets ? uint8_t{kFPaint} : wood(c);
    for (int gy = ny + 1; gy < ny + T; ++gy) {
        for (int k = 0; k < f.rail; ++k) {
            const int x = nx - 1 - f.rail + k;
            p.put(x, gy, f.lo, r, k == 0 ? 6 : 4);
            p.put(x, gy, f.up, r, k == 0 ? 7 : 5);
            if (c.snowy) p.put(x, gy, f.up + 1, kFSnow, 7, false);
        }
        if (pickets && (gy - ny) % f.per == 0) picket(p, nx - 1 + (f.pw - 1) / 2, gy, f, gy - ny, true);
        if (!pickets && gy == ny + T / 2) post(p, nx, gy, f.pw, f.hp, false);
    }
}

void fence_node(Pen& p, uint8_t mask, int variant, int /*pattern*/) {
    const LineCtx& c = p.c;
    const Fence f = fence_of(c);
    const int nx = c.nx, ny = c.ny;
    const bool straight = straight_mask(mask);
    // a stout post with a cap at ends, corners and branches, and as a fitting
    const bool stout = !straight || variant == 1;
    if (variant == 2) {
        if (mask == (kLineE | kLineW)) {
            if (c.design == 1) {
                // a picket gone: the rails show through the gap, and the picket lies in the grass before the fence
                const int x0 = nx + f.per - (f.pick - 1) / 2;
                for (int z = 0; z <= f.hk; ++z)
                    for (int i = 0; i < f.pick; ++i) p.clear(x0 + i, ny - z);
                rail_ew(p, x0, x0 + f.pick - 1, ny, f.up, f, true);
                rail_ew(p, x0, x0 + f.pick - 1, ny, f.lo, f, true);
                const int len = f.hk - c.S.pick(3, 4, 5);
                for (int i = 0; i < len; ++i) p.put(x0 + f.pick / 2 - len / 2 + i, ny + c.rows(c.S.pick(1, 2, 2)), 0, kFPaint, i == 0 ? 5 : (i == len - 1 ? 8 : 7), false);
            } else {
                // the lower rail is broken east of the post: one end still nailed halfway, the other on the ground
                const int x0 = nx + f.pw, x1 = nx + c.T / 2 - c.S.pick(2, 3, 4);
                for (int x = x0; x <= x1; ++x)
                    for (int k = 0; k < f.rail; ++k) p.clear(x, ny - (f.lo - k));
                const int n = x1 - x0;
                for (int i = 0; i <= n; ++i) p.put(x0 + i, ny, (f.lo - 1) * i / std::max(1, n), wood(c), i == n ? 6 : 4, false);
            }
        } else if (mask == (kLineN | kLineS)) {
            // the rails are out just south of the post
            for (int gy = ny + 1; gy <= ny + c.S.pick(3, 4, 5); ++gy)
                for (int k = 0; k < f.rail; ++k) {
                    p.clear(nx - 1 - f.rail + k, gy - f.lo);
                    p.clear(nx - 1 - f.rail + k, gy - f.up);
                }
        }
    }
    post(p, nx, ny, stout ? f.pw + 1 : f.pw, f.hp, stout);
    if (variant == 3) {
        // a sign nailed to the front of the post, pointing the way: a board with a pointed end, plain
        const int w = c.S.pick(6, 8, 10), h = c.S.pick(3, 4, 5), z0 = f.hp - h - c.S.pick(2, 3, 4);
        const int x0 = nx - w / 2;
        for (int z = 0; z < h; ++z)
            for (int i = 0; i < w; ++i) {
                // the last columns narrow to a point
                const int from_tip = w - 1 - i, cut = h / 2 - from_tip;
                if (cut > 0 && (z < cut || z >= h - cut)) continue;
                const int tone = z == h - 1 ? 7 : (z == 0 ? 4 : (i == 0 ? 5 : 6));
                p.put(x0 + i, ny + c.rows(1), z0 + z, kFBoard, tone, false);
            }
    }
}

// ============================================================== railing ==
//
// Bars of iron with a rail along their top and one low down, between posts
// with knobs, at every node and halfway; the whole on a low kerb of stone.
// From north to south the bars stand one behind the other: under the top
// rail, a dark line on the kerb.

enum RailingInk : uint8_t { kRIron = 1, kRRust, kRKerb, kRKerbDark, kRGlass, kRLamp, kRMoss, kRSnow };

Inks railing_inks(const Tint& t, int design) {
    const double j = hue_jitter(t, "metal_hue", 5.0);
    Inks k;
    k.add(Ramp{});
    if (design == 1) k.add(ramp_of(t, Stuff::dye, 0.420, 0.062, 152, 0.95));  // painted green
    else k.add(ramp_of(t, Stuff::metal, 0.330, 0.014, 250 + j, 1.0));       // black iron
    k.add(ramp_of(t, Stuff::rust, 0.460, 0.090, 42));
    k.add(world_of(t) == 0 ? ramp_of(t, Stuff::stone, 0.700, 0.016, 80 + j, 0.85) : ramp_of(t, Stuff::stone, 0.690, 0.034, 70 + j, 0.85));
    k.add(world_of(t) == 0 ? ramp_of(t, Stuff::stone, 0.600, 0.016, 70 + j, 0.85) : ramp_of(t, Stuff::stone, 0.590, 0.030, 60 + j, 0.85));
    k.add(ramp_of(t, Stuff::metal, 0.760, 0.020, 215, 0.7));  // the glass of a lamp by day
    k.add(ramp_of(t, Stuff::glow, 0.800, 0.120, 78));          // ... lit
    k.add(moss_ramp(t));
    k.add(snow_ramp(t));
    return k;
}

struct Railing {
    int kh, kd;  // the kerb: its height, and how deep it is (pixels from north to south; across a run from north to south, columns)
    int hb;      // the bars stand this high on the kerb
    int per;     // a bar every so many pixels
    int top;     // columns to the top rail, seen from above
};

Railing railing_of(const LineCtx& c) {
    const Scale& S = c.S;
    return Railing{S.pick(2, 2, 3), S.pick(2, 3, 4), S.pick(7, 10, 14), S.pick(2, 3, 4), S.pick(1, 2, 2)};
}

void railing_geometry(LineCtx& c) {
    c.nx = c.T / 2;
    c.ny = c.S.pick(12, 19, 25);
}

// The iron: rusty in spots as it ages (painted iron too, where the paint is gone).
uint8_t iron_at(const LineCtx& c, int a, int b) {
    if (c.weather == 0) return kRIron;
    const uint64_t s = spot(c, 21, a, b) & 15;
    return s < static_cast<uint64_t>(c.weather == 1 ? 2 : 6) ? uint8_t{kRRust} : uint8_t{kRIron};
}

// The kerb: rows gy0 to gy1 of the ground, columns x0 to x1; its top, and its front if `front`.
void kerb(Pen& p, int x0, int x1, int gy0, int gy1, bool front) {
    const LineCtx& c = p.c;
    const Railing r = railing_of(c);
    for (int gy = gy0; gy <= gy1; ++gy)
        for (int x = x0; x <= x1; ++x) {
            int tone = gy == gy0 ? 7 : 6;
            if ((spot(c, 22, x, gy) & 15) == 0) tone -= 1;
            uint8_t ramp = kRKerb;
            if (c.weather == 2 && (spot(c, 23, x, gy) & 7) == 0) ramp = kRMoss, tone = 5;
            if (c.snowy) ramp = kRSnow, tone = gy == gy0 ? 8 : 7;
            p.put(x, gy, r.kh, ramp, tone);
        }
    if (!front) return;
    for (int z = r.kh - 1; z >= 0; --z)
        for (int x = x0; x <= x1; ++x) {
            const int tone = z == r.kh - 1 ? 5 : (z == 0 ? 3 : 4);
            p.put(x, gy1, z, kRKerbDark, (x % c.S.pick(8, 12, 16)) == 0 && z < r.kh - 1 ? 2 : tone);
        }
}

// A post of iron at columns cx - 1 and cx, on the kerb, with a knob; `extra` pixels above the top rail.
void iron_post(Pen& p, int cx, int gy, int extra) {
    const LineCtx& c = p.c;
    const Railing r = railing_of(c);
    const int top = r.kh + r.hb + extra;
    for (int z = r.kh; z < top; ++z) {
        p.put(cx - 1, gy, z, iron_at(c, cx - 1, z), 6);
        p.put(cx, gy, z, iron_at(c, cx, z), 3);
    }
    // the knob: wider than the post, lit on its left
    const int knob = c.S.pick(1, 2, 2);
    for (int z = top; z < top + knob; ++z) {
        const bool narrow = knob > 1 && z == top + knob - 1;
        for (int x = cx - 2 + (narrow ? 1 : 0); x <= cx + 1 - (narrow ? 1 : 0); ++x) p.put(x, gy, z, kRIron, x < cx ? 7 : 4);
    }
    if (c.snowy) p.put(cx - 1, gy, top + knob, kRSnow, 8, false), p.put(cx, gy, top + knob, kRSnow, 7, false);
}

void railing_run(Pen& p, bool vertical) {
    const LineCtx& c = p.c;
    const Railing r = railing_of(c);
    const int T = c.T, nx = c.nx, ny = c.ny;
    const int kd = c.rows(r.kd), back = ny - kd / 2, front = back + kd - 1;  // the kerb's rows of ground, from west to east
    const int rail = r.kh + r.hb - 1;  // the top rail
    if (!vertical) {
        // between the posts at nx and nx + T: the kerb, the bars, the rails, the post halfway
        kerb(p, nx + 1, nx + T - 2, back, front, true);
        for (int x = nx + 1; x <= nx + T - 2; ++x) {
            if ((x - nx) % r.per == 0)
                for (int z = r.kh; z < rail; ++z) p.put(x, ny, z, iron_at(c, x, z), 4);
            p.put(x, ny, rail, iron_at(c, x, rail), 7);
            p.put(x, ny, rail - 1, iron_at(c, x, rail - 1), 3);
            p.put(x, ny, r.kh + c.S.pick(2, 2, 3), iron_at(c, x, 0), 4);
            if (c.snowy) p.put(x, ny, rail + 1, kRSnow, 8, false);
        }
        iron_post(p, nx + T / 2, ny, 1);
        return;
    }
    // from north to south, back to front: the kerb's top, a bar where one stands, the top rail
    const int k0 = nx - r.kd / 2;
    for (int gy = ny + 1; gy < ny + T; ++gy) {
        kerb(p, k0, k0 + r.kd - 1, gy, gy, false);
        if ((gy - ny) % r.per == 0)
            for (int z = r.kh; z < rail; ++z) p.put(nx - 1, gy, z, iron_at(c, gy, z), 3);
        for (int k = 0; k < r.top; ++k) p.put(nx - 1 + k, gy, rail, iron_at(c, k, gy), k == 0 ? 7 : 4);
        if (c.snowy) p.put(nx - 1, gy, rail + 1, kRSnow, 8, false);
        if (gy == ny + T / 2) iron_post(p, nx, gy, 1);
    }
}

void railing_node(Pen& p, uint8_t mask, int variant, int /*pattern*/) {
    const LineCtx& c = p.c;
    const Railing r = railing_of(c);
    const int nx = c.nx, ny = c.ny;
    const int kd = c.rows(r.kd), back = ny - kd / 2, front = back + kd - 1;
    // the kerb under the node: a block, with a front where no run goes south
    const int x0 = nx - r.kd / 2 - 1, x1 = nx + r.kd / 2;
    kerb(p, x0, x1, back, front, !(mask & kLineS));
    if (mask & kLineS) kerb(p, nx - r.kd / 2, nx - r.kd / 2 + r.kd - 1, front + 1, front + 1, false);
    const bool stout = !straight_mask(mask);
    if (variant == 1) {
        // a lamp: a lantern on the post, lit at dusk (one light, alone)
        const int top = r.kh + r.hb + 1;
        for (int z = r.kh; z < top; ++z) {
            p.put(nx - 1, ny, z, kRIron, 6);
            p.put(nx, ny, z, kRIron, 3);
        }
        const int lw = c.S.pick(4, 4, 6), lh = c.S.pick(2, 3, 4);
        const int lx = nx - lw / 2;
        for (int z = top; z < top + lh; ++z)
            for (int i = 0; i < lw; ++i) {
                const bool frame = i == 0 || i == lw - 1 || z == top;
                if (frame) p.put(lx + i, ny, z, kRIron, i == 0 ? 6 : 3);
                else p.put(lx + i, ny, z, c.dusk ? kRLamp : kRGlass, c.dusk ? (i == 1 ? 8 : 7) : (i == 1 ? 7 : 5));
            }
        for (int i = 0; i < lw; ++i) p.put(lx + i, ny, top + lh, c.snowy ? uint8_t{kRSnow} : uint8_t{kRIron}, c.snowy ? 8 : (i < lw / 2 ? 6 : 4));  // its roof
        return;
    }
    iron_post(p, nx, ny, stout || variant == 2 ? 2 : 1);
    if (variant == 2) {
        // a ball on top of the post
        const int top = r.kh + r.hb + 2 + c.S.pick(1, 2, 2);
        const int b = c.S.pick(1, 1, 2);
        for (int z = top; z < top + b; ++z)
            for (int x = nx - 1; x <= nx; ++x) p.put(x, ny, z, kRIron, x < nx ? 7 : 4);
    }
}

// ================================================================= wall ==
//
// A low wall of dry stone, about knee high: flat stones in courses of
// several heights, without mortar, the gaps between them dark; along its
// top flat capstones laid across it, now and then one split in two. A run
// from west to east shows its top and its face; one from
// north to south its top alone, the ends of its stones showing along its
// sides. Moss comes with the years, snow lies on its top.

enum WallInk : uint8_t { kWStone = 1, kWStoneWarm, kWStoneDark, kWGap, kWMoss, kWSnow, kWIvy };

Inks wall_inks(const Tint& t, int) {
    const double j = hue_jitter(t, "cobble_hue", 12.0);
    Inks k;
    k.add(Ramp{});
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.650, 0.018, 255 + j, 1.0));
        k.add(ramp_of(t, Stuff::stone, 0.670, 0.034, 80 + j, 1.0));
        k.add(ramp_of(t, Stuff::stone, 0.590, 0.024, 265 + j, 1.0));
        k.add(ramp_of(t, Stuff::stone, 0.340, 0.020, 265, 0.8));
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.630, 0.030, 62 + j, 1.0));
        k.add(ramp_of(t, Stuff::stone, 0.660, 0.044, 78 + j, 1.0));
        k.add(ramp_of(t, Stuff::stone, 0.570, 0.026, 285 + j, 1.0));
        k.add(ramp_of(t, Stuff::stone, 0.330, 0.028, 50, 0.8));
    }
    k.add(moss_ramp(t));
    k.add(snow_ramp(t));
    k.add(ramp_of(t, Stuff::leaf, 0.500, 0.110, 140));
    return k;
}

struct Wall {
    int h, d;  // its height (to the top of its face), and its depth (pixels: across a run from north to south, columns)
    int rows;  // the rows of the screen its top shows across a run from west to east
};

Wall wall_of(const LineCtx& c) {
    const int d = c.S.pick(4, 5, 6);
    return Wall{c.S.pick(9, 13, 17), d, c.rows(d)};
}

void wall_geometry(LineCtx& c) {
    c.nx = c.T / 2;
    c.ny = c.S.pick(11, 17, 23);
}

// A stone of a face, or of the top of a wall seen from above: which stone a
// pixel belongs to and where in it. `u` runs along the wall (repeating with
// the tile), `v` up the face from the ground (or across the top).
struct StoneAt {
    uint64_t id;           // a random value of the stone
    bool gap;              // a gap between stones, dark
    bool top, bottom;      // the stone's top row (lit) or its lowest row
    bool first, last;      // its first column, its last
    bool odd = false;      // a stone of another tone (pattern 3)
    bool big = false;      // a big dressed stone of a course of them (pattern 2)
    bool on_edge = false;  // a stone of the coping set on edge (pattern 1): its number along the wall, and how far it rises
    int k = 0, rise = 0;
};

// The patterns of the middle of a straight tile. Pattern 0 is the stones as
// the runs lay them; a pattern p > 0 takes, in every course, the stretch
// between the first joint at least the reach in from the west edge of the
// tile (or the north) and the last one as far in from the east (the south),
// and lays it anew. The joints at both ends of that stretch are the runs'
// own, so what lies beyond them, across the edges, is as the runs draw it:
// the seams hold. Each pattern lays its stretches in a way of its own, so
// that they differ at a glance, at 16 pixels too:
//   1  the coping of stones set on edge, narrow and of two tones, every
//      other one a pixel lower than the next (so their heights vary, and
//      nothing rises out of the reach of the node); the top course of the
//      face under it in narrow stones too;
//   2  a course of big stones: every stretch of the face one long stone,
//      dressed (smooth and pale, lit along its top), and the capstones long
//      flat slabs;
//   3  stones of the sizes of the runs, but one big stone of another tone in
//      the middle course, and a capstone of that tone.
constexpr int kWallPatterns = 4;

// The stretch a pattern lays anew: from joint j0 (kept) to joint j1, the last
// gap of its last stone; none (j0 < 0) if it is too short for a stone.
struct Stretch {
    int j0 = -1, j1 = -1;
};
template <class Gap>
Stretch stretch_of(int a, int b, int least, Gap gap) {
    Stretch s;
    for (int u = a; u <= b; ++u)
        if (gap(u)) {
            if (s.j0 < 0) s.j0 = u;
            s.j1 = u;
        }
    if (s.j0 < 0 || s.j1 - s.j0 < least + 1) return Stretch{};
    return s;
}

// The stone of a stretch laid anew that holds u (j0 < u <= j1): stones of `lo`
// to lo + spread - 1 pixels, from the values of `key`; the last one takes what
// is left. Sets the stone's number and where it begins and ends (its gap).
void relaid(const LineCtx& c, uint64_t key, int course, const Stretch& s, int u, int lo, int spread, int& k, int& from, int& to) {
    from = s.j0 + 1;
    for (k = 0;; ++k) {
        int len = lo + static_cast<int>(spot(c, key, course, k) % static_cast<uint64_t>(spread));
        if (s.j1 - (from + len - 1) < lo) len = s.j1 - from + 1;
        to = from + len - 1;
        if (u <= to) return;
        from = to + 1;
    }
}

// The courses of a face: from the ground up, of 2 to 4 rows (at 32: 3 to 5), the top one taking what is left. The
// stones of a course: what the runs lay, from u (the frame of the tile) and the course; on a straight tile in a pattern,
// laid anew between two of their joints.
// The courses of a face of height h, from the ground up: where each begins and ends (v0, v1).
std::vector<std::pair<int, int>> face_courses(const LineCtx& c, int h) {
    const int lo = c.S.pick(3, 3, 3), spread = c.S.pick(1, 2, 3);
    std::vector<std::pair<int, int>> out;
    for (int course = 0, v0 = 0; v0 < h; ++course) {
        int ch = lo + static_cast<int>(spot(c, 40, course, 0) % static_cast<uint64_t>(spread));
        if (v0 + ch > h - lo) ch = h - v0;
        out.push_back({v0, v0 + ch});
        v0 += ch;
    }
    return out;
}

// The stone of the runs' layout of a course at u: its number, where it begins and ends.
void base_stone(const LineCtx& c, int course, int at_u, int& k, int& from, int& to) {
    const int T = c.T, slo = c.S.pick(4, 4, 4), sspread = c.S.pick(4, 6, 8);
    const uint64_t layout = spot(c, 41, course, 0);
    const int at = (((at_u % T) + T) % T + static_cast<int>(layout % static_cast<uint64_t>(T))) % T;
    for (int pos = 0; pos < T; ++k) {
        int len = slo + static_cast<int>((layout >> (8 + 3 * (k % 18))) % static_cast<uint64_t>(sspread));
        if (pos + len > T - slo) len = T - pos;
        if (at < pos + len) {
            from = at_u - (at - pos);
            to = from + len - 1;
            return;
        }
        pos += len;
    }
}

// The stretch of a course that a pattern lays anew.
Stretch course_stretch(const LineCtx& c, int course) {
    return stretch_of(c.R, c.T - 1 - c.R, c.S.pick(4, 4, 4), [&](int at_u) {
        int kk = 0, f = 0, t = 0;
        base_stone(c, course, at_u, kk, f, t);
        return at_u == t;
    });
}

// The stones of a face: in courses from the ground up, of 2 to 4 rows (at 32: 3 to 5), the top one taking what is
// left; the stones of a course as the runs lay them, from u (the frame of the tile) and the course; on a straight tile
// in a pattern, laid anew between two of their joints (see kWallPatterns).
StoneAt face_stone(const LineCtx& c, int u, int v, int h, int pattern = 0) {
    const int T = c.T;
    const std::vector<std::pair<int, int>> courses = face_courses(c, h);
    int course = 0;
    while (course + 1 < static_cast<int>(courses.size()) && v >= courses[static_cast<std::size_t>(course)].second) ++course;
    int v0 = courses[static_cast<std::size_t>(course)].first, v1 = courses[static_cast<std::size_t>(course)].second;
    const int slo = c.S.pick(4, 4, 4), sspread = c.S.pick(4, 6, 8);
    int k = 0, from = 0, to = 0;
    uint64_t id = 0;
    bool laid = false, odd_stone = false;
    if (pattern > 0) {
        const Stretch s = course_stretch(c, course);
        const int tu = ((u % T) + T) % T;
        if (s.j0 >= 0 && tu > s.j0 && tu <= s.j1) {
            const bool top_course = v1 >= h;
            int lo = slo, spread = sspread;
            if (pattern == 1 && top_course) lo = c.S.pick(2, 2, 3), spread = 1;  // under the coping on edge, narrow stones
            if (pattern == 2) lo = s.j1 - s.j0, spread = 1;                      // a course of big stones: one long stone
            relaid(c, 141 + static_cast<uint64_t>(pattern), course, s, tu, lo, spread, k, from, to);
            from += u - tu, to += u - tu;
            id = spot(c, 151 + static_cast<uint64_t>(pattern), course, k);
            laid = true;
            if (pattern == 3) {
                // one big stone of another tone, two courses high (the middle one and the one over it), where the
                // stretches of both courses meet; a joint where it begins, a joint where it ends
                int m = 0;
                while (m + 1 < static_cast<int>(courses.size()) && h / 2 >= courses[static_cast<std::size_t>(m)].second) ++m;
                const int n = m + 1 < static_cast<int>(courses.size()) ? m + 1 : m - 1;
                if ((course == m || course == n) && n >= 0) {
                    const Stretch sm = course_stretch(c, m), sn = course_stretch(c, n);
                    const int a = std::max(sm.j0, sn.j0), b = std::min(sm.j1, sn.j1);
                    if (sm.j0 >= 0 && sn.j0 >= 0 && b - a >= slo) {
                        if (tu > a && tu <= b) {
                            odd_stone = true;
                            from = u - tu + a + 1, to = u - tu + b;
                            id = spot(c, 155, m, a);
                            v0 = courses[static_cast<std::size_t>(std::min(m, n))].first;
                            v1 = courses[static_cast<std::size_t>(std::max(m, n))].second;
                        } else if (tu == a) {
                            to = u;  // the joint before it
                        }
                    }
                }
            }
        }
    }
    if (!laid) {
        base_stone(c, course, u, k, from, to);
        id = spot(c, 42, course, k);
    }
    StoneAt st{};
    st.id = id;
    st.odd = odd_stone;
    st.big = laid && pattern == 2;
    // a few stones are a row lower than their course: a dark notch above them (not a big dressed one)
    const bool low = course > 0 && v1 < h && (st.id & 7) == 0 && v1 - v0 > 2 && !odd_stone && !st.big;
    st.gap = u == to || (low && v == v1 - 1);
    st.top = v == v1 - (low ? 2 : 1);
    st.bottom = v == v0;
    st.first = u == from;
    st.last = u == to - 1;
    return st;
}

// The stones of the top: flat capstones across the wall, 4 to 8 pixels
// along it at 32; one in a few is split in two across the wall. On a
// straight tile in a pattern, laid anew between two joints (u from `a` to `b`).
StoneAt top_stone(const LineCtx& c, int u, int across, int depth, int pattern = 0, int a = 0, int b = -1) {
    const int T = c.T;
    const int slo = c.S.pick(3, 3, 4), sspread = c.S.pick(2, 3, 5);
    const uint64_t layout = spot(c, 43, 0, 0);
    const auto base = [&](int at_u, int& k, int& from, int& to) {
        const int at = ((at_u % T) + T) % T;
        for (int pos = 0; pos < T; ++k) {
            int len = slo + static_cast<int>((layout >> (3 * (k % 20))) % static_cast<uint64_t>(sspread));
            if (pos + len > T - slo) len = T - pos;
            if (at < pos + len) {
                from = at_u - (at - pos);
                to = from + len - 1;
                return;
            }
            pos += len;
        }
    };
    int k = 0, from = 0, to = 0;
    uint64_t id = 0, half = 0;
    bool laid = false, on_edge = false, odd_top = false;
    if (pattern > 0) {
        const Stretch s = stretch_of(a, b, slo, [&](int at_u) {
            int kk = 0, f = 0, t = 0;
            base(at_u, kk, f, t);
            return at_u == t;
        });
        if (s.j0 >= 0 && u > s.j0 && u <= s.j1) {
            int lo = slo, spread = sspread;
            if (pattern == 1) lo = c.S.pick(2, 2, 3), spread = 1;          // stones on edge
            if (pattern == 2) lo = std::max(slo, (s.j1 - s.j0) / 2), spread = 1;  // long flat slabs, two at most
            relaid(c, 161 + static_cast<uint64_t>(pattern), 0, s, u, lo, spread, k, from, to);
            id = spot(c, 171 + static_cast<uint64_t>(pattern), 0, k);
            half = spot(c, 181 + static_cast<uint64_t>(pattern), 0, k);
            laid = true;
            on_edge = pattern == 1;
            odd_top = pattern == 3 && k == 1;
        }
    }
    if (!laid) {
        base(u, k, from, to);
        id = spot(c, 44, k, 0);
        half = spot(c, 47, k, 0);
    }
    StoneAt st{};
    st.id = id;
    const bool split = (st.id & 7) == 0 && depth > 4 && !on_edge;
    if (split && across >= depth / 2) st.id = half;
    st.gap = u == to || (split && across == depth / 2 - 1);
    st.first = u == from;
    st.top = across == 0 || (split && across == depth / 2);  // its back edge, in the light
    st.on_edge = on_edge;
    st.odd = odd_top;
    st.k = k;
    // every other stone on edge stands a pixel lower than its neighbours (a stone higher than the top would rise out of
    // the reach of the node, where the anti-aliasing of the next tile could touch it)
    if (on_edge && k % 2 == 1) st.rise = -1;
    return st;
}

uint8_t stone_ramp(uint64_t id) { return (id & 3) == 0 ? uint8_t{kWStoneWarm} : ((id & 3) == 1 ? uint8_t{kWStoneDark} : uint8_t{kWStone}); }

// A pixel of the face of the wall: u along it, v up from its foot, at ground row gy. (A pattern draws the stones anew
// where the runs drew them, and casts no shadow of its own: the runs cast it, and the wall's shape is the same.)
void face_px(Pen& p, int gx, int gy, int u, int v, const Wall& w, int pattern = 0) {
    const LineCtx& c = p.c;
    const StoneAt s = face_stone(c, u, v, w.h, pattern);
    const bool shadow = pattern == 0;
    if (s.gap) {
        // the joints: deep, but of the stone's colour, not black
        p.put(gx, gy, v, kWStoneDark, 2, shadow);
        return;
    }
    uint8_t ramp = stone_ramp(s.id);
    if (s.odd) {
        // the big stone of another tone: pale and warm, lit along its top, in shade along its foot
        p.put(gx, gy, v, kWStoneWarm, 7 - (s.bottom ? 1 : 0) + (s.top ? 1 : 0), shadow);
        return;
    }
    // at 32 the corners of a stone are worn round: they fall back toward the joints
    if ((s.first || s.last) && (s.top || s.bottom) && c.T > 24) {
        p.put(gx, gy, v, ramp, 3, shadow);
        return;
    }
    if (s.big) {
        // a big stone, dressed: its face smooth and pale, lit along its top, in shade along its foot
        p.put(gx, gy, v, ramp, s.top ? 7 : (s.bottom ? 5 : 6), shadow);
        return;
    }
    int tone = s.top ? 6 : (s.bottom ? 4 : 5);
    if (s.first && !s.top) tone += 1;
    if ((s.id >> 4) % 4 == 1) tone -= 1;
    if (c.weather >= 1 && (s.bottom || s.top) && (spot(c, 45, u, v) & 15) < static_cast<uint64_t>(c.weather == 1 ? 2 : 6)) ramp = kWMoss, tone = s.top ? 5 : 4;
    p.put(gx, gy, v, ramp, tone, shadow);
}

// A pixel of the top: `u` along the wall, `across` from its back (0) to its front, in rows of the screen across a
// wall from west to east (`along_x`: its top shows w.rows of them, and a stone of its coping on edge may stand lower)
// and in columns across one from north to south (w.d of them); in a pattern, laid anew between joints from u = a to b.
void top_px(Pen& p, int gx, int gy, int u, int across, bool along_x, const Wall& w, int pattern = 0, int a = 0, int b = -1) {
    const LineCtx& c = p.c;
    const int depth = along_x ? w.rows : w.d;
    const StoneAt s = top_stone(c, u, across, depth, pattern, a, b);
    const bool shadow = pattern == 0;
    if (c.snowy) {
        p.put(gx, gy, w.h, kWSnow, across == 0 ? 8 : (s.gap ? 6 : 7), shadow);
        return;
    }
    uint8_t ramp = stone_ramp(s.id);
    if (s.gap) {
        p.put(gx, gy, w.h, ramp, 3, shadow);
        return;
    }
    if (s.on_edge) {
        // stones on edge: their thin tops of two tones, the higher lit, the lower in shade and a pixel down (what was
        // drawn of the top above it taken away, so the coping's line goes up and down)
        const int rise = along_x ? s.rise : 0, z = w.h + rise, tone = s.rise < 0 ? 5 : 7;
        if (rise < 0 && across == 0) p.clear(gx, gy - w.h);
        p.put(gx, gy, z, ramp, across == 0 ? tone + 1 : tone, shadow);
        return;
    }
    if (s.odd) ramp = kWStoneWarm;
    int tone = s.top ? 7 : (across == depth - 1 ? 5 : 6);
    if (s.first && !s.top) tone += 1;
    if ((s.id >> 4) % 3 == 1) tone -= 1;
    if (c.weather >= 1 && (spot(c, 46, u, across) & 7) < static_cast<uint64_t>(c.weather == 1 ? 1 : 3)) ramp = kWMoss, tone = 6;
    p.put(gx, gy, w.h, ramp, tone, shadow);
}

void wall_run(Pen& p, bool vertical) {
    const LineCtx& c = p.c;
    const Wall w = wall_of(c);
    const int T = c.T, nx = c.nx, ny = c.ny;
    const int back = ny - w.rows / 2, front = back + w.rows - 1;  // the rows of the top of a run from west to east
    const int left = nx - w.d / 2, right = left + w.d - 1;        // the columns of a run from north to south
    if (!vertical) {
        // the top, then the face, from the node block of one tile to that of the next
        for (int x = right + 1; x < left + T; ++x) {
            for (int gy = back; gy <= front; ++gy) top_px(p, x, gy, x, gy - back, true, w);
            for (int v = w.h - 1; v >= 0; --v) face_px(p, x, front, x, v, w);
        }
        return;
    }
    // from north to south: the top alone, back to front; the ends of stones stand out along its sides here and there
    for (int gy = front + 1; gy < back + T; ++gy) {
        for (int x = left; x <= right; ++x) top_px(p, x, gy, gy, x - left, false, w);
        const uint64_t s = spot(c, 52, ((gy % T) + T) % T, 0);
        if ((s & 7) == 0) p.put(left - 1, gy, w.h - 1, stone_ramp(s >> 8), 6);
        if (((s >> 4) & 7) == 0) p.put(right + 1, gy, w.h - 1, stone_ramp(s >> 12), 4);
    }
}

void wall_node(Pen& p, uint8_t mask, int variant, int pattern) {
    const LineCtx& c = p.c;
    const Wall w = wall_of(c);
    const int nx = c.nx, ny = c.ny, T = c.T, R = c.R;
    const int back = ny - w.rows / 2, front = back + w.rows - 1;
    const int left = nx - w.d / 2, right = left + w.d - 1;
    // the block where the runs meet: its top, and its face where no run goes south; the top has its lit back
    // edge (and its darker front edge) only where the wall ends there, not where it goes on to the north (south)
    const bool ew = (mask & (kLineE | kLineW)) != 0;
    for (int x = left; x <= right; ++x) {
        for (int gy = back; gy <= front; ++gy) {
            int across = gy - back;
            if ((gy == back && (mask & kLineN)) || (gy == front && (mask & kLineS))) across = 1;
            if (ew) top_px(p, x, gy, x, across, true, w);
            else top_px(p, x, gy, gy, x - left, false, w);
        }
        if (!(mask & kLineS))
            for (int v = w.h - 1; v >= 0; --v) face_px(p, x, front, x, v, w);
    }
    const bool ns = mask == (kLineN | kLineS);
    if (pattern > 0 && mask == (kLineE | kLineW)) {
        // the middle of the tile in its pattern, over what the runs and the block drew: the top and the face, from the
        // reach in from the west edge to as far in from the east one
        for (int x = R; x <= T - 1 - R; ++x) {
            for (int gy = back; gy <= front; ++gy) top_px(p, x, gy, x, gy - back, true, w, pattern, R, T - 1 - R);
            for (int v = w.h - 1; v >= 0; --v) face_px(p, x, front, x, v, w, pattern);
        }
    } else if (pattern > 0 && ns) {
        // the capstones from north to south, as far as the screen shows them inside the tile: their rows of the
        // ground, the height of the wall below the rows of the screen
        const int up = static_cast<int>(std::lround(c.V.rows_up(w.h))), a = R + up, b = T - 1 - R + up;
        for (int gy = a; gy <= b; ++gy)
            for (int x = left; x <= right; ++x) top_px(p, x, gy, gy, x - left, false, w, pattern, a, b);
    }
    if (variant == 1) {
        // a stile: three stones stick out of the wall as steps, on both sides
        const int steps = 3, rise = w.h / (steps + 1), out = c.S.pick(1, 2, 2), wide = c.S.pick(3, 4, 5);
        for (int s = 1; s <= steps; ++s) {
            const int z = s * rise;
            if (ns) {
                for (int k = 1; k <= out; ++k)
                    for (int gy = ny - wide / 2; gy < ny - wide / 2 + wide; ++gy) {
                        p.put(left - k, gy, z, kWStoneWarm, 6, false);
                        p.put(right + k, gy, z, kWStoneWarm, 5, false);
                    }
            } else {
                const int ahead = c.rows(out);  // (they stick out `out` pixels to the south)
                for (int x = nx - wide / 2; x < nx - wide / 2 + wide; ++x) {
                    for (int k = 1; k <= ahead; ++k) p.put(x, front + k, z, c.snowy ? uint8_t{kWSnow} : uint8_t{kWStoneWarm}, k == ahead ? 7 : 6, false);
                    p.put(x, front + ahead, z - 1, kWGap, 3, false);
                }
            }
        }
    } else if (variant == 2) {
        // a through-stone: one long stone that stands out of the face (or the sides)
        const int z = w.h / 2, len = c.S.pick(5, 7, 9);
        if (ns) {
            for (int gy = ny - 1; gy <= ny; ++gy) p.put(left - 1, gy, z, kWStone, 6), p.put(right + 1, gy, z, kWStone, 4);
        } else {
            const int ahead = front + c.rows(1);
            for (int x = nx - len / 2; x < nx - len / 2 + len; ++x) {
                p.put(x, ahead, z, kWStone, 7, false);
                p.put(x, ahead, z - 1, kWStone, 5, false);
                p.put(x, ahead, z - 2, kWGap, 3, false);
            }
        }
    } else if (variant == 3) {
        // ivy over the top and down the face (or along the sides)
        const int span = c.S.pick(5, 8, 10);
        if (ns) {
            for (int gy = ny - 1; gy < ny - 1 + span; ++gy)
                for (int x = left - 1; x <= right + 1; ++x)
                    if ((spot(c, 64, x, gy) & 3) != 0) p.put(x, gy, w.h, kWIvy, (spot(c, 65, x, gy) & 1) ? 6 : 4, false);
        } else {
            for (int x = nx - span / 2; x < nx - span / 2 + span; ++x) {
                const uint64_t s = spot(c, 61, x, 0);
                const int down = static_cast<int>(s % static_cast<uint64_t>(w.h * 2 / 3)) + 2;
                for (int gy = back; gy <= front; ++gy) p.put(x, gy, w.h, kWIvy, (spot(c, 62, x, gy) & 1) ? 6 : 5);
                for (int v = w.h - 1; v >= w.h - down && v >= 0; --v) p.put(x, front, v, kWIvy, (spot(c, 63, x, v) % 3) == 0 ? 6 : (v == w.h - down ? 3 : 4));
            }
        }
    }
}

}  // namespace

const KindDef& fence_kind() {
    static const KindDef k{{"fence", "a fence of wooden posts with two rails, or of white pickets; it greys with the years", {"rails", "pickets"},
                            {"a stout post with a cap", "a broken rail, or a picket gone", "a sign on a post"}, 1, true},
                           fence_inks, fence_geometry, fence_run, fence_node};
    return k;
}

const KindDef& railing_kind() {
    static const KindDef k{{"railing", "a railing of iron bars with a top rail, on a low kerb of stone", {"iron", "green"},
                            {"a lamp on a post (lit at dusk)", "a post with a ball"}, 1, true},
                           railing_inks, railing_geometry, railing_run, railing_node};
    return k;
}

const KindDef& wall_kind() {
    static const KindDef k{{"wall", "a low wall of dry stone, knee high, with flat capstones along its top", {"dry"},
                            {"a stile of stones that stick out as steps", "a through-stone", "ivy"}, 1, true, kWallPatterns},
                           wall_inks, wall_geometry, wall_run, wall_node};
    return k;
}

}  // namespace spritegen::tiles::line_detail
