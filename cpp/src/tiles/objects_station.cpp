// Tile generator: the objects of a station (see objects.hpp): consoles, racks
// of cabinets, antennas and coils.
//
// Sizes are those of the town, a metre a tile's width (32 pixels on tiles of 32;
// a tile is two metres back, as what stands is seen with its tops at a half): a
// console's desk 0.7 m high at its front, its back 1.75 m (2.2 m on a deep
// one); a rack 2 m; a lattice mast 4.7 m (the most whose shadow, 0.4 of its
// height to the east, falls within building_reach), a whip 3.3 to 4.4 m; a coil
// with its ring about 2.2 m, 2.8 m on two tiles.
//
// What glows (screens, keys, the lights of a bank, a beacon, arcs) is drawn in
// the inks of light, brightest at dusk and dimmer by day, and casts no
// shadow. Automata lay it out: the lights of a rack are rule 30 or 110 run on
// a ring, the arcs of a coil grow by diffusion-limited aggregation; the
// drawing rules here render what they decide.
//
// Nothing of them looks back like a face: screens are rectangles, one wide one
// or three and more in a row; a row of keys shows no light, one, or three and
// more; every row of a bank of lights shows one lit light or three and more,
// in every frame, and the banks of a rack stand alone or three and more in a
// row; an antenna has one light; the ring of a coil has its hole capped.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "objects_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"

