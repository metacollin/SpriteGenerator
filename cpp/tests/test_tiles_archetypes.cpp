// Tile generator checks for biomes and archetypes as data (see archetypes.hpp):
//  * archetypes_format: the built-in file reads, with nine biomes, ten
//    archetypes and five axes in their order; records read, written and read
//    again are the same records (the built-in ones, the sample file, a record
//    with every field set, numbers of every length); every kind of mistake is
//    caught, on its line; `like` copies and then changes; a stuff turns
//    around where it lies in its world unless the record says otherwise
//  * archetypes_mix: a mix of one archetype has its turns, within the ranges;
//    the order of the parts does not matter; two halves blend in logarithms;
//    weights out of range and names of nothing are refused; the families of
//    things stay calm in every mix of two archetypes at weights 1 and 2, and
//    every ramp of a mix runs from dark to light
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

bool same_bits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// Reads text that should be records; empty records if it is not.
Records read_ok(const std::string& text, const Records* known = nullptr) {
    Records r;
    std::string why;
    const bool ok = read_records(text, r, why, known);
    CHECK(ok, "records do not read: %s\n%s", why.c_str(), text.c_str());
    return r;
}

// The records written and read again.
Records again(const Records& r, const Records* known = nullptr) { return read_ok(write_records(r), known); }

// A copy of the built-in records under names of their own (a built-in name is taken).
Records renamed(const Records& r) {
    Records out = r;
    for (BiomeRecord& b : out.biomes) b.name = "my " + b.name;
    for (ArchetypeRecord& a : out.archetypes) a.name = "my-" + a.name;
    for (AxisRecord& x : out.axes) x.name = "my-" + x.name, x.first = "my-" + x.first, x.second = "my-" + x.second;
    return out;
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

double hue_apart(double a, double b) {
    const double d = std::fmod(std::fabs(a - b), 360.0);
    return d > 180 ? 360 - d : d;
}

StyleMix mix_of(std::initializer_list<std::pair<const char*, double>> parts) {
    StyleMix m;
    for (const auto& [name, weight] : parts) m.parts.push_back({name, weight});
    return m;
}

}  // namespace

