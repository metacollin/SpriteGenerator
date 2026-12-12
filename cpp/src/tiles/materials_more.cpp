// Tile generator: more top-down materials (see materials.hpp): cracked earth,
// lava, thatch and the carpet.
#include "spritegen/tiles/materials.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

// ========================================================= cracked earth ==
//
// Dry clay that has shrunk into plates. A growth race with very uneven speed
// lays out the plates; the cracks are the joints between them.

namespace cracked {
enum Ramps { kClay, kPale, kRed, kStraw };
enum Kinds : uint8_t { kCrack = 0, kPlate = 1 };

// Hairline cracks inside a plate: d one tone darker.
const Motif kHairs[] = {
    {3, 3, {"d..", ".d.", ".d."}}, {4, 2, {"dd..", "..dd"}}, {2, 4, {"d.", "d.", ".d", ".d"}}, {3, 2, {".dd", "d.."}}, {2, 3, {".d", "d.", "d."}},
};
// Grit: d a darker grain, a a lighter one.
const Motif kGrit[] = {
    {1, 1, {"d"}}, {2, 1, {"da"}}, {1, 1, {"a"}}, {2, 2, {"d.", ".a"}},
};
}  // namespace cracked

Inks cracked_inks(const Tint& t) {
    const double j = hue_jitter(t, "cracked_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::earth, 0.670, 0.066, 62 + j, 0.85));  // dry clay
        k.add(ramp_of(t, Stuff::earth, 0.694, 0.060, 68 + j, 0.85));  // bleached
        k.add(ramp_of(t, Stuff::earth, 0.645, 0.070, 55 + j, 0.85));  // redder, darker
        k.add(ramp_of(t, Stuff::straw, 0.800, 0.095, 96));            // straw
    } else {
        k.add(ramp_of(t, Stuff::earth, 0.635, 0.056, 52 + j, 0.85));  // a redder clay
        k.add(ramp_of(t, Stuff::earth, 0.662, 0.050, 60 + j, 0.85));
        k.add(ramp_of(t, Stuff::earth, 0.608, 0.060, 44 + j, 0.85));
        k.add(ramp_of(t, Stuff::straw, 0.760, 0.080, 100));
    }
    return k;
}

