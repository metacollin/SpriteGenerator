// Tile generator: the buildings of works and stations (see buildings.hpp).
//
// A hall of the machine age: a front of brick or riveted iron between
// pilasters, tall arched windows of small panes in iron frames, a wide door
// in the middle; a roof of corrugated sheet, copper or slate along the front,
// with a lantern along its ridge if it has one; a round stack of brick at one
// end, which may smoke.
//
// A module of a station: a front of plating with a sliding door in the middle
// and strips of windows, a band of lights under the roof whose light runs
// along it in a loop; a flat roof with a rim, vents, a hatch, cells of a solar
// array or a mast with a beacon that blinks.
//
// Both lay their fronts out as houses do: places a tile apart, the door in
// the middle, the rhythm a row of rule 90 or 150 from a start that is its own
// mirror image.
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

// The places of a front, a tile apart, the middle one the door's (see the house).
std::vector<int> slots_of(int w, int x0, int x1) {
    std::vector<int> slot;
    for (int k = 0; k <= w; ++k) {
        const int cx = w % 2 ? 16 + 32 * k : 32 * k;
        if (cx - 16 >= x0 + 2 && cx + 16 <= x1 - 2) slot.push_back(cx);
    }
    return slot;
}

// ================================================================= hall ==

const int kHallInset = 4;  // the roof reaches this far beyond the walls

int hall_front(const Building& b) { return b.storeys == 1 ? 128 : 96; }

struct HallPlan {
    int W, H, Hf, R, x0, x1;
    std::vector<int> slot;
    std::vector<uint8_t> windows;  // per slot: 1 a window, 0 blank wall (the middle: the door)
    int stack_x;                   // the middle of the stack
    bool lantern;
};

HallPlan plan_hall(const Building& s, FeatureRng& rng) {
    HallPlan h;
    h.W = 32 * s.w;
    h.H = 32 * s.h;
    h.Hf = hall_front(s);
    h.R = h.H - h.Hf;
    h.x0 = kHallInset;
    h.x1 = h.W - kHallInset;
    h.slot = slots_of(s.w, h.x0, h.x1);
    const int n = static_cast<int>(h.slot.size());
    const int rule = rng.chance(0.5) ? 90 : 150;
    const int steps = 1 + rng.below(3);
    const uint64_t bits = rng.next();
    h.windows = symmetric_row(n, rule, steps, bits);
    int any = 0;
    for (int i = 0; i < n; ++i) any += i != n / 2 && h.windows[static_cast<std::size_t>(i)];
    if (any * 3 < n) std::fill(h.windows.begin(), h.windows.end(), 1);  // a hall wants light
    h.stack_x = rng.chance(0.5) ? 28 : h.W - 28;
    h.lantern = s.shape == 1;
    return h;
}

