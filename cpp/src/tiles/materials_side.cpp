// Tile generator: side-view materials in full colour (see materials.hpp).
//
// In side view a material is told where the open air is, and dresses what
// faces it: turf on top of the soil, lit ledges, dark undersides. The light
// comes from the top left.
#include "spritegen/tiles/materials.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

// =================================================================== air ==

Inks air_inks(const Tint&) {
    Inks k;
    k.add(Ramp{});  // no colour at all: alpha 0
    return k;
}

Canvas draw_air(Layout& L, const Where&) { return Canvas(L.w(), L.h(), Ink{0, kMidTone, 0}, L.wrap()); }

// ================================================================= earth ==
//
// Soil and deep soil: the same drawing in different colours, and only the
// soil grows turf.

namespace earth {
enum Ramps { kEarth, kDry, kDamp, kPebble, kRoot, kTurf, kSunlit, kCool, kWhite, kYellow, kPink };
enum Kinds : uint8_t { kGround = 0, kStone = 1, kGrass = 2 };

struct Look {
    bool turf = false;
    unsigned bed = 20, loose = 1;  // of 32 sites: stones in a stony bed, and elsewhere
};

// Buried stones, lit from the top left: h light, s stone, d its shaded side,
// e the shadow on the earth beside it.
const Motif kStones[] = {
    {6, 5, {".hhss.", "hssssd", "sssssd", "ssdddd", ".ddde."}},
    {5, 4, {".hhs.", "hsssd", "ssddd", ".dde."}},
    {4, 4, {".hs.", "hssd", "sssd", ".dde"}},
    {4, 3, {"hhs.", "ssdd", ".dee"}},
    {3, 3, {"hs.", "sdd", ".de"}},
    {3, 2, {"hsd", ".de"}},
    {2, 2, {"hd", ".e"}},
};
// Grit: d a darker grain, a a lighter one.
const Motif kGrit[] = {
    {1, 1, {"d"}}, {2, 1, {"dd"}}, {2, 2, {"d.", ".d"}}, {1, 1, {"a"}}, {3, 1, {"d.d"}}, {3, 2, {"d..", "..d"}}, {2, 1, {"da"}},
};
// Fine roots under the turf: r root, e its shadow.
const Motif kRoots[] = {
    {3, 3, {"r..", "re.", ".r."}},
    {2, 3, {"r.", "r.", ".r"}},
    {3, 3, {".r.", "r.r", "r.."}},
    {2, 3, {"r.", "re", ".r"}},
};
// Flowers on the turf: w, v white petals (v in shade); y yellow; p, q pink;
// s the stalk. The last row stands on the ground.
const Motif kFlowers[] = {
    {3, 4, {".w.", "wyw", ".v.", ".s."}},
    {3, 4, {".p.", "pyp", ".q.", ".s."}},
    {2, 3, {"wy", "v.", "s."}},
    {2, 3, {"p.", "qs", ".s"}},
    {1, 2, {"y", "s"}},
    {1, 3, {"w", "s", "s"}},
};

Ink mark(char ch, Ink under) {
    switch (ch) {
        case 'h': return Ink{kPebble, 7, kStone};
        case 's': return Ink{kPebble, 5, kStone};
        case 'd': return under.kind == kStone ? Ink{kPebble, 3, kStone} : toned(under, -1);
        case 'e': return under.kind == kStone ? under : toned(under, -2);
        case 'a': return toned(under, 1);
        default: return under;
    }
}

Ink petal(char ch, Ink under) {
    switch (ch) {
        case 'w': return Ink{kWhite, 6, kCrisp};
        case 'v': return Ink{kWhite, 3, kCrisp};
        case 'y': return Ink{kYellow, 5, kCrisp};
        case 'p': return Ink{kPink, 5, kCrisp};
        case 'q': return Ink{kPink, 3, kCrisp};
        case 's': return Ink{kCool, 3, kCrisp};
        default: return under;
    }
}

Inks inks(const Tint& t, bool deep) {
    const double j = hue_jitter(t, "dirt_hue", 5.0), gj = hue_jitter(t, "grass_hue", 6.0);
    Inks k;
    if (world_of(t) == 0) {
        if (!deep) {
            k.add(ramp_of(t, Stuff::earth, 0.500, 0.078, 52 + j, 0.9));
            k.add(ramp_of(t, Stuff::earth, 0.535, 0.080, 58 + j, 0.9));  // dry: lighter and yellower
            k.add(ramp_of(t, Stuff::earth, 0.468, 0.074, 46 + j, 0.9));  // damp: darker and redder
            k.add(ramp_of(t, Stuff::stone, 0.660, 0.030, 72 + j));       // stones
        } else {
            k.add(ramp_of(t, Stuff::earth, 0.395, 0.058, 36 + j, 0.85));
            k.add(ramp_of(t, Stuff::earth, 0.425, 0.060, 42 + j, 0.85));
            k.add(ramp_of(t, Stuff::earth, 0.367, 0.054, 29 + j, 0.85));
            k.add(ramp_of(t, Stuff::stone, 0.560, 0.026, 262 + j));
        }
        k.add(ramp_of(t, Stuff::wood, 0.700, 0.060, 72 + j));           // roots
        k.add(ramp_of(t, Stuff::grass, 0.660, 0.150, 136 + gj));         // turf: the greens of the grass seen from above
        k.add(ramp_of(t, Stuff::grass, 0.690, 0.156, 129 + gj));
        k.add(ramp_of(t, Stuff::grass, 0.632, 0.138, 144 + gj));
    } else {
        if (!deep) {
            k.add(ramp_of(t, Stuff::earth, 0.455, 0.062, 40 + j, 0.9));
            k.add(ramp_of(t, Stuff::earth, 0.488, 0.066, 46 + j, 0.9));
            k.add(ramp_of(t, Stuff::earth, 0.424, 0.060, 34 + j, 0.9));
            k.add(ramp_of(t, Stuff::stone, 0.620, 0.028, 250 + j));
        } else {
            k.add(ramp_of(t, Stuff::earth, 0.360, 0.046, 22 + j, 0.85));
            k.add(ramp_of(t, Stuff::earth, 0.390, 0.050, 28 + j, 0.85));
            k.add(ramp_of(t, Stuff::earth, 0.332, 0.044, 15 + j, 0.85));
            k.add(ramp_of(t, Stuff::stone, 0.520, 0.028, 275 + j));
        }
        k.add(ramp_of(t, Stuff::wood, 0.660, 0.050, 60 + j));
        k.add(ramp_of(t, Stuff::grass, 0.610, 0.115, 153 + gj));
        k.add(ramp_of(t, Stuff::grass, 0.640, 0.122, 145 + gj));
        k.add(ramp_of(t, Stuff::grass, 0.582, 0.104, 162 + gj));
    }
    k.add(ramp_of(t, Stuff::white, 0.93, 0.030, 95));
    k.add(ramp_of(t, Stuff::bloom, 0.84, 0.160, 88));
    k.add(ramp_of(t, Stuff::bloom, 0.70, 0.150, 350 + 3 * gj));
    return k;
}

Canvas draw(Layout& L, const Where& where, const Look& look) {
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Side side{where.cover, where.air, L.wrap()};
    const LifeRule vote = life_rule("B5678/S45678");
    // Large scale: damp patches and a few dry ones in the plain earth, and
    // here and there a darker lens, long and level: the strata.
    const Grid damp = L.blobs(1, vote, 0.46, 10), dry = L.blobs(2, vote, 0.43, 10);
    TuringParams lenses;
    lenses.r1 = 1.6;
    lenses.r2 = 3.8;
    lenses.ratio = 1.3;
    lenses.stretch_x = 3.2;
    const Grid lens = L.pattern(14, lenses);
    const Grid layered = L.blobs(15, vote, 0.47, 10);
    Canvas c(w, h, Ink{}, L.wrap());
    for (std::size_t i = 0; i < c.px.size(); ++i)
        c.px[i] = Ink{static_cast<uint8_t>(damp.v[i] ? kDamp : (dry.v[i] ? kDry : kEarth)),
                      static_cast<uint8_t>(lens.v[i] != 0 && layered.v[i] != 0 ? kMidTone - 1 : kMidTone), kGround};
    // Small scale: grit, thick in some places and thin in others.
    const Grid gritty = L.blobs(3, vote, 0.47, 8);
    for (const Spot& s : L.spots(4, 3.6, 3, 2)) {
        const bool thick = at(gritty, s.x + 1, s.y) != 0;
        if ((s.id & 15) >= (thick ? 7u : 2u)) continue;
        stamp(c, kGrit[(s.id >> 8) % (sizeof kGrit / sizeof kGrit[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    // Medium scale: buried stones, a few together where the earth is stony.
    const Grid stony = L.blobs(5, vote, 0.44, 10);
    for (const Spot& s : L.spots(6, 7.0, 6, 5)) {
        const bool bed = at(stony, s.x + 3, s.y + 2) != 0;
        if (s.rank == 0 || (s.id & 31) >= (bed ? look.bed : look.loose)) continue;
        const int size = static_cast<int>((s.id >> 8) % 16);
        const int which = size < 1 ? 0 : (size < 3 ? 1 : (size < 6 ? 2 : (size < 9 ? 3 : (size < 12 ? 4 : (size < 14 ? 5 : 6)))));
        stamp(c, kStones[which], s.x, s.y, false, mark);
    }
    if (!where.air) return c;

    // What faces the air. The turf is a cap of grass on top of the soil:
    // clumps of blades that stand up over the ground line, a body three to
    // five pixels thick below it, whose lower edge hangs down in lobes, and
    // its shadow on the soil. `clumps` says where the clumps and the lobes are.
    TuringParams fringe;
    fringe.r1 = 1.4;
    fringe.r2 = 3.2;
    fringe.stretch_y = 2.5;
    const Grid clumps = look.turf ? L.pattern(7, fringe) : Grid();
    const Grid noise = L.noise(8);
    const auto clump = [&](int x, int y) { return at(clumps, x, y) != 0; };
    // where the column (x, y) lies in its clump: how many columns of the
    // clump come before it and after it in its row (up to 3), or -1 in a gap
    struct Place {
        int before = -1, after = -1;
        bool in() const { return before >= 0; }
        bool middle() const { return before == after || before + 1 == after; }
    };
    const auto place = [&](int x, int y) {
        Place p;
        if (!clump(x, y)) return p;
        p.before = p.after = 0;
        while (p.before < 3 && clump(x - p.before - 1, y)) ++p.before;
        while (p.after < 3 && clump(x + p.after + 1, y)) ++p.after;
        return p;
    };
    // how thick the turf's body is in the column whose top pixel is (x, ys)
    const auto thickness = [&](int x, int ys) {
        const Place p = place(x, ys + 3);
        if (!p.in()) return 3;
        return p.middle() && (at(noise, x, ys) & 1) ? 5 : 4;  // the middle of a lobe hangs lowest
    };
    const auto surface = [&](int x, int y) { return side.mine(x, y) && side.open(x, y - 1); };
    // Grass grows on what faces up: on level ground and on slopes, not on the
    // small steps of a wall.
    const auto grassy = [&](int x, int y) {
        if (!look.turf || !surface(x, y)) return false;
        for (int dir = -1; dir <= 1; dir += 2)
            for (int d = -2; d <= 2; ++d)
                if (surface(x + dir, y + d)) return true;
        return false;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!side.mine(x, y)) continue;
            // (the rows from the fourth on lie further from the air than the
            // ground may be read for: what the turf does there is drawn as
            // details)
            const int up = side.to_air(x, y, 0, -1, 6);
            const int ys = y - up + 1;
            const bool turf = up && grassy(x, ys);
            const int t = turf ? thickness(x, ys) : 0;
            if (turf && up <= 3) {
                const Place p = place(x, ys);
                Ink ink{kCool, 4, kGrass};
                if (up == 1) ink = p.in() && p.before > p.after ? Ink{kCool, 4, kGrass} : Ink{kTurf, kMidTone, kGrass};
                else if (up == t) ink = Ink{kCool, 3, kGrass};  // the lower edge is in shade
                c.set(x, y, ink);
                continue;
            }
            int tone = 0;
            if (up == 1) tone = 1;  // bare earth: a lit top
            const int down = side.to_air(x, y, 0, 1, 4);
            const int left = side.to_air(x, y, -1, 0, 1), right = side.to_air(x, y, 1, 0, 2);
            if (down == 1 || down == 2 || right == 1) tone = -2;
            else if (down || right) tone = std::min(tone, -1);
            else if (left) tone = std::min(tone, -1);
            if (tone) c.px[c.idx(x, y)] = toned(c.base(x, y), tone);
            if (!turf) continue;
            if (up <= t) c.set(x, y, Ink{kCool, static_cast<uint8_t>(up == t ? 3 : 4), kCrisp});  // a lobe
            else if (up <= t + 2) c.set(x, y, Ink{c.base(x, y).ramp, Canvas::moved(c.base(x, y).tone, up == t + 1 ? -2 : -1), kCrisp});  // its shadow
        }
    if (!look.turf) return c;

    // The blades over the ground line: every clump is a mound, lit on its
    // left and shaded on its right, and between the clumps the grass is short.
    const auto blade = [&](int x, int y, Ink ink) {
        if (side.open(x, y)) c.set(x, y, ink);
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!grassy(x, y)) continue;
            const int r = at(noise, x, y);
            const Place p = place(x, y);
            int tall = 1 + ((r >> 3) & 1);
            bool shaded = false;
            if (p.in()) {
                tall = 2 + std::min(2, std::min(p.before, p.after) + 1);
                if (p.middle() && (r & 6) == 0) ++tall;  // a blade that stands out
                shaded = p.before > p.after;
            }
            for (int k = 1; k <= tall; ++k) {
                Ink ink{kTurf, kMidTone, kCrisp};
                if (!p.in()) ink = Ink{kTurf, static_cast<uint8_t>(k == tall ? 6 : 5), kCrisp};
                else if (k == tall) ink = shaded ? Ink{kTurf, 6, kCrisp} : Ink{kSunlit, 7, kCrisp};
                else if (k == tall - 1) ink = shaded ? Ink{kTurf, 5, kCrisp} : Ink{kSunlit, 6, kCrisp};
                else if (shaded) ink = Ink{kCool, 4, kCrisp};
                blade(x, y - k, ink);
            }
            // at a ledge the grass hangs over the side
            for (int dir = -1; dir <= 1; dir += 2) {
                if (!side.open(x + dir, y)) continue;
                blade(x + dir, y, dir < 0 ? Ink{kTurf, kMidTone, kCrisp} : Ink{kCool, 4, kCrisp});
                blade(x + dir, y + 1, Ink{kCool, static_cast<uint8_t>(dir < 0 ? 4 : 3), kCrisp});
                if (r & 16) blade(x + dir, y + 2, Ink{kCool, 3, kCrisp});
            }
        }
    // Fine roots under the turf, here and there.
    for (const Spot& s : L.spots(10, 6.0, 3, 3)) {
        if ((s.id & 3) != 0 || !side.mine(s.x, s.y)) continue;
        // only just under the turf where it is thinnest: further down, what
        // a root's pixels are drawn from would lie too far from them
        if (side.to_air(s.x, s.y, 0, -1, 4) != 4 || !grassy(s.x, s.y - 3) || thickness(s.x, s.y - 3) != 3) continue;
        const Motif& m = kRoots[(s.id >> 8) % (sizeof kRoots / sizeof kRoots[0])];
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) {
                const char ch = m.rows[j][i];
                const int x = s.x + i, y = s.y + j;
                if (ch == '.' || !c.has(x, y) || !side.mine(x, y)) continue;
                c.set(x, y, ch == 'r' ? Ink{kRoot, 4, kCrisp} : Ink{kDamp, 2, kCrisp});
            }
    }
    // ... and roots that hang from the underside.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!side.mine(x, y) || !side.open(x, y + 1)) continue;
            const int r = at(noise, x, y);
            if (r < 150 || r <= at(noise, x - 1, y) || r <= at(noise, x + 1, y) || r < at(noise, x - 2, y) || r < at(noise, x + 2, y)) continue;
            const int len = 2 + (r & 3), bend = 1 + ((r >> 2) & 1), dir = (r & 16) ? 1 : -1;
            for (int k = 1; k <= len; ++k) {
                const int xx = x + (k > bend ? dir : 0);
                if (!side.open(xx, y + k)) break;
                c.set(xx, y + k, Ink{kRoot, static_cast<uint8_t>(k == len ? 4 : 3), kCrisp});
            }
        }
    // Flowers, a few together and seldom: they stand on the turf.
    const Grid meadow = L.blobs(11, vote, 0.42, 10), kind_field = L.blobs(12, vote, 0.5, 10);
    for (const Spot& s : L.spots(13, 5.0, 3, 8)) {
        if (s.rank == 0 || at(meadow, s.x + 1, s.y + 5) == 0 || (s.id >> 24) % 3 == 0) continue;
        // the first stretch of turf in the lower half of its box, three pixels wide
        int ground = -1;
        for (int dy = 4; dy < 8 && ground < 0; ++dy)
            if (grassy(s.x + 1, s.y + dy)) ground = s.y + dy;
        if (ground < 0 || !grassy(s.x, ground) || !grassy(s.x + 2, ground)) continue;
        const bool pink = at(kind_field, s.x + 1, s.y + 5) != 0;
        const int size = static_cast<int>((s.id >> 8) % 3);
        const Motif& m = kFlowers[(pink ? 1 : 0) + 2 * size];
        bool free_air = true;
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) free_air = free_air && side.open(s.x + i, ground - m.h + j);
        if (free_air) stamp(c, m, s.x, ground - m.h, ((s.id >> 16) & 1) != 0, petal);
    }
    return c;
}
}  // namespace earth

