// Tile generator: the things of the detail layer in top-down view (see
// details.hpp).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "details_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles::detail {

namespace {

// Blades as the grass itself draws them.
const Ink kBladeLit{kSunlit, 7, kCrisp}, kBladeTip{kSunlit, 8, kCrisp}, kBladeDark{kCool, 3, kCrisp}, kBladeRoot{kCool, 2, kCrisp};

int rounded(double v) { return static_cast<int>(v < 0 ? v - 0.5 : v + 0.5); }

// The lowest pixel of the thing in a column; -1 if the column is empty.
int lowest(const Sprite& s, int x) {
    for (int y = s.h() - 1; y >= 0; --y)
        if (s.solid(x, y)) return y;
    return -1;
}

// The shadow of what stands on `base`: it falls `reach` pixels down and to
// the right, with a fringe one pixel wide along its far side.
template <class Base>
void cast(Sprite& s, Base base, int reach) {
    Grid core(s.w(), s.h());
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x)
            for (int t = 1; t <= reach && !core.at(x, y); ++t)
                if (base(x - t, y - (t + 1) / 2)) core.at(x, y) = 1;
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (s.solid(x, y)) continue;
            if (core.at(x, y)) s.shadow(x, y, 2);
            else if (core.open(x - 1, y) || core.open(x, y - 1)) s.shadow(x, y, 1);
        }
}

// ---------------------------------------------------------------- stone --

// The cells that have all four neighbours, `times` over.
Grid eroded(Grid g, int times) {
    for (int t = 0; t < times; ++t) {
        Grid next(g.w, g.h);
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) next.at(x, y) = g.open(x, y) && g.open(x - 1, y) && g.open(x + 1, y) && g.open(x, y - 1) && g.open(x, y + 1) ? 1 : 0;
        g = next;
    }
    return g;
}