namespace spritegen::tiles::building_detail {

namespace {

int cell(double v) { return static_cast<int>(std::floor(v)); }

// The ink of a light: 0 cyan, 1 amber, 2 lime, 3 crimson.
uint8_t light_ink(int light) { return static_cast<uint8_t>(kCyan + std::clamp(light, 0, 3)); }

// The tone of what glows: at dusk as given, by day two tones less (it shows, dimmer).
int glow(const Look& look, int at_dusk) { return look.dusk ? at_dusk : at_dusk - 2; }

// A point of the plating of a station (light or dark hull, the dark a tone darker still) in the weather: grime at the
// foot of what stands, and on old plating scuffs that catch the light.
Paint hull_at(const Scale& S, uint8_t ink, const Surf& f, uint64_t id, const Look& look, int extra = 0) {
    if (f.face != Face::top && grimy(S, f.p.z, f.p.x, id, look)) return Paint{kGrime, 4};
    int tone = f.band + extra - (ink == kHullDark ? 1 : 0);
    if (look.weather >= 2 && f.face != Face::top && hash3(id ^ 0x5c0ffull, floor_div(cell(f.u) + 1024, 3), floor_div(cell(f.p.z) + 1024, 2)) % 23 == 0) tone += 1;
    return Paint{ink, tone};
}

// The pixel of the screen a point of a surface is seen at (as the solids tell its skin).
int screen_x(const Surf& f) { return f.sx; }
int screen_y(const Surf& f) { return f.sy; }

// A row of n cells of rule 30 run `steps` steps from the bits of h, on a ring: the source of the marks of screens and
// the lit keys of a console.
std::vector<uint8_t> rule_row(int n, uint64_t h, int steps) {
    std::vector<uint8_t> row(static_cast<std::size_t>(std::max(n, 1)), 0);
    for (int k = 0; k < n; ++k) row[static_cast<std::size_t>(k)] = static_cast<uint8_t>((h >> (k % 61)) & 1);
    for (int s = 0; s < steps; ++s) row = elementary_step(row, 30);
    return row;
}

// ============================================================== console ==

// Where the parts of a console stand, in pixels of its rectangle on tiles of S.T pixels: its back (a cabinet that
// holds the screens), the desk in front of it, whose top slopes up to the back, and the screens.
struct ConsolePlan {
    double x0 = 0, x1 = 0;                          // its sides
    double by0 = 0, by1 = 0, top = 0;               // the back: from north to south, and its top
    double dy0 = 0, dy1 = 0, front = 0, back = 0;   // the desk: from north to south; its top at the front edge and at the back
    int sz0 = 0, sz1 = 0;                           // the screens: rows of the screen, from their top to below their foot
    std::vector<std::pair<int, int>> screens;       // the columns of each, [x0, x1)
    int kx0 = 0, kx1 = 0, ky0 = 0, ky1 = 0;         // the keys: columns and rows of the screen they lie in
    int kw = 2, kpx = 3, kpy = 2;                   // a key's width, its pitch across and down
    int lip = 0;                                    // the first row of the screen of the lit lip along the desk's front edge
};

ConsolePlan console_plan(const Scale& S, const Building& b, const Projection& V) {
    ConsolePlan q;
    const double W = S.T * b.w, Y = S.T * b.h;
    const bool deep = b.storeys == 1;  // the large console: its back higher, its desk deeper
    // (from the front edge of its ground: the large one 1.7 m deep in all, the small one 0.9 m)
    q.x0 = S.d(2.0), q.x1 = W - S.d(2.0);
    q.by0 = Y - S.d(deep ? 54.0 : 29.0), q.by1 = Y - S.d(deep ? 30.0 : 20.0);
    q.top = S.d(deep ? 70.0 : 56.0);
    q.dy0 = q.by1, q.dy1 = Y - S.d(2.0);
    q.front = S.d(22.0), q.back = S.d(deep ? 34.0 : 30.0);
    // the screens on the south face of the back, above the desk: one wide one, or a row of three and more
    const int face0 = cell(V.row(V3{0, q.by1, q.top})), face1 = cell(V.row(V3{0, q.by1, q.back}));  // the rows of that face that show
    q.sz0 = face0 + S.pick(2, 3, 4);
    q.sz1 = face1 - S.pick(2, 3, 4);
    const int left = cell(q.x0) + S.pick(1, 2, 3), right = cell(q.x1) - S.pick(1, 2, 3);
    if (b.shape == 0) {
        q.screens.push_back({left, right});
    } else {
        const int n = b.w + 2, gap = S.pick(1, 2, 2);
        const int each = (right - left - (n - 1) * gap) / n, spare = right - left - (n * each + (n - 1) * gap);
        int x = left + spare / 2;
        for (int k = 0; k < n; ++k, x += each + gap) q.screens.push_back({x, x + each});
    }
    // the keys, in rows across the slope: its rows on the screen run from the back edge down to the front edge
    const int slope0 = cell(V.row(V3{0, q.dy0, q.back})), slope1 = cell(V.row(V3{0, q.dy1, q.front}));
    q.lip = cell(V.row(V3{0, q.dy1, q.front}) - S.d(1.5));  // the lip along its front edge, from this row of the screen
    q.kw = S.pick(1, 2, 3), q.kpx = S.pick(2, 3, 4), q.kpy = S.pick(2, 3, 3);
    q.ky0 = slope0 + S.pick(2, 3, 4), q.ky1 = slope1 - S.pick(2, 2, 3);
    q.kx0 = cell(q.x0) + S.pick(2, 3, 4), q.kx1 = cell(q.x1) - S.pick(2, 3, 4);
    return q;
}

void settle_console(Building& b, FeatureRng& rng) {
    const int screens = rng.chance(0.4) ? 0 : 1;
    if (b.shape < 0) b.shape = screens;
    const int shows = rng.below(3);
    if (b.roof < 0) b.roof = shows;
    const int light = rng.below(3);
    if (b.paint < 0) b.paint = light;
    const int make = rng.chance(0.5) ? 1 : 0;
    if (b.wall < 0) b.wall = make;
    const int size = rng.chance(0.5) ? 1 : 0;
    if (b.storeys < 0) b.storeys = size;
}

// What a screen shows at (x, y) of its glass, w x h pixels: a mark (1), the dim lines of a grid (2) or the glass (0).
// Text is lines of bars (words: runs of rule 30, none of a single pixel), a trace a line that wanders across it as
// rule 30 says (up, down or on), a grid a ruled grid with columns standing in it to heights rule 30 gives; never a
// circle.
int screen_mark(int shows, int x, int y, int w, int h, uint64_t id, const Scale& S) {
    if (shows == 0) {
        const int pitch = S.pick(2, 2, 3);
        if (y % pitch != 0 || y / pitch >= (h + pitch - 1) / pitch) return 0;
        const int line = y / pitch;
        const std::vector<uint8_t> row = rule_row(w, mix64(id + static_cast<uint64_t>(line) * 0x9E37ull), 3 + line);
        // the end of the line: lines run on to most of the width, some stop short
        const int end = w - static_cast<int>(hash3(id, line, 3) % static_cast<uint64_t>(std::max(1, w / 2)));
        if (x >= end) return 0;
        // runs of one pixel are gaps; a gap of one pixel between two runs is kept
        const auto on = [&](int k) { return k >= 0 && k < end && row[static_cast<std::size_t>(k)] != 0; };
        const bool lone = on(x) && !on(x - 1) && !on(x + 1);
        return on(x) && !lone ? 1 : 0;
    }
    if (shows == 1) {
        // the trace: its height at each column, a walk from the middle, a step at a column where rule 30 says so
        const std::vector<uint8_t> a = rule_row(w, id, 5), c = rule_row(w, id ^ 0x77ull, 7);
        const auto height = [&](int at) {
            int v = h / 2;
            for (int k = 1; k <= at; ++k) {
                if (a[static_cast<std::size_t>(k)] && !c[static_cast<std::size_t>(k)]) --v;
                else if (!a[static_cast<std::size_t>(k)] && c[static_cast<std::size_t>(k)]) ++v;
                v = std::clamp(v, 1, std::max(1, h - 2));
            }
            return v;
        };
        const int v = height(x), u = x > 0 ? height(x - 1) : v;
        if (y >= std::min(u, v) && y <= std::max(u, v)) return 1;  // the line, joined from one column to the next
        if (!S.small() && y == h / 2 && x % 2 == 0) return 2;     // a dotted axis
        return 0;
    }
    // a grid, and columns in it
    const int pitch = S.pick(3, 3, 4), bar = S.pick(1, 1, 2);
    const int k = x / (bar + 1), in = x % (bar + 1);
    const std::vector<uint8_t> a = rule_row(w, id, 4), c = rule_row(w, id ^ 0x55ull, 6);
    const int tall = 1 + (a[static_cast<std::size_t>(k % w)] + 2 * c[static_cast<std::size_t>(k % w)]) * std::max(1, (h - 1) / 3);
    if (in < bar && y >= h - tall) return 1;
    if (y % pitch == pitch - 1 || x % pitch == pitch - 1) return 2;
    return 0;
}

// Which keys of a row of n are lit: a few, as two rows of rule 30 say together; never exactly two (two lights at one
// height would look back like a pair of eyes): of two, the second is put out.
std::vector<uint8_t> lit_keys(int n, uint64_t id, int row) {
    const std::vector<uint8_t> a = rule_row(n, mix64(id + static_cast<uint64_t>(row)), 6), c = rule_row(n, mix64(id ^ (0x3141ull + static_cast<uint64_t>(row))), 9);
    std::vector<uint8_t> lit(static_cast<std::size_t>(n), 0);
    int count = 0, last = -1;
    for (int k = 0; k < n; ++k)
        if (a[static_cast<std::size_t>(k)] && c[static_cast<std::size_t>(k)] && hash3(id, row, k) % 3 == 0) lit[static_cast<std::size_t>(k)] = 1, ++count, last = k;
    if (count == 2) lit[static_cast<std::size_t>(last)] = 0;
    return lit;
}

void draw_console(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const Projection& V = so.view();
    const double row = V.run_of_rows(1.0);  // a row of the screen across a top, on the ground
    const ConsolePlan q = console_plan(S, b, so.view());
    const uint64_t id = b.seed;
    const uint8_t plate = b.wall == 1 ? static_cast<uint8_t>(kHullDark) : static_cast<uint8_t>(kHull);
    const uint8_t trim = b.wall == 1 ? static_cast<uint8_t>(kHull) : static_cast<uint8_t>(kHullDark);
    const uint8_t light = light_ink(b.paint);
    const int shows = std::clamp(b.roof, 0, 2);
    // ---- the back: plating, its top with a grille, its south face with the screens
    so.box(V3{q.x0, q.by0, 0}, V3{q.x1, q.by1, q.top}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            if (look.snowy) return Paint{kSnow, f.v < row ? 8 : 7};
            const double du = std::fabs(f.u - (q.x1 - q.x0) / 2), dv = f.v - (q.by1 - q.by0) / 2;
            if (du < (q.x1 - q.x0) * 0.3 && std::fabs(dv) < (q.by1 - q.by0) * 0.25 && !S.small())
                return Paint{trim, floor_mod(cell(V.rows_back(f.v)), 2) == 0 ? f.band - 3 : f.band - 1};  // a grille, its slats rows of the screen
            return hull_at(S, plate, f, id, look, f.u < 1 || f.v < row ? 1 : -1);
        }
        const int x = screen_x(f), y = screen_y(f);
        for (std::size_t k = 0; k < q.screens.size(); ++k) {
            const auto [sx0, sx1] = q.screens[k];
            if (x < sx0 - 1 || x > sx1 || y < q.sz0 - 1 || y > q.sz1) continue;
            // its bezel, dark; the glass, and what it shows, lit
            if (x == sx0 - 1 || x == sx1 || y == q.sz0 - 1 || y == q.sz1) return Paint{trim, x == sx1 || y == q.sz1 ? 5 : 2};
            const int mark = screen_mark(shows, x - sx0, y - q.sz0, sx1 - sx0, q.sz1 - q.sz0, mix64(id + 0x5c7ull * (k + 1)), S);
            if (mark == 1) return Paint{light, glow(look, 8)};
            if (mark == 2) return Paint{light, glow(look, 5)};
            return Paint{light, glow(look, 4)};
        }
        // a seam where the back meets the desk, and the plates of the face
        return hull_at(S, plate, f, id, look, floor_mod(cell(f.u) - S.T / 2, S.T) == 0 ? -1 : 0);
    });
    // ---- the desk: its top slopes up to the back; keys in rows on it, a few lit; its front plated, a kick plate at its foot
    std::vector<std::vector<uint8_t>> keys;
    const int nk = std::max(1, (q.kx1 - q.kx0 + 1) / q.kpx), rows = std::max(0, (q.ky1 - q.ky0 + 1) / q.kpy);
    for (int r = 0; r < rows; ++r) keys.push_back(lit_keys(nk, id, r));
    const int kick = S.pick(2, 3, 4);
    so.wedge(V3{q.x0, q.dy0, 0}, V3{q.x1, q.dy1, q.front}, q.back, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            const int x = screen_x(f), y = screen_y(f);
            const bool pad = x >= q.kx0 - 1 && x <= q.kx0 + nk * q.kpx - 1 && y >= q.ky0 - 1 && y <= q.ky0 + rows * q.kpy - 1;
            if (look.snowy && !pad) return Paint{kSnow, 7};
            if (pad) {
                const int kx = x - q.kx0, ky = y - q.ky0;
                if (kx >= 0 && ky >= 0 && kx / q.kpx < nk && ky / q.kpy < rows && kx % q.kpx < q.kw && ky % q.kpy < q.kpy - 1) {
                    const bool lit = keys[static_cast<std::size_t>(ky / q.kpy)][static_cast<std::size_t>(kx / q.kpx)] != 0;
                    if (lit) return Paint{light, glow(look, 8)};
                    return Paint{trim, ky % q.kpy == 0 && !S.small() ? 5 : 3};  // a key: its lit top edge
                }
                return Paint{trim, 2};  // the well the keys stand in
            }
            // the lip along its front edge, lit
            if (y >= q.lip) return Paint{plate, 8};
            return hull_at(S, plate, f, id, look);
        }
        if (f.p.z < kick) return Paint{trim, f.p.z < 1 ? 1 : 2};
        if (grimy(S, f.p.z, f.p.x, id, look)) return Paint{kGrime, 4};
        // plates half a tile wide, a seam between them
        const int seam = floor_mod(cell(f.p.x) - cell(q.x0) - S.T / 4, S.T / 2);
        return hull_at(S, plate, f, id, look, seam == 0 ? -1 : (seam == 1 ? 1 : 0));
    });
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
}