void draw_hall(Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part == 1) return;
    FeatureRng rng(s.seed, salt("hall"));
    const HallPlan h = plan_hall(s, rng);
    const int W = h.W, H = h.H, Hf = h.Hf, R = h.R, x0 = h.x0, x1 = h.x1;
    const bool dusk = std::string_view(biome_of(tint).name) == "twilight";
    const bool snowy = std::string_view(biome_of(tint).name) == "frost";
    const bool iron = s.wall == 1;
    TorusLayout L(W, H, s.seed);
    const Grid stain = L.blobs(1, life_rule("B4678/S35678"), 0.44, 30);
    const uint8_t door_paint = static_cast<uint8_t>(kGreen + s.paint);

    // ---- the front
    const int plinth = 10, cornice = H - Hf;  // the cornice runs along the top of the front
    for (int y = cornice; y < H; ++y)
        for (int x = x0; x < x1; ++x) {
            const int v = H - 1 - y;
            if (v < plinth) {
                // a plinth of blue engineering brick
                const int course = v / 5, lv = v % 5, lu = floor_mod(x + (course % 2) * 6, 12);
                p.put(x, y, lv == 4 || lu == 11 ? kMortar : kPlate, lv == 4 || lu == 11 ? 3 : (lv == 3 ? 5 : 4));
                continue;
            }
            if (iron) {
                // riveted plates, two tiles wide and a storey high, lapped
                const int lu = floor_mod(x - x0, 64), lv = floor_mod(v - plinth, 40);
                int tone = 4;
                if (lu == 0 || lv == 39) tone = 2;
                else if (lu == 1 || lv == 38) tone = 5;
                if ((lu == 4 || lu == 60) && lv % 6 == 3) tone = 6;          // rivets
                if ((lv == 35 || lv == 4) && lu % 6 == 3) tone = 6;
                p.put(x, y, kPlate, tone + (stain.get(x, y) ? -1 : 0));
                continue;
            }
            const int course = (v - plinth) / 4, lv = (v - plinth) % 4;
            const int u = x + (course % 2) * 5, lu = floor_mod(u, 10);
            if (lv == 3 || lu == 9) {
                p.put(x, y, kMortar, 4);
                continue;
            }
            const uint64_t r = hash3(s.seed, course, floor_div(u, 10));
            const uint8_t ramp = r % 7 == 0 ? static_cast<uint8_t>(kBrickBurnt) : (r % 7 == 1 ? static_cast<uint8_t>(kBrickOrange) : static_cast<uint8_t>(kBrick));
            p.put(x, y, ramp, (lv == 2 ? 5 : (lv == 0 ? 3 : 4)) - (stain.get(x, y) ? 1 : 0));
        }
    // pilasters between the places, and at the ends
    std::vector<int> piers = {x0, x1 - 10};
    for (std::size_t i = 0; i + 1 < h.slot.size(); ++i) piers.push_back((h.slot[i] + h.slot[i + 1]) / 2 - 5);
    for (const int px : piers)
        for (int y = cornice + 8; y < H - plinth; ++y)
            for (int x = px; x < px + 10; ++x) {
                const int u = x - px, v = H - plinth - 1 - y;
                int tone = u == 0 ? 6 : (u >= 8 ? 2 : (u == 7 ? 3 : 5));
                if (!iron && (v % 4 == 3)) tone -= 1;
                p.put(x, y, iron ? kPlate : kBrick, tone);
                if (v < 4) p.put(x, y, kStonePale, u == 0 ? 6 : (u >= 8 ? 3 : 5));  // its base
            }
    // the cornice: a band of stone with dentils under it, in the shade of the eaves
    for (int x = x0; x < x1; ++x) {
        for (int k = 0; k < 6; ++k) p.put(x, cornice + 2 + k, kStonePale, k == 0 ? 7 : (k == 5 ? 3 : 5));
        if (floor_mod(x, 6) < 3) p.put(x, cornice + 8, kStonePale, 4), p.put(x, cornice + 9, kStonePale, 2);
    }
    // the windows: tall, round at the top, of small panes in iron frames
    const int n = static_cast<int>(h.slot.size());
    const int sill = H - plinth - 8, head = cornice + 18;
    for (int i = 0; i < n; ++i) {
        const int cx = h.slot[static_cast<std::size_t>(i)];
        if (i == n / 2) continue;
        if (!h.windows[static_cast<std::size_t>(i)]) {
            // a blank bay: a ventilator of louvres
            for (int y = head + 10; y < head + 26; ++y)
                for (int x = cx - 8; x < cx + 8; ++x) p.put(x, y, kTinDark, (y - head) % 4 == 0 ? 6 : ((y - head) % 4 == 3 ? 1 : 3));
            continue;
        }
        const int half = 11, spring = head + half;
        const bool lit = dusk && (i % 2 == 0 || i == n - 1 - n / 2);
        for (int y = head - 3; y <= sill + 2; ++y)
            for (int x = cx - half - 3; x < cx + half + 3; ++x) {
                const double dx = x + 0.5 - cx, dy = y + 0.5 - spring;
                const bool glass = std::abs(dx) < half && (y >= spring || dx * dx + dy * dy < half * half) && y < sill;
                const bool arch = !glass && std::abs(dx) < half + 3 && y < spring && dx * dx + dy * dy < (half + 3) * (half + 3);
                if (glass) {
                    const int gx = floor_mod(x - (cx - half), 6), gy = floor_mod(y - head, 7);
                    if (gx == 5 || gy == 6 || x == cx - 1 || x == cx) {
                        p.put(x, y, kIron, gx == 5 && gy == 6 ? 4 : 2);  // the iron of the frames
                        continue;
                    }
                    if (lit) {
                        p.put(x, y, kLamp, y > (head + sill) / 2 ? 7 : 6);
                        continue;
                    }
                    const bool broken = weather >= 2 && hash3(s.seed, floor_div(x - (cx - half), 6) + 31 * i, floor_div(y - head, 7)) % 9 == 0;
                    int tone = broken ? 0 : ((x - cx + y) % 13 == 0 ? 5 : (y < spring ? 3 : 2));
                    if (!broken && dx < 0 && y < (head + sill) / 2) tone += 1;  // the sky in the upper left
                    p.put(x, y, kGlass, tone);
                } else if (arch) {
                    p.put(x, y, kStonePale, dx < 0 ? 6 : 4);  // the arch of stone over the window
                }
            }
        for (int x = cx - half - 2; x < cx + half + 2; ++x) p.put(x, sill, kStonePale, 7), p.put(x, sill + 1, kStonePale, 4), p.shade(x, sill + 2, -1);
    }
    // the door: two wide leaves of planks under an iron lintel with rivets
    {
        const int cx = W / 2, dw = 26, top = H - 70;
        for (int y = top - 6; y < top; ++y)
            for (int x = cx - dw - 4; x < cx + dw + 4; ++x)
                p.put(x, y, kIron, y == top - 6 ? 6 : (y == top - 1 ? 2 : ((x - cx) % 6 == 0 && y == top - 3 ? 7 : 4)));
        for (int y = top; y < H; ++y)
            for (int x = cx - dw; x < cx + dw; ++x) {
                const int u = x - (cx - dw), v = y - top;
                int tone = floor_mod(u, 7) == 6 ? 2 : (floor_mod(u, 7) == 0 ? 5 : 4);
                if (x == cx - 1 || x == cx) tone = 1;  // the leaves meet
                if (v < 4) tone -= 2;
                else if (v < 6) tone -= 1;
                if (v == 20 || v == 50) tone = 6;      // the battens
                p.put(x, y, door_paint, tone);
                if ((v == 20 || v == 50) && (u % 7 == 3)) p.put(x, y, kIron, 6);  // bolts
            }
        for (int x = cx - dw - 2; x < cx + dw + 2; ++x) {  // the sill, of stone
            p.put(x, H, kStonePale, 7);
            p.put(x, H + 1, kStonePale, 5);
            p.put(x, H + 2, kStonePale, 3);
        }
    }
    // downpipes of copper on the piers at the ends
    for (const int px : {x0 + 4, x1 - 6})
        for (int y = cornice + 4; y < H - 2; ++y) {
            p.put(px, y, weather >= 2 ? kVerdigris : kCopper, 6);
            p.put(px + 1, y, weather >= 2 ? kVerdigris : kCopper, 4);
            if ((y - cornice) % 24 == 12) p.put(px - 1, y, kBrass, 6), p.put(px + 2, y, kBrass, 4);  // brackets
        }

    // ---- the roof, along the front
    const int eave = R + 2, ridge_top = std::clamp(R / 7, 6, 10), ridge_bot = ridge_top + 4;
    const uint8_t sheet = s.roof == 0 ? (weather >= 2 ? static_cast<uint8_t>(kTinRed) : static_cast<uint8_t>(kTin))
                                      : (s.roof == 1 ? (weather >= 1 ? static_cast<uint8_t>(kVerdigris) : static_cast<uint8_t>(kCopper)) : static_cast<uint8_t>(kSlate));
    const Grid rust = L.blobs(2, life_rule("B4678/S35678"), 0.42, 30);
    for (int y = 0; y < eave; ++y)
        for (int x = 0; x < W; ++x) {
            if (snowy && !(y >= ridge_top && y < ridge_bot)) {
                p.put(x, y, kSnow, (y % 8 == 0 ? 6 : 7) - (y < ridge_top ? 0 : 0));
                continue;
            }
            int tone;
            uint8_t ramp = sheet;
            if (y >= ridge_top && y < ridge_bot) {
                static const int cap[4] = {7, 6, 4, 2};
                tone = cap[y - ridge_top];
            } else if (s.roof == 2) {
                // slate in courses, as on a house
                const int v = y < ridge_top ? y : eave - 1 - y, course = v / 6, rr = 5 - v % 6;
                const int lu = floor_mod(x + (course % 2) * 5 + static_cast<int>(hash3(s.seed, course, 2) % 10), 10);
                tone = rr == 0 ? 2 : (rr == 1 ? 3 : (lu == 0 ? 2 : (rr == 5 ? 6 : 5)));
                if (y < ridge_top) tone += 1;
            } else {
                // corrugated sheet (or standing seams of copper): ridges running down the slope
                static const int ridges[4] = {6, 7, 5, 3};
                tone = s.roof == 1 ? (floor_mod(x, 8) == 0 ? 7 : (floor_mod(x, 8) == 1 ? 3 : 5)) : ridges[floor_mod(x, 4)];
                const int v = y < ridge_top ? y : eave - 1 - y;
                if (floor_mod(v, 32) == 31) tone = 2;  // where one sheet laps over the next
                if (floor_mod(v, 32) == 0) tone += 1;
                if (y < ridge_top) tone += 1;
                if (weather >= 1 && s.roof == 0 && rust.get(x, y) && (weather >= 2 || floor_mod(x, 40) < 18)) ramp = kRust, tone = std::min(tone, 5);
            }
            p.put(x, y, ramp, tone);
        }
    for (int y = 0; y < eave; ++y) {  // the verges
        p.put(0, y, kTinDark, 5), p.put(1, y, kTinDark, 4);
        p.put(W - 2, y, kTinDark, 3), p.put(W - 1, y, kTinDark, 2);
    }
    for (int x = 0; x < W; ++x) {  // a gutter of copper along the eaves, and its shade on the front
        p.put(x, eave - 1, kCopper, 6);
        p.put(x, eave, kCopper, 4);
        p.put(x, eave + 1, kCopperBrown, 2);
        for (int y = eave + 2; y < eave + 8; ++y) p.shade(x, y, y < eave + 5 ? -2 : -1);
    }
    // a lantern along the ridge: a low wall of louvres under a roof of its own
    if (h.lantern) {
        const int lx0 = W / 4, lx1 = W - W / 4, ly1 = ridge_bot + 6, ly0 = ly1 - 22;
        for (int y = ly0; y < ly1; ++y)
            for (int x = lx0; x < lx1; ++x) {
                if (y < ly0 + 8) {
                    static const int ridges[4] = {6, 7, 5, 3};
                    p.put(x, y, snowy ? static_cast<uint8_t>(kSnow) : sheet, snowy ? 7 : (y == ly0 + 7 ? 2 : ridges[floor_mod(x, 4)] + (y == ly0 ? 1 : 0)));
                    continue;
                }
                const int v = y - (ly0 + 8);
                const bool post = floor_mod(x - lx0, 24) < 2;
                p.put(x, y, post ? kIron : kTinDark, post ? (floor_mod(x - lx0, 24) == 0 ? 5 : 3) : (v % 3 == 0 ? 6 : (v % 3 == 2 ? 1 : 3)));
            }
        for (int x = lx0; x < lx1 + 4; ++x) p.shade(x, ly1, -2), p.shade(x, ly1 + 1, -1);
    }
    // ---- the stack: a round chimney of brick, banded with stone, two tiles above the ridge
    const int sx = h.stack_x, sw = 18, base = ridge_bot + 16, top = -26;
    for (int y = top + 6; y < base + 6; ++y)  // its shade on the roof
        for (int x = sx + sw / 2; x < sx + sw / 2 + 6; ++x)
            if (y > ridge_top) p.shade(x, y, x < sx + sw / 2 + 4 ? -2 : -1);
    for (int y = top; y < base; ++y)
        for (int x = sx - sw / 2; x < sx + sw / 2; ++x) {
            // round: lit on the left, in shade on the right, in bands
            const int u = x - (sx - sw / 2);
            static const int across[18] = {4, 5, 6, 7, 7, 6, 6, 5, 5, 5, 4, 4, 4, 3, 3, 2, 2, 1};
            int tone = across[u];
            const int v = base - 1 - y;
            if (v % 24 < 4) {
                p.put(x, y, kStonePale, tone + (v % 24 == 3 ? 1 : 0));  // a band of stone
                continue;
            }
            if (v % 4 == 3 || floor_mod(u + (v / 4 % 2) * 2, 5) == 4) tone -= 1;  // the courses of brick
            p.put(x, y, kBrick, tone - (y < top + 14 ? 1 : 0));                 // soot near its top
            if (y < top + 14 && hash3(s.seed, x, y) % 3 == 0) p.put(x, y, kSoot, 3);
        }
    for (int x = sx - sw / 2 - 2; x < sx + sw / 2 + 2; ++x) {  // the crown, and the dark mouth of the flue
        p.put(x, top - 1, kStonePale, 7);
        p.put(x, top, kStonePale, 5);
        p.put(x, top + 1, kStonePale, 3);
    }
    for (int x = sx - sw / 2 + 2; x < sx + sw / 2 - 2; ++x) p.put(x, top - 2, kSoot, 1), p.put(x, top - 3, kStonePale, 6);
    cast_shadow(p, W, H);
    if (s.smoke == 1) smoke(p, sx - 2, top - 4, frame, true);
}