Canvas draw_cracked(Layout& L, const Where& where) {
    using namespace cracked;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const Scale S = L.scale();
    SeedParams sp;
    sp.min_dist = S.d(8.0);
    sp.max_dist = S.d(13.0);
    sp.clear = S.d(4.0);
    RaceParams rp;
    rp.jitter = 2200;
    rp.joints = false;
    const Stones st = L.stones(1, sp, rp);
    const Labels& piece = st.labels;
    const auto plate = [&](int x, int y) -> uint16_t { return !wrap && !piece.inside(x, y) ? uint16_t{0} : piece.get(x, y); };
    // A crack: a pixel whose right or lower neighbour belongs to another
    // plate. Where the ground has dried out most the cracks gape: there they
    // take the pixel on the other side as well.
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid gaping = L.blobs(6, vote, 0.5, 10);
    const auto fine = [&](int x, int y) {
        const uint16_t me = plate(x, y);
        return plate(x + 1, y) != me || plate(x, y + 1) != me;
    };
    // (plates of small tiles are too small for a crack two pixels wide)
    const auto first = [&](int x, int y) { return !S.small() && fine(x, y) && at(gaping, x, y) != 0; };
    const auto wide_crack = [&](int x, int y) { return first(x, y) || first(x - 1, y) || first(x, y - 1); };
    const auto crack = [&](int x, int y) { return fine(x, y) || wide_crack(x, y); };
    // Large scale: patches where the clay still holds some damp, a tone darker.
    const Grid damp = L.blobs(2, vote, 0.46, 10);
    Canvas c(w, h, Ink{kClay, 1, kCrack}, wrap);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (crack(x, y)) {
                // A wide crack is deep: black along the wall that faces away
                // from the light, and a little light on the wall across.
                int tone = 2;
                if (wide_crack(x, y)) tone = first(x, y) ? 0 : 2;
                else if (!crack(x, y - 1) && !crack(x - 1, y)) tone = 1;
                c.set(x, y, Ink{kRed, static_cast<uint8_t>(tone), kCrack});
                continue;
            }
            // every plate has its own clay, and one in four is a tone lighter
            const uint64_t id = st.id[plate(x, y)];
            const int pick = static_cast<int>(id % 100);
            const uint8_t ramp = pick < 66 ? kClay : (pick < 88 ? kPale : kRed);
            int tone = kMidTone + ((id >> 8) % 4 == 0 ? 1 : 0);
            // flat, with edges that have curled up: lit along the top and left, shaded along the bottom and right
            if (crack(x, y - 1) || crack(x - 1, y)) tone += 1;
            else if (crack(x + 1, y) || crack(x, y + 1) || crack(x + 1, y + 1)) tone -= 1;
            else if (at(damp, x, y) != 0) tone -= 1;
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(tone), kPlate});
        }
    // the flat of a plate: no crack within a pixel
    const auto flat = [&](int x, int y) {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (crack(x + dx, y + dy)) return false;
        return true;
    };
    // Medium scale: hairline cracks, here and there. Every pixel of one is
    // tested by itself.
    for (const Spot& s : L.spots(3, S.d(7.0), 4, 4)) {
        if ((s.id & 3) != 0 || S.small()) continue;  // (and no room for them on the plates of small tiles)
        const Motif& m = kHairs[(s.id >> 8) % (sizeof kHairs / sizeof kHairs[0])];
        const bool flip = ((s.id >> 16) & 1) != 0;
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) {
                const char ch = m.rows[j][flip ? m.w - 1 - i : i];
                const int x = s.x + i, y = s.y + j;
                if (ch == '.' || !c.has(x, y) || !flat(x, y)) continue;
                c.tone(x, y, -1);
            }
    }
    // Small scale: grit.
    for (const Spot& s : L.spots(4, 4.4, 2, 2)) {
        if ((s.id & 7) >= 3u) continue;
        const Motif& m = kGrit[(s.id >> 8) % (sizeof kGrit / sizeof kGrit[0])];
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) {
                const char ch = m.rows[j][i];
                const int x = s.x + i, y = s.y + j;
                if (ch == '.' || !c.has(x, y) || !flat(x, y)) continue;
                c.tone(x, y, ch == 'a' ? 1 : -1);
            }
    }
    // ... and now and then a dry tuft that has taken root in a crack.
    const int tw = S.small() ? 3 : 5;  // (small tiles: a tuft of three blades)
    for (const Spot& s : L.spots(5, S.d(11.0), tw, tw)) {
        if (s.rank == 0 || (s.id & 7) >= 2u) continue;
        const int rx = s.x + tw / 2, ry = s.y + tw - 1;
        if (!crack(rx, ry) || !covered(rx, ry)) continue;
        const bool lean = ((s.id >> 8) & 1) != 0;
        if (S.small()) {
            c.set(rx, ry - 1, Ink{kStraw, 6, kCrisp});
            c.set(rx + (lean ? 1 : -1), ry - 2, Ink{kStraw, 7, kCrisp});
            c.set(rx + (lean ? -1 : 1), ry - 1, Ink{kStraw, 4, kCrisp});
            continue;
        }
        c.set(rx, ry - 1, Ink{kStraw, 5, kCrisp});
        c.set(rx, ry - 2, Ink{kStraw, 6, kCrisp});
        c.set(rx + (lean ? 1 : -1), ry - 3, Ink{kStraw, 7, kCrisp});
        c.set(rx + (lean ? -1 : 1), ry - 1, Ink{kStraw, 3, kCrisp});
        c.set(rx + (lean ? -2 : 2), ry - 2, Ink{kStraw, 4, kCrisp});
    }
    return c;
}

// ================================================================== lava ==
//
// A crust of dark plates on molten rock, which shows in the cracks between
// them and in open pools. The glow moves: a cyclic automaton that has settled
// into waves gives every place its step in a loop of kLavaFrames frames. A
// cell flares up and then cools through the automaton's states, so the bright
// fronts travel outward from a few centres, in rings and spirals.

namespace lava {
enum Ramps { kCrust, kGlow, kEmber };
enum Kinds : uint8_t { kMelt = 0, kPlate = 1, kSpark = kCrisp };
const int kRing = 16;  // cells of the automaton each way: the waves repeat with the tile (a cell is T / 16 pixels)

// The automaton after it has settled: every cell moves on at every step, so
// that the picture is the same again after kLavaFrames steps.
const Grid& waves() {
    static const Grid settled = [] {
        const auto lively = [](const Grid& g) {
            const Grid next = cyclic(g, kLavaFrames, 1, false, 1);
            for (std::size_t i = 0; i < g.v.size(); ++i)
                if (next.v[i] != (g.v[i] + 1) % kLavaFrames) return false;
            return true;
        };
        for (uint64_t attempt = 0; attempt < 32; ++attempt) {
            const Grid g = cyclic(random_states(kRing, kRing, kLavaFrames, FeatureRng(attempt, salt("lava_waves"))), kLavaFrames, 1, false, 300);
            if (lively(g)) return g;
        }
        Grid plain(kRing, kRing);  // waves in step all the way across: not reached in practice
        for (int y = 0; y < kRing; ++y)
            for (int x = 0; x < kRing; ++x) plain.at(x, y) = static_cast<uint8_t>((x + 2 * y) % kLavaFrames);
        return plain;
    }();
    return settled;
}
}  // namespace lava

