// tilegen archetypes: the records of biomes, archetypes and axes (see
// archetypes.hpp), printed and checked; the archetypes and mixes of them on a
// piece of the village; the biomes of the files given on pieces of the coast,
// the village and the town.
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

// The record(s) of a name, built-in or of the files given, as text.
void print_record(const Options& o, const std::string& name) {
    std::string out;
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
    }
    for (const ArchetypeRecord& a : records.archetypes)
        std::printf("  archetype %s: %zu knob%s%s%s\n", a.name.c_str(), a.turns.size(), s_if(a.turns.size()), a.note.empty() ? "" : ": ", a.note.c_str());
    for (const AxisRecord& x : records.axes) std::printf("  axis %s: %s and %s\n", x.name.c_str(), x.first.c_str(), x.second.c_str());
}

std::string file_name(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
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
