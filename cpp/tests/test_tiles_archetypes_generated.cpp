// Tile generator checks for biomes and archetypes from a seed (see
// archetypes.hpp):
//  * archetypes_generated: the same seed gives the same record, the same
//    from every compiler (the text of twelve records against its hash); a
//    record printed and read back draws the same; over 300 seeds every rule
//    of legibility holds in the classic style and in the seed's own style,
//    every scheme occurs and the hue of the grass covers the circle; the
//    tiles of 20 generated biomes fit together at 16, 24 and 32 pixels;
//    `generated-N` as a biome and as an archetype in maps reads back and
//    draws the same; the name is the generator's: a record of one's own
//    named generated-... is refused; the table of where each stuff lies in
//    lightness and chroma is that of the materials
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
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

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

// The hash of the text of the generated biomes and archetypes of the seeds 1 to 12, as gcc and clang make them.
const uint64_t kRecordsHash = 0xd094675866ba71b8ULL;

// A small top-down map of all the grounds of the stack "top", in blocks.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("generated_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(r.fork(static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2)).below(n));
    return m;
}

const char* const kVillage =
    "view top\n"
    "seed 5\n"
    "layer village\n"
    "2222222222\n"
    "2222211222\n"
    "2221111022\n"
    "2211100022\n"
    "2223333222\n"
    "2223333222\n";

}  // namespace

