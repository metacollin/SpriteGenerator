// tilegen: things as records, and crafts (`tilegen craft`): the built-in
// things by their roles; a sheet for each craft with its catalogue at 32 and
// at 16 pixels, by day and at dusk, new and old; the crafts side by side; the
// crafts that seeds make; a piece of the town and of the village in each
// craft; records printed and checked.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "spritegen/png.hpp"
#include "spritegen/tiles.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace tilegen_tool {

namespace {

// The worlds of the sheets: by day when new and when old, and at dusk.
struct World {
    const char* name;
    const char* biome;
    int weather;
};
const World kDay{"by day, new", "temperate", 0}, kOld{"by day, old", "temperate", 2}, kDusk{"at dusk", "twilight", 1};

std::string file_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string file_name(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

// Text in lines of about `width` characters, broken at spaces.
std::vector<std::string> lines_of(const std::string& text, std::size_t width) {
    std::vector<std::string> out;
    std::string line;
    for (std::size_t pos = 0; pos < text.size();) {
        std::size_t space = text.find(' ', pos);
        if (space == std::string::npos) space = text.size();
        const std::string word = text.substr(pos, space - pos);
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        pos = space + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

// The rows of tiles that a row of things wants above their ground: the tallest of them, and one more.
int rows_above(const std::vector<ObjectRecord>& things) {
    double tallest = 1;
    for (const ObjectRecord& r : things) tallest = std::max(tallest, thing_height(r));
    return static_cast<int>(std::ceil(tallest)) + 1;
}

// A row of things on a patch of ground, each on its own tiles, a tile apart: what the sheets show them on.
MapSpec strip_map(const std::vector<ObjectRecord>& things, const World& w, int T, uint64_t seed, int above) {
    MapSpec spec;
    int x = 1;
    for (const ObjectRecord& r : things) {
        spec.objects.push_back(thing_object(r, x, above));
        x += r.w + 1;
    }
    spec.W = x;
    spec.H = above + 2;
    spec.tile = T;
    spec.seed = seed;
    spec.biome = w.biome;
    spec.style = 0;
    spec.weather = w.weather;
    spec.details = 0;
    // (bare earth: the calmest ground of the town, on which stone, clay and wood all stand out)
    spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), 1)}};
    return spec;
}

Image strip(const std::vector<ObjectRecord>& things, const World& w, int T, uint64_t seed, int above = 0, int frame = 0) {
    const MapSpec spec = strip_map(things, w, T, seed, above > 0 ? above : rows_above(things));
    std::string error;
    if (!check_map(spec, error)) fail("a row of things (" + things.front().name + " ...): " + error);
    return render_map(spec, frame);
}

// The names of a row of things, in lines.
std::vector<std::string> names_of(const std::vector<ObjectRecord>& things, std::size_t width) {
    std::string all;
    for (const ObjectRecord& r : things) all += (all.empty() ? "" : ", ") + r.name;
    return lines_of(all, width);
}

// Every built-in thing (and those of the files given), by its role.
std::vector<std::vector<ObjectRecord>> things_by_role(const Options& o) {
    std::vector<std::vector<ObjectRecord>> out(kThingRoles);
    for (const Records* records : {&craft_builtin_records(), &o.records})
        for (const ObjectRecord& r : records->objects) out[static_cast<std::size_t>(std::max(0, find_role(r.role)))].push_back(r);
    return out;
}

// The crafts that have a catalogue: the built-in ones but `plain`, and those of the files given.
std::vector<CraftRecord> crafts_of(const Options& o) {
    std::vector<CraftRecord> out;
    for (const Records* records : {&craft_builtin_records(), &o.records})
        for (const CraftRecord& c : records->crafts)
            if (!plain_craft(c)) out.push_back(c);
    return out;
}

// A sheet's pictures, drawn on as many threads as asked: the same pictures whatever their number.
struct Wanted {
    std::vector<ObjectRecord> things;
    World world;
    int T, above;
    std::vector<std::string> caption;
};
std::vector<SheetItem> draw_wanted(const std::vector<Wanted>& wanted, uint64_t seed, int threads) {
    std::vector<SheetItem> items(wanted.size());
    parallel_for(static_cast<int>(wanted.size()), threads, [&](int k) {
        const Wanted& w = wanted[static_cast<std::size_t>(k)];
        items[static_cast<std::size_t>(k)] = {strip(w.things, w.world, w.T, seed, w.above), w.caption, w.T == 16 ? 2 : 1};
    });
    return items;
}

