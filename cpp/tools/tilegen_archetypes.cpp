// tilegen archetypes: the records of biomes, archetypes and axes (see
// archetypes.hpp), printed and checked; the archetypes and mixes of them on a
// piece of the village; the biomes of the files given on pieces of the coast,
// the village and the town; biomes from seeds (--generate A-B) and the loose
// mode (--freedom).
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace tilegen_tool {

namespace {

std::string file_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The record(s) of a name, built-in, of the files given or of the generator, as text.
void print_record(const Options& o, const std::string& asked) {
    const std::string name = asked == "generated" ? generated_name(o.seed) : asked;
    std::string out;
    uint64_t seed = 0;
    if (generated_seed(name, o.seed, seed))
        out += "# The biome and the archetype that seed " + std::to_string(seed) + " makes (" + generated_scheme(seed) +
               "). To keep a copy that you change,\n# give it a name of your own: generated-N is the generator's.\n\n";
    if (const BiomeRecord* r = find_biome_record(name, &o.records)) out += write_record(*r);
    if (const ArchetypeRecord* r = find_archetype_record(name, &o.records)) out += (out.empty() ? "" : "\n") + write_record(*r);
    const AxisRecord* x = o.records.axis(name);
    if (!x) x = builtin_records().axis(name);
    if (x) out += (out.empty() ? "" : "\n") + write_record(*x);
    if (out.empty()) fail("no biome, archetype or axis called " + name);
    std::fputs(out.c_str(), stdout);
}

// A file of records: what it holds, or its first error.
void check_file(const Options& o, const std::string& path) {
    Records records;
    std::string why;
    if (!read_records(file_text(path), records, why, &o.records)) fail(path + ": " + why);
    const auto s_if = [](std::size_t n) { return n == 1 ? "" : "s"; };
    std::printf("%s: %zu biome%s, %zu archetype%s, %zu %s\n", path.c_str(), records.biomes.size(), s_if(records.biomes.size()), records.archetypes.size(),
                s_if(records.archetypes.size()), records.axes.size(), records.axes.size() == 1 ? "axis" : "axes");
    for (const BiomeRecord& b : records.biomes) {
        int stuffs = 0;
        for (const StuffShift& sh : b.shift) stuffs += !sh.none();
        std::printf("  biome %s, over %s: %d stuff%s turned, %zu habit%s%s%s%s%s\n", b.name.c_str(), world_name(b.world), stuffs, stuffs == 1 ? "" : "s", b.plenty.size(),
                    s_if(b.plenty.size()), b.snow ? ", snowfall" : "", b.lamps ? ", lamps lit" : "", b.note.empty() ? "" : ": ", b.note.c_str());
        // the rules of legibility, in the classic style
        const std::vector<RuleCheck> fails = rule_failures(Tint{register_biome(b), o.seed, 0});
        if (fails.empty()) std::printf("    legible: it keeps every rule of legibility\n");
        for (const RuleCheck& c : fails) std::printf("    breaks %s\n", c.text().c_str());
    }
    for (const ArchetypeRecord& a : records.archetypes)
        std::printf("  archetype %s: %zu knob%s%s%s\n", a.name.c_str(), a.turns.size(), s_if(a.turns.size()), a.note.empty() ? "" : ": ", a.note.c_str());
    for (const AxisRecord& x : records.axes) std::printf("  axis %s: %s and %s\n", x.name.c_str(), x.first.c_str(), x.second.c_str());
}

std::string file_name(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

// A note in lines of about `width` characters, broken after commas.
std::vector<std::string> lines_of(const std::string& note, std::size_t width) {
    std::vector<std::string> out;
    std::string line;
    for (std::size_t pos = 0; pos < note.size();) {
        std::size_t comma = note.find(", ", pos);
        const std::string part = note.substr(pos, comma == std::string::npos ? std::string::npos : comma + 1 - pos);
        if (!line.empty() && line.size() + 1 + part.size() > width) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + part;
        pos = comma == std::string::npos ? note.size() : comma + 2;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

// A piece of a sample map to draw: the map as it is to be drawn, and the tiles to crop.
struct Cut {
    MapSpec spec;
    int x = 0, y = 0, w = 0, h = 0;  // tiles
};

// Draws the pieces, on as many threads as asked: the same pictures whatever their number.
std::vector<Image> draw_cuts(const std::vector<Cut>& cuts, int threads) {
    std::vector<Image> out(cuts.size());
    parallel_for(static_cast<int>(cuts.size()), threads, [&](int k) {
        const Cut& c = cuts[static_cast<std::size_t>(k)];
        const int T = c.spec.tile;
        out[static_cast<std::size_t>(k)] = crop(render_map(c.spec), c.x * T, c.y * T, c.w * T, c.h * T);
    });
    return out;
}

// The generated biomes of the seeds asked for, on a piece of the village at 32 pixels and at 16 (shown twice as large).
void generated_sheet(const Options& o) {
    std::vector<Cut> cuts;
    std::vector<uint64_t> seeds;
    for (uint64_t seed = o.generate_from; seed <= o.generate_to; ++seed) seeds.push_back(seed);
    // (the biomes first, on as many threads: drawing them asks for them)
    parallel_for(static_cast<int>(seeds.size()), o.threads, [&](int k) { generated_biome(seeds[static_cast<std::size_t>(k)]); });
    for (const uint64_t seed : seeds)
        for (const int T : {32, 16}) {
            Cut c;
            if (!sample_map("village", o.seed, c.spec)) fail("no sample map called village");
            c.spec.biome = generated_name(seed);
            c.spec.style = 0;
            c.spec.tile = T;
            c.x = 3, c.y = 3, c.w = 8, c.h = 6;
            std::string why;
            if (!check_map(c.spec, why)) fail("the village in " + c.spec.biome + ": " + why);
            cuts.push_back(c);
        }
    const std::vector<Image> pictures = draw_cuts(cuts, o.threads);
    std::vector<SheetItem> items;
    for (std::size_t k = 0; k < seeds.size(); ++k) {
        const BiomeRecord& r = generated_biome(seeds[k]);
        std::vector<std::string> caption = {r.name + ": " + generated_scheme(seeds[k]) + ", over " + world_name(r.world)};
        for (const std::string& line : lines_of(r.note, 44)) caption.push_back(line);
        items.push_back({pictures[2 * k], caption, 1});
        items.push_back({pictures[2 * k + 1], {"16 pixels, shown twice as large"}, 2});
    }
    SheetOptions so;
    so.zoom = 1;
    so.gap = 10;
    so.text_scale = 1;
    so.columns = 4;
    const std::string file = "generated_" + std::to_string(o.generate_from) + "-" + std::to_string(o.generate_to) + ".png";
    save(o.out + "/" + file,
         make_sheet("Generated biomes, seeds " + std::to_string(o.generate_from) + " to " + std::to_string(o.generate_to) + ": a piece of the village at 32 and at 16 pixels, in the classic style",
                    items, so));
    std::printf("%s  %zu generated biomes on a piece of the village at 32 and at 16 pixels (the village of seed %llu, in the classic style)\n", file.c_str(), seeds.size(),
                static_cast<unsigned long long>(o.seed));
    for (const uint64_t seed : seeds) {
        const GeneratedBiome& g = generated_biome_info(seed);
        std::printf("  %s: %s, over %s; %s%s\n", g.record.name.c_str(), generated_scheme(seed).c_str(), world_name(g.record.world), g.record.note.c_str(),
                    g.draws > 1 ? (", drawn " + std::to_string(g.draws) + " times").c_str() : (g.repairs > 0 ? (", repaired in " + std::to_string(g.repairs) + " rounds").c_str() : ""));
    }
}

// The loose mode: a piece of the village at five freedoms for six seeds, in temperate and in autumn; the town and the
// works at freedom 1 for four seeds.
void freedom_sheets(const Options& o) {
    const double kFreedoms[] = {0, 0.25, 0.5, 0.75, 1};
    std::vector<Cut> cuts;
    std::vector<std::string> rows;
    for (const char* biome : {"temperate", "autumn"})
        for (uint64_t k = 0; k < 6; ++k) {
            const uint64_t seed = o.seed + k;
            rows.push_back(std::string(biome) + ", seed " + std::to_string(seed));
            for (const double f : kFreedoms) {
                Cut c;
                if (!sample_map("village", seed, c.spec)) fail("no sample map called village");
                c.spec.biome = biome;
                c.spec.freedom = Freedom{f, f};
                c.x = 3, c.y = 3, c.w = 8, c.h = 6;
                cuts.push_back(c);
            }
        }
    std::vector<Image> pictures = draw_cuts(cuts, o.threads);
    std::vector<SheetItem> items;
    for (std::size_t k = 0; k < cuts.size(); ++k) {
        const MapSpec& spec = cuts[k].spec;
        std::vector<std::string> caption = {k % 5 == 0 ? rows[k / 5] + ": freedom 0" : "freedom " + write_freedom(spec.freedom)};
        const Tint tint = tint_of(spec);
        caption.push_back(style_name(style_of(tint)));
        items.push_back({pictures[k], caption, 1});
    }
    SheetOptions so;
    so.zoom = 1;
    so.gap = 10;
    so.text_scale = 1;
    so.columns = 5;
    save(o.out + "/freedom.png",
         make_sheet("The loose mode: a piece of the village at freedom 0, 0.25, 0.5, 0.75 and 1 (biome and style), six seeds, in temperate and in autumn", items, so));
    std::printf("freedom.png  a piece of the village at freedom 0, 0.25, 0.5, 0.75 and 1, for the seeds %llu to %llu, from temperate and from autumn\n",
                static_cast<unsigned long long>(o.seed), static_cast<unsigned long long>(o.seed + 5));

    // the town and the works at freedom 1: buildings, objects and lines in strange worlds
    cuts.clear();
    for (uint64_t k = 0; k < 4; ++k)
        for (const char* map : {"town", "works"}) {
            Cut c;
            if (!sample_map(map, o.seed + k, c.spec)) fail(std::string("no sample map called ") + map);
            c.spec.freedom = Freedom{1, 1};
            if (std::string(map) == "town") c.x = 17, c.y = 6, c.w = 12, c.h = 9;
            else c.x = 0, c.y = 8, c.w = 16, c.h = 14;  // (the fronts of the halls, the yard with its plant and pipes, the canal)
            cuts.push_back(c);
        }
    pictures = draw_cuts(cuts, o.threads);
    items.clear();
    for (std::size_t k = 0; k < cuts.size(); ++k) {
        const Tint tint = tint_of(cuts[k].spec);
        std::vector<std::string> caption = {std::string(cuts[k].spec.layers[0].stack) + ", seed " + std::to_string(cuts[k].spec.seed) + ", freedom 1: " + style_name(style_of(tint))};
        for (const std::string& line : lines_of(biome_record(tint.biome).note, 70)) caption.push_back(line);
        items.push_back({pictures[k], caption, 1});
    }
    so.columns = 2;
    save(o.out + "/freedom_town_works.png", make_sheet("The town and the works at freedom 1: buildings, objects and lines in strange worlds", items, so));
    std::printf("freedom_town_works.png  the town and the works at freedom 1, for the seeds %llu to %llu\n", static_cast<unsigned long long>(o.seed),
                static_cast<unsigned long long>(o.seed + 3));
}

}  // namespace

void run_archetypes(const Options& o) {
    if (o.print == "*") {
        std::fputs(builtin_text(), stdout);
        return;
    }
    if (!o.print.empty()) {
        print_record(o, o.print);
        return;
    }
    if (!o.check.empty()) {
        check_file(o, o.check);
        return;
    }
    if (o.generate_from > 0 || o.freedom_sheet) {
        if (o.generate_from > 0) generated_sheet(o);
        if (o.freedom_sheet) freedom_sheets(o);
        return;
    }
    const uint64_t seed = o.seed;
    const std::string dir = o.out + "/";
    // A piece of a sample map, on tiles of T pixels: in a biome (by number) and a style (a mix, or a number).
    struct Piece {
        const char* map;
        int x, y, w, h;  // tiles
    };
    const Piece kVillage{"village", 3, 3, 8, 6}, kCoast{"coast", 6, 4, 8, 5}, kTown{"town", 17, 6, 12, 9};
    const auto piece = [&](const Piece& p, int biome, const StyleMix& mix, int64_t style, int T) {
        MapSpec spec;
        if (!sample_map(p.map, seed, spec)) fail(std::string("no sample map called ") + p.map);
        set_biome(spec, biome);
        spec.tile = T;
        spec.style = style;
        spec.mix = mix;
        std::string why;
        if (!carry_records(spec, o.records, why) || !check_map(spec, why)) fail(std::string(p.map) + ": " + why);
        return crop(render_map(spec), p.x * T, p.y * T, p.w * T, p.h * T);
    };
    const auto mix_of = [](std::initializer_list<std::pair<const char*, double>> parts) {
        StyleMix m;
        for (const auto& [name, weight] : parts) m.parts.push_back({name, weight});
        return m;
    };
    SheetOptions so;
    so.zoom = 1;
    so.gap = 10;
    so.text_scale = 1;
    const Image classic = piece(kVillage, 0, {}, 0, 32);
    // ---- the archetypes alone, an axis to a row, beside the classic style; then those of the files given
    {
        std::vector<SheetItem> items;
        const auto row = [&](const std::string& what, const std::vector<std::string>& names) {
            items.push_back({classic, {"classic", what}, 0});
            for (const std::string& name : names) items.push_back({piece(kVillage, 0, mix_of({{name.c_str(), 1.0}}), -1, 32), {name, "mix " + name + ":1"}, 0});
        };
        for (const AxisRecord& x : builtin_records().axes) row("the axis " + x.name, {x.first, x.second});
        for (std::size_t k = 0; k < o.records.archetypes.size(); k += 2) {
            std::vector<std::string> names = {o.records.archetypes[k].name};
            if (k + 1 < o.records.archetypes.size()) names.push_back(o.records.archetypes[k + 1].name);
            row("of your own", names);
        }
        so.columns = 3;
        save(dir + "archetypes.png", make_sheet("The archetypes alone, each beside the classic style: a piece of the village at 32 pixels", items, so));
        std::printf("archetypes.png  %zu pictures: the ten archetypes%s, each beside the classic style\n", items.size(), o.records.archetypes.empty() ? "" : " and those of the files");
    }
    // ---- mixes: from lush to dry in five steps, and two mixes of three
    {
        std::vector<SheetItem> items;
        const std::vector<StyleMix> mixes = {mix_of({{"lush", 1.0}}),
                                             mix_of({{"lush", 0.75}, {"dry", 0.25}}),
                                             mix_of({{"lush", 0.5}, {"dry", 0.5}}),
                                             mix_of({{"lush", 0.25}, {"dry", 0.75}}),
                                             mix_of({{"dry", 1.0}}),
                                             mix_of({{"lush", 0.7}, {"tidy", 0.6}, {"warm", 0.8}}),
                                             mix_of({{"dry", 0.8}, {"wild", 0.7}, {"cool", 0.9}})};
        for (const StyleMix& m : mixes) items.push_back({piece(kVillage, 0, m, -1, 32), {write_mix(m)}, 0});
        items.push_back({classic, {"classic"}, 0});
        so.columns = 5;
        save(dir + "mixes.png", make_sheet("Styles mixed by hand: from lush to dry in five steps; two mixes of three; the classic style", items, so));
        std::printf("mixes.png  %zu pictures\n", items.size());
    }
    // ---- every biome of the files given: the coast, the village and the town, at 32 and at 16 pixels
    for (const BiomeRecord& r : o.records.biomes) {
        const int number = register_biome(r);
        if (number < 0) continue;
        std::vector<SheetItem> items;
        for (const int T : {32, 16})
            for (const Piece* p : {&kCoast, &kVillage, &kTown}) {
                const Image img = piece(*p, number, {}, 0, T);
                // each piece at its own size, and on the sheet (those of 16 pixels twice as large)
                save(dir + "biome_" + file_name(r.name) + "_" + p->map + "_t" + std::to_string(T) + ".png", img);
                items.push_back({img, {std::string(p->map) + ", " + std::to_string(T) + " pixels" + (T == 16 ? " (shown twice as large)" : "")}, T == 16 ? 2 : 1});
            }
        so.columns = 3;
        const std::string file = "biome_" + file_name(r.name) + ".png";
        save(dir + file, make_sheet(r.name + (r.note.empty() ? "" : ": " + r.note), items, so));
        std::printf("%s  the coast, the village and the town in %s (over %s), at 32 and 16 pixels; each piece also by itself\n", file.c_str(), r.name.c_str(),
                    world_name(r.world));
    }
}

}  // namespace tilegen_tool
