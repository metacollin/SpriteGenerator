// Tile generator: top-down materials in full colour (see materials.hpp).
#include "spritegen/tiles/materials.hpp"

#include <algorithm>

#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

namespace {

double hue_jitter(const Tint& t, const char* name, double degrees) {
    return FeatureRng(t.seed, salt(name)).range(-degrees, degrees);
}

}  // namespace

// ================================================================= grass ==

namespace grass {
enum Ramps { kMain, kSunlit, kCool, kWhite, kYellow, kPink };
enum Kinds : uint8_t { kGround = 0, kBlade = kCrisp, kFlower = kCrisp };

// Flowers: w, v white petals (v in shade); y yellow; p, q pink (q in shade); e shadow.
const Motif kFlowers[] = {
    {3, 4, {".w.", "wyw", ".v.", ".e."}},
    {2, 3, {"wy", "v.", "e."}},
    {3, 4, {".p.", "pyp", ".q.", ".e."}},
    {2, 2, {"p.", "qe"}},
    {1, 2, {"y", "e"}},
    {1, 2, {"w", "e"}},
};

Ink mark(char ch, Ink under) {
    switch (ch) {
        case 'e': return Ink{kCool, 3, under.kind};
        case 'w': return Ink{kWhite, 6, kFlower};
        case 'v': return Ink{kWhite, 3, kFlower};
        case 'y': return Ink{kYellow, 5, kFlower};
        case 'p': return Ink{kPink, 5, kFlower};
        case 'q': return Ink{kPink, 3, kFlower};
        default: return under;
    }
}

const Ink kLitBlade{kSunlit, 7, kBlade}, kLitTip{kSunlit, 8, kBlade};
const Ink kDarkBlade{kCool, 3, kBlade}, kRoot{kCool, 2, kBlade};

// A tuft: blades fan out from a root at the bottom middle of a 7 x 6 box.
// The left blades catch the light, the right ones are in shade.
void tuft(Canvas& c, const Spot& s, int blades, int max_len) {
    FeatureRng r(s.id, salt("grass_tuft"));
    const int rx = s.x + 3, ry = s.y + 5;
    // leans, left to right, no two the same
    int lean[5], n = 0;
    for (int slot = -3; slot <= 3 && n < blades; ++slot) {
        const int left = 3 - slot + 1;  // slots still to come, this one included
        if (r.below(left) < blades - n) lean[n++] = slot;
    }
    const bool lit_first = r.chance(0.75);
    for (int i = 0; i < n; ++i) {
        const int len = std::max(2 + r.below(std::max(1, max_len - 1)), std::min(max_len, lean[i] < 0 ? -lean[i] : lean[i]));
        const bool lit = (i % 2 == 0) == lit_first;
        for (int k = 1; k <= len; ++k) {
            const int num = lean[i] * k, off = (2 * (num < 0 ? -num : num) + len) / (2 * len);  // rounded
            c.set(rx + (num < 0 ? -off : off), ry - k, lit ? (k == len && len > 2 ? kLitTip : kLitBlade) : kDarkBlade);
        }
    }
    c.set(rx, ry, kRoot);
}
}  // namespace grass

Inks grass_inks(const Tint& t) {
    const double j = hue_jitter(t, "grass_hue", 6.0);
    Inks k;
    if (t.biome == 0) {  // temperate
        k.add(make_ramp(0.660, 0.150, 136 + j));
        k.add(make_ramp(0.690, 0.156, 129 + j));  // sunlit: lighter and yellower
        k.add(make_ramp(0.632, 0.138, 144 + j));  // cool: darker and bluer
    } else {  // pine coast
        k.add(make_ramp(0.610, 0.115, 153 + j));
        k.add(make_ramp(0.640, 0.122, 145 + j));
        k.add(make_ramp(0.582, 0.104, 162 + j));
    }
    k.add(make_ramp(0.93, 0.030, 95));
    k.add(make_ramp(0.84, 0.160, 88));
    k.add(make_ramp(0.70, 0.150, 350 + 3 * j));
    return k;
}

