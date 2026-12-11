// Material fills: wrap-around tiles of tone indices, built from pixel-art
// elements (strokes, stones, bricks, boards) placed by rule.
#include <algorithm>
#include <cmath>

#include "spritegen/tiles/core.hpp"

namespace spritegen::tiles {

FeatureRng variant_rng(const FeatureRng& base, int variant, uint64_t key) {
    return base.fork(1000 * static_cast<uint64_t>(variant + 1) + key);
}

namespace {

// ============================================== fills: top-down, hand ==
//
// Rules shared by all fills:
//  - high-contrast elements stay inside the interior and differ per variant;
//  - only low-contrast content (tone patches, regular structure) crosses the
//    border band, and it is the same in every variant;
//  - every stroke is two or more pixels of one shade.

// grass: a flat base with a few deliberate tufts (blades fanning from a dark
// base, light outer blades), small marks, and flowers in one variant
const Motif kTuftBig[] = {
    {7, 3, {"4..1..4", ".4.1.4.", "..111.."}},
    {7, 3, {"1..4..1", ".1.4.1.", "..111.."}},
    {6, 4, {"4....1", ".4.1.1", ".41.1.", "..11.."}},
};
const Motif kTuftSmall[] = {
    {5, 3, {"4.1.4", ".414.", "..1.."}},
    {5, 3, {"1.4.1", ".141.", "..1.."}},
    {3, 3, {"4.1", "41.", ".1."}},
    {4, 3, {"1..4", ".14.", ".1.."}},
};
const Motif kGrassMark[] = {
    {3, 2, {"1.1", ".1."}},
    {1, 2, {"1", "1"}},
    {2, 2, {".4", "4."}},
    {2, 2, {"1.", ".1"}},
};
const Motif kFlower[] = {
    {3, 3, {".5.", "565", ".5."}},
    {3, 3, {".7.", "767", ".7."}},
    {2, 2, {"55", "56"}},
};

Fill fill_grass(const Ctx& c, int variant, int /*frame*/) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("grass"));
    // counts per 16 x 16: big tufts, small tufts, marks, flowers
    static const int kRecipe[kVariants][4] = {{0, 0, 2, 0}, {0, 0, 3, 0}, {1, 0, 2, 0}, {0, 2, 2, 0}, {0, 1, 1, 2}, {0, 0, 2, 1}};
    const int a = c.S * c.S;
    Spots spots;
    scatter(c, variant_rng(base, variant, 1), kRecipe[variant][0] * a, 7, 4, 6.0, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(3);
        const bool fl = r.chance(0.5);
        stamp(f, kTuftBig[k], x, y, fl);
    });
    scatter(c, variant_rng(base, variant, 2), kRecipe[variant][1] * a, 5, 3, 5.5, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(4);
        const bool fl = r.chance(0.5);
        stamp(f, kTuftSmall[k], x, y, fl);
    });
    scatter(c, variant_rng(base, variant, 3), kRecipe[variant][3] * a, 3, 3, 5.0, spots, [&](int x, int y, FeatureRng& r) {
        stamp(f, kFlower[r.below(3)], x, y, false);
    });
    scatter(c, variant_rng(base, variant, 4), kRecipe[variant][2] * a, 3, 2, 4.0, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(4);
        const bool fl = r.chance(0.5);
        stamp(f, kGrassMark[k], x, y, fl);
    });
    return f;
}

// dirt: soft darker patches, pebbles, short cracks
const Motif kPebble[] = {
    {3, 3, {".44", "442", ".21"}},
    {2, 2, {"44", "21"}},
    {4, 3, {".44.", "4442", ".221"}},
    {3, 2, {"44.", "221"}},
};
const Motif kDirtMark[] = {
    {3, 1, {"222"}},
    {2, 2, {"1.", ".1"}},
    {3, 2, {"11.", "..1"}},
    {2, 1, {"11"}},
};
const Motif kCrack[] = {
    {6, 3, {"11....", "..11..", "....11"}},
    {5, 4, {"1....", ".1...", ".111.", "....1"}},
    {4, 4, {"..1.", ".1..", ".1..", "1..."}},
};

