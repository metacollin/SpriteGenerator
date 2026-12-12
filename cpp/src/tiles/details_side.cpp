// Tile generator: the things of the detail layer in side view (see
// details.hpp). What stands on a floor has its foot on the topmost pixel of
// the ground and is rooted a pixel or two below it; what hangs from a ceiling
// has its foot on the lowest pixel of the ground above it.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "details_internal.hpp"
#include "spritegen/detmath.hpp"

namespace spritegen::tiles::detail {

namespace {

int rounded(double v) { return static_cast<int>(v < 0 ? v - 0.5 : v + 0.5); }

// How far down into the ground a thing that stands is rooted, or up into
// the ceiling one that hangs: rows below (above) its foot. (The turf of
// smaller tiles is shallower.)
int sunk(const Scale& S) { return S.small() ? 1 : 2; }

// ----------------------------------------------------------------- tuft --
//
// A tuft of tall grass: dark blades at the back, the body of the tuft before
// them, and short ones in the light in front. The blades fan out and are two
// pixels thick toward the ground (one, on small tiles); some of the tall ones
// carry seed.
Sprite tuft(const Scale& S, FeatureRng r, int a, int height, bool seeds) {
    const int W = 2 * (a + 6) + 1, H = height + 5;
    const bool small = S.small();
    Sprite s(W, H);
    const int fx = W / 2, fy = H - 3;
    struct Row {
        double share;  // of the tuft's height
        int count;
        uint8_t ramp;
        int tone;      // of the lower half of a blade
        int thick;     // of 8: how far up a blade is two pixels thick
    };
    const Row rows[] = {
        {1.0, a + a / 2 + 1, kCool, 3, small ? 0 : 4},
        {0.72, a + 1, kGrass, 4, small ? 0 : 2},
        {0.44, (a + 1) * 2 / 3, kSunlit, 5, 0},
    };
    for (int row = 0; row < 3; ++row) {
        const Row& rw = rows[row];
        for (int i = 0; i < rw.count; ++i) {
            FeatureRng ri = r.fork(static_cast<uint64_t>(row * 100 + i));
            const double u = std::clamp((2.0 * i + 1.0) / rw.count - 1.0 + ri.range(-0.18, 0.18), -1.0, 1.0);
            const double tall = ri.range(0.76, 1.0);
            const int len = std::max(small ? 2 : 3, rounded(height * rw.share * (1.0 - 0.40 * u * u) * tall));
            const double fan = S.d(ri.range(1.5, 4.4));
            const double lean = u * fan + S.d(ri.range(-0.7, 0.7));
            const bool lit = lean < -0.2;
            const bool head = seeds && row == 0 && i % 3 == 1 && ri.chance(0.75) && 3 * len >= 2 * height;  // (never two side by side)
            const int x0 = rounded(u * a);
            for (int k = -sunk(S); k <= len; ++k) {  // (a pixel or two of it stand in the turf)
                const int kk = std::max(k, 0);
                const int x = fx + x0 + rounded(lean * kk * kk / (len * len)), y = fy - k;
                int tone = rw.tone + (2 * kk > len ? 1 : 0) + (lit && 3 * kk > len ? 1 : 0);
                if (k == len) ++tone;
                if (k < 1) tone = rw.tone - 1;
                s.put(x, y, Ink{rw.ramp, static_cast<uint8_t>(std::clamp(tone, 2, 8)), kCrisp});
                if (k >= 0 && 8 * k < rw.thick * len) s.put(x + (u < 0 ? 1 : -1), y, Ink{rw.ramp, static_cast<uint8_t>(std::clamp(tone - 1, 2, 8)), kCrisp});
                if (head && k >= len - (small ? 1 : 2)) s.put(x, y, Ink{kStraw, static_cast<uint8_t>(k == len ? 7 : (k == len - 1 ? 6 : 5)), kCrisp});
            }
        }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// -------------------------------------------------------------- flowers --
//
// Flowers on their stems, a few of one species together. Letters: a a petal
// in the light, b a petal, c a petal in shade, y the heart, k a dark heart.
// `stem`: the column of the lowest row that the stem meets.
struct Head {
    int w, h, stem;
    const char* rows[6];
};
// three of each: in full flower, a smaller one, a bud
const Head kDaisy[] = {{4, 4, 1, {".aa.", "ayya", "byyc", ".cc."}}, {3, 3, 1, {".a.", "aya", ".c."}}, {1, 2, 0, {"a", "c"}}};
const Head kTulip[] = {{3, 4, 1, {"a.b", "abc", "abc", ".c."}}, {3, 3, 1, {"a.b", "abc", ".c."}}, {1, 2, 0, {"b", "c"}}};
const Head kPoppy[] = {{4, 4, 1, {".ab.", "akkb", "bkkc", ".cc."}}, {3, 3, 1, {".a.", "bkb", ".c."}}, {2, 2, 0, {"ab", "bc"}}};
const Head kSpike[] = {{2, 6, 0, {"a.", "ab", "ab", "bc", "bc", "c."}}, {1, 4, 0, {"a", "b", "a", "c"}}, {1, 2, 0, {"a", "c"}}};
const Head kCup[] = {{3, 3, 1, {"aab", "abc", ".c."}}, {2, 2, 0, {"ab", "bc"}}, {1, 1, 0, {"b"}}};
struct Species {
    const Head* heads;
    uint8_t ramp;
    int tall;  // how high its stems grow, at most
};
const Species kSpecies[] = {{kDaisy, kWhite, 9}, {kTulip, kPink, 10}, {kPoppy, kRed, 11}, {kSpike, kViolet, 9}, {kCup, kYellow, 7}, {kDaisy, kPink, 9}, {kTulip, kRed, 10}, {kSpike, kPink, 9}};
const int kSpeciesCount = static_cast<int>(sizeof kSpecies / sizeof kSpecies[0]);
// On tiles of 16 pixels every species flowers in these: a head, a smaller one, a bud.
const Head kTiny[] = {{2, 2, 0, {"ab", "bc"}}, {1, 2, 0, {"a", "c"}}, {1, 1, 0, {"b"}}};

void head(Sprite& s, const Head& h, uint8_t ramp, int x, int y, bool flip) {
    // (x, y): the top of the stem; the head's lowest row lies on it
    for (int j = 0; j < h.h; ++j)
        for (int i = 0; i < h.w; ++i) {
            const char ch = h.rows[j][i];
            const int px = x + (flip ? h.stem - i : i - h.stem), py = y - (h.h - 1 - j);
            switch (ch) {
                case 'a': s.put(px, py, Ink{ramp, 7, kCrisp}); break;
                case 'b': s.put(px, py, Ink{ramp, 5, kCrisp}); break;
                case 'c': s.put(px, py, Ink{ramp, 3, kCrisp}); break;
                case 'y': s.put(px, py, Ink{kYellow, 5, kCrisp}); break;
                case 'k': s.put(px, py, Ink{kCool, 1, kCrisp}); break;
                default: break;
            }
        }
}

Sprite flowers(const Scale& S, FeatureRng r, int stems, int species) {
    const Species& sp = kSpecies[species];
    const int a = S.px(2 * stems + 1);
    const int W = 2 * a + 13, H = sp.tall + 12;
    Sprite s(W, H);
    const int fx = W / 2, fy = H - 3;
    // leaves at the foot: short blades, fanned out (fewer on small tiles, where
    // a blade is as thick as it is anywhere)
    for (int i = 0; i < stems + (S.small() ? 1 : 3); ++i) {
        FeatureRng ri = r.fork(500 + static_cast<uint64_t>(i));
        const int x0 = ri.below(2 * a + 1) - a;
        const int len = S.px(2) + ri.below(S.px(3));
        const int lean = x0 < 0 ? -1 : 1;
        for (int k = -sunk(S); k <= len; ++k) {
            const int x = fx + x0 + (k >= len - 1 ? lean : 0) + (k == len && len >= 4 ? lean : 0);
            s.put(x, fy - k, Ink{static_cast<uint8_t>(lean < 0 ? kGrass : kCool), static_cast<uint8_t>(k < 1 ? 3 : (lean < 0 ? 5 : 4)), kCrisp});
        }
    }
    // the stems, each a few pixels from the next, the tallest near the middle
    std::vector<int> at;
    for (int i = 0; i < stems; ++i) at.push_back(-a + 1 + (2 * a - 2) * (2 * i + 1) / (2 * stems));
    for (int i = 0; i < stems; ++i) {
        FeatureRng ri = r.fork(1000 + static_cast<uint64_t>(i));
        const int x0 = at[static_cast<std::size_t>(i)] + ri.below(3) - 1;
        const double middle = 1.0 - 0.30 * (x0 < 0 ? -x0 : x0) / std::max(1, a);
        const int len = std::max(S.px(4), rounded(S.d(sp.tall) * middle * ri.range(0.62, 1.0)));
        const int bend = (ri.below(5) - 2) * S.T / 32;  // where its top stands, from its foot
        const int size = ri.below(10);
        // (smaller tiles: the smaller heads of the species, or the tiny ones)
        const int which = len < S.px(5) || size >= 8 ? 2 : (size >= 4 ? 1 : 0);
        const Head& h = S.small() ? kTiny[which] : sp.heads[S.T < 32 ? std::min(2, which + 1) : which];
        int x = fx + x0;
        for (int k = -sunk(S); k <= len; ++k) {
            const int kk = std::max(k, 0);
            x = fx + x0 + rounded(bend * static_cast<double>(kk * kk) / (len * len));
            s.put(x, fy - k, Ink{kCool, static_cast<uint8_t>(k < 1 ? 2 : (2 * k > len ? 4 : 3)), kCrisp});
        }
        // a leaf or two on the stem: two pixels that rise outward (one, on small tiles)
        const int leaves = len >= S.px(7) ? 2 : 1;
        for (int l = 0; l < leaves; ++l) {
            const int k = S.px(2) + l * S.px(2) + ri.fork(static_cast<uint64_t>(10 + l)).below(2);
            if (k >= len - 1) continue;
            const int dir = (i + l) % 2 == 0 ? -1 : 1;
            const int sx = fx + x0 + rounded(bend * static_cast<double>(k * k) / (len * len));
            s.put(sx + dir, fy - k - 1, Ink{static_cast<uint8_t>(dir < 0 ? kSunlit : kGrass), static_cast<uint8_t>(dir < 0 ? 6 : 4), kCrisp});
            if (!S.small()) s.put(sx + 2 * dir, fy - k - 2, Ink{static_cast<uint8_t>(dir < 0 ? kSunlit : kGrass), static_cast<uint8_t>(dir < 0 ? 7 : 5), kCrisp});
        }
        head(s, h, sp.ramp, x, fy - len - 1, ri.chance(0.5));
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ------------------------------------------------------------ toadstools --
//
// Caps on stalks, a few together: a dome lit from the top left, its rim dark,
// the gills under it in shade; the red ones with white dots.
void toadstool(const Scale& S, Sprite& s, FeatureRng r, int x, int y, int w, int stalk, uint8_t ramp) {
    // (x, y): where the stalk stands, on the ground line
    const int h = w <= 3 ? 2 : (w <= 5 ? 3 : (w <= 7 ? 4 : 5)), x0 = x - w / 2, y0 = y - stalk - h + 1;
    Grid top(w, h);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const double u = (i + 0.5 - w * 0.5) / (w * 0.5), v = (h - (j + 0.5)) / h;  // v: 1 at the top of the dome
            top.at(i, j) = u * u + v * v <= 1.06 ? 1 : 0;
        }
    const bool stout = w >= 6;
    for (int k = -sunk(S); k < stalk; ++k) {
        s.put(x, y - k, Ink{kWhite, static_cast<uint8_t>(k < 1 ? 3 : (stout ? 6 : 5)), kBody});
        if (stout) s.put(x + 1, y - k, Ink{kWhite, static_cast<uint8_t>(k < 1 ? 2 : 3), kBody});
    }
    // the gills: a dark row under the rim, narrower than the cap
    if (w >= 5)
        for (int i = 1; i < w - 1; ++i)
            if (!s.solid(x0 + i, y0 + h)) s.put(x0 + i, y0 + h, Ink{kWhite, 2, kBody});
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            if (!top.at(i, j)) continue;
            int tone = 5;
            const bool left = !top.open(i - 1, j), up = !top.open(i, j - 1), right = !top.open(i + 1, j);
            if (left && up) tone = 7;
            else if (left || up) tone = 6;
            else if (right) tone = 4;
            if (j == h - 1) tone = right ? 2 : 3;
            else if (2 * i >= w + 1 && j >= h / 2) tone = std::min(tone, 4);
            s.put(x0 + i, y0 + j, Ink{ramp, static_cast<uint8_t>(tone), kTop});
        }
    if (ramp == kCapRed && w >= 4) {
        // white dots, never two on a level: side by side they would look out of the cap like eyes
        const int first = r.below(2);
        s.put(x0 + 1 + first, y0 + (h > 2 ? 1 : 0), Ink{kWhite, 7, kCrisp});
        if (w >= 6) s.put(x0 + w - 2 - first, y0 + 2, Ink{kWhite, 6, kCrisp});
        if (w >= 8) s.put(x0 + w / 2, y0, Ink{kWhite, 7, kCrisp});
    } else if (ramp != kCapRed && w >= 5) {
        s.put(x0 + 1, y0 + 1, Ink{ramp, 8, kTop});  // a glint
    }
}

Sprite toadstools(const Scale& S, FeatureRng r, int count, int size, uint8_t ramp) {
    Sprite s(12 * count + 12, size + 14);
    const int fx = s.w() / 2, fy = s.h() - 3;
    int x = fx - (count - 1) * (size / 2 + 1);
    for (int i = 0; i < count; ++i) {
        FeatureRng ri = r.fork(static_cast<uint64_t>(i));
        const bool chief = i == count / 2;
        const int w = chief ? size : std::max(3, size - S.px(2) - ri.below(S.px(3)));
        const int stalk = chief ? S.px(2) + size / 3 : 1 + ri.below(2);
        toadstool(S, s, ri.fork(1), x + w / 2, fy, w, stalk, ramp);
        x += w + 1 + ri.below(2);
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ---------------------------------------------------------------- stone --
//
// A stone that lies on the ground: the upper part of a lump, in three
// facets: the one that faces up and left, in the light; the middle; and the
// one that faces right and down, in shade. Some carry a cap of moss; on
// turf, blades of grass stand before it.
Sprite stone(const Scale& S, FeatureRng r, int w, int h, uint8_t ramp, bool in_grass, bool mossy) {
    const int mx = 3, my = 3;
    Sprite s(w + 2 * mx, h + my + 4);
    const Grid whole = lump(w, 2 * h - h / 3, r.fork(1), w >= 9 ? 3 : 2);
    const auto rock = [&](int x, int y) { return y - my < h && whole.open(x - mx, y - my) != 0; };
    FeatureRng rr = r.fork(2);
    const double lit = rr.range(0.22, 0.42), dark = rr.range(-0.20, 0.02);
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (!rock(x, y)) continue;
            const double u = (x - mx + 0.5 - w * 0.5) / (w * 0.5), v = (y - my + 0.5 - h) / h;  // v: -1 at its top, 0 on the ground
            const double toward = -0.50 * u - 0.86 * (v + 0.42) * 1.6;  // how far it faces the light
            const bool left = !rock(x - 1, y), up = !rock(x, y - 1), right = !rock(x + 1, y);
            int tone = toward > lit ? 6 : (toward > dark ? 5 : 4);
            if (up && left) tone = 8;
            else if ((up || left) && tone >= 5) tone = 7;
            else if (right) tone = 3;
            if (y - my == h - 1) tone = std::min(tone, right || 2 * (x - mx) > w ? 2 : 3);  // where it meets the ground
            s.put(x, y, Ink{ramp, static_cast<uint8_t>(tone), kBody});
        }
    // a crack down from its top
    if (w >= 9) {
        FeatureRng rc = r.fork(3);
        int x = mx + 2 + rc.below(w - 4), y = my;
        while (y < s.h() && !rock(x, y)) ++y;
        const int len = 2 + rc.below(3);
        for (int k = 1; k <= len && rock(x, y + k + 1) && rock(x + 1, y + k) && rock(x - 1, y + k); ++k) {
            s.put(x, y + k, Ink{ramp, static_cast<uint8_t>(std::max(2, s.get(x, y + k).tone - 2)), kBody});
            const int turn_to = rc.fork(static_cast<uint64_t>(k)).below(5);  // mostly straight down
            if (turn_to < 2) x += turn_to == 0 ? -1 : 1;
        }
    }
    if (mossy) {
        // moss along the top, from its left shoulder past where the stone is highest
        FeatureRng rm = r.fork(4);
        const int from = mx + rm.below(std::max(1, w / 3)), to = mx + w * (55 + rm.below(35)) / 100;
        for (int x = from; x <= to; ++x) {
            int y = 0;
            while (y < s.h() && !rock(x, y)) ++y;
            if (y >= s.h()) continue;
            // (a row thinner on small stones)
            const int thick = 1 + ((x * 5 + w) % 3 != 0 ? 1 : 0) + (!S.small() && x > from + 1 && x < to - 1 && (x * 7) % 4 == 0 ? 1 : 0);
            for (int k = 0; k < thick && rock(x, y + k) && y + k - my < h - 1; ++k) s.put(x, y + k, Ink{kMoss, static_cast<uint8_t>(k == 0 ? (x == from ? 8 : 7) : (k == thick - 1 ? 4 : 6)), kCrisp});
        }
    }
    if (in_grass) {
        FeatureRng rb = r.fork(5);
        int last = -9;
        for (int i = 0; i < 2 + w / 3; ++i) {
            FeatureRng ri = rb.fork(static_cast<uint64_t>(i));
            const int x = mx - 1 + ri.below(w + 2);
            if (std::abs(x - last) < 2) continue;
            last = x;
            const int len = 1 + ri.below(S.small() ? 2 : 3);
            const bool sunny = ri.chance(0.6);
            const int lean = ri.below(3) - 1;
            for (int k = -1; k <= len; ++k) {
                Ink ink = sunny ? Ink{kSunlit, static_cast<uint8_t>(k == len ? 7 : 6), kCrisp} : Ink{kCool, 4, kCrisp};
                if (k < 1) ink = Ink{kCool, 3, kCrisp};
                s.put(x + (k == len ? lean : 0), my + h - 1 - k, ink);
            }
        }
    }
    s.foot_x = mx + w / 2;
    s.foot_y = my + h - 2;  // (its lowest row lies in the ground)
    return s;
}

// ----------------------------------------------------------------- vine --
//
// Vines that hang from a ceiling: thin stems that sway, with a leaf to the
// left and to the right by turns, and young growth at the tip. Some flower.
Sprite vine(const Scale& S, FeatureRng r, int strands, int length, bool flowering) {
    const int W = 4 * strands + 14, H = length + 8;
    Sprite s(W, H);
    const int fx = W / 2, fy = 3;
    const bool small = S.small();
    const int step = 3;  // a leaf every so many rows, on either side by turns
    for (int i = 0; i < strands; ++i) {
        FeatureRng ri = r.fork(static_cast<uint64_t>(i));
        const int x0 = fx + (2 * i - (strands - 1)) * 2 + ri.below(2);
        const int len = i == strands / 2 ? length : std::max(S.px(5), rounded(length * ri.range(0.35, 0.85)));
        const double amp = S.d(ri.range(0.8, 2.2));
        const double period = S.d(ri.range(11.0, 19.0));
        const double phase = ri.uniform();
        const uint8_t bloom = ri.chance(0.5) ? kPink : kWhite;
        const int first = S.px(2) + ri.below(S.px(3));
        const bool back = strands > 1 && i % 2 == 1;  // every other strand hangs behind: darker
        int side = ri.chance(0.5) ? 1 : -1;
        for (int k = -sunk(S) - 1; k <= len; ++k) {  // (it comes out of the ceiling)
            const int kk = std::max(k, 0);
            const double sway = amp * (detmath::sin_turns(kk / period + phase) - detmath::sin_turns(phase));
            const int x = x0 + rounded(sway * std::min(1.0, kk / S.d(6.0))), y = fy + k;
            const bool young = k > len - S.px(3);
            s.put(x, y, young ? Ink{kSunlit, static_cast<uint8_t>(k == len ? 7 : 6), kCrisp} : Ink{kCool, static_cast<uint8_t>(back ? 2 : 3), kCrisp});
            if (k < first || (k - first) % step != 0 || k > len - 1) continue;
            // a leaf: it leaves the stem sideways and droops (on small tiles a
            // pixel out, and the pixel under it)
            const bool lit = side < 0 && !back;
            const uint8_t ramp = lit ? kSunlit : (back ? kCool : kGrass);
            if (flowering && !back && ((k - first) / step) % 4 == 2) {
                s.put(x + side, y, Ink{bloom, 7, kCrisp});
                s.put(x + side, y + 1, Ink{bloom, 4, kCrisp});
            } else if (small) {
                s.put(x + side, y, Ink{ramp, static_cast<uint8_t>(lit ? 7 : (back ? 4 : 5)), kCrisp});
                if (!back) s.put(x + side, y + 1, Ink{ramp, static_cast<uint8_t>(lit ? 5 : 3), kCrisp});
            } else {
                s.put(x + side, y, Ink{ramp, static_cast<uint8_t>(lit ? 6 : (back ? 4 : 5)), kCrisp});
                s.put(x + 2 * side, y, Ink{ramp, static_cast<uint8_t>(lit ? 7 : (back ? 4 : 5)), kCrisp});
                s.put(x + 2 * side, y + 1, Ink{ramp, static_cast<uint8_t>(lit ? 5 : (back ? 3 : 4)), kCrisp});
                if (len - k > S.px(8) && !back) s.put(x + side, y + 1, Ink{ramp, static_cast<uint8_t>(lit ? 5 : 3), kCrisp});
            }
            side = -side;
        }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ---------------------------------------------------------------- roots --
//
// Roots that have grown out of a ceiling of earth: thick and lit along the
// left where they leave it, then thin and crooked, with side roots that run
// down and outward.
Sprite roots(const Scale& S, FeatureRng r, int count, int length) {
    const int W = 6 * count + 18, H = length + 8;
    Sprite s(W, H);
    const int fx = W / 2, fy = 3;
    for (int i = 0; i < count; ++i) {
        FeatureRng ri = r.fork(static_cast<uint64_t>(i));
        const bool chief = i == count / 2;
        const int len = chief ? length : std::max(S.px(4), rounded(length * ri.range(0.3, 0.75)));
        int x = fx + (2 * i - (count - 1)) * S.px(3) + ri.below(3) - 1;
        int drift = ri.below(3) - 1;
        for (int k = -sunk(S) - 1; k <= len; ++k) {  // (it comes out of the ceiling)
            FeatureRng rk = ri.fork(100 + static_cast<uint64_t>(k + 3));
            if (k > 0 && k % 2 == 0 && rk.chance(0.6)) {
                const bool along = rk.chance(0.7);
                const int other = rk.below(3) - 1;
                x += drift != 0 && along ? drift : other;
            }
            // (a pixel thick on small tiles)
            const bool thick = !S.small() && 2 * k < len && len >= S.px(7), stout = !S.small() && chief && 5 * k < len && len >= S.px(12);
            if (stout) s.put(x - 1, fy + k, Ink{kRoot, 6, kCrisp});
            s.put(x, fy + k, Ink{kRoot, static_cast<uint8_t>(thick && !stout ? 6 : (k >= len - 1 ? 4 : 5)), kCrisp});
            if (thick) s.put(x + 1, fy + k, Ink{kRoot, 3, kCrisp});
            // a side root: down and outward, thinner toward its end
            if (k >= 1 && k < len - 2 && k % 4 == 1 && rk.chance(0.7)) {
                const int dir = (k / 4 + i) % 2 == 0 ? -1 : 1;
                const int reach = S.px(2) + rk.below(S.px(4));
                for (int t = 1; t <= reach; ++t)
                    s.put(x + dir * t + (thick && dir > 0 ? 1 : (stout && dir < 0 ? -1 : 0)), fy + k + t - t / 3, Ink{kRoot, static_cast<uint8_t>(t == reach ? 3 : 4), kCrisp});
            }
            if (k == len / 2) drift = rk.below(3) - 1;
        }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// --------------------------------------------------------- hanging moss --
//
// Moss that hangs from the underside of a ledge: a fringe, each column of it
// as long as it likes, lit along the left of every strand, with threads that
// hang on below. It is narrow, and stands side by side with others to follow
// a ceiling that is not level.
Sprite hanging_moss(const Scale& S, FeatureRng r, int width, int depth) {
    const int mx = 3;
    Sprite s(width + 2 * mx, depth + 12);
    const int fy = 3;
    // how far it hangs in every column, and how far up it clings to the ledge
    std::vector<int> len(static_cast<std::size_t>(width), 0), top(static_cast<std::size_t>(width), 0);
    int at = 0;
    while (at < width) {
        FeatureRng rs = r.fork(static_cast<uint64_t>(at));
        const int run = 1 + rs.below(3);  // a strand: columns that hang alike
        const int hang = std::max(1, rounded(depth * rs.range(0.3, 1.0)));
        for (int k = 0; k < run && at < width; ++k, ++at) {
            const bool end = at == 0 || at == width - 1;
            len[static_cast<std::size_t>(at)] = std::max(1, (end ? (hang + 1) / 2 : hang) - (k == 0 || k == run - 1 ? rs.fork(static_cast<uint64_t>(10 + k)).below(2) : 0));
            top[static_cast<std::size_t>(at)] = end ? 1 : sunk(S) + rs.fork(static_cast<uint64_t>(20 + k)).below(2);
        }
    }
    const auto hangs = [&](int x, int y) {
        if (x < mx || x >= mx + width) return false;
        return y > fy - top[static_cast<std::size_t>(x - mx)] && y - fy <= len[static_cast<std::size_t>(x - mx)];
    };
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (!hangs(x, y)) continue;
            int tone = 5;
            if (!hangs(x - 1, y)) tone = !hangs(x, y - 1) ? 8 : 7;
            else if (!hangs(x, y - 1)) tone = 7;
            else if (!hangs(x + 1, y) || !hangs(x, y + 1)) tone = 4;
            else if (!hangs(x - 1, y + 1)) tone = 6;
            if (y <= fy) tone = std::min(tone, 6) - (y == fy ? 1 : 0);  // on the ledge and under it: out of the light
            s.put(x, y, Ink{kMoss, static_cast<uint8_t>(tone), kCrisp});
        }
    // threads: single ones that hang on below the fringe
    for (int x = 0; x < width; ++x) {
        FeatureRng rx = r.fork(200 + static_cast<uint64_t>(x));
        if (!rx.chance(0.34)) continue;
        const int from = len[static_cast<std::size_t>(x)] + 1, more = S.px(2) + rx.below(std::max(S.px(2), depth / 2));
        for (int k = 0; k < more; ++k) s.put(mx + x, fy + from + k, Ink{kMoss, static_cast<uint8_t>(k == more - 1 ? 4 : (k % 2 ? 5 : 6)), kCrisp});
        ++x;  // never two side by side
    }
    s.foot_x = mx + width / 2;
    s.foot_y = fy;
    return s;
}

// ----------------------------------------------- stalactites, stalagmites --
//
// Stone that water has left behind in a cave. A stalactite hangs from the
// roof: wide where it leaves the rock, then a long taper to a point. A
// stalagmite stands under where one drips: a blunt cone. Both are lit along
// their left and in shade on their right, and ringed where they grew in
// spurts. Smaller ones keep the chief one company, and from the tip of some
// stalactites a drop hangs.

// One of them in a sprite. `dir` 1: it hangs down from row `y0`; -1: it
// stands up from it. It is `w` wide at its root and `len` long. `blunt` (0 to
// 1) says how late it thins: at 0 a spike, at 1 a cone. It keeps two pixels
// of width almost to its tip, and has ribs: rows where it is a pixel wider,
// with a line of shade under each. It is the rock's own stone, in the rock's
// tones: three planes, lit on its left, in shade on its right.
void dripstone(const Scale& S, Sprite& s, FeatureRng r, int x0, int y0, int dir, int w, int len, double blunt, uint8_t ramp) {
    const int bend = r.below(3) - 1;  // its tip leans a pixel to one side
    const int first_rib = S.px(3) + r.below(S.px(3));
    const int rib_step = S.px(5) + r.below(S.px(3));
    for (int k = -sunk(S) - 1; k <= len; ++k) {  // (two or three rows of it lie in the rock: that is uneven)
        const double t = std::max(k, 0) / static_cast<double>(std::max(1, len));
        const double thin = (1.0 - t) * std::sqrt(1.0 - t), full = 1.0 - t;
        const bool rib = w >= 7 && k > 2 && k < len - 3 && (k - first_rib) % rib_step == 0;
        const bool under_rib = w >= 7 && k > 3 && k < len - 2 && (k - 1 - first_rib) % rib_step == 0;
        int span = k <= 0 ? w : std::max(k >= len - 1 ? 1 : 2, rounded(w * (blunt * full + (1.0 - blunt) * thin)));
        if (rib && span >= 3) ++span;
        const int left = x0 - span / 2 + (2 * k > len ? bend : 0);
        for (int i = 0; i < span; ++i) {
            int tone;
            if (span == 1) tone = 4;
            else if (span == 2) tone = i == 0 ? 6 : 3;
            else if (i == 0) tone = 6;
            else if (i == span - 1) tone = 3;
            else if (5 * i < 2 * span) tone = 5;
            else tone = 4;
            if (under_rib && i > 0) --tone;
            s.put(left + i, y0 + dir * k, Ink{ramp, static_cast<uint8_t>(tone), kBody});
        }
    }
}

// Where the `i`-th small one stands beside the chief one: by turns left and
// right of it, root against root.
int beside(FeatureRng& r, int i, bool first_left, int fx, int sw, int& reach_left, int& reach_right) {
    const bool to_left = (i % 2 == 0) == first_left;
    const int gap = r.below(2);
    const int x = to_left ? fx - reach_left - sw / 2 - gap : fx + reach_right + sw / 2 + gap;
    (to_left ? reach_left : reach_right) += sw + gap;
    return x;
}

Sprite stalactite(const Scale& S, FeatureRng r, int w, int len, uint8_t ramp, int more, bool drop) {
    const int W = w + 16 + 8 * more, H = len + 12;
    Sprite s(W, H);
    const int fx = W / 2, fy = 4;
    // the small ones first: the chief one hangs before them
    int reach_left = w / 2, reach_right = w - w / 2 - 1;
    for (int i = 0; i < more; ++i) {
        FeatureRng ri = r.fork(10 + static_cast<uint64_t>(i));
        const int sw = std::max(S.px(4), (3 * w + 2) / 5);
        const int slen = std::max(S.px(4), rounded(len * ri.range(0.30, 0.55)));
        const int x = beside(ri, i, true, fx, sw, reach_left, reach_right);
        dripstone(S, s, ri.fork(1), x, fy, 1, sw, slen, 0.75, ramp);
    }
    dripstone(S, s, r.fork(1), fx, fy, 1, w, len, 0.55, ramp);
    if (drop) {
        // (the tip is the lowest pixel of the chief one)
        for (int x = 0; x < W; ++x)
            if (s.solid(x, fy + len)) {
                s.put(x, fy + len + S.px(2), Ink{kGlint, 7, kCrisp});
                break;
            }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

Sprite stalagmite(const Scale& S, FeatureRng r, int w, int len, uint8_t ramp, int more) {
    const int W = w + 16 + 8 * more, H = len + 10;
    Sprite s(W, H);
    const int fx = W / 2, fy = H - 5;
    int reach_left = w / 2, reach_right = w - w / 2 - 1;
    for (int i = 0; i < more; ++i) {
        FeatureRng ri = r.fork(10 + static_cast<uint64_t>(i));
        const int sw = std::max(S.px(4), (3 * w + 2) / 5);
        const int slen = std::max(S.px(3), rounded(len * ri.range(0.30, 0.55)));
        const int x = beside(ri, i, false, fx, sw, reach_left, reach_right);
        dripstone(S, s, ri.fork(1), x, fy, -1, sw, slen, 0.9, ramp);
    }
    dripstone(S, s, r.fork(1), fx, fy, -1, w, len, 0.85, ramp);
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

}  // namespace

const std::vector<KindRule>& kinds_side() {
    static const std::vector<KindRule> rules = {
        // name, on, (inside_min, inside_max: not used), per_mille, drift, drift_low, order, hangs, (thick: not used), sky
        {"tuft", "soil", 0, 0, 600, 1, 600, 4, 0},
        {"flowers", "soil", 0, 0, 380, 3, 660, 6, 0},
        {"toadstools", "soil deep rock", 0, 0, 240, 8, 720, 2, 0},
        {"stone", "soil deep", 0, 0, 160, 0, 680, 5, 0},
        // ceilings are short: what hangs from them does so everywhere alike
        {"vine", "soil deep", 0, 0, 300, -1, 0, 7, 1},
        {"roots", "soil deep", 0, 0, 300, -1, 0, 3, 1},
        {"hanging moss", "rock brick", 0, 0, 340, -1, 0, 5, 1},
        {"creeper", "soil", 0, 0, 600, -1, 0, 8, 2},
        // dripstone: in the parts of a cave where the water comes through
        {"stalactite", "rock", 0, 0, 520, 14, 380, 6, 1},
        {"stalagmite", "rock", 0, 0, 420, 14, 380, 9, 0},
        // trees: where there is level ground for the foot and the open sky above (last in the table, as top-down)
        {"tree", "soil", 0, 0, 340, 9, 520, 13, 0, "", true},
        {"pine", "soil", 0, 0, 90, 10, 680, 13, 0, "", true},
        {"bare tree", "soil deep", 0, 0, 30, 11, 780, 13, 0, "", true},
        {"bush", "soil", 0, 0, 160, 12, 660, 10, 0},
    };
    return rules;
}

void make_side(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S) {
    const FeatureRng base(seed, salt("details_side"));  // (the tint gives the colours only)
    const uint8_t bare = dress_bit(kBare), grassy = dress_bit(kInGrass);
    // (Sizes are those of 32-pixel tiles, scaled to the tiles in hand.)
    const auto px = [&](int v) { return S.px(v); };
    for (int i = 0; i < 9; ++i) {
        FeatureRng r = base.fork(100 + static_cast<uint64_t>(i));
        const int a = px(3) + r.below(px(4));
        const int height = px(8) + r.below(px(8));
        add(S, out, tuft(S, r.fork(1), a, height, i % 3 == 2), inks, tint, "tuft", kTuft, grassy, a / 2 + 1, false);
    }
    for (int i = 0; i < 12; ++i) {
        FeatureRng r = base.fork(200 + static_cast<uint64_t>(i));
        const int stems = 1 + r.below(4);
        add(S, out, flowers(S, r.fork(1), stems, i % kSpeciesCount), inks, tint, "flowers", kSideFlowers, grassy, px(2 * stems + 1), false);
    }
    static const uint8_t kCaps[] = {kCapRed, kCattail, kViolet};
    for (int i = 0; i < 9; ++i) {
        FeatureRng r = base.fork(300 + static_cast<uint64_t>(i));
        // (On small tiles a cap is three pixels wide at the least: no smaller
        // one reads as a cap. A cluster there has one fewer.)
        const int many = 1 + r.below(3), count = S.small() ? std::max(1, many - 1) : many;
        const int size = std::max(3, px(4 + r.below(6)));
        const uint8_t ramp = kCaps[i % 3];
        // the violet ones grow on bare earth and rock, the others in the turf
        add(S, out, toadstools(S, r.fork(1), count, size, ramp), inks, tint, "toadstools", kToadstools, ramp == kViolet ? bare : grassy, px(2) + count * (size / 2 + 1), false);
    }
    static const uint8_t kStones[] = {kStoneCool, kStoneWarm, kStoneSlate};
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(400 + static_cast<uint64_t>(i));
        // (a stone of four pixels by three at the least: a smaller one is a line)
        const int w = S.pick(4, 5, 6) + r.below(px(12));
        const int h = std::max(S.pick(3, 3, 4), w * (50 + r.below(25)) / 100);
        const bool mossy = r.chance(0.5);
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, stone(S, r.fork(1), w, h, kStones[i % 3], in_grass != 0, mossy), inks, tint, "stone", kSideStone, in_grass ? grassy : bare, w / 2 + 1, false);
    }
    for (int i = 0; i < 10; ++i) {
        FeatureRng r = base.fork(500 + static_cast<uint64_t>(i));
        const int strands = 1 + r.below(3);
        const int length = px(10) + r.below(px(30));
        add(S, out, vine(S, r.fork(1), strands, length, i % 3 == 1), inks, tint, "vine", kVine, bare, px(2 * strands + 1), false);
    }
    // creepers: vines that hang over an edge, a strand or two
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(800 + static_cast<uint64_t>(i));
        const int strands = 1 + r.below(2);
        const int length = px(14) + r.below(px(34));
        add(S, out, vine(S, r.fork(1), strands, length, i % 3 == 0), inks, tint, "creeper", kCreeper, bare, px(2), false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(600 + static_cast<uint64_t>(i));
        const int count = 1 + r.below(3);
        const int length = px(7) + r.below(px(16));
        add(S, out, roots(S, r.fork(1), count, length), inks, tint, "roots", kRoots, bare, px(2 * count + 1), false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(700 + static_cast<uint64_t>(i));
        const int width = px(4) + r.below(px(6));
        const int depth = px(3) + r.below(px(8));
        add(S, out, hanging_moss(S, r.fork(1), width, depth), inks, tint, "hanging moss", kHangingMoss, bare, std::max(1, width / 2), false);
    }
    // (the mass of the rock is grey: so is most of what hangs from it)
    static const uint8_t kDrip[] = {kStoneCool, kStoneSlate, kStoneCool};
    for (int i = 0; i < 10; ++i) {
        FeatureRng r = base.fork(900 + static_cast<uint64_t>(i));
        const bool big = i >= 6;
        const int w = big ? px(10) + r.below(px(5)) : px(6) + r.below(px(3));
        const int len = big ? px(22) + r.below(px(15)) : px(10) + r.below(px(9));
        const int more = r.below(3);
        add(S, out, stalactite(S, r.fork(1), w, len, kDrip[i % 3], more, i % 3 == 1), inks, tint, "stalactite", kStalactite, bare, w / 2 + 1 + (more ? w / 3 : 0), false);
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(1000 + static_cast<uint64_t>(i));
        const bool big = i >= 4;
        const int w = big ? px(12) + r.below(px(5)) : px(7) + r.below(px(3));
        const int len = big ? px(14) + r.below(px(9)) : px(7) + r.below(px(5));
        const int more = r.below(3);
        add(S, out, stalagmite(S, r.fork(1), w, len, kDrip[i % 3], more), inks, tint, "stalagmite", kStalagmite, bare, w / 2 + 1 + (more ? w / 3 : 0), false);
    }
    make_trees_side(out, inks, tint, base, S);
}

}  // namespace spritegen::tiles::detail