Canvas draw_grass(Layout& L) {
    using namespace grass;
    const int w = L.w(), h = L.h();
    // Large scale: two fields of blobs make three tones. Where both are on the
    // grass is sunlit, where both are off it is in cool shade.
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid a = L.blobs(1, vote, 0.5, 10), b = L.blobs(2, vote, 0.5, 10);
    Grid level(w, h);
    for (std::size_t i = 0; i < level.v.size(); ++i) level.v[i] = static_cast<uint8_t>(a.v[i] + b.v[i]);
    // Blades of a lighter mass reach up into the darker one behind it.
    teeth_up(level, L.noise(3), L.wrap());
    static const uint8_t kMassRamp[3] = {kCool, kMain, kSunlit};
    Canvas c(w, h, Ink{}, L.wrap());
    for (std::size_t i = 0; i < c.px.size(); ++i) c.px[i] = Ink{kMassRamp[level.v[i]], kMidTone, kGround};

    // Medium scale: tufts, gathered in drifts so that stretches of grass stay calm.
    const Grid drift = L.blobs(4, vote, 0.44, 8);
    for (const Spot& s : L.spots(5, 6.0, 7, 6)) {
        const bool in_drift = drift.get(s.x + 3, s.y + 4) != 0;
        if (!in_drift && (s.id & 7) > 1) continue;
        const int size = static_cast<int>((s.id >> 8) % 10);
        if (size < 3) tuft(c, s, 2, 3);
        else if (size < 8) tuft(c, s, 3, 4);
        else tuft(c, s, 4, 5);
    }
    // Accents: flowers in a few patches, one kind per patch.
    TuringParams sparse;
    sparse.ratio = 1.9;
    const Grid patch = L.pattern(7, sparse);
    const Grid kind_field = L.blobs(8, vote, 0.5, 10);
    for (const Spot& s : L.spots(9, 4.2, 3, 4)) {
        bool near = false, clear = true;
        for (int dy = -2; dy <= 2 && !near; ++dy)
            for (int dx = -2; dx <= 2 && !near; ++dx) near = patch.get(s.x + 1 + dx, s.y + 1 + dy) != 0;
        for (int dy = 0; dy < 4; ++dy)
            for (int dx = 0; dx < 3; ++dx) clear = clear && c.get(s.x + dx, s.y + dy).kind == kGround;
        if (!near || !clear) continue;
        const bool pink = kind_field.get(s.x, s.y) != 0;
        const int size = static_cast<int>((s.id >> 8) % 3);  // 0 large, 1 small, 2 bud
        const int which = pink ? (size == 0 ? 2 : (size == 1 ? 3 : 4)) : (size == 0 ? 0 : (size == 1 ? 1 : 5));
        stamp(c, kFlowers[which], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    return c;
}

// =============================================================== cobbles ==

namespace cobble {
enum Ramps { kEarth, kCoolGrey, kWarmGrey, kSlate, kSandstone };
enum Kinds { kJoint, kStone };

// Marks on a stone's flat top: d one tone darker, a one tone lighter.
const Motif kMarks[] = {
    {3, 2, {"d..", "add"}},
    {2, 2, {"d.", "ad"}},
    {3, 2, {".dd", "da."}},
    {2, 1, {"dd"}},
    {2, 2, {"aa", ".a"}},
};
}  // namespace cobble

Inks cobble_inks(const Tint& t) {
    const double j = hue_jitter(t, "cobble_hue", 12.0);
    Inks k;
    if (t.biome == 0) {
        k.add(make_ramp(0.50, 0.030, 55));            // earth between the stones
        k.add(make_ramp(0.665, 0.018, 255 + j));      // cool grey
        k.add(make_ramp(0.690, 0.030, 80 + j));       // warm grey
        k.add(make_ramp(0.610, 0.034, 268 + j));      // slate
        k.add(make_ramp(0.720, 0.048, 75 + j));       // sandstone
    } else {
        k.add(make_ramp(0.46, 0.030, 40));
        k.add(make_ramp(0.640, 0.030, 62 + j));
        k.add(make_ramp(0.670, 0.040, 78 + j));
        k.add(make_ramp(0.580, 0.026, 285 + j));
        k.add(make_ramp(0.700, 0.055, 60 + j));
    }
    return k;
}

Canvas draw_cobble(Layout& L) {
    using namespace cobble;
    const int w = L.w(), h = L.h();
    SeedParams sp;
    sp.min_dist = 8.0;
    sp.max_dist = 11.5;
    sp.clear = 4.0;
    RaceParams rp;
    rp.jitter = 500;
    Stones st = L.stones(1, sp, rp);
    Labels& lab = st.labels;
    const auto at = [&](const Labels& l, int x, int y) -> uint16_t {
        if (!L.wrap() && !l.inside(x, y)) return Labels::kWall;
        return l.get(x, y);
    };
    // Worn corners: the tip pixel of a corner goes to the joint. A tip has
    // joint on two adjoining sides and beyond both of its stone neighbours
    // (a step of a slanted edge has stone there and stays).
    {
        const Labels before = lab;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const uint16_t me = before.get(x, y);
                if (!Labels::region(me)) continue;
                bool tip = false;
                for (int sy = -1; sy <= 1; sy += 2)
                    for (int sx = -1; sx <= 1; sx += 2)
                        tip = tip || (at(before, x + sx, y) != me && at(before, x, y + sy) != me && at(before, x + sx, y - sy) != me &&
                                      at(before, x - sx, y + sy) != me);
                if (tip) lab.at(x, y) = Labels::kWall;
            }
    }
    const Grid depth = depth_in_region(lab, 3, L.wrap());
    Canvas c(w, h, Ink{kEarth, 2, kJoint}, L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint16_t me = lab.get(x, y);
            if (!Labels::region(me)) {
                // joints: deep shadow under a stone, a little light in the open pockets
                int open = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) open += !Labels::region(at(lab, x + dx, y + dy));
                const bool under = Labels::region(at(lab, x, y - 1)) || Labels::region(at(lab, x - 1, y));
                c.set(x, y, Ink{kEarth, static_cast<uint8_t>(open >= 6 ? 3 : (under ? 1 : 2)), kJoint});
                continue;
            }
            // every stone has its own ramp and its own base tone
            const uint64_t id = st.id[me];
            const int pick = static_cast<int>(id % 100);
            const uint8_t ramp = pick < 46 ? kCoolGrey : (pick < 74 ? kWarmGrey : (pick < 92 ? kSlate : kSandstone));
            const int base = kMidTone + static_cast<int>((id >> 8) % 4 == 0 ? -1 : ((id >> 8) % 4 == 3 ? 1 : 0));
            const int tone = std::clamp(base + relief_tone(depth, x, y, L.wrap()), 0, kTones - 1);
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(tone), kStone});
        }
    // small pits and scratches on the flat tops
    for (const Spot& s : L.spots(2, 7.0, 3, 2)) {
        if ((s.id & 3) == 0) continue;
        const Motif& m = kMarks[(s.id >> 8) % (sizeof kMarks / sizeof kMarks[0])];
        bool flat = true;
        for (int dy = -1; dy <= m.h; ++dy)
            for (int dx = -1; dx <= m.w; ++dx)
                flat = flat && (L.wrap() ? depth.get(s.x + dx, s.y + dy) : depth.open(s.x + dx, s.y + dy)) >= 2 &&
                       relief_tone(depth, s.x + dx, s.y + dy, L.wrap()) == 0;
        if (!flat) continue;
        stamp(c, m, s.x, s.y, ((s.id >> 16) & 1) != 0, [](char ch, Ink under) {
            under.tone = static_cast<uint8_t>(std::clamp(static_cast<int>(under.tone) + (ch == 'a' ? 1 : -1), 0, kTones - 1));
            return under;
        });
    }
    return c;
}

