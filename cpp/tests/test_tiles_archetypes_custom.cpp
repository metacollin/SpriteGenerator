// Tile generator checks for biomes and styles of one's own (see
// archetypes.hpp and sheets.hpp):
//  * archetypes_custom: a biome of one's own draws, in the colours it asks
//    for (violet grass is violet), and what it leaves alone is its world's
//    to the bit; registering follows the rules of names (the same record the
//    same number, a built-in name refused, a file's record and a map's alike
//    or refused); two maps with two biomes of one name draw each in its own;
//    maps with records and mixes read back from text and draw the same, also
//    when the records came from a file; the baked map is the map drawn whole,
//    and its JSON says the mix; a refused file or map says why, on its line.
//    The sample records read, register and keep the rules of the look: the
//    grounds that meet stay apart, the flowers brighter than the grass.
//    Records and mixes registered from eight threads at once get the same
//    numbers, and what is looked up stays good
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

double hue_apart(double a, double b) {
    const double d = std::fmod(std::fabs(a - b), 360.0);
    return d > 180 ? 360 - d : d;
}

// The mean hue of the opaque pixels of a picture whose chroma is above a little, in degrees.
double mean_hue(const Image& img) {
    double a = 0, b = 0;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            const uint32_t c = img.get(x, y);
            if ((c >> 24) != 255) continue;
            const OkLab lab = rgba_to_oklab(c);
            a += lab.a;
            b += lab.b;
        }
    const double h = std::atan2(b, a) * 180.0 / 3.14159265358979323846;
    return h < 0 ? h + 360 : h;
}

Records read_ok(const std::string& text, const Records* known = nullptr) {
    Records r;
    std::string why;
    const bool ok = read_records(text, r, why, known);
    CHECK(ok, "records do not read: %s", why.c_str());
    return r;
}

// A small top-down map of grass, a pond, sand and a path, in a biome of the map's own.
std::string pond_map(const std::string& head) {
    return "view top\n"
           "seed 5\n" +
           head +
           "layer top\n"
           "44444444\n"
           "44222444\n"
           "42211244\n"
           "42211244\n"
           "44222334\n"
           "44443334\n";
}

const char* const kDream300 = "define biome dream\nnote violet grass\nworld temperate\ngrass hue 300\nend\n";
const char* const kDream30 = "define biome dream\nnote orange grass\nworld temperate\ngrass hue 30\nend\n";

}  // namespace