int lava_phase(int wx, int wy, int frame, int T) {
    const int state = lava::waves().get(floor_div(wx * lava::kRing, T), floor_div(wy * lava::kRing, T));
    return (((state + frame) % kLavaFrames) + kLavaFrames) % kLavaFrames;
}

Inks lava_inks(const Tint& t) {
    const double j = hue_jitter(t, "lava_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.330, 0.030, 30 + j, 0.8));  // the crust: basalt
        k.add(ramp_of(t, Stuff::glow, 0.700, 0.185, 52 + j));       // the glow: orange, yellow where it is hottest, red where it cools
        k.add(ramp_of(t, Stuff::glow, 0.440, 0.120, 32 + j));       // crust in the light of the glow
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.320, 0.026, 300 + j, 0.8)); // a colder stone
        k.add(ramp_of(t, Stuff::glow, 0.715, 0.180, 58 + j));       // and a yellower glow
        k.add(ramp_of(t, Stuff::glow, 0.440, 0.115, 36 + j));
    }
    return k;
}

Canvas draw_lava(Layout& L, const Where& where) {
    using namespace lava;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Cover covered{where.cover, wrap};
    const LifeRule vote = life_rule("B5678/S45678");
    const Scale S = L.scale();
    SeedParams sp;
    sp.min_dist = S.d(9.0);
    sp.max_dist = S.d(14.0);
    sp.clear = S.d(4.0);
    RaceParams rp;
    rp.jitter = 900;
    rp.joints = false;
    const Stones st = L.stones(1, sp, rp);
    const Labels& piece = st.labels;
    const auto plate = [&](int x, int y) -> uint16_t { return !wrap && !piece.inside(x, y) ? uint16_t{0} : piece.get(x, y); };
    // Pools: two plates in five have gone under. Large scale: stretches where
    // the cracks between the plates are wide.
    const Grid open = L.blobs(3, vote, 0.48, 10);
    const auto pool = [&](int x, int y) { return mix64(st.id[plate(x, y)] ^ 0x706F6F6CULL) % 100 < 40; };
    const auto joint = [&](int x, int y) {
        const uint16_t me = plate(x, y);
        return plate(x + 1, y) != me || plate(x, y + 1) != me;
    };
    const auto wide = [&](int x, int y) { return joint(x, y) && at(open, x, y) != 0; };
    const auto molten = [&](int x, int y) { return pool(x, y) || joint(x, y) || wide(x - 1, y) || wide(x, y - 1); };
    const Grid noise = L.noise(4);
    const Grid hot_a = L.blobs(6, vote, 0.5, 10), hot_b = L.blobs(7, vote, 0.5, 10);
    Canvas c(w, h, Ink{kGlow, kMidTone, kMelt}, wrap);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!molten(x, y)) {
                // Crust: every plate has its own tone. Its rim is lit by the
                // glow, more so along a pool.
                const uint64_t id = st.id[plate(x, y)];
                const bool rim = molten(x - 1, y) || molten(x + 1, y) || molten(x, y - 1) || molten(x, y + 1);
                bool shore = false;
                const int near = S.small() ? 1 : 2;  // (a pixel of shore on small tiles)
                for (int dy = -near; dy <= near && !shore; ++dy)
                    for (int dx = -near; dx <= near && !shore; ++dx) shore = dx * dx + dy * dy <= near * near && pool(x + dx, y + dy);
                if (rim) {
                    c.set(x, y, Ink{kEmber, static_cast<uint8_t>(shore ? 5 : 4), kPlate});
                } else if (shore) {
                    c.set(x, y, Ink{kEmber, 3, kPlate});
                } else {
                    int tone = kMidTone - 1 + static_cast<int>((id >> 8) % 3 == 0);
                    const int r = at(noise, x, y);
                    if (r < 14) tone += 1;  // ash
                    else if (r >= 244) tone -= 1;
                    c.set(x, y, Ink{kCrust, static_cast<uint8_t>(tone), kPlate});
                }
                continue;
            }
            // Molten rock, in bands of heat: hot spots in the pools, cooler
            // along the crust; a crack is as hot as a hot spot. The waves
            // pass through all of it: a tone brighter where a front has just
            // come by (the last steps of the loop), a tone dimmer before the
            // next one.
            const int age = lava_phase(x + L.ox(), y + L.oy(), where.frame, L.tile());
            int tone = 6;
            if (pool(x, y)) {
                tone = 5 + at(hot_a, x, y) + at(hot_b, x, y);
                if (!molten(x - 1, y) || !molten(x + 1, y) || !molten(x, y - 1) || !molten(x, y + 1)) tone = std::max(4, tone - 1);
            }
            tone += age >= kLavaFrames - 2 ? 1 : (age >= 1 && age <= 2 ? -1 : 0);
            c.set(x, y, Ink{kGlow, static_cast<uint8_t>(std::clamp(tone, 3, kTones - 1)), kMelt});
        }
    // Small scale: sparks where a front passes through a pool. None at the
    // edge of where the lava shows: there it has cooled.
    const int sw = S.small() ? 1 : 2;  // (a spark of a pixel on small tiles)
    for (const Spot& s : L.spots(5, S.d(8.0), sw, 2)) {
        if ((s.id & 3) == 0 || !pool(s.x, s.y) || !pool(s.x + sw - 1, s.y)) continue;
        bool open = true;
        for (int dy = -S.px(3); dy <= S.px(2); ++dy)
            for (int dx = -S.px(2); dx <= S.px(3); ++dx) open = open && covered(s.x + dx, s.y + dy);
        if (!open) continue;
        const int age = lava_phase(s.x + L.ox(), s.y + L.oy(), where.frame, L.tile());
        if (age == kLavaFrames - 1) {
            c.set(s.x, s.y, Ink{kGlow, 8, kSpark});
            if (sw == 2) c.set(s.x + 1, s.y, Ink{kGlow, 8, kSpark});
        } else if (age == 0) {
            c.set(s.x + ((s.id >> 8) & 1 ? 1 : 0), s.y - 1, Ink{kGlow, 8, kSpark});
        }
    }
    return c;
}