int console_height(const Scale& S, const Building& b) { return static_cast<int>(std::ceil(S.d(b.storeys == 1 ? 70.0 : 56.0))) + S.px(2); }

// ================================================================= rack ==

}  // namespace

int rack_cabinets(int w) { return w <= 1 ? 1 : (w == 2 ? 3 : 4); }

bool RackBank::lit(int c, int row, int i, int frame) const {
    const std::vector<std::vector<uint8_t>>& orbit = gens[static_cast<std::size_t>(c)];
    const int p = static_cast<int>(orbit.size());
    return orbit[static_cast<std::size_t>(floor_mod(frame + row, p))][static_cast<std::size_t>(i)] != 0;
}

namespace {

// Every row of an orbit shows one lit light, or three and more (never none, never two): so does each bank in every
// frame, and the banks of three cabinets side by side together.
bool keeps_motif(const std::vector<std::vector<uint8_t>>& orbit) {
    for (const std::vector<uint8_t>& g : orbit) {
        int lit = 0;
        for (const uint8_t c : g) lit += c != 0;
        if (lit == 0 || lit == 2) return false;
    }
    return true;
}

}  // namespace

RackBank rack_bank(const Building& b) {
    RackBank k;
    k.rule = b.shape == 1 ? 110 : 30;
    const int n = rack_cabinets(b.w);
    k.cabinets = n;
    // the room of a door: its cabinet less a frame of a sixteenth of a tile each side; at 16 pixels a light and a gap
    // are two pixels
    const double cabinet = (b.w - 0.125) / n, inner = cabinet - 0.125;
    k.room = std::max(1, static_cast<int>(std::floor((inner * 16.0 + 1.0) / 2.0)));
    // The rules do not loop by themselves: they run on a ring as wide as the bank, from a start whose orbit comes back
    // to it in 8 generations (a period of 8, 4 or 2; never 1, the bank must change), every row of it keeping the
    // motif. The starts are tried in an order fixed by the seed; a width that has none is narrowed (rule 30 has such
    // orbits on rings of 4, 7, 8 and 12, rule 110 on 4, 8 and 12; of 8, those of rule 30 show two lights).
    for (int width = std::min(k.room, 12); width >= 3; --width) {
        std::vector<std::vector<std::vector<uint8_t>>> all;
        int period = 0;
        for (int c = 0; c < n; ++c) {
            const uint64_t h = hash3(b.seed, c, 0x2ac4);
            const uint64_t states = 1ull << width, a = (h | 1ull) & (states - 1), off = (h >> 20) & (states - 1);
            for (uint64_t t = 0; t < states; ++t) {
                const uint64_t x = (a * t + off) & (states - 1);  // a permutation of the starts, as the seed orders them
                std::vector<uint8_t> row(static_cast<std::size_t>(width));
                for (int i = 0; i < width; ++i) row[static_cast<std::size_t>(i)] = static_cast<uint8_t>((x >> i) & 1);
                std::vector<std::vector<uint8_t>> orbit = {row};
                for (int s = 0; s < 8; ++s) orbit.push_back(elementary_step(orbit.back(), k.rule));
                if (orbit[8] != orbit[0]) continue;
                int p = 1;
                while (p < 8 && orbit[static_cast<std::size_t>(p)] != orbit[0]) ++p;
                if (p == 1) continue;
                orbit.resize(static_cast<std::size_t>(p));
                if (!keeps_motif(orbit)) continue;
                all.push_back(orbit);
                period = std::max(period, p);
                break;
            }
            if (static_cast<int>(all.size()) != c + 1) break;
        }
        if (static_cast<int>(all.size()) != n) continue;
        k.width = width;
        k.period = period;
        k.gens = all;
        return k;
    }
    // (not reached: a ring of 4 has such orbits for both rules) a bank that does not change
    k.width = 4;
    k.period = 1;
    k.gens.assign(static_cast<std::size_t>(n), {{1, 0, 1, 1}});
    return k;
}

RackPixels rack_pixels(const Scale& S, const Building& b) { return rack_pixels(S, b, object_view(S, b)); }

RackPixels rack_pixels(const Scale& S, const Building& b, const Projection& V) {
    RackPixels q;
    // (its foot on a whole row of the screen, S.px(2) above the front edge, so that its face's rows are whole rows)
    const int foot = S.T * b.h - S.px(2);
    q.x0 = S.d(2.0), q.x1 = S.T * b.w - S.d(2.0);
    q.y0 = S.d(5.0), q.y1 = V.ground(0, foot).y;
    q.H = S.d(64.0);
    q.n = rack_cabinets(b.w);
    q.cw = (q.x1 - q.x0) / q.n;
    q.lw = S.pick(1, 2, 2), q.lh = S.pick(1, 1, 2);
    q.px = q.lw + 1, q.py = q.lh + 1;
    const RackBank k = rack_bank(b);
    const int bw = k.width * q.px - 1;
    const int top_row = foot - static_cast<int>(std::floor(V.rows_up(q.H)));
    q.top = top_row;
    q.by0 = top_row + S.pick(3, 4, 6);
    for (int c = 0; c < q.n; ++c) {
        const int ix0 = static_cast<int>(std::floor(std::round(q.x0 + c * q.cw))), ix1 = static_cast<int>(std::floor(std::round(q.x0 + (c + 1) * q.cw)));
        q.cabinet_x.push_back({ix0, ix1});
        q.bx0.push_back(ix0 + (ix1 - ix0 - bw) / 2);
    }
    return q;
}