// A boulder as it shows from above and a little from the front. It stands on
// a lump `w` pixels across and `d` rows of the screen deep and is `height`
// pixels high; its top is that lump again, smaller by `taper` pixels all
// round and a little to one side.
// Three planes show: the top, in the light, the larger part of the rock; the
// side that faces left and forward, in half shade; and the side that faces
// right, in shade. Both sides darken toward the ground. In the snow, snow
// lies on its top, all but some of the front edge, where it has slid off;
// against the foot of a rock of some height it is banked.
Sprite boulder(const Scale& S, FeatureRng r, int w, int d, int height, int taper, uint8_t ramp, bool in_grass, bool mossy, const Style& style, bool snowy = false) {
    const int reach = S.px(2) + height / 2, mx = 3, my = 3;
    Sprite s(w + 2 * mx + reach + 2, d + height + 2 * my + reach / 2 + 3);
    const Grid foot = lump(w, d, r.fork(1), w >= 9 ? 3 : (w >= 6 ? 2 : 1));
    FeatureRng rr = r.fork(2);
    const int skew = taper > 1 ? rr.below(2 * taper - 1) - (taper - 1) : 0;  // the top lies this far to the side
    // the levels of the rock, from the ground up; the last is its top
    std::vector<Grid> level;
    for (int k = 0; k <= height; ++k) {
        Grid g = eroded(foot, height > 0 ? (taper * k + height / 2) / height : 0);
        if (count_on(g) < 4) g = level.empty() ? foot : level.back();  // (too small to shrink further)
        level.push_back(g);
    }
    const auto at_level = [&](int k, int x, int y) { return level[static_cast<std::size_t>(k)].open(x - mx - (height > 0 ? skew * k / height : 0), y - my - height + k) != 0; };
    const auto on_top = [&](int x, int y) { return at_level(height, x, y); };
    const auto base = [&](int x, int y) { return at_level(0, x, y); };
    const auto rock = [&](int x, int y) {
        for (int k = 0; k <= height; ++k)
            if (at_level(k, x, y)) return true;
        return false;
    };
    // The two sides meet below the lowest point of the top, right of the
    // middle; the line between them leans a little.
    int seam_x = mx + w / 2, seam_y = 0;
    {
        const int want = mx + w * (50 + rr.below(30)) / 100;
        int best = -1;
        for (int x = mx; x < mx + w; ++x) {
            int y = s.h() - 1;
            while (y >= 0 && !on_top(x, y)) --y;
            if (y < 0) continue;
            const int score = y * 4 - std::abs(x - want);
            if (score > best) best = score, seam_x = x, seam_y = y;
        }
    }
    const int lean = rr.below(5) - 2;
    const bool ridge = w >= 10;  // a top of some size has a second facet, turned a little from the light
    const double turn = rr.range(0.04, 0.18);
    const double nx = detmath::cos_turns(turn), ny = detmath::sin_turns(turn);
    const double off = rr.range(0.0, 0.35);
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (!rock(x, y)) continue;
            if (on_top(x, y)) {
                const double u = (x - mx - skew + 0.5 - w * 0.5) / (w * 0.5), v = (y - my + 0.5 - d * 0.5) / (d * 0.5);
                int tone = ridge && u * nx + v * ny > off ? 6 : 7;
                const bool left = !on_top(x - 1, y), up = !on_top(x, y - 1);
                if (tone == 7 && left && up) tone = 8;  // the corners of the rim that faces the light
                s.put(x, y, Ink{ramp, static_cast<uint8_t>(tone), kTop});
                continue;
            }
            // a side: darker in its lower third
            int above = 0, below = 0;
            while (!on_top(x, y - above - 1) && rock(x, y - above - 1)) ++above;
            while (rock(x, y + below + 1)) ++below;
            const int rows = above + below + 1;
            const bool shade = (x - seam_x) * std::max(1, height) > lean * (y - seam_y);
            int tone = kMidTone + restep(shade ? -2 : -1, style);  // (3 and 4; a style's faces: nearer the top's tone, or further from it)
            if (rows >= 2 && below < (rows + 1) / 3) --tone;
            if (!on_top(x, y - 1) && !rock(x, y - 1) && !shade && x < seam_x - w / 4) ++tone;  // the left shoulder catches some light
            s.put(x, y, Ink{ramp, static_cast<uint8_t>(tone), kBody});
        }
    // A crack: from the front edge of the top up and to the left across it,
    // and a pixel or two down the side.
    if (w >= 12) {
        FeatureRng rc = r.fork(3);
        const int cracks = rc.below(3);
        for (int i = 0; i < cracks; ++i) {
            FeatureRng ri = rc.fork(static_cast<uint64_t>(i));
            int x = mx + 3 + ri.below(w - 6), y = my;
            while (y < s.h() && !on_top(x, y)) ++y;
            if (y >= s.h()) continue;
            while (on_top(x, y + 1)) ++y;  // the front edge of the top in this column
            for (int f = 1; f <= 2 && rock(x, y + f) && rock(x, y + f + 1); ++f) s.put(x, y + f, Ink{ramp, static_cast<uint8_t>(std::max(1, s.get(x, y + f).tone - 1)), kBody});
            const int len = 2 + ri.below(4);
            for (int k = 0; k < len && on_top(x, y) && on_top(x - 1, y) && on_top(x, y - 1); ++k) {
                s.put(x, y, Ink{ramp, 5, kTop});
                const int turn_to = ri.below(3);
                if (turn_to != 0) --y;
                if (turn_to != 1) --x;
            }
        }
    }
    // Pits: single darker pixels, a few on a large rock.
    if (w >= 12) {
        FeatureRng rp = r.fork(6);
        for (int i = 0; i < w / 5; ++i) {
            FeatureRng ri = rp.fork(static_cast<uint64_t>(i));
            const int x = mx + 1 + ri.below(w - 2);
            const int y = my + 1 + ri.below(d + height - 2);
            const Ink here = s.get(x, y);
            if (here.ramp != ramp || here.tone < 4 || here.tone > 7) continue;
            if (s.get(x - 1, y).tone != here.tone || s.get(x + 1, y).tone != here.tone || s.get(x, y - 1).tone != here.tone || s.get(x, y + 1).tone != here.tone) continue;  // only on a plain stretch
            s.put(x, y, Ink{ramp, static_cast<uint8_t>(here.tone - 1), here.kind});
        }
    }
    // Moss: Eden growth over the top from its far edge, where the damp stays,
    // closed up into a cushion; here and there it hangs a pixel over the edge.
    if (mossy) {
        const Grid& top = level.back();
        Grid seed(top.w, top.h);
        for (int x = 0; x < top.w * 2 / 3; ++x)
            for (int y = 0; y < top.h; ++y)
                if (top.get(x, y)) {
                    seed.at(x, y) = 1;
                    break;
                }
        FeatureRng rm = r.fork(4);
        const FeatureRng growth = rm.fork(1);  // (a fork reads the state of its stream: taken before the draw)
        const int cells = count_on(top) * (35 + rm.below(30)) / 100;
        Grid moss = eden(seed, cells, growth, false, &top);
        {
            Grid next = moss;  // one majority step: holes close, single cells go
            for (int y = 0; y < moss.h; ++y)
                for (int x = 0; x < moss.w; ++x) {
                    int n = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) n += (dx || dy) && moss.open(x + dx, y + dy);
                    next.at(x, y) = top.get(x, y) && (moss.get(x, y) ? n >= 3 : n >= 5) ? 1 : 0;
                }
            moss = next;
        }
        const auto mossed = [&](int x, int y) { return moss.open(x - mx - skew, y - my) != 0; };
        for (int y = 0; y < s.h(); ++y)
            for (int x = 0; x < s.w(); ++x) {
                if (!mossed(x, y)) continue;
                int tone = 6;
                if (!mossed(x - 1, y) && !mossed(x, y - 1)) tone = 8;
                else if (!mossed(x - 1, y) || !mossed(x, y - 1)) tone = 7;
                else if (!mossed(x + 1, y) || !mossed(x, y + 1)) tone = 4;
                s.put(x, y, Ink{kMoss, static_cast<uint8_t>(tone), kCrisp});
                if (!on_top(x, y + 1) && rock(x, y + 1) && ((x * 7 + y * 3) % 3 != 0)) s.put(x, y + 1, Ink{kMoss, 4, kCrisp});
            }
    }
    if (snowy) {
        FeatureRng rs = r.fork(7);
        const uint64_t slid = rs.next(), banked = rs.next();
        for (int y = 0; y < s.h(); ++y)
            for (int x = 0; x < s.w(); ++x) {
                if (!on_top(x, y)) continue;
                const bool front = !on_top(x, y + 1);
                if (front && (slid >> (2 * (x & 31)) & 3) == 0) continue;
                const bool lit = !on_top(x - 1, y) || !on_top(x, y - 1);
                s.put(x, y, front || !on_top(x + 1, y) ? Ink{kSnowShade, 6, kTop} : Ink{kSnow, static_cast<uint8_t>(lit ? 8 : 7), kTop});
            }
        if (height >= 3)
            for (int x = 0; x < s.w(); ++x) {
                int y = s.h() - 1;
                while (y >= 0 && !rock(x, y)) --y;
                if (y < 0) continue;
                const int pick = static_cast<int>(banked >> (2 * (x & 31)) & 3);
                const int up = pick == 0 ? 0 : (pick == 3 ? 2 : 1);
                for (int k = 0; k < up; ++k)
                    if (rock(x, y - k) && !on_top(x, y - k)) s.put(x, y - k, Ink{kSnow, static_cast<uint8_t>(k == up - 1 ? 8 : 7), kOn});
            }
    }
    cast(s, base, reach);
    if (in_grass) blades_before(S, s, r.fork(5), mx - 1, mx + w, 2 + w / 3);
    s.foot_x = mx + w / 2;
    s.foot_y = my + height + d / 2;
    return s;
}