Fill fill_dirt(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("dirt"));
    const std::vector<uint8_t> patch = ca_patches(c, base.fork(10), variant, 0.40, 3);
    for (int i = 0; i < T * T; ++i)
        if (patch[i]) f.s[i] = 2;
    // counts per 16 x 16: pebbles, marks, cracks
    static const int kRecipe[kVariants][3] = {{0, 3, 0}, {1, 2, 0}, {3, 1, 0}, {0, 2, 1}, {1, 2, 0}, {2, 0, 1}};
    const int a = c.S * c.S;
    Spots spots;
    scatter(c, variant_rng(base, variant, 1), kRecipe[variant][2] * a, 6, 4, 6.0, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(3);
        const bool fl = r.chance(0.5);
        stamp(f, kCrack[k], x, y, fl);
    });
    scatter(c, variant_rng(base, variant, 2), kRecipe[variant][0] * a, 4, 3, 4.5, spots, [&](int x, int y, FeatureRng& r) {
        stamp(f, kPebble[r.below(4)], x, y, false);
    });
    scatter(c, variant_rng(base, variant, 3), kRecipe[variant][1] * a, 3, 2, 3.5, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(4);
        const bool fl = r.chance(0.5);
        stamp(f, kDirtMark[k], x, y, fl);
    });
    return f;
}

// sand: broken, angled ripples, bright grains, the odd shell or stone
const Motif kRipple[] = {
    {7, 3, {"22.....", "..222..", ".....22"}},
    {6, 2, {"222...", "...222"}},
    {5, 3, {"2....", ".222.", "....2"}},
    {4, 2, {"22..", "..22"}},
};
const Motif kSandBit[] = {
    {2, 2, {"55", ".2"}},  // shell
    {2, 1, {"44"}},        // bright grains
    {2, 2, {"42", "21"}},  // small stone
    {3, 1, {"444"}},
};

Fill fill_sand(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("sand"));
    static const int kRecipe[kVariants][2] = {{1, 0}, {2, 1}, {1, 2}, {3, 0}, {2, 2}, {0, 2}};  // ripples, bits
    const int a = c.S * c.S;
    Spots spots;
    scatter(c, variant_rng(base, variant, 1), kRecipe[variant][0] * a, 7, 3, 4.5, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(4);
        const bool fl = r.chance(0.5);
        stamp(f, kRipple[k], x, y, fl);
    });
    scatter(c, variant_rng(base, variant, 2), kRecipe[variant][1] * a, 3, 2, 4.0, spots, [&](int x, int y, FeatureRng& r) {
        stamp(f, kSandBit[r.below(4)], x, y, false);
    });
    return f;
}

// water: broken wavy lines of light with a darker trough under each; the
// second frame slides every wave sideways and swaps its shape
const Motif kWave[] = {
    {7, 2, {".44...4", "4..444."}},
    {6, 2, {"44..44", "..44.."}},
    {5, 2, {".444.", "4...4"}},
    {7, 2, {".55...4", "4..444."}},
    {4, 2, {".44.", "4..4"}},
};

Fill fill_water(const Ctx& c, int variant, int frame) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("water"));
    static const int kRecipe[kVariants] = {1, 2, 3, 2, 3, 2};
    Spots spots;
    scatter(c, variant_rng(base, variant, 1), kRecipe[variant] * c.S * c.S, 9, 3, 5.0, spots, [&](int x, int y, FeatureRng& r) {
        int k = r.below(5);
        const bool fl = r.chance(0.5);
        int dx = 0;
        if (frame == 1) {
            dx = 2;  // (the box is 9 wide: a 7 px wave has room to slide)
            k = (k + 1) % 5;
        }
        const Motif& m = kWave[k];
        stamp(f, m, x + dx, y, fl);
        // trough: a darker dash under the middle of the wave
        for (int i = 1; i < m.w - 1; ++i)
            if (f.get(x + dx + i, y + 2) == 3) f.at(x + dx + i, y + 2) = 2;
    });
    return f;
}