// ================================================================ thatch ==
//
// A roof of straw, laid in courses that overlap like shingles: the thick
// lower edge of each course lies on the course below and shades it. A course
// is made of bundles a tile long. In each bundle rule 30 runs upward from its
// lower edge; the clear triangles of its picture that open at the edge are
// notches in it, so that no two stretches of edge are frayed alike.

namespace thatch {
enum Ramps { kStraw, kPale, kOld, kDark };
enum Kinds : uint8_t { kGap = 0, kCourse = 1 };
// Courses of 16 pixels, bundles 32 pixels long; where the bundles of a course
// meet depends on the course. (A bundle starts 3 to 29 pixels into a tile, so
// that it lies across one tile border, well clear of the next.)
const int kRowH = 16, kLen = 32;
const int kOffset[2] = {7, 23};
const int kDeep = 6;  // a notch is at most this many rows deep
// The courses are counted from five rows above the middle of a tile: where
// the roof ends if it stands on a wall nine pixels high (raised ground, see
// terrain.hpp: the wall takes the roof's last five rows). The eaves are then
// the lower edge of a course.
const int kEaves = 5;

// The same for smaller tiles: courses half a tile high, bundles a tile long,
// and the eaves where the wall of those tiles takes the roof's last rows.
struct Dims {
    int row, len, deep, eaves;
    int offset[2];
};
Dims dims_of(const Scale& S) { return {S.T / 2, S.T, S.px(kDeep), S.pick(2, 3, kEaves), {S.px(kOffset[0]), S.px(kOffset[1])}}; }

struct Bundle {
    uint8_t ramp = kStraw;
    Grid notch;         // kLen x kRowH: where the lower edge is frayed away
    Grid dark, light;   // kLen x kRowH: single straws that stand out
};

Bundle make_bundle(uint64_t id, const Dims& D) {
    const int kLen = D.len, kRowH = D.row, kDeep = D.deep;
    const FeatureRng r(id, salt("thatch_bundle"));
    Bundle b;
    const int pick = static_cast<int>(r.fork(1).below(100));
    b.ramp = pick < 56 ? kStraw : (pick < 82 ? kPale : kOld);
    // rule 30 on a ring, from a random row with one cell in three on
    FeatureRng bits = r.fork(2);
    std::vector<uint8_t> first(static_cast<std::size_t>(kLen));
    for (uint8_t& cell : first) cell = static_cast<uint8_t>(bits.below(3) == 0);
    const int skip = 0;
    const Grid rows = elementary(30, first, skip + kDeep);
    // Time runs upward: the row of the lower edge is the first one. Under
    // rule 30 a run of clear cells loses a cell at either end with every
    // step: a clear triangle. A notch is such a triangle on a run of three
    // cells or more.
    b.notch = Grid(kLen, kRowH);
    const auto clear = [&](int x, int t) { return rows.get(x, skip + t) == 0; };
    for (int x = 0; x < kLen; ++x) {
        const bool left = clear(x - 1, 0), right = clear(x + 1, 0);
        b.notch.at(x, kRowH - 1) = clear(x, 0) && ((left && right) || (left && clear(x - 2, 0)) || (right && clear(x + 2, 0)));
    }
    // (none at the ends of the bundle: the picture of the automaton is a ring, the bundle is not)
    b.notch.at(0, kRowH - 1) = b.notch.at(kLen - 1, kRowH - 1) = 0;
    for (int t = 1; t < kDeep; ++t)
        for (int x = 0; x < kLen; ++x) {
            const int below = kRowH - t;
            b.notch.at(x, below - 1) = clear(x, t) && b.notch.get(x - 1, below) != 0 && b.notch.get(x, below) != 0 && b.notch.get(x + 1, below) != 0;
        }
    StreakParams sp;
    sp.start = 0.22;
    sp.keep = 0.90;
    sp.wander = 0.03;
    sp.split = 0.0;
    sp.birth = 0.03;
    b.dark = streaks(kLen, kRowH, sp, r.fork(3));
    sp.start = 0.12;
    sp.birth = 0.015;
    b.light = streaks(kLen, kRowH, sp, r.fork(4));
    return b;
}
}  // namespace thatch