std::vector<std::pair<int, int>> console_screens(const Scale& S, const Building& b) { return console_plan(S, b, object_view(S, b)).screens; }

std::pair<int, int> console_key_rows(const Scale& S, const Building& b) {
    const ConsolePlan q = console_plan(S, b, object_view(S, b));
    return {q.ky0, q.ky1};
}

std::vector<std::vector<uint8_t>> console_keys(const Scale& S, const Building& b) {
    const ConsolePlan q = console_plan(S, b, object_view(S, b));
    std::vector<std::vector<uint8_t>> keys;
    const int nk = std::max(1, (q.kx1 - q.kx0 + 1) / q.kpx), rows = std::max(0, (q.ky1 - q.ky0 + 1) / q.kpy);
    for (int r = 0; r < rows; ++r) keys.push_back(lit_keys(nk, b.seed, r));
    return keys;
}

namespace {

void settle_rack(Building& b, FeatureRng& rng) {
    const int rule = rng.chance(0.5) ? 1 : 0;
    if (b.shape < 0) b.shape = rule;
    const int light = rng.below(3);
    if (b.paint < 0) b.paint = light;
    const int doors = rng.chance(0.5) ? 1 : 0;
    if (b.roof < 0) b.roof = doors;
    const int make = rng.chance(0.4) ? 1 : 0;
    if (b.wall < 0) b.wall = make;
}

void draw_rack(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const Projection& V = so.view();
    const RackPixels q = rack_pixels(S, b, so.view());
    const RackBank k = rack_bank(b);
    const uint64_t id = b.seed;
    const uint8_t plate = b.wall == 1 ? static_cast<uint8_t>(kHullDark) : static_cast<uint8_t>(kHull);
    const uint8_t dark = kHullDark;
    const uint8_t light = light_ink(b.paint);
    const bool mesh = b.roof == 1;
    const int frame = look.frame;
    const int bw = k.width * q.px - 1, bh = kBankRows * q.py - 1;  // the bank, in pixels
    const int fr = S.pick(1, 2, 2);                                  // the frame of a door
    for (int c = 0; c < q.n; ++c) {
        const double cx0 = std::round(q.x0 + c * q.cw), cx1 = std::round(q.x0 + (c + 1) * q.cw);
        const int ix0 = q.cabinet_x[static_cast<std::size_t>(c)].first, ix1 = q.cabinet_x[static_cast<std::size_t>(c)].second;  // its columns, [ix0, ix1)
        // the bank: centred across the door, near its top
        const int bx0 = q.bx0[static_cast<std::size_t>(c)];
        const int top_row = q.top;
        const int by0 = q.by0;
        so.box(V3{cx0, q.y0, 0}, V3{cx1, q.y1, q.H}, [=](const Surf& f) -> Paint {
            if (f.face == Face::top) {
                if (look.snowy) return Paint{kSnow, f.v < V.run_of_rows(1.0) ? 8 : 7};
                return hull_at(S, plate, f, id, look, f.u < 1 ? 1 : (f.u >= cx1 - cx0 - 1 ? -2 : -1));
            }
            const int x = screen_x(f), y = screen_y(f);
            const int u = x - ix0, z = cell(f.p.z);
            // the frame of the cabinet: lit along its west side and top, dark along its east side; a plinth at its foot
            if (u < 1) return Paint{plate, 7};
            if (x >= ix1 - 1) return Paint{dark, 2};
            if (z < S.pick(1, 2, 2)) return Paint{dark, 1};
            if (y < top_row + S.pick(1, 1, 2)) return Paint{plate, 7};
            if (u < fr || x >= ix1 - fr) return Paint{plate, 4};
            // the bank of lights on a dark panel
            if (x >= bx0 - 1 && x <= bx0 + bw && y >= by0 - 1 && y <= by0 + bh) {
                const int lx = x - bx0, ly = y - by0;
                if (lx >= 0 && ly >= 0 && lx < bw && ly < bh && lx % q.px < q.lw && ly % q.py < q.lh) {
                    const bool lit = k.lit(c, ly / q.py, lx / q.px, frame);
                    return lit ? Paint{light, glow(look, 8)} : Paint{dark, 3};
                }
                return Paint{dark, 1};
            }
            // vents near the foot: slats across the door
            const int v0 = S.pick(3, 4, 6), v1 = v0 + S.pick(5, 8, 10);
            if (z >= v0 && z < v1 && u >= fr + 1 && x < ix1 - fr - 1) return Paint{dark, floor_mod(z - v0, 2) == 0 ? 2 : 4};
            // the handle, on the east side of the door, half way up
            const int hz = S.pick(12, 18, 24);
            if (x == ix1 - fr - S.pick(1, 2, 2) && z >= hz && z < hz + S.pick(3, 4, 6)) return Paint{plate, 8};
            if (grimy(S, f.p.z, f.p.x, id, look)) return Paint{kGrime, 4};
            // the door: plain, or perforated (at 16 its holes read as a darker tone)
            if (mesh) {
                if (S.small()) return Paint{plate, floor_mod(x, 2) == 0 ? 3 : 4};
                if (floor_mod(x, 2) == 0 && floor_mod(z, 2) == 0) return Paint{dark, 2};
                return Paint{plate, 4};
            }
            return hull_at(S, plate, f, id, look);
        });
    }
    // ---- a cable tray along the top, at the back: an open channel, cables in it; as many rows of the screen deep as it
    // was (its rims and four lanes of cables), on the ground of the view twice as far
    const double ty0 = q.y0 + S.d(1.0), ty1 = ty0 + V.run_of_rows(S.d(8.0)), tz = q.H + S.d(3.0);
    so.box(V3{q.x0 + S.d(1.0), ty0, q.H}, V3{q.x1 - S.d(1.0), ty1, tz}, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            if (look.snowy) return Paint{kSnow, 7};
            const int v = cell(V.rows_back(f.v)), d = cell(V.rows_back(ty1 - ty0));  // rows of the screen
            if (v <= 0 || v >= d - 1) return Paint{dark, v <= 0 ? 6 : 3};  // its rims
            static const uint8_t kCables[4] = {kHullDark, kRed, kHullDark, kBlue};
            const int lane = (v - 1) * 4 / std::max(1, d - 2);
            return Paint{kCables[lane & 3], (floor_mod(v, 2) == 0 ? 4 : 3) + (lane == 0 ? 1 : 0)};
        }
        return Paint{dark, f.p.z > tz - 1 ? 6 : 3};
    });
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
}

int rack_height(const Scale& S, const Building&) { return static_cast<int>(std::ceil(S.d(67.0))) + S.px(2); }

bool always_moves(const Building&, const Look&) { return true; }

// ============================================================== antenna ==

// The light at the top of an antenna in the loop: lit two frames of eight.
const int kBeacon[kSmokeFrames] = {1, 1, 0, 0, 0, 0, 0, 0};

// Where an antenna stands, in pixels of its rectangle on tiles of S.T pixels, and how high its light is.
struct AntennaPlan {
    double cx = 0, cy = 0;
    double top = 0;    // the top of the mast, the whip or the pole
    double lx = 0, lz = 0;  // its light: its middle, across and up
};

