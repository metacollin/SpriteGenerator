// Tile generator: the halls, ramparts and modules as they were drawn before
// part 3 of the buildings pass built them as volumes: each one box, its front
// and its roof drawn flat in screen space, with the ground in full (a pixel of
// height lifts a point a row, as a pixel of depth on the ground does), and
// its shadow cast as a fixed band. Kept, as it was, for the before/after
// sheet of `tilegen buildings` alone: no map, bake or other picture draws
// anything with it (see draw_building_before in buildings.hpp).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "buildings_internal.hpp"
#include "solids.hpp"
#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles::building_detail {

namespace first {

namespace {

// The first view, where depth on the ground counted in full: the view these drawings were made in (and that of their
// stacks); nothing else is drawn in it.
Projection first_view() { return Projection{1.0, 1.0, 0.0}; }

// The stack of a hall, as it was: on the ridge of a roof that falls to the south, in the first view.
struct StackPlan {
    double x = 0, gy = 0;               // its axis: across, and its depth on the ground
    int r = 9, crown = 11, flue = 7;    // the radii of its shaft, its crown, its flue
    int crown_h = 3;                    // the height of the crown's round side
    double top = 0;                     // the height of its top
    // the roof's south slope, which it stands on: z = roof_z0 + roof_slope * (y - roof_y0)
    double roof_y0 = 0, roof_z0 = 0, roof_slope = 0;
    // The middle of its top on the screen (where its smoke rises).
    double mouth_x() const { return x; }
    double mouth_y() const { return gy - top; }
};

// (Nine pixels long on tiles of 32, the first five strong; as long to a
// tile on smaller ones.)
void cast_shadow(const Scale& S, Pic& p, int W, int H) {
    const Canvas before = p.c;
    const auto stood = [&](int x, int y) {
        if (!p.in(x, y)) return false;
        return stands(before.px[p.at(x, y)].ramp);
    };
    const int reach = S.px(9), strong = S.px(5);
    for (int y = -p.M; y < H + p.M; ++y)
        for (int x = -p.M; x < W + p.M; ++x) {
            if (stood(x, y)) continue;
            int near = 0;
            for (int k = 1; k <= reach && !near; ++k)
                if (stood(x - k, y - (k + 1) / 2)) near = k;
            if (near) p.put(x, y, near <= strong ? kShade : kShade2, 4);
        }
}

StackPlan hall_stack(const Scale& S, int H, int Hf, int ridge, int x) {
    StackPlan st;
    st.x = x;
    st.r = S.px(18) / 2;
    st.crown = st.r + S.px(2);
    st.flue = st.r - S.px(2);
    st.crown_h = S.px(3);
    // the south slope of the roof: from the eaves (the top of the front, Hf up over the foot of the front on row
    // H) it rises 0.9 of its run; a point of it on the ground at depth y is on row 1.9 y - Hf - 0.9 H of the screen
    st.roof_y0 = H;
    st.roof_z0 = Hf;
    st.roof_slope = -0.9;
    // the axis stands on the ridge, where the slope meets the row on which the ridge ends; the middle of the top
    // of the crown is as high on the screen as it always was, 38 pixels above the hall on tiles of 32
    st.gy = (ridge + Hf + 0.9 * H) / 1.9;
    st.top = st.gy + S.px(38);
    return st;
}

void draw_stack(const Scale& S, Pic& p, const StackPlan& st, uint64_t seed, bool snowy, int roof_from, int roof_to) {
    Solids so(p, first_view());
    so.floor(st.roof_y0, st.roof_z0, st.roof_slope);
    const auto roof_at = [&](double y) { return st.roof_z0 + st.roof_slope * (y - st.roof_y0); };
    const double foot = roof_at(st.gy + st.crown), neck = st.top - st.crown_h;
    // the inside of the flue, seen through its mouth: the far side faces us, brick by the rim, soot further down
    const auto flue = [&](const Surf& f) {
        if (f.v < S.px(4)) return Paint{kBrick, f.v < S.px(2) ? 3 : 2};
        return Paint{kSoot, f.v < S.px(8) ? 2 : 1};
    };
    // the shaft: courses of brick, half a brick apart, and every so far a band of stone, all of them level rings
    // round it; a darker course where it meets the roof; soot near the top
    const int band = S.px(24), stone = S.px(4), course = S.px(4), brick = S.px(5), bond = S.px(2), soot = S.px(14);
    so.cylinder(V3{st.x, st.gy, foot}, st.r, neck - foot, [&](const Surf& f) {
        if (f.face == Face::inside) return flue(f);
        if (f.face != Face::side) return Paint{kSoot, 1};  // under the crown
        const int down = static_cast<int>(std::floor(neck - f.p.z));  // rows below the crown
        const bool low = f.p.z - roof_at(f.p.y) < 1;
        int tone = f.band - (low ? 1 : 0);
        const int in_band = floor_mod(down, band);
        if (in_band >= band - stone) return Paint{kStonePale, tone + (in_band == band - stone ? 1 : 0)};
        const int c = floor_div(down, course);
        const int along = static_cast<int>(std::floor(f.u)) + (c % 2) * bond;
        if (floor_mod(down, course) == course - 1 || floor_mod(along, brick) == brick - 1) tone -= 1;
        if (down < soot) {
            if (!S.small() && hash3(seed, along, down) % 3 == 0) return Paint{kSoot, 3};
            tone -= 1;
        }
        return Paint{kBrick, tone};
    }, st.flue);
    // the crown: a ring of stone round the mouth, seen whole from above; its round side under it, lit under the
    // rim; snow on it in a frost, but not by the warm mouth
    const double sooty = st.flue + S.px(2);
    so.cylinder(V3{st.x, st.gy, neck}, st.crown, st.crown_h, [&](const Surf& f) {
        if (f.face == Face::inside) return flue(f);
        if (f.face == Face::side) {
            const int row = static_cast<int>(std::floor(st.crown_h - f.v));  // 0 under the rim
            return Paint{kStonePale, f.band + (row == 0 ? 2 : (row >= st.crown_h - 1 ? -2 : 0))};
        }
        const double d2 = f.u * f.u + f.v * f.v, lean = f.u + f.v;
        if (snowy && d2 > sooty * sooty) return Paint{kSnow, lean < -0.3 * st.crown ? 8 : 7};
        if (!S.small() && d2 < sooty * sooty && hash3(seed, static_cast<int>(std::floor(f.u)) + 4096, static_cast<int>(std::floor(f.v)) + 4096) % 3 == 0)
            return Paint{kSoot, 3};
        return Paint{kStonePale, lean < -0.5 * st.crown ? 5 : (lean > 0.6 * st.crown ? 3 : 4)};
    }, st.flue);
    // its shade on the roof, by the one light: the pixels of the south slope whose point the stack keeps from it,
    // two tones darker, and one along the far side of the shade
    const double tall = st.top - foot;
    const int x0 = static_cast<int>(std::floor(st.x)) - st.crown - 1, x1 = static_cast<int>(std::ceil(st.x + st.crown + tall)) + 1;
    const int w = x1 - x0 + 1, rows = std::max(0, roof_to - roof_from);
    std::vector<uint8_t> core(static_cast<std::size_t>(w) * static_cast<std::size_t>(rows), 0);
    const auto roof = [&](int x, int y) { return y >= roof_from && y < roof_to && x >= x0 && x <= x1 && so.owner(x, y) < 0 && p.solid(x, y); };
    const auto shaded = [&](int x, int y) { return roof(x, y) && core[static_cast<std::size_t>(y - roof_from) * w + (x - x0)]; };
    for (int y = roof_from; y < roof_to; ++y)
        for (int x = x0; x <= x1; ++x) {
            if (!roof(x, y)) continue;
            const double gy = (y + 0.5 + st.roof_z0 - st.roof_slope * st.roof_y0) / (1 - st.roof_slope);
            if (!so.lit(V3{x + 0.5, gy, roof_at(gy)})) core[static_cast<std::size_t>(y - roof_from) * w + (x - x0)] = 1;
        }
    for (int y = roof_from; y < roof_to; ++y)
        for (int x = x0; x <= x1; ++x) {
            if (!roof(x, y)) continue;
            if (shaded(x, y)) p.shade(x, y, -2);
            else if (shaded(x - 1, y) || shaded(x, y - 1)) p.shade(x, y, -1);
        }
}


// The places of a front, a tile apart, the middle one the door's (see the house).
std::vector<int> slots_of(const Scale& S, int w, int x0, int x1) {
    const int T = S.T;
    std::vector<int> slot;
    for (int k = 0; k <= w; ++k) {
        const int cx = w % 2 ? T / 2 + T * k : T * k;
        if (cx - T / 2 >= x0 + S.px(2) && cx + T / 2 <= x1 - S.px(2)) slot.push_back(cx);
    }
    return slot;
}

// ================================================================= hall ==

const int kHallInset = 4;  // the roof reaches this far beyond the walls

int hall_front(const Scale& S, const Building& b) { return S.px(b.storeys == 1 ? 128 : 96); }

struct HallPlan {
    int W, H, Hf, R, x0, x1;
    std::vector<int> slot;
    std::vector<uint8_t> windows;  // per slot: 1 a window, 0 blank wall (the middle: the door)
    int stack_x;                   // the middle of the stack
    bool lantern;
};

HallPlan plan_hall(const Scale& S, const Building& s, FeatureRng& rng) {
    HallPlan h;
    h.W = S.T * s.w;
    h.H = S.T * s.h;
    h.Hf = hall_front(S, s);
    h.R = h.H - h.Hf;
    h.x0 = S.px(kHallInset);
    h.x1 = h.W - h.x0;
    h.slot = slots_of(S, s.w, h.x0, h.x1);
    const int n = static_cast<int>(h.slot.size());
    const int rule = rng.chance(0.5) ? 90 : 150;
    const int steps = 1 + rng.below(3);
    const uint64_t bits = rng.next();
    h.windows = symmetric_row(n, rule, steps, bits);
    int any = 0;
    for (int i = 0; i < n; ++i) any += i != n / 2 && h.windows[static_cast<std::size_t>(i)];
    if (any * 3 < n) std::fill(h.windows.begin(), h.windows.end(), 1);  // a hall wants light
    h.stack_x = rng.chance(0.5) ? S.px(28) : h.W - S.px(28);
    h.lantern = s.shape == 1;
    return h;
}

// The rows of a hall's front: the plinth; its windows' heads below the cornice, their sills above the plinth.
const int kHallPlinth = 10, kHallHead = 18, kHallSill = 8;

void draw_hall(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part == 1) return;
    FeatureRng rng(s.seed, salt("hall"));
    const HallPlan h = plan_hall(S, s, rng);
    const int W = h.W, H = h.H, Hf = h.Hf, R = h.R, x0 = h.x0, x1 = h.x1, T = S.T;
    const bool dusk = std::string_view(biome_of(tint).name) == "twilight";
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";
    const bool iron = s.wall == 1;
    TorusLayout L = patches_of(s);
    const Grid stain = L.blobs(1, life_rule("B4678/S35678"), 0.44, 30);
    const auto stained = [&](int x, int y) { return patch_at(S, stain, x, y) != 0; };
    const uint8_t door_paint = static_cast<uint8_t>(kGreen + s.paint);