std::string size_name(int T) { return std::to_string(T) + " px" + (T == 16 ? " (twice as large)" : ""); }

// Two pictures in one: b east of a, or under it, `gap` pixels apart.
Image joined(const Image& a, const Image& b, bool under, int gap) {
    Image out;
    out.resize(under ? std::max(a.width, b.width) : a.width + gap + b.width, under ? a.height + gap + b.height : std::max(a.height, b.height));
    const int bx = under ? 0 : a.width + gap, by = under ? a.height + gap : 0;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) out.set(x, y, a.get(x, y));
    for (int y = 0; y < b.height; ++y)
        for (int x = 0; x < b.width; ++x) out.set(bx + x, by + y, b.get(x, y));
    return out;
}

// A row of things for a page that is some 830 pixels wide: at 32 pixels by day (and, `dusk`, at dusk beside it), and
// east of that at 16 pixels, at their own size, by day over dusk. Half a tile of bare ground is cut from both ends.
Image page_row(const std::vector<ObjectRecord>& things, uint64_t seed, int above, bool dusk) {
    const auto cut = [&](const World& w, int T) {
        const Image whole = strip(things, w, T, seed, above);
        return crop(whole, T / 2, 0, whole.width - T, whole.height);
    };
    Image large = cut(kDay, 32);
    if (dusk) large = joined(large, cut(kDusk, 32), false, 8);
    return joined(large, joined(cut(kDay, 16), cut(kDusk, 16), true, 8), false, 8);
}

}  // namespace

Image craft_things_sheet(const Options& o, bool all) {
    const std::vector<std::vector<ObjectRecord>> roles = things_by_role(o);
    if (!all) {
        // for a page: the things of each role in rows of four at most
        struct Row {
            std::vector<ObjectRecord> things;
            int above;
            std::string role;
        };
        std::vector<Row> rows;
        for (int role = 0; role < kThingRoles; ++role) {
            const std::vector<ObjectRecord>& things = roles[static_cast<std::size_t>(role)];
            const std::size_t n = things.size(), lines = (n + 3) / 4;
            for (std::size_t l = 0; l < lines; ++l) {
                const std::size_t from = n * l / lines, to = n * (l + 1) / lines;
                const std::vector<ObjectRecord> some(things.begin() + static_cast<std::ptrdiff_t>(from), things.begin() + static_cast<std::ptrdiff_t>(to));
                rows.push_back({some, rows_above(some), role_name(role)});
            }
        }
        std::vector<SheetItem> items(rows.size());
        parallel_for(static_cast<int>(rows.size()), o.threads, [&](int k) {
            const Row& r = rows[static_cast<std::size_t>(k)];
            std::vector<std::string> caption = names_of(r.things, 100);
            caption[0] = r.role + "s: " + caption[0];
            if (k == 0) caption.push_back("(at 32 pixels by day and at dusk; at 16 pixels, at their own size, by day over dusk)");
            items[static_cast<std::size_t>(k)] = {page_row(r.things, o.seed, r.above, true), caption, 1};
        });
        SheetOptions so;
        so.zoom = 1;
        so.text_scale = 1;
        so.gap = 8;
        so.columns = 1;
        return make_sheet("Things as records: stacks of volumes with a dress", items, so);
    }
    std::vector<Wanted> wanted;
    for (int role = 0; role < kThingRoles; ++role) {
        const std::vector<ObjectRecord>& things = roles[static_cast<std::size_t>(role)];
        if (things.empty()) continue;
        const int above = rows_above(things);
        for (const int T : {32, 16})
            for (const World* w : {&kDay, &kOld, &kDusk}) {
                std::vector<std::string> caption = {std::string(role_name(role)) + "s, " + size_name(T) + ", " + w->name};
                for (const std::string& l : names_of(things, 70)) caption.push_back(l);
                wanted.push_back({things, *w, T, above, caption});
            }
    }
    SheetOptions so;
    so.zoom = 1;
    so.text_scale = 1;
    so.gap = 10;
    so.columns = 3;
    return make_sheet("Things as records: the built-in things by their roles, each a stack of volumes with a dress, at 32 pixels and at 16", draw_wanted(wanted, o.seed, o.threads), so);
}

