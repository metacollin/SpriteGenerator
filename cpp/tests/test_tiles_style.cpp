// Tile generator checks for the styles that seeds choose (see style.hpp):
//  * style_choice: the classic style (style 0) gives the inks of the tiles as
//    they were before there were styles, to the bit; a style is the same
//    every time it is asked for, and the same whether a tint names it or its
//    seed does; over forty seeds the styles differ clearly (the hue of the
//    grass, how many tufts the grass has, how large the cobbles are, how many
//    trees stand in groves), every one of them is a look of its own (far from
//    the classic look on a contact sheet), and they stay within bounds: every ramp still runs
//    from dark to light, every biome stays what it is (snow white, frost
//    pale, autumn gold, the ashlands dark), and most of a map stays calm
//  * style_maps: the tiles of every style fit together, at every size of
//    tile and for several stacks; a map says which style it is drawn in and
//    reads back from text with it; a baked map is the map drawn whole, in a
//    style and with buildings; the JSON of a baked map says its style
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

OkLch lch_of(uint32_t colour) { return to_lch(rgba_to_oklab(colour)); }

// The inks of every material of a tint, hashed as the golden table does it.
uint64_t inks_hash(const Tint& t) {
    uint64_t h = 1469598103934665603ULL;
    for (const Material& m : materials())
        for (const Ramp& ramp : m.inks(t).ramps)
            for (const uint32_t tone : ramp) {
                const int64_t v = tone;
                h = sgtest::fnv64(&v, sizeof v, h);
            }
    return h;
}

// The mean hue of a ramp, in degrees.
double mean_hue(const Ramp& r) {
    double a = 0, b = 0;
    for (const uint32_t tone : r) {
        const OkLab lab = rgba_to_oklab(tone);
        a += lab.a;
        b += lab.b;
    }
    const double h = std::atan2(b, a) * 180.0 / 3.14159265358979323846;
    return h < 0 ? h + 360 : h;
}

// How many tufts the grass of a style draws on a torus: each has one root, in the darkest tone of the cool green.
int tufts_of(const Style* style) {
    TorusLayout L(160, 160, 9, 32);
    Where where;
    where.style = style;
    const Canvas c = draw_grass(L, where);
    int n = 0;
    for (const Ink& ink : c.px) n += ink.ramp == 2 && ink.tone == 2 && ink.kind == kCrisp;
    return n;
}

double hashed(uint64_t seed, int i, int j) {
    return FeatureRng(seed, salt("style_test")).fork(static_cast<uint64_t>(i + 64) * 4096 + static_cast<uint64_t>(j + 64)).uniform();
}

double rolling(uint64_t seed, double x, double y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const double tx = x - ix, ty = y - iy;
    const double a = hashed(seed, ix, iy), b = hashed(seed, ix + 1, iy), c = hashed(seed, ix, iy + 1), d = hashed(seed, ix + 1, iy + 1);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}

// A map of rolling country over all the grounds of a stack of n.
TileMap country(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const double v = 0.6 * rolling(seed, i / 2.2, j / 2.2) + 0.4 * rolling(seed + 77, i / 1.2 + 9, j / 1.2 + 5);
            m.at(i, j) = static_cast<uint8_t>(std::clamp(static_cast<int>((v - 0.15) / 0.7 * n), 0, n - 1));
        }
    return m;
}

// Styles that turn the knobs that shape the tiles furthest, of the first few hundred seeds: borders that
// wander most and least, the largest and the smallest masses of tone, small and large cobbles, the
// widest spread of tones, the largest and the smallest clumps.
std::vector<uint64_t> extreme_styles() {
    struct Pick {
        double (*of)(const Style&);
        bool most;
        uint64_t best = 0;
        double value = 0;
    };
    std::vector<Pick> picks = {
        {[](const Style& s) { return s.wander; }, true},       {[](const Style& s) { return s.wander; }, false},
        {[](const Style& s) { return s.masses; }, true},       {[](const Style& s) { return s.masses; }, false},
        {[](const Style& s) { return s.cobble_size; }, true},  {[](const Style& s) { return s.cobble_size; }, false},
        {[](const Style& s) { return s.tone_spread; }, true},  {[](const Style& s) { return s.cobble_round; }, false},
    };
    for (uint64_t n = 1; n <= 300; ++n) {
        const Style s = make_style(n);
        for (Pick& p : picks) {
            const double v = p.of(s);
            if (p.best == 0 || (p.most ? v > p.value : v < p.value)) p.best = n, p.value = v;
        }
    }
    std::vector<uint64_t> out;
    for (const Pick& p : picks) out.push_back(p.best);
    return out;
}

