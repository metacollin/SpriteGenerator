// Tile generator: top-down materials in full colour (see materials.hpp).
#include "spritegen/tiles/materials.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "materials_internal.hpp"
#include "spritegen/tiles/draw.hpp"

namespace spritegen::tiles {

// ================================================================= grass ==

namespace grass {
enum Ramps { kMain, kSunlit, kCool, kWhite, kYellow, kPink };
enum Kinds : uint8_t { kGround = 0, kBlade = kCrisp, kFlower = kCrisp };

// Flowers: w, v white petals (v in shade); y yellow; p, q pink (q in shade); e shadow.
// Large white, small white, large pink, small pink, a yellow bud, a white one.
const Motif kFlowers[] = {
    {3, 4, {".w.", "wyw", ".v.", ".e."}},
    {2, 3, {"wy", "v.", "e."}},
    {3, 4, {".p.", "pyp", ".q.", ".e."}},
    {2, 2, {"p.", "qe"}},
    {1, 2, {"y", "e"}},
    {1, 2, {"w", "e"}},
};
// ... for tiles of 24 pixels
const Motif kFlowers24[] = {
    {3, 3, {".w.", "wyw", ".e."}},
    {2, 2, {"wy", "e."}},
    {3, 3, {".p.", "pyp", ".e."}},
    {2, 2, {"p.", "qe"}},
    {1, 2, {"y", "e"}},
    {1, 2, {"w", "e"}},
};
// ... and of 16
const Motif kFlowers16[] = {
    {2, 2, {"wy", "e."}},
    {1, 2, {"w", "e"}},
    {2, 2, {"py", "e."}},
    {1, 2, {"p", "e"}},
    {1, 1, {"y"}},
    {1, 1, {"w"}},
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

// A tuft: blades fan out from a root at the bottom middle of a box 2 * half
// + 1 pixels wide (7 x 6 for 32-pixel tiles), its foot `foot` rows down.
// The left blades catch the light, the right ones are in shade.
void tuft(Canvas& c, const Spot& s, int blades, int max_len, int half = 3, int foot = 5) {
    FeatureRng r(s.id, salt("grass_tuft"));
    const int rx = s.x + half, ry = s.y + foot;
    // leans, left to right, no two the same
    int lean[5], n = 0;
    for (int slot = -half; slot <= half && n < blades; ++slot) {
        const int left = half - slot + 1;  // slots still to come, this one included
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
    if (world_of(t) == 0) {  // temperate
        k.add(ramp_of(t, Stuff::grass, 0.660, 0.150, 136 + j));
        k.add(ramp_of(t, Stuff::grass, spread(t, 0.660, 0.690), spread(t, 0.150, 0.156), spread(t, 136, 129) + j));  // sunlit: lighter and yellower
        k.add(ramp_of(t, Stuff::grass, spread(t, 0.660, 0.632), spread(t, 0.150, 0.138), spread(t, 136, 144) + j));  // cool: darker and bluer
    } else {  // pine coast
        k.add(ramp_of(t, Stuff::grass, 0.610, 0.115, 153 + j));
        k.add(ramp_of(t, Stuff::grass, spread(t, 0.610, 0.640), spread(t, 0.115, 0.122), spread(t, 153, 145) + j));
        k.add(ramp_of(t, Stuff::grass, spread(t, 0.610, 0.582), spread(t, 0.115, 0.104), spread(t, 153, 162) + j));
    }
    k.add(ramp_of(t, Stuff::white, 0.93, 0.030, 95));
    k.add(ramp_of(t, Stuff::bloom, 0.84, 0.160, 88));
    k.add(ramp_of(t, Stuff::bloom, 0.70, 0.150, 350 + 3 * j));
    return k;
}

Canvas draw_grass(Layout& L, const Where& where) {
    using namespace grass;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Cover covered{where.cover, L.wrap()};
    const Style& style = style_in(where);
    // Large scale: two fields of blobs make three tones. Where both are on the
    // grass is sunlit, where both are off it is in cool shade.
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid a = masses(L, 1, 0.5, style), b = masses(L, 2, 0.5, style);
    Grid level(w, h);
    for (std::size_t i = 0; i < level.v.size(); ++i) level.v[i] = static_cast<uint8_t>(a.v[i] + b.v[i]);
    // Blades of a lighter mass reach up into the darker one behind it.
    const Scale S = L.scale();
    teeth_up(level, L.noise(3), L.wrap(), S.small() ? 1 : 2);
    static const uint8_t kMassRamp[3] = {kCool, kMain, kSunlit};
    Canvas c(w, h, Ink{}, L.wrap());
    for (std::size_t i = 0; i < c.px.size(); ++i) c.px[i] = Ink{kMassRamp[level.v[i]], kMidTone, kGround};

    // Medium scale: tufts, gathered in drifts so that stretches of grass stay
    // calm. (Smaller tiles: smaller tufts, as many to a tile.)
    const Grid drift = L.blobs(4, vote, drifts(0.44, style.tufts), 8);
    // (a style draws longer blades, in a box a row taller, or shorter ones, fewer to a tuft)
    const int grow = style.blades >= 0.5 ? 1 : (style.blades <= -0.5 ? -1 : 0);
    const int half = S.pick(2, 2, 3), foot = S.pick(3, 4, 5) + std::max(grow, 0);
    const int len[3] = {std::max(2, S.pick(2, 3, 3) + grow), std::max(2, S.pick(2, 3, 4) + grow), std::max(2, S.pick(3, 4, 5) + grow)};
    const int fewer = grow < 0 ? 1 : 0;
    for (const Spot& s : L.spots(5, S.sparse(6.0), 2 * half + 1, foot + 1)) {
        if (!covered(s.x + half, s.y + foot)) continue;  // its root is not on grass
        const bool in_drift = at(drift, s.x + half, s.y + foot - 1) != 0;
        if (!kept(s.id, in_drift ? 16 : 2, 16, style.tufts, s.id >> 48)) continue;
        const int size = static_cast<int>((s.id >> 8) % 10);
        if (size < 3) tuft(c, s, 2, len[0], half, foot);
        else if (size < 8 || s.rank == 0) tuft(c, s, 3 - fewer, len[1], half, foot);
        else tuft(c, s, 4 - fewer, len[2], half, foot);  // the big ones stand out: not where they would come back all the time
    }
    // Accents: flowers, a few together in small patches, one kind per patch,
    // and patches only here and there: most of the grass has none. (A flower
    // may stand in front of a tuft.)
    const Grid meadow = L.blobs(10, vote, drifts(0.42, style.flowers), 10);
    const Grid kind_field = L.blobs(8, vote, 0.5, 10);
    const Motif* flowers = S.pick(kFlowers16, kFlowers24, kFlowers);
    const int fw = S.pick(2, 3, 3), fh = S.pick(2, 3, 4);
    for (const Spot& s : L.spots(9, 4.2, fw, fh)) {
        if (s.rank == 0 || at(meadow, s.x + fw / 2, s.y + fh / 2) == 0 || !kept((s.id >> 24) + 3, 3, 4, style.flowers, s.id >> 48)) continue;
        bool on_grass = true;
        for (int dy = 0; dy < fh; ++dy)
            for (int dx = 0; dx < fw; ++dx) on_grass = on_grass && covered(s.x + dx, s.y + dy);
        if (!on_grass) continue;
        const bool pink = at(kind_field, s.x + fw / 2, s.y + fh / 2 - 1) != 0;
        const int size = static_cast<int>((s.id >> 8) % 3);  // 0 large, 1 small, 2 bud
        const int which = pink ? (size == 0 ? 2 : (size == 1 ? 3 : 4)) : (size == 0 ? 0 : (size == 1 ? 1 : 5));
        stamp(c, flowers[which], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    return c;
}

// =============================================================== foliage ==

Inks foliage_inks(const Tint& t) {
    const double j = hue_jitter(t, "grass_hue", 6.0);
    Inks k;
    if (world_of(t) == 0) {  // temperate: darker, fuller and bluer than its lawn, so that a crown stands off it
        k.add(ramp_of(t, Stuff::leaf, 0.510, 0.130, 148 + j));
        k.add(ramp_of(t, Stuff::leaf, spread(t, 0.510, 0.595), spread(t, 0.130, 0.165), spread(t, 148, 134) + j));  // in the sun: lighter and yellower
        k.add(ramp_of(t, Stuff::leaf, spread(t, 0.510, 0.440), spread(t, 0.130, 0.105), spread(t, 148, 160) + j));  // in shade: darker and bluer
        k.add(ramp_of(t, Stuff::moss, 0.430, 0.085, 164 + j));
        k.add(ramp_of(t, Stuff::moss, 0.520, 0.100, 152 + j));
    } else {  // pine coast
        k.add(ramp_of(t, Stuff::leaf, 0.480, 0.105, 162 + j));
        k.add(ramp_of(t, Stuff::leaf, spread(t, 0.480, 0.550), spread(t, 0.105, 0.120), spread(t, 162, 150) + j));
        k.add(ramp_of(t, Stuff::leaf, spread(t, 0.480, 0.415), spread(t, 0.105, 0.088), spread(t, 162, 174) + j));
        k.add(ramp_of(t, Stuff::moss, 0.400, 0.078, 178 + j));
        k.add(ramp_of(t, Stuff::moss, 0.490, 0.090, 166 + j));
    }
    return k;
}

// =============================================================== cobbles ==

namespace cobble {
enum Ramps { kEarth, kCoolGrey, kWarmGrey, kSlate, kSandstone, kMoss };
enum Kinds { kJoint, kStone };

// Hairline cracks in weathered stones: d two tones darker.
const Motif kCracks[] = {
    {5, 4, {"d....", ".dd..", "...d.", "...d."}}, {4, 5, {".d..", ".d..", "..d.", "..dd", "...d"}}, {6, 3, {"dd....", "..dd..", "....dd"}},
    {3, 5, {"..d", ".d.", ".d.", "d..", "d.."}},  {5, 3, {"...dd", ".dd..", "d...."}},
};
// Grass that has taken root in a joint: l a blade in the light, t its tip, k a dark blade.
const Motif kSprouts[] = {
    {3, 3, {"t..", "l.k", ".lk"}}, {2, 3, {".t", "kl", "kl"}}, {3, 2, {"t.k", ".l."}}, {1, 2, {"t", "l"}}, {3, 3, {"..t", "k.l", ".kl"}},
};

// Marks on a stone's flat top: d one tone darker, a one tone lighter.
const Motif kMarks[] = {
    {2, 2, {"d.", "ad"}},
    {2, 1, {"dd"}},
    {2, 2, {".d", "da"}},
    {1, 1, {"d"}},
    {2, 2, {"aa", ".a"}},
    {3, 1, {"dda"}},
};
// Smaller stones, of 16-pixel tiles: smaller marks, cracks and sprouts.
const Motif kMarks16[] = {
    {1, 1, {"d"}}, {1, 1, {"a"}}, {2, 1, {"da"}}, {1, 1, {"d"}}, {2, 1, {"dd"}}, {1, 1, {"a"}},
};
const Motif kCracks16[] = {
    {3, 2, {"d..", ".dd"}}, {2, 3, {"d.", ".d", ".d"}}, {3, 2, {"dd.", "..d"}}, {2, 3, {".d", ".d", "d."}}, {3, 2, {"..d", "dd."}},
};
const Motif kSprouts16[] = {
    {1, 2, {"t", "l"}}, {2, 2, {"t.", "lk"}}, {2, 2, {".t", "kl"}}, {1, 2, {"t", "l"}}, {2, 2, {"t.", ".l"}},
};
}  // namespace cobble

Inks cobble_inks(const Tint& t) {
    const double j = hue_jitter(t, "cobble_hue", 12.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::earth, 0.50, 0.030, 55));            // earth between the stones
        k.add(ramp_of(t, Stuff::stone, 0.665, 0.018, 255 + j));      // cool grey
        k.add(ramp_of(t, Stuff::stone, 0.690, 0.030, 80 + j));       // warm grey
        k.add(ramp_of(t, Stuff::stone, 0.610, 0.034, 268 + j));      // slate
        k.add(ramp_of(t, Stuff::stone, 0.720, 0.048, 75 + j));       // sandstone
    } else {
        k.add(ramp_of(t, Stuff::earth, 0.46, 0.030, 40));
        k.add(ramp_of(t, Stuff::stone, 0.640, 0.030, 62 + j));
        k.add(ramp_of(t, Stuff::stone, 0.670, 0.040, 78 + j));
        k.add(ramp_of(t, Stuff::stone, 0.580, 0.026, 285 + j));
        k.add(ramp_of(t, Stuff::stone, 0.700, 0.055, 60 + j));
    }
    k.add(moss_ramp(t));  // where the weather has been at it
    return k;
}

namespace cobble {
// How much larger the stones are drawn in a style that asks for `size`. A
// staged layout lays its seeds on a lattice of whole stones to a tile, so the
// tiles of each size have a few steps only: on 32-pixel tiles three stones
// to a row (classic), four, or two; on 24-pixel tiles two (classic) or three;
// on 16-pixel tiles, two to a row and no other number, they keep their size.
double scale_of(const Scale& S, double size) {
    if (S.T >= 32) return size < 0.9 ? 0.72 : (size > 1.12 ? 1.2 : 1.0);
    if (S.T >= 24) return size < 0.9 ? 0.75 : 1.0;
    return 1.0;
}
}  // namespace cobble

Stones cobble_pieces(Layout& L, const Where& where) {
    const Scale S = L.scale();
    const Style& style = style_in(where);
    SeedParams sp;
    // (stones shrink less than the tiles do: a small stone is no stone at all)
    sp.min_dist = S.sparse(8.0);
    sp.max_dist = S.sparse(11.5);
    sp.clear = S.sparse(4.0);
    RaceParams rp;
    rp.jitter = 500;
    rp.joints = false;
    if (!style.classic()) {
        // A style makes them smaller or larger, and rounder (the joints run
        // straighter between them) or rougher.
        const double f = cobble::scale_of(S, style.cobble_size);
        sp.min_dist *= f;
        sp.max_dist *= f;
        sp.clear *= f;
        rp.jitter = static_cast<int>(500 - 300 * style.cobble_round + 0.5);
    }
    return L.stones(1, sp, rp);
}

Canvas draw_cobble(Layout& L, const Where& where) {
    using namespace cobble;
    const int w = L.w(), h = L.h();
    const bool wrap = L.wrap();
    const Stones st = cobble_pieces(L, where);
    // Weather: moss in the joints and over the rims of the stones, and
    // stains. On old paving the thick moss leaves only the middles of the
    // stones bare.
    const int weather = std::clamp(where.weather, 0, 2);
    const Read read{wrap};
    Weather W;
    if (weather > 0) W = weather_of(L, weather, L.blobs(3, life_rule("B4678/S35678"), 0.5, 30), 20);
    const Labels& piece = st.labels;
    // Joints: a pixel whose right or lower neighbour belongs to another stone.
    // (Reach, in all: 1 for the joints, 1 for the worn corners, 2 for the
    // depth and 1 for the relief.)
    Labels lab = piece;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint16_t me = piece.v[static_cast<std::size_t>(y) * w + x];
            const bool right = (wrap || x + 1 < w) && piece.get(x + 1, y) != me;
            const bool below = (wrap || y + 1 < h) && piece.get(x, y + 1) != me;
            if (right || below) lab.v[static_cast<std::size_t>(y) * w + x] = Labels::kWall;
        }
    const auto at = [&](const Labels& l, int x, int y) -> uint16_t {
        if (!wrap && !l.inside(x, y)) return Labels::kWall;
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
    const Scale S = L.scale();
    const Grid depth = depth_in_region(lab, S.small() ? 2 : 3, wrap);  // (small stones: a bevel of a pixel)
    // Moss: 0 none, 1 a cushion, 2 thick. It covers the joint and the stone
    // beside it as far as it swells.
    Grid green(w, h);
    if (weather > 0)
        for (std::size_t i = 0; i < green.v.size(); ++i) {
            const int far = W.thick.v[i] ? 2 : moss_reach(W, i);
            if (moss_at(W, i, depth.v[i], far)) green.v[i] = W.thick.v[i] ? 2 : 1;  // depth: 0 in a joint
        }
    const auto cushion = [&](int x, int y) { return read(green, x, y) != 0; };
    Canvas c(w, h, Ink{kEarth, 2, kJoint}, wrap);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint16_t me = lab.get(x, y);
            const bool under = Labels::region(at(lab, x, y - 1)) || Labels::region(at(lab, x - 1, y));
            if (!Labels::region(me)) {
                // joints: deep shadow under a stone, a little light in the open pockets
                int open = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) open += !Labels::region(at(lab, x + dx, y + dy));
                c.set(x, y, Ink{kEarth, static_cast<uint8_t>(open >= 6 ? 3 : (under ? 1 : 2)), kJoint});
                continue;
            }
            // every stone has its own ramp and its own base tone
            const uint64_t id = st.id[me];
            const int pick = static_cast<int>(id % 100);
            const uint8_t ramp = pick < 46 ? kCoolGrey : (pick < 74 ? kWarmGrey : (pick < 92 ? kSlate : kSandstone));
            const int base = kMidTone + static_cast<int>((id >> 8) % 4 == 0 ? -1 : ((id >> 8) % 4 == 3 ? 1 : 0));
            const int relief = restep(relief_tone(depth, x, y, wrap), style_in(where));  // (a style's bevel: fainter or stronger)
            int tone = base + relief;
            if (weather > 0) {
                if (read(W.stain, x, y) != 0 && relief <= 0) --tone;
                if (cushion(x - 1, y) || cushion(x, y - 1)) --tone;  // in the shadow of the moss
            }
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kStone});
        }
    // Small pits and scratches on the flat tops. Every pixel of a mark is
    // tested by itself, so that a mark needs to know no more of the stones
    // than the pixel under it does.
    const auto flat = [&](int x, int y) {
        return (wrap ? depth.get(x, y) : depth.open(x, y)) >= 2 && relief_tone(depth, x, y, wrap) == 0;
    };
    const Motif* marks = S.small() ? kMarks16 : kMarks;
    for (const Spot& s : L.spots(2, 5.0, S.small() ? 2 : 3, S.small() ? 1 : 2)) {
        if ((s.id & 3) == 0) continue;
        const Motif& m = marks[(s.id >> 8) % (sizeof kMarks / sizeof kMarks[0])];
        const bool flip = ((s.id >> 16) & 1) != 0;
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) {
                const char ch = m.rows[j][flip ? m.w - 1 - i : i];
                const int x = s.x + i, y = s.y + j;
                if (ch == '.' || !c.has(x, y) || !flat(x, y)) continue;
                c.tone(x, y, ch == 'a' ? 1 : -1);
            }
    }
    if (weather == 0) return c;
    // The moss, on top of what it grows on.
    const Cover covered{where.cover, wrap};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!cushion(x, y) || !covered(x, y)) continue;  // (a detail shows wherever it is drawn: only on the paving, then)
            const bool lit = !cushion(x - 1, y) || !cushion(x, y - 1), dark = !cushion(x + 1, y) || !cushion(x, y + 1);
            const bool joint = !Labels::region(lab.get(x, y));
            const bool under = Labels::region(at(lab, x, y - 1)) || Labels::region(at(lab, x - 1, y));
            c.set(x, y, Ink{kMoss, moss_tone(lit, dark, joint, under, read(green, x, y) == 2, read(W.speckle, x, y)), kCrisp});
        }
    // Hairline cracks. Like the marks above, every pixel of one is tested by itself.
    const Motif* cracks = S.small() ? kCracks16 : kCracks;
    for (const Spot& s : L.spots(7, S.d(weather == 1 ? 15.0 : 10.0), S.small() ? 3 : 6, S.small() ? 3 : 5)) {
        const Motif& m = cracks[(s.id >> 8) % (sizeof kCracks / sizeof kCracks[0])];
        const bool flip = ((s.id >> 16) & 1) != 0;
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i) {
                const char ch = m.rows[j][flip ? m.w - 1 - i : i];
                const int x = s.x + i, y = s.y + j;
                if (ch == '.' || !c.has(x, y) || read(depth, x, y) < (S.small() ? 1 : 2) || cushion(x, y)) continue;
                c.tone(x, y, -2);
            }
    }
    // Grass in the joints of old paving: a sprout stands where its foot is on a mossy joint.
    if (weather >= 2)
        for (const Spot& s : L.spots(8, S.d(7.0), S.small() ? 2 : 3, S.small() ? 2 : 3)) {
            const Motif& m = (S.small() ? kSprouts16 : kSprouts)[(s.id >> 8) % (sizeof kSprouts / sizeof kSprouts[0])];
            const int fx = s.x + 1, fy = s.y + m.h - 1;
            if (!c.has(fx, fy) || !cushion(fx, fy) || Labels::region(at(lab, fx, fy))) continue;
            if (where.cover && !Cover{where.cover, wrap}(fx, fy)) continue;
            stamp(c, m, s.x, s.y, ((s.id >> 16) & 1) != 0, [](char ch, Ink) {
                return Ink{kMoss, static_cast<uint8_t>(ch == 't' ? 8 : (ch == 'l' ? 7 : 3)), kCrisp};
            });
        }
    return c;
}