Image craft_sheet(const Options& o, const CraftRecord& craft) {
    const std::vector<ObjectRecord>& things = catalogue(craft, o.seed);
    const int above = rows_above(things);
    std::vector<Wanted> wanted;
    for (const int T : {32, 16})
        for (const World* w : {&kDay, &kOld, &kDusk}) {
            std::vector<std::string> caption = {size_name(T) + ", " + w->name};
            if (wanted.empty())
                for (const std::string& l : lines_of(craft.note, 84)) caption.push_back(l);
            wanted.push_back({things, *w, T, above, caption});
        }
    SheetOptions so;
    so.zoom = 1;
    so.text_scale = 1;
    so.gap = 10;
    so.columns = 3;
    return make_sheet("The craft '" + craft.name + "': its catalogue for seed " + std::to_string(o.seed) + " (three containers, two lights, two markers, a monument)",
                      draw_wanted(wanted, o.seed, o.threads), so);
}

// Crafts side by side, a row each: the catalogue at 32 pixels by day and at 16 pixels at dusk, with the craft's note;
// or, `page`, for a page that is some 830 pixels wide: at 32 pixels by day, and at 16 by day and at dusk.
Image crafts_rows(const std::vector<std::pair<CraftRecord, uint64_t>>& crafts, const std::string& title, uint64_t seed, int threads, bool page) {
    if (page) {
        std::vector<SheetItem> items(crafts.size());
        parallel_for(static_cast<int>(crafts.size()), threads, [&](int k) {
            const auto& [craft, s] = crafts[static_cast<std::size_t>(k)];
            const std::vector<ObjectRecord>& things = catalogue(craft, s);
            std::vector<std::string> caption = {craft.name + (k == 0 ? ": three containers, two lights, two markers, a monument (at 32 pixels by day; at 16 by day over dusk)" : "")};
            for (const std::string& l : lines_of(craft.note, 130)) caption.push_back(l);
            items[static_cast<std::size_t>(k)] = {page_row(things, seed, rows_above(things), false), caption, 1};
        });
        SheetOptions so;
        so.zoom = 1;
        so.text_scale = 1;
        so.gap = 8;
        so.columns = 1;
        return make_sheet(title, items, so);
    }
    std::vector<Wanted> wanted;
    for (const auto& [craft, s] : crafts) {
        const std::vector<ObjectRecord>& things = catalogue(craft, s);
        const int above = rows_above(things);
        std::vector<std::string> caption = {craft.name + ", 32 px, by day"};
        for (const std::string& l : lines_of(craft.note, 84)) caption.push_back(l);
        wanted.push_back({things, kDay, 32, above, caption});
        wanted.push_back({things, kDusk, 16, above, {craft.name + ", 16 px (twice as large), at dusk"}});
    }
    SheetOptions so;
    so.zoom = 1;
    so.text_scale = 1;
    so.gap = 10;
    so.columns = 2;
    return make_sheet(title, draw_wanted(wanted, seed, threads), so);
}

Image crafts_sheet(const Options& o, bool page) {
    std::vector<std::pair<CraftRecord, uint64_t>> crafts;
    for (const CraftRecord& c : crafts_of(o)) crafts.push_back({c, o.seed});
    return crafts_rows(crafts,
                       page ? "Crafts: the way a world makes its things"
                            : "Crafts: the way a world makes its things. The catalogue of each for seed " + std::to_string(o.seed) + ": three containers, two lights, two markers, a monument",
                       o.seed, o.threads, page);
}

Image craft_generated_sheet(const Options& o, uint64_t from, uint64_t to, bool page) {
    std::vector<std::pair<CraftRecord, uint64_t>> crafts;
    for (uint64_t seed = from; seed <= to; ++seed) crafts.push_back({generated_craft(seed), seed});
    return crafts_rows(crafts,
                       page ? "Crafts from a seed: the seeds " + std::to_string(from) + " to " + std::to_string(to)
                            : "Generated crafts, seeds " + std::to_string(from) + " to " + std::to_string(to) + ": each a craft drawn from the whole space of the model, and its catalogue",
                       o.seed, o.threads, page);
}