// ================================================================= water ==

namespace water {
enum Ramps { kMain, kLight, kFoam };
enum Kinds : uint8_t { kLens = 0, kSurface = 1, kLine = 2, kGlint = kCrisp };
}  // namespace water

Inks water_inks(const Tint& t) {
    const double j = hue_jitter(t, "water_hue", 8.0);
    Inks k;
    if (t.biome == 0) {
        k.add(make_ramp(0.620, 0.115, 240 + j, 0.9));
        k.add(make_ramp(0.760, 0.085, 222 + j));  // the light on the ripples
    } else {
        k.add(make_ramp(0.560, 0.100, 218 + j, 0.9));
        k.add(make_ramp(0.720, 0.075, 200 + j));
    }
    k.add(make_ramp(0.93, 0.030, 205));
    return k;
}

Canvas draw_water(Layout& L) {
    using namespace water;
    const int w = L.w(), h = L.h();
    const LifeRule vote = life_rule("B5678/S45678");
    // Large scale: the swell. Long dark lenses, laid out at even spacing by an
    // activator-inhibitor automaton with a long sideways reach.
    TuringParams swell;
    swell.r1 = 2.0;
    swell.r2 = 4.4;
    swell.ratio = 1.25;
    swell.stretch_x = 3.0;
    const Grid lens = L.pattern(1, swell);
    // Medium scale: ripples. Short dashes from the same kind of automaton;
    // the top of each dash is a crest.
    TuringParams dashes;
    dashes.r1 = 1.6;
    dashes.r2 = 3.6;
    dashes.ratio = 1.5;
    dashes.stretch_x = 2.4;
    const Grid dash = L.pattern(2, dashes);
    // ... gathered where the surface is ruffled; elsewhere it stays calm
    const Grid ruffled = L.blobs(3, vote, 0.46, 10);
    Canvas c(w, h, Ink{kMain, kMidTone, kSurface}, L.wrap());
    const auto on = [&](const Grid& g, int x, int y) { return (L.wrap() ? g.get(x, y) : g.open(x, y)) != 0; };
    // A crest is a level stretch along the top of a dash, at least three
    // pixels long: 2 in its middle, 1 at its two ends, 0 elsewhere. Ruffled
    // water shows every crest; calm water only those just above a lens.
    const auto crest = [&](int x, int y, bool rough) -> int {
        const auto top = [&](int xx) {
            return on(dash, xx, y) && !on(dash, xx, y - 1) && on(ruffled, xx, y) == rough && (rough || on(lens, xx, y + 2));
        };
        if (!top(x)) return 0;
        if (top(x - 1) && top(x + 1)) return 2;
        return (top(x - 1) && top(x - 2)) || (top(x + 1) && top(x + 2)) ? 1 : 0;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Ink ink = on(lens, x, y) ? Ink{kMain, kMidTone - 1, kLens} : Ink{kMain, kMidTone, kSurface};
            const bool rough = on(ruffled, x, y);
            const int here = crest(x, y, rough);
            if (rough) {
                // brightest in the middle of the dash, fading toward its ends
                if (here) ink = Ink{kLight, static_cast<uint8_t>(here == 2 ? 6 : 5), kLine};
                // the trough in front of the crest: a darker line under its middle
                else if (crest(x, y - 1, true) == 2) ink.tone = static_cast<uint8_t>(ink.tone - 1);
            } else if (here) {
                ink = Ink{kMain, kMidTone + 1, kLine};  // a short, faint line
            }
            c.set(x, y, ink);
        }
    // Small scale: glints on a few crests.
    for (const Spot& s : L.spots(4, 7.0, 2, 3)) {
        // the spot's column, a little way down: the first bright crest pixel pair it meets
        for (int dy = 0; dy < 3; ++dy) {
            const Ink a = c.get(s.x, s.y + dy), b = c.get(s.x + 1, s.y + dy);
            if (a.ramp != kLight || b.ramp != kLight || a.tone != 6 || b.tone != 6) continue;
            c.set(s.x, s.y + dy, Ink{kFoam, 6, kGlint});
            c.set(s.x + 1, s.y + dy, Ink{kFoam, 7, kGlint});
            break;
        }
    }
    return c;
}

}  // namespace spritegen::tiles