Inks soil_inks(const Tint& t) { return earth::inks(t, false); }
Inks deep_inks(const Tint& t) { return earth::inks(t, true); }

Canvas draw_soil(Layout& L, const Where& where) {
    earth::Look look;
    look.turf = true;
    return earth::draw(L, where, look);
}

Canvas draw_deep(Layout& L, const Where& where) {
    earth::Look look;
    look.bed = 26;
    look.loose = 3;
    return earth::draw(L, where, look);
}

// ================================================================== rock ==

namespace rock {
enum Ramps { kCrack, kGrey, kWarm, kSlate, kMoss };
enum Kinds : uint8_t { kJoint = 0, kStone = 1, kGreen = 2 };

// Of ten boulders, so many are part of the mass of rock.
const int kMassive = 7;

// Marks on a face: d one tone darker, a one tone lighter.
const Motif kMarks[] = {
    {4, 3, {"d...", ".dd.", "...d"}}, {3, 2, {"dd.", "..d"}},  {2, 2, {"d.", "ad"}}, {3, 1, {"dda"}},
    {2, 3, {"d.", "d.", ".d"}},       {4, 2, {"..aa", "dd.."}}, {1, 1, {"d"}},        {2, 1, {"aa"}},
};
}  // namespace rock

Inks rock_inks(const Tint& t) {
    const double j = hue_jitter(t, "cobble_hue", 12.0), gj = hue_jitter(t, "grass_hue", 6.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.34, 0.030, 275));           // the cracks between the boulders
        k.add(ramp_of(t, Stuff::stone, 0.600, 0.022, 258 + j));      // grey
        k.add(ramp_of(t, Stuff::stone, 0.625, 0.030, 75 + j));       // warm grey
        k.add(ramp_of(t, Stuff::stone, 0.545, 0.034, 270 + j));      // slate
        k.add(ramp_of(t, Stuff::moss, 0.600, 0.120, 126 + gj));     // moss
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.30, 0.030, 285));
        k.add(ramp_of(t, Stuff::stone, 0.560, 0.030, 285 + j));
        k.add(ramp_of(t, Stuff::stone, 0.590, 0.034, 60 + j));
        k.add(ramp_of(t, Stuff::stone, 0.500, 0.036, 295 + j));
        k.add(ramp_of(t, Stuff::moss, 0.560, 0.095, 150 + gj));
    }
    return k;
}