namespace {

// A piece of a sample map in a craft: its tiles from (x0, y0) to before (x1, y1).
Image scene_piece(const Options& o, const char* scene, const std::string& craft, const World& w, int T, int x0, int y0, int x1, int y1) {
    MapSpec spec;
    if (!sample_map(scene, o.seed, spec)) fail(std::string("no sample map called ") + scene);
    spec.tile = T;
    spec.biome = w.biome;
    std::string error;
    if (!use_craft(spec, scene, craft, &o.records, error)) fail(std::string("the ") + scene + " in the craft '" + craft + "': " + error);
    if (!check_map(spec, error)) fail(std::string("the ") + scene + " in the craft '" + craft + "': " + error);
    return crop(render_map(spec, 0), x0 * T, y0 * T, (x1 - x0) * T, (y1 - y0) * T);
}

// A scene in each of the crafts named, a row each: a piece of it at 32 pixels by day and, `both`, at 16 pixels at dusk.
Image craft_scene_sheet(const Options& o, const char* scene, const std::vector<std::string>& crafts, bool both, const std::string& title, int x0, int y0, int x1, int y1) {
    struct Piece {
        std::string craft;
        const World* world;
        int T;
    };
    std::vector<Piece> pieces;
    for (const std::string& craft : crafts) {
        pieces.push_back({craft, &kDay, 32});
        if (both) pieces.push_back({craft, &kDusk, 16});
    }
    std::vector<SheetItem> items(pieces.size());
    parallel_for(static_cast<int>(pieces.size()), o.threads, [&](int k) {
        const Piece& p = pieces[static_cast<std::size_t>(k)];
        items[static_cast<std::size_t>(k)] = {scene_piece(o, scene, p.craft, *p.world, p.T, x0, y0, x1, y1), {p.craft + ", " + size_name(p.T) + ", " + p.world->name}, p.T == 16 ? 2 : 1};
    });
    SheetOptions so;
    so.zoom = 1;
    so.text_scale = 1;
    so.gap = both ? 10 : 8;
    so.columns = both ? 2 : 1;
    return make_sheet(title, items, so);
}

std::vector<std::string> craft_names_of(const Options& o) {
    std::vector<std::string> names;
    for (const CraftRecord& c : crafts_of(o)) names.push_back(c.name);
    return names;
}

}  // namespace

// A street of the town with the quay and the court of the square, in each craft: its lights along the street and the
// quay, its markers at the crossing, its containers on the quay, its monument on the court.
Image craft_town_sheet(const Options& o, const std::vector<std::string>& crafts, bool both) {
    return craft_scene_sheet(o, "town", crafts.empty() ? craft_names_of(o) : crafts, both,
                             both ? "One street of the town in " + std::string(crafts.empty() ? "each craft" : std::to_string(crafts.size()) + " crafts") +
                                        ": the craft's lights where lamps stand, its markers where signs stand, its containers on the quay, its monument on the court"
                                  : "One street of the town in " + std::to_string(crafts.size()) + " crafts",
                             13, 10, 34, 23);
}

// The village in each craft: its monument on the square with a light at two corners, its containers by the huts, its
// marker by the road.
Image craft_village_sheet(const Options& o, const std::vector<std::string>& crafts, bool both) {
    return craft_scene_sheet(o, "village", crafts.empty() ? craft_names_of(o) : crafts, both,
                             "The village in each craft: its monument on the square with a light at two corners, its containers by the huts, its marker by the road", 0, 1, 24, 13);
}

namespace {

// A record, or the records, of a name: a thing, a craft (with its catalogue, if it is the generator's), as text.
void print_record(const Options& o, const std::string& asked) {
    std::string name = asked == "generated" ? generated_name(o.seed) : asked;
    std::string out;
    if (const ObjectRecord* r = find_object_record(name, &o.records)) out += write_record(*r);
    if (const CraftRecord* c = find_craft_record(name, &o.records)) {
        uint64_t seed = o.seed;
        const bool generated = generated_seed(name, o.seed, seed);
        if (generated)
            out += "# The craft that seed " + std::to_string(seed) + " makes, and its catalogue. To keep a copy that you change, give the\n"
                   "# craft and its things names of your own: generated-N is the generator's.\n\n";
        out += write_record(*c);
        if (!plain_craft(*c)) {
            const CatalogueInfo& info = catalogue_info(*c, seed);
            out += "\n# Its catalogue for seed " + std::to_string(seed) + ": " + std::to_string(info.repaired) + " of its things made smaller or set back to hold the hard limits, " +
                   std::to_string(info.redrawn) + " drawn again.\n";
            for (const ObjectRecord& r : catalogue(*c, seed)) out += "\n" + write_record(r);
        }
    }
    if (out.empty()) fail("no thing or craft called " + name);
    std::fputs(out.c_str(), stdout);
}

// A file of records: the things and crafts it holds, or its first error.
void check_file(const Options& o, const std::string& path) {
    Records records;
    std::string why;
    if (!read_records(file_text(path), records, why, &o.records)) fail(path + ": " + why);
    std::printf("%s: %zu thing%s, %zu craft%s\n", path.c_str(), records.objects.size(), records.objects.size() == 1 ? "" : "s", records.crafts.size(),
                records.crafts.size() == 1 ? "" : "s");
    for (const ObjectRecord& r : records.objects) {
        const int lights = thing_lights(r);
        std::printf("  thing %s, a %s on %d x %d: %.2f m tall, a reach of %d pixels at 32; %s%s%s\n", r.name.c_str(), r.role.c_str(), r.w, r.h, thing_height(r), thing_reach(r, 32),
                    thing_build(r).c_str(), lights ? (", " + std::to_string(lights) + (lights == 1 ? " light" : " lights")).c_str() : "", r.note.empty() ? "" : (": " + r.note).c_str());
    }
    for (const CraftRecord& c : records.crafts) {
        std::printf("  craft %s%s%s\n", c.name.c_str(), c.note.empty() ? "" : ": ", c.note.c_str());
        if (plain_craft(c)) continue;
        for (const ObjectRecord& r : catalogue(c, o.seed)) std::printf("    %s: %s\n", r.name.c_str(), thing_build(r).c_str());
    }
}

}  // namespace