AntennaPlan antenna_plan(const Scale& S, const Building& b) {
    AntennaPlan q;
    const bool big = b.w >= 2;
    q.cx = S.T * b.w * 0.5;
    q.cy = S.T * b.h - S.d(big ? 26.0 : 15.0);
    const int make = std::clamp(b.shape, 0, 2);
    if (make == 0) q.top = S.d(big ? 148.0 : 106.0);
    else if (make == 1) q.top = S.d(big ? 138.0 : 104.0);
    else q.top = S.d(big ? 112.0 : 84.0);
    q.lx = q.cx;
    q.lz = q.top + S.d(make == 0 ? 7.0 : 2.0);
    return q;
}

void settle_antenna(Building& b, FeatureRng& rng) {
    const double pick = rng.uniform();
    if (b.shape < 0) b.shape = pick < 0.4 ? 0 : (pick < 0.7 ? 1 : 2);
    const int light = rng.chance(0.7) ? 0 : 1;
    if (b.paint < 0) b.paint = light;
    const int bands = rng.chance(0.5) ? 1 : 0;
    if (b.roof < 0) b.roof = bands;
}

void draw_antenna(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const AntennaPlan q = antenna_plan(S, b);
    const uint64_t id = b.seed;
    const bool big = b.w >= 2, banded = b.roof == 1;
    const int make = std::clamp(b.shape, 0, 2);
    // the paint of a mast: galvanised, or in bands of red and white a section high (as a mast near a landing place is)
    const auto steel = [=](const Surf& f) { return metal_at(Metal::steel, f, id, look); };
    const auto painted = [=](double z, const Surf& f, double section) -> Paint {
        if (!banded) return metal_at(Metal::steel, f, id, look);
        return cell(z / section) % 2 == 0 ? paint_at(kRed, Metal::steel, f, id, look) : paint_at(kWhite, Metal::steel, f, id, look);
    };
    const double cx = q.cx, cy = q.cy;
    if (make == 0) {
        // ---- a lattice mast: four legs that taper to the top, a tie and a cross of braces in each section of its south
        // face and of its north face (those of the faces that look east and west would lie along the legs on the
        // screen), concrete pads under its legs
        const double a0 = S.d(big ? 19.0 : 10.0), a1 = S.d(big ? 3.5 : 2.5), top = q.top;
        const int sections = big ? 8 : 6;
        const double leg = S.pick(0.55, 0.7, 0.9), brace = S.pick(0.45, 0.5, 0.6), section = top / sections;
        const auto half = [=](double z) { return a0 + (a1 - a0) * z / top; };
        for (const double sx : {-1.0, 1.0})
            for (const double sy : {-1.0, 1.0}) {
                const double pad = S.d(big ? 3.0 : 2.2);
                so.box(V3{cx + sx * a0 - pad, cy + sy * a0 - pad, 0}, V3{cx + sx * a0 + pad, cy + sy * a0 + pad, S.d(2.0)}, [=](const Surf& f) -> Paint {
                    if (look.snowy && f.face == Face::top) return Paint{kSnow, 7};
                    return Paint{kStonePale, f.band - (f.face == Face::top ? 1 : 0)};
                });
                so.rod(V3{cx + sx * a0, cy + sy * a0, 0}, V3{cx + sx * a1, cy + sy * a1, top}, leg,
                       [=](const Surf& f) { return painted(f.p.z, f, section); });
            }
        for (const double sy : {1.0, -1.0}) {
            if (sy < 0 && S.small()) continue;  // the braces of the far face would only crowd it at 16
            for (int k = 0; k < sections; ++k) {
                const double z0 = section * k + (k == 0 ? S.d(3.0) : 0.0), z1 = section * (k + 1);
                const double h0 = half(z0), h1 = half(z1);
                const auto skin = [=](const Surf& f) { return painted(f.p.z, f, section); };
                so.rod(V3{cx - h0, cy + sy * h0, z0}, V3{cx + h1, cy + sy * h1, z1}, brace, skin);
                so.rod(V3{cx + h0, cy + sy * h0, z0}, V3{cx - h1, cy + sy * h1, z1}, brace, skin);
                so.rod(V3{cx - h1, cy + sy * h1, z1}, V3{cx + h1, cy + sy * h1, z1}, brace, skin);
            }
        }
        // a cap on its top, a short pole for the light
        so.box(V3{cx - a1 - S.d(1.0), cy - a1 - S.d(1.0), top}, V3{cx + a1 + S.d(1.0), cy + a1 + S.d(1.0), top + S.d(1.5)}, [=](const Surf& f) -> Paint {
            if (look.snowy && f.face == Face::top) return Paint{kSnow, 7};
            return steel(f);
        });
        so.cylinder(V3{cx, cy, top + S.d(1.5)}, S.pick(0.5, 0.7, 0.9), q.lz - top - S.d(2.5), steel);
    } else if (make == 1) {
        // ---- a whip: a thin rod on a loading coil, on a base of plating; it tapers in two lengths
        const double base = S.d(big ? 9.0 : 5.5), bh = S.d(big ? 8.0 : 6.0);
        so.box(V3{cx - base, cy - base, 0}, V3{cx + base, cy + base, bh}, [=](const Surf& f) -> Paint {
            if (look.snowy && f.face == Face::top) return Paint{kSnow, 7};
            return hull_at(S, kHullDark, f, id, look, f.face == Face::top ? -1 : 0);
        });
        const double coil_h = S.d(big ? 12.0 : 9.0), coil_r = S.d(big ? 2.6 : 2.0);
        so.cylinder(V3{cx, cy, bh}, coil_r, coil_h, [=](const Surf& f) -> Paint {
            if (f.face == Face::top) return look.snowy ? Paint{kSnow, 7} : Paint{kHullDark, 5};
            return Paint{kHullDark, f.band - (floor_mod(cell(f.v), 2) == 0 ? 1 : 0)};  // its turns, under a sleeve
        });
        const double z0 = bh + coil_h, mid = z0 + (q.top - z0) * 0.55, section = (q.top - z0) / 6;
        const auto skin = [=](const Surf& f) { return painted(f.p.z - z0, f, section); };
        so.cylinder(V3{cx, cy, z0}, S.pick(0.6, 0.75, 0.9), mid - z0, skin);
        so.cylinder(V3{cx, cy, mid}, S.pick(0.5, 0.5, 0.6), q.top - mid, skin);
    } else {
        // ---- an array: a pole, and on it a frame facing the south, two booms and the posts at their ends, a row of rods
        // of graded length standing in it
        const double half_w = S.d(big ? 26.0 : 12.0), zlo = S.d(big ? 70.0 : 52.0), zhi = S.d(big ? 100.0 : 74.0), fy = cy + S.d(1.5);
        const double pole = S.pick(0.7, 1.0, 1.2), boom = S.pick(0.5, 0.65, 0.8);
        so.box(V3{cx - S.d(4.0), cy - S.d(4.0), 0}, V3{cx + S.d(4.0), cy + S.d(4.0), S.d(3.0)}, [=](const Surf& f) -> Paint {
            if (look.snowy && f.face == Face::top) return Paint{kSnow, 7};
            return Paint{kStonePale, f.band - (f.face == Face::top ? 1 : 0)};
        });
        so.cylinder(V3{cx, cy, S.d(3.0)}, pole, q.top - S.d(3.0), [=](const Surf& f) { return painted(f.p.z, f, (q.top - S.d(3.0)) / 6); });
        for (const double z : {zlo, zhi}) so.lying(V3{cx - half_w, fy, z}, V3{cx + half_w, fy, z}, boom, steel);
        for (const double sx : {-1.0, 1.0}) so.rod(V3{cx + sx * half_w, fy, zlo}, V3{cx + sx * half_w, fy, zhi}, boom, steel);
        const int rods = big ? 9 : 5;
        for (int k = 0; k < rods; ++k) {
            const double x = cx - half_w + (2 * half_w) * (k + 0.5) / rods, out = S.d(2.0 + (big ? 2.0 : 1.5) * k);
            so.rod(V3{x, fy + S.d(1.0), zlo - out * 0.5}, V3{x, fy + S.d(1.0), zhi + out * 0.5}, S.pick(0.45, 0.5, 0.55), steel);
        }
    }
    finish(so, 0);
    // ---- the light at its top: one, which blinks; it glows, and casts no shadow
    const bool on = kBeacon[look.frame] != 0;
    const uint8_t ink = b.paint == 1 ? static_cast<uint8_t>(kAmber) : static_cast<uint8_t>(kCrimson);
    const int lx = cell(q.lx), ly = cell(so.view().row(V3{q.lx, cy, q.lz}));
    const int size = S.pick(1, 2, 2);
    for (int dy = 0; dy < size; ++dy)
        for (int dx = 0; dx < size; ++dx) p.put(lx - size / 2 + dx, ly - size / 2 + dy, ink, on ? glow(look, 8) - (dy > 0 ? 1 : 0) : 3);
}

