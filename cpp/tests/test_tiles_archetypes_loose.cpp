// Tile generator checks for the loose mode (see archetypes.hpp and style.hpp):
//  * archetypes_loose: freedom 0 draws as today, to the bit (the inks of 40
//    seeds in every built-in biome; the knobs of the style); the rules of
//    legibility hold at freedom 0.25, 0.5, 0.75 and 1 for 100 seeds in every
//    built-in biome, in the classic style and in the loose style of the seed;
//    the knobs stay within the widened ranges, and the ranges widen; a loose
//    style says how it was made in words that read back; how far the look
//    moves from freedom 0 (the mean distance of the key colours) grows with
//    the freedom; maps with freedom read back and draw the same, the baked
//    map is the map drawn whole, and its JSON says the freedom
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/legibility.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

bool same_bits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

// The inks of every material of a tint, hashed.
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

// A map of one tile, enough for a tint.
MapSpec tiny(const char* biome, uint64_t seed, Freedom f) {
    MapSpec spec;
    spec.biome = biome;
    spec.seed = seed;
    spec.freedom = f;
    spec.W = spec.H = 1;
    spec.layers = {{"top", {4, 4, 4, 4}}};
    return spec;
}

// The key colours of a tint: the grounds, the crowns, the flowers.
std::vector<OkLab> keys(const Tint& t) {
    std::vector<OkLab> out;
    const struct {
        const char* material;
        int ramp;
    } kKeys[] = {{"grass", 0}, {"grass", 4}, {"grass", 5}, {"dirt", 0}, {"sand", 0}, {"water", 0}, {"cobble", 1}, {"hedge", 0}, {"planks", 1}, {"thatch", 0}};
    for (const auto& k : kKeys) out.push_back(rgba_to_oklab(find_material(k.material)->inks(t).ramps[static_cast<std::size_t>(k.ramp)][kMidTone]));
    return out;
}

const char* const kPond =
    "view top\n"
    "seed 3\n"
    "weather 1\n"
    "layer top\n"
    "4444444\n"
    "4422244\n"
    "4211024\n"
    "4221224\n"
    "4433355\n"
    "4436655\n";

}  // namespace