    // ---- the front
    const int plinth = S.px(kHallPlinth), cornice = H - Hf;  // the cornice runs along the top of the front
    // bricks: courses of four rows on tiles of 32, three on smaller ones; the plinth's of five, in proportion
    const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2, pc = S.px(5), pl = S.px(12);
    // iron: plates two tiles wide and a storey high, rivets four pixels apart on tiles of 16
    const int plate_w = S.px(64), plate_h = S.px(40), rivet = S.pick(4, 5, 6), inset = S.pick(2, 3, 4);
    for (int y = cornice; y < H; ++y)
        for (int x = x0; x < x1; ++x) {
            const int v = H - 1 - y;
            if (v < plinth) {
                // a plinth of blue engineering brick
                const int course = v / pc, lv = v % pc, lu = floor_mod(x + (course % 2) * (pl / 2), pl);
                p.put(x, y, lv == pc - 1 || lu == pl - 1 ? kMortar : kPlate, lv == pc - 1 || lu == pl - 1 ? 3 : (lv == pc - 2 ? 5 : 4));
                continue;
            }
            if (iron) {
                // riveted plates, two tiles wide and a storey high, lapped
                const int lu = floor_mod(x - x0, plate_w), lv = floor_mod(v - plinth, plate_h);
                int tone = 4;
                if (lu == 0 || lv == plate_h - 1) tone = 2;
                else if (lu == 1 || lv == plate_h - 2) tone = 5;
                if ((lu == inset || lu == plate_w - inset) && lv % rivet == rivet / 2) tone = 6;  // rivets
                if ((lv == plate_h - 1 - inset || lv == inset) && lu % rivet == rivet / 2) tone = 6;
                p.put(x, y, kPlate, tone + (stained(x, y) ? -1 : 0));
                continue;
            }
            const int course = (v - plinth) / bc, lv = (v - plinth) % bc;
            const int u = x + (course % 2) * bond, lu = floor_mod(u, bl);
            if (lv == bc - 1 || lu == bl - 1) {
                p.put(x, y, kMortar, 4);
                continue;
            }
            const uint64_t r = hash3(s.seed, course, floor_div(u, bl));
            const uint8_t ramp = r % 7 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 7 == 1 ? static_cast<uint8_t>(kBrickOrange) : static_cast<uint8_t>(kBrick));
            p.put(x, y, ramp, (lv == bc - 2 ? 5 : (lv == 0 ? 3 : 4)) - (stained(x, y) ? 1 : 0));
        }
    // pilasters between the places, and at the ends (their shaded side a pixel on tiles of 16)
    const int pw = S.px(10), dark = S.small() ? 1 : 2;
    std::vector<int> piers = {x0, x1 - pw};
    for (std::size_t i = 0; i + 1 < h.slot.size(); ++i) piers.push_back((h.slot[i] + h.slot[i + 1]) / 2 - pw / 2);
    for (const int px : piers)
        for (int y = cornice + S.px(8); y < H - plinth; ++y)
            for (int x = px; x < px + pw; ++x) {
                const int u = x - px, v = H - plinth - 1 - y;
                int tone = u == 0 ? 6 : (u >= pw - dark ? 2 : (u == pw - dark - 1 ? 3 : 5));
                if (!iron && (v % bc == bc - 1)) tone -= 1;
                p.put(x, y, iron ? kPlate : kBrick, tone);
                if (v < S.px(4)) p.put(x, y, kStonePale, u == 0 ? 6 : (u >= pw - dark ? 3 : 5));  // its base
            }
    // the cornice: a band of stone with dentils under it, in the shade of the eaves
    {
        const int band = S.px(6), dentil = S.pick(4, 5, 6), gap = dentil / 2;
        for (int x = x0; x < x1; ++x) {
            for (int k = 0; k < band; ++k) p.put(x, cornice + S.px(2) + k, kStonePale, k == 0 ? 7 : (k == band - 1 ? 3 : 5));
            if (floor_mod(x, dentil) < gap) p.put(x, cornice + S.px(8), kStonePale, 4), p.put(x, cornice + S.px(8) + 1, kStonePale, 2);
        }
    }
    // the windows: tall, round at the top, of small panes in iron frames
    // (on tiles of 16 a mullion down the middle and transoms only)
    const int n = static_cast<int>(h.slot.size());
    const int sill = H - plinth - S.px(kHallSill), head = cornice + S.px(kHallHead);
    const int pane_w = S.pick(0, 5, 6), pane_h = S.pick(4, 6, 7), sill_rows = S.small() ? 1 : 2;
    for (int i = 0; i < n; ++i) {
        const int cx = h.slot[static_cast<std::size_t>(i)];
        if (i == n / 2) continue;
        if (!h.windows[static_cast<std::size_t>(i)]) {
            // a blank bay: a ventilator of louvres
            const int lv = S.px(4);
            for (int y = head + S.px(10); y < head + S.px(26); ++y)
                for (int x = cx - S.px(8); x < cx + S.px(8); ++x) p.put(x, y, kTinDark, (y - head) % lv == 0 ? 6 : ((y - head) % lv == lv - 1 ? 1 : 3));
            continue;
        }
        const int half = S.px(11), spring = head + half, arch = S.px(3);
        const bool lit = dusk && (i % 2 == 0 || i == n - 1 - n / 2);
        for (int y = head - arch; y <= sill + S.px(2); ++y)
            for (int x = cx - half - arch; x < cx + half + arch; ++x) {
                const double dx = x + 0.5 - cx, dy = y + 0.5 - spring;
                const bool glass = std::abs(dx) < half && (y >= spring || dx * dx + dy * dy < half * half) && y < sill;
                const bool ring = !glass && std::abs(dx) < half + arch && y < spring && dx * dx + dy * dy < (half + arch) * (half + arch);
                if (glass) {
                    const int gx = pane_w ? floor_mod(x - (cx - half), pane_w) : 0, gy = floor_mod(y - head, pane_h);
                    if ((pane_w && gx == pane_w - 1) || gy == pane_h - 1 || x == cx - 1 || x == cx) {
                        p.put(x, y, kIron, (pane_w ? gx == pane_w - 1 : x == cx - 1 || x == cx) && gy == pane_h - 1 ? 4 : 2);  // the iron of the frames
                        continue;
                    }
                    if (lit) {
                        p.put(x, y, kLamp, y > (head + sill) / 2 ? 7 : 6);
                        continue;
                    }
                    const int col = pane_w ? floor_div(x - (cx - half), pane_w) : (x < cx ? 0 : 1);
                    const bool broken = weather >= 2 && hash3(s.seed, col + 31 * i, floor_div(y - head, pane_h)) % 9 == 0;
                    int tone = broken ? 0 : ((x - cx + y) % 13 == 0 ? 5 : (y < spring ? 3 : 2));
                    if (!broken && dx < 0 && y < (head + sill) / 2) tone += 1;  // the sky in the upper left
                    p.put(x, y, kGlass, tone);
                } else if (ring) {
                    p.put(x, y, kStonePale, dx < 0 ? 6 : 4);  // the arch of stone over the window
                }
            }
        for (int x = cx - half - S.px(2); x < cx + half + S.px(2); ++x) {
            p.put(x, sill, kStonePale, 7);
            if (sill_rows == 2) p.put(x, sill + 1, kStonePale, 4);
            p.shade(x, sill + sill_rows, -1);
        }
    }
    // the door: two wide leaves of planks under an iron lintel with rivets
    {
        const int cx = W / 2, dw = S.px(26), top = H - S.px(70), lintel = S.px(6), stud = S.pick(4, 5, 6);
        const int plank = S.px(7), batten1 = S.px(20), batten2 = S.px(50);
        for (int y = top - lintel; y < top; ++y)
            for (int x = cx - dw - S.px(4); x < cx + dw + S.px(4); ++x)
                p.put(x, y, kIron, y == top - lintel ? 6 : (y == top - 1 ? 2 : ((x - cx) % stud == 0 && y == top - lintel / 2 ? 7 : 4)));
        for (int y = top; y < H; ++y)
            for (int x = cx - dw; x < cx + dw; ++x) {
                const int u = x - (cx - dw), v = y - top;
                int tone = floor_mod(u, plank) == plank - 1 ? 2 : (floor_mod(u, plank) == 0 ? 5 : 4);
                if (x == cx - 1 || x == cx) tone = 1;  // the leaves meet
                if (v < S.px(4)) tone -= 2;
                else if (v < S.px(6)) tone -= 1;
                if (v == batten1 || v == batten2) tone = 6;      // the battens
                p.put(x, y, door_paint, tone);
                if ((v == batten1 || v == batten2) && (u % plank == S.px(3))) p.put(x, y, kIron, 6);  // bolts
            }
        const int rows = S.px(3);
        for (int x = cx - dw - S.px(2); x < cx + dw + S.px(2); ++x)  // the sill, of stone
            for (int k = 0; k < rows; ++k) p.put(x, H + k, kStonePale, k == 0 ? 7 : (k == rows - 1 ? 3 : 5));
    }
    // downpipes of copper on the piers at the ends (a pixel wide on tiles of 16)
    {
        const int pipe = S.small() ? 1 : 2;
        for (const int px : {x0 + S.px(4), x1 - S.px(6)})
            for (int y = cornice + S.px(4); y < H - S.px(2); ++y) {
                p.put(px, y, weather >= 2 ? kVerdigris : kCopper, 6);
                if (pipe == 2) p.put(px + 1, y, weather >= 2 ? kVerdigris : kCopper, 4);
                if ((y - cornice) % S.px(24) == S.px(12)) p.put(px - 1, y, kBrass, 6), p.put(px + pipe, y, kBrass, 4);  // brackets
            }
    }