int antenna_height(const Scale& S, const Building& b) {
    const AntennaPlan q = antenna_plan(S, b);
    return static_cast<int>(std::ceil(q.lz + S.d(1.0))) + S.px(2);
}

std::vector<Round> antenna_rounds(const Scale& S, const Building& b, int) {
    const AntennaPlan q = antenna_plan(S, b);
    Round r;
    r.what = Round::lamp;
    r.plain = false;
    r.x = q.lx, r.y = object_view(S, b).row(V3{q.lx, q.cy, q.lz}), r.r = r.ry = S.pick(0.5, 1.0, 1.0);
    return {r};
}

// ================================================================= coil ==

// Where the parts of a coil stand, in pixels of its rectangle on tiles of S.T pixels.
struct CoilPlan {
    double cx = 0, cy = 0;
    double bx = 0, by = 0, bh = 0;   // the base: half its width and depth, its height
    double ir = 0, ih = 0;           // the insulator on it
    double r = 0, z0 = 0, z1 = 0;    // the coil
    double R = 0, rr = 0, rz = 0;    // the ring on top: its radius, the radius of its tube, the height of its foot
};

CoilPlan coil_plan(const Scale& S, const Building& b) {
    CoilPlan q;
    const bool big = b.w >= 2;
    q.cx = S.T * b.w * 0.5;
    q.cy = S.T * b.h - S.d(big ? 28.0 : 15.0);
    q.bx = S.d(big ? 20.0 : 11.0), q.by = S.d(big ? 16.0 : 9.0), q.bh = S.d(big ? 12.0 : 8.0);
    q.ir = S.d(big ? 10.0 : 6.0), q.ih = S.d(big ? 4.0 : 3.0);
    q.r = S.d(big ? 8.0 : 5.0), q.z0 = q.bh + q.ih, q.z1 = S.d(big ? 76.0 : 58.0);
    q.R = S.d(big ? 15.0 : 8.5), q.rr = S.d(big ? 6.0 : 4.0), q.rz = q.z1 - S.d(1.0);
    return q;
}

// How far the arcs of a coil reach out from its ring.
double coil_reach(const Scale& S, const CoilPlan& q) { return q.R > S.d(10.0) ? S.d(38.0) : S.d(28.0); }

void settle_coil(Building& b, FeatureRng& rng) {
    const int base = rng.chance(0.5) ? 1 : 0;
    if (b.wall < 0) b.wall = base;
    const int wire = rng.chance(0.7) ? 0 : 1;
    if (b.roof < 0) b.roof = wire;
    const int arcs = rng.chance(0.6) ? 0 : 1;
    if (b.paint < 0) b.paint = arcs;
}

// The arcs of a frame: grown by diffusion-limited aggregation from a few points on the ring's edge outward, on a
// grid of cells a sixteenth of a tile wide (so that they are the same at every size of tile). Walkers set off one
// after another from a circle round the ring, above it and beside it, and wander a cell at a time to a neighbour,
// more often toward the ring than away from it, until they touch the arcs grown so far (and stay there, a twig of the
// cell they touched), reach the ring (which takes them in: so the arcs grow outward from their tips, not along the
// ring) or stray too far (and are lost). The seed of frame f is that of f mod kSmokeFrames, so the loop closes; how
// many walkers set off differs from frame to frame, so that some frames show few arcs. Grown so, the arcs are a dense
// crown, more coral than lightning: only the longest streamers are kept (see streamers()). Each twig: its cell and the
// cell it grew on, in tiles of the screen from the top left of the rectangle (a start: the point of the ring's edge).
struct Twig {
    double x, y, px, py;
};

// The streamers of a crown of arcs: of its tips, the farthest from where the arcs start (counted in twigs) is taken
// first, with the path back to its start; then, one after another, the farthest of the rest whose path adds a branch
// of its own at least kBranch twigs long, up to kStreamers in all. The rest, the fuzz between them, is cut away: what
// is left are a few long jagged arcs that fork, as lightning does. `parent` gives the twig each grew on (-1: a start).
std::vector<Twig> streamers(const std::vector<Twig>& twigs, const std::vector<int>& parent) {
    constexpr int kStreamers = 4, kBranch = 5;
    const std::size_t n = twigs.size();
    std::vector<int> depth(n, 1);
    for (std::size_t i = 0; i < n; ++i)
        if (parent[i] >= 0) depth[i] = depth[static_cast<std::size_t>(parent[i])] + 1;
    std::vector<std::size_t> order(n);
    for (std::size_t i = 0; i < n; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return depth[a] > depth[b]; });
    std::vector<uint8_t> kept(n, 0);
    int taken = 0;
    for (const std::size_t tip : order) {
        if (taken == kStreamers) break;
        if (kept[tip]) continue;
        int fresh = 0;
        for (int k = static_cast<int>(tip); k >= 0 && !kept[static_cast<std::size_t>(k)]; k = parent[static_cast<std::size_t>(k)]) ++fresh;
        if (taken > 0 && fresh < kBranch) continue;
        for (int k = static_cast<int>(tip); k >= 0 && !kept[static_cast<std::size_t>(k)]; k = parent[static_cast<std::size_t>(k)]) kept[static_cast<std::size_t>(k)] = 1;
        ++taken;
    }
    std::vector<Twig> out;
    for (std::size_t i = 0; i < n; ++i)
        if (kept[i]) out.push_back(twigs[i]);
    return out;
}