Stones rock_pieces(Layout& L) {
    SeedParams sp;
    sp.min_dist = 13.0;
    sp.max_dist = 18.0;
    sp.clear = 6.0;
    RaceParams rp;
    rp.jitter = 600;
    rp.joints = false;
    return L.stones(1, sp, rp);
}

Canvas draw_rock(Layout& L, const Where& where) {
    using namespace rock;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Read at{wrap};
    const Side side{where.cover, where.air, wrap};
    // Large scale: the rock is laid out as boulders, and most of them are
    // part of one mass: nothing shows where two of those meet, unless the mass
    // has cracked there. The others have come loose. Each of them is cut in
    // planes (its top catches the light, its underside and right flank are in
    // shade) and has a gap around it, except where it still hangs on.
    const Stones st = rock_pieces(L);
    const Labels& piece = st.labels;
    const auto label = [&](int x, int y) -> uint16_t {
        if (!wrap && !piece.inside(x, y)) return Labels::kWall;
        return piece.get(x, y);
    };
    const auto massive = [&](uint16_t l) { return Labels::region(l) && (st.id[l] >> 30) % 10 < kMassive; };
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid split = L.blobs(5, vote, 0.46, 10);
    const Grid fused = L.blobs(8, vote, 0.45, 10);
    // What runs between two boulders at (x, y): nothing, a hairline or a gap.
    const auto between = [&](uint16_t a, uint16_t b, int x, int y) {
        if (a == b) return 0;
        if (massive(a) && massive(b)) return at(split, x, y) != 0 ? 1 : 0;
        return at(fused, x, y) != 0 ? 0 : 2;
    };
    // A pixel is part of a crack when the pixel to its right or below
    // belongs to another boulder.
    const auto crack = [&](int x, int y) {
        const uint16_t me = label(x, y);
        return std::max(between(me, label(x + 1, y), x, y), between(me, label(x, y + 1), x, y));
    };
    // Medium scale: facets. The mass is broken into smaller faces, some of
    // which lie a little deeper or stand out a little, with a hairline along
    // the joint between two of them here and there.
    SeedParams chip_seeds;
    chip_seeds.min_dist = 8.0;
    chip_seeds.max_dist = 11.5;
    chip_seeds.clear = 4.0;
    RaceParams chip_race;
    chip_race.jitter = 700;
    chip_race.joints = false;
    const Stones chips = L.stones(6, chip_seeds, chip_race);
    const Grid fine = L.blobs(7, vote, 0.43, 10);
    const auto chip = [&](int x, int y) -> uint16_t {
        if (!wrap && !chips.labels.inside(x, y)) return Labels::kWall;
        return chips.labels.get(x, y);
    };
    // the way from a boulder's home to a pixel, along one axis
    const auto from_home = [&](int v, int home, int size) {
        int d = v - home;
        if (wrap) {
            d = ((d % size) + size) % size;
            if (d > size / 2) d -= size;
        }
        return d;
    };
    const Grid noise = L.noise(2);
    const Grid mossy = L.blobs(3, vote, 0.47, 10);
    Canvas c(w, h, Ink{kCrack, 2, kJoint}, wrap);
    Grid face(w, h);  // the pixels on an open, even face
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint16_t me = piece.v[static_cast<std::size_t>(y) * w + x];
            if (!Labels::region(me)) continue;
            const uint64_t id = st.id[me];
            const bool solid = massive(me);
            const int pick = static_cast<int>(id % 100);
            const uint8_t ramp = solid || pick < 50 ? kGrey : (pick < 75 ? kWarm : kSlate);
            const int gap = crack(x, y);
            if (gap == 2) {
                // deep and dark under a boulder, shallow beside it
                c.set(x, y, Ink{ramp, static_cast<uint8_t>(label(x, y + 1) != me ? 1 : 2), kJoint});
                continue;
            }
            if (gap == 1) {
                c.set(x, y, Ink{ramp, static_cast<uint8_t>(kMidTone - 2), kStone});
                continue;
            }
            int tone = kMidTone;
            bool on_top = false, under = false, aside = false;
            if (!solid) {
                // where the planes meet depends on the boulder alone
                const int dx = from_home(x, st.home_x[me], w), dy = from_home(y, st.home_y[me], h);
                const int tilt = static_cast<int>((id >> 12) % 5) - 2, lean = static_cast<int>((id >> 20) % 5) - 2;
                const int v = 8 * dy + tilt * dx, u = 8 * dx - lean * dy;  // in eighths of a pixel
                const int top = 8 * (2 + static_cast<int>((id >> 16) % 3)), bottom = 8 * (3 + static_cast<int>((id >> 18) % 3));
                const int flank = 8 * (4 + static_cast<int>((id >> 23) % 3));
                on_top = v < -top, under = v > bottom, aside = u > flank;
                tone += static_cast<int>((id >> 8) % 6 == 0 ? -1 : ((id >> 8) % 6 == 5 ? 1 : 0));
                tone += (on_top ? 1 : 0) - (under ? 1 : 0) - (aside ? 1 : 0);
            }
            const uint16_t mine = chip(x, y);
            bool plain = true;
            if (Labels::region(mine)) {
                const int kind = static_cast<int>((chips.id[mine] >> 4) % 16);
                if (solid) tone += kind < 4 ? -1 : (kind >= 14 ? 1 : 0);
                if (at(fine, x, y) != 0 && (chip(x + 1, y) != mine || chip(x, y + 1) != mine)) {
                    tone -= 1;
                    plain = false;
                }
            }
            // the edge below a crack and to the right of a gap catches the light
            const bool lit_edge = crack(x, y - 1) != 0 || (crack(x - 1, y) == 2 && !under);
            if (lit_edge) tone += 1;
            // what faces the air: a brighter ledge with moss on it in patches,
            // a dark underside, a right side in shade
            const bool ledge = side.open(x, y - 1);
            const int down = side.to_air(x, y, 0, 1, 4), right = side.to_air(x, y, 1, 0, 2);
            if (ledge) tone += 1;
            if (down) tone -= down <= 2 ? 2 : 1;
            else if (right) tone -= 1;
            Ink ink{ramp, static_cast<uint8_t>(std::clamp(tone, 1, kTones - 1)), kStone};
            if (at(mossy, x, y) != 0) {
                const int r = at(noise, x, y);
                if (ledge) ink = Ink{kMoss, static_cast<uint8_t>(r < 90 ? 7 : 6), kGreen};
                else if (side.open(x, y - 2) && (r & 1)) ink = Ink{kMoss, 4, kGreen};
            }
            c.set(x, y, ink);
            face.at(x, y) = plain && !on_top && !under && !aside && !lit_edge && !ledge && !down && !right;
        }
    // Small scale: scratches and chips on the open faces. Every pixel of a
    // mark is tested by itself, so that a mark needs to know no more of the
    // boulders than the pixel under it does.
    for (const Spot& s : L.spots(4, 6.0, 4, 3)) {
        if ((s.id & 1) == 0) continue;
        const Motif& m = kMarks[(s.id >> 8) % (sizeof kMarks / sizeof kMarks[0])];
        const bool flip = ((s.id >> 16) & 1) != 0;
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) {
                const char ch = m.rows[j][flip ? m.w - 1 - i : i];
                const int x = s.x + i, y = s.y + j;
                if (ch == '.' || !c.has(x, y) || at(face, x, y) == 0) continue;
                c.tone(x, y, ch == 'a' ? 1 : -1);
            }
    }
    return c;
}