TEST_SUITE(archetypes_format) {
    // ---- the built-in file: nine biomes, ten archetypes, five axes, in their order
    const Records& builtin = builtin_records();
    const char* const kBiomes[] = {"temperate", "pine coast", "autumn", "frost", "savanna", "swamp", "ashlands", "twilight", "lagoon"};
    const char* const kArchetypeNames[] = {"lush", "dry", "tidy", "wild", "cool", "warm", "soft", "bold", "muted", "vivid"};
    const char* const kAxisNames[][3] = {{"growth", "lush", "dry"}, {"order", "tidy", "wild"}, {"light", "cool", "warm"}, {"values", "soft", "bold"}, {"colour", "muted", "vivid"}};
    CHECK(builtin.biomes.size() == 9 && builtin.archetypes.size() == 10 && builtin.axes.size() == 5, "the built-in file has %zu biomes, %zu archetypes and %zu axes",
          builtin.biomes.size(), builtin.archetypes.size(), builtin.axes.size());
    for (std::size_t k = 0; k < 9 && k < builtin.biomes.size(); ++k) {
        CHECK(builtin.biomes[k].name == kBiomes[k] && !builtin.biomes[k].note.empty(), "built-in biome %zu is %s", k, builtin.biomes[k].name.c_str());
        CHECK(std::string(builtin_biomes()[k].name) == kBiomes[k] && find_biome(kBiomes[k]) == static_cast<int>(k), "biome %zu is not %s", k, kBiomes[k]);
    }
    for (std::size_t k = 0; k < 10 && k < builtin.archetypes.size(); ++k)
        CHECK(builtin.archetypes[k].name == kArchetypeNames[k] && !builtin.archetypes[k].note.empty() && std::string(archetype_name(static_cast<int>(k))) == kArchetypeNames[k],
              "built-in archetype %zu is %s", k, builtin.archetypes[k].name.c_str());
    for (std::size_t k = 0; k < 5 && k < builtin.axes.size(); ++k)
        CHECK(builtin.axes[k].name == kAxisNames[k][0] && builtin.axes[k].first == kAxisNames[k][1] && builtin.axes[k].second == kAxisNames[k][2], "built-in axis %zu is %s",
              k, builtin.axes[k].name.c_str());
    // the habits that are not names: snow lies in the frost, the lamps are lit at twilight, and nowhere else
    for (const BiomeRecord& b : builtin.biomes)
        CHECK(b.snow == (b.name == "frost") && b.lamps == (b.name == "twilight"), "%s: snowfall %d, lamps %d", b.name.c_str(), b.snow, b.lamps);
    // read as a file of one's own, it is the built-in records themselves: nothing new
    {
        const Records copy = read_ok(builtin_text());
        CHECK(copy.empty(), "the built-in file read as a file adds %zu biomes and %zu archetypes", copy.biomes.size(), copy.archetypes.size());
    }

    // ---- read, written and read again: the same records
    {
        const Records mine = renamed(builtin);
        CHECK(again(mine) == mine, "the built-in records, written and read again, are not the same");
        for (std::size_t k = 0; k < mine.biomes.size(); ++k) {
            Records one;
            one.biomes.push_back(mine.biomes[k]);
            CHECK(again(one) == one, "%s, written alone and read again, is not the same", mine.biomes[k].name.c_str());
        }
        // the canonical text of a built-in record reads back as that record
        for (const BiomeRecord& b : builtin.biomes) CHECK(read_ok(write_record(b)).empty(), "--print %s does not read back as itself", b.name.c_str());
        const Records sample = read_ok(sample_text());
        CHECK(!sample.biomes.empty() && !sample.archetypes.empty() && again(sample) == sample, "the sample records, written and read again, are not the same");
        CHECK(write_records(again(sample)) == write_records(sample), "the sample records are written otherwise the second time");
    }
    // a record with every field set, and numbers of every length
    {
        Records all;
        BiomeRecord b;
        b.name = "every field";
        b.note = "a note: with, commas; and #";
        b.world = 1;
        b.sky_high = SkyColour{true, 0.3125, 0.07, 285.5, 0};
        b.sky_low = SkyColour{false, 0, 0, 0, 0xA0BE0C};
        const double odd[] = {0.1 + 0.2, 1e-7, 123456.789, -0.0007, 2.0 / 3.0, 359.99999999999994};
        for (int k = 0; k < kStuffs; ++k) {
            StuffShift& s = b.shift[static_cast<std::size_t>(k)];
            const double v = odd[k % 6];
            s.turn = true;
            s.hue = 10 + k * 17.25 + v;
            s.from_set = k % 2 == 0;
            s.from = s.from_set ? 100 - v : 0;
            s.spread = k % 3 == 0 ? -1.5 : 0.75 + v;
            s.light_times = 1.25 + std::fabs(v), s.light_plus = -0.125 + v;
            s.chroma_times = 0.5 + std::fabs(v), s.chroma_plus = 0.01 * (k - 10);
            s.tint = 0.003 + std::fabs(v) * 1e-3, s.tint_hue = 250 + v;
            s.contrast = 0.85 + std::fabs(v);
        }
        b.shift[3].spread = 0;  // all one hue
        for (const std::string& kind : detail_kinds()) b.plenty.push_back({kind, kind.size() * 0.37, static_cast<int>(kind.size()) * 13 - 60});
        b.snow = b.lamps = true;
        all.biomes.push_back(b);
        ArchetypeRecord a;
        a.name = "every-knob";
        a.note = "every knob turned";
        for (int k = 0; k < kKnobs; ++k) a.turns.push_back({k, knob_info()[static_cast<std::size_t>(k)].times ? 0.5 + k * 0.0371 : -1 + k * 0.0371});
        all.archetypes.push_back(a);
        all.axes.push_back({"pair", "every-knob", "lush"});
        const Records back = again(all);
        CHECK(back == all, "a record with every field set is another when written and read again:\n%s", write_records(all).c_str());
        bool bits = back.biomes.size() == 1;
        for (int k = 0; bits && k < kStuffs; ++k) {
            const StuffShift &x = all.biomes[0].shift[static_cast<std::size_t>(k)], &y = back.biomes[0].shift[static_cast<std::size_t>(k)];
            bits = same_bits(x.hue, y.hue) && same_bits(x.from, y.from) && same_bits(x.spread, y.spread) && same_bits(x.light_times, y.light_times) &&
                   same_bits(x.light_plus, y.light_plus) && same_bits(x.chroma_times, y.chroma_times) && same_bits(x.chroma_plus, y.chroma_plus) && same_bits(x.tint, y.tint) &&
                   same_bits(x.tint_hue, y.tint_hue) && same_bits(x.contrast, y.contrast);
        }
        CHECK(bits, "a number does not read back as the same double, to the bit");
        // every line of it says what it says once
        const std::string text = write_records(all);
        CHECK(text.find("light times") != std::string::npos && text.find(" minus ") != std::string::npos && text.find(" plus ") != std::string::npos &&
                  text.find("tint ") != std::string::npos && text.find(" toward ") != std::string::npos && text.find("from ") != std::string::npos &&
                  text.find("sky 0.3125 0.07 285.5  #A0BE0C") != std::string::npos && text.find("snowfall on") != std::string::npos && text.find("lamps lit") != std::string::npos,
              "the text of a record with every field set lacks a part:\n%s", text.c_str());
    }

    // ---- every kind of mistake, on its line
    {
        struct Bad {
            const char* text;
            int line;
            const char* says;  // a part of the message
        };
        const Bad bad[] = {
            {"define biome b\nworld temperate\ncolour 3\nend\n", 3, "is not something a biome says"},
            {"define biome b\nworld temperate\ngrss hue 3\nend\n", 3, "is not something a biome says"},
            {"define biome b\nworld temperate\ngrass hue 300 shade 2\nend\n", 3, "is not something a line of a stuff says"},
            {"define archetype a\nnote x\nwarmth 2\nend\n", 3, "is not something an archetype says"},
            {"define biome b\nworld tundra\nend\n", 2, "is not a world"},
            {"define biome b\nworld temperate\nplenty unicorns 2\nend\n", 3, "no kind of thing called 'unicorns' (there are: boulder, stone, tall grass"},
            {"# a note\n\ndefine biome b\nworld temperate\ngrass hue abc\nend\n", 5, "'abc' is not a number"},
            {"define biome b\nworld temperate\ngrass hue 30x\nend\n", 3, "is not a number"},
            {"define biome b\nworld temperate\ngrass hue inf\nend\n", 3, "is not a finite number"},
            {"define biome b\nworld temperate\ngrass hue nan\nend\n", 3, "is not a finite number"},
            {"define archetype a\ntufts 1e999\nend\n", 2, "is not a finite number"},
            {"define archetype a\ntufts 0\nend\n", 2, "a factor is above 0"},
            {"define archetype a\nflowers -1.5\nend\n", 2, "a factor is above 0"},
            {"define biome b\nworld temperate\ngrass light times 0\nend\n", 3, "a factor is above 0"},
            {"define biome b\nworld temperate\nsand chroma times -0.5\nend\n", 3, "a factor is above 0"},
            {"define biome b\nworld temperate\nwater contrast 0\nend\n", 3, "a factor is above 0"},
            {"define biome b\nworld temperate\ngrass hue 3\n", 1, "has no end"},
            {"define biome b\nworld temperate\ndefine biome c\nworld temperate\nend\n", 3, "(line 1) has no end"},
            {"define archetype a\ntufts 2\n", 1, "has no end"},
            {"define biome b\ngrass hue 3\nend\n", 1, "says no world"},
            {"define biome b\nworld temperate\nend\n\ndefine biome b\nworld pine coast\nend\n", 5, "defined twice, differently (lines 1 and 5)"},
            {"define archetype a\ntufts 2\nend\ndefine archetype a\ntufts 3\nend\n", 4, "defined twice, differently"},
            {"define axis x lush nothing\n", 1, "there is no archetype of that name"},
            {"define axis x lush lush\n", 1, "two archetypes"},
            {"define axis x autumn dry\n", 1, "there is no archetype of that name"},
            {"define biome b\nlike nowhere\nend\n", 2, "there is no biome called 'nowhere'"},
            {"define archetype a\nlike autumn\nend\n", 2, "there is no archetype called 'autumn'"},
            {"define biome b\nworld temperate\nlike autumn\nend\n", 3, "comes first"},
            {"define biome autumn\nworld pine coast\nend\n", 1, "is the name of a built-in biome"},
            {"define archetype lush\ntufts 3\nend\n", 1, "is the name of a built-in archetype"},
            {"define biome b\nworld temperate\nworld temperate\nend\n", 3, "twice (lines 2 and 3)"},
            {"define biome b\nworld temperate\ngrass hue 3\ngrass hue 4\nend\n", 4, "twice"},
            {"grass hue 3\n", 1, "outside a record"},
            {"define biome Autumn2\nworld temperate\nend\n", 1, "is not a name"},
            {"define biome b\nworld temperate\nsky #12345 #123456\nend\n", 3, "is not a colour"},
            {"define biome b\nworld temperate\nsky 0.5 0.1\nend\n", 3, "the sky is two colours"},
            {"define biome b\nworld temperate\nplenty leaves 2 4.5\nend\n", 3, "whole number"},
            {"define biome b\nworld temperate\ntint 0.01 toward 30\nend\n", 3, "is not something a biome says"},
            {"define biome b\nworld temperate\nstone tint 0.01 30\nend\n", 3, "toward"},
            {"define biome b\nworld temperate\nend extra\n", 3, "stands alone"},
            {"define thing t\n", 1, "is not a kind of record"},
        };
        for (const Bad& b : bad) {
            Records r;
            std::string why;
            const bool ok = read_records(b.text, r, why);
            const std::string line = "line " + std::to_string(b.line) + ": ";
            CHECK(!ok && why.rfind(line, 0) == 0 && why.find(b.says) != std::string::npos, "the text\n%sis %s: '%s' (wanted on line %d: %s)", b.text, ok ? "read" : "refused",
                  why.c_str(), b.line, b.says);
        }
        // ... but a name defined again with the same content is fine, and so is a copy of a built-in record
        CHECK(read_ok("define biome b\nworld temperate\ngrass hue 3\nend\ndefine biome b\ngrass hue 3\nworld temperate\nend\n").biomes.size() == 1,
              "a record defined twice alike is not one record");
        CHECK(read_ok(write_record(builtin.biomes[2]) + write_record(builtin.archetypes[0])).empty(), "a copy of a built-in record is refused, or added");
        // a file that names a record of another file differently is refused; alike, it is fine
        const Records first = read_ok("define biome dream\nworld temperate\ngrass hue 300\nend\n");
        Records second;
        std::string why;
        CHECK(!read_records("\ndefine biome dream\nworld temperate\ngrass hue 30\nend\n", second, why, &first) && why.rfind("line 2: ", 0) == 0 &&
                  why.find("is known already") != std::string::npos,
              "a record known otherwise is read: %s", why.c_str());
        CHECK(read_records("define biome dream\nworld temperate\ngrass hue 300\nend\n", second, why, &first), "a record known alike is refused: %s", why.c_str());
        Records merged = first;
        CHECK(merge_records(merged, second, why) && merged.biomes.size() == 1, "two files with one record alike do not merge");
        CHECK(!merge_records(merged, read_ok("define biome dream\nworld pine coast\nend\n"), why) && why.find("dream") != std::string::npos,
              "two files with one name for two records merge: %s", why.c_str());
    }

    // ---- like copies, then changes what it names
    {
        const Records r = read_ok(
            "define biome deep autumn\n"
            "like autumn\n"
            "note autumn, later\n"
            "grass hue 70\n"
            "plenty leaves 6 600\n"
            "plenty roots 2\n"
            "end\n"
            "define archetype lusher\n"
            "like lush\n"
            "tufts 2\n"
            "end\n");
        const BiomeRecord& autumn = builtin.biomes[2];
        CHECK(r.biomes.size() == 1 && r.archetypes.size() == 1, "like: %zu biomes, %zu archetypes", r.biomes.size(), r.archetypes.size());
        if (r.biomes.size() == 1) {
            const BiomeRecord& b = r.biomes[0];
            CHECK(b.name == "deep autumn" && b.note == "autumn, later" && b.world == autumn.world && b.sky_high == autumn.sky_high && b.sky_low == autumn.sky_low,
                  "like: the biome did not take autumn's world and sky");
            int same = 0;
            for (int k = 0; k < kStuffs; ++k) same += b.shift[static_cast<std::size_t>(k)] == autumn.shift[static_cast<std::size_t>(k)];
            const StuffShift& grass = b.shift[static_cast<std::size_t>(find_stuff("grass"))];
            CHECK(same == kStuffs - 1 && grass.turn && grass.hue == 70 && grass.spread == 1 && grass.light_times == 1 && grass.chroma_times == 1,
                  "like: %d stuffs as in autumn; the grass line did not replace all of the grass", same);
            int kept = 0, changed = 0;
            for (const Habit& h : b.plenty) {
                const auto it = std::find_if(autumn.plenty.begin(), autumn.plenty.end(), [&](const Habit& o) { return o.kind == h.kind; });
                if (h.kind == "leaves") changed += h.times == 6 && h.wider == 600;
                else if (h.kind == "roots") changed += h.times == 2;
                else kept += it != autumn.plenty.end() && *it == h;
            }
            CHECK(changed == 2 && kept + 1 == static_cast<int>(autumn.plenty.size()) && b.plenty.size() == autumn.plenty.size() + 1, "like: the habits are not autumn's with two changed");
        }
        if (r.archetypes.size() == 1) {
            const ArchetypeRecord& a = r.archetypes[0];
            const ArchetypeRecord& lush = builtin.archetypes[0];
            int same = 0, tufts = 0;
            for (const KnobTurn& t : a.turns) {
                if (t.knob == find_knob("tufts")) tufts += t.value == 2;
                else same += std::find(lush.turns.begin(), lush.turns.end(), t) != lush.turns.end();
            }
            CHECK(a.turns.size() == lush.turns.size() && tufts == 1 && same + 1 == static_cast<int>(lush.turns.size()) && a.note == lush.note,
                  "like lush: %zu turns, %d as lush's", a.turns.size(), same);
        }
    }

    // ---- a stuff turns around where it lies in the record's world, unless the record says where
    {
        // the table holds where the built-in biomes turn their stuffs from: 136 for the grass of temperate, 153 on the pine coast
        CHECK(stuff_hue(0, find_stuff("grass")) == 136 && stuff_hue(1, find_stuff("grass")) == 153 && stuff_hue(1, find_stuff("ice")) == 208 && stuff_hue(0, find_stuff("bloom")) == 350,
              "the table of where stuffs lie is not that of the built-in biomes");
        const Records r = read_ok(
            "define biome over-pine\nworld pine coast\ngrass hue 300\nend\n"
            "define biome over-pine-said\nworld pine coast\ngrass hue 300 from 153\nend\n"
            "define biome over-pine-other\nworld pine coast\ngrass hue 300 from 136\nend\n"
            "define biome over-temperate\nworld temperate\ngrass hue 300\nend\n");
        CHECK(r.biomes.size() == 4 && !r.biomes[0].shift[0].from_set, "the default from is said");
        if (r.biomes.size() == 4) {
            int n[4];
            for (int k = 0; k < 4; ++k) n[k] = register_biome(r.biomes[static_cast<std::size_t>(k)]);
            const auto grass = [](int b) { return grass_inks(Tint{b, 1, 0}).ramps; };
            CHECK(grass(n[0]) == grass(n[1]) && grass(n[0]) != grass(n[2]), "the grass of the pine coast does not turn from 153 by default");
            // the middle of the grass turns to 300 in both worlds: the main ramp of the lawn lies there, give or take the seed's shift
            for (const int b : {n[0], n[3]}) {
                const double h = mean_hue(grass(b)[0]);
                CHECK(hue_apart(h, 300) < 9, "biome %d: the lawn is at hue %.1f, not about 300", b, h);
            }
        }
    }
}