std::vector<Twig> coil_arcs(const Building& b, int frame, const Look& look) {
    const Scale S32{32};
    const CoilPlan q = coil_plan(S32, b);
    const Projection V = view_of(S32, b, look);
    constexpr double kCell = 1.0 / 16.0;                   // in tiles
    // the middle of the ring on the screen, in tiles, and the ellipse it shows as from above (as wide as it is, half as deep)
    const double mx = q.cx / 32, my = V.row(V3{q.cx, q.cy, q.rz + q.rr}) / 32;
    const double Rs = (q.R + q.rr) / 32, Ry = V.rows_back(q.R + q.rr) / 32, reach = coil_reach(S32, q) / 32;
    const int x0 = cell((mx - Rs - reach) / kCell) - 1, x1 = cell((mx + Rs + reach) / kCell) + 1;
    const int y0 = cell((my - Rs - reach) / kCell) - 1, y1 = cell((my + q.rr / 32) / kCell) + 1;
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    std::vector<int> grid(static_cast<std::size_t>(w) * h, 0);  // -1 the ring, k + 1 the arc cell k
    const auto at = [&](int x, int y) -> int& { return grid[static_cast<std::size_t>(y - y0) * w + (x - x0)]; };
    const auto inside = [&](int x, int y) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; };
    const auto mid = [&](int x, int y, double& tx, double& ty) { tx = (x + 0.5) * kCell, ty = (y + 0.5) * kCell; };
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            double tx = 0, ty = 0;
            mid(x, y, tx, ty);
            if (((tx - mx) / Rs) * ((tx - mx) / Rs) + ((ty - my) / Ry) * ((ty - my) / Ry) <= 1.0) at(x, y) = -1;
        }
    FeatureRng rng(mix64(b.seed ^ static_cast<uint64_t>(floor_mod(frame, kSmokeFrames) + 1) * 0x9E3779B97F4A7C15ull), salt("coil_arcs"));
    std::vector<Twig> out;
    std::vector<std::pair<int, int>> cells;
    std::vector<int> parent;  // of each cell, the cell it grew on (-1: it starts on the ring)
    // where the arcs start: a few points on the ring's edge, round its top and its sides
    const int starts = 2 + rng.below(2);
    for (int k = 0; k < starts; ++k) {
        double s = 0, c = 1;
        detmath::sincos_sym(rng.range(-0.28, 0.28), s, c);  // turns from the top of the ring on the screen
        const double ex = mx + Rs * s, ey = my - Ry * c;
        const int x = cell((mx + (Rs + kCell) * s) / kCell), y = cell((my - (Ry + kCell) * c) / kCell);
        if (!inside(x, y) || at(x, y) != 0) continue;
        cells.push_back({x, y});
        parent.push_back(-1);
        at(x, y) = static_cast<int>(cells.size());
        double tx = 0, ty = 0;
        mid(x, y, tx, ty);
        out.push_back({tx, ty, ex, ey});
    }
    // how many walkers set off, more or fewer each frame (most in frame 0, few in frames 3 and 7); more round a larger ring
    static const int kWalkers[kSmokeFrames] = {450, 160, 300, 60, 380, 240, 120, 50};
    const double room = (reach / 0.875) * (reach / 0.875);
    const int walkers = static_cast<int>(kWalkers[floor_mod(frame, kSmokeFrames)] * room);
    const double release = Rs + reach * 0.85, lost = release + 2 * kCell;
    for (int k = 0; k < walkers && !cells.empty(); ++k) {
        FeatureRng r = rng.fork(static_cast<uint64_t>(k));
        double s = 0, c = 1;
        detmath::sincos_sym(r.range(-0.3, 0.3), s, c);
        int x = cell((mx + release * s) / kCell), y = cell((my - release * c) / kCell);
        for (int step = 0; step < 40 * (w + h); ++step) {
            if (!inside(x, y)) break;
            int touched = 0;
            for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
                if (!touched && inside(x + dx, y + dy) && at(x + dx, y + dy) > 0) touched = at(x + dx, y + dy);
            if (touched) {
                cells.push_back({x, y});
                parent.push_back(touched - 1);
                at(x, y) = static_cast<int>(cells.size());
                double tx = 0, ty = 0, px = 0, py = 0;
                mid(x, y, tx, ty);
                mid(cells[static_cast<std::size_t>(touched - 1)].first, cells[static_cast<std::size_t>(touched - 1)].second, px, py);
                out.push_back({tx, ty, px, py});
                break;
            }
            // a step to a neighbour; one in five toward the ring (so that the arcs reach out, rather than fill in)
            double tx = 0, ty = 0;
            mid(x, y, tx, ty);
            const double ddx = mx - tx, ddy = my - ty;
            const int u = r.below(1000);
            int nx = x, ny = y;
            if (u < 200) {
                if (std::fabs(ddx) > std::fabs(ddy)) nx += ddx > 0 ? 1 : -1;
                else ny += ddy > 0 ? 1 : -1;
            } else {
                const int dir = (u - 200) * 4 / 800;
                nx += dir == 0 ? 1 : (dir == 1 ? -1 : 0);
                ny += dir == 2 ? 1 : (dir == 3 ? -1 : 0);
            }
            if (inside(nx, ny) && at(nx, ny) == -1) break;  // the ring takes it in
            mid(nx, ny, tx, ty);
            if ((tx - mx) * (tx - mx) + (ty - my) * (ty - my) > lost * lost) break;  // strayed: lost
            x = nx, y = ny;
        }
    }
    return streamers(out, parent);
}