    // ---- the roof, along the front
    const int eave = R + S.px(2), ridge_top = std::clamp(R / 7, S.px(6), S.px(10)), ridge_bot = ridge_top + S.px(4);
    const int lip = S.small() ? 1 : 2;  // the rows of the gutter below the eave
    const uint8_t sheet = s.roof == 0 ? (weather >= 2 ? static_cast<uint8_t>(kTinRed) : static_cast<uint8_t>(kTin))
                                      : (s.roof == 1 ? (weather >= 1 ? static_cast<uint8_t>(kVerdigris) : static_cast<uint8_t>(kCopper)) : static_cast<uint8_t>(kSlate));
    const Grid rust = L.blobs(2, life_rule("B4678/S35678"), 0.42, 30);
    // slates as on a house; corrugated sheet with ridges four pixels apart at every size, sheets a tile long; copper in pans a quarter of a tile wide
    const int course = S.px(6), slate = S.px(10), pan = S.px(8);
    const bool soft = course >= 5;
    for (int y = 0; y < eave; ++y)
        for (int x = 0; x < W; ++x) {
            if (snowy && !(y >= ridge_top && y < ridge_bot)) {
                p.put(x, y, kSnow, (y % S.px(8) == 0 ? 6 : 7) - (y < ridge_top ? 0 : 0));
                continue;
            }
            int tone;
            uint8_t ramp = sheet;
            if (y >= ridge_top && y < ridge_bot) {
                static const int cap[4] = {7, 6, 4, 2};
                const int band = ridge_bot - ridge_top, rr = y - ridge_top;
                tone = cap[rr == band - 1 ? 3 : rr * 3 / std::max(1, band - 1)];
            } else if (s.roof == 2) {
                // slate in courses, as on a house
                const int v = y < ridge_top ? y : eave - 1 - y, c = v / course, rr = course - 1 - v % course;
                const int lu = floor_mod(x + (c % 2) * (slate / 2) + static_cast<int>(hash3(s.seed, c, 2) % static_cast<uint64_t>(slate)), slate);
                tone = rr == 0 ? 2 : (rr == 1 && soft ? 3 : (lu == 0 ? 2 : (rr == course - 1 ? 6 : 5)));
                if (y < ridge_top) tone += 1;
            } else {
                // corrugated sheet (or standing seams of copper): ridges running down the slope
                static const int ridges[4] = {6, 7, 5, 3};
                tone = s.roof == 1 ? (floor_mod(x, pan) == 0 ? 7 : (floor_mod(x, pan) == 1 ? 3 : 5)) : ridges[floor_mod(x, 4)];
                const int v = y < ridge_top ? y : eave - 1 - y;
                if (floor_mod(v, T) == T - 1) tone = 2;  // where one sheet laps over the next
                if (floor_mod(v, T) == 0) tone += 1;
                if (y < ridge_top) tone += 1;
                if (weather >= 1 && s.roof == 0 && patch_at(S, rust, x, y) && (weather >= 2 || floor_mod(x, S.px(40)) < S.px(18))) ramp = kRust, tone = std::min(tone, 5);
            }
            p.put(x, y, ramp, tone);
        }
    for (int y = 0; y < eave; ++y) {  // the verges (a pixel on tiles of 16)
        p.put(0, y, kTinDark, 5), p.put(W - 1, y, kTinDark, 2);
        if (!S.small()) p.put(1, y, kTinDark, 4), p.put(W - 2, y, kTinDark, 3);
    }
    for (int x = 0; x < W; ++x) {  // a gutter of copper along the eaves, and its shade on the front
        p.put(x, eave - 1, kCopper, 6);
        if (lip == 2) p.put(x, eave, kCopper, 4);
        p.put(x, eave + lip - 1, kCopperBrown, 2);
        for (int y = eave + lip; y < eave + lip + S.px(6); ++y) p.shade(x, y, y < eave + lip + S.px(3) ? -2 : -1);
    }
    // a lantern along the ridge: a low wall of louvres under a roof of its own
    if (h.lantern) {
        const int lx0 = W / 4, lx1 = W - W / 4, ly1 = ridge_bot + S.px(6), ly0 = ly1 - S.px(22), roof = S.px(8), post = S.px(24);
        for (int y = ly0; y < ly1; ++y)
            for (int x = lx0; x < lx1; ++x) {
                if (y < ly0 + roof) {
                    static const int ridges[4] = {6, 7, 5, 3};
                    p.put(x, y, snowy ? static_cast<uint8_t>(kSnow) : sheet, snowy ? 7 : (y == ly0 + roof - 1 ? 2 : ridges[floor_mod(x, 4)] + (y == ly0 ? 1 : 0)));
                    continue;
                }
                const int v = y - (ly0 + roof);
                const bool at_post = floor_mod(x - lx0, post) < S.px(2);
                p.put(x, y, at_post ? kIron : kTinDark, at_post ? (floor_mod(x - lx0, post) == 0 ? 5 : 3) : (v % 3 == 0 ? 6 : (v % 3 == 2 ? 1 : 3)));
            }
        for (int x = lx0; x < lx1 + S.px(4); ++x) p.shade(x, ly1, -2), p.shade(x, ly1 + 1, -1);
    }
    cast_shadow(S, p, W, H);
    // ---- the stack, on the ridge (drawn after the shadow of the hall: its own falls on the roof)
    const StackPlan st = hall_stack(S, H, Hf, ridge_bot, h.stack_x);
    draw_stack(S, p, st, s.seed, snowy, ridge_bot, eave);
    if (s.smoke == 1) smoke(S, p, static_cast<int>(st.mouth_x()) - S.px(2), static_cast<int>(std::floor(st.mouth_y())), frame, true);
}