Inks thatch_inks(const Tint& t) {
    const double j = hue_jitter(t, "thatch_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::straw, 0.740, 0.095, 82 + j));   // straw
        k.add(ramp_of(t, Stuff::straw, 0.765, 0.088, 87 + j));   // a paler bundle
        k.add(ramp_of(t, Stuff::straw, 0.715, 0.088, 77 + j));   // an older one
        k.add(ramp_of(t, Stuff::straw, 0.420, 0.055, 62 + j));   // the dark under the straw
    } else {
        k.add(ramp_of(t, Stuff::straw, 0.660, 0.060, 78 + j));   // reed, greyed by the weather
        k.add(ramp_of(t, Stuff::straw, 0.685, 0.054, 84 + j));
        k.add(ramp_of(t, Stuff::straw, 0.635, 0.054, 72 + j));
        k.add(ramp_of(t, Stuff::straw, 0.380, 0.040, 60 + j));
    }
    return k;
}

Canvas draw_thatch(Layout& L, const Where& where) {
    using namespace thatch;
    const int w = L.w(), h = L.h();
    const Scale S = L.scale();
    const Dims D = dims_of(S);
    const int kRowH = D.row, kLen = D.len, kEaves = D.eaves;
    const Read at{L.wrap()};
    const Cover covered{where.cover, L.wrap()};
    // Large scale: weathered patches, a tone darker.
    const Grid weathered = L.blobs(2, life_rule("B5678/S45678"), 0.46, 10);
    Canvas c(w, h, Ink{kDark, 3, kGap}, L.wrap());
    std::map<std::pair<int, int>, Bundle> bundles;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int row = floor_div(wy + kEaves, kRowH), offset = D.offset[row & 1];
            const int col = floor_div(wx - offset, kLen);
            const int lx = wx - offset - col * kLen, ly = wy + kEaves - row * kRowH;  // position in the bundle
            auto it = bundles.find({row, col});
            if (it == bundles.end()) it = bundles.emplace(std::make_pair(row, col), make_bundle(L.box_id(1, x - lx, y - ly, kLen, kRowH), D)).first;
            const Bundle& b = it->second;
            if (b.notch.get(lx, ly) != 0) {
                // through a notch one sees the straw of the course below, in
                // the shadow of the edge: darkest at its mouth
                c.set(x, y, Ink{b.ramp, static_cast<uint8_t>(ly == kRowH - 1 ? 1 : (b.notch.get(lx, ly - 1) != 0 ? 2 : 3)), kGap});
                continue;
            }
            // In the shadow of the course above at its top; its own thick
            // lower edge catches the light.
            static const int8_t kBand[16] = {2, 3, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 7};
            static const int8_t kBand24[12] = {2, 3, 4, 5, 5, 5, 5, 5, 5, 6, 6, 7};
            static const int8_t kBand16[8] = {3, 4, 5, 5, 5, 5, 6, 7};
            int tone = S.pick(kBand16, kBand24, kBand)[ly];
            const int top = S.small() ? 1 : 2, inner = S.small() ? 2 : 3;  // (rows of shade and of the edge)
            if (ly >= top && b.dark.get(lx, ly) != 0) tone -= 1;
            else if (ly >= inner && ly < kRowH - inner && b.light.get(lx, ly) != 0) tone += 1;
            else if (ly >= inner && ly < kRowH - inner && at(weathered, x, y) != 0) tone -= 1;
            c.set(x, y, Ink{b.ramp, static_cast<uint8_t>(tone), kCourse});
        }
    if (!where.cover) return c;
    // Where the roof ends. Along its top runs the ridge: a roll of straw,
    // lit, tied down every few pixels, with its shadow on the first course.
    // Down its sides run bargeboards.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!covered(x, y)) continue;
            const int wx = x + L.ox(), q = S.T / 4;
            const bool tie = ((wx % q) + q) % q == S.px(3);
            const bool wide = !S.small();  // (small tiles: bargeboards and a ridge a pixel narrower)
            if (!covered(x - 1, y)) c.set(x, y, Ink{kDark, 4, kGap});
            else if (!covered(x + 1, y)) c.set(x, y, Ink{kDark, 2, kGap});
            else if (wide && !covered(x - 2, y)) c.set(x, y, Ink{kDark, 6, kGap});
            else if (wide && !covered(x + 2, y)) c.set(x, y, Ink{kDark, 4, kGap});
            else if (!covered(x, y - 1)) c.set(x, y, tie ? Ink{kDark, 4, kGap} : Ink{kPale, 7, kCourse});
            else if (wide && !covered(x, y - 2)) c.set(x, y, tie ? Ink{kDark, 3, kGap} : Ink{kPale, 6, kCourse});
            else if (!covered(x, y - (wide ? 3 : 2))) c.set(x, y, Ink{kStraw, 3, kCourse});
        }
    return c;
}

