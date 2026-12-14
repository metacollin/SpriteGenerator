// tilegen flora: plants as records (see flora.hpp). A sheet of every species
// known, eight individuals each, top-down and from the side, at 32 pixels and
// at 16 shown twice as large; species from seeds (--generate A-B); a record
// printed (--print NAME) and a file checked (--check FILE); a piece of the
// woods and of the village in a biome that grows species of its own.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/flora.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace tilegen_tool {

namespace {

// A note in lines of about `width` characters, broken after commas.
std::vector<std::string> note_lines(const std::string& note, std::size_t width) {
    std::vector<std::string> out;
    std::string line;
    for (std::size_t pos = 0; pos < note.size();) {
        const std::size_t comma = note.find(", ", pos);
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

// Individuals of a species side by side, their feet on one line: top-down on the lawn of the biome, from the side
// before its sky on a strip of its earth. On tiles of `tile` pixels, shown `zoom` times as large.
Image row_of(const PlantRecord& p, const Tint& tint, uint64_t seed, View view, int tile, int zoom, const std::vector<int>& which) {
    std::vector<PlantPicture> pictures;
    int w = 3, above = 0, below = 0;
    for (const int i : which) {
        pictures.push_back(draw_plant(p, tint, seed, i, view, tile, kOnGrass));
        const PlantPicture& q = pictures.back();
        w += q.image.width + 3;
        above = std::max(above, q.foot_y);
        below = std::max(below, q.image.height - q.foot_y);
    }
    const bool top = view == View::top;
    const int ground = top ? 0 : std::max(3, tile / 4);  // the strip of earth under the feet, from the side
    Image img;
    img.resize(w, above + std::max(below, ground) + 4);
    const Biome& biome = biome_of(tint);
    if (top) {
        const Material* lawn = find_material("grass");
        fill_rect(img, 0, 0, img.width, img.height, lawn ? lawn->inks(tint).ramps[0][5] : 0xFF408040u);
    } else {
        const Material* soil = find_material("soil");
        over_at(img, backdrop(img.width, img.height, biome.sky_high, biome.sky_low, 5), 0, 0);
        fill_rect(img, 0, above + 2 + 1, img.width, img.height - above - 3, soil ? soil->inks(tint).ramps[0][4] : 0xFF604030u);
    }
    int x = 3;
    for (const PlantPicture& q : pictures) {
        over_at(img, q.image, x, 2 + above - q.foot_y);
        x += q.image.width + 3;
    }
    return zoom > 1 ? upscale(img, zoom) : img;
}

// Pictures side by side, their lower edges on one line, on the page.
Image beside(const std::vector<Image>& parts, int gap, uint32_t page) {
    int w = 0, h = 0;
    for (const Image& p : parts) w += p.width + gap, h = std::max(h, p.height);
    Image img;
    img.resize(std::max(1, w - gap), std::max(1, h));
    fill_rect(img, 0, 0, img.width, img.height, page);
    int x = 0;
    for (const Image& p : parts) {
        over_at(img, p, x, h - p.height);
        x += p.width + gap;
    }
    return img;
}

Image below_each_other(const std::vector<Image>& parts, int gap, uint32_t page) {
    int w = 0, h = 0;
    for (const Image& p : parts) h += p.height + gap, w = std::max(w, p.width);
    Image img;
    img.resize(std::max(1, w), std::max(1, h - gap));
    fill_rect(img, 0, 0, img.width, img.height, page);
    int y = 0;
    for (const Image& p : parts) {
        over_at(img, p, 0, y);
        y += p.height + gap;
    }
    return img;
}

std::vector<int> all_individuals() {
    std::vector<int> out;
    for (int i = 0; i < kIndividuals; ++i) out.push_back(i);
    return out;
}

std::string file_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string file_name(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

// What a record's skeleton is, in a few words (for a list).
std::string skeleton_words(const PlantRecord& p) {
    std::string out = p.habit == PlantHabit::shrub ? "a shrub" : "a tree";
    out += std::string(", ") + course_name(p.course) + ", arms " + arms_name(p.arms);
    for (const PlantPart& part : p.bears) out += std::string(", ") + (part.kind == PlantPartKind::mass ? "mass " : "tiers ") + where_name(part.where);
    if (p.bears.empty()) out += ", bare";
    return out;
}

void print_plant(const Options& o, const std::string& asked) {
    const std::string name = asked == "generated" ? generated_name(o.seed) : asked;
    const PlantRecord* r = find_plant_record(name, &o.records);
    if (!r) {
        std::string known;
        for (const PlantRecord& p : builtin_plants()) known += (known.empty() ? "" : ", ") + p.name;
        fail("no plant called " + name + " (there are: " + known + ", those of the files given, and generated-N for every seed N)");
    }
    std::string out;
    uint64_t seed = 0;
    if (generated_seed(name, o.seed, seed)) {
        const GeneratedPlant& g = generated_plant_info(seed);
        out += "# The plant that seed " + std::to_string(seed) + " makes" + (g.draws > 1 ? " (drawn " + std::to_string(g.draws) + " times)" : std::string()) +
               ". To keep a copy that you change, give it a name\n# of your own: generated-N is the generator's.\n\n";
    }
    out += write_record(*r);
    std::fputs(out.c_str(), stdout);
}

void check_plants(const Options& o, const std::string& path) {
    Records records;
    std::string why;
    if (!read_records(file_text(path), records, why, &o.records)) fail(path + ": " + why);
    std::printf("%s: %zu plant%s, %zu biome%s\n", path.c_str(), records.plants.size(), records.plants.size() == 1 ? "" : "s", records.biomes.size(), records.biomes.size() == 1 ? "" : "s");
    for (const PlantRecord& p : records.plants) {
        std::printf("  plant %s: %s%s%s\n", p.name.c_str(), skeleton_words(p).c_str(), p.note.empty() ? "" : ": ", p.note.c_str());
        const std::string fault = plant_drawn_fault(p, o.seed);
        if (fault.empty()) std::printf("    it stands: every individual is one piece on its foot, on tiles of 16, 24 and 32 pixels and in both views\n");
        else std::printf("    drawn, %s\n", fault.c_str());
        // (a measure, which refuses nothing)
        const std::string shows = plant_shows_fault(p, o.seed);
        if (shows.empty()) std::printf("    on tiles of 16 pixels all of its structure shows\n");
        else std::printf("    on tiles of 16 pixels not all of its structure shows (which is no fault): %s\n", shows.c_str());
    }
    for (const BiomeRecord& b : records.biomes) {
        std::string grows;
        for (const Grows& g : b.grows) grows += (grows.empty() ? "" : ", ") + g.plant + (g.share == 1 ? std::string() : " " + std::to_string(g.share).substr(0, 4));
        std::printf("  biome %s grows %s\n", b.name.c_str(), grows.empty() ? "the four known kinds (tree, pine, bare tree, bush)" : grows.c_str());
    }
}

}  // namespace

Image flora_sheet(const std::vector<PlantRecord>& plants, const Tint& tint, uint64_t seed, const std::string& title) {
    SheetOptions page;
    page.zoom = 1;
    page.gap = 10;
    page.text_scale = 1;
    page.columns = 1;
    std::vector<SheetItem> items;
    const std::vector<int> all = all_individuals();
    for (const PlantRecord& p : plants) {
        const Image top = beside({row_of(p, tint, seed, View::top, 32, 1, all), row_of(p, tint, seed, View::top, 16, 2, all)}, 8, page.background);
        const Image side = beside({row_of(p, tint, seed, View::side, 32, 1, all), row_of(p, tint, seed, View::side, 16, 2, all)}, 8, page.background);
        std::vector<std::string> caption = {p.name + ": " + skeleton_words(p)};
        for (const std::string& line : note_lines(p.note, 150)) caption.push_back(line);
        items.push_back({below_each_other({top, side}, 6, page.background), caption, 0});
    }
    return make_sheet(title, items, page);
}

namespace {

// A species on a page of many: a small individual, one of middle size and a large one, top-down at 32 pixels and at
// 16 shown twice as large, under them its name and its note.
SheetItem species_item(const PlantRecord& p, const Tint& tint, uint64_t seed, const SheetOptions& page) {
    const std::vector<int> three = {1, 3, 6};
    std::vector<std::string> caption = {p.name};
    for (const std::string& line : note_lines(p.note, 46)) caption.push_back(line);
    return {beside({row_of(p, tint, seed, View::top, 32, 1, three), row_of(p, tint, seed, View::top, 16, 2, three)}, 6, page.background), caption, 0};
}

}  // namespace

Image flora_page(const std::vector<PlantRecord>& plants, const Tint& tint, uint64_t seed, int columns, const std::string& title) {
    SheetOptions page;
    page.zoom = 1;
    page.gap = 10;
    page.text_scale = 1;
    page.columns = columns;
    std::vector<SheetItem> items;
    for (const PlantRecord& p : plants) items.push_back(species_item(p, tint, seed, page));
    return make_sheet(title, items, page);
}

Image flora_generated_sheet(uint64_t from, uint64_t to, const Tint& tint, uint64_t seed, int columns, int threads, const std::string& title) {
    SheetOptions page;
    page.zoom = 1;
    page.gap = 10;
    page.text_scale = 1;
    page.columns = columns;
    const int count = static_cast<int>(to - from + 1);
    // (the species first, on as many threads: drawing them asks for them)
    parallel_for(count, threads, [&](int k) { generated_plant(from + static_cast<uint64_t>(k)); });
    std::vector<SheetItem> items(static_cast<std::size_t>(count));
    parallel_for(count, threads, [&](int k) { items[static_cast<std::size_t>(k)] = species_item(generated_plant(from + static_cast<uint64_t>(k)), tint, seed, page); });
    return make_sheet(title, items, page);
}

Image flora_place(const Records& records, const std::string& biome, const char* map, uint64_t seed, int tile, int x, int y, int w, int h) {
    MapSpec spec;
    if (!sample_map(map, seed, spec)) fail(std::string("no sample map called ") + map);
    spec.biome = biome;
    spec.style = 0;
    spec.tile = tile;
    std::string why;
    if (!carry_records(spec, records, why) || !check_map(spec, why)) fail(std::string(map) + " in " + biome + ": " + why);
    return crop(render_map(spec), x * tile, y * tile, w * tile, h * tile);
}

void run_flora(const Options& o) {
    if (o.print == "*") {
        std::fputs(flora_text(), stdout);
        return;
    }
    if (!o.print.empty()) {
        print_plant(o, o.print);
        return;
    }
    if (!o.check.empty()) {
        check_plants(o, o.check);
        return;
    }
    const uint64_t seed = o.seed;
    if (o.generate_from > 0) {
        const Tint tint = tool_tint(o, o.biome.empty() ? "temperate" : o.biome);
        const std::string range = std::to_string(o.generate_from) + "-" + std::to_string(o.generate_to);
        const std::string file = "flora_generated_" + range + ".png";
        save(o.out + "/" + file, flora_generated_sheet(o.generate_from, o.generate_to, tint, seed, 4, o.threads,
                                                      "Plants from a seed, " + range + ": a small, a middle and a large individual at 32 pixels, and at 16 shown twice as large"));
        int again = 0;
        for (uint64_t n = o.generate_from; n <= o.generate_to; ++n) {
            const GeneratedPlant& g = generated_plant_info(n);
            again += g.draws > 1;
            std::printf("  %s: %s%s\n", g.record.name.c_str(), g.record.note.c_str(), g.draws > 1 ? (" [drawn " + std::to_string(g.draws) + " times: " + g.why + "]").c_str() : "");
        }
        std::printf("%s  %llu generated plants, %d of them drawn more than once (only what is broken is drawn again)\n", file.c_str(), static_cast<unsigned long long>(o.generate_to - o.generate_from + 1),
                    again);
        return;
    }
    // ---- every species known: the built-in ones, then those of the files given (with those their biomes carry)
    std::vector<PlantRecord> plants = builtin_plants();
    const auto known = [&](const std::string& name) { return std::any_of(plants.begin(), plants.end(), [&](const PlantRecord& p) { return p.name == name; }); };
    for (const PlantRecord& p : o.records.plants)
        if (!known(p.name)) plants.push_back(p);
    for (const BiomeRecord& b : o.records.biomes)
        for (const PlantRecord& p : b.plants)
            if (!known(p.name)) plants.push_back(p);
    // the biomes to show them in: the one asked for; or temperate, autumn and the amethyst of the sample records
    Records sample;
    std::string why;
    if (!read_records(sample_text(), sample, why)) fail("the sample records: " + why);
    std::vector<std::pair<std::string, Tint>> biomes;
    if (!o.biome.empty()) biomes.push_back({o.biome, tool_tint(o, o.biome)});
    else {
        biomes.push_back({"temperate", tool_tint(o, "temperate")});
        biomes.push_back({"autumn", tool_tint(o, "autumn")});
        if (const BiomeRecord* r = sample.biome("amethyst")) {
            Tint tint = tool_tint(o, "temperate");
            tint.biome = register_biome(*r);
            biomes.push_back({"amethyst", tint});
        }
    }
    for (const auto& [name, tint] : biomes) {
        const std::string file = "flora_" + file_name(name) + ".png";
        save(o.out + "/" + file, flora_sheet(plants, tint, seed,
                                             "Plants as records, in " + name + ": eight individuals of every species, top-down and from the side, at 32 pixels and at 16 shown twice as large"));
        std::printf("%s  %zu species in %s\n", file.c_str(), plants.size(), name.c_str());
    }
    // ---- a piece of the woods and of the village in a biome that grows species of its own: the one asked for, or the
    // `strange` of the sample
    Records places = o.records;
    std::string biome = o.biome;
    if (biome.empty()) {
        Records own;
        if (!read_records(flora_sample_text(), own, why, &o.records) || !merge_records(places, own, why)) fail("the sample of plants: " + why);
        biome = "strange";
    }
    SheetOptions page;
    page.zoom = 1;
    page.gap = 10;
    page.text_scale = 1;
    page.columns = 2;
    std::vector<SheetItem> items;
    items.push_back({flora_place(places, biome, "woods", seed, 32, 2, 2, 14, 10), {"the woods in " + biome + ", at 32 pixels"}, 1});
    items.push_back({flora_place(places, biome, "woods", seed, 16, 2, 2, 14, 10), {"at 16 pixels, shown twice as large"}, 2});
    items.push_back({flora_place(places, biome, "village", seed, 32, 2, 2, 14, 10), {"the village in " + biome + ", at 32 pixels"}, 1});
    items.push_back({flora_place(places, biome, "village", seed, 16, 2, 2, 14, 10), {"at 16 pixels, shown twice as large"}, 2});
    const std::string file = "flora_places_" + file_name(biome) + ".png";
    save(o.out + "/" + file, make_sheet("A piece of the woods and of the village in " + biome + ", which grows species of its own", items, page));
    std::printf("%s  the woods and the village in %s, at 32 and at 16 pixels\n", file.c_str(), biome.c_str());
}

}  // namespace tilegen_tool