// The rock at the back of a cave: the same boulders and facets, other ones,
// in the dark and low in contrast, as the brick wall in the background is to
// the brick.
Inks cavern_inks(const Tint& t) {
    const double j = hue_jitter(t, "cobble_hue", 12.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::gloom, 0.220, 0.022, 285, 0.4));      // the cracks between the boulders
        k.add(ramp_of(t, Stuff::gloom, 0.270, 0.024, 278 + j, 0.4));  // grey
        k.add(ramp_of(t, Stuff::gloom, 0.275, 0.024, 292 + j, 0.4));  // a warmer grey
        k.add(ramp_of(t, Stuff::gloom, 0.252, 0.028, 282 + j, 0.4));  // slate
        k.add(ramp_of(t, Stuff::moss, 0.290, 0.040, 160, 0.4));       // moss in the dark
    } else {
        k.add(ramp_of(t, Stuff::gloom, 0.205, 0.022, 265, 0.4));
        k.add(ramp_of(t, Stuff::gloom, 0.252, 0.026, 268 + j, 0.4));
        k.add(ramp_of(t, Stuff::gloom, 0.257, 0.026, 280 + j, 0.4));
        k.add(ramp_of(t, Stuff::gloom, 0.235, 0.028, 262 + j, 0.4));
        k.add(ramp_of(t, Stuff::moss, 0.270, 0.036, 172, 0.4));
    }
    return k;
}