TEST_SUITE(archetypes_loose) {
    std::string why;
    const int count = static_cast<int>(builtin_biomes().size());
    // ---- freedom 0 draws as today, to the bit
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        for (int b = 0; b < count; ++b) {
            const MapSpec plain = tiny(builtin_biomes()[static_cast<std::size_t>(b)].name, seed, Freedom{});
            const Tint t = tint_of(plain);
            CHECK(t.biome == b && t.style == -1 && t.seed == seed, "freedom 0: the tint of %s, seed %llu, is another", plain.biome.c_str(), static_cast<unsigned long long>(seed));
            CHECK(inks_hash(t) == inks_hash(Tint{b, seed}), "freedom 0: the inks of %s, seed %llu, are not today's", plain.biome.c_str(), static_cast<unsigned long long>(seed));
        }
        const Style a = make_style(seed), b = loose_style(seed, 0);
        const Knobs ka = style_knobs(seed), kb = style_knobs(seed, 0);
        int off = 0;
        for (int n = 0; n < kKnobs; ++n) off += !same_bits(ka[static_cast<std::size_t>(n)], kb[static_cast<std::size_t>(n)]);
        CHECK(off == 0 && b.made.empty() && b.number == seed && same_bits(a.greens.chroma, b.greens.chroma) && same_bits(a.trees, b.trees) && same_bits(a.soil.light, b.soil.light),
              "style %llu at freedom 0 is not the style of seed %llu", static_cast<unsigned long long>(seed), static_cast<unsigned long long>(seed));
    }
    CHECK(loose_style(0, 1).classic(), "the classic style at freedom 1 is not classic");

    // ---- the rules hold at every freedom, for 100 seeds in every built-in biome: in the classic style and in the loose one
    {
        int looks = 0, failing = 0;
        for (const double f : {0.25, 0.5, 0.75, 1.0})
            for (int b = 0; b < count; ++b)
                for (uint64_t seed = 1; seed <= 100; ++seed) {
                    const MapSpec spec = tiny(builtin_biomes()[static_cast<std::size_t>(b)].name, seed, Freedom{f, f});
                    const Tint t = tint_of(spec);
                    ++looks;
                    for (const Tint& tried : {Tint{t.biome, seed, 0}, t}) {
                        const std::vector<RuleCheck> fails = rule_failures(tried);
                        failing += !fails.empty();
                        for (const RuleCheck& c : fails)
                            CHECK(false, "%s at freedom %g, seed %llu, in the %s style: %s", spec.biome.c_str(), f, static_cast<unsigned long long>(seed), tried.style == 0 ? "classic" : "loose",
                                  c.text().c_str());
                    }
                    // the biome is registered once, named after how it was made
                    CHECK(tint_of(spec).biome == t.biome && tint_of(spec).style == t.style, "%s at freedom %g, seed %llu: two numbers", spec.biome.c_str(), f, static_cast<unsigned long long>(seed));
                    if (seed == 1)
                        CHECK(std::string(biome_of(t).name) == spec.biome + ", freedom " + write_freedom(Freedom{f, f}) + ", seed 1", "%s at freedom %g is named %s", spec.biome.c_str(), f,
                              biome_of(t).name);
                }
        CHECK(looks == 4 * count * 100 && failing == 0, "%d loose looks, %d failing", looks, failing);
        // at freedom 1 the biome is the generated one over its world: a built-in biome of that world gives the same colours
        const Tint a = tint_of(tiny("autumn", 7, Freedom{1, 0})), b = tint_of(tiny("temperate", 7, Freedom{1, 0}));
        CHECK(grass_inks(a).ramps == grass_inks(b).ramps && water_inks(a).ramps == water_inks(b).ramps, "at freedom 1 autumn and temperate of seed 7 are not one biome");
    }

    // ---- the knobs stay within the widened ranges, and the ranges widen
    {
        int beyond = 0;
        for (const double f : {0.25, 0.5, 1.0})
            for (uint64_t seed = 1; seed <= 200; ++seed) {
                const Knobs k = style_knobs(seed, f);
                for (int n = 0; n < kKnobs; ++n) {
                    double lo = 0, hi = 0;
                    knob_range(n, f, lo, hi);
                    const double v = k[static_cast<std::size_t>(n)];
                    CHECK(v >= lo && v <= hi, "style %llu at freedom %g: %s is %g, out of %g to %g", static_cast<unsigned long long>(seed), f, knob_info()[static_cast<std::size_t>(n)].name, v, lo, hi);
                    const KnobInfo& ki = knob_info()[static_cast<std::size_t>(n)];
                    beyond += v < ki.lo || v > ki.hi;
                }
            }
        CHECK(beyond > 200, "only %d knobs of loose styles go beyond the ranges of today", beyond);
        for (int n = 0; n < kKnobs; ++n) {
            const KnobInfo& ki = knob_info()[static_cast<std::size_t>(n)];
            double lo0 = 0, hi0 = 0, lo = 0, hi = 0, lo1 = 0, hi1 = 0;
            knob_range(n, 0, lo0, hi0);
            knob_range(n, 0.5, lo, hi);
            knob_range(n, 1, lo1, hi1);
            CHECK(same_bits(lo0, ki.lo) && same_bits(hi0, ki.hi) && lo1 == ki.wide_lo && hi1 == ki.wide_hi && lo <= lo0 && lo >= lo1 && hi >= hi0 && hi <= hi1 &&
                      ki.wide_lo <= ki.lo && ki.wide_hi >= ki.hi,
                  "the range of %s does not widen from %g to %g at freedom 0 to %g to %g at 1", ki.name, ki.lo, ki.hi, ki.wide_lo, ki.wide_hi);
            // (a knob that scales widens in logarithms: half way, the middle of the logarithms)
            if (ki.times && ki.wide_lo < ki.lo) CHECK(std::fabs(std::log2(lo) - (std::log2(ki.lo) + std::log2(ki.wide_lo)) / 2) < 1e-9, "%s does not widen in logarithms", ki.name);
        }
        // the families of things stay calm at every freedom: no more of all of them together than 0.88 of each, on the
        // mean of their logarithms, unless one is as low as it goes
        for (uint64_t seed = 1; seed <= 100; ++seed) {
            const Style s = loose_style(seed, 1);
            const double families[] = {s.trees, s.rocks, s.grasses, s.dry_grass, s.water_plants};
            const char* const names[] = {"trees", "rocks", "grasses", "dry_grass", "water_plants"};
            double mean = 0;
            bool floor = false;
            for (int f = 0; f < 5; ++f) {
                mean += std::log2(families[f]) / 5;
                floor = floor || families[f] <= knob_info()[static_cast<std::size_t>(find_knob(names[f]))].wide_lo * (1 + 1e-9);
            }
            CHECK(mean <= std::log2(0.88) + 1e-9 || floor, "style %llu at freedom 1: the things are not calm (%.3f)", static_cast<unsigned long long>(seed), mean);
        }
    }

    // ---- a loose style says how it was made, in words that read back; and is registered once
    for (uint64_t seed : {3ULL, 17ULL, 250ULL}) {
        const Style s = loose_style(seed, 0.75);
        uint64_t number = 0;
        double f = 0;
        CHECK(s.made == "style " + std::to_string(seed) + " freedom 0.75" && read_loose_words(s.made, number, f) && number == seed && f == 0.75 && !s.classic() &&
                  style_name(s) == s.made,
              "style %llu at freedom 0.75 is made '%s'", static_cast<unsigned long long>(seed), s.made.c_str());
        const Style back = loose_style(number, f);
        CHECK(same_bits(back.greens.hue, s.greens.hue) && same_bits(back.flowers, s.flowers) && same_bits(back.bloom.chroma, s.bloom.chroma), "the words of a loose style do not read back as it");
        CHECK(register_style(s) == register_style(back) && register_style(s) < -1, "a loose style registered twice gets two numbers");
        // the seed's generated archetype is in it: at freedom 1 the knobs that it turns strongly move toward it
        int toward = 0, turned = 0;
        const Knobs at0 = style_knobs(seed, 0), at1 = style_knobs(seed, 1);
        for (const KnobTurn& t : generated_archetype(seed).turns) {
            const KnobInfo& ki = knob_info()[static_cast<std::size_t>(t.knob)];
            const double rest = ki.times ? 1.0 : 0.0, a = at0[static_cast<std::size_t>(t.knob)], b = at1[static_cast<std::size_t>(t.knob)];
            ++turned;
            toward += (t.value > rest) == (b > a) || b == a;
        }
        CHECK(turned > 0 && toward * 4 >= turned * 3, "style %llu at freedom 1: %d of the %d knobs of its archetype move toward it", static_cast<unsigned long long>(seed), toward, turned);
    }
    {
        uint64_t n = 0;
        double f = 0;
        for (const char* bad : {"style 7", "style x freedom 0.5", "style 0 freedom 0.5", "style 7 freedom 2", "style 7 freedom 0", "mix lush:1", "style 7 freedom 0.5 more"})
            CHECK(!read_loose_words(bad, n, f), "'%s' reads as a loose style", bad);
    }

    // ---- how far the look moves from freedom 0 grows with the freedom
    {
        const double kFreedoms[] = {0.25, 0.5, 0.75, 1.0};
        double mean[4] = {};
        for (uint64_t seed = 1; seed <= 50; ++seed)
            for (const char* biome : {"temperate", "autumn"}) {
                const std::vector<OkLab> base = keys(tint_of(tiny(biome, seed, Freedom{})));
                for (int k = 0; k < 4; ++k) {
                    const std::vector<OkLab> moved = keys(tint_of(tiny(biome, seed, Freedom{kFreedoms[k], kFreedoms[k]})));
                    double d = 0;
                    for (std::size_t i = 0; i < base.size(); ++i) d += delta_e(base[i], moved[i]);
                    mean[k] += d / static_cast<double>(base.size()) / 100;
                }
            }
        CHECK(mean[0] > 0.02 && mean[0] < mean[1] && mean[1] < mean[2] && mean[2] < mean[3], "the look moves by %.4f, %.4f, %.4f and %.4f at freedom 0.25 to 1", mean[0], mean[1], mean[2],
              mean[3]);
    }

    // ---- maps with freedom read back and draw the same; the baked map is the map; the JSON says the freedom
    {
        for (const char* line : {"freedom 0.5\n", "freedom 0.25 0.75\n", "freedom 1 0\n"}) {
            MapSpec spec;
            CHECK(read_map(std::string(kPond) + line, spec, why) && !spec.freedom.none(), "'%s' does not read: %s", line, why.c_str());
            const std::string text = write_map(spec);
            CHECK(text.find(line) != std::string::npos, "the map with '%s' is written:\n%s", line, text.c_str());
            MapSpec back;
            CHECK(read_map(text, back, why) && back.freedom == spec.freedom && write_map(back) == text, "the map with '%s' does not read back: %s", line, why.c_str());
            const Image a = render_map(spec);
            CHECK(differing_pixels(a, render_map(back)) == 0, "the map with '%s' read back draws otherwise", line);
            const Baked baked = bake(spec);
            CHECK(differing_pixels(baked.picture(0), a) == 0 && differing_pixels(baked.picture(3), render_map(spec, 3)) == 0, "the map with '%s': the baked map is not the map", line);
            char want[96];
            std::snprintf(want, sizeof want, "\"freedom\": {\"biome\": %g, \"style\": %g},", spec.freedom.biome, spec.freedom.style);
            CHECK(baked_json(baked, "pond").find(want) != std::string::npos, "the JSON of the map with '%s' does not say %s", line, want);
            // and it looks otherwise than at freedom 0
            MapSpec plain = spec;
            plain.freedom = Freedom{};
            CHECK(differing_pixels(a, render_map(plain)) > 0, "the map with '%s' looks as at freedom 0", line);
        }
        // freedom 0 says nothing; bad freedom is refused on its line
        MapSpec spec;
        CHECK(read_map(std::string(kPond) + "freedom 0\n", spec, why) && write_map(spec).find("freedom") == std::string::npos &&
                  baked_json(bake(spec), "pond").find("freedom") == std::string::npos,
              "freedom 0 is written: %s", why.c_str());
        for (const char* bad : {"freedom 2\n", "freedom -0.5\n", "freedom x\n", "freedom 0.1 0.2 0.3\n", "freedom\n", "freedom nan\n"}) {
            const std::string text = std::string(kPond) + bad;
            CHECK(!read_map(text, spec, why) && why.rfind("line 11: ", 0) == 0, "'%s' is %s: %s", bad, why.empty() ? "read" : "refused", why.c_str());
        }
        // with a mix the freedom loosens the biome alone; with the classic style, too
        MapSpec mixed;
        CHECK(read_map(std::string(kPond) + "style mix lush:1\nfreedom 1\n", mixed, why), "a mix with freedom: %s", why.c_str());
        const Tint tm = tint_of(mixed);
        CHECK(style_name(style_of(tm)) == "mix lush:1" && std::string(biome_of(tm).name).find("freedom 1") != std::string::npos, "with a mix the style is %s, the biome %s",
              style_name(style_of(tm)).c_str(), biome_of(tm).name);
        MapSpec classic;
        CHECK(read_map(std::string(kPond) + "style classic\nfreedom 1\n", classic, why) && style_of(tint_of(classic)).classic(), "the classic style is loosened");
    }
}