// cobblestone. At 16 px: rows of rounded stones of varying width (clean
// 1 px joints). At 32 px and up: wrap-around Voronoi stones.
Fill fill_cobble(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 1);
    const FeatureRng base(c.seed, salt("cobble"));
    if (c.S == 1) {
        // three rows of stones, 4 or 5 px tall plus a 1 px joint
        FeatureRng r0 = base.fork(5);
        const int tall = r0.below(3);
        int y0 = 0;
        for (int row = 0; row < 3; ++row) {
            const int sh = row == tall ? 5 : 4;
            FeatureRng rr = base.fork(10 + static_cast<uint64_t>(row));
            // split the row into stones of width 4..7 (+1 joint); the split wraps
            std::vector<int> w;
            int total = 0;
            while (total < T) {
                int ww = 4 + rr.below(4);
                if (T - total - (ww + 1) < 5) ww = T - total - 1;
                w.push_back(ww);
                total += ww + 1;
            }
            int x0 = rr.below(T);
            for (std::size_t k = 0; k < w.size(); ++k) {
                // stones wholly inside the interior may change per variant
                const int xa = wrapi(x0, T), xb = xa + w[k] - 1;
                const bool inner = xa >= c.band && xb < T - c.band && y0 >= c.band && y0 + sh - 1 < T - c.band;
                FeatureRng rk = (inner && variant > 0) ? variant_rng(base, variant, 100 * static_cast<uint64_t>(row) + k)
                                                       : base.fork(500 + 100 * static_cast<uint64_t>(row) + k);
                const double u = rk.uniform();
                const int tone = u < 0.55 ? 3 : (u < 0.9 ? 2 : 4);
                const bool flat = rk.chance(0.3);
                for (int j = 0; j < sh; ++j)
                    for (int i = 0; i < w[k]; ++i) {
                        const bool corner = (j == 0 || j == sh - 1) && (i == 0 || i == w[k] - 1);
                        if (corner) continue;  // rounded: the corner pixel is joint
                        int t = tone;
                        // light from the top left: lit top and left rim, shaded bottom and right rim
                        if (j == sh - 1 || i == w[k] - 1) t -= 1;
                        else if ((j == 0 || i == 0) && !flat) t += 1;
                        f.at(x0 + i, y0 + j) = static_cast<uint8_t>(std::clamp(t, 1, 4));
                    }
                x0 += w[k] + 1;
            }
            y0 += sh + 1;
        }
        return f;
    }
    const Cells v = voronoi(c, base.fork(1), 4.7 * c.S);
    std::vector<int> tone(v.n);
    std::vector<uint8_t> flat(v.n);
    for (int k = 0; k < v.n; ++k) {
        FeatureRng rk = (v.interior[k] && variant > 0) ? variant_rng(base, variant, static_cast<uint64_t>(k)) : base.fork(600 + static_cast<uint64_t>(k));
        const double u = rk.uniform();
        tone[k] = u < 0.6 ? 3 : (u < 0.92 ? 2 : 4);
        flat[k] = rk.chance(0.25);  // worn flat: no lit rim
    }
    const auto grout = [&](int x, int y) { return v.at(x, y) != v.at(x + 1, y) || v.at(x, y) != v.at(x, y + 1); };
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            if (grout(x, y)) continue;
            const int k = v.at(x, y);
            int t = tone[k];
            const bool top = grout(x, y - 1), left = grout(x - 1, y);
            const bool bottom = grout(x, y + 1), right = grout(x + 1, y);
            if (bottom || right) t -= 1;
            else if ((top || left) && !flat[k]) t += 1;
            f.at(x, y) = static_cast<uint8_t>(std::clamp(t, 1, 4));
        }
    return f;
}