void settle_hall(Building& s, FeatureRng& rng) {
    const bool tall = rng.chance(0.4);
    if (s.storeys < 0) s.storeys = tall ? 1 : 0;
    const int wall = rng.chance(0.65) ? 0 : 1;
    if (s.wall < 0) s.wall = wall;
    const double pick = rng.uniform();
    if (s.roof < 0) s.roof = pick < 0.6 ? 0 : (pick < 0.8 ? 1 : 2);
    const int shape = rng.chance(0.5) ? 1 : 0;
    if (s.shape < 0) s.shape = shape;
    const int paint = rng.below(4);
    if (s.paint < 0) s.paint = paint;
    const bool smoke = rng.chance(0.7);
    if (s.smoke < 0) s.smoke = smoke ? 1 : 0;
}

std::string refuse_hall(const Building& b) {
    if (32 * b.h - hall_front(b) < 64) return "a hall " + std::to_string(b.h) + " tiles high leaves its roof too little room";
    return "";
}

std::vector<BuildingOpening> hall_openings(const Building& s) {
    FeatureRng rng(s.seed, salt("hall"));
    const HallPlan h = plan_hall(s, rng);
    std::vector<BuildingOpening> out = {{true, h.W / 2 - 26, h.H - 70, h.W / 2 + 26, h.H}};
    const int n = static_cast<int>(h.slot.size());
    for (int i = 0; i < n; ++i)
        if (i != n / 2 && h.windows[static_cast<std::size_t>(i)])
            out.push_back({false, h.slot[static_cast<std::size_t>(i)] - 11, h.H - h.Hf + 18, h.slot[static_cast<std::size_t>(i)] + 11, h.H - 18});
    return out;
}