// ================================================================ carpet ==
//
// A woven rug. Its ornament is the work of one-dimensional automata, each run
// from a row that repeats every 16 cells and is its own mirror image:
//
//   * the border is a band of figures between lines: the first rows of an
//     automaton, the starting row innermost, so that the figures stand on
//     the outer line and point into the rug;
//   * the field is a lattice of diamonds: eight rows of an automaton and the
//     same rows mirrored. Every other diamond is woven in other colours.
//
// Additive rules (90, 150) give nested triangles from such a start, and
// three-colour totalistic codes give figures in two colours. The ornament is
// counted from the world's origin and repeats with the tiles; a rug whose
// edges lie in the middle of tiles (a straight ground) is symmetric, and its
// band is mitred at the corners.
//
// The band follows the edge of where the rug shows. Its inner rows lie
// further from the edge than a base ink may look: they are crisp.

namespace carpet {
enum Ramps { kMadder, kGold, kCream, kIndigo, kMoss };
enum Kinds : uint8_t { kPile = 1 };
// (for 32-pixel tiles; for others half a tile, a quarter, and the band's rows less three)
const int kPeriod = 16;  // of the ornament, each way
const int kBand = 8;     // rows of the border: a line, a line, five rows of figures, a line
const int kFigures = 5;

struct Weave {
    bool totalistic;  // a three-colour totalistic code; else an elementary rule
    int rule;
    uint8_t seed[4];  // the starting row, from its axis of symmetry outward (the rest is 0)
};

struct Yarn {
    uint8_t ramp, tone;
};

struct Design {
    Weave band, field;
    Yarn ground;      // of the field
    Yarn figure[4];   // the cells of the field's automaton in states 1 and 2: in one diamond, and in the next
    Yarn border;      // the ground of the band
    Yarn stand[2];    // the figures of the band: states 1 and 2
    Yarn edge, line;  // the outermost row; the lines either side of the figures
};

const Design kDesigns[] = {
    // rule 90: lace in gold and undyed wool on madder; an indigo border
    {{false, 90, {1, 0, 0, 0}}, {false, 90, {1, 0, 0, 0}},
     {kMadder, 5}, {{kGold, 5}, {kCream, 5}, {kCream, 5}, {kGold, 5}},
     {kIndigo, 5}, {{kGold, 5}, {kCream, 5}}, {kIndigo, 3}, {kCream, 5}},
    // code 420: diamonds with windows on indigo; rule 150 on a madder border
    {{false, 150, {1, 0, 0, 0}}, {true, 420, {1, 0, 0, 0}},
     {kIndigo, 5}, {{kCream, 5}, {kGold, 5}, {kGold, 5}, {kCream, 5}},
     {kMadder, 5}, {{kGold, 5}, {kCream, 5}}, {kIndigo, 3}, {kCream, 5}},
    // code 1038 from a start in two colours: a trellis of rings on madder; code 177 on a green border
    {{true, 177, {1, 0, 0, 0}}, {true, 1038, {2, 1, 0, 0}},
     {kMadder, 5}, {{kGold, 5}, {kCream, 5}, {kGold, 5}, {kCream, 5}},
     {kMoss, 4}, {{kGold, 5}, {kCream, 5}}, {kIndigo, 3}, {kGold, 5}},
    // rule 150: chequered diamonds on green; a madder border
    {{false, 90, {1, 0, 0, 0}}, {false, 150, {1, 0, 0, 0}},
     {kMoss, 4}, {{kGold, 5}, {kCream, 5}, {kCream, 5}, {kGold, 5}},
     {kMadder, 5}, {{kCream, 5}, {kGold, 5}}, {kIndigo, 3}, {kGold, 5}},
    // code 912: diamonds in gold and in indigo on dark madder; a lighter border
    {{true, 912, {1, 0, 0, 0}}, {true, 912, {1, 0, 0, 0}},
     {kMadder, 4}, {{kGold, 5}, {kCream, 5}, {kIndigo, 5}, {kCream, 5}},
     {kMadder, 6}, {{kIndigo, 5}, {kCream, 5}}, {kIndigo, 3}, {kGold, 5}},
    // rule 126: lace in indigo and madder on undyed wool; a madder border
    {{false, 126, {1, 0, 0, 0}}, {false, 126, {1, 0, 0, 0}},
     {kCream, 4}, {{kIndigo, 5}, {kMadder, 5}, {kMadder, 5}, {kIndigo, 5}},
     {kMadder, 5}, {{kCream, 5}, {kGold, 5}}, {kIndigo, 3}, {kGold, 5}},
};
const int kDesignCount = static_cast<int>(sizeof kDesigns / sizeof kDesigns[0]);

struct Pattern {
    Grid band;   // period x figures: states; row 0 is the starting row
    Grid field;  // period x period: states; the diamonds are whole from (0, 0) on
};

Grid run(const Weave& weave, int rows, int period) {
    std::vector<uint8_t> first(static_cast<std::size_t>(period));
    for (int a = 0; a < period; ++a) {
        const int d = a >= period / 2 ? a - period / 2 : period / 2 - 1 - a;
        first[static_cast<std::size_t>(a)] = d < 4 ? weave.seed[d] : uint8_t{0};
    }
    return weave.totalistic ? totalistic1d(3, weave.rule, first, rows) : elementary(weave.rule, first, rows);
}

// The patterns of every design, for a period of 16 (32-pixel tiles), 12 or 8.
const Pattern& pattern(int design, int period) {
    static const std::vector<std::vector<Pattern>> all = [] {
        std::vector<std::vector<Pattern>> out;
        for (const int P : {8, 12, 16}) {
            std::vector<Pattern> of;
            for (const Design& d : kDesigns) {
                Pattern p;
                p.band = run(d.band, std::max(1, P / 2 - 3), P);
                const Grid rows = run(d.field, P / 2, P);
                p.field = Grid(P, P);
                for (int y = 0; y < P; ++y)
                    for (int x = 0; x < P; ++x) p.field.at(x, y) = rows.get(x, y < P / 2 ? y : P - 1 - y);
                of.push_back(std::move(p));
            }
            out.push_back(std::move(of));
        }
        return out;
    }();
    return all[static_cast<std::size_t>(period <= 8 ? 0 : (period <= 12 ? 1 : 2))][static_cast<std::size_t>(design)];
}

Ink yarn(const Yarn& y, uint8_t kind = kPile) { return Ink{y.ramp, y.tone, kind}; }
}  // namespace carpet