// plank floor: boards running across, butt joints, grain dashes, lit top edge
Fill fill_planks(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("planks"));
    const int ph = 4 * c.S;  // board height including its seam
    const int rows = T / ph;
    for (int r = 0; r < rows; ++r) {
        FeatureRng rr = base.fork(10 + static_cast<uint64_t>(r));
        const double u = rr.uniform();
        const int tone = u < 0.6 ? 3 : 2;
        int joint = rr.below(T);
        // a joint in the interior may move per variant; one in the band stays
        const bool joint_free = joint >= c.band + 1 && joint < T - c.band - 1;
        if (variant > 0 && joint_free) {
            FeatureRng rv = variant_rng(base, variant, 300 + static_cast<uint64_t>(r));
            joint = c.band + 1 + rv.below(T - 2 * c.band - 2);
        }
        const int y0 = r * ph;
        for (int x = 0; x < T; ++x) {
            for (int y = 0; y < ph - 1; ++y) f.at(x, y0 + y) = static_cast<uint8_t>(tone);
            f.at(x, y0 + ph - 1) = 1;  // seam
        }
        // lit top edge, broken in places (the same in every variant)
        FeatureRng rl = base.fork(40 + static_cast<uint64_t>(r));
        int run = 0;
        for (int x = 0; x < T; ++x) {
            if (run == 0) {
                const int len = 3 + rl.below(5);
                const bool on = rl.chance(0.6);
                run = on ? len : -len;
            }
            if (run > 0) {
                f.at(x, y0) = static_cast<uint8_t>(tone + 1);
                --run;
            } else {
                ++run;
            }
        }
        for (int y = 0; y < ph - 1; ++y) f.at(joint, y0 + y) = 1;
        if (ph - 1 >= 3) f.at(joint + 1, y0 + 1) = 1;  // a nail beside the joint
    }
    // grain: short darker dashes inside boards
    Spots spots;
    scatter(c, variant_rng(base, variant, 60), 4 * c.S * c.S, 4, 1, 3.0, spots, [&](int x, int y, FeatureRng& r) {
        const int len = 2 + r.below(3);
        if (wrapi(y, ph) == ph - 1 || wrapi(y, ph) == 0) return;  // not on seams or the lit edge
        for (int i = 0; i < len; ++i) {
            uint8_t& p = f.at(x + i, y);
            if (p == 3) p = 2;
            else if (p == 2) p = 1;
            else break;
        }
    });
    return f;
}

// ================================================ fills: side view ==

Fill fill_none(const Ctx& c, int, int) { return Fill(c.T, 0); }

// soil: like dirt, seen in section
Fill fill_soil(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("soil"));
    const std::vector<uint8_t> patch = ca_patches(c, base.fork(10), variant, 0.40, 3);
    for (int i = 0; i < T * T; ++i)
        if (patch[i]) f.s[i] = 2;
    static const int kRecipe[kVariants][3] = {{0, 2, 0}, {1, 2, 0}, {2, 1, 0}, {0, 2, 1}, {1, 1, 0}, {1, 0, 1}};  // stones, marks, cracks
    const int a = c.S * c.S;
    Spots spots;
    scatter(c, variant_rng(base, variant, 1), kRecipe[variant][2] * a, 6, 4, 6.0, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(3);
        const bool fl = r.chance(0.5);
        stamp(f, kCrack[k], x, y, fl);
    });
    scatter(c, variant_rng(base, variant, 2), kRecipe[variant][0] * a, 4, 3, 4.5, spots, [&](int x, int y, FeatureRng& r) {
        stamp(f, kPebble[r.below(4)], x, y, false);
    });
    scatter(c, variant_rng(base, variant, 3), kRecipe[variant][1] * a, 3, 2, 3.5, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(4);
        const bool fl = r.chance(0.5);
        stamp(f, kDirtMark[k], x, y, fl);
    });
    return f;
}

// deep soil: calmer, a few buried stones
Fill fill_deep(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("deep"));
    const std::vector<uint8_t> patch = ca_patches(c, base.fork(10), variant, 0.42, 4);
    for (int i = 0; i < T * T; ++i)
        if (patch[i]) f.s[i] = 2;
    static const int kRecipe[kVariants][2] = {{0, 1}, {0, 2}, {1, 1}, {0, 1}, {1, 0}, {0, 2}};  // stones, marks
    const int a = c.S * c.S;
    Spots spots;
    scatter(c, variant_rng(base, variant, 2), kRecipe[variant][0] * a, 4, 3, 5.0, spots, [&](int x, int y, FeatureRng& r) {
        stamp(f, kPebble[r.below(4)], x, y, false);
    });
    scatter(c, variant_rng(base, variant, 3), kRecipe[variant][1] * a, 3, 2, 4.0, spots, [&](int x, int y, FeatureRng& r) {
        const int k = r.below(4);
        const bool fl = r.chance(0.5);
        stamp(f, kDirtMark[k], x, y, fl);
    });
    return f;
}

