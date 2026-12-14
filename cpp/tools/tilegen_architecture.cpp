// tilegen architecture: architectures as records (see architecture.hpp),
// printed and checked; one street (the same rectangles and seeds) in every
// architecture at 32 and at 16 pixels; a hall, a town wall and a module in
// each; the town in the architectures that seeds make (--generate A-B). And
// the town of `tilegen buildings` in an architecture, and the pictures of
// the gallery.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "spritegen/tiles.hpp"
#include "spritegen/tiles/architecture.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace tilegen_tool {

namespace {

std::string text_of_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string as_file_name(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

// A note in lines of about `width` characters, broken after commas and semicolons.
std::vector<std::string> note_lines(const std::string& note, std::size_t width) {
    std::vector<std::string> out;
    std::string line;
    for (std::size_t pos = 0; pos < note.size();) {
        const std::size_t stop = note.find_first_of(",;", pos);
        const bool more = stop != std::string::npos && stop + 1 < note.size();
        const std::string part = note.substr(pos, more ? stop + 1 - pos : std::string::npos);
        if (!line.empty() && line.size() + 1 + part.size() > width) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + part;
        pos = more ? note.find_first_not_of(' ', stop + 1) : note.size();
        if (pos == std::string::npos) pos = note.size();
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

// An architecture the tool draws: its number (see register_architecture) and its record.
struct Shown {
    int number = 0;
    const ArchitectureRecord* record = nullptr;
};

// The architecture named with --architecture; or else the built-in ones, then those of the files given.
std::vector<Shown> shown(const Options& o) {
    std::vector<Shown> all;
    if (!o.architecture.empty()) {
        int number = 0;
        std::string why;
        if (!architecture_number(o.architecture, &o.records, o.seed, number, why)) fail("--architecture: " + why);
        all.push_back({number, &architecture_record(number)});
        return all;
    }
    const std::vector<ArchitectureRecord>& builtin = builtin_architectures();
    for (std::size_t k = 0; k < builtin.size(); ++k) all.push_back({static_cast<int>(k), &builtin[k]});
    for (const ArchitectureRecord& r : o.records.architectures) {
        const int number = register_architecture(r);
        if (number >= static_cast<int>(builtin.size())) all.push_back({number, &architecture_record(number)});
    }
    return all;
}

// The street: lots along the north side of a street of cobbles, their fronts on it; the same rectangles and seeds
// for every architecture. A lot whose house an architecture refuses stays empty (and `refused` says why).
const int kLots[][2] = {{5, 6}, {7, 6}, {6, 7}, {8, 7}, {5, 5}};
constexpr int kLotsDeep = 7;

MapSpec street(uint64_t seed, int architecture, int T, std::vector<std::string>* refused = nullptr) {
    MapSpec spec;
    int wide = 1;
    for (const auto& lot : kLots) wide += lot[0] + 1;
    spec.W = wide;
    spec.H = 1 + kLotsDeep + 2;
    spec.tile = T;
    spec.seed = seed;
    spec.biome = "temperate";
    spec.style = 0;
    spec.weather = 1;
    spec.details = 0;
    const int foot = 1 + kLotsDeep;
    spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), 2)}};
    for (int j = foot; j <= spec.H; ++j)
        for (int i = 0; i <= spec.W; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * (spec.W + 1) + i)] = 3;
    int x = 1, k = 0;
    for (const auto& lot : kLots) {
        Building b;
        b.x = x, b.y = foot - lot[1], b.w = lot[0], b.h = lot[1];
        b.seed = seed * 1000 + static_cast<uint64_t>(k) + 1;
        b.architecture = architecture;
        std::string why;
        if (check_building(b, spec.W, spec.H, why, T)) spec.buildings.push_back(b);
        else if (refused) refused->push_back(why);
        x += lot[0] + 1;
        ++k;
    }
    // (the map names its architecture, and carries the record of one that is of a file)
    std::string why;
    Records own;
    own.architectures.push_back(architecture_record(architecture));
    if (!set_architecture(spec, own.architectures[0].name, &own, why)) fail("the street: " + why);
    if (!check_map(spec, why)) fail("the street in " + spec.architecture + ": " + why);
    return spec;
}