struct Stack {
    const char* name;
    std::vector<Ground> (*grounds)();
};

// How a map looks on a contact sheet, half a tile at a time: the mean colour
// of every half tile, and how far its lightness spreads (the mean distance of
// a pixel's lightness from the mean).
struct Block {
    OkLab mean{0, 0, 0};
    double spread = 0;
};
std::vector<Block> at_a_glance(const Image& img, int B) {
    std::vector<Block> out;
    for (int by = 0; by + B <= img.height; by += B)
        for (int bx = 0; bx + B <= img.width; bx += B) {
            Block b;
            for (int y = by; y < by + B; ++y)
                for (int x = bx; x < bx + B; ++x) {
                    const OkLab c = rgba_to_oklab(img.get(x, y));
                    b.mean.L += c.L, b.mean.a += c.a, b.mean.b += c.b;
                }
            b.mean.L /= B * B, b.mean.a /= B * B, b.mean.b /= B * B;
            for (int y = by; y < by + B; ++y)
                for (int x = bx; x < bx + B; ++x) b.spread += std::fabs(rgba_to_oklab(img.get(x, y)).L - b.mean.L);
            b.spread /= B * B;
            out.push_back(b);
        }
    return out;
}
// How far apart two maps look: per half tile, the distance of the mean colours and the difference of the spreads.
double look_distance(const std::vector<Block>& a, const std::vector<Block>& b) {
    double d = 0;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) d += delta_e(a[i].mean, b[i].mean) + std::fabs(a[i].spread - b[i].spread);
    return d / static_cast<double>(std::max<std::size_t>(1, a.size()));
}

bool same(const Recolour& a, const Recolour& b) {
    return a.hue == b.hue && a.chroma == b.chroma && a.light == b.light && a.contrast == b.contrast && a.tint == b.tint && a.tint_hue == b.tint_hue;
}

// Every knob of two styles alike.
bool same(const Style& a, const Style& b) {
    return a.number == b.number && a.lean == b.lean && a.first == b.first && a.second == b.second && a.third == b.third && a.share == b.share &&
           a.third_share == b.third_share && a.shadow == b.shadow && a.relief == b.relief && a.blades == b.blades && a.conifers == b.conifers &&
           a.bushes == b.bushes &&
           same(a.greens, b.greens) && same(a.soil, b.soil) &&
           same(a.stone, b.stone) && same(a.wood, b.wood) && same(a.water, b.water) && same(a.brick, b.brick) && same(a.metal, b.metal) && same(a.rust, b.rust) &&
           same(a.dye, b.dye) && same(a.bloom, b.bloom) && a.mood == b.mood && a.masses == b.masses && a.tone_spread == b.tone_spread && a.tufts == b.tufts &&
           a.flowers == b.flowers && a.pebbles == b.pebbles && a.grit == b.grit && a.shells == b.shells && a.twigs == b.twigs && a.cobble_size == b.cobble_size &&
           a.cobble_round == b.cobble_round && a.wander == b.wander && a.trees == b.trees && a.rocks == b.rocks && a.grasses == b.grasses && a.dry_grass == b.dry_grass &&
           a.water_plants == b.water_plants && a.clump == b.clump;
}

}  // namespace