void draw_coil(const Scale& S, Pic& p, const Building& b, const Look& look) {
    Solids so(p, view_of(S, b, look));
    const Projection& V = so.view();
    const CoilPlan q = coil_plan(S, b);
    const uint64_t id = b.seed;
    const bool drum = b.wall == 1;
    // ---- the base: a box of plating or a squat drum, its top edge lit; a dark insulator on it
    const auto base_skin = [=](const Surf& f) -> Paint {
        if (look.snowy && f.face == Face::top) return Paint{kSnow, 7};
        if (f.face != Face::top && f.p.z > q.bh - S.d(1.5)) return Paint{kHullDark, f.band + 2};
        return hull_at(S, kHullDark, f, id, look, f.face == Face::top ? -1 : 0);
    };
    if (drum) so.cylinder(V3{q.cx, q.cy, 0}, q.bx, q.bh, base_skin);
    else so.box(V3{q.cx - q.bx, q.cy - q.by, 0}, V3{q.cx + q.bx, q.cy + q.by, q.bh}, base_skin);
    so.cylinder(V3{q.cx, q.cy, q.bh}, q.ir, q.ih, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) return look.snowy ? Paint{kSnow, 7} : Paint{kSoot, 4};
        return Paint{kSoot, f.band - (floor_mod(cell(f.v), 2) == 0 ? 0 : 1)};  // ribbed
    });
    // ---- the coil: fine turns of wire round it, level rings, so the front halves of ellipses on the screen
    const uint8_t wire = b.roof == 1 ? static_cast<uint8_t>(kBrass) : static_cast<uint8_t>(kCopper);
    const int turn = S.pick(2, 2, 2);
    so.cylinder(V3{q.cx, q.cy, q.z0}, q.r, q.z1 - q.z0, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) return Paint{kSoot, 4};
        const int k = floor_mod(cell(f.v), turn);
        int tone = f.band + (k == 0 ? 1 : -1);
        if (sheen(f.n) > 0.97 && k == 0) tone += 1;
        if (look.weather >= 2 && wire == kCopper && hash3(id, cell(f.u) / 3, cell(f.v) / 3) % 7 == 0) return Paint{kCopperBrown, tone};
        return Paint{wire, tone};
    });
    // ---- the ring on top: a torus of polished metal, its hole capped flush with the top of its tube, so that it shows
    // no dark middle: from above (an ellipse, half as deep as it is wide), the crest of the tube lit, its inner slope down
    // to the cap lit as it faces, the cap a plain plate lighter than the slope round it (on tiles of 16, where the top
    // shows a row or two inside its crest, the whole top is one plain lit plate)
    const double R = q.R, rr = q.rr;
    so.revolve(V3{q.cx, q.cy, q.rz}, 2 * rr, [=](double s) {
        const double d = s - rr;
        return R + std::sqrt(std::max(0.0, rr * rr - d * d));
    }, [=](const Surf& f) -> Paint {
        if (f.face == Face::top) {
            if (look.snowy) return Paint{kSnow, 8};
            const double d = std::sqrt(f.u * f.u + f.v * f.v), hole = R - rr * 0.8;
            // the crest (on tiles of 16, where the top shows a row or two inside it, the whole top: one plain lit plate)
            if (S.small() || on_rim(V, f.u, f.v, R, S.pick(1.0, 1.0, 1.5))) return Paint{kSteel, 8};
            if (d > hole) {
                // the inner slope of the tube, down toward the cap: a tone below the cap, a tone more where it faces the light
                const double k = std::clamp((R - d) / rr, 0.0, 1.0);
                const V3 n{-(f.u / std::max(1e-6, d)) * k, -(f.v / std::max(1e-6, d)) * k, std::sqrt(1 - k * k)};
                return Paint{kSteel, light_band(n) >= 7 ? 5 : 4};
            }
            return Paint{kSteel, 6};  // the cap: lighter than the slope round it, with no mark in its middle
        }
        int tone = f.band;
        if (sheen(f.n) > 0.95) tone = std::max(tone + 2, 7);
        return Paint{kSteel, tone};
    });
    const int ext = inlets(S, so, b, look);
    finish(so, 0, ext);
    // ---- the arcs: thin (a pixel), bright, branching, each twig a line to the twig it grew on; they glow and cast no
    // shadow. They lie in the upright plane through the axis (facing the south: seen as they are); what stands nearer (the
    // front of the ring) hides them: the depth of a pixel of them is that of the point of that plane it shows
    const uint8_t ink = b.paint == 1 ? static_cast<uint8_t>(kBulb) : static_cast<uint8_t>(kCyan);
    std::vector<std::pair<int, int>> halo;
    const double axis_row = V.row(V3{q.cx, q.cy, 0});
    for (const Twig& t : coil_arcs(b, look.frame, look))
        line(cell(t.x * S.T), cell(t.y * S.T), cell(t.px * S.T), cell(t.py * S.T), [&](int x, int y) {
            const double depth = V.depth(V3{x + 0.5, q.cy, V.height_of_rows(axis_row - (y + 0.5))});
            if (so.depth(x, y) > depth + 0.5) return;
            p.put(x, y, ink, glow(look, 8));
            if (look.dusk && !S.small())
                for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) halo.push_back({x + dx, y + dy});
        });
    for (const auto& [x, y] : halo) {
        if (p.get(x, y).ramp == ink || p.solid(x, y)) continue;
        p.put(x, y, ink, 5);
    }
}

int coil_height(const Scale& S, const Building& b) {
    // the top of the arcs: the middle of the ring on the screen, its edge and the reach of the arcs beyond it
    const CoilPlan q = coil_plan(S, b);
    return static_cast<int>(std::ceil(q.rz + q.rr + q.R + q.rr + coil_reach(S, q) + S.d(6.0)));
}

std::vector<Round> coil_rounds(const Scale& S, const Building& b, int) {
    const CoilPlan q = coil_plan(S, b);
    const Projection V = object_view(S, b);
    Round t;  // the top of its ring: a level ring, an ellipse
    t.what = Round::top;
    t.x = q.cx, t.y = V.row(V3{q.cx, q.cy, q.rz + 2 * q.rr}), t.r = q.R + q.rr, t.ry = V.rows_back(t.r), t.plain = true;  // its hole capped
    return {t};
}

}  // namespace

// ================================================================ kinds ==

const ObjectDef& console_def() {
    static const ObjectDef def = {
        {"console", 2, 1, 1, 1, 3, 1, 96, "a console: a desk whose top slopes up to a back of screens, keys in rows on it, a few lit"},
        {{{"screens", {"wide", "row"}}, &Building::shape},
         {{"shows", {"text", "trace", "grid"}}, &Building::roof},
         {{"light", {"cyan", "amber", "lime"}}, &Building::paint},
         {{"make", {"light", "dark"}}, &Building::wall},
         {{"size", {"small", "large"}}, &Building::storeys}},
        settle_console,
        draw_console,
        console_height,
        [](const Building&, const Look&) { return false; },
        nullptr,
        nullptr,
    };
    return def;
}

const ObjectDef& rack_def() {
    static const ObjectDef def = {
        {"rack", 2, 1, 1, 1, 4, 1, 96, "a rack of cabinets 2 m high, each with a bank of lights run by rule 30 or 110 on a ring, a cable tray on top"},
        {{{"rule", {"30", "110"}}, &Building::shape},
         {{"light", {"cyan", "amber", "lime"}}, &Building::paint},
         {{"doors", {"solid", "mesh"}}, &Building::roof},
         {{"make", {"light", "dark"}}, &Building::wall}},
        settle_rack,
        draw_rack,
        rack_height,
        always_moves,
        nullptr,
        nullptr,
    };
    return def;
}

const ObjectDef& antenna_def() {
    static const ObjectDef def = {
        {"antenna", 1, 1, 1, 1, 2, 1, 160, "an antenna: a lattice mast, a whip, or an array of rods on a frame, with one light at its top that blinks"},
        {{{"make", {"mast", "whip", "array"}}, &Building::shape}, {{"light", {"red", "amber"}}, &Building::paint}, {{"paint", {"plain", "bands"}}, &Building::roof}},
        settle_antenna,
        draw_antenna,
        antenna_height,
        always_moves,
        antenna_rounds,
        nullptr,
    };
    return def;
}

const ObjectDef& coil_def() {
    static const ObjectDef def = {
        {"coil", 1, 1, 1, 1, 2, 1, 160, "a coil wound with fine turns of wire on a base, a ring on top, arcs grown from it by diffusion-limited aggregation"},
        {{{"base", {"box", "drum"}}, &Building::wall}, {{"wire", {"copper", "brass"}}, &Building::roof}, {{"arcs", {"cyan", "white"}}, &Building::paint}},
        settle_coil,
        draw_coil,
        coil_height,
        always_moves,
        coil_rounds,
        nullptr,
    };
    return def;
}

}  // namespace spritegen::tiles::building_detail