Canvas draw_cavern(Layout& L, const Where& where) { return draw_rock(L, where); }

// ================================================================= brick ==
//
// A brick wall, and the same wall in the background: darker, cooler and
// lower in contrast, without the cornice.

namespace brick {
enum Ramps { kMortar, kRed, kOrange, kBurnt, kStone, kMoss };
enum Kinds : uint8_t { kJoint = 0, kFace = 1, kTrim = 2 };
const int kW = 16, kH = 8;  // one brick with its mortar
const int kTile = 32;       // a brick may be missing once in so many pixels, each way

struct Look {
    bool cornice = true;
    bool worn = true;  // chipped corners, pits, a brick missing now and then
};

// A crack through a brick, from its top to its bottom: where it lies in each row, from its column.
const int8_t kCrack[3][kH - 1] = {{0, 0, 1, 1, 0, 0, -1}, {0, 1, 1, 2, 2, 1, 1}, {0, 0, -1, -1, 0, 1, 1}};

Canvas draw(Layout& L, const Where& where, const Look& look) {
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Side side{where.cover, where.air, L.wrap()};
    const Grid noise = L.noise(2);
    // Large scale: weathering. Broad damp patches, one tone darker, that take
    // in whole groups of bricks.
    const Grid stain = L.blobs(3, life_rule("B4678/S35678"), 0.5, 30);
    // More weather: the damp patches grow moss. It sits on the ledges: it
    // starts in a bed joint and grows down over the top of the bricks under
    // it, less far up the bricks above and along the upright joints. Bricks
    // crack, more corners are chipped, and more bricks are missing.
    const int weather = look.worn ? std::clamp(where.weather, 0, 2) : 0;
    Weather W;
    Grid green(w, h);  // moss: 0 none, 1 a cushion, 2 thick
    if (weather > 0) {
        W = weather_of(L, weather, stain, 20);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const int wx = x + L.ox(), wy = y + L.oy();
                const int row = floor_div(wy, kH), shift = (row & 1) ? kW / 2 : 0;
                const int lx = wx - (floor_div(wx + shift, kW) * kW - shift), ly = wy - row * kH;
                int deep = 0;  // from the bed joint
                if (ly != kH - 1) deep = lx == kW - 1 ? 1 : std::min(std::min(ly + 1, kH - ly), std::min(lx + 1, kW - 1 - lx) + 1);
                if (moss_at(W, i, deep, moss_reach(W, i))) green.v[i] = W.thick.v[i] ? 2 : 1;
            }
    }
    const auto moss = [&](int x, int y) { return at(green, x, y) != 0; };
    Canvas c(w, h, Ink{kMortar, 2, kJoint}, L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            // the bricks are counted from the world's origin
            const int wx = x + L.ox(), wy = y + L.oy();
            const int row = floor_div(wy, kH);
            const int shift = (row & 1) ? kW / 2 : 0;
            const int col = floor_div(wx + shift, kW);
            const int lx = wx - (col * kW - shift), ly = wy - row * kH;  // position in the brick: 15 x 7, then mortar
            if (lx == kW - 1 || ly == kH - 1) {
                // mortar: darker in the bed under a course than in the upright joints
                c.set(x, y, Ink{kMortar, static_cast<uint8_t>(ly == kH - 1 ? 2 : 3), kJoint});
                continue;
            }
            const uint64_t id = L.box_id(1, x - lx, y - ly, kW - 1, kH - 1);
            const int pick = static_cast<int>(id % 100);
            const uint8_t ramp = pick < 58 ? kRed : (pick < 86 ? kOrange : kBurnt);
            const bool left = lx == 0, right = lx == kW - 2, top = ly == 0, bottom = ly == kH - 2;
            // A brick is missing now and then: a dark hole, darkest under the
            // course above. What stands out like that must not come back with
            // every corner of the same code, so it is only ever the brick in
            // the middle of a tile, which belongs to that tile alone.
            if (look.worn && floor_div(wx - lx, kTile) * kTile + kW / 2 == wx - lx && floor_div(wy - ly, kTile) * kTile + kH == wy - ly &&
                at(noise, x - lx + 7, y - ly + 3) < 20 + 6 * weather) {
                c.set(x, y, Ink{kMortar, static_cast<uint8_t>(top || left ? 0 : 1), kJoint});
                continue;
            }
            // one brick in five is a tone lighter, one in five a tone darker (the burnt ones are dark as they are)
            int tone = kMidTone + ((id >> 8) % 5 == 4 ? 1 : ((id >> 8) % 5 == 0 && ramp != kBurnt ? -1 : 0));
            // chipped corners: a pixel or two missing, where the corner's byte says so
            if (look.worn && (left || right) && (top || bottom) && at(noise, x, y) < (weather == 0 ? 70 : (weather == 1 ? 105 : 140))) {
                c.set(x, y, Ink{kMortar, 2, kJoint});
                continue;
            }
            // a crack from top to bottom
            const bool cracked = weather > 0 && static_cast<int>((id >> 20) % 100) < (weather == 1 ? 7 : 16) &&
                                 lx == 3 + static_cast<int>((id >> 28) % 9) + kCrack[(id >> 34) % 3][ly];
            // the face: lit along the top and left, shaded along the bottom and right
            if (cracked) tone -= 2;
            else if (top || (left && !bottom)) tone += 1;
            else if (bottom || right) tone -= 1;
            else if (look.worn) {
                // pits: a darker pixel pair now and then, never two side by side
                const int r = at(noise, x, y);
                if (r >= 247 && lx >= 2 && lx <= kW - 5) tone -= 1;
                else if (lx >= 3 && at(noise, x - 1, y) >= 247) tone -= 1;
                else if (r < 5 && ly >= 2) tone += 1;
            }
            if (at(stain, x, y) != 0 && !top) tone -= 1;
            if (weather > 0 && (moss(x - 1, y) || moss(x, y - 1))) tone -= 1;  // in the shadow of the moss
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kFace});
        }
    // The moss, on top of the wall it grows on.
    if (weather > 0)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!moss(x, y) || !side.mine(x, y)) continue;  // (a detail shows wherever it is drawn: only on the wall, then)
                const bool lit = !moss(x - 1, y) || !moss(x, y - 1), dark = !moss(x + 1, y) || !moss(x, y + 1);
                const bool joint = c.get(x, y).kind == kJoint;
                c.set(x, y, Ink{kMoss, moss_tone(lit, dark, joint, joint, at(green, x, y) == 2, at(W.speckle, x, y)), kCrisp});
            }
    if (!where.air) return c;
    // What faces the air: a cornice along the top of the wall (a coping
    // stone, its shadow, and a band of dentils), a lit left edge, and shade
    // along the right edge and underneath.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!side.mine(x, y)) continue;
            const int up = look.cornice ? side.to_air(x, y, 0, -1, 7) : 0;
            static const uint8_t kRow[7] = {7, 6, 5, 2, 5, 5, 3};
            const bool tooth = (floor_div(x + L.ox(), 2) & 1) != 0;
            Ink trim{kStone, up ? kRow[up - 1] : uint8_t{0}, kTrim};
            if ((up == 5 || up == 6) && tooth) trim.tone = 3;
            if (up >= 1 && up <= 5) {
                c.set(x, y, trim);
                continue;
            }
            const int down = side.to_air(x, y, 0, 1, 3);
            const int left = side.to_air(x, y, -1, 0, 1), right = side.to_air(x, y, 1, 0, 2);
            int tone = 0;
            if (down == 1) tone = -2;
            else if (down || right) tone = -1;
            else if (left) tone = 1;
            if (tone) c.shade(x, y, tone);  // the wall, and the moss on it
            // The lowest rows of the cornice lie further from the air than the
            // ground may be read for: they are drawn as details, on top of it.
            if (up > 5) {
                trim.kind = kCrisp;
                c.set(x, y, trim);
            }
        }
    return c;
}
}  // namespace brick