// =============================================================== module ==

int module_front(const Building& b) { return b.storeys == 1 ? 96 : 64; }

uint8_t light_of(const Building& s) { return static_cast<uint8_t>(kCyan + s.paint); }

void draw_module(Pic& p, const Building& s, const Tint& tint, int weather, int frame, int part) {
    if (part == 1) return;
    (void)tint;
    const int W = 32 * s.w, H = 32 * s.h, Hf = module_front(s), R = H - Hf;
    const int x0 = 2, x1 = W - 2;
    const bool housing = s.wall == 1;
    const uint8_t light = light_of(s), skin = housing ? static_cast<uint8_t>(kHullDark) : static_cast<uint8_t>(kHull);
    FeatureRng rng(s.seed, salt("module"));
    const std::vector<int> slot = slots_of(s.w, x0, x1);
    const int n = static_cast<int>(slot.size());
    const int rule = rng.chance(0.5) ? 90 : 150;
    const int steps = 1 + rng.below(3);
    const uint64_t bits = rng.next();
    const std::vector<uint8_t> win = symmetric_row(n, rule, steps, bits);
    TorusLayout L(W, H, s.seed);
    const Grid grime = L.blobs(1, life_rule("B4678/S35678"), 0.44, 30);

    // ---- the roof, seen from above: plates, a rim, vents and a hatch, solar cells or a mast
    for (int y = 0; y < R; ++y)
        for (int x = 0; x < W; ++x) {
            const int lx = floor_mod(x - 8, 32), ly = floor_mod(y - 8, 24);
            int tone = 6;
            if (lx == 0 || ly == 0) tone = 4;
            else if (lx == 1 || ly == 1) tone = 7;
            if (weather > 0 && grime.get(x, y) && (weather >= 2 || (x + y) % 3 == 0)) tone -= 1;
            p.put(x, y, skin, tone);
        }
    for (int x = 0; x < W; ++x) {  // the rim along the front, lit along its top
        p.put(x, R - 4, skin, 8);
        p.put(x, R - 3, skin, 7);
        p.put(x, R - 2, skin, 5);
        p.put(x, R - 1, kHullDark, 3);
    }
    for (int y = 0; y < R - 1; ++y) p.put(0, y, skin, 7), p.put(1, y, skin, 6), p.put(W - 2, y, kHullDark, 4), p.put(W - 1, y, kHullDark, 3);
    if (s.shape == 1) {
        // a solar array: rows of dark cells in silver frames
        const int ax0 = 10, ax1 = W - 10, ay0 = 6, ay1 = R - 12;
        for (int y = ay0; y < ay1; ++y)
            for (int x = ax0; x < ax1; ++x) {
                const int cu = floor_mod(x - ax0, 12), cv = floor_mod(y - ay0, 10);
                if (cu == 11 || cv == 9) {
                    p.put(x, y, kHull, cu == 11 && cv == 9 ? 7 : 6);
                    continue;
                }
                p.put(x, y, kSolar, cu + cv < 3 ? 6 : (cu > 8 && cv > 6 ? 3 : 4));  // a glint in the corner of each cell
            }
    } else {
        // vents: grilles in boxes; a hatch
        for (int i = 0; i < std::max(1, s.w / 3); ++i) {
            const int vx = 14 + i * 64 + static_cast<int>(hash3(s.seed, i, 3) % 16), vy = 6 + static_cast<int>(hash3(s.seed, i, 4) % std::max(1, R - 28));
            if (vx + 20 > W - 6) continue;
            for (int y = vy; y < vy + 14; ++y)
                for (int x = vx; x < vx + 20; ++x) {
                    const int u = x - vx, v = y - vy;
                    int tone = (u == 0 || v == 0) ? 7 : ((u == 19 || v == 13) ? 3 : (v % 3 == 1 ? 2 : 5));
                    p.put(x, y, kHullDark, tone);
                }
            for (int x = vx + 2; x < vx + 22; ++x) p.shade(x, vy + 14, -2);
        }
        // a core of machinery: a box with louvres, and conduits that run from it to the rim
        const int bx = 10 + static_cast<int>(hash3(s.seed, 7, 1) % 8), by = R - 30, bw = std::min(40, W / 3), bh = 18;
        for (int y = by - 8; y < by + bh; ++y)
            for (int x = bx; x < bx + bw; ++x) {
                const int u = x - bx, v = y - by;
                if (v < 0) {
                    p.put(x, y, kHullDark, v == -8 ? 7 : (u == bw - 1 ? 3 : 6));  // its top
                    continue;
                }
                p.put(x, y, kHullDark, u == 0 ? 6 : (u == bw - 1 ? 2 : (v % 4 == 3 ? 2 : 4)));
            }
        for (int x = bx + 2; x < bx + bw + 4; ++x) p.shade(x, by + bh, -2), p.shade(x, by + bh + 1, -1);
        for (const int cy : {by + 4, by + 10})
            for (int x = bx + bw; x < W - 4; ++x) {
                p.put(x, cy, light, 6);
                p.put(x, cy + 1, kHullDark, 3);
                if (floor_mod(x - bx, 24) == 0) p.put(x, cy - 1, kHull, 7), p.put(x, cy + 2, kHull, 4);  // clamps
            }
        const int hx = W / 2 - 8, hy = std::max(4, R / 2 - 16);
        for (int y = hy; y < hy + 14; ++y)
            for (int x = hx; x < hx + 16; ++x) {
                const int u = x - hx, v = y - hy;
                p.put(x, y, kHazard, (u == 0 || v == 0) ? 7 : ((u == 15 || v == 13) ? 3 : (floor_mod(u + v, 6) < 3 ? 5 : 2)));
            }
    }
    // a mast with a beacon that blinks, at one end of the roof
    {
        const int mx = W - 14, mbase = R / 2 + 4, mtop = mbase - 40;
        for (int y = mtop; y < mbase; ++y) p.put(mx, y, kIron, 6), p.put(mx + 1, y, kIron, 3);
        for (int k = 1; k <= 6; ++k) p.put(mx + 1 + k, mbase - (k + 1) / 2 + 1, kShade, 4);  // its shadow
        for (const int dy : {12, 24}) p.put(mx - 3, mtop + dy, kIron, 5), p.put(mx - 2, mtop + dy, kIron, 5), p.put(mx + 2, mtop + dy, kIron, 4), p.put(mx + 3, mtop + dy, kIron, 4);
        const bool on = frame % 4 < 2;
        p.put(mx, mtop - 1, kCrimson, on ? 8 : 3);
        p.put(mx + 1, mtop - 1, kCrimson, on ? 7 : 2);
        p.put(mx, mtop - 2, kCrimson, on ? 7 : 3);
        p.put(mx + 1, mtop - 2, kCrimson, on ? 6 : 2);
    }

    // ---- the front: panels, a band of lights under the rim, windows, the door
    for (int y = R; y < H; ++y)
        for (int x = x0; x < x1; ++x) {
            const int v = H - 1 - y, lu = floor_mod(x - x0, 32), lv = floor_mod(v, 32);
            int tone = 4;
            if (lu == 0) tone = 2;
            else if (lu == 1) tone = 5;
            if (lv == 31) tone = 2;
            if (lv == 30) tone = 5;
            if (v < 6) tone = v == 5 ? 5 : 3;  // the skirt
            if (weather > 0 && grime.get(x, y) && v < 24) tone -= 1;
            p.put(x, y, skin, tone - 1);
        }
    // pillars at the corners, a kick plate along the foot
    for (int y = R; y < H; ++y)
        for (int k = 0; k < 6; ++k) {
            p.put(x0 + k, y, kHullDark, k == 0 ? 6 : (k == 5 ? 2 : 4));
            p.put(x1 - 6 + k, y, kHullDark, k == 0 ? 5 : (k == 5 ? 1 : 3));
        }
    for (int y = H - 10; y < H - 4; ++y)
        for (int x = x0 + 6; x < x1 - 6; ++x) p.put(x, y, kHullDark, y == H - 10 ? 6 : (floor_mod(x, 8) == 0 ? 2 : 4));
    // the band of lights: one in every four lit, the light running along it, a light a frame
    const int band = R + 3;
    for (int x = x0 + 2; x < x1 - 2; ++x) {
        const int k = (x - x0 - 2) / 4, lu = (x - x0 - 2) % 4;
        const bool on = floor_mod(k - frame, kSmokeFrames) < 2;
        for (int y = band; y < band + 3; ++y) p.put(x, y, lu == 3 ? static_cast<uint8_t>(kHullDark) : light, lu == 3 ? 2 : (on ? (y == band ? 8 : 7) : 3));
    }
    for (int x = x0; x < x1; ++x) p.put(x, band + 3, kHullDark, 2);
    // windows: strips of glass in frames, lit from within
    const int wy0 = H - Hf + 18, wy1 = std::min(H - 30, wy0 + (Hf > 64 ? 36 : 12));
    for (int i = 0; i < n; ++i) {
        if (i == n / 2 || !win[static_cast<std::size_t>(i)]) continue;
        const int cx = slot[static_cast<std::size_t>(i)];
        for (int y = wy0 - 2; y < wy1 + 2; ++y)
            for (int x = cx - 11; x < cx + 11; ++x) {
                const bool frame_px = y < wy0 || y >= wy1 || x < cx - 9 || x >= cx + 9;
                if (frame_px) {
                    p.put(x, y, kHullDark, (y == wy0 - 2 || x == cx - 11) ? 6 : 2);
                    continue;
                }
                const int gy = y - wy0;
                p.put(x, y, light, gy < 2 ? 4 : ((x - cx + gy) % 9 == 0 ? 7 : 5));
            }
    }
    // the door: two leaves that slide apart, in a lit frame, over a sill of hazard stripes
    {
        const int cx = W / 2, dw = 13, top = H - 52;
        for (int y = top - 3; y < H; ++y)
            for (int x = cx - dw - 3; x < cx + dw + 3; ++x) {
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
                if (v == 18 || v == 34) tone = 3;
                if (v < 3) tone -= 2;
                p.put(x, y, kHullDark, tone);
            }
        for (int y = H - 4; y < H; ++y)
            for (int x = cx - dw - 3; x < cx + dw + 3; ++x) p.put(x, y, floor_mod(x + y, 6) < 3 ? kHazard : kHullDark, floor_mod(x + y, 6) < 3 ? 6 : 2);
    }
    cast_shadow(p, W, H);
}