// =============================================================== module ==

int module_front(const Scale& S, const Building& b) { return S.px(b.storeys == 1 ? 96 : 64); }

uint8_t light_of(const Building& s) { return static_cast<uint8_t>(kCyan + s.paint); }

// The rows of a module's windows: below the band of lights, and how deep a strip is on one storey and on two.
struct ModuleWindows {
    int y0, y1;
};
ModuleWindows module_windows(const Scale& S, int H, int Hf) {
    const int y0 = H - Hf + S.px(18);
    return {y0, std::min(H - S.px(30), y0 + (Hf > S.px(64) ? S.px(36) : S.px(12)))};
}

void draw_module(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part == 1) return;
    (void)tint;
    const int T = S.T, W = T * s.w, H = T * s.h, Hf = module_front(S, s), R = H - Hf;
    const int x0 = S.px(2), x1 = W - x0;
    const bool housing = s.wall == 1;
    const uint8_t light = light_of(s), skin = housing ? static_cast<uint8_t>(kHullDark) : static_cast<uint8_t>(kHull);
    FeatureRng rng(s.seed, salt("module"));
    const std::vector<int> slot = slots_of(S, s.w, x0, x1);
    const int n = static_cast<int>(slot.size());
    const int rule = rng.chance(0.5) ? 90 : 150;
    const int steps = 1 + rng.below(3);
    const uint64_t bits = rng.next();
    const std::vector<uint8_t> win = symmetric_row(n, rule, steps, bits);
    TorusLayout L = patches_of(s);
    const Grid grime = L.blobs(1, life_rule("B4678/S35678"), 0.44, 30);

    // ---- the roof, seen from above: plates, a rim, vents and a hatch, solar cells or a mast
    {
        const int off = S.px(8), plate_h = S.px(24);  // plates a tile wide
        for (int y = 0; y < R; ++y)
            for (int x = 0; x < W; ++x) {
                const int lx = floor_mod(x - off, T), ly = floor_mod(y - off, plate_h);
                int tone = 6;
                if (lx == 0 || ly == 0) tone = 4;
                else if (lx == 1 || ly == 1) tone = 7;
                if (weather > 0 && patch_at(S, grime, x, y) && (weather >= 2 || (x + y) % 3 == 0)) tone -= 1;
                p.put(x, y, skin, tone);
            }
    }
    {  // the rim along the front, lit along its top (two rows on tiles of 16)
        static const int rim[4] = {8, 7, 5, 3};
        const int rows = S.px(4);
        for (int x = 0; x < W; ++x)
            for (int k = 0; k < rows; ++k) {
                const int i = k == rows - 1 ? 3 : (rows == 4 ? k : (k == 0 ? 0 : 2));
                p.put(x, R - rows + k, i == 3 ? static_cast<uint8_t>(kHullDark) : skin, rim[i]);
            }
        for (int y = 0; y < R - 1; ++y) {
            p.put(0, y, skin, 7), p.put(W - 1, y, kHullDark, 3);
            if (!S.small()) p.put(1, y, skin, 6), p.put(W - 2, y, kHullDark, 4);
        }
    }
    if (s.shape == 1) {
        // a solar array: rows of dark cells in silver frames
        const int ax0 = S.px(10), ax1 = W - S.px(10), ay0 = S.px(6), ay1 = R - S.px(12), cw = S.px(12), ch = S.px(10), glint = S.px(3);
        for (int y = ay0; y < ay1; ++y)
            for (int x = ax0; x < ax1; ++x) {
                const int cu = floor_mod(x - ax0, cw), cv = floor_mod(y - ay0, ch);
                if (cu == cw - 1 || cv == ch - 1) {
                    p.put(x, y, kHull, cu == cw - 1 && cv == ch - 1 ? 7 : 6);
                    continue;
                }
                p.put(x, y, kSolar, cu + cv < glint ? 6 : (cu > cw - 1 - glint && cv > ch - 1 - glint ? 3 : 4));  // a glint in the corner of each cell
            }
    } else {
        // vents: grilles in boxes; a hatch
        const int vw = S.px(20), vh = S.px(14), slat = S.px(3);
        for (int i = 0; i < std::max(1, s.w / 3); ++i) {
            const int vx = S.px(14) + i * S.px(64) + static_cast<int>(hash3(s.seed, i, 3) % static_cast<uint64_t>(S.px(16)));
            const int vy = S.px(6) + static_cast<int>(hash3(s.seed, i, 4) % static_cast<uint64_t>(std::max(1, R - S.px(28))));
            if (vx + vw > W - S.px(6)) continue;
            for (int y = vy; y < vy + vh; ++y)
                for (int x = vx; x < vx + vw; ++x) {
                    const int u = x - vx, v = y - vy;
                    int tone = (u == 0 || v == 0) ? 7 : ((u == vw - 1 || v == vh - 1) ? 3 : (v % slat == slat / 2 ? 2 : 5));
                    p.put(x, y, kHullDark, tone);
                }
            for (int x = vx + S.px(2); x < vx + vw + S.px(2); ++x) p.shade(x, vy + vh, -2);
        }
        // a core of machinery: a box with louvres, and conduits that run from it to the rim
        const int bx = S.px(10) + static_cast<int>(hash3(s.seed, 7, 1) % static_cast<uint64_t>(S.px(8))), by = R - S.px(30), bw = std::min(S.px(40), W / 3), bh = S.px(18);
        const int lid = S.px(8), louvre = S.px(4);
        for (int y = by - lid; y < by + bh; ++y)
            for (int x = bx; x < bx + bw; ++x) {
                const int u = x - bx, v = y - by;
                if (v < 0) {
                    p.put(x, y, kHullDark, v == -lid ? 7 : (u == bw - 1 ? 3 : 6));  // its top
                    continue;
                }
                p.put(x, y, kHullDark, u == 0 ? 6 : (u == bw - 1 ? 2 : (v % louvre == louvre - 1 ? 2 : 4)));
            }
        for (int x = bx + S.px(2); x < bx + bw + S.px(4); ++x) p.shade(x, by + bh, -2), p.shade(x, by + bh + 1, -1);
        for (const int cy : {by + S.px(4), by + S.px(10)})
            for (int x = bx + bw; x < W - S.px(4); ++x) {
                p.put(x, cy, light, 6);
                p.put(x, cy + 1, kHullDark, 3);
                if (floor_mod(x - bx, S.px(24)) == 0) p.put(x, cy - 1, kHull, 7), p.put(x, cy + 2, kHull, 4);  // clamps
            }
        const int hw = S.px(16), hh = S.px(14), stripe = S.pick(4, 4, 6);  // (hazard stripes two pixels wide on smaller tiles)
        const int hx = W / 2 - hw / 2, hy = std::max(S.px(4), R / 2 - S.px(16));
        for (int y = hy; y < hy + hh; ++y)
            for (int x = hx; x < hx + hw; ++x) {
                const int u = x - hx, v = y - hy;
                p.put(x, y, kHazard, (u == 0 || v == 0) ? 7 : ((u == hw - 1 || v == hh - 1) ? 3 : (floor_mod(u + v, stripe) < stripe / 2 ? 5 : 2)));
            }
    }
    // a mast with a beacon that blinks, at one end of the roof (a pixel wide on tiles of 16)
    {
        const int mx = W - S.px(14), mbase = R / 2 + S.px(4), mtop = mbase - S.px(40), wide = S.small() ? 1 : 2;
        for (int y = mtop; y < mbase; ++y) {
            p.put(mx, y, kIron, 6);
            if (wide == 2) p.put(mx + 1, y, kIron, 3);
        }
        for (int k = 1; k <= S.px(6); ++k) p.put(mx + wide - 1 + k, mbase - (k + 1) / 2 + 1, kShade, 4);  // its shadow
        for (const int dy : {S.px(12), S.px(24)}) {
            for (int k = 1; k <= S.px(2); ++k) p.put(mx - S.px(3) + k - 1, mtop + dy, kIron, 5), p.put(mx + wide - 1 + k, mtop + dy, kIron, 4);
        }
        const bool on = frame % 4 < 2;
        p.put(mx, mtop - 1, kCrimson, on ? 8 : 3);
        if (wide == 2) p.put(mx + 1, mtop - 1, kCrimson, on ? 7 : 2);
        p.put(mx, mtop - 2, kCrimson, on ? 7 : 3);
        if (wide == 2) p.put(mx + 1, mtop - 2, kCrimson, on ? 6 : 2);
    }

    // ---- the front: panels, a band of lights under the rim, windows, the door
    const int skirt = S.px(6), dirt = S.px(24);
    for (int y = R; y < H; ++y)
        for (int x = x0; x < x1; ++x) {
            const int v = H - 1 - y, lu = floor_mod(x - x0, T), lv = floor_mod(v, T);
            int tone = 4;
            if (lu == 0) tone = 2;
            else if (lu == 1) tone = 5;
            if (lv == T - 1) tone = 2;
            if (lv == T - 2) tone = 5;
            if (v < skirt) tone = v == skirt - 1 ? 5 : 3;  // the skirt
            if (weather > 0 && patch_at(S, grime, x, y) && v < dirt) tone -= 1;
            p.put(x, y, skin, tone - 1);
        }
    // pillars at the corners, a kick plate along the foot
    const int pillar = S.px(6);
    for (int y = R; y < H; ++y)
        for (int k = 0; k < pillar; ++k) {
            p.put(x0 + k, y, kHullDark, k == 0 ? 6 : (k == pillar - 1 ? 2 : 4));
            p.put(x1 - pillar + k, y, kHullDark, k == 0 ? 5 : (k == pillar - 1 ? 1 : 3));
        }
    for (int y = H - S.px(10); y < H - S.px(4); ++y)
        for (int x = x0 + pillar; x < x1 - pillar; ++x) p.put(x, y, kHullDark, y == H - S.px(10) ? 6 : (floor_mod(x, S.px(8)) == 0 ? 2 : 4));
    // the band of lights: one in every four lit, the light running along it, a light a frame
    {
        const int band = R + S.px(3), pitch = S.px(4), rows = S.px(3), from = x0 + S.px(2);
        for (int x = from; x < x1 - S.px(2); ++x) {
            const int k = (x - from) / pitch, lu = (x - from) % pitch;
            const bool on = floor_mod(k - frame, kSmokeFrames) < 2;
            for (int y = band; y < band + rows; ++y)
                p.put(x, y, lu == pitch - 1 ? static_cast<uint8_t>(kHullDark) : light, lu == pitch - 1 ? 2 : (on ? (y == band ? 8 : 7) : 3));
        }
        for (int x = x0; x < x1; ++x) p.put(x, band + rows, kHullDark, 2);
    }
    // windows: strips of glass in frames, lit from within
    const ModuleWindows mw = module_windows(S, H, Hf);
    const int wy0 = mw.y0, wy1 = mw.y1, outer = S.px(11), inner = S.px(9), fr = S.px(2);
    for (int i = 0; i < n; ++i) {
        if (i == n / 2 || !win[static_cast<std::size_t>(i)]) continue;
        const int cx = slot[static_cast<std::size_t>(i)];
        for (int y = wy0 - fr; y < wy1 + fr; ++y)
            for (int x = cx - outer; x < cx + outer; ++x) {
                const bool frame_px = y < wy0 || y >= wy1 || x < cx - inner || x >= cx + inner;
                if (frame_px) {
                    p.put(x, y, kHullDark, (y == wy0 - fr || x == cx - outer) ? 6 : 2);
                    continue;
                }
                const int gy = y - wy0;
                p.put(x, y, light, gy < S.px(2) ? 4 : ((x - cx + gy) % 9 == 0 ? 7 : 5));
            }
    }
    // the door: two leaves that slide apart, in a lit frame, over a sill of hazard stripes
    {
        const int cx = W / 2, dw = S.px(13), top = H - S.px(52), fr2 = S.px(3), stripe = S.pick(4, 4, 6);
        for (int y = top - fr2; y < H; ++y)
            for (int x = cx - dw - fr2; x < cx + dw + fr2; ++x) {
                const bool frame_px = y < top || x < cx - dw || x >= cx + dw;
                if (frame_px) {
                    p.put(x, y, light, (y < top - 1 || x < cx - dw - 1 || x >= cx + dw + 1) ? 6 : 8);
                    continue;
                }
                const int u = x - (cx - dw), v = y - top;
                int tone = 5;
                if (x == cx - 1) tone = 2;
                else if (x == cx) tone = 6;
                if (u == 0) tone = 6;
                if (u == 2 * dw - 1) tone = 3;
                if (v == S.px(18) || v == S.px(34)) tone = 3;
                if (v < S.px(3)) tone -= 2;
                p.put(x, y, kHullDark, tone);
            }
        for (int y = H - S.px(4); y < H; ++y)
            for (int x = cx - dw - fr2; x < cx + dw + fr2; ++x)
                p.put(x, y, floor_mod(x + y, stripe) < stripe / 2 ? kHazard : kHullDark, floor_mod(x + y, stripe) < stripe / 2 ? 6 : 2);
    }
    cast_shadow(S, p, W, H);
}