const int kCarpetDesigns = carpet::kDesignCount;

std::string carpet_design(int design) {
    const carpet::Design& d = carpet::kDesigns[((design % kCarpetDesigns) + kCarpetDesigns) % kCarpetDesigns];
    const auto name = [](const carpet::Weave& weave) {
        std::string text = (weave.totalistic ? "code " : "rule ") + std::to_string(weave.rule);
        if (weave.seed[1]) text += ", from two colours";
        return text;
    };
    return "border: " + name(d.band) + "; field: " + name(d.field);
}

Inks carpet_inks(const Tint& t) {
    const double j = hue_jitter(t, "carpet_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::dye, 0.500, 0.135, 25 + j, 0.9));   // madder red
        k.add(ramp_of(t, Stuff::dye, 0.770, 0.115, 85 + j, 0.9));   // gold
        k.add(ramp_of(t, Stuff::dye, 0.900, 0.035, 92, 0.9));       // undyed wool
        k.add(ramp_of(t, Stuff::dye, 0.360, 0.065, 262 + j, 0.9));  // indigo
        k.add(ramp_of(t, Stuff::dye, 0.520, 0.075, 150 + j, 0.9));  // moss green
    } else {
        k.add(ramp_of(t, Stuff::dye, 0.560, 0.110, 38 + j, 0.9));   // terracotta
        k.add(ramp_of(t, Stuff::dye, 0.800, 0.095, 90 + j, 0.9));   // straw yellow
        k.add(ramp_of(t, Stuff::dye, 0.915, 0.025, 95, 0.9));
        k.add(ramp_of(t, Stuff::dye, 0.420, 0.070, 235 + j, 0.9));  // sea blue
        k.add(ramp_of(t, Stuff::dye, 0.580, 0.070, 175 + j, 0.9));  // verdigris
    }
    return k;
}