TEST_SUITE(style_choice) {
    // ---- the classic style: every knob at rest
    const Style& classic = classic_style();
    CHECK(classic.classic() && classic.number == 0 && style_name(classic) == "classic", "the classic style is not at rest: %s", style_name(classic).c_str());
    for (const Recolour* r : {&classic.greens, &classic.soil, &classic.stone, &classic.wood, &classic.water, &classic.brick, &classic.metal, &classic.rust,
                              &classic.dye, &classic.bloom})
        CHECK(r->neutral(), "the classic style recolours a family");
    CHECK(classic.lean == (std::array<double, kAxes>{}) && classic.shadow == 1 && classic.relief == 0 && classic.blades == 0 && classic.conifers == 1 &&
              classic.bushes == 1 && classic.mood == 0 && classic.masses == 0 && classic.tone_spread == 1 && classic.tufts == 1 && classic.flowers == 1 && classic.pebbles == 1 &&
              classic.grit == 1 && classic.shells == 1 && classic.twigs == 1 && classic.cobble_size == 1 && classic.cobble_round == 0 && classic.wander == 1 &&
              classic.trees == 1 && classic.rocks == 1 && classic.grasses == 1 && classic.dry_grass == 1 && classic.water_plants == 1 && classic.clump == 1,
          "the classic style turns a knob");
    CHECK(&style_of(Tint{3, 17, 0}) == &classic && &style_of(Tint{0, 0}) == &classic && make_style(0).classic(), "style 0, or the style of seed 0, is not the classic one");

    // ---- style 0 gives the inks as they were before there were styles, to the bit (the hashes of seed 1,
    // as the golden table had them)
    const uint64_t kInks[] = {0x513ae2524622e510ULL, 0xebcb03c8a76717d3ULL, 0xf14432eb74342bfcULL, 0xf92d21969db574cfULL, 0xb5816049a0ef96a7ULL,
                              0xd531d05936b5af36ULL, 0xd9e7ab5fba8af358ULL, 0x7de3dd9d2e438541ULL, 0x2760a9e577d2c358ULL};
    const int count = static_cast<int>(builtin_biomes().size());
    CHECK(count == 9, "%d biomes", count);
    for (int b = 0; b < count && b < 9; ++b) {
        CHECK(inks_hash(Tint{b, 1, 0}) == kInks[b], "%s: the inks of the classic style are not those of before", builtin_biomes()[static_cast<std::size_t>(b)].name);
        // ... and a style moves them
        CHECK(inks_hash(Tint{b, 1}) != kInks[b] && inks_hash(Tint{b, 1, 5}) != kInks[b], "%s: a style leaves every ink alone", builtin_biomes()[static_cast<std::size_t>(b)].name);
    }
    // the classic style of any seed is that seed's classic inks: the hue still moves a little with the seed
    for (uint64_t s = 2; s <= 6; ++s)
        for (const Material& m : materials()) CHECK(m.inks(Tint{0, s, 0}).ramps.size() == m.inks(Tint{0, s}).ramps.size(), "%s: the ramps of a style are not those of its world", m.name);

    // ---- a style is the same every time, and the same whether a tint names it or its seed does
    std::vector<Style> styles;
    for (uint64_t s = 1; s <= 40; ++s) {
        const Tint tint{0, s};
        const Style& by_seed = style_of(tint);
        CHECK(&by_seed == &style_of(Tint{4, 7, static_cast<int64_t>(s)}) && &by_seed == &style_of(Tint{2, s, -1}), "style %llu: not the same for its seed and by its number",
              static_cast<unsigned long long>(s));
        const Style again = make_style(s);
        CHECK(same(again, by_seed) && by_seed.number == s && style_number(Tint{0, s}) == s && style_number(Tint{0, 7, static_cast<int64_t>(s)}) == s,
              "style %llu: made anew, it is another", static_cast<unsigned long long>(s));
        // much of one archetype, clearly one of another axis, less of a third, a little of the other two
        const int a1 = static_cast<int>(by_seed.first) / 2, a2 = static_cast<int>(by_seed.second) / 2, a3 = static_cast<int>(by_seed.third) / 2;
        double others = 0;
        for (int a = 0; a < kAxes; ++a)
            if (a != a1 && a != a2 && a != a3) others = std::max(others, std::fabs(by_seed.lean[static_cast<std::size_t>(a)]));
        CHECK(!by_seed.classic() && a1 != a2 && a2 != a3 && a1 != a3 && std::fabs(by_seed.lean[static_cast<std::size_t>(a1)]) >= 0.75 && by_seed.share >= 0.45 &&
                  by_seed.share <= 0.8 && by_seed.third_share >= 0.25 && by_seed.third_share <= 0.5 && others <= 0.25,
              "style %llu blends %s, %s and %s (%.2f, %.2f), and leans %.2f on the others", static_cast<unsigned long long>(s), archetype_name(by_seed.first),
              archetype_name(by_seed.second), archetype_name(by_seed.third), by_seed.share, by_seed.third_share, others);
        styles.push_back(by_seed);
    }
    // a map keeps its look while its seed lays it out anew: the inks of style 5 at seeds 3 and 30 differ by the seed's small shift of hue alone
    {
        double most = 0;
        for (const Material& m : materials()) {
            const Inks a = m.inks(Tint{0, 3, 5}), b = m.inks(Tint{0, 30, 5});
            for (std::size_t r = 0; r < a.ramps.size() && r < b.ramps.size(); ++r)
                most = std::max(most, delta_e(rgba_to_oklab(a.ramps[r][kMidTone]), rgba_to_oklab(b.ramps[r][kMidTone])));
        }
        CHECK(most < 0.08, "style 5 at two seeds: the inks move by %.3f", most);
    }

    // ---- over forty seeds the styles differ clearly
    double lo_hue = 360, hi_hue = 0;
    for (uint64_t s = 1; s <= 40; ++s) {
        const double h = mean_hue(grass_inks(Tint{0, s}).ramps[0]);
        lo_hue = std::min(lo_hue, h);
        hi_hue = std::max(hi_hue, h);
    }
    CHECK(hi_hue - lo_hue >= 20, "over forty seeds the grass spans %.1f degrees of hue (%.1f to %.1f)", hi_hue - lo_hue, lo_hue, hi_hue);
    int fewest = 1 << 30, most = 0;
    const int tufts_classic = tufts_of(nullptr);
    for (const Style& s : styles) {
        const int n = tufts_of(&s);
        fewest = std::min(fewest, n);
        most = std::max(most, n);
    }
    CHECK(tufts_classic > 20 && fewest * 2 <= most && fewest < tufts_classic && most > tufts_classic, "tufts: %d classic, %d to %d in forty styles", tufts_classic,
          fewest, most);
    // cobbles of three sizes on 32-pixel tiles, and the knobs that shape the tiles at both ends of their ranges
    {
        std::set<int> counts;
        const Staging g = staging_for(32);
        for (const Style& s : styles) {
            StagedSource source(g, 3);
            StagedLayout layout(source, salt("cobble"), hashed_codes(2, 2, false, g, 3));
            Where where;
            where.style = &s;
            const Stones st = cobble_pieces(layout, where);
            std::set<uint16_t> seen(st.labels.v.begin(), st.labels.v.end());
            counts.insert(static_cast<int>(seen.size()));
        }
        CHECK(counts.size() >= 3, "the cobbles of forty styles come in %zu sizes", counts.size());
        double wander_lo = 9, wander_hi = 0, masses_lo = 9, masses_hi = -9, trees_lo = 9, trees_hi = 0;
        for (const Style& s : styles) {
            wander_lo = std::min(wander_lo, s.wander), wander_hi = std::max(wander_hi, s.wander);
            masses_lo = std::min(masses_lo, s.masses), masses_hi = std::max(masses_hi, s.masses);
            trees_lo = std::min(trees_lo, s.trees), trees_hi = std::max(trees_hi, s.trees);
        }
        CHECK(wander_lo < 0.75 && wander_hi > 1.3 && masses_lo < -0.4 && masses_hi > 0.5 && trees_lo < 0.8 && trees_hi > 1.2,
              "the knobs of forty styles: wander %.2f to %.2f, masses %.2f to %.2f, trees %.2f to %.2f", wander_lo, wander_hi, masses_lo, masses_hi, trees_lo, trees_hi);
    }
    // ---- every style is a look of its own: a piece of the village on 16-pixel tiles, seen as on a contact sheet
    // (half a tile at a time), is far from the classic look in every one of forty styles. (When styles had three
    // axes, and moved the colours less, the least of these distances was 0.0412; the median now is about 0.065, and
    // the least, with plants as records, 0.0449.)
    {
        MapSpec whole;
        CHECK(sample_map("village", 1, whole), "the village");
        MapSpec piece = whole;
        piece.lines.clear();  // (the ground alone)
        piece.poles.clear();
        const int i0 = 4, j0 = 2;
        piece.W = 11;
        piece.H = 8;
        piece.tile = 16;
        piece.layers[0].ground.clear();
        for (int j = 0; j <= piece.H; ++j)
            for (int i = 0; i <= piece.W; ++i)
                piece.layers[0].ground.push_back(whole.layers[0].ground[static_cast<std::size_t>(j0 + j) * static_cast<std::size_t>(whole.W + 1) + static_cast<std::size_t>(i0 + i)]);
        piece.style = 0;
        const std::vector<Block> plain = at_a_glance(render_map(piece), 8);
        double least = 1;
        for (int64_t s = 1; s <= 40; ++s) {
            piece.style = s;
            const double d = look_distance(at_a_glance(render_map(piece), 8), plain);
            least = std::min(least, d);
            CHECK(d >= 0.044, "style %lld (%s) looks too much like the classic style: %.4f from it", static_cast<long long>(s), style_name(make_style(static_cast<uint64_t>(s))).c_str(), d);
        }
        CHECK(least > 0.0412, "the style that looks most like the classic one is %.4f from it", least);
    }
    // how many trees stand in the groves of a coast: the same map and its things in forty styles
    {
        MapSpec coast;
        CHECK(sample_map("coast", 21, coast), "the coast");
        coast.tile = 16;
        const std::vector<Ground> stack = stack_of(coast.layers[0].stack);
        const Grid grounds = Tiler(stack, staging_of(coast), Tint{0, 21, 0}, 21).grounds(tile_map(coast, 0));
        int least = 1 << 30, largest = 0;
        for (uint64_t s = 1; s <= 40; ++s) {
            const DetailSet set(View::top, Tint{0, 21, static_cast<int64_t>(s)}, 21, 16);
            int trees = 0;
            for (const Placed& p : set.scatter(grounds, stack, 21)) {
                const std::string& kind = set.details()[static_cast<std::size_t>(p.detail)].kind;
                trees += kind == "tree" || kind == "pine" || kind == "bare tree" || kind == "bush";
            }
            least = std::min(least, trees);
            largest = std::max(largest, trees);
        }
        CHECK(least > 0 && largest * 10 >= least * 15, "trees on the coast: %d to %d in forty styles", least, largest);
    }
    // ... and most of a map stays calm in every style and every biome: nothing stands on half of its tiles or more.
    // (What lies flat may lie all over it.)
    {
        const Staging g;
        const std::vector<Ground> coast = top_grounds(), village = village_grounds();
        for (uint64_t s = 1; s <= 12; ++s) {
            const Grid coast_grounds = Tiler(coast, g, Tint{0, 1, static_cast<int64_t>(s)}, 1).grounds(top_map(1, g));
            const Grid village_grounds = Tiler(village, g, Tint{0, 1, static_cast<int64_t>(s)}, 1).grounds(village_map(1, g));
            for (int b = 0; b < count; ++b) {
                const DetailSet set(View::top, Tint{b, 1, static_cast<int64_t>(s)}, 1);
                for (int which = 0; which < 2; ++which) {
                    const Grid& grounds = which ? village_grounds : coast_grounds;
                    const int W = grounds.w / g.T, H = grounds.h / g.T;
                    std::vector<int> per_tile(static_cast<std::size_t>(W) * H, 0);
                    for (const Placed& p : set.scatter(grounds, which ? village : coast, 1))
                        if (!set.details()[static_cast<std::size_t>(p.detail)].flat) ++per_tile[static_cast<std::size_t>(p.y / g.T) * W + p.x / g.T];
                    const int empty = static_cast<int>(std::count(per_tile.begin(), per_tile.end(), 0));
                    CHECK(empty * 2 >= W * H, "style %llu, %s, the %s: something stands on all but %d of %d tiles", static_cast<unsigned long long>(s),
                          builtin_biomes()[static_cast<std::size_t>(b)].name, which ? "village" : "coast", empty, W * H);
                }
            }
        }
    }

    // ---- within bounds: every ramp of every material in every biome still runs from dark to light, and spans
    // enough of it; what has no colour has none
    const std::vector<int> some = {1, 2, 3, 5, 8, 13, 21, 34};
    for (int b = 0; b < count; ++b)
        for (const int s : some) {
            const Tint tint{b, static_cast<uint64_t>(s)}, plain{b, static_cast<uint64_t>(s), 0};
            for (const Material& m : materials()) {
                const Inks mine = m.inks(tint), base = m.inks(plain);
                CHECK(mine.ramps.size() == base.ramps.size(), "%s, style %d, %s: %zu ramps, %zu classic", builtin_biomes()[static_cast<std::size_t>(b)].name, s, m.name, mine.ramps.size(),
                      base.ramps.size());
                for (std::size_t r = 0; r < mine.ramps.size() && r < base.ramps.size(); ++r) {
                    const bool clear = (base.ramps[r][kMidTone] >> 24) == 0;
                    CHECK(((mine.ramps[r][kMidTone] >> 24) == 0) == clear, "%s, style %d, %s ramp %zu: open air has a colour, or the other way round",
                          builtin_biomes()[static_cast<std::size_t>(b)].name, s, m.name, r);
                    if (clear) continue;
                    double least = 1.0;
                    for (int t = 1; t < kTones; ++t)
                        least = std::min(least, rgba_to_oklab(mine.ramps[r][static_cast<std::size_t>(t)]).L - rgba_to_oklab(mine.ramps[r][static_cast<std::size_t>(t - 1)]).L);
                    const double span = rgba_to_oklab(mine.ramps[r][kTones - 1]).L - rgba_to_oklab(mine.ramps[r][0]).L;
                    // ... and moves its colour no more than a style should: within the gamut that the classic ramp keeps to
                    const OkLch c = lch_of(mine.ramps[r][kMidTone]), k = lch_of(base.ramps[r][kMidTone]);
                    CHECK(least > 0.004 && span > 0.12 && std::fabs(c.L - k.L) < 0.075 && c.C <= k.C * 1.85 + 0.02,
                          "%s, style %d, %s ramp %zu: steps of %.4f, a span of %.3f; lightness %.3f (classic %.3f), chroma %.3f (classic %.3f)",
                          builtin_biomes()[static_cast<std::size_t>(b)].name, s, m.name, r, least, span, c.L, k.L, c.C, k.C);
                }
            }
        }
    // ---- every biome stays what it is
    struct Mark {
        const char* biome;
        const char* material;
        int ramp;
        double light_min, light_max, chroma_min, chroma_max, hue_min, hue_max;  // any hue if both are 0
    };
    const Mark marks[] = {
        {"frost", "sand", 0, 0.82, 0.95, 0.00, 0.05, 0, 0},       // snow
        {"frost", "grass", 0, 0.70, 0.86, 0.00, 0.065, 0, 0},     // rime
        {"frost", "water", 0, 0.34, 0.55, 0.03, 0.11, 205, 265},  // dark
        {"autumn", "grass", 0, 0.58, 0.75, 0.07, 0.16, 65, 128},  // gold (the seed alone moves it from 79 to 115)
        {"savanna", "dirt", 0, 0.52, 0.69, 0.07, 0.16, 20, 60},   // red earth
        {"swamp", "water", 0, 0.37, 0.57, 0.02, 0.10, 130, 190},  // tea
        {"ashlands", "grass", 0, 0.46, 0.66, 0.00, 0.045, 0, 0},  // ash
        {"ashlands", "sand", 0, 0.34, 0.53, 0.00, 0.045, 0, 0},   // black sand
        {"twilight", "water", 0, 0.33, 0.51, 0.06, 0.17, 255, 310},
        {"lagoon", "water", 0, 0.61, 0.78, 0.07, 0.17, 180, 230},
    };
    for (uint64_t s = 1; s <= 40; ++s) {
        for (const Mark& k : marks) {
            const OkLch c = lch_of(find_material(k.material)->inks(Tint{find_biome(k.biome), s}).ramps[static_cast<std::size_t>(k.ramp)][kMidTone]);
            const double hue = c.h * 360.0;
            const bool hue_ok = (k.hue_min == 0 && k.hue_max == 0) || (hue >= k.hue_min && hue <= k.hue_max);
            CHECK(c.L >= k.light_min && c.L <= k.light_max && c.C >= k.chroma_min && c.C <= k.chroma_max && hue_ok, "style %llu, %s, %s: lightness %.3f, chroma %.3f, hue %.0f",
                  static_cast<unsigned long long>(s), k.biome, k.material, c.L, c.C, hue);
        }
        // snow that lies keeps its white in every biome and style; so do foam and the glow of lava
        for (int b = 0; b < count; ++b) {
            const Inks snow = snow_inks(Tint{b, s}), plain = snow_inks(Tint{b, s, 0});
            CHECK(snow.ramps[0] == plain.ramps[0] && snow.ramps[1] == plain.ramps[1], "style %llu, %s: the snow is not white as it was", static_cast<unsigned long long>(s),
                  builtin_biomes()[static_cast<std::size_t>(b)].name);
            const Inks lava = lava_inks(Tint{b, s}), lava_plain = lava_inks(Tint{b, s, 0});
            CHECK(lava.ramps[1] == lava_plain.ramps[1] && water_inks(Tint{b, s}).ramps[2] == water_inks(Tint{b, s, 0}).ramps[2],
                  "style %llu, %s: the glow of the lava or the foam has another colour", static_cast<unsigned long long>(s), builtin_biomes()[static_cast<std::size_t>(b)].name);
        }
    }
}