// A building alone on a patch of its ground with a street before it.
Image on_ground(const Building& b, const char* stack, uint8_t under, uint8_t street_ground, uint64_t seed, int T) {
    MapSpec spec;
    spec.W = b.x + b.w + 2;
    spec.H = b.y + b.h + 2;
    spec.tile = T;
    spec.seed = seed;
    spec.biome = "temperate";
    spec.style = 0;
    spec.weather = 1;
    spec.details = 0;
    spec.layers = {{stack, std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), under)}};
    for (int j = b.y + b.h; j <= spec.H; ++j)
        for (int i = 0; i <= spec.W; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * (spec.W + 1) + i)] = street_ground;
    spec.buildings = {b};
    return render_map(spec, 0);
}

// Pictures side by side, their tops level, `gap` pixels apart, on the ground of a sheet.
Image beside(const std::vector<Image>& pictures, int gap) {
    int wide = 0, high = 0;
    for (const Image& p : pictures) wide += p.width + (wide > 0 ? gap : 0), high = std::max(high, p.height);
    Image out;
    out.resize(std::max(wide, 1), std::max(high, 1));
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x) out.set(x, y, SheetOptions().background);
    int x = 0;
    for (const Image& p : pictures) {
        blit(out, p, x, 0);
        x += p.width + gap;
    }
    return out;
}

// The caption of an architecture: its name, and its note in lines.
std::vector<std::string> caption_of(const ArchitectureRecord& r, std::size_t width, const std::string& more = "") {
    std::vector<std::string> caption = {r.name + more};
    for (const std::string& line : note_lines(r.note, width)) caption.push_back(line);
    return caption;
}

// A sample map in an architecture (by number), as the tool draws it.
MapSpec sample_in(const char* scene, uint64_t seed, const Shown& a, int T) {
    MapSpec spec;
    std::string why;
    Records own;
    own.architectures.push_back(*a.record);
    if (!sample_map_in(scene, seed, a.record->name, &own, spec, why)) fail(std::string(scene) + " in " + a.record->name + ": " + why);
    spec.tile = T;
    spec.weather = 1;
    if (!check_map(spec, why)) fail(std::string("the ") + scene + " in " + a.record->name + ": " + why);
    return spec;
}

// The piece of the town that the sheets of generated architectures show: the houses of its two upper rows east of
// the street from the north, with their streets.
constexpr int kPieceX = 14, kPieceY = 0, kPieceW = 18, kPieceH = 18;

Image town_piece(uint64_t seed, const Shown& a, int T) {
    const MapSpec spec = sample_in("town", seed, a, T);
    return crop(render_map(spec), kPieceX * T, kPieceY * T, kPieceW * T, kPieceH * T);
}

// How a generated architecture was made, for a caption or a list.
std::string made(const GeneratedArchitecture& g) {
    std::string s = std::to_string(g.fit) + " of " + std::to_string(g.tried) + " houses fit";
    if (g.draws > 1) s += ", drawn " + std::to_string(g.draws) + " times";
    if (g.repairs > 0) s += ", repaired in " + std::to_string(g.repairs) + " round" + (g.repairs == 1 ? "" : "s");
    if (!g.sound) s += ", kept to the classic proportions";
    if (!g.why.empty()) s += "; as first drawn: " + g.why;
    return s;
}