TEST_SUITE(archetypes_generated) {
    std::string why;
    // ---- the same seed gives the same record; from every compiler alike
    {
        std::string all;
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            const GeneratedBiome again = generate_biome(seed);
            CHECK(again.record == generated_biome(seed) && &generated_biome(seed) == &generated_biome(seed), "generated-%llu: made anew, it is another",
                  static_cast<unsigned long long>(seed));
            CHECK(generated_biome(seed).name == "generated-" + std::to_string(seed) && generated_archetype(seed).name == generated_biome(seed).name &&
                      !generated_biome(seed).note.empty() && !generated_archetype(seed).note.empty(),
                  "generated-%llu is named %s", static_cast<unsigned long long>(seed), generated_biome(seed).name.c_str());
            all += write_record(generated_biome(seed)) + write_record(generated_archetype(seed));
        }
        const uint64_t h = sgtest::fnv64(all);
        if (sgtest::print_mode()) std::printf("records hash 0x%016llxULL\n", static_cast<unsigned long long>(h));
        CHECK(h == kRecordsHash, "the generated records are not those of the table (hash 0x%016llx): another compiler, or the generator changed",
              static_cast<unsigned long long>(h));
        // the world: as the seed chooses, or as asked; over the seed's own world it is the same record
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            const BiomeRecord& own = generated_biome(seed);
            CHECK(generate_biome(seed, own.world).record == own, "generated-%llu over its own world is another", static_cast<unsigned long long>(seed));
            CHECK(generate_biome(seed, 1 - own.world).record.world == 1 - own.world, "generated-%llu over the other world is not over it", static_cast<unsigned long long>(seed));
        }
    }

    // ---- a record printed and read back draws the same: as a copy under a name of one's own, and as itself
    {
        for (uint64_t seed : {3ULL, 8ULL, 21ULL}) {
            const BiomeRecord& g = generated_biome(seed);
            std::string text = write_record(g);
            // as itself it adds nothing (it is the generator's)
            Records same;
            CHECK(read_records(text, same, why) && same.empty(), "the printed generated-%llu does not read as itself: %s", static_cast<unsigned long long>(seed), why.c_str());
            // under a name of one's own it is a record that draws the same
            text.replace(text.find(g.name), g.name.size(), "kept");
            Records kept;
            CHECK(read_records(text, kept, why) && kept.biomes.size() == 1, "the printed record does not read under a name of its own: %s", why.c_str());
            if (kept.biomes.size() != 1) continue;
            BiomeRecord renamed = kept.biomes[0];
            renamed.name = g.name;
            CHECK(renamed == g, "generated-%llu printed and read back is another record", static_cast<unsigned long long>(seed));
            MapSpec a, b;
            CHECK(read_map(std::string(kVillage) + "biome generated-" + std::to_string(seed) + "\n", a, why), "the village in generated-%llu: %s",
                  static_cast<unsigned long long>(seed), why.c_str());
            CHECK(read_map(std::string(kVillage) + "biome kept\n" + text, b, why), "the village in the kept copy: %s", why.c_str());
            CHECK(differing_pixels(render_map(a), render_map(b)) == 0, "generated-%llu and its copy read back draw otherwise", static_cast<unsigned long long>(seed));
        }
    }

    // ---- over 300 seeds: every rule holds in the classic style and in the seed's own; every scheme occurs; the grass
    // covers the circle
    {
        int schemes[kSchemes] = {}, sectors[12] = {}, failing = 0, repaired = 0, redrawn = 0;
        for (uint64_t seed = 1; seed <= 300; ++seed) {
            const GeneratedBiome& g = generated_biome_info(seed);
            ++schemes[std::clamp(g.scheme, 0, kSchemes - 1)];
            repaired += g.repairs > 0;
            redrawn += g.draws > 1;
            const int n = register_biome(g.record);
            for (const int64_t style : {int64_t{0}, int64_t{-1}}) {
                const std::vector<RuleCheck> fails = rule_failures(Tint{n, seed, style});
                failing += !fails.empty();
                for (const RuleCheck& c : fails)
                    CHECK(false, "generated-%llu in the %s style fails: %s", static_cast<unsigned long long>(seed), style == 0 ? "classic" : "seed's", c.text().c_str());
            }
            const OkLch lawn = to_lch(rgba_to_oklab(grass_inks(Tint{n, seed, 0}).ramps[0][kMidTone]));
            ++sectors[static_cast<int>(lawn.h * 12.0) % 12];
            CHECK(g.legible, "generated-%llu: no draw passed every rule", static_cast<unsigned long long>(seed));
        }
        for (int s = 0; s < kSchemes; ++s) CHECK(schemes[s] >= 30, "the scheme %s comes %d times in 300 seeds", scheme_name(s), schemes[s]);
        int covered = 0;
        for (const int n : sectors) covered += n > 0;
        CHECK(covered >= 10, "the grass of 300 generated biomes covers %d of 12 sectors of hue", covered);
        CHECK(failing == 0 && redrawn <= 15 && repaired <= 60, "300 seeds: %d fail, %d repaired, %d drawn again", failing, repaired, redrawn);
    }

    // ---- the tiles of 20 generated biomes fit together, at 16, 24 and 32 pixels
    {
        const std::vector<Ground> stack = weathered(top_grounds(), 1);
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            const int T = seed % 3 == 0 ? 16 : (seed % 3 == 1 ? 24 : 32);
            const Staging g = staging_for(T);
            const TileMap m = patchwork(5, 3, g, seed, static_cast<int>(stack.size()));
            const int n = register_biome(generated_biome(seed));
            Tiler tiler(stack, g, Tint{n, seed, static_cast<int64_t>(seed % 2 ? -1 : 0)}, seed);
            for (const int frame : {0, 3}) {
                const long diff = differing_pixels(tiler.assemble(m, frame), tiler.render(m, frame));
                CHECK(diff == 0, "generated-%llu at %d pixels, frame %d: %ld pixels differ between the tiles and the map", static_cast<unsigned long long>(seed), T, frame, diff);
            }
        }
    }

    // ---- generated-N as a biome and as an archetype in maps: reads back and draws the same
    {
        const std::string text = std::string(kVillage) + "biome generated-42\nstyle mix generated-7:1 tidy:0.5\n";
        MapSpec spec;
        CHECK(read_map(text, spec, why) && spec.biome == "generated-42" && spec.mix.parts.size() == 2 && spec.records.empty(), "the map in generated-42 does not read: %s",
              why.c_str());
        const std::string written = write_map(spec);
        CHECK(written.find("biome generated-42\n") != std::string::npos && written.find("style mix generated-7:1 tidy:0.5\n") != std::string::npos &&
                  written.find("define") == std::string::npos,
              "the map in generated-42 is written otherwise:\n%s", written.c_str());
        MapSpec back;
        CHECK(read_map(written, back, why) && write_map(back) == written, "the map in generated-42 does not read back: %s", why.c_str());
        const Image a = render_map(spec), b = render_map(back);
        CHECK(differing_pixels(a, b) == 0, "the map in generated-42 read back draws otherwise");
        const Tint t = tint_of(spec);
        CHECK(std::string(biome_of(t).name) == "generated-42" && style_name(style_of(t)) == "mix generated-7:1 tidy:0.5", "the map is drawn in %s, in %s", biome_of(t).name,
              style_name(style_of(t)).c_str());
        // the baked map is the map drawn whole, and its JSON names the biome and the mix
        const Baked baked = bake(spec);
        CHECK(differing_pixels(baked.picture(0), a) == 0, "the baked map in generated-42 is not the map");
        const std::string json = baked_json(baked, "g");
        CHECK(json.find("\"biome\": \"generated-42\",") != std::string::npos && json.find("\"style\": \"mix generated-7:1 tidy:0.5\",") != std::string::npos,
              "the JSON does not name the generated biome and the mix");
        // `biome generated`: the generated biome of the map's own seed
        MapSpec own;
        CHECK(read_map(std::string(kVillage) + "biome generated\n", own, why) && own.biome == "generated", "biome generated does not read: %s", why.c_str());
        CHECK(std::string(biome_of(tint_of(own)).name) == "generated-5", "biome generated in a map of seed 5 is %s", biome_of(tint_of(own)).name);
        MapSpec own_back;
        CHECK(read_map(write_map(own), own_back, why) && differing_pixels(render_map(own), render_map(own_back)) == 0, "biome generated does not read back: %s", why.c_str());
        own.seed = 6;
        CHECK(std::string(biome_of(tint_of(own)).name) == "generated-6", "biome generated does not follow the map's seed");
        // the archetype: a lean of a few knobs, within their wide limits; a mix of it alone is its turns within the ranges
        for (uint64_t seed = 1; seed <= 30; ++seed) {
            const ArchetypeRecord& a = generated_archetype(seed);
            CHECK(a.turns.size() >= 4 && a.turns.size() <= 10, "generated-%llu turns %zu knobs", static_cast<unsigned long long>(seed), a.turns.size());
            for (const KnobTurn& turn : a.turns) {
                const KnobInfo& k = knob_info()[static_cast<std::size_t>(turn.knob)];
                CHECK(turn.value >= k.wide_lo - 1e-9 && turn.value <= k.wide_hi + 1e-9, "generated-%llu turns %s to %g, beyond its wide limits", static_cast<unsigned long long>(seed),
                      k.name, turn.value);
            }
            Knobs knobs{};
            StyleMix m;
            m.parts.push_back({a.name, 1.0});
            CHECK(mix_knobs(m, nullptr, knobs, why), "a mix of %s: %s", a.name.c_str(), why.c_str());
        }
    }

    // ---- the name is the generator's
    {
        struct Bad {
            const char* text;
            const char* says;
        };
        const Bad bad[] = {
            {"define biome generated-42\nworld temperate\ngrass hue 30\nend\n", "is a name of the generator"},
            {"define biome generated\nworld temperate\nend\n", "is a name of the generator"},
            {"define biome generated-x\nworld temperate\nend\n", "is a name of the generator"},
            {"define archetype generated-7\ntufts 2\nend\n", "is a name of the generator"},
        };
        for (const Bad& b : bad) {
            Records r;
            CHECK(!read_records(b.text, r, why) && why.find(b.says) != std::string::npos && why.rfind("line 1: ", 0) == 0, "the text\n%sis %s: %s", b.text,
                  why.empty() ? "read" : "refused", why.c_str());
        }
        MapSpec spec;
        CHECK(!read_map(std::string(kVillage) + "define biome generated-9\nworld temperate\nend\nbiome generated-9\n", spec, why) && why.find("name of the generator") != std::string::npos,
              "a map may define generated-9: %s", why.c_str());
        // `like generated-N`: a record of one's own made from it
        Records like;
        CHECK(read_records("define biome mine\nlike generated-9\ngrass hue 30\nend\n", like, why) && like.biomes.size() == 1 && like.biomes[0].world == generated_biome(9).world &&
                  like.biomes[0].plenty == generated_biome(9).plenty,
              "like generated-9: %s", why.c_str());
        // a name that is no number is no biome
        CHECK(!read_map(std::string(kVillage) + "biome generated-x\n", spec, why), "biome generated-x is read");
    }

    // ---- where each stuff lies in lightness and chroma: the table is that of the materials
    {
        const struct {
            const char* stuff;
            const char* material;
            int ramp;
        } kMain[] = {{"grass", "grass", 0}, {"water", "water", 0},  {"white", "water", 2},  {"earth", "dirt", 0}, {"sand", "sand", 0},   {"stone", "cobble", 1},
                     {"wood", "planks", 1}, {"straw", "thatch", 0}, {"brick", "brick", 1}, {"bloom", "grass", 5}, {"dye", "carpet", 0},  {"glow", "lava", 1},
                     {"gloom", "wall", 0},  {"leaf", "hedge", 0},   {"snow", "snow", 0},   {"ice", "ice", 0},    {"metal", "tread", 0}, {"rust", "copper", 0}};
        for (int world = 0; world < 2; ++world) {
            for (const auto& k : kMain) {
                const OkLch c = to_lch(rgba_to_oklab(find_material(k.material)->inks(Tint{world, 1, 0}).ramps[static_cast<std::size_t>(k.ramp)][kMidTone]));
                const int s = find_stuff(k.stuff);
                // (the gamut of sRGB may take a little of the chroma that a ramp asks for)
                CHECK(std::fabs(c.L - stuff_light(world, s)) < 0.006 && c.C < stuff_chroma(world, s) + 0.006 && c.C > stuff_chroma(world, s) - 0.01,
                      "%s in %s: lightness %.3f and chroma %.3f, the table says %.3f and %.3f", k.stuff, world_name(world), c.L, c.C, stuff_light(world, s), stuff_chroma(world, s));
            }
            // moss: the moss of built things (the same ramp as the moss of the ground)
            const OkLch moss = to_lch(rgba_to_oklab(brick_inks(Tint{world, 1, 0}).ramps.back()[kMidTone]));
            CHECK(std::fabs(moss.L - stuff_light(world, find_stuff("moss"))) < 0.006 && std::fabs(moss.C - stuff_chroma(world, find_stuff("moss"))) < 0.006,
                  "moss in %s: %.3f and %.3f", world_name(world), moss.L, moss.C);
        }
        // fallen leaves: the middle of their three ramps (gold, rust, brown), as the detail layer has them
        CHECK(std::fabs(stuff_light(0, find_stuff("litter")) - (0.76 + 0.62 + 0.50) / 3) < 0.002 && std::fabs(stuff_chroma(0, find_stuff("litter")) - (0.135 + 0.150 + 0.085) / 3) < 0.002,
              "the fallen leaves do not lie in the middle of their ramps");
    }
}