const int kThick = 40;   // a wall, on the ground
const int kTower = 72;   // a corner tower, on the ground, each way
const int kMerlon = 10;  // how high the merlons stand above a walk
const int kGate = 48;    // the gateway: its width ...
const int kGateHigh = 68;  // ... and its height

int face_of(const Scale& S, const Building& b) { return S.px(b.storeys == 1 ? 128 : 96); }

// Where the parts lie, in pixels of the rectangle (screen) and of the ground.
struct Ring {
    int W = 0, H = 0;
    int top = 32;  // the walk of the north wall starts this far down, so that the towers behind have room above it
    int Hf = 96;   // the height of the walls
    int Ht = 128;  // of the towers
    int G0 = 128;  // the ground row of the north wall's outer side
    int thick = kThick, tower = kTower, merlon = kMerlon, gate = kGate, gate_high = kGateHigh;  // (at the size of the tiles)
    // the court, on screen: [cx0, cx1) x [cy0, cy1)
    int cx0 = 0, cx1 = 0, cy0 = 0, cy1 = 0;
    int gate_x0 = 0, gate_x1 = 0;  // the gatehouse
};

Ring ring_of(const Scale& S, const Building& b) {
    Ring r;
    r.W = S.T * b.w;
    r.H = S.T * b.h;
    r.thick = S.px(kThick);
    r.tower = S.px(kTower);
    r.merlon = S.px(kMerlon);
    r.gate = S.px(kGate);
    r.gate_high = S.px(kGateHigh);
    r.top = S.px(32);
    r.Hf = face_of(S, b);
    r.Ht = r.Hf + S.px(32);
    r.G0 = r.Hf + r.top;
    r.cx0 = r.thick;
    r.cx1 = r.W - r.thick;
    r.cy0 = r.top + r.thick + r.Hf;   // below the face of the north wall
    r.cy1 = r.H - r.thick - r.Hf;     // above the walk of the south wall
    r.gate_x0 = r.W / 2 - r.gate / 2 - S.px(20);
    r.gate_x1 = r.W / 2 + r.gate / 2 + S.px(20);
    return r;
}