// The town in the architectures that the seeds asked for make, at 32 pixels and at 16 (shown twice as large).
void generated_sheet(const Options& o) {
    std::vector<uint64_t> seeds;
    for (uint64_t seed = o.generate_from; seed <= o.generate_to; ++seed) seeds.push_back(seed);
    // (the architectures first, on as many threads: drawing them asks for them)
    parallel_for(static_cast<int>(seeds.size()), o.threads, [&](int k) { generated_architecture(seeds[static_cast<std::size_t>(k)]); });
    std::vector<Shown> all;
    for (const uint64_t seed : seeds) {
        const ArchitectureRecord& r = generated_architecture(seed);
        all.push_back({register_architecture(r), &r});
    }
    std::vector<Image> pictures(all.size() * 2);
    parallel_for(static_cast<int>(pictures.size()), o.threads, [&](int k) { pictures[static_cast<std::size_t>(k)] = town_piece(o.seed, all[static_cast<std::size_t>(k) / 2], k % 2 ? 16 : 32); });
    std::vector<SheetItem> items;
    for (std::size_t k = 0; k < all.size(); ++k) {
        items.push_back({pictures[2 * k], caption_of(*all[k].record, 70), 1});
        items.push_back({pictures[2 * k + 1], {"16 pixels, shown twice as large"}, 2});
    }
    SheetOptions so;
    so.zoom = 1;
    so.gap = 10;
    so.text_scale = 1;
    so.columns = 2;
    const std::string file = "architecture_generated_" + std::to_string(o.generate_from) + "-" + std::to_string(o.generate_to) + ".png";
    save(o.out + "/" + file, make_sheet("Architectures from seeds " + std::to_string(o.generate_from) + " to " + std::to_string(o.generate_to) +
                                            ": a piece of the town in each, at 32 and at 16 pixels",
                                        items, so));
    std::printf("%s  %zu generated architectures on a piece of the town at 32 and at 16 pixels (the town of seed %llu)\n", file.c_str(), seeds.size(),
                static_cast<unsigned long long>(o.seed));
    for (const uint64_t seed : seeds) {
        const GeneratedArchitecture& g = generated_architecture_info(seed);
        std::printf("  %s: %s; %s\n", g.record.name.c_str(), g.record.note.c_str(), made(g).c_str());
    }
}

// The record of a name, built in, of the files given or of the generator, as text.
void print_record(const Options& o, const std::string& asked) {
    const std::string name = asked == "generated" ? generated_name(o.seed) : asked;
    uint64_t seed = 0;
    std::string out;
    if (generated_seed(name, o.seed, seed))
        out += "# The architecture that seed " + std::to_string(seed) + " makes (" + made(generated_architecture_info(seed)) +
               "). To keep a copy that you change,\n# give it a name of your own: generated-N is the generator's.\n\n";
    const ArchitectureRecord* r = find_architecture_record(name, &o.records);
    if (!r) {
        std::string known;
        for (const ArchitectureRecord& b : builtin_architectures()) known += (known.empty() ? "" : ", ") + b.name;
        fail("no architecture called " + name + " (there are: " + known + "; and generated-N, the one that seed N makes)");
    }
    out += write_record(*r);
    std::fputs(out.c_str(), stdout);
}

// A file of records: the architectures it holds and how each builds, or its first error with its line.
void check_file(const Options& o, const std::string& path) {
    Records records;
    std::string why;
    if (!read_records(text_of_file(path), records, why, &o.records)) fail(path + ": " + why);
    const std::size_t n = records.architectures.size();
    std::printf("%s: %zu architecture%s", path.c_str(), n, n == 1 ? "" : "s");
    if (!records.biomes.empty() || !records.archetypes.empty() || !records.axes.empty())
        std::printf(" (and %zu other records: see tilegen archetypes --check)", records.biomes.size() + records.archetypes.size() + records.axes.size());
    std::printf("\n");
    for (const ArchitectureRecord& r : records.architectures) {
        std::printf("  architecture %s%s%s\n", r.name.c_str(), r.note.empty() ? "" : ": ", r.note.c_str());
        // how it builds: houses of every size, and the sample scenes
        const ArchitectureTrial t = try_architecture(r);
        std::printf("    of %d houses from 3 x 4 to 12 x 10 tiles, %d fit and %d are refused with a reason", t.tried, t.fit, t.refused);
        if (t.barren > 0) std::printf("; %d of the rectangles that the sample scenes give a house take%s none", t.barren, t.barren == 1 ? "s" : "");
        std::printf("\n");
        if (!t.broken.empty()) std::printf("    a house that is not sound: %s\n", t.broken.c_str());
        else std::printf("    every house that fits is sound (inside its rectangle on the screen, its shadow in reach, its door on the street)\n");
        if (t.other.empty()) std::printf("    its halls and modules fit the rectangles of the sample scenes, and the scenes can be built in it (town, walled, works, station; seeds 1 to 3)\n");
        else std::printf("    cannot be built in it: %s\n", t.other.c_str());
    }
}