// rock: layered strata. Broken, wandering dark lines run across the tile;
// the layer under each line catches the light; short cracks join them.
Fill fill_rock(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 3);
    const FeatureRng base(c.seed, salt("rock"));
    const std::vector<uint8_t> patch = ca_patches(c, base.fork(10), variant, 0.40, 3);
    for (int i = 0; i < T * T; ++i)
        if (patch[i]) f.s[i] = 2;
    // strata lines (the same in every variant: they cross the borders)
    const int lines = 3 * c.S;
    for (int k = 0; k < lines; ++k) {
        FeatureRng r = base.fork(20 + static_cast<uint64_t>(k));
        int y = (k * T) / lines + 1 + r.below(2);
        int x = r.below(T);
        int run = 0;
        bool on = true;
        const int y_start = y;
        for (int i = 0; i < T; ++i) {
            if (run == 0) {
                run = 3 + r.below(4);
                const int step = r.below(3) - 1;
                const bool gap = r.chance(0.22);
                on = !gap;
                // wander by a pixel, but come back so the line closes around the torus
                if (i > T - 5) y = y_start;
                else y = std::clamp(y + step, y_start - 1, y_start + 1);
            }
            --run;
            if (!on) continue;
            f.at(x + i, y) = 1;
            if (f.get(x + i, y + 1) != 1) f.at(x + i, y + 1) = 4;  // lit ledge under the line
        }
    }
    // cracks and chips inside the tile, per variant
    static const int kRecipe[kVariants] = {0, 1, 2, 1, 2, 3};
    Spots spots;
    scatter(c, variant_rng(base, variant, 1), kRecipe[variant] * c.S * c.S, 2, 4, 4.0, spots, [&](int x, int y, FeatureRng& r) {
        const int len = 2 + r.below(3);
        const bool lean = r.chance(0.5);
        for (int i = 0; i < len; ++i) f.at(x + (lean && i >= len / 2 ? 1 : 0), y + i) = 1;
    });
    return f;
}

// brick: running bond, 1 px mortar. Not every brick is outlined: some are
// fused with their neighbour, some are chipped, a few are lighter or darker.
Fill fill_brick(const Ctx& c, int variant, int) {
    const int T = c.T;
    Fill f(T, 1);
    const FeatureRng base(c.seed, salt("brick"));
    const int bh = 4 * c.S, bw = 8 * c.S;
    for (int row = 0; row < T / bh; ++row)
        for (int col = 0; col < T / bw; ++col) {
            const int x0 = col * bw + (row % 2 ? bw / 2 : 0), y0 = row * bh;
            const bool inner = x0 >= c.band && x0 + bw <= T - c.band && y0 >= c.band && y0 + bh <= T - c.band;
            const uint64_t id = static_cast<uint64_t>(row) * 16 + col;
            FeatureRng r = (inner && variant > 0) ? variant_rng(base, variant, id) : base.fork(100 + id);
            const double u = r.uniform();
            const int tone = u < 0.6 ? 3 : (u < 0.88 ? 2 : 4);
            const bool lit = r.chance(0.55);
            const bool fused = r.chance(0.14);
            const int chip = r.below(8);  // 0..3: a chipped corner
            for (int j = 0; j < bh - 1; ++j)
                for (int i = 0; i < bw; ++i) {
                    if (i == bw - 1 && !fused) continue;  // mortar joint
                    int t = tone;
                    if (j == 0 && lit && i < bw - 2) t += 1;
                    if (j == bh - 2 && bh > 3) t -= (tone > 2 ? 1 : 0);
                    f.at(x0 + i, y0 + j) = static_cast<uint8_t>(std::clamp(t, 1, 4));
                }
            if (chip == 0) f.at(x0, y0) = 1;
            if (chip == 1) f.at(x0 + bw - 2, y0) = 1;
            if (chip == 2) f.at(x0, y0 + bh - 2) = 1;
            if (chip == 3) f.at(x0 + bw - 2, y0 + bh - 2) = 1;
        }
    return f;
}

}  // namespace

int pick_variant(uint64_t h) {
    const int u = static_cast<int>(mix64(h) % 100);
    return u < 30 ? 0 : (u < 56 ? 1 : (u < 70 ? 2 : (u < 88 ? 3 : (u < 94 ? 4 : 5))));
}

const FillFn kFillFn[kMatCount] = {fill_grass, fill_dirt, fill_sand, fill_water, fill_cobble, fill_planks, fill_none,
                                   fill_soil,  fill_deep, fill_rock, fill_brick, fill_planks, fill_brick};

}  // namespace spritegen::tiles