// ----------------------------------------------------------- materials --

struct Mason {
    const Building& b;
    Scale S;
    uint8_t face, pale, joint;  // ramps
    bool brick;
    // A pixel of masonry on a face: (u, v) where it lies on the face, v
    // counted up from the foot, and the tone the face has in its light.
    // (Bricks of courses of four rows on tiles of 32, three on smaller ones;
    // blocks of stone in courses of eight rows, and in proportion.)
    void face_px(Pic& p, int x, int y, int u, int v, int light) const {
        if (brick) {
            const int bc = S.pick(3, 3, 4), bl = S.pick(6, 8, 10), bond = bl / 2;
            const int course = v / bc, lv = v % bc;
            const int lu = floor_mod(u + (course % 2) * bond, bl);
            if (lv == bc - 1 || lu == bl - 1) {
                p.put(x, y, joint, 4 + light);
                return;
            }
            const uint64_t r = hash3(b.seed, course, floor_div(u + (course % 2) * bond, bl));
            const uint8_t ramp = r % 9 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 9 == 1 ? static_cast<uint8_t>(kBrickOrange) : face);
            p.put(x, y, ramp, (lv == bc - 2 ? 6 : (lv == 0 ? 4 : 5)) + light - ((r >> 8) % 3 == 0 ? 1 : 0));
            return;
        }
        const int sc = S.px(8);
        const int course = v / sc, lv = v % sc;
        const int off = static_cast<int>(hash3(b.seed, course, 3) % static_cast<uint64_t>(S.px(16)));
        // blocks of 14 to 25 pixels on tiles of 32, the joints of one course apart from those of the next
        int start = -off, block = 0, len = 0;
        for (;;) {
            len = S.px(14) + static_cast<int>(hash3(b.seed, course * 977 + block, 5) % static_cast<uint64_t>(S.px(12)));
            if (start + len > u) break;
            start += len;
            ++block;
        }
        const int lu = u - start;
        if (lv == 0 || lu == len - 1) {
            p.put(x, y, joint, 3 + light);
            return;
        }
        const uint64_t r = hash3(b.seed, course * 977 + block, 9);
        const uint8_t ramp = r % 6 == 0 ? pale : (r % 6 == 1 ? static_cast<uint8_t>(kStoneWarm) : face);
        int tone = 5 + light + static_cast<int>((r >> 8) % 3) - 1;
        if (lv == sc - 1) tone += 1;       // the top of a block, in the light
        else if (lv == 1) tone -= 1;       // its foot
        if (lu == 0) tone += 1;            // its left side
        else if (lu == len - 2) tone -= 1;
        p.put(x, y, ramp, tone);
    }
    // A pixel of a walk or a platform, seen from above: flagstones.
    void top_px(Pic& p, int x, int y, int light) const {
        const int fr = S.px(12), fl = S.px(18);  // a row of flags, a flag
        const int row = floor_div(y, fr), ly = floor_mod(y, fr);
        const int off = static_cast<int>(hash3(b.seed, row, 17) % static_cast<uint64_t>(fl));
        const int col = floor_div(x + off, fl), lx = floor_mod(x + off, fl);
        if (ly == fr - 1 || lx == fl - 1) {
            p.put(x, y, joint, 4 + light);
            return;
        }
        const uint64_t r = hash3(b.seed, row * 1013 + col, 21);
        int tone = 6 + light + ((r & 3) == 0 ? -1 : ((r & 3) == 1 ? 1 : 0)) - 1;
        if (ly == 0) tone += 1;
        p.put(x, y, (r >> 4) % 9 == 0 ? pale : static_cast<uint8_t>(kStone), tone);  // the walks are of stone, also on a wall of brick
    }
};

// A merlon: a block of masonry standing on a walk, w wide and kMerlon high
// (on tiles of 32), its foot on screen row y (the edge of the walk it stands
// on), x0 its left. Its top shows above its front.
void merlon(Pic& p, const Mason& m, int x0, int w, int y, int light) {
    const int high = m.S.px(kMerlon);
    for (int k = 0; k < high; ++k)
        for (int u = 0; u < w; ++u) {
            int tone = 5 + light;
            if (u == 0) tone += 1;
            if (u == w - 1) tone -= 2;
            if (k == 0) tone -= 1;
            p.put(x0 + u, y - 1 - k, m.brick ? m.face : m.face, tone);
        }
    for (int u = 0; u < w; ++u) p.put(x0 + u, y - 1 - high, m.pale, 7 + std::min(light, 0));  // the coping, in the light
}