TEST_SUITE(archetypes_mix) {
    const Records& builtin = builtin_records();
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    std::string why;
    // ---- a mix of one archetype has its turns, within the ranges; what it does not turn is at rest
    for (const ArchetypeRecord& a : builtin.archetypes) {
        Knobs k{};
        CHECK(mix_knobs(mix_of({{a.name.c_str(), 1.0}}), nullptr, k, why), "mix %s:1: %s", a.name.c_str(), why.c_str());
        Knobs want = rest_knobs();
        for (const KnobTurn& t : a.turns) want[static_cast<std::size_t>(t.knob)] = std::clamp(t.value, info[static_cast<std::size_t>(t.knob)].lo, info[static_cast<std::size_t>(t.knob)].hi);
        int off = 0;
        for (int n = 0; n < kKnobs; ++n) off += !same_bits(k[static_cast<std::size_t>(n)], want[static_cast<std::size_t>(n)]);
        CHECK(off == 0, "mix %s:1: %d knobs are not its turns", a.name.c_str(), off);
        Style s;
        CHECK(make_mix(mix_of({{a.name.c_str(), 1.0}}), nullptr, s, why) && style_name(s) == "mix " + a.name + ":1" && !s.classic() && s.number == 0,
              "mix %s:1 is named %s", a.name.c_str(), style_name(s).c_str());
    }
    // ---- the order of the parts does not matter, to the bit
    {
        const StyleMix a = mix_of({{"lush", 0.6}, {"tidy", 0.4}, {"warm", 1.3}}), b = mix_of({{"warm", 1.3}, {"lush", 0.6}, {"tidy", 0.4}});
        Knobs ka{}, kb{};
        CHECK(mix_knobs(a, nullptr, ka, why) && mix_knobs(b, nullptr, kb, why), "the mixes: %s", why.c_str());
        int off = 0;
        for (int n = 0; n < kKnobs; ++n) off += !same_bits(ka[static_cast<std::size_t>(n)], kb[static_cast<std::size_t>(n)]);
        Style sa, sb;
        make_mix(a, nullptr, sa, why);
        make_mix(b, nullptr, sb, why);
        CHECK(off == 0 && same_bits(sa.trees, sb.trees) && same_bits(sa.greens.hue, sb.greens.hue) && same_bits(sa.greens.chroma, sb.greens.chroma) && sa.lean == sb.lean &&
                  style_name(sa) == "mix lush:0.6 tidy:0.4 warm:1.3" && style_name(sb) == "mix warm:1.3 lush:0.6 tidy:0.4",
              "the order of the parts of a mix changes %d knobs", off);
        // its inks too, and the inks are those of the style registered for it
        int64_t na = 0, nb = 0;
        CHECK(mix_style(a, nullptr, na, why) && mix_style(b, nullptr, nb, why) && na < -1 && nb < -1, "the mixes are not registered: %s", why.c_str());
        CHECK(grass_inks(Tint{0, 1, na}).ramps == grass_inks(Tint{0, 1, nb}).ramps, "the order of the parts of a mix changes the inks");
        int64_t again = 0;
        CHECK(mix_style(a, nullptr, again, why) && again == na && &style_of(Tint{3, 9, na}) == &style_of(Tint{0, 1, na}), "a mix registered twice gets two numbers");
    }
    // ---- two halves blend in logarithms (the knobs that scale) and as they are (the others)
    for (const auto& [x, y] : {std::pair{"lush", "dry"}, std::pair{"cool", "vivid"}, std::pair{"tidy", "bold"}}) {
        Knobs k{};
        CHECK(mix_knobs(mix_of({{x, 0.5}, {y, 0.5}}), nullptr, k, why), "mix %s %s: %s", x, y, why.c_str());
        const auto turn = [&](const char* name, int n) {
            for (const KnobTurn& t : builtin.archetype(name)->turns)
                if (t.knob == n) return t.value;
            return info[static_cast<std::size_t>(n)].times ? 1.0 : 0.0;
        };
        int off = 0;
        for (int n = 0; n < kKnobs; ++n) {
            const KnobInfo& ki = info[static_cast<std::size_t>(n)];
            const double a = turn(x, n), b = turn(y, n);
            const double want = std::clamp(ki.times ? detmath::exp2(0.5 * detmath::log2(a) + 0.5 * detmath::log2(b)) : 0.5 * a + 0.5 * b, ki.lo, ki.hi);
            off += !same_bits(k[static_cast<std::size_t>(n)], want);
        }
        CHECK(off == 0, "mix %s:0.5 %s:0.5: %d knobs are not the blend", x, y, off);
    }
    // ---- weights out of range, and names of nothing, are refused
    {
        StyleMix m;
        for (const char* bad : {"mix lush:0", "mix lush:-1", "mix lush:2.5", "mix lush:2.0001", "mix lush", "mix lush:", "mix :1", "mix lush:abc", "mix lush:inf", "mix lush:1 lush:0.5",
                                "mix", "lush:1", "blend lush:1"})
            CHECK(!read_mix(bad, m, why) && !why.empty(), "'%s' is read as a mix", bad);
        CHECK(read_mix("mix lush:2 dry:0.001", m, why) && m.parts.size() == 2 && m.parts[0].weight == 2, "a weight of 2 is refused: %s", why.c_str());
        Knobs k{};
        CHECK(!mix_knobs(mix_of({{"lush", 1.0}, {"nothing", 1.0}}), nullptr, k, why) && why.find("no archetype called 'nothing' (there are: lush") != std::string::npos,
              "a mix of nothing is made: %s", why.c_str());
        CHECK(!mix_knobs(mix_of({{"lush", 3.0}}), nullptr, k, why), "a mix with a weight of 3 is made");
        CHECK(!mix_knobs(StyleMix{}, nullptr, k, why), "a mix of no parts is made");
        // an archetype of one's own takes part
        const Records own = read_ok("define archetype sparse\ntufts 0.5\nflowers 0.5\nend\n");
        CHECK(mix_knobs(mix_of({{"sparse", 1.0}, {"lush", 1.0}}), &own, k, why) && k[static_cast<std::size_t>(find_knob("tufts"))] == std::clamp(0.75, 0.45, 2.2),
              "a mix with an archetype of one's own: %s", why.c_str());
    }
    // ---- every mix of two built-in archetypes at weights 1 and 2: the families of things stay calm, every knob within its range
    {
        const int families[] = {find_knob("trees"), find_knob("rocks"), find_knob("grasses"), find_knob("dry_grass"), find_knob("water_plants")};
        const double target = detmath::log2(0.88);
        int mixes = 0, lowered = 0;
        for (std::size_t i = 0; i < builtin.archetypes.size(); ++i)
            for (std::size_t j = i + 1; j < builtin.archetypes.size(); ++j)
                for (const double wi : {1.0, 2.0})
                    for (const double wj : {1.0, 2.0}) {
                        const StyleMix m = mix_of({{builtin.archetypes[i].name.c_str(), wi}, {builtin.archetypes[j].name.c_str(), wj}});
                        Knobs k{};
                        Style s;
                        CHECK(mix_knobs(m, nullptr, k, why) && make_mix(m, nullptr, s, why), "%s: %s", write_mix(m).c_str(), why.c_str());
                        ++mixes;
                        for (int n = 0; n < kKnobs; ++n)
                            CHECK(k[static_cast<std::size_t>(n)] >= info[static_cast<std::size_t>(n)].lo && k[static_cast<std::size_t>(n)] <= info[static_cast<std::size_t>(n)].hi,
                                  "%s: %s is out of its range", write_mix(m).c_str(), info[static_cast<std::size_t>(n)].name);
                        const double after[] = {s.trees, s.rocks, s.grasses, s.dry_grass, s.water_plants};
                        double mean_before = 0, mean_after = 0;
                        bool floor = false;
                        for (int f = 0; f < 5; ++f) {
                            mean_before += detmath::log2(k[static_cast<std::size_t>(families[f])]) / 5;
                            mean_after += detmath::log2(after[f]) / 5;
                            floor = floor || after[f] == info[static_cast<std::size_t>(families[f])].lo;
                        }
                        // not more of all of them together: at most as many as 0.88 of each, on the mean (unless one is as low as it goes);
                        // and no family is raised by it
                        bool raised = false;
                        for (int f = 0; f < 5; ++f) raised = raised || after[f] > k[static_cast<std::size_t>(families[f])];
                        CHECK(!raised && mean_after <= std::max(mean_before, target) + 1e-12 && (mean_after <= target + 1e-12 || floor),
                              "%s: the families of things are not calm: the mean of their logarithms is %.3f (it was %.3f)", write_mix(m).c_str(), mean_after, mean_before);
                        lowered += mean_after < mean_before;
                    }
        CHECK(mixes == 180 && lowered > 30, "%d mixes, %d of them calmed", mixes, lowered);
    }
    // ---- every ramp of a mix runs from dark to light, and spans enough of it, in every built-in biome
    {
        std::vector<int64_t> styles;
        for (const ArchetypeRecord& a : builtin.archetypes) {
            int64_t n = 0;
            if (mix_style(mix_of({{a.name.c_str(), 2.0}}), nullptr, n, why)) styles.push_back(n);
        }
        for (const StyleMix& m : {mix_of({{"bold", 2.0}, {"vivid", 2.0}}), mix_of({{"soft", 2.0}, {"muted", 2.0}}), mix_of({{"dry", 2.0}, {"warm", 2.0}, {"bold", 2.0}}),
                                  mix_of({{"lush", 2.0}, {"cool", 2.0}, {"soft", 2.0}})}) {
            int64_t n = 0;
            if (mix_style(m, nullptr, n, why)) styles.push_back(n);
        }
        int ramps = 0;
        for (const int64_t st : styles)
            for (int b = 0; b < static_cast<int>(builtin_biomes().size()); ++b)
                for (const Material& m : materials()) {
                    const Inks mine = m.inks(Tint{b, 3, st});
                    for (std::size_t r = 0; r < mine.ramps.size(); ++r) {
                        if ((mine.ramps[r][kMidTone] >> 24) == 0) continue;
                        double least = 1.0;
                        for (int t = 1; t < kTones; ++t)
                            least = std::min(least, rgba_to_oklab(mine.ramps[r][static_cast<std::size_t>(t)]).L - rgba_to_oklab(mine.ramps[r][static_cast<std::size_t>(t - 1)]).L);
                        const double span = rgba_to_oklab(mine.ramps[r][kTones - 1]).L - rgba_to_oklab(mine.ramps[r][0]).L;
                        ++ramps;
                        CHECK(least > 0.004 && span > 0.12, "%s, %s, %s ramp %zu: steps of %.4f, a span of %.3f", style_name(style_of(Tint{0, 1, st})).c_str(), builtin_biomes()[static_cast<std::size_t>(b)].name,
                              m.name, r, least, span);
                    }
                }
        CHECK(styles.size() == 14 && ramps > 10000, "%zu mixes, %d ramps", styles.size(), ramps);
    }
}