TEST_SUITE(archetypes_custom) {
    std::string why;
    // ---- a biome of one's own draws, in the colours it asks for
    const Records violet = read_ok("define biome violet\nworld temperate\ngrass hue 300\nend\n");
    const int v = register_biome(violet.biomes.at(0));
    CHECK(v >= static_cast<int>(builtin_biomes().size()) && std::string(biome_of(Tint{v, 1}).name) == "violet" && biome_of(Tint{v, 1}).world == 0,
          "the biome of one's own has number %d", v);
    {
        // a map all of grass: its mean hue is near 300
        MapSpec spec;
        CHECK(read_map("view top\nseed 2\nbiome violet\ndetails 0\nlayer top\n444444\n444444\n444444\n444444\n", spec, why, &violet), "the lawn does not read: %s", why.c_str());
        const Image lawn = render_map(spec);
        const double h = mean_hue(lawn);
        CHECK(hue_apart(h, 300) < 10, "violet grass: the lawn's mean hue is %.1f", h);
        spec.biome = "temperate";
        spec.records = Records{};
        CHECK(hue_apart(mean_hue(render_map(spec)), 136) < 12, "the lawn of temperate is not green");
    }
    // ---- what the record leaves alone is its world's, to the bit; what it turns is not
    {
        const Tint mine{v, 7, 0}, world{0, 7, 0};
        for (const char* m : {"water", "sand", "dirt", "cobble", "planks", "brick", "carpet", "lava", "snow", "ice", "tread", "copper"})
            CHECK(find_material(m)->inks(mine).ramps == find_material(m)->inks(world).ramps, "violet: the %s is not that of its world", m);
        CHECK(grass_inks(mine).ramps != grass_inks(world).ramps, "violet: the grass is that of its world");
        // and in a style too, the same as its world's in that style
        CHECK(water_inks(Tint{v, 7, 5}).ramps == water_inks(Tint{0, 7, 5}).ramps, "violet in style 5: the water is not that of its world in style 5");
    }

    // ---- the rules of names
    {
        // the same record, the same number; another, another; a built-in one, its own number
        const int again = register_biome(read_ok("define biome violet\ngrass hue 300\nworld temperate\nend\n").biomes.at(0));
        const int other = register_biome(read_ok("define biome violet\nworld temperate\ngrass hue 301\nend\n").biomes.at(0));
        CHECK(again == v && other != v && other > v, "registering: %d, %d and %d", v, again, other);
        CHECK(register_biome(builtin_records().biomes[3]) == 3, "the record of frost is not number 3");
        BiomeRecord fake = builtin_records().biomes[3];
        fake.note = "not the frost";
        CHECK(register_biome(fake) == -1, "a record with the name of a built-in biome is registered");
        CHECK(&biome_of(Tint{v, 1}) == &biome_of(Tint{again, 99}) && &biome_record(v) == &biome_record(again), "one number gives two biomes");
        const int count = biome_count();
        register_biome(violet.biomes.at(0));
        CHECK(biome_count() == count, "registering a record again adds a number");
        // files: a built-in name is refused; two files with one record alike join; with two records of one name, not
        Records file;
        CHECK(!read_records("define biome autumn\nworld temperate\ngrass hue 3\nend\n", file, why) && why.find("built-in") != std::string::npos, "a file may use a built-in name");
        const Records a = read_ok(kDream300), b = read_ok(kDream300);
        Records both = a;
        CHECK(merge_records(both, b, why) && both.biomes.size() == 1, "two files with one record alike do not join: %s", why.c_str());
        CHECK(!read_records(kDream30, file, why, &a) && why.find("line 1: ") == 0, "a file may define a known name otherwise: %s", why.c_str());
        // maps: a map's record of a name that a file has differently is refused; alike, it is fine, with the file or without it
        MapSpec spec;
        CHECK(!read_map(pond_map(std::string(kDream30) + "biome dream\n"), spec, why, &a) && why.find("line 3: ") == 0 && why.find("known already") != std::string::npos,
              "a map may define a name of a file otherwise: %s", why.c_str());
        CHECK(read_map(pond_map(std::string(kDream300) + "biome dream\n"), spec, why, &a) && spec.records.biomes.size() == 1, "a map with a file's record alike is refused: %s",
              why.c_str());
        CHECK(read_map(pond_map(std::string(kDream300) + "biome dream\n"), spec, why) && spec.records.biomes.size() == 1, "a map with its own record is refused: %s", why.c_str());
        CHECK(!read_map(pond_map("define biome autumn\nworld temperate\nend\nbiome autumn\n"), spec, why) && why.find("line 3: ") == 0 && why.find("built-in") != std::string::npos,
              "a map may use a built-in name: %s", why.c_str());
    }

    // ---- two maps with two biomes of one name: each draws in its own colours
    {
        MapSpec a, b;
        CHECK(read_map(pond_map("biome dream\n" + std::string(kDream300)), a, why), "map a: %s", why.c_str());
        CHECK(read_map(pond_map("biome dream\n" + std::string(kDream30)), b, why), "map b: %s", why.c_str());
        const Tint ta = tint_of(a), tb = tint_of(b);
        CHECK(ta.biome != tb.biome && std::string(biome_of(ta).name) == "dream" && std::string(biome_of(tb).name) == "dream", "two biomes called dream have one number: %d %d",
              ta.biome, tb.biome);
        const double ha = mean_hue(render_map(a)), hb = mean_hue(render_map(b));
        CHECK(hue_apart(ha, hb) > 60, "the two dreams look alike: hues %.1f and %.1f", ha, hb);
        const auto lawn_hue = [](const Tint& t) {
            const OkLab c = rgba_to_oklab(grass_inks(t).ramps[0][kMidTone]);
            const double h = std::atan2(c.b, c.a) * 180.0 / 3.14159265358979323846;
            return h < 0 ? h + 360 : h;
        };
        CHECK(hue_apart(lawn_hue(ta), 300) < 9 && hue_apart(lawn_hue(tb), 30) < 9, "the two dreams do not have their own grass: %.1f and %.1f", lawn_hue(ta), lawn_hue(tb));
    }

    // ---- maps with records and mixes read back from text and draw the same
    {
        const std::string text = pond_map(
            "biome cloud\n"
            "style mix sparse:1 lush:0.6 tidy:0.4\n"
            "define biome cloud\n"
            "like lagoon\n"
            "water hue 320 light plus 0.05\n"
            "end\n"
            "define archetype sparse\n"
            "note few small things\n"
            "tufts 0.5\n"
            "flowers 0.6\n"
            "end\n"
            "define axis plenty sparse lush\n");
        MapSpec spec;
        CHECK(read_map(text, spec, why), "the cloudy pond does not read: %s", why.c_str());
        CHECK(spec.records.biomes.size() == 1 && spec.records.archetypes.size() == 1 && spec.records.axes.size() == 1 && spec.mix.parts.size() == 3 && spec.style == -1,
              "the cloudy pond has %zu biomes, %zu archetypes, %zu axes and a mix of %zu", spec.records.biomes.size(), spec.records.archetypes.size(), spec.records.axes.size(),
              spec.mix.parts.size());
        const std::string written = write_map(spec);
        CHECK(written.find("style mix sparse:1 lush:0.6 tidy:0.4\n") != std::string::npos && written.find("define biome cloud\n") != std::string::npos &&
                  written.find("define archetype sparse\n") != std::string::npos && written.find("define axis plenty sparse lush\n") != std::string::npos,
              "the written map lacks its mix or its records:\n%s", written.c_str());
        MapSpec back;
        CHECK(read_map(written, back, why) && back.records == spec.records && back.mix == spec.mix && write_map(back) == written, "the cloudy pond does not read back: %s",
              why.c_str());
        const Image a = render_map(spec), b = render_map(back);
        CHECK(differing_pixels(a, b) == 0, "the cloudy pond read back draws otherwise: %ld pixels", differing_pixels(a, b));
        // the baked map is the map drawn whole, and its JSON says the mix as the map says it
        const Baked baked = bake(spec);
        for (const int f : {0, 3}) CHECK(differing_pixels(baked.picture(f), render_map(spec, f)) == 0, "the cloudy pond, frame %d: the baked map is not the map", f);
        const std::string json = baked_json(baked, "cloud");
        CHECK(json.find("\"style\": \"mix sparse:1 lush:0.6 tidy:0.4\",") != std::string::npos && json.find("\"biome\": \"cloud\",") != std::string::npos,
              "the JSON does not say the mix and the biome");
        // the style is the mix, not the seed's nor the classic one
        MapSpec plain = spec;
        plain.mix = StyleMix{};
        plain.style = 0;
        CHECK(differing_pixels(render_map(plain), a) > 0 && style_name(style_of(tint_of(spec))) == "mix sparse:1 lush:0.6 tidy:0.4", "the mix draws as the classic style");
        // a map that names the records of a file carries them: written, it reads back on its own and draws the same
        const Records file = read_ok("define biome cloud\nlike lagoon\nwater hue 320 light plus 0.05\nend\ndefine archetype sparse\nnote few small things\ntufts 0.5\nflowers 0.6\nend\n");
        MapSpec named;
        CHECK(read_map(pond_map("biome cloud\nstyle mix sparse:1 lush:0.6 tidy:0.4\n"), named, why, &file) && named.records.biomes.size() == 1 &&
                  named.records.archetypes.size() == 1,
              "a map that names a file's records does not carry them: %s", why.c_str());
        MapSpec alone;
        CHECK(read_map(write_map(named), alone, why) && differing_pixels(render_map(alone), render_map(named)) == 0 && differing_pixels(render_map(named), a) == 0,
              "a map with a file's records does not read back on its own: %s", why.c_str());
        // ... and reads back with the file given too
        CHECK(read_map(write_map(named), alone, why, &file) && alone.records == named.records, "a map with a file's records does not read back with the file: %s", why.c_str());
        // an axis of the map's own that names a file's archetype carries that archetype too
        MapSpec axis_map, axis_back;
        CHECK(read_map(pond_map("define axis airy sparse lush\n"), axis_map, why, &file) && axis_map.records.archetypes.size() == 1 &&
                  read_map(write_map(axis_map), axis_back, why) && axis_back.records == axis_map.records,
              "a map whose axis names a file's archetype does not read back on its own: %s", why.c_str());
        // style 12, style classic and no style line are as they were
        for (const char* line : {"style 12\n", "style classic\n", ""}) {
            MapSpec m;
            CHECK(read_map(pond_map(line), m, why) && m.mix.empty() && write_map(m).find("mix") == std::string::npos, "'%s' reads otherwise: %s", line, why.c_str());
        }
    }

    // ---- a refused file or map says why, and on which line
    {
        struct Bad {
            std::string text;
            const char* says;
        };
        const Bad bad[] = {
            {pond_map("biome nowhere\n"), "line 3: no biome called 'nowhere' (there are: temperate"},
            {pond_map("style mix lush:3\n"), "line 3: 'lush:3': a weight is a number above 0 and at most 2"},
            {pond_map("style mix lush:1 dreamy:1\n"), "line 3: no archetype called 'dreamy'"},
            {pond_map("style warm\n"), "line 3: the style is classic, a whole number above 0"},
            {pond_map("define biome b\nworld temperate\ngrass hue x\nend\n"), "line 5: 'x' is not a number"},
            {pond_map("define biome b\nworld temperate\n"), "line 5: the biome 'b' (line 3) has no end"},
            {"view top\nlayer top\n44\n44\ndefine archetype a\ntufts 2\n", "line 5: the archetype 'a' has no end"},
            {pond_map("biome b\ndefine biome b\ngrass hue 30\nend\n"), "line 4: the biome 'b' says no world"},
        };
        for (const Bad& b : bad) {
            MapSpec spec;
            CHECK(!read_map(b.text, spec, why) && why.find(b.says) == 0, "the map\n%s\nis %s: '%s' (wanted: %s)", b.text.c_str(), why.empty() ? "read" : "refused", why.c_str(), b.says);
        }
        // a map put together by hand is checked too
        MapSpec spec;
        CHECK(read_map(pond_map(""), spec, why), "the pond: %s", why.c_str());
        spec.mix.parts.push_back({"nothing", 1});
        CHECK(!check_map(spec, why) && why.find("no archetype called 'nothing'") != std::string::npos, "a mix of nothing passes: %s", why.c_str());
        spec.mix = StyleMix{};
        spec.biome = "elsewhere";
        CHECK(!check_map(spec, why) && why.find("no biome called 'elsewhere'") != std::string::npos, "a biome of nothing passes: %s", why.c_str());
        BiomeRecord odd;
        odd.name = "Odd Name";
        spec.records.biomes.push_back(odd);
        spec.biome = "Odd Name";
        CHECK(!check_map(spec, why) && why.find("records") != std::string::npos, "a record with a bad name passes: %s", why.c_str());
    }

    // ---- the sample records: they read and draw, and keep to the rules of the look
    {
        const Records sample = read_ok(sample_text());
        CHECK(sample.biomes.size() >= 3 && !sample.archetypes.empty(), "the sample has %zu biomes and %zu archetypes", sample.biomes.size(), sample.archetypes.size());
        int like = 0;
        for (const BiomeRecord& b : sample.biomes) {
            const int n = register_biome(b);
            CHECK(n >= static_cast<int>(builtin_biomes().size()), "%s is not registered", b.name.c_str());
            const Tint t{n, 1, 0};
            // grounds that meet stay apart: in lightness or in hue
            const auto key = [&](const char* m, int ramp) { return rgba_to_oklab(find_material(m)->inks(t).ramps[static_cast<std::size_t>(ramp)][kMidTone]); };
            const struct {
                const char *a, *b;
                int ra, rb;
            } meet[] = {{"grass", "dirt", 0, 0}, {"grass", "sand", 0, 0}, {"sand", "water", 0, 0}, {"grass", "water", 0, 0}, {"dirt", "water", 0, 0}, {"grass", "cobble", 0, 1}};
            for (const auto& p : meet) {
                const OkLab x = key(p.a, p.ra), y = key(p.b, p.rb);
                CHECK(delta_e(x, y) > 0.08, "%s: %s and %s are %.3f apart", b.name.c_str(), p.a, p.b, delta_e(x, y));
            }
            // the flowers are brighter than the grass, and stronger in colour
            const OkLch grass = to_lch(key("grass", 0));
            const Inks lawn = grass_inks(t);
            for (const int r : {4, 5}) {
                const OkLch flower = to_lch(rgba_to_oklab(lawn.ramps[static_cast<std::size_t>(r)][kMidTone]));
                CHECK(flower.L > grass.L && flower.C > grass.C, "%s: a flower (lightness %.3f, chroma %.3f) is not brighter than the grass (%.3f, %.3f)", b.name.c_str(), flower.L, flower.C,
                      grass.L, grass.C);
            }
            like += b.name == "late autumn";
        }
        CHECK(like == 1, "the sample has no biome made like a built-in one");
    }

    // ---- from many threads at once: the same records and mixes get the same numbers, each thread's own record keeps
    // its number, and what is looked up stays good while others register
    {
        const Records sample = read_ok(sample_text());
        constexpr int kThreads = 8, kRounds = 12;
        std::vector<std::vector<int64_t>> shared(kThreads);
        std::vector<int> own_ok(kThreads, 0);
        std::vector<std::thread> threads;
        for (int k = 0; k < kThreads; ++k)
            threads.emplace_back([&, k] {
                std::string err;
                StyleMix m;
                read_mix("mix storybook:1 wild:0.5", m, err);
                BiomeRecord mine;
                mine.name = "thread " + std::string(1, static_cast<char>('a' + k));
                mine.shift[0].turn = true;
                mine.shift[0].hue = 10.0 * k;
                for (int round = 0; round < kRounds; ++round) {
                    std::vector<int64_t> got;
                    for (const BiomeRecord& b : sample.biomes) {
                        const int n = register_biome(b);
                        got.push_back(n);
                        got.push_back(std::string(biome_of(Tint{n, 1}).name) == b.name);
                    }
                    int64_t style = 0;
                    got.push_back(mix_style(m, &sample, style, err) ? style : 0);
                    got.push_back(grass_inks(Tint{static_cast<int>(got[0]), 1, style}).ramps.size() > 0);
                    const int n = register_biome(mine);
                    own_ok[static_cast<std::size_t>(k)] += std::string(biome_of(Tint{n, 1}).name) == mine.name && &biome_record(n) == &biome_record(register_biome(mine));
                    if (round == 0) shared[static_cast<std::size_t>(k)] = got;
                    else if (got != shared[static_cast<std::size_t>(k)]) shared[static_cast<std::size_t>(k)].clear();
                }
            });
        for (std::thread& t : threads) t.join();
        int alike = 0, own = 0;
        for (int k = 0; k < kThreads; ++k) {
            alike += !shared[static_cast<std::size_t>(k)].empty() && shared[static_cast<std::size_t>(k)] == shared[0];
            own += own_ok[static_cast<std::size_t>(k)] == kRounds;
        }
        CHECK(alike == kThreads && own == kThreads, "from %d threads: %d got the numbers of the others, %d kept their own", kThreads, alike, own);
    }
}