// A square tower: its ground at [gx0, gx0 + tower) x [gy0, gy0 + tower),
// standing Ht high; its top (battlements or a pyramid of slate) and its south
// face, with arrow slits.
void tower(const Scale& S, Pic& p, const Mason& m, const Ring& r, int gx0, int gy0, bool slate, bool snowy, int weather) {
    const int kTower = r.tower, kMerlon = r.merlon;  // (at the size of the tiles)
    const int top = gy0 - r.Ht, front = gy0 + kTower - r.Ht;  // screen rows: the top surface, the top of the face
    // the face
    for (int y = front; y < gy0 + kTower; ++y)
        for (int x = gx0; x < gx0 + kTower; ++x) {
            const int v = gy0 + kTower - 1 - y;
            m.face_px(p, x, y, x - gx0, v, -1);
            if (x == gx0) p.shade(x, y, 1);
            if (x == gx0 + kTower - 1) p.shade(x, y, -2);
        }
    // a string course under the top, and the slits (a pixel wide on tiles of 16)
    for (int x = gx0; x < gx0 + kTower; ++x) {
        p.put(x, front + S.px(6), m.pale, 6);
        p.put(x, front + S.px(6) + 1, m.pale, 4);
        p.put(x, front + S.px(6) + 2, m.joint, 2);
    }
    const int slit = S.px(12), wide = S.small() ? 1 : 2;
    for (const int sx : {gx0 + kTower / 2 - 1, gx0 + kTower / 4 - 1, gx0 + 3 * kTower / 4 - 1})
        for (const int sy : {front + S.px(24), front + S.px(64)}) {
            if (sy + slit > gy0 + kTower - slit) continue;
            if (sx != gx0 + kTower / 2 - 1 && sy != front + S.px(24)) continue;
            for (int k = 0; k < slit; ++k) {
                p.put(sx, sy + k, m.joint, k < 2 ? 1 : 0);
                if (wide == 2) p.put(sx + 1, sy + k, m.joint, 1);
            }
            for (int x = sx - 1; x <= sx + wide; ++x) p.put(x, sy - 1, m.pale, x == sx + wide ? 5 : 6);
        }
    if (slate) {
        // A pyramid of slate on the top: four faces up to a point above its
        // middle, kSpire times as high as half the top is wide (the eaves
        // overhang the walls by two pixels on tiles of 32). Seen as everything
        // is (a point z above the ground at a depth gy on row gy - z), its
        // south face is a triangle from the front corners of the eaves up to
        // the point; its west and east faces are seen from above, between the
        // eaves along the sides of the top, straight up the screen, and the
        // hips; its north face, steeper than the line of sight, is hidden.
        // Courses run along each face's eave: across the south face, up the
        // screen on the sides, their butts toward the eaves. The south face
        // is in plain light, the west one lit, the east one in shade.
        const double kSpire = 1.75;
        const int e = S.px(2), ex0 = gx0 - e, ex1 = gx0 + kTower + e, ey0 = top - e, ey1 = front + e;  // the eaves
        const double cx = gx0 + kTower / 2.0, half = cx - ex0, ay = (ey0 + ey1) / 2.0 - kSpire * half;  // the middle; the point
        const int ch = S.px(6), sw = S.px(10), cs = S.px(5);  // a course of the south face, a slate; a course of a side
        for (int y = static_cast<int>(std::floor(ay)); y < ey1; ++y)
            for (int x = ex0; x < ex1; ++x) {
                const double X = x + 0.5, Y = y + 0.5, off = std::abs(X - cx);
                if (Y < ay + (ey0 - ay) * off / half) continue;  // above the hips behind
                const int face = Y >= ay + (ey1 - ay) * off / half ? 0 : (X < cx ? 1 : 2);
                int rr;      // where in its course: 0 under the course above, the last its butt
                int last;    // the last of a course
                uint64_t q;  // its slate
                if (face == 0) {
                    const int r = ey1 - 1 - y, course = r / ch;  // rows up from the eave
                    rr = ch - 1 - r % ch, last = ch - 1;
                    q = hash3(m.b.seed, course, floor_div(x + course * (sw / 2), sw));
                } else {
                    const int c = face == 1 ? x - ex0 : ex1 - 1 - x, course = c / cs;  // columns in from the eave
                    rr = cs - 1 - c % cs, last = cs - 1;
                    const int u = y + static_cast<int>(std::lround(kSpire * c));  // the depth, as on the ground: the same along a slate's joint
                    q = hash3(m.b.seed, course + 1000 * face, floor_div(u + course * (sw / 2), sw));
                }
                if (snowy) {
                    p.put(x, y, face == 2 ? kSnowShade : kSnow, rr == 0 ? 6 : 7);  // the courses show through faintly
                    continue;
                }
                const int tone = (rr == 0 ? 3 : (rr == last ? 6 : 5)) + (face == 1 ? 1 : (face == 2 ? -2 : 0));
                p.put(x, y, kSlate, tone - (q % 7 == 0 ? 1 : 0));
            }
        // the hips, in front and behind; the eaves along the front and the sides; a finial on the point
        const int px = static_cast<int>(cx), py = static_cast<int>(std::floor(ay));
        const uint8_t lit_hip = snowy ? static_cast<uint8_t>(kSnow) : static_cast<uint8_t>(kSlate), dark_hip = snowy ? static_cast<uint8_t>(kSnowShade) : static_cast<uint8_t>(kSlateDark);
        const int lit_tone = snowy ? 8 : 7;
        line(px - 1, py, ex0, ey1 - 1, [&](int x, int y) { p.put(x, y, lit_hip, lit_tone); });
        line(px, py, ex1 - 1, ey1 - 1, [&](int x, int y) { p.put(x, y, dark_hip, snowy ? 4 : 2); });
        line(px - 1, py, ex0, ey0, [&](int x, int y) { p.put(x, y, lit_hip, lit_tone); });
        line(px, py, ex1 - 1, ey0, [&](int x, int y) { p.put(x, y, dark_hip, snowy ? 5 : 3); });
        for (int y = ey0; y < ey1; ++y) p.put(ex0, y, lit_hip, snowy ? 8 : 6), p.put(ex1 - 1, y, kSlateDark, 1);
        for (int x = ex0; x < ex1; ++x) p.put(x, ey1, kSlateDark, 1);
        p.put(px - 1, py - 1, m.pale, 7), p.put(px, py - 1, m.pale, 6), p.put(px - 1, py - 2, m.pale, 6);
    } else {
        for (int y = top; y < front; ++y)
            for (int x = gx0; x < gx0 + kTower; ++x) {
                if (snowy) p.put(x, y, kSnow, 7 - ((x + y) % 9 == 0 ? 1 : 0));
                else m.top_px(p, x, y, 0);
            }
        // battlements round the top: along the back, the sides, and the front
        const int mw = S.px(8), step = S.px(16), side = S.px(3);  // a merlon, from one to the next; seen from the side
        static const int lit[3] = {6, 5, 4}, dark[3] = {4, 3, 2};
        for (int x = gx0; x + mw <= gx0 + kTower; x += step) merlon(p, m, x, mw, top + S.px(3), 0);
        for (int y = top + S.px(3); y < front; y += step)
            for (int k = 0; k < kMerlon; ++k)
                for (int u = 0; u < side; ++u) {
                    const int i = side == 3 ? u : (u == 0 ? 0 : 2);
                    p.put(gx0 + u, y - k, m.face, lit[i]);
                    p.put(gx0 + kTower - side + u, y - k, m.face, dark[i]);
                }
        for (int x = gx0; x + mw <= gx0 + kTower; x += step) {
            if (weather >= 2 && hash3(m.b.seed, x, gy0) % 5 == 0) continue;  // a merlon fallen
            merlon(p, m, x, mw, front, -1);
        }
    }
}