// ================================================================= water ==

namespace water {
enum Ramps { kMain, kLight, kFoam, kShallow };
enum Kinds : uint8_t { kLens = 0, kSurface = 1, kLine = 2, kGlint = kCrisp };
const int kWave = 32;  // the wave repeats every so many pixels sideways, and every half of that down
}  // namespace water

int water_phase(int wx, int wy, int frame, int T) {
    const int step = frame - floor_div(wx + 2 * wy, T / kWaterFrames);
    return ((step % kWaterFrames) + kWaterFrames) % kWaterFrames;
}

Inks water_inks(const Tint& t) {
    const double j = hue_jitter(t, "water_hue", 8.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::water, 0.620, 0.115, 240 + j, 0.9));
        k.add(ramp_of(t, Stuff::water, 0.760, 0.085, 222 + j));  // the light on the ripples
    } else {
        k.add(ramp_of(t, Stuff::water, 0.560, 0.100, 218 + j, 0.9));
        k.add(ramp_of(t, Stuff::water, 0.720, 0.075, 200 + j));
    }
    k.add(ramp_of(t, Stuff::white, 0.93, 0.030, 205));
    // the shallows: the ground shows through
    if (world_of(t) == 0) k.add(ramp_of(t, Stuff::water, 0.720, 0.085, 205 + j, 0.9));
    else k.add(ramp_of(t, Stuff::water, 0.660, 0.070, 185 + j, 0.9));
    return k;
}