// ---------------------------------------------------------------- grass --
//
// A clump of tall grass, in three rows of blades: tall dark ones at the back,
// then the body of the clump, and short ones in the light in front. The
// blades lean outward and are two pixels thick toward the ground; some of
// the tall ones carry seed.
Sprite tall_grass(const Scale& S, FeatureRng r, int a, int height, bool dry, bool seeds) {
    const int W = 2 * (a + 6) + 1, H = height + 9;
    const bool small = S.small();  // (a dark row at the foot, not two; blades a pixel thick)
    Sprite s(W, H);
    const int fx = W / 2, fy = H - 6;
    // The clump stands on a round patch, so its foot lies lower in the middle
    // than at the sides.
    const auto sag = [&](int x) { return 1 - (2 * x * x + a * a / 2) / std::max(1, a * a); };
    // the dark between the blades, close to the ground
    Grid dark(W, H);
    for (int x = -a; x <= a; ++x)
        for (int y = small ? 0 : -1; y <= 0; ++y) {
            if (y == -1 && (x == -a || x == a)) continue;
            s.put(fx + x, fy + sag(x) + y, Ink{static_cast<uint8_t>(dry ? kStraw : kCool), static_cast<uint8_t>(dry ? 3 : 2), kCrisp});
            dark.at(fx + x, fy + sag(x) + y) = 1;
        }
    struct Row {
        int by;          // where its blades stand: behind the foot, on it, before it
        double share;    // of the clump's height
        int count;
        uint8_t ramp;
        int tone;        // of the lower half of a blade
        int thick;       // of 8: how far up a blade is two pixels thick
    };
    const Row rows[] = {
        {-1, 1.0, a + a / 2 + 1, static_cast<uint8_t>(dry ? kStraw : kCool), dry ? 4 : 3, small ? 0 : 5},
        {0, 0.74, a + 1, static_cast<uint8_t>(dry ? kStraw : kGrass), dry ? 5 : 4, small ? 0 : 3},
        {1, 0.46, (a + 1) * 2 / 3, static_cast<uint8_t>(dry ? kStraw : kSunlit), dry ? 6 : 5, 0},
    };
    for (int row = 0; row < 3; ++row) {
        const Row& rw = rows[row];
        for (int i = 0; i < rw.count; ++i) {
            FeatureRng ri = r.fork(static_cast<uint64_t>(row * 100 + i));
            // spread evenly across the clump, each moved a little
            const double u = std::clamp((2.0 * i + 1.0) / rw.count - 1.0 + ri.range(-0.18, 0.18), -1.0, 1.0);
            const double tall = ri.range(0.78, 1.0);
            const int len = std::max(small ? 2 : 3, rounded(height * rw.share * (1.0 - 0.42 * u * u) * tall));
            const double fan = S.d(ri.range(1.5, 4.2));
            const double lean = u * fan + S.d(ri.range(-0.7, 0.7));
            const bool lit = lean < -0.2;
            const bool head = seeds && row == 0 && i % 3 == 1 && ri.chance(0.75) && 3 * len >= 2 * height;  // (never two side by side)
            const int x0 = rounded(u * a);
            for (int k = 0; k <= len; ++k) {
                const int x = fx + x0 + rounded(lean * k * k / (len * len)), y = fy + sag(x0) + rw.by - k;
                int tone = rw.tone + (2 * k > len ? 1 : 0) + (lit && 3 * k > len ? 1 : 0);
                if (k == len) ++tone;
                const Ink ink{rw.ramp, static_cast<uint8_t>(std::clamp(tone, 2, 8)), kCrisp};
                s.put(x, y, ink);
                if (8 * k < rw.thick * len) s.put(x + (u < 0 ? 1 : -1), y, Ink{rw.ramp, static_cast<uint8_t>(std::clamp(tone - 1, 2, 8)), kCrisp});
                if (head && k >= len - (small ? 1 : 2)) s.put(x, y, Ink{kStraw, static_cast<uint8_t>(k == len ? 7 : (k == len - 1 ? 6 : 5)), kCrisp});
            }
        }
    }
    // its shadow lies before its foot and to the right
    cast(s, [&](int x, int y) { return dark.open(x, y) != 0; }, small ? 1 : 2);
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// -------------------------------------------------------------- flowers --
//
// Letters: a a petal in the light, b a petal, c a petal in shade, y the
// heart, k a dark heart, s the stalk. The last row stands on the ground.
struct Bloom {
    int w, h;
    const char* rows[7];
};
const Bloom kDaisy[] = {{4, 5, {".aa.", "ayya", "byyc", ".cc.", ".s.."}}, {3, 4, {".a.", "aya", ".c.", ".s."}}, {3, 5, {".a.", "aya", ".c.", ".s.", ".s."}}, {1, 2, {"a", "s"}}};
const Bloom kCup[] = {{3, 4, {"aab", "abc", ".c.", ".s."}}, {2, 3, {"ab", "bc", "s."}}, {2, 3, {"ab", "bc", ".s"}}, {1, 2, {"b", "s"}}};
const Bloom kTulip[] = {{3, 6, {"a.b", "abc", "abc", ".c.", ".s.", ".s."}}, {3, 5, {"a.b", "abc", ".c.", ".s.", ".s."}}, {3, 4, {"a.b", "abc", ".c.", ".s."}}, {1, 3, {"b", "c", "s"}}};
const Bloom kPoppy[] = {{4, 5, {".ab.", "akkb", "bkkc", ".cc.", ".s.."}}, {3, 4, {".a.", "bkb", ".c.", ".s."}}, {3, 5, {".a.", "bkb", ".c.", ".s.", ".s."}}, {2, 2, {"bc", "s."}}};
const Bloom kSpike[] = {{2, 7, {"a.", "ab", "ab", "bc", "bc", "s.", "s."}}, {1, 6, {"a", "b", "a", "c", "s", "s"}}, {1, 5, {"a", "b", "c", "s", "s"}}, {1, 3, {"a", "c", "s"}}};
struct Species {
    const Bloom* blooms;  // four: a large one, two in flower, a bud
    uint8_t ramp;
};
const Species kSpecies[] = {{kDaisy, kWhite}, {kCup, kYellow}, {kTulip, kPink}, {kPoppy, kRed}, {kSpike, kViolet}, {kDaisy, kPink}, {kTulip, kRed}, {kCup, kWhite}, {kSpike, kPink}, {kDaisy, kYellow}};
// On tiles of 16 pixels every species flowers in these: two heads, one, a bud.
const Bloom kTiny[] = {{2, 3, {"ab", "bc", "s."}}, {2, 2, {"ab", "s."}}, {1, 2, {"a", "s"}}, {1, 1, {"b"}}};
const int kSpeciesCount = static_cast<int>(sizeof kSpecies / sizeof kSpecies[0]);

void bloom(Sprite& s, const Bloom& b, uint8_t ramp, int x, int y, bool flip) {
    // (x, y): where its stalk stands
    int stalk = 0;
    for (int i = 0; i < b.w; ++i)
        if (b.rows[b.h - 1][i] == 's') stalk = i;
    for (int j = 0; j < b.h; ++j)
        for (int i = 0; i < b.w; ++i) {
            const char ch = b.rows[j][i];
            const int px = x + (flip ? stalk - i : i - stalk), py = y - (b.h - 1 - j);
            switch (ch) {
                case 'a': s.put(px, py, Ink{ramp, 7, kCrisp}); break;
                case 'b': s.put(px, py, Ink{ramp, 5, kCrisp}); break;
                case 'c': s.put(px, py, Ink{ramp, 3, kCrisp}); break;
                case 'y': s.put(px, py, Ink{kYellow, 5, kCrisp}); break;
                case 'k': s.put(px, py, Ink{kCool, 1, kCrisp}); break;
                case 's': s.put(px, py, Ink{kCool, 3, kCrisp}); break;
                default: break;
            }
        }
}

// A bed of flowers: a low cushion of leaves, dark where it turns from the
// light, and on it one species in flower with a few of a second among them.
Sprite flowers(const Scale& S, FeatureRng r, int a, int b, int first, int second) {
    const int mx = 4, my = S.small() ? 5 : 9;
    Sprite s(2 * a + 2 * mx, 2 * b + my + 5);
    const int fx = mx + a, fy = my + b;
    const Grid bed = lump(2 * a, 2 * b, r.fork(1), 3);
    const auto leafy = [&](int x, int y) { return bed.open(x - mx, y - my) != 0; };
    const Grid mottle = random_grid(2 * a, 2 * b, 0.42, r.fork(2));
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (!leafy(x, y)) continue;
            // leaves: pairs of pixels, the left one in the light
            const bool on = mottle.open(x - mx, y - my) != 0, before = mottle.open(x - mx - 1, y - my) != 0;
            Ink ink{kCool, 3, kBody};
            if (on && !before) ink = Ink{kGrass, 6, kBody};
            else if (on) ink = Ink{kGrass, 4, kBody};
            if (!leafy(x, y + 1) || !leafy(x + 1, y)) ink = Ink{kCool, 2, kBody};        // the rim away from the light
            else if (!leafy(x, y - 1) || !leafy(x - 1, y)) ink = Ink{kSunlit, 5, kBody};  // ... and toward it
            s.put(x, y, ink);
        }
    cast(s, leafy, 1);
    struct At {
        int x, y;
    };
    std::vector<At> at;
    const int count = a * b / 3;
    for (int i = 0, tries = 0; i < count && tries < count * 40; ++tries) {
        FeatureRng ri = r.fork(1000 + static_cast<uint64_t>(tries));
        const int x = mx + 1 + ri.below(2 * a - 2);
        const int y = my + ri.below(2 * b);
        if (!leafy(x, y) || !leafy(x - 1, y) || !leafy(x + 1, y)) continue;
        bool free = true;
        for (const At& q : at) free = free && (std::abs(x - q.x) >= S.px(4, 2) || std::abs(y - q.y) >= S.px(3, 2));
        if (!free) continue;
        at.push_back({x, y});
        ++i;
    }
    std::sort(at.begin(), at.end(), [](const At& p, const At& q) { return p.y != q.y ? p.y < q.y : p.x < q.x; });
    for (std::size_t i = 0; i < at.size(); ++i) {
        FeatureRng ri = r.fork(3000 + i);
        const Species& sp = kSpecies[ri.chance(0.78) ? first : second];
        const int size = ri.below(10);
        const int which = size < 3 ? 0 : (size < 6 ? 1 : (size < 9 ? 2 : 3));
        // (smaller tiles: the smaller blooms of the species, or the tiny ones)
        const Bloom& b = S.small() ? kTiny[which] : sp.blooms[S.T < 32 ? std::min(3, which + 1) : which];
        bloom(s, b, sp.ramp, at[i].x, at[i].y, ri.chance(0.5));
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ------------------------------------------------------------ lily pads --
//
// Round leaves that float on the water, each with a notch. The rim that faces
// the light is bright and the one that faces away dark; the large ones show
// their veins, and some carry a flower.
Sprite lily_pads(const Scale& S, FeatureRng r, int count) {
    static const int kSizes[][6][2] = {{{2, 2}, {3, 2}, {3, 3}, {4, 3}, {5, 4}, {6, 4}},
                                       {{3, 3}, {4, 3}, {5, 4}, {5, 5}, {7, 5}, {8, 6}},
                                       {{4, 3}, {5, 4}, {6, 5}, {7, 6}, {9, 7}, {11, 8}}};
    const auto& kSize = kSizes[S.pick(0, 1, 2)];
    const int a = S.px(5 + 3 * count), b = S.px(3 + 2 * count);
    const int W = 2 * a + 16, H = 2 * b + 14;
    Sprite s(W, H);
    const int fx = W / 2, fy = H / 2;
    struct Pad {
        int x, y, w, h;
    };
    std::vector<Pad> pads;
    for (int i = 0, tries = 0; i < count && tries < count * 40; ++tries) {
        FeatureRng ri = r.fork(1000 + static_cast<uint64_t>(tries));
        const int size = i == 0 ? 4 + ri.below(2) : ri.below(5);  // the first is a large one
        const double u = ri.range(-1.0, 1.0);
        const double v = ri.range(-1.0, 1.0);
        if (i > 0 && u * u + v * v > 1.0) continue;
        const Pad p{fx + (i == 0 ? 0 : rounded(u * a)) - kSize[size][0] / 2, fy + (i == 0 ? 0 : rounded(v * b)) - kSize[size][1] / 2, kSize[size][0], kSize[size][1]};
        bool free = true;
        for (const Pad& q : pads) free = free && (p.x > q.x + q.w || q.x > p.x + p.w || p.y > q.y + q.h || q.y > p.y + p.h);
        if (!free) continue;
        pads.push_back(p);
        ++i;
    }
    Grid leaf(W, H);
    for (std::size_t i = 0; i < pads.size(); ++i) {
        const Pad& p = pads[i];
        FeatureRng ri = r.fork(2000 + i);
        const double turn = ri.below(8) / 8.0 + 0.04;
        const double dx = detmath::cos_turns(turn), dy = detmath::sin_turns(turn);
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) {
                const double u = (x + 0.5 - p.w * 0.5) / (p.w * 0.5), v = (y + 0.5 - p.h * 0.5) / (p.h * 0.5);
                if (u * u + v * v > 1.0) continue;
                const double along = u * dx + v * dy, across = u * dy - v * dx;
                if (p.w >= 5 && along > 0.10 && (across < 0 ? -across : across) * 2.4 < along) continue;  // the notch
                leaf.at(p.x + x, p.y + y) = static_cast<uint8_t>(1 + i);
            }
        if (p.w < 5) leaf.at(p.x + (dx > 0 ? p.w - 1 : 0), p.y + p.h / 2) = 0;
    }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int me = leaf.at(x, y);
            if (!me) continue;
            const Pad& p = pads[static_cast<std::size_t>(me - 1)];
            int tone = 5;
            const bool left = leaf.open(x - 1, y) != me, up = leaf.open(x, y - 1) != me, right = leaf.open(x + 1, y) != me, down = leaf.open(x, y + 1) != me;
            if (left || up) tone = p.w >= 6 && left && up ? 8 : 7;
            else if (right || down) tone = 3;
            else if (p.w >= 9) {
                // veins: from the middle outward, every third column and along the middle row
                const int cx = x - (p.x + p.w / 2), cy = y - (p.y + p.h / 2);
                if ((cy == 0 && cx != 0) || (cx == cy * 2) || (cx == -cy * 2)) tone = 6;
            }
            s.put(x, y, Ink{kPad, static_cast<uint8_t>(tone), kBody});
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (!leaf.at(x, y) && (leaf.open(x - 1, y - 1) || leaf.open(x - 1, y) || leaf.open(x, y - 1))) s.shadow(x, y, leaf.open(x - 1, y - 1) ? 2 : 1);
    // a flower on a large one, now and then
    for (std::size_t i = 0; i < pads.size(); ++i) {
        FeatureRng ri = r.fork(3000 + i);
        if (pads[i].w < 7 || !ri.chance(0.6)) continue;
        const uint8_t ramp = ri.chance(0.5) ? kWhite : kPink;
        const int cx = pads[i].x + pads[i].w / 2 - 1, cy = pads[i].y + pads[i].h / 2 - 1;
        static const char* const kLotus[] = {".a.a.", "aayba", ".bcc."};
        const bool large = pads[i].w >= 9;
        for (int j = 0; j < 3; ++j)
            for (int k = large ? 0 : 1; k < (large ? 5 : 4); ++k) {
                const char ch = kLotus[j][k];
                if (ch == '.') continue;
                const Ink ink = ch == 'y' ? Ink{kYellow, 5, kCrisp} : Ink{ramp, static_cast<uint8_t>(ch == 'a' ? 7 : (ch == 'b' ? 5 : 3)), kCrisp};
                s.put(cx - 1 + k, cy - 1 + j, ink);
            }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ---------------------------------------------------------------- reeds --
//
// Stems that stand in the shallows, the tall ones with a brown head, and long
// leaves that bend outward and hang at the tip. In the water short ripples
// lie around the feet of the stems.
Sprite reeds(const Scale& S, FeatureRng r, int stems, int height, bool in_water) {
    const int a = 1 + stems;
    const int W = 2 * a + 17, H = height + 10;
    Sprite s(W, H);
    const int fx = W / 2, fy = H - 6;
    std::vector<int> column;
    for (int x = -a; x <= a; ++x) column.push_back(x);
    for (std::size_t i = column.size(); i > 1; --i) std::swap(column[i - 1], column[static_cast<std::size_t>(r.fork(500 + i).below(static_cast<int>(i)))]);
    // the leaves first: they stand behind the stems
    for (int i = 0; i < stems + 2; ++i) {
        FeatureRng ri = r.fork(1000 + static_cast<uint64_t>(i));
        const int bx = column[static_cast<std::size_t>(i) % column.size()];
        const int len = S.px(6) + ri.below(std::max(1, height / 2));
        const double bend = S.d(ri.range(3.0, 7.0));
        const double lean = (bx < 0 || (bx == 0 && i % 2 == 0) ? -1.0 : 1.0) * bend;
        const bool lit = lean < 0;
        for (int k = 0; k <= len; ++k) {
            const int x = fx + bx + rounded(lean * k * k / (len * len));
            const int y = fy - std::min(k, len - 2) + (k > len - 2 ? k - (len - 2) : 0);  // the tip hangs
            s.put(x, y, Ink{static_cast<uint8_t>(lit ? kGrass : kCool), static_cast<uint8_t>((lit ? 5 : 4) + (2 * k > len ? 1 : 0) - (k < 2 ? 1 : 0)), kCrisp});
        }
    }
    std::vector<int> feet;
    for (int i = 0; i < stems; ++i) {
        FeatureRng ri = r.fork(2000 + static_cast<uint64_t>(i));
        const int bx = column[static_cast<std::size_t>(i) % column.size()];
        const int by = ri.below(3) - 1;
        const double share = ri.range(0.62, 1.0);
        const int len = std::max(S.px(7), rounded(height * share));
        const double lean = S.d(ri.range(-1.6, 1.6));
        const bool head = len >= S.px(9) && ri.chance(0.7), stout = head && len >= S.px(15);
        feet.push_back(bx);
        for (int k = 0; k <= len; ++k) {
            const int x = fx + bx + rounded(lean * k / len), y = fy + by - k;
            const Ink stem{kSunlit, static_cast<uint8_t>(3 * k < len ? 3 : (3 * k < 2 * len ? 4 : 6)), kCrisp};
            const int top = len - S.px(2), bottom = len - S.px(stout ? 7 : 5);  // the head, between these
            if (head && k >= bottom && k <= top) {
                const int tone = k == bottom ? 3 : (k == top ? 6 : 4);
                s.put(x, y, Ink{kCattail, static_cast<uint8_t>(tone + (stout ? 1 : 0)), kCrisp});
                if (stout && k > bottom && k < top) s.put(x + 1, y, Ink{kCattail, 3, kCrisp});
            } else {
                s.put(x, y, stem);
            }
            if (k == 0 && !in_water) s.shadow(x + 1, y + 1, 1);
        }
    }
    if (in_water) {
        // a ripple before each foot: a light dash, its ends a row higher
        std::sort(feet.begin(), feet.end());
        for (std::size_t i = 0; i < feet.size(); ++i) {
            FeatureRng ri = r.fork(3000 + i);
            if (i > 0 && feet[i] - feet[i - 1] < 3 && ri.chance(0.6)) continue;
            const int x = fx + feet[i], y = fy + S.px(2) + ri.below(2);
            const int half = S.small() ? 1 : 2;
            for (int k = -half; k <= half; ++k) {
                const int yy = y - (k == -half || k == half ? 1 : 0);
                if (!s.solid(x + k, yy)) s.put(x + k, yy, Ink{kGlint, static_cast<uint8_t>(k == 0 ? 7 : 6), kCrisp});
                if (k > -half && k < half) s.shadow(x + k, y + 1, 1);
            }
        }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// --------------------------------------------------------------- puddle --
//
// Water in a hollow of the earth: dark along the far bank, a light line where
// it meets the near one, a glint or two, and a rim of wet earth around it.
Sprite puddle(const Scale& S, FeatureRng r, int w, int h) {
    const int mx = 3, my = 3;
    Sprite s(w + 2 * mx, h + 2 * my);
    // two lumps that overlap: a hollow is seldom round
    FeatureRng rs = r.fork(1);
    const int w1 = w * (60 + rs.below(25)) / 100, h1 = h, w2 = w - w1 + w / 3, h2 = std::max(3, h * (55 + rs.below(30)) / 100);
    const Grid one = lump(w1, h1, r.fork(2), 2), two = lump(w2, h2, r.fork(3), 2);
    const int y2 = rs.below(std::max(1, h - h2 + 1));
    Grid water(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) water.at(x, y) = one.open(x, y) || two.open(x - (w - w2), y - y2) ? 1 : 0;
    const auto wet = [&](int x, int y) { return water.open(x - mx, y - my) != 0; };
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (!wet(x, y)) {
                bool beside = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) beside = beside || wet(x + dx, y + dy);
                if (beside) s.shadow(x, y, wet(x, y + 1) || wet(x + 1, y) ? 2 : 1);  // wet earth; darker under the far bank
                continue;
            }
            int tone = 5;
            if (!wet(x, y - 1)) tone = 3;
            else if (!wet(x, y - 2) || !wet(x - 1, y)) tone = 4;
            else if (!wet(x, y + 1)) tone = 6;
            s.put(x, y, Ink{kWater, static_cast<uint8_t>(tone), kBody});
        }
    // glints: short level dashes where the water is open
    FeatureRng rg = r.fork(4);
    const int glints = 1 + rg.below(2);
    for (int i = 0; i < glints; ++i) {
        FeatureRng ri = rg.fork(static_cast<uint64_t>(i));
        const int len = i == 0 ? S.px(3, 2) + ri.below(S.px(3)) : S.px(2);
        for (int tries = 0; tries < 20; ++tries) {
            FeatureRng rt = ri.fork(static_cast<uint64_t>(tries));
            const int x = mx + rt.below(std::max(1, w - len)), y = my + 2 + rt.below(std::max(1, h - 4));
            bool open = true;
            for (int k = -1; k <= len; ++k) open = open && wet(x + k, y) && wet(x + k, y - 1) && wet(x + k, y + 1) && s.get(x + k, y).kind != kCrisp;
            if (!open) continue;
            for (int k = 0; k < len; ++k) s.put(x + k, y, Ink{kGlint, static_cast<uint8_t>(k == 0 || k == len - 1 ? 6 : 7), kCrisp});
            break;
        }
    }
    s.foot_x = mx + w / 2;
    s.foot_y = my + h / 2;
    return s;
}

// --------------------------------------------------------------- leaves --
//
// Fallen leaves, blown together into a loose drift. Letters: a the half of a
// leaf in the light, b the leaf, c its shaded half, s the stem.
struct LeafShape {
    int w, h;
    const char* rows[4];
};
const LeafShape kLeafShapes[] = {
    {4, 4, {"..ab", ".abc", "abc.", "s..."}}, {4, 3, {".ab.", "abbc", "s.c."}}, {3, 3, {".ab", "abc", "s.."}},
    {3, 3, {"ab.", "bbc", ".cs"}},           {5, 2, {".abb.", "s.ccc"}},       {2, 2, {"ab", "bc"}},
};
const int kLeafShapeCount = static_cast<int>(sizeof kLeafShapes / sizeof kLeafShapes[0]);
// ... on tiles of 16 pixels
const LeafShape kLeafShapes16[] = {
    {2, 2, {".a", "bc"}}, {2, 2, {"ab", "c."}}, {2, 1, {"ab"}}, {2, 2, {"ab", ".s"}}, {3, 1, {"abc"}}, {1, 1, {"a"}},
};

Sprite leaves(const Scale& S, FeatureRng r, int count, uint8_t first, uint8_t second) {
    const int a = S.px(6 + count), b = S.px(3 + count / 2);
    Sprite s(2 * a + 10, 2 * b + 10);
    const int fx = s.w() / 2, fy = s.h() / 2;
    struct At {
        int x, y;
    };
    std::vector<At> at;
    for (int i = 0, tries = 0; i < count && tries < count * 30; ++tries) {
        FeatureRng ri = r.fork(1000 + static_cast<uint64_t>(tries));
        const double u = ri.range(-1.0, 1.0);
        const double v = ri.range(-1.0, 1.0);
        if (u * u + v * v > 1.0) continue;
        const At p{fx + rounded(u * a) - 2, fy + rounded(v * b) - 2};
        bool free = true;
        for (const At& q : at) free = free && (std::abs(p.x - q.x) >= S.px(6) || std::abs(p.y - q.y) >= S.px(5));
        if (!free) continue;
        at.push_back(p);
        ++i;
        const LeafShape& shape = (S.small() ? kLeafShapes16 : kLeafShapes)[ri.below(kLeafShapeCount)];
        const uint8_t ramp = ri.chance(0.65) ? first : second;
        const bool flip = ri.chance(0.5);
        for (int j = 0; j < shape.h; ++j)
            for (int k = 0; k < shape.w; ++k) {
                const char ch = shape.rows[j][k];
                if (ch == '.') continue;
                const int x = p.x + (flip ? shape.w - 1 - k : k), y = p.y + j;
                s.put(x, y, ch == 's' ? Ink{kLeafBrown, 3, kCrisp} : Ink{ramp, static_cast<uint8_t>(ch == 'a' ? 7 : (ch == 'b' ? 5 : 4)), kCrisp});
                if (ch == 'c') s.shadow(x + 1, y + 1, 1), s.shadow(x, y + 1, 1);
            }
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ------------------------------------------------------------ mushrooms --
//
// Caps on short stalks, a few together: the cap lit from the top left, its
// lower rim dark, the red ones with white dots.
void cap(Sprite& s, FeatureRng r, int x, int y, int w, uint8_t ramp) {
    // (x, y): where the stalk stands
    const int h = w <= 3 ? 2 : (w <= 5 ? 3 : 4), stalk = w <= 3 ? 1 : 2, x0 = x - w / 2, y0 = y - stalk - h + 1;
    Grid top(w, h);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const double u = (i + 0.5 - w * 0.5) / (w * 0.5), v = (j + 0.5 - h * 0.62) / (h * 0.62);
            top.at(i, j) = u * u + v * v <= 1.05 ? 1 : 0;
        }
    for (int k = 0; k < stalk; ++k) {
        s.put(x, y - k, Ink{kWhite, 5, kBody});
        if (w >= 5) s.put(x - 1, y - k, Ink{kWhite, 6, kBody}), s.put(x, y - k, Ink{kWhite, 3, kBody});
    }
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            if (!top.at(i, j)) continue;
            int tone = 5;
            if (!top.open(i - 1, j) || !top.open(i, j - 1)) tone = 6;
            if (j == h - 1) tone = 3;
            else if (!top.open(i + 1, j)) tone = 4;
            s.put(x0 + i, y0 + j, Ink{ramp, static_cast<uint8_t>(tone), kTop});
        }
    if (ramp == kCapRed && w >= 4) {
        s.put(x0 + 1 + r.below(2), y0 + (h > 2 ? 1 : 0), Ink{kWhite, 7, kCrisp});
        if (w >= 5) s.put(x0 + w - 2, y0, Ink{kWhite, 7, kCrisp});
    } else if (w >= 4) {
        s.put(x0 + 1, y0, Ink{ramp, 7, kTop});
    }
    s.shadow(x + 1, y + 1, 1);
    s.shadow(x + 1, y, 2);
}

Sprite mushrooms(const Scale& S, FeatureRng r, int count, uint8_t ramp) {
    Sprite s(22, 14);
    const int fx = 11, fy = 9;
    int x = fx - (count - 1) * 3;
    for (int i = 0; i < count; ++i) {
        FeatureRng ri = r.fork(static_cast<uint64_t>(i));
        const int w = i == count / 2 ? S.px(5) + ri.below(S.px(2)) : S.px(3, 2) + ri.below(S.px(2));
        const int y = fy + ri.below(3) - 1;
        cap(s, ri.fork(1), x + w / 2, y, w, ramp);
        x += w + 1 + ri.below(2);
    }
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

}  // namespace

void blades_before(const Scale& S, Sprite& s, FeatureRng r, int x0, int x1, int count) {
    std::vector<int> foot(static_cast<std::size_t>(s.w()), -1);
    for (int x = 0; x < s.w(); ++x) foot[static_cast<std::size_t>(x)] = lowest(s, x);
    int last = -9;
    for (int i = 0; i < count; ++i) {
        FeatureRng ri = r.fork(static_cast<uint64_t>(i));
        const int x = x0 + ri.below(std::max(1, x1 - x0 + 1));
        if (std::abs(x - last) < 2 || x < 1 || x >= s.w() - 1) continue;  // never two side by side
        int base = foot[static_cast<std::size_t>(x)];
        if (base < 0) base = std::max(foot[static_cast<std::size_t>(x - 1)], foot[static_cast<std::size_t>(x + 1)]);
        if (base < 0) continue;
        last = x;
        const int len = (S.small() ? 1 : 2) + ri.below(2);
        const bool lit = ri.chance(0.6);
        const int lean = ri.below(3) - 1;
        s.put(x, base + 1, kBladeRoot);
        for (int k = 1; k <= len; ++k) s.put(x + (k == len ? lean : 0), base + 1 - k, lit ? (k == len ? kBladeTip : kBladeLit) : kBladeDark);
    }
}

const std::vector<KindRule>& kinds_top() {
    static const std::vector<KindRule> rules = {
        // name, on, inside_min, inside_max, per_mille, drift, drift_low, order, hangs, thick
        {"boulder", "grass dirt sand cracked forest snow", 9, 0, 50, 0, 800, 9},
        {"stone", "grass dirt sand cracked forest snow", 4, 0, 50, 0, 740, 5},
        {"tall grass", "grass", 5, 0, 700, 1, 720, 4},
        {"dry grass", "dirt sand cracked snow", 5, 0, 250, 2, 720, 4},
        {"flowers", "grass", 9, 0, 200, 3, 780, 6},
        {"lily pads", "water", 8, 40, 160, 4, 480, 3},
        {"reeds", "water", 3, 6, 700, 5, 560, 7},
        {"puddle", "dirt", 10, 0, 25, 6, 720, 8},
        {"leaves", "grass cobble planks forest mosaic glazed ashlar", 6, 0, 60, 7, 780, 1},
        {"mushrooms", "grass forest", 5, 0, 60, 8, 800, 2},
        // Trees stand in groves, and thick on the floor of a forest; where one stands, nothing small stands behind it.
        // The three kinds of them are of one order: where they mix, each gets room by its numbers. They come last
        // in this table: a candidate is a small thing first, as it was before there were trees, and how many trees
        // a biome has does not move its flowers.
        {"tree", "grass forest", 8, 0, 260, 9, 780, 13, 0, "forest"},
        {"pine", "grass forest snow", 8, 0, 60, 10, 820, 13, 0, "forest"},
        {"bare tree", "grass cracked forest snow", 8, 0, 25, 11, 840, 13, 0, "forest"},
        {"bush", "grass forest", 6, 0, 90, 12, 780, 10, 0, "forest"},
    };
    return rules;
}

void make_top(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S, const Projection& V) {
    const FeatureRng base(seed, salt("details_top"));  // (the tint gives the colours, and its style the rims of the rocks)
    const Style& style = style_of(tint);
    static const uint8_t kStones[] = {kStoneCool, kStoneWarm, kStoneSlate, kStoneCool, kStoneSand, kStoneWarm};
    const uint8_t bare = dress_bit(kBare), grassy = dress_bit(kInGrass), wet = dress_bit(kInWater), snowy = dress_bit(kInSnow);
    // (Sizes are those of 32-pixel tiles, scaled to the tiles in hand.)
    const auto px = [&](int v) { return S.px(v); };
    // Boulders, stones and beds of flowers were designed with their tops about half as deep as they are wide: as the
    // view of what stands shows a rock or a bed about as deep from north to south as it is wide. So each is as deep as
    // twice the rows it was designed in, and the view shows its depth (`deep`: as designed in that view, twice as
    // deep in the first).
    const auto deep = [&](int rows) { return std::max(1, static_cast<int>(std::lround(V.rows_back(2.0 * rows)))); };
    // boulders: each shape for bare ground and with grass before its foot
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(100 + static_cast<uint64_t>(i));
        const bool big = i >= 5;
        const int w = big ? px(20) + r.below(px(7)) : px(12) + r.below(px(6));
        const int d = deep(big ? px(11) + r.below(px(4)) : px(7) + r.below(px(3)));
        const int height = big ? px(4) + r.below(px(3)) : px(3) + r.below(px(2));
        const int taper = big ? px(2) : 1;
        const bool mossy = r.chance(0.5);
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, boulder(S, r.fork(1), w, d, height, taper, kStones[i % 6], in_grass != 0, mossy && in_grass, style), inks, tint, "boulder", kBoulder,
                in_grass ? grassy : bare, w / 2 + 1, false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(200 + static_cast<uint64_t>(i));
        const int w = px(6) + r.below(px(5));
        const int d = deep(px(4) + r.below(px(2)));
        const int height = 1 + r.below(px(2));
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, boulder(S, r.fork(1), w, d, height, 1, kStones[(i + 2) % 6], in_grass != 0, false, style), inks, tint, "stone", kStone, in_grass ? grassy : bare,
                w / 2 + 1, false);
    }
    for (int i = 0; i < 9; ++i) {
        FeatureRng r = base.fork(300 + static_cast<uint64_t>(i));
        const int a = px(5) + r.below(px(4));
        const int height = px(10) + r.below(px(6));
        add(S, out, tall_grass(S, r.fork(1), a, height, false, i % 3 == 2), inks, tint, "tall grass", kTallGrass, grassy, a / 2 + 1, false);  // (close enough to stand as a thicket)
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(400 + static_cast<uint64_t>(i));
        const int a = px(4) + r.below(px(3));
        const int height = px(8) + r.below(px(5));
        add(S, out, tall_grass(S, r.fork(1), a, height, true, i % 2 == 1), inks, tint, "dry grass", kDryGrass, bare | snowy, a, false);  // (it stands through the snow)
    }
    for (int i = 0; i < 10; ++i) {
        FeatureRng r = base.fork(500 + static_cast<uint64_t>(i));
        const int a = px(7) + r.below(px(6));
        const int b = deep(px(3) + r.below(px(3)));
        const int second = r.below(kSpeciesCount);
        add(S, out, flowers(S, r.fork(1), a, b, i % kSpeciesCount, second), inks, tint, "flowers", kFlowers, grassy, a, false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(600 + static_cast<uint64_t>(i));
        const int count = 1 + r.below(4);
        add(S, out, lily_pads(S, r.fork(1), count), inks, tint, "lily pads", kLilyPads, wet, px(6 + 3 * count), true);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(700 + static_cast<uint64_t>(i));
        const int stems = px(3) + r.below(px(5));
        const int height = px(13) + r.below(px(10));
        add(S, out, reeds(S, r.fork(1), stems, height, true), inks, tint, "reeds", kReeds, wet, 1 + stems, false);
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(800 + static_cast<uint64_t>(i));
        const int w = px(13) + r.below(px(13));
        const int h = px(6) + r.below(px(5));
        add(S, out, puddle(S, r.fork(1), w, h), inks, tint, "puddle", kPuddle, bare, w / 2 + 2, true);
    }
    static const uint8_t kLeafRamps[] = {kLeafGold, kLeafRust, kLeafBrown};
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(900 + static_cast<uint64_t>(i));
        const int count = 3 + r.below(5);
        add(S, out, leaves(S, r.fork(1), count, kLeafRamps[i % 3], kLeafRamps[(i + 1 + i / 3) % 3]), inks, tint, "leaves", kLeaves, kAnyDress, px(6 + count), true);
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(1000 + static_cast<uint64_t>(i));
        const int count = 1 + r.below(3);
        add(S, out, mushrooms(S, r.fork(1), count, i % 2 ? kCattail : kCapRed), inks, tint, "mushrooms", kMushrooms, grassy | bare, px(3 + count), false);
    }
    make_trees_top(out, inks, tint, base, S, V);
    // In the snow: the same rocks with snow on them. (They come last: the
    // things above keep their places in the set.)
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(100 + static_cast<uint64_t>(i));
        const bool big = i >= 5;
        const int w = big ? px(20) + r.below(px(7)) : px(12) + r.below(px(6));
        const int d = deep(big ? px(11) + r.below(px(4)) : px(7) + r.below(px(3)));
        const int height = big ? px(4) + r.below(px(3)) : px(3) + r.below(px(2));
        r.chance(0.5);  // (its moss, as above: the snow lies on it)
        add(S, out, boulder(S, r.fork(1), w, d, height, big ? px(2) : 1, kStones[i % 6], false, false, style, true), inks, tint, "boulder", kBoulder, snowy, w / 2 + 1, false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(200 + static_cast<uint64_t>(i));
        const int w = px(6) + r.below(px(5));
        const int d = deep(px(4) + r.below(px(2)));
        const int height = 1 + r.below(px(2));
        add(S, out, boulder(S, r.fork(1), w, d, height, 1, kStones[(i + 2) % 6], false, false, style, true), inks, tint, "stone", kStone, snowy, w / 2 + 1, false);
    }
    make_trees_snow(out, inks, tint, base, S, V);
}

}  // namespace spritegen::tiles::detail