void settle_module(Building& s, FeatureRng& rng) {
    const bool tall = rng.chance(0.35);
    if (s.storeys < 0) s.storeys = tall ? 1 : 0;
    const int wall = rng.chance(0.6) ? 0 : 1;
    if (s.wall < 0) s.wall = wall;
    const int shape = rng.chance(0.4) ? 1 : 0;
    if (s.shape < 0) s.shape = shape;
    const int paint = rng.below(4);
    if (s.paint < 0) s.paint = paint;
}

std::string refuse_module(const Building& b) {
    if (32 * b.h - module_front(b) < 48) return "a module " + std::to_string(b.h) + " tiles high leaves its roof too little room";
    return "";
}

std::vector<BuildingOpening> module_openings(const Building& s) {
    const int W = 32 * s.w, H = 32 * s.h, Hf = module_front(s);
    FeatureRng rng(s.seed, salt("module"));
    const std::vector<int> slot = slots_of(s.w, 2, W - 2);
    const int n = static_cast<int>(slot.size());
    const int rule = rng.chance(0.5) ? 90 : 150;
    const int steps = 1 + rng.below(3);
    const uint64_t bits = rng.next();
    const std::vector<uint8_t> win = symmetric_row(n, rule, steps, bits);
    std::vector<BuildingOpening> out = {{true, W / 2 - 13, H - 52, W / 2 + 13, H}};
    const int wy0 = H - Hf + 18, wy1 = std::min(H - 30, wy0 + (Hf > 64 ? 36 : 12));
    for (int i = 0; i < n; ++i)
        if (i != n / 2 && win[static_cast<std::size_t>(i)]) out.push_back({false, slot[static_cast<std::size_t>(i)] - 9, wy0, slot[static_cast<std::size_t>(i)] + 9, wy1});
    return out;
}