TEST_SUITE(style_maps) {
    // ---- the tiles of every style fit together: at every size, for several stacks, with the styles that
    // turn the knobs that shape the tiles furthest
    const std::vector<uint64_t> extremes = extreme_styles();
    const Stack stacks[] = {{"top", top_grounds}, {"raised", raised_grounds}, {"woods", woods_grounds}, {"village", village_grounds},
                            {"badlands", badlands_grounds}, {"winter", winter_grounds}, {"side", side_grounds}};
    int k = 0;
    for (const int T : tile_sizes()) {
        const Staging staged = staging_for(T);
        for (const Stack& st : stacks) {
            const std::vector<Ground> stack = st.grounds();
            Staging g = staged;
            if (stack[0].air) g.codes = 6;
            const uint64_t seed = 61 + static_cast<uint64_t>(k);
            const uint64_t style = extremes[static_cast<std::size_t>(k) % extremes.size()];
            ++k;
            TileMap m = country(6, 5, g, seed, static_cast<int>(stack.size()));
            fit_codes(m, stack, g);
            const int weather = k % 3;
            Tiler tiler(weathered(stack, weather), g, Tint{static_cast<int>(seed % 9), seed, static_cast<int64_t>(style)}, seed);
            for (int f = 0; f < std::min(tiler.frames(), 2); ++f) {
                const int frame = f * 3;
                const long diff = differing_pixels(tiler.render(m, frame), tiler.assemble(m, frame));
                CHECK(diff == 0, "%s at %d in style %llu (%s), weather %d, frame %d: %ld pixels differ between the map and its tiles", st.name, T,
                      static_cast<unsigned long long>(style), style_name(make_style(style)).c_str(), weather, frame, diff);
            }
        }
    }
    // the cobbles that a caller lays out in the style of a tiler lie where the tiler draws them
    {
        const Staging g = staging_for(32);
        const std::vector<Ground> stack = top_grounds();
        for (const uint64_t style : {extremes[4], extremes[5]}) {
            TileMap m(4, 3, g, 9);
            for (int j = 0; j <= m.H; ++j)
                for (int i = 0; i <= m.W; ++i) m.at(i, j) = hashed(9, i / 2, j / 2) < 0.5 ? 4 : 5;
            const Tint tint{0, 9, static_cast<int64_t>(style)};
            Tiler tiler(stack, g, tint, 9);
            const Grid gr = tiler.grounds(m);
            StagedSource source(g, 9);
            StagedLayout layout(source, salt("cobble"), m.codes);
            Where where;
            where.style = &style_of(tint);
            const Stones st = cobble_pieces(layout, where);
            std::vector<int> shown(st.id.size(), 0), hidden(st.id.size(), 0);
            for (int y = 0; y < gr.h; ++y)
                for (int x = 0; x < gr.w; ++x) {
                    const uint16_t stone = st.labels.get(x + g.band, y + g.band);
                    if (Labels::region(stone)) (gr.get(x, y) == 5 ? shown : hidden)[stone]++;
                }
            long cut = 0;
            for (std::size_t s = 1; s < shown.size(); ++s) cut += shown[s] > 0 && hidden[s] > 0;
            CHECK(cut == 0, "style %llu: %ld stones are cut by the border", static_cast<unsigned long long>(style), cut);
        }
    }

    // ---- a map says its style, and reads back from text with it
    MapSpec spec;
    CHECK(sample_map("village", 4, spec) && spec.style == -1, "a sample map is in the style of its seed");
    std::string why;
    CHECK(write_map(spec).find("\nstyle") == std::string::npos, "a map in the style of its seed says nothing of it");
    for (const int64_t style : {int64_t{0}, int64_t{1}, int64_t{12}, int64_t{987654321}}) {
        MapSpec styled = spec;
        styled.style = style;
        const std::string text = write_map(styled);
        const std::string line = style == 0 ? "\nstyle classic\n" : "\nstyle " + std::to_string(style) + "\n";
        CHECK(text.find(line) != std::string::npos, "the map in style %lld does not say so", static_cast<long long>(style));
        MapSpec back;
        CHECK(read_map(text, back, why) && back.style == style && write_map(back) == text, "the map in style %lld does not read back: %s", static_cast<long long>(style),
              why.c_str());
        CHECK(check_map(styled, why), "the map in style %lld is refused: %s", static_cast<long long>(style), why.c_str());
    }
    {
        MapSpec back;
        CHECK(read_map("view top\nstyle 0\nlayer top\n44\n44\n", back, why) && back.style == 0, "style 0 is not the classic style: %s", why.c_str());
        for (const char* bad : {"style -1", "style warm", "style", "style 1.5", "style 99999999999999999999"}) {
            const std::string text = std::string("view top\n") + bad + "\nlayer top\n44\n44\n";
            CHECK(!read_map(text, back, why), "'%s' is read", bad);
        }
        MapSpec odd = spec;
        odd.style = -2;
        CHECK(!check_map(odd, why) && why.find("style") != std::string::npos, "a style of -2 passes: %s", why.c_str());
    }

    // ---- a baked map is the map drawn whole, in a style; its JSON says which
    {
        MapSpec village;
        CHECK(sample_map("village", 6, village), "the village");
        village.tile = 24;
        village.style = 5;
        const Baked b = bake(village);
        CHECK(b.style == 5 && baked_json(b, "v").find("\"style\": 5,") != std::string::npos, "the JSON of a map in style 5 does not say so");
        for (const int f : {0, 3}) CHECK(differing_pixels(b.picture(f), render_map(village, f)) == 0, "the village in style 5, frame %d: the baked map is not the map", f);
        // the same map in the classic style is another picture, and its JSON is as it was
        MapSpec plain = village;
        plain.style = 0;
        const Baked c = bake(plain);
        CHECK(baked_json(c, "v").find("\"style\"") == std::string::npos, "the JSON of a classic map says a style");
        CHECK(differing_pixels(c.picture(0), b.picture(0)) * 4 > static_cast<long>(b.picture(0).width) * b.picture(0).height, "style 5 looks like the classic style");
        // in the style of its seed, it says the seed
        MapSpec own = village;
        own.style = -1;
        CHECK(baked_json(bake(own), "v").find("\"style\": 6,") != std::string::npos, "the JSON of a map in the style of seed 6 does not say so");
    }
    // ... also with a building (on 16-pixel tiles), whose colours follow the style
    {
        MapSpec town;
        const char* const kTown =
            "view top\n"
            "tile 16\n"
            "seed 3\n"
            "style 11\n"
            "layer town\n"
            "2222222222\n"
            "2222222222\n"
            "2222222222\n"
            "2222222222\n"
            "2222222222\n"
            "2222222222\n"
            "2222222222\n"
            "1111333311\n"
            "1111333311\n"
            "building house 1 1 5 6\n";
        CHECK(read_map(kTown, town, why) && town.style == 11, "the town does not read: %s", why.c_str());
        const Baked b = bake(town);
        CHECK(b.buildings.size() == 1 && b.style == 11, "the town has %zu buildings", b.buildings.size());
        CHECK(differing_pixels(b.picture(0), render_map(town, 0)) == 0, "the town in style 11: the baked map is not the map");
        const Tint styled = tint_of(town), plain{styled.biome, styled.seed, 0};
        CHECK(differing_pixels(draw_buildings(town.buildings, town.W, town.H, styled, town.seed, town.weather, 0, town.tile),
                               draw_buildings(town.buildings, town.W, town.H, plain, town.seed, town.weather, 0, town.tile)) > 0,
              "the building of the town in style 11 has the colours of the classic style");
    }
}
