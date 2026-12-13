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
// mirror image. Their lengths are given for tiles of 32 pixels and scaled
// for the tile in hand; a pixel or two at 32 is chosen for each size.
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

namespace {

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

// (Counted on tiles of 32: the same in tiles at every size.)
std::string refuse_hall(const Scale&, const Building& b) {
    if (32 * b.h - hall_front(Scale{}, b) < 64) return "a hall " + std::to_string(b.h) + " tiles high leaves its roof too little room";
    return "";
}

std::vector<BuildingOpening> hall_openings(const Scale& S, const Building& s) {
    FeatureRng rng(s.seed, salt("hall"));
    const HallPlan h = plan_hall(S, s, rng);
    std::vector<BuildingOpening> out = {{true, h.W / 2 - S.px(26), h.H - S.px(70), h.W / 2 + S.px(26), h.H}};
    const int n = static_cast<int>(h.slot.size());
    const int head = h.H - h.Hf + S.px(kHallHead), sill = h.H - S.px(kHallPlinth) - S.px(kHallSill);
    for (int i = 0; i < n; ++i)
        if (i != n / 2 && h.windows[static_cast<std::size_t>(i)])
            out.push_back({false, h.slot[static_cast<std::size_t>(i)] - S.px(11), head, h.slot[static_cast<std::size_t>(i)] + S.px(11), sill});
    return out;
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

// (Counted on tiles of 32: the same in tiles at every size.)
std::string refuse_module(const Scale&, const Building& b) {
    if (32 * b.h - module_front(Scale{}, b) < 48) return "a module " + std::to_string(b.h) + " tiles high leaves its roof too little room";
    return "";
}

std::vector<BuildingOpening> module_openings(const Scale& S, const Building& s) {
    const int W = S.T * s.w, H = S.T * s.h, Hf = module_front(S, s);
    FeatureRng rng(s.seed, salt("module"));
    const std::vector<int> slot = slots_of(S, s.w, S.px(2), W - S.px(2));
    const int n = static_cast<int>(slot.size());
    const int rule = rng.chance(0.5) ? 90 : 150;
    const int steps = 1 + rng.below(3);
    const uint64_t bits = rng.next();
    const std::vector<uint8_t> win = symmetric_row(n, rule, steps, bits);
    std::vector<BuildingOpening> out = {{true, W / 2 - S.px(13), H - S.px(52), W / 2 + S.px(13), H}};
    const ModuleWindows mw = module_windows(S, H, Hf);
    for (int i = 0; i < n; ++i)
        if (i != n / 2 && win[static_cast<std::size_t>(i)]) out.push_back({false, slot[static_cast<std::size_t>(i)] - S.px(9), mw.y0, slot[static_cast<std::size_t>(i)] + S.px(9), mw.y1});
    return out;
}

std::vector<Box> whole(const Scale&, const Building& b) { return {{0, 0, b.w, b.h}}; }
bool hall_moves(const Building& b) { return b.smoke == 1; }
bool module_moves(const Building&) { return true; }

}  // namespace

// ================================================================ stack ==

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
    // (in the view of its hall, which still shows the ground in full: hall_view)
    Solids so(p, hall_view());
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