Canvas draw_carpet(Layout& L, const Where& where) {
    using namespace carpet;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Cover covered{where.cover, wrap};
    const int which = static_cast<int>(where.design % static_cast<uint64_t>(kDesignCount));
    const Design& d = kDesigns[which];
    const Scale S = L.scale();
    const int kPeriod = S.T / 2, kBand = S.T / 4, reach = S.pick(4, 4, kBaseReach);  // (the lattice of this size of tile)
    const Pattern& p = pattern(which, kPeriod);
    Canvas c(w, h, yarn(d.ground), wrap);
    // Abrash: the wool of the ground was dyed in batches, and the rows woven
    // from one batch are a shade off those from the next. Level bands from an
    // activator-inhibitor automaton.
    TuringParams bands;
    bands.r1 = S.d(2.0);
    bands.r2 = S.d(4.6);
    bands.ratio = 1.1;
    bands.stretch_x = 4.0;
    const Grid batch = L.pattern(1, bands);
    const Read at{wrap};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (at(batch, x, y) != 0) c.tone(x, y, 1);
    // The field. A diamond fills the square from (8, 8) to (23, 23) of the
    // world's lattice, and so on every 16 pixels: whole diamonds from a band's
    // width inside an edge in the middle of a tile.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int fx = x + L.ox() - kBand, fy = y + L.oy() - kBand;
            const int state = p.field.get(fx, fy);
            if (!state) continue;
            const bool other = ((floor_div(fx, kPeriod) + floor_div(fy, kPeriod)) & 1) != 0;
            c.set(x, y, yarn(d.figure[(other ? 2 : 0) + std::min(state, 2) - 1]));
        }
    if (!where.cover) return c;
    // The border: by how far the nearest pixel is that the rug does not
    // cover. It runs along the edge above or below, or along the one beside.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!covered(x, y)) continue;
            int depth = -1;
            bool level = false, upright = false;  // the edge runs level here (above or below), or upright (beside)
            for (int ring = 1; ring <= kBand && depth < 0; ++ring)
                for (int k = -ring; k <= ring; ++k) {
                    const bool up_down = !covered(x + k, y - ring) || !covered(x + k, y + ring);
                    const bool beside = !covered(x - ring, y + k) || !covered(x + ring, y + k);
                    if (!up_down && !beside) continue;
                    depth = ring - 1;
                    // (the corners of the ring tell nothing)
                    if (k > -ring && k < ring) level = level || up_down, upright = upright || beside;
                }
            if (depth < 0) continue;
            Yarn ink = d.border;
            if (depth == 0) ink = d.edge;
            else if (depth == 1 || depth == kBand - 1) ink = d.line;
            else {
                const int along = level || !upright ? x + L.ox() : y + L.oy();
                const int state = p.band.get(along, kBand - 2 - depth);
                if (state) ink = d.stand[std::min(state, 2) - 1];
            }
            c.set(x, y, yarn(ink, depth < reach ? uint8_t{kPile} : kCrisp));
        }
    return c;
}

}  // namespace spritegen::tiles