std::vector<Box> whole(const Building& b) { return {{0, 0, b.w, b.h}}; }
bool hall_moves(const Building& b) { return b.smoke == 1; }
bool module_moves(const Building&) { return true; }

}  // namespace

const Kind& hall_kind() {
    static const Kind kind = {
        {"hall", 5, 5, 16, 12, "a hall of the machine age: brick or riveted iron, tall arched windows, a stack that may smoke"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"brick", "iron"}},
            {"roof", {"tin", "copper", "slate"}},
            {"shape", {"gable", "lantern"}},
            {"paint", {"green", "blue", "red", "ochre"}},
            {"smoke", {"no", "yes"}},
        },
        settle_hall,
        refuse_hall,
        draw_hall,
        false,
        hall_openings,
        whole,
        hall_moves,
    };
    return kind;
}

const Kind& module_kind() {
    static const Kind kind = {
        {"module", 3, 3, 12, 10, "a module of a station: plating, a sliding door, lights that run along a band, a roof with vents or solar cells and a beacon"},
        {
            {"storeys", {"1", "2"}},
            {"wall", {"plating", "housing"}},
            {"shape", {"vents", "solar"}},
            {"paint", {"cyan", "amber", "green", "red"}},
        },
        settle_module,
        refuse_module,
        draw_module,
        false,
        module_openings,
        whole,
        module_moves,
    };
    return kind;
}

}  // namespace spritegen::tiles::building_detail