Inks brick_inks(const Tint& t) {
    const double j = hue_jitter(t, "brick_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::stone, 0.52, 0.030, 60));          // mortar
        k.add(ramp_of(t, Stuff::brick, 0.560, 0.120, 33 + j));     // red clay
        k.add(ramp_of(t, Stuff::brick, 0.620, 0.115, 48 + j));     // orange
        k.add(ramp_of(t, Stuff::brick, 0.470, 0.085, 18 + j));     // burnt
        k.add(ramp_of(t, Stuff::stone, 0.760, 0.035, 85));         // the stone of the cornice
    } else {
        k.add(ramp_of(t, Stuff::stone, 0.47, 0.025, 50));
        k.add(ramp_of(t, Stuff::brick, 0.500, 0.100, 25 + j));
        k.add(ramp_of(t, Stuff::brick, 0.560, 0.095, 40 + j));
        k.add(ramp_of(t, Stuff::brick, 0.420, 0.070, 10 + j));
        k.add(ramp_of(t, Stuff::stone, 0.700, 0.030, 250));
    }
    k.add(moss_ramp(t));
    return k;
}

Inks wall_inks(const Tint& t) {
    const double j = hue_jitter(t, "brick_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::gloom, 0.285, 0.022, 285, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.345, 0.040, 300 + j, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.365, 0.040, 320 + j, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.320, 0.034, 285 + j, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.400, 0.020, 280, 0.5));
        k.add(ramp_of(t, Stuff::moss, 0.360, 0.050, 160, 0.5));  // moss in the half-light
    } else {
        k.add(ramp_of(t, Stuff::gloom, 0.260, 0.022, 265, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.320, 0.036, 275 + j, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.340, 0.036, 290 + j, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.295, 0.030, 262 + j, 0.5));
        k.add(ramp_of(t, Stuff::gloom, 0.380, 0.020, 260, 0.5));
        k.add(ramp_of(t, Stuff::moss, 0.335, 0.045, 172, 0.5));
    }
    return k;
}