Canvas draw_water(Layout& L, const Where& where) {
    using namespace water;
    const int w = L.w(), h = L.h();
    const Cover covered{where.cover, L.wrap()};
    const LifeRule vote = life_rule("B5678/S45678");
    // Large scale: the swell. Long dark lenses, laid out at even spacing by an
    // activator-inhibitor automaton with a long sideways reach.
    const Scale S = L.scale();
    TuringParams swell;
    swell.r1 = S.d(2.0);
    swell.r2 = S.d(4.4);
    swell.ratio = 1.25;
    swell.stretch_x = 3.0;
    const Grid lens = L.pattern(1, swell);
    // Medium scale: ripples. Short dashes from the same kind of automaton;
    // the top of each dash is a crest.
    TuringParams dashes;
    dashes.r1 = S.d(1.6);
    dashes.r2 = S.d(3.6);
    dashes.ratio = 1.5;
    dashes.stretch_x = 2.4;
    const Grid dash = L.pattern(2, dashes);
    const int under = S.small() ? 1 : 2;  // how far below a calm crest its lens lies
    // ... gathered where the surface is ruffled; elsewhere it stays calm
    const Grid ruffled = L.blobs(3, vote, 0.46, 10);
    Canvas c(w, h, Ink{kMain, kMidTone, kSurface}, L.wrap());
    const auto on = [&](const Grid& g, int x, int y) { return (L.wrap() ? g.get(x, y) : g.open(x, y)) != 0; };
    // A crest is a level stretch along the top of a dash, at least three
    // pixels long: 2 in its middle, 1 at its two ends, 0 elsewhere. Ruffled
    // water shows every crest; calm water only those just above a lens.
    const auto crest = [&](int x, int y) -> int {
        const bool rough = on(ruffled, x, y);
        const auto top = [&](int xx) {
            return on(dash, xx, y) && !on(dash, xx, y - 1) && on(ruffled, xx, y) == rough && (rough || on(lens, xx, y + under));
        };
        if (!top(x)) return 0;
        if (top(x - 1) && top(x + 1)) return 2;
        return (top(x - 1) && top(x - 2)) || (top(x + 1) && top(x + 2)) ? 1 : 0;
    };
    // The crests ride on the wave: each lies in its own row for half of the
    // loop and a row lower for the other half, and draws in its ends just
    // before it moves. What shows at (x, y) in this frame: 0, or the crest's
    // 1 or 2, and whether it is one of ruffled water.
    const auto step_at = [&](int x, int y) { return water_phase(x + L.ox(), y + L.oy(), where.frame, L.tile()); };
    const auto shown = [&](int x, int y, bool* rough) -> int {
        for (int lower = 0; lower < 2; ++lower) {
            const int home = y - lower, level = crest(x, home);
            if (!level) continue;
            const int step = step_at(x, home);
            if ((step >= kWaterFrames / 2) != (lower == 1)) continue;
            if (step % (kWaterFrames / 2) == kWaterFrames / 2 - 1 && level != 2) continue;
            *rough = on(ruffled, x, home);
            return level;
        }
        return 0;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Ink ink = on(lens, x, y) ? Ink{kMain, kMidTone - 1, kLens} : Ink{kMain, kMidTone, kSurface};
            bool rough = false, rough_above = false;
            const int here = shown(x, y, &rough);
            if (here && rough) {
                // brightest in the middle of the dash, fading toward its ends
                ink = Ink{kLight, static_cast<uint8_t>(here == 2 ? 6 : 5), kLine};
            } else if (here) {
                ink = Ink{kMain, kMidTone + 1, kLine};  // a short, faint line
            } else if (shown(x, y - 1, &rough_above) == 2 && rough_above) {
                // the trough in front of the crest: a darker line under its middle
                ink.tone = static_cast<uint8_t>(ink.tone - 1);
            }
            c.set(x, y, ink);
        }
    // Small scale: glints on a few crests, while they are up. (A pixel wide on small tiles.)
    const int gw = S.small() ? 1 : 2;
    for (const Spot& s : L.spots(4, S.d(7.0), gw, 3)) {
        // the spot's column, a little way down: the first bright crest pixel pair it meets
        for (int dy = 0; dy < 3; ++dy) {
            const int y = s.y + dy;
            if (crest(s.x, y) != 2 || crest(s.x + gw - 1, y) != 2 || !on(ruffled, s.x, y)) continue;
            if (!covered(s.x, y) || !covered(s.x + gw - 1, y) || step_at(s.x, y) > 1) break;
            c.set(s.x, y, Ink{kFoam, static_cast<uint8_t>(gw == 1 ? 7 : 6), kGlint});
            if (gw == 2) c.set(s.x + 1, y, Ink{kFoam, 7, kGlint});
            break;
        }
    }
    return c;
}