void draw_rampart(const Scale& S, Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    (void)frame;
    const Ring r = ring_of(S, s);
    const int W = r.W, H = r.H, Hf = r.Hf;
    const int kThick = r.thick, kTower = r.tower, kMerlon = r.merlon, kGate = r.gate, kGateHigh = r.gate_high;  // (at the size of the tiles)
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";
    const Mason m{s, S, s.wall == 1 ? kBrick : kStone, kStonePale, s.wall == 1 ? kMortar : kJoint, s.wall == 1};
    const bool slate = s.roof == 1;
    TorusLayout L = patches_of(s);
    const Grid damp = L.blobs(1, life_rule("B4678/S35678"), 0.45, 30);
    const auto walk = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                if (snowy) p.put(x, y, kSnow, 7 - ((x * 3 + y) % 11 == 0 ? 1 : 0));
                else m.top_px(p, x, y, 0);
            }
    };
    // merlons a quarter of a tile wide, half a tile apart
    const int mw = S.px(8), step = S.px(16);
    // moss and stains on a face where the damp stays: low down, where the weather has had years
    const auto weathered_face = [&](int x0, int y0, int x1, int y1) {
        if (weather == 0) return;
        const int low = S.px(weather == 1 ? 6 : 14);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const int up = y1 - 1 - y;
                if (!patch_at(S, damp, x, y)) continue;
                if (up < low) p.put(x, y, kMoss, (x + y) % 5 == 0 ? 4 : (up == low - 1 ? 6 : 5));
                else if (weather == 2 && (floor_mod(x, S.px(11)) == S.px(3) || floor_mod(x, S.px(17)) == S.px(5)) && up < Hf - S.px(12)) p.shade(x, y, -1);  // streaks
            }
    };
    if (part != 2) {
        // ---- the far side: the north wall's walk and the face it turns to the court
        const int t = r.top;
        walk(0, t, W, t + kThick);
        for (int x = S.px(4); x + mw <= W; x += step) merlon(p, m, x, mw, t + S.px(4), 0);  // the battlements on its outer edge
        for (int y = t + kThick; y < r.cy0; ++y)
            for (int x = r.cx0; x < r.cx1; ++x) m.face_px(p, x, y, x, r.cy0 - 1 - y, -1);
        for (int x = r.cx0; x < r.cx1; ++x) p.put(x, t + kThick, m.pale, 6), p.put(x, t + kThick + 1, m.joint, 2);  // the edge of the walk
        weathered_face(r.cx0, t + kThick, r.cx1, r.cy0);
        // ---- the side walls: their walks, battlements on their outer edges
        const int side = S.px(4);  // a merlon on a side wall, seen from above
        for (const bool east : {false, true}) {
            const int x0 = east ? W - kThick : 0;
            walk(x0, t + kThick, x0 + kThick, r.cy1);
            for (int y = t + kThick + S.px(12); y < r.cy1; y += step)
                for (int k = 0; k < kMerlon; ++k)
                    for (int u = 0; u < side; ++u) {
                        const int x = east ? W - side + u : u;
                        p.put(x, y - k, m.face, u == 0 ? 6 : (u == side - 1 ? 3 : 5));
                    }
            // the inner edge drops to the court
            for (int y = t + kThick; y < r.cy1; ++y) p.put(east ? x0 : x0 + kThick - 1, y, m.joint, east ? 5 : 2);
        }
        // ---- the corner towers behind
        tower(S, p, m, r, 0, r.G0 - S.px(24), slate, snowy, weather);
        tower(S, p, m, r, W - kTower, r.G0 - S.px(24), slate, snowy, weather);
        if (part == 1) {
            cast_shadow(S, p, W, H);
            return;
        }
    }
    // ---- the near side: the south wall, its walk and its face, the gate
    const int walk_top = H - kThick - Hf, face_top = H - Hf;
    walk(0, walk_top, W, face_top);
    for (int y = face_top; y < H; ++y)
        for (int x = 0; x < W; ++x) m.face_px(p, x, y, x, H - 1 - y, -1);
    const int batter = S.px(6);
    for (int x = 0; x < W; ++x) {  // a string course under the walk, and a batter at the foot
        p.put(x, face_top, m.pale, 7);
        p.put(x, face_top + 1, m.pale, 5);
        p.put(x, face_top + 2, m.joint, 2);
        for (int k = 0; k < batter; ++k) p.put(x, H - batter + k, m.pale, k == 0 ? 6 : 4);
    }
    weathered_face(0, face_top, W, H);
    for (int x = S.px(4); x + mw <= W; x += step) {
        if (x + mw > r.gate_x0 && x < r.gate_x1) continue;
        if (weather >= 2 && hash3(s.seed, x, 1) % 7 == 0) continue;
        merlon(p, m, x, mw, face_top, 0);
    }
    // the gatehouse: two towers that stand 24 pixels above the wall (on tiles of 32), the gateway between them
    {
        const int g0 = r.gate_x0, g1 = r.gate_x1, gtop = face_top - S.px(24);
        for (int y = gtop - kThick + S.px(8); y < gtop; ++y)
            for (int x = g0; x < g1; ++x) {
                if (snowy) p.put(x, y, kSnow, 7);
                else m.top_px(p, x, y, 1);
            }
        for (int y = gtop; y < H; ++y)
            for (int x = g0; x < g1; ++x) {
                m.face_px(p, x, y, x, H - 1 - y, 0);
                if (x == g0) p.shade(x, y, 1);
                if (x == g1 - 1) p.shade(x, y, -2);
            }
        for (int x = g0; x + mw <= g1; x += S.px(12)) merlon(p, m, x, mw, gtop, 0);
        // the gateway: an arch, dark inside, the portcullis drawn up into it
        // (its voussoirs and the bars of the portcullis fewer on smaller tiles)
        const int gx = W / 2, half = kGate / 2, spring = H - kGateHigh + half;
        const int ring = S.px(6), jamb = S.px(4), bars = S.px(6);
        const double stone_angle = S.pick(0.40, 0.32, 0.26), joint_angle = S.pick(0.09, 0.07, 0.05);
        for (int y = H - kGateHigh - ring; y < H; ++y)
            for (int x = gx - half - ring; x < gx + half + ring; ++x) {
                const double dx = x + 0.5 - gx, dy = y + 0.5 - spring;
                const bool inside = std::abs(dx) < half && (y >= spring || dx * dx + dy * dy < half * half);
                const bool rim = !inside && std::abs(dx) < half + ring && (y >= spring ? std::abs(dx) < half + jamb : dx * dx + dy * dy < (half + ring) * (half + ring));
                if (inside) {
                    const int deep = y - (H - kGateHigh);
                    int tone = deep < S.px(10) ? 0 : 1;
                    const int bar_x = floor_mod(x - gx + S.px(3), S.px(7)), bar_y = floor_mod(y - (H - kGateHigh), S.px(8));
                    if (y < spring + bars && (bar_x == 0 || bar_y == 0)) {
                        p.put(x, y, kIron, bar_x == 0 && bar_y == 0 ? 5 : 3);  // the portcullis
                        if (y == spring + bars - 1 && bar_x == 0) p.put(x, y + 1, kIron, 6);  // its spikes
                        continue;
                    }
                    p.put(x, y, m.joint, tone);
                } else if (rim) {
                    // the voussoirs: stones that run out from the middle of the arch
                    const double a = std::atan2(dy, dx);
                    const int stone = static_cast<int>(std::floor((a + 3.1416) / stone_angle));
                    const bool joint = y < spring && std::abs(std::fmod(a + 3.1416, stone_angle)) < joint_angle;
                    p.put(x, y, joint ? m.joint : m.pale, joint ? 3 : (dx < 0 ? 6 : 5) - (stone % 3 == 0 ? 1 : 0));
                }
            }
        // banners down the fronts of the two towers
        const uint8_t cloth = static_cast<uint8_t>(kGreen + (s.paint == 0 ? 2 : (s.paint == 1 ? 1 : (s.paint == 2 ? 0 : 3))));
        const int bw = S.px(10), tail = S.px(24), chevron = S.px(8);  // the banner's width; where its swallowtail starts; its chevron
        for (const int bx : {g0 + S.px(6), g1 - S.px(16)})
            for (int y = gtop + S.px(10); y < gtop + S.px(40); ++y)
                for (int x = bx; x < bx + bw; ++x) {
                    const int u = x - bx, v = y - (gtop + S.px(10)), across = std::abs(u * 2 - (bw - 1));
                    if (v > tail && across < (v - tail) * 2 - 1) continue;  // the swallowtail
                    int tone = u == 0 ? 6 : (u == bw - 1 ? 3 : 5);
                    if (v == 0) tone = 7;
                    const bool mark = across + 2 * (v - chevron) >= 0 && across + 2 * (v - chevron) < S.px(4);
                    p.put(x, y, mark ? static_cast<uint8_t>(kOchre) : cloth, mark ? tone + 1 : tone);
                }
    }
    // ---- the corner towers in front
    tower(S, p, m, r, 0, H - kTower, slate, snowy, weather);
    tower(S, p, m, r, W - kTower, H - kTower, slate, snowy, weather);
    // the shadow; the court inside keeps the shadow of the wall to its west
    cast_shadow(S, p, W, H);
}


}  // namespace

}  // namespace first

Image draw_before(const Scale& S, const Building& s, const Tint& tint, const Inks& inks, int weather, int frame, int part) {
    Pic p(S.T * s.w, S.T * s.h, S.px(kBuildingReach));
    const int w = std::clamp(weather, 0, 2), f = ((frame % kSmokeFrames) + kSmokeFrames) % kSmokeFrames;
    if (s.kind == "hall") first::draw_hall(S, p, s, tint, w, f, part);
    else if (s.kind == "module") first::draw_module(S, p, s, tint, w, f, part);
    else if (s.kind == "rampart") first::draw_rampart(S, p, s, tint, w, f, part);
    return render(p.c, inks, sprite_smoothing(S.T));
}

}  // namespace spritegen::tiles::building_detail