// The street in every architecture shown, at T pixels (zoomed for the sheet).
std::vector<SheetItem> street_items(const Options& o, const std::vector<Shown>& all, int T, int zoom, bool say) {
    std::vector<Image> pictures(all.size());
    std::vector<std::vector<std::string>> refused(all.size());
    parallel_for(static_cast<int>(all.size()), o.threads, [&](int k) {
        const std::size_t at = static_cast<std::size_t>(k);
        pictures[at] = render_map(street(o.seed, all[at].number, T, &refused[at]));
    });
    std::vector<SheetItem> items;
    for (std::size_t k = 0; k < all.size(); ++k) {
        const std::string more = refused[k].empty() ? "" : " (" + std::to_string(refused[k].size()) + " of its lots take no house)";
        items.push_back({pictures[k], caption_of(*all[k].record, 180, more), zoom});
        if (say)
            for (const std::string& why : refused[k]) std::printf("  the street in %s: %s\n", all[k].record->name.c_str(), why.c_str());
    }
    return items;
}

}  // namespace

void run_architecture(const Options& o) {
    if (o.print == "*") {
        std::fputs(builtin_architecture_text(), stdout);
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
    if (o.generate_from > 0) {
        generated_sheet(o);
        return;
    }
    const std::string dir = o.out + "/";
    const std::vector<Shown> all = shown(o);
    SheetOptions so;
    so.zoom = 1;
    so.gap = 10;
    so.text_scale = 1;
    so.columns = 1;
    // ---- the street, at 32 pixels and at 16 (shown twice as large)
    save(dir + "architecture_street.png", make_sheet("One street in every architecture: the same lots and seeds, at 32 pixels", street_items(o, all, 32, 1, true), so));
    save(dir + "architecture_street_16.png",
         make_sheet("One street in every architecture: the same lots and seeds, at 16 pixels (shown twice as large)", street_items(o, all, 16, 2, false), so));
    std::printf("architecture_street.png, architecture_street_16.png  the street of seed %llu in %zu architecture%s\n", static_cast<unsigned long long>(o.seed), all.size(),
                all.size() == 1 ? "" : "s");
    // ---- a hall, a town wall and a module in each
    {
        struct Kind {
            const char* name;
            const char* stack;
            uint8_t under, street;
            int w, h;
        };
        const Kind kKinds[] = {{"hall", "works", 2, 3, 8, 8}, {"rampart", "town", 2, 3, 13, 14}, {"module", "station", 1, 2, 7, 6}};
        struct Job {
            std::size_t of;
            const Kind* kind;
            Building b;
            bool fits = false;
            std::string why;
            Image image;
        };
        std::vector<Job> jobs;
        for (std::size_t k = 0; k < all.size(); ++k)
            for (const Kind& kind : kKinds) {
                Job j{k, &kind, {}, false, "", {}};
                // (with room about it for all that stands beyond its rectangle: the towers of a town wall, a stack)
                j.b.kind = kind.name, j.b.x = 2, j.b.y = 3, j.b.w = kind.w, j.b.h = kind.h;
                j.b.seed = o.seed * 53 + 7;
                j.b.architecture = all[k].number;
                j.fits = check_building(j.b, j.b.x + j.b.w + 2, j.b.y + j.b.h + 2, j.why);
                jobs.push_back(j);
            }
        parallel_for(static_cast<int>(jobs.size()), o.threads, [&](int k) {
            Job& j = jobs[static_cast<std::size_t>(k)];
            if (j.fits) j.image = on_ground(j.b, j.kind->stack, j.kind->under, j.kind->street, o.seed, 32);
        });
        // (the three of an architecture side by side; one that does not fit its rectangle is left out, and said)
        std::vector<SheetItem> items;
        for (std::size_t k = 0; k < all.size(); ++k) {
            std::vector<Image> row;
            std::string what;
            for (const Job& j : jobs) {
                if (j.of != k) continue;
                if (!j.fits) {
                    std::printf("  a %s in %s: %s\n", j.kind->name, all[k].record->name.c_str(), j.why.c_str());
                    continue;
                }
                row.push_back(j.image);
                what += (what.empty() ? ": a " : ", a ") + std::string(j.kind->name);
            }
            if (!row.empty()) items.push_back({beside(row, 8), {all[k].record->name + what}, 0});
        }
        so.columns = 1;
        save(dir + "architecture_kinds.png", make_sheet("A hall, a town wall and a module in every architecture, at 32 pixels", items, so));
        std::printf("architecture_kinds.png  a hall, a town wall and a module in each\n");
    }
    // ---- a piece of the town in each
    {
        std::vector<Image> pictures(all.size());
        parallel_for(static_cast<int>(all.size()), o.threads, [&](int k) { pictures[static_cast<std::size_t>(k)] = town_piece(o.seed, all[static_cast<std::size_t>(k)], 32); });
        std::vector<SheetItem> items;
        for (std::size_t k = 0; k < all.size(); ++k) items.push_back({pictures[k], caption_of(*all[k].record, 90), 0});
        so.columns = 2;
        save(dir + "architecture_town.png", make_sheet("A piece of the town in every architecture, at 32 pixels", items, so));
        std::printf("architecture_town.png  a piece of the town of seed %llu in each\n", static_cast<unsigned long long>(o.seed));
    }
}

// `tilegen buildings --architecture NAME`: the town in that architecture, in every palette (or the one given).
void run_buildings_in(const Options& o) {
    const std::vector<Shown> all = shown(o);
    for (const ToolBiome& tb : every_biome(o)) {
        if (!o.biome.empty() && o.biome != tb.biome->name) continue;
        MapSpec town = sample_in("town", o.seed, all[0], o.tile > 0 ? o.tile : 32);
        if (o.codes > 0) town.codes = o.codes;
        set_biome(town, tb.number);
        const Image img = render_map(town, 0);
        const std::string file = "town_" + as_file_name(tb.biome->name) + "_" + as_file_name(all[0].record->name) + ".png";
        std::printf("%s: the town in %s, in the architecture %s: %zu houses\n", file.c_str(), tb.biome->name, all[0].record->name.c_str(), town.buildings.size());
        save(o.out + "/" + file, img);
    }
}

// The pictures of the gallery: the street in every built-in architecture; a piece of the town in twelve that seeds
// make; the sample records.
void architecture_gallery(const Options& o) {
    const std::string dir = o.out + "/";
    Options plain = o;
    plain.architecture.clear();
    plain.records = Records{};
    SheetOptions page;
    page.zoom = 1;
    page.gap = 8;
    page.text_scale = 1;
    page.columns = 1;
    {
        const Image img = make_sheet("One street in every built-in architecture: the same lots and seeds, at 32 pixels", street_items(plain, shown(plain), 32, 1, false), page);
        save(dir + "architectures.png", img);
        std::printf("%-22s %4d x %-4d %s\n", "architectures.png", img.width, img.height, "one street in every built-in architecture");
    }
    {
        std::vector<Shown> all;
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            const ArchitectureRecord& r = generated_architecture(seed);
            all.push_back({register_architecture(r), &r});
        }
        std::vector<Image> pictures(all.size());
        parallel_for(static_cast<int>(all.size()), o.threads, [&](int k) { pictures[static_cast<std::size_t>(k)] = town_piece(o.seed, all[static_cast<std::size_t>(k)], 32); });
        std::vector<SheetItem> items;
        for (std::size_t k = 0; k < all.size(); ++k) items.push_back({pictures[k], caption_of(*all[k].record, 90), 0});
        page.columns = 2;
        const Image img = make_sheet("Architectures from a seed: a piece of the town in twelve generated architectures, at 32 pixels", items, page);
        save(dir + "architectures_generated.png", img);
        std::printf("%-22s %4d x %-4d %s\n", "architectures_generated.png", img.width, img.height, "a piece of the town in twelve generated architectures");
    }
    save_text(dir + "architecture_sample.txt", architecture_sample_text());
    std::printf("%-22s             %s\n", "architecture_sample.txt", "two architectures of one's own, to start from");
}

}  // namespace tilegen_tool