void run_craft(const Options& o) {
    if (o.print == "*") {
        std::fputs(craft_builtin_text(), stdout);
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
    const std::string dir = o.out + "/";
    if (o.generate_from > 0) {
        const std::string file = "craft_generated_" + std::to_string(o.generate_from) + "-" + std::to_string(o.generate_to) + ".png";
        save(dir + file, craft_generated_sheet(o, o.generate_from, o.generate_to, false));
        int repaired = 0, redrawn = 0;
        for (uint64_t seed = o.generate_from; seed <= o.generate_to; ++seed) {
            const CraftRecord& c = generated_craft(seed);
            const CatalogueInfo& info = catalogue_info(c, seed);
            repaired += info.repaired, redrawn += info.redrawn;
            std::printf("  %s: %s\n", c.name.c_str(), c.note.c_str());
        }
        std::printf("%s  the crafts of the seeds %llu to %llu, a row each: of their %llu things %d were made smaller or set back, %d drawn again\n", file.c_str(),
                    static_cast<unsigned long long>(o.generate_from), static_cast<unsigned long long>(o.generate_to),
                    static_cast<unsigned long long>((o.generate_to - o.generate_from + 1) * kCatalogueThings), repaired, redrawn);
        return;
    }
    save(dir + "craft_things.png", craft_things_sheet(o, true));
    std::printf("craft_things.png  the built-in things by their roles, at 32 and 16 pixels, by day (new and old) and at dusk\n");
    for (const CraftRecord& c : crafts_of(o)) {
        const std::string file = "craft_" + file_name(c.name) + ".png";
        save(dir + file, craft_sheet(o, c));
        std::string builds;
        for (const ObjectRecord& r : catalogue(c, o.seed)) builds += (builds.empty() ? "" : "; ") + thing_build(r);
        std::printf("%s  the catalogue of '%s' for seed %llu: %s\n", file.c_str(), c.name.c_str(), static_cast<unsigned long long>(o.seed), builds.c_str());
    }
    save(dir + "crafts.png", crafts_sheet(o, false));
    std::printf("crafts.png  the crafts side by side, a row each\n");
    save(dir + "craft_town.png", craft_town_sheet(o, {}, true));
    std::printf("craft_town.png  one street of the town in each craft, at 32 pixels by day and at 16 at dusk\n");
    save(dir + "craft_village.png", craft_village_sheet(o, {}, true));
    std::printf("craft_village.png  the village in each craft, at 32 pixels by day and at 16 at dusk\n");
}

// What the gallery keeps of things and crafts: the built-in things, the built-in crafts, twelve crafts from seeds, one
// street of the town in four crafts, and a file of records of one's own.
void craft_gallery(const Options& o) {
    const std::string dir = o.out + "/";
    const auto report = [&](const char* file, const Image& img, const char* what) {
        save(dir + file, img);
        std::printf("%-22s %4d x %-4d %s\n", file, img.width, img.height, what);
    };
    report("craft.png", craft_things_sheet(o, false), "things as records: the built-in things by their roles");
    report("crafts.png", crafts_sheet(o, true), "the built-in crafts, a row each: what each makes");
    report("craft_generated.png", craft_generated_sheet(o, 1, 12, true), "the crafts of the seeds 1 to 12, and what each makes");
    report("craft_town.png", craft_town_sheet(o, {"turned clay", "cut stone", "iron and glass", generated_name(9)}, false), "one street of the town in four crafts");
    save_text(dir + "craft_sample.txt", craft_sample_text());
    std::printf("%-22s             %s\n", "craft_sample.txt", "two things and a craft of one's own");
}

}  // namespace tilegen_tool