Canvas draw_brick(Layout& L, const Where& where) { return brick::draw(L, where, brick::Look{}); }

Canvas draw_wall(Layout& L, const Where& where) {
    brick::Look look;
    look.cornice = false;
    return brick::draw(L, where, look);
}

// ============================================================== platform ==
//
// A wooden walkway: a plank on a beam, along the top of where the platform's
// ground lies (which is a tile high). The rest of that is left open.

namespace platform {
enum Ramps { kNone, kPlank, kBeam, kIron };
enum Kinds : uint8_t { kOpen = 0, kTimber = 1 };
const int kPeriod = 32;  // boards are one tile long; the walkway's top is at half height of the tiles
const int kTop = 16;
}  // namespace platform

Inks platform_inks(const Tint& t) {
    const double j = hue_jitter(t, "planks_hue", 5.0);
    Inks k;
    k.add(Ramp{});  // nothing
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::wood, 0.660, 0.095, 72 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.500, 0.080, 55 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.480, 0.015, 260));
    } else {
        k.add(ramp_of(t, Stuff::wood, 0.580, 0.085, 48 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.430, 0.070, 34 + j, 0.9));
        k.add(ramp_of(t, Stuff::stone, 0.440, 0.018, 275));
    }
    return k;
}

Canvas draw_platform(Layout& L, const Where& where) {
    using namespace platform;
    const int w = L.w(), h = L.h();
    const Side side{where.cover, where.air, L.wrap()};
    Canvas c(w, h, Ink{kNone, kMidTone, kOpen}, L.wrap());
    std::map<std::pair<int, int>, Grid> grains;  // per board
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int level = floor_div(wy - kTop, kPeriod), ry = wy - (level * kPeriod + kTop);  // rows from the walkway's top
            if (ry >= 11 || !side.mine(x, y)) continue;
            const int board = floor_div(wx - kTop, kPeriod), lx = wx - (board * kPeriod + kTop);  // position in the board
            // how far the walkway's two ends are, as far as that can be told
            int to_left = 9, to_right = 9;
            for (int d = 8; d >= 1; --d) {
                if (!side.mine(x - d, y)) to_left = d - 1;
                if (!side.mine(x + d, y)) to_right = d - 1;
            }
            const int end = std::min(to_left, to_right);
            if (ry < 4) {
                // the plank: a lit top, a face with grain, a shaded lower edge
                auto it = grains.find({level, board});
                if (it == grains.end()) {
                    StreakParams sp;
                    sp.start = 0.25;
                    sp.keep = 0.95;
                    sp.wander = 0.05;
                    sp.split = 0.01;
                    sp.birth = 0.006;
                    const FeatureRng r(L.box_id(1, x - lx, y - ry, kPeriod, 4), salt("platform_grain"));
                    it = grains.emplace(std::make_pair(level, board), transposed(streaks(2, kPeriod, sp, r, false))).first;
                }
                int tone = ry == 0 ? 7 : (ry == 3 ? 3 : (it->second.get(lx, ry - 1) != 0 ? 5 : 6));
                if (ry > 0 && ry < 3 && (lx == 0 || lx == kPeriod - 1)) tone = 4;  // where two boards meet
                if (end == 0 && ry > 0) tone = std::min(tone, 4);                   // the end grain
                c.set(x, y, Ink{kPlank, static_cast<uint8_t>(tone), kTimber});
            } else if (ry < 8) {
                // the beam under it, set back from the plank's ends
                if (end < 2) continue;
                int tone = ry == 4 ? 3 : (ry == 7 ? 2 : 5);
                if (end == 2) tone = to_left == 2 ? std::min(tone + 1, 6) : 3;
                // iron straps where the boards meet
                const bool strap = lx <= 1 || lx >= kPeriod - 2;
                c.set(x, y, strap && end > 3 ? Ink{kIron, static_cast<uint8_t>(ry == 4 ? 6 : (ry == 7 ? 2 : 4)), kTimber}
                                             : Ink{kBeam, static_cast<uint8_t>(tone), kTimber});
            } else {
                // the ends of the joists that carry it: one under each end, drawn as a detail
                const int from = std::min(to_left, to_right);
                if (from < 4 || from > 7) continue;
                const int tone = ry == 8 ? 2 : (ry == 10 ? 2 : (from == 4 ? 5 : (from == 7 ? 3 : 4)));
                c.set(x, y, Ink{kBeam, static_cast<uint8_t>(tone), kCrisp});
            }
        }
    return c;
}

}  // namespace spritegen::tiles