// ================================================================== dirt ==

namespace dirt {
enum Ramps { kEarth, kDry, kDamp, kPebble };
enum Kinds : uint8_t { kGround = 0, kStone = 1 };

// Pebbles, lit from the top left: h light, s stone, d its shaded side, e the
// shadow on the ground beside it.
const Motif kPebbles[] = {
    {4, 4, {".hs.", "hssd", "sssd", ".dde"}},
    {4, 3, {"hhs.", "ssdd", ".dee"}},
    {3, 3, {"hs.", "sdd", ".de"}},
    {3, 2, {"hsd", ".de"}},
    {2, 2, {"hd", ".e"}},
    {2, 2, {"hs", "de"}},
};
// ... for tiles of 24 pixels, and of 16
const Motif kPebbles24[] = {
    {4, 3, {"hhs.", "ssdd", ".dee"}},
    {3, 3, {"hs.", "sdd", ".de"}},
    {3, 2, {"hsd", ".de"}},
    {2, 2, {"hs", "de"}},
    {2, 2, {"hd", ".e"}},
    {2, 2, {"hs", "de"}},
};
const Motif kPebbles16[] = {
    {3, 3, {"hs.", "sdd", ".de"}},
    {3, 2, {"hsd", ".de"}},
    {2, 2, {"hd", ".e"}},
    {2, 2, {"hs", "de"}},
    {2, 2, {"h.", ".e"}},
    {2, 2, {"hd", ".e"}},
};
// Grit: d a darker grain, a a lighter one.
const Motif kGrit[] = {
    {1, 1, {"d"}}, {2, 1, {"dd"}}, {2, 2, {"d.", ".d"}}, {1, 1, {"a"}}, {2, 2, {".a", "d."}}, {3, 2, {"d..", "..d"}}, {2, 1, {"da"}},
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
}  // namespace dirt

Inks dirt_inks(const Tint& t) {
    const double j = hue_jitter(t, "dirt_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::earth, 0.560, 0.075, 55 + j, 0.85));
        k.add(ramp_of(t, Stuff::earth, spread(t, 0.560, 0.600), spread(t, 0.075, 0.078), spread(t, 55, 62) + j, 0.85));  // dry: lighter and yellower
        k.add(ramp_of(t, Stuff::earth, spread(t, 0.560, 0.520), spread(t, 0.075, 0.070), spread(t, 55, 48) + j, 0.85));  // damp: darker and redder
        k.add(ramp_of(t, Stuff::stone, 0.640, 0.030, 70 + j));        // pebbles
    } else {
        k.add(ramp_of(t, Stuff::earth, 0.500, 0.060, 42 + j, 0.85));
        k.add(ramp_of(t, Stuff::earth, spread(t, 0.500, 0.540), spread(t, 0.060, 0.064), spread(t, 42, 50) + j, 0.85));
        k.add(ramp_of(t, Stuff::earth, spread(t, 0.500, 0.460), spread(t, 0.060, 0.056), spread(t, 42, 34) + j, 0.85));
        k.add(ramp_of(t, Stuff::stone, 0.600, 0.028, 250 + j));
    }
    return k;
}

Canvas draw_dirt(Layout& L, const Where& where) {
    using namespace dirt;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Style& style = style_in(where);
    // Large scale: dry and damp patches around the plain earth.
    const LifeRule vote = life_rule("B5678/S45678");
    const Grid a = masses(L, 1, 0.5, style), b = masses(L, 2, 0.5, style);
    static const uint8_t kMassRamp[3] = {kDamp, kEarth, kDry};
    Canvas c(w, h, Ink{}, L.wrap());
    for (std::size_t i = 0; i < c.px.size(); ++i) c.px[i] = Ink{kMassRamp[a.v[i] + b.v[i]], kMidTone, kGround};
    // Small scale: grit, thick in some places and thin in others.
    const Grid gritty = L.blobs(3, vote, drifts(0.47, style.grit), 8);
    for (const Spot& s : L.spots(4, 3.4, 3, 2)) {
        const bool thick = at(gritty, s.x + 1, s.y) != 0;
        if (!kept(s.id, thick ? 8 : 2, 16, style.grit, s.id >> 48)) continue;
        stamp(c, kGrit[(s.id >> 8) % (sizeof kGrit / sizeof kGrit[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    // Medium scale: pebbles, a few together where the ground is stony, and
    // hardly any elsewhere. (Smaller tiles: smaller pebbles, as many to a tile.)
    const Scale S = L.scale();
    const Grid stony = L.blobs(5, vote, drifts(0.44, style.pebbles), 10);
    const Motif* pebbles = S.pick(kPebbles16, kPebbles24, kPebbles);
    const int pw = S.pick(3, 4, 4), ph = S.pick(3, 3, 4);
    for (const Spot& s : L.spots(6, S.d(6.0), pw, ph)) {
        const bool bed = at(stony, s.x + pw / 2, s.y + ph / 2) != 0;
        if (s.rank == 0 || !kept(s.id, bed ? 22 : 1, 32, style.pebbles, s.id >> 48)) continue;
        const int size = static_cast<int>((s.id >> 8) % 12);
        const int which = size < 1 ? 0 : (size < 3 ? 1 : (size < 6 ? 2 : (size < 8 ? 3 : (size < 10 ? 4 : 5))));
        stamp(c, pebbles[which], s.x, s.y, false, mark);
    }
    return c;
}

// ================================================================== sand ==

namespace sand {
enum Ramps { kPlain, kPale, kShell, kPebble };
enum Kinds : uint8_t { kGround = 0, kThing = 1 };

// Shells and stones: w shell, p its shaded side; h, s, d a stone; e shadow.
const Motif kThings[] = {
    {3, 3, {".w.", "wpw", ".e."}},
    {2, 2, {"wp", ".e"}},
    {3, 2, {"hsd", ".de"}},
    {2, 2, {"hd", ".e"}},
    {2, 2, {"wp", "pe"}},
};
// ... for tiles of 16 pixels (24 have those above)
const Motif kThings16[] = {
    {2, 2, {"wp", ".e"}},
    {1, 2, {"w", "e"}},
    {2, 2, {"hd", ".e"}},
    {2, 1, {"hd"}},
    {2, 2, {"w.", ".e"}},
};
const Motif kGrains[] = {
    {1, 1, {"d"}}, {2, 2, {"d.", ".d"}}, {1, 1, {"a"}}, {2, 1, {"dd"}}, {2, 2, {".d", "a."}},
};

Ink mark(char ch, Ink under) {
    switch (ch) {
        case 'w': return Ink{kShell, 7, kThing};
        case 'p': return Ink{kShell, 4, kThing};
        case 'h': return Ink{kPebble, 7, kThing};
        case 's': return Ink{kPebble, 5, kThing};
        case 'd': return under.kind == kThing ? Ink{kPebble, 3, kThing} : toned(under, -1);
        case 'e': return under.kind == kThing ? under : toned(under, -2);
        case 'a': return toned(under, 1);
        default: return under;
    }
}
}  // namespace sand

Inks sand_inks(const Tint& t) {
    const double j = hue_jitter(t, "sand_hue", 4.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::sand, 0.840, 0.075, 88 + j, 0.75));
        k.add(ramp_of(t, Stuff::sand, spread(t, 0.840, 0.870), spread(t, 0.075, 0.062), spread(t, 88, 92) + j, 0.75));  // bleached
        k.add(ramp_of(t, Stuff::white, 0.900, 0.035, 60));            // shells
        k.add(ramp_of(t, Stuff::stone, 0.660, 0.025, 255));           // stones
    } else {
        k.add(ramp_of(t, Stuff::sand, 0.800, 0.065, 78 + j, 0.75));
        k.add(ramp_of(t, Stuff::sand, spread(t, 0.800, 0.830), spread(t, 0.065, 0.054), spread(t, 78, 84) + j, 0.75));
        k.add(ramp_of(t, Stuff::white, 0.900, 0.030, 40));
        k.add(ramp_of(t, Stuff::stone, 0.600, 0.030, 280));
    }
    return k;
}

Canvas draw_sand(Layout& L, const Where& where) {
    using namespace sand;
    const int w = L.w(), h = L.h();
    const Read at{L.wrap()};
    const Style& style = style_in(where);
    const LifeRule vote = life_rule("B5678/S45678");
    // Large scale: bleached patches.
    const Grid pale = L.blobs(1, vote, 0.48, 10);
    // Medium scale: wind ripples. Long, level bands from an activator-inhibitor
    // automaton; the upper edge of a band catches the light, the lower edge
    // casts a thin shadow. Only where the sand is rippled, and only along
    // stretches of at least three pixels.
    const Scale S = L.scale();
    TuringParams bands;
    bands.r1 = S.d(1.7);
    bands.r2 = S.d(3.8);
    bands.ratio = 1.05;
    bands.stretch_x = 3.2;
    const Grid ripple = L.pattern(2, bands);
    const Grid rippled = L.blobs(3, vote, 0.47, 10);
    const auto on = [&](const Grid& g, int x, int y) { return at(g, x, y) != 0; };
    // 1 along the top of a band, -1 just under it, 0 elsewhere
    const auto line = [&](int x, int y) -> int {
        const auto top = [&](int xx) { return on(rippled, xx, y) && on(ripple, xx, y) && !on(ripple, xx, y - 1); };
        const auto foot = [&](int xx) { return on(rippled, xx, y) && !on(ripple, xx, y) && on(ripple, xx, y - 1); };
        const auto run = [&](const auto& is) {
            if (!is(x)) return false;
            return (is(x - 1) && is(x + 1)) || (is(x - 1) && is(x - 2)) || (is(x + 1) && is(x + 2));
        };
        return run(top) ? 1 : (run(foot) ? -1 : 0);
    };
    Canvas c(w, h, Ink{}, L.wrap());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) c.set(x, y, Ink{static_cast<uint8_t>(on(pale, x, y) ? kPale : kPlain), static_cast<uint8_t>(kMidTone + line(x, y)), kGround});
    // Small scale: grains.
    for (const Spot& s : L.spots(4, 3.6, 2, 2)) {
        if (!kept(s.id, 4, 16, style.grit, s.id >> 48)) continue;
        stamp(c, kGrains[(s.id >> 8) % (sizeof kGrains / sizeof kGrains[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    // ... and now and then a shell or a stone.
    const Motif* things = S.small() ? kThings16 : kThings;
    const int tw = S.small() ? 2 : 3;
    for (const Spot& s : L.spots(5, S.d(9.0), tw, tw)) {
        if (s.rank == 0 || !kept(s.id, 3, 8, style.shells, s.id >> 48)) continue;
        stamp(c, things[(s.id >> 8) % (sizeof kThings / sizeof kThings[0])], s.x, s.y, ((s.id >> 16) & 1) != 0, mark);
    }
    return c;
}

// ================================================================ planks ==

namespace planks {
enum Ramps { kGapRamp, kOak, kPaleWood, kDarkWood, kFaded, kSilver, kMoss };
enum Kinds : uint8_t { kGap = 0, kBoard = 1 };

// Boards lie in rows of 8 pixels and are 32 pixels long: one board's length
// per tile, so that the lattice repeats with the tiles. Where the boards of
// a row meet depends on the row, four rows to a cycle. (A board starts 3 to
// 29 pixels into a tile, so that it lies across one tile border, well clear
// of the next.) On smaller tiles all of it is smaller: rows a quarter of a
// tile high, boards a tile long.
const int kRowH = 8, kLen = 32;
const int kOffset[4] = {5, 21, 12, 27};

struct Dims {
    int row, len;
    int offset[4];
};
Dims dims_of(const Scale& S) {
    Dims d{S.T / 4, S.T, {0, 0, 0, 0}};
    for (int k = 0; k < 4; ++k) d.offset[k] = S.px(kOffset[k]);
    return d;
}

// What one board looks like.
struct Board {
    uint64_t id = 0;
    uint8_t ramp[2] = {kOak, kOak};
    int8_t tone[2] = {0, 0};
    int cut = -1;        // above 0: the board is two shorter ones, which meet here
    int knot_x = -1;     // above 0: a knot, with its left end here ...
    int knot_y = 0;      // ... in this row of the board
    Grid grain;          // kLen x 5: the rows of the face between its two edges
};

uint8_t pick_ramp(uint64_t r) {
    const int pick = static_cast<int>(r % 100);
    return pick < 64 ? kOak : (pick < 84 ? kPaleWood : kDarkWood);
}

Board make_board(uint64_t id, const Scale& S) {
    FeatureRng r(id, salt("plank_board"));
    Board b;
    b.id = id;
    for (int part = 0; part < 2; ++part) {
        b.ramp[part] = pick_ramp(r.next() >> 16);
        const int t = r.below(10);
        b.tone[part] = static_cast<int8_t>(t == 0 ? -1 : (t == 9 ? 1 : 0));
    }
    const bool cut = r.chance(0.18);
    if (cut) b.cut = S.px(9) + r.below(S.px(14));
    if (r.chance(0.22)) {
        b.knot_x = S.px(4) + r.below(S.px(20));
        b.knot_y = S.pick(1, 1, 2) + r.below(3);
        if (b.cut >= 0 && b.knot_x <= b.cut + 2 && b.knot_x + 5 >= b.cut) b.knot_x = -1;  // not across the cut
        if (S.small()) b.knot_x = -1;                                                      // no room on boards that narrow
    }
    // Grain: streaks that run the length of the board, time along the board.
    StreakParams sp;
    sp.start = 0.3;
    sp.keep = 0.95;
    sp.wander = 0.07;
    sp.split = 0.015;
    sp.birth = 0.006;
    b.grain = transposed(streaks(S.T / 4 - 3, S.T, sp, r.fork(1), false));
    return b;
}
}  // namespace planks

Inks planks_inks(const Tint& t) {
    const double j = hue_jitter(t, "planks_hue", 5.0);
    Inks k;
    if (world_of(t) == 0) {
        k.add(ramp_of(t, Stuff::wood, 0.36, 0.050, 45 + j));          // the gaps between the boards
        k.add(ramp_of(t, Stuff::wood, 0.640, 0.095, 70 + j, 0.9));    // oak
        k.add(ramp_of(t, Stuff::wood, 0.668, 0.088, 75 + j, 0.9));    // a paler board
        k.add(ramp_of(t, Stuff::wood, 0.612, 0.094, 64 + j, 0.9));    // a darker one
        k.add(ramp_of(t, Stuff::wood, 0.632, 0.056, 74 + j, 0.9));    // a board that has lost its colour
        k.add(ramp_of(t, Stuff::wood, 0.640, 0.024, 80 + j, 0.9));    // one that sun and rain have turned silver
    } else {
        k.add(ramp_of(t, Stuff::wood, 0.30, 0.045, 30 + j));
        k.add(ramp_of(t, Stuff::wood, 0.550, 0.085, 46 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.578, 0.078, 51 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.522, 0.084, 41 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.552, 0.048, 48 + j, 0.9));
        k.add(ramp_of(t, Stuff::wood, 0.565, 0.018, 62 + j, 0.9));
    }
    k.add(moss_ramp(t));
    return k;
}

Canvas draw_planks(Layout& L, const Where& where) {
    using namespace planks;
    const int w = L.w(), h = L.h();
    const Scale S = L.scale();
    const int lit_edge = restep(1, style_in(where)), dark_edge = restep(-1, style_in(where));  // (a style's bevel)
    const Dims D = dims_of(S);
    const int kRowH = D.row, kLen = D.len;  // (the lattice of this size of tile)
    // Weather. Boards turn silver one by one, split along the grain from an
    // end, and lose their corners; where the damp stays they are stained
    // dark, and moss grows out of the gaps between the rows. On an old floor
    // the boards have shrunk apart at their ends.
    const int weather = std::clamp(where.weather, 0, 2);
    const Read read{L.wrap()};
    Weather W;
    Grid green(w, h);  // moss: 0 none, 1 a cushion, 2 thick
    if (weather > 0) {
        W = weather_of(L, weather, L.blobs(3, life_rule("B4678/S35678"), 0.5, 30), 20);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * w + x;
                const int wy = y + L.oy(), ly = wy - floor_div(wy, kRowH) * kRowH;
                const int deep = ly == kRowH - 1 ? 0 : std::min(ly + 1, kRowH - 1 - ly);  // from the nearest gap
                if (moss_at(W, i, deep, moss_reach(W, i))) green.v[i] = W.thick.v[i] ? 2 : 1;
            }
    }
    const auto moss = [&](int x, int y) { return read(green, x, y) != 0; };
    Canvas c(w, h, Ink{kGapRamp, 2, kGap}, L.wrap());
    std::map<std::pair<int, int>, Board> boards;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int wx = x + L.ox(), wy = y + L.oy();
            const int row = floor_div(wy, kRowH), offset = D.offset[row & 3];
            const int col = floor_div(wx - offset, kLen);
            const int lx = wx - offset - col * kLen, ly = wy - row * kRowH;  // position in the board
            auto it = boards.find({row, col});
            if (it == boards.end())
                it = boards.emplace(std::make_pair(row, col), make_board(L.box_id(1, x - lx, y - ly, kLen, kRowH), S)).first;
            const Board& b = it->second;
            // the gap under the row, and the joint where two boards meet end to end
            if (ly == kRowH - 1) {
                c.set(x, y, Ink{kGapRamp, 2, kGap});
                continue;
            }
            const int part = b.cut >= 0 && lx > b.cut ? 1 : 0;
            // what the years have done to this board
            const uint64_t age = weather > 0 ? mix64(b.id ^ (0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(part + 1))) : 0;
            const int faded = weather > 0 ? static_cast<int>(age % 100) : 100;
            const uint8_t ramp = faded < (weather == 1 ? 8 : 40) ? static_cast<uint8_t>(kSilver)
                                 : (faded < (weather == 1 ? 40 : 78) ? static_cast<uint8_t>(kFaded) : b.ramp[part]);
            if (lx == kLen - 1 || lx == b.cut) {
                // a fine line in dark wood: the rows read as long planks. (Some old boards have shrunk apart.)
                if (weather >= 2 && mix64(b.id ^ static_cast<uint64_t>(lx + 1)) % 100 < 35) c.set(x, y, Ink{kGapRamp, static_cast<uint8_t>(ly == 0 ? 3 : 2), kGap});
                else c.set(x, y, Ink{ramp, static_cast<uint8_t>(ly == 0 ? kMidTone - 1 : kMidTone - 3), kBoard});
                continue;
            }
            const int first = part ? b.cut + 1 : 0, last = (part || b.cut < 0 ? kLen - 1 : b.cut) - 1;
            // a corner has broken off
            if (weather > 0 && (lx == first || lx == last) && (ly == 0 || ly == kRowH - 2) && read(W.chance, x, y) < (weather == 1 ? 60 : 110)) {
                c.set(x, y, Ink{kGapRamp, 2, kGap});
                continue;
            }
            int tone = kMidTone + b.tone[part];
            // a split along the grain, from one end of the board: open at the end, a hairline further in
            int split = 0;
            if (weather > 0 && static_cast<int>((age >> 8) % 100) < (weather == 1 ? 18 : 40)) {
                const int at_row = S.pick(1, 1, 2) + static_cast<int>((age >> 16) % S.pick(1, 3, 3));
                const int len = std::min(S.px(5) + static_cast<int>((age >> 24) % S.px(9)), last - first - 2);
                const int from_end = ((age >> 20) & 1) ? last - lx : lx - first;
                if (ly == at_row && from_end < len) split = from_end < 3 ? 3 : 2;
            }
            // the face: lit along the top and the left end, shaded along the bottom and the right end
            if (split) tone -= split;
            else if (ly == 0 || (lx == first && ly < kRowH - 2)) tone += lit_edge;
            else if (ly == kRowH - 2 || lx == last) tone += dark_edge;
            else if (b.knot_x >= 0 && lx >= b.knot_x && lx < b.knot_x + S.pick(3, 3, 4) && ly >= b.knot_y - 1 && ly <= b.knot_y + 1) {
                // a knot: a dark eye with a ring around it
                static const char* kKnot[3] = {".dd.", "dkkd", ".dd."};
                static const char* kKnot24[3] = {".d.", "dkd", ".d."};
                const char ch = (S.T < 32 ? kKnot24 : kKnot)[ly - b.knot_y + 1][lx - b.knot_x];
                tone -= ch == 'k' ? 3 : (ch == 'd' ? 1 : 0);
            } else if (b.grain.get(lx, ly - 1) != 0) {
                tone -= 1;
            } else if (S.small() ? (lx == first + 1 || lx == last - 1) && ly == 1 : (lx == first + 2 || lx == last - 2) && (ly == 2 || ly == kRowH - 4)) {
                tone -= 3;  // nails
            }
            if (weather > 0) {
                if (read(W.stain, x, y) != 0 && ly > 0 && !split) --tone;  // damp wood
                if (moss(x - 1, y) || moss(x, y - 1)) --tone;              // in the shadow of the moss
            }
            c.set(x, y, Ink{ramp, static_cast<uint8_t>(std::clamp(tone, 0, kTones - 1)), kBoard});
        }
    // The moss, on top of what it grows on.
    const Cover covered{where.cover, L.wrap()};
    if (weather > 0)
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!moss(x, y) || !covered(x, y)) continue;  // (a detail shows wherever it is drawn: only on the floor, then)
                const bool lit = !moss(x - 1, y) || !moss(x, y - 1), dark = !moss(x + 1, y) || !moss(x, y + 1);
                const bool gap = c.get(x, y).kind == kGap;
                c.set(x, y, Ink{kMoss, moss_tone(lit, dark, gap, gap, read(green, x, y) == 2, read(W.speckle, x, y)), kCrisp});
            }
    return c;
}

// ============================================================= the list ==

const std::vector<Material>& materials() {
    static const std::vector<Material> all = {
        {"grass", grass_inks, draw_grass, nullptr, 1, 1},   {"dirt", dirt_inks, draw_dirt, nullptr, 1, 1},
        {"sand", sand_inks, draw_sand, nullptr, 1, 1},      {"water", water_inks, draw_water, nullptr, water::kWave, water::kWave / 2, false, kWaterFrames},
        {"cobble", cobble_inks, draw_cobble, cobble_pieces, 1, 1},
        {"planks", planks_inks, draw_planks, nullptr, planks::kLen, 4 * planks::kRowH},
        {"cracked", cracked_inks, draw_cracked, nullptr, 1, 1},
        {"lava", lava_inks, draw_lava, nullptr, 32, 32, false, kLavaFrames},
        {"thatch", thatch_inks, draw_thatch, nullptr, 32, 32},
        {"carpet", carpet_inks, draw_carpet, nullptr, 32, 32, false, 1, kCarpetDesigns, carpet_design},
        {"forest", forest_inks, draw_forest, nullptr, 1, 1},
        {"hedge", hedge_inks, draw_hedge, nullptr, 1, 1},
        {"mosaic", mosaic_inks, draw_mosaic, nullptr, 32, 32, false, 1, kMosaicDesigns, mosaic_design},
        {"glazed", glazed_inks, draw_glazed, nullptr, 32, 32, false, 1, kGlazedDesigns, glazed_design},
        {"shingles", shingles_inks, draw_shingles, nullptr, 32, 32, false, 1, kShingleDesigns, shingles_design},
        {"ashlar", ashlar_inks, draw_ashlar, nullptr, 32, 32, false, 1, kAshlarDesigns, ashlar_design},
        {"framed", framed_inks, draw_framed, nullptr, 32, 32},
        {"snow", snow_inks, draw_snow, nullptr, 1, 1},
        {"ice", ice_inks, draw_ice, nullptr, 1, 1},
        {"concrete", concrete_inks, draw_concrete, nullptr, 32, 32},
        {"tread", tread_inks, draw_tread, nullptr, 32, 32},
        {"grating", grating_inks, draw_grating, nullptr, 32, 32},
        {"tin", tin_inks, draw_tin, nullptr, 32, 32, false, 1, kTinDesigns, tin_design},
        {"iron", iron_inks, draw_iron, nullptr, 32, 32, false, 1, kIronDesigns, iron_design},
        {"copper", copper_inks, draw_copper, nullptr, 32, 32, false, 1, kCopperDesigns, copper_design},
        {"hull", hull_inks, draw_hull, nullptr, 32, 32, false, 1, kHullDesigns, hull_design},
        {"deck", deck_inks, draw_deck, nullptr, 32, 32, false, kDeckFrames},
        {"air", air_inks, draw_air, nullptr, 1, 1, true},
        {"soil", soil_inks, draw_soil, nullptr, 1, 1},
        {"deep", deep_inks, draw_deep, nullptr, 1, 1},
        {"rock", rock_inks, draw_rock, rock_pieces, 1, 1},
        {"brick", brick_inks, draw_brick, nullptr, 32, 32},  // two bricks, four courses: where a brick may be missing
        {"wall", wall_inks, draw_wall, nullptr, 32, 32},
        {"cavern", cavern_inks, draw_cavern, rock_pieces, 1, 1},
        {"platform", platform_inks, draw_platform, nullptr, 32, 32, true},
    };
    return all;
}

const Material* find_material(std::string_view name) {
    for (const Material& m : materials())
        if (name == m.name) return &m;
    return nullptr;
}

}  // namespace spritegen::tiles
