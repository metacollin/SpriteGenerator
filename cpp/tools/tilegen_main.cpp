// tilegen: connectable pixel-art tile sets.
//
//   tilegen top [--out DIR]       the top-down grounds at 32 px with rich
//                                 matching: a scene in two worlds, the same
//                                 scene as a classic set, the tiles it is
//                                 made of, and swatches to judge repetition
//   tilegen side [--out DIR]      the side view at 32 px: a scene in three
//                                 layers of tiles (background wall, terrain,
//                                 platforms) over several backdrops, in two
//                                 worlds; the layers by themselves; the
//                                 tiles; close-ups; swatches
//   tilegen more [--out DIR]      more top-down grounds: cracked earth, lava
//                                 in motion, roofs of thatch, rugs; a village
//                                 and badlands as scenes, close-ups, swatches
//   tilegen dress [--out DIR]     the detail layer and the weather: scenes
//                                 dressed with small things (stones, tall
//                                 grass, flowers, reeds, vines ...), sheets
//                                 of the things, and the built grounds as
//                                 laid, worn and old
//   tilegen palettes [--out DIR]  the palettes (biomes): the same four scenes
//                                 in every one of them, the two worlds and
//                                 the palettes painted over them
//   tilegen woods [--out DIR]     things with height: woods (the floor of a
//                                 forest with trees thick on it), a hedge
//                                 maze, and a cave with dripstone in side
//                                 view, each in every palette; swatches
//   tilegen built [--out DIR]     more built grounds, and winter: a walled
//                                 town (a rampart with battlements, roofs of
//                                 shingles on half-timbered walls, a square
//                                 of mosaic, a court of glazed tiles) and a
//                                 frozen pond in the snow, each in every
//                                 palette; the town as it ages; the designs
//                                 of the floors and roofs; swatches
//   tilegen machine [--out DIR]   surfaces of the machine age: works (a yard
//                                 of concrete, a canal, sheds under sheet
//                                 metal, a hall under copper) and a station
//                                 (plating, decks with lights that run as
//                                 circuits of Wireworld, bulkheads), each in
//                                 every palette and at three ages; the
//                                 station in motion; designs; swatches
//   tilegen set --stack NAME      a static tile set for use in a game or an
//                                 editor: a sheet with every tile of pairs of
//                                 grounds, found by a formula; a JSON that
//                                 says how; a Tiled tileset for classic sets
//   tilegen bake --scene NAME | --map FILE
//                                 a baked map: the tiles one map needs, each
//                                 once, the table of which lies where, the
//                                 detail layer, and a map for Tiled
//   tilegen objects [--out DIR]   objects among the buildings: crates, barrels,
//                                 street lamps, signs, goods, boilers, tanks,
//                                 engines, machines, consoles, racks, antennas
//                                 and coils, each with all its choices at three
//                                 sizes in four worlds; generated machines of
//                                 the works and of the station over many
//                                 seeds; the sample maps with objects; the loops
//   tilegen craft [--out DIR]     things as records, and crafts: the built-in
//                                 things, the catalogue of each craft at 32
//                                 and 16 pixels by day and at dusk, the town
//                                 and the village in each craft; --print
//                                 [NAME], --check FILE, --generate A-B
//   tilegen archetypes [--out DIR] the archetypes and mixes of styles on a
//                                 piece of the village; every biome of the
//                                 files given (--archetypes FILE) on pieces
//                                 of the coast, the village and the town;
//                                 --print [NAME] writes the built-in records
//                                 or one record, --check FILE reads a file;
//                                 --generate A-B draws the biomes that seeds
//                                 A to B make, --freedom the loose mode
//   tilegen flora [--out DIR]     plants as records: every species known,
//                                 eight individuals each, top-down and from
//                                 the side; --generate A-B draws the plants
//                                 that seeds A to B make; --print [NAME]
//                                 writes the built-in species or one record,
//                                 --check FILE reads a file
//   tilegen gallery [--out DIR]   the pictures of the README (docs/tiles)
//   tilegen hero [--out DIR]      the hero materials in full colour (32 px)
//   tilegen lab [--out DIR]       the automata lab: every candidate rule at
//                                 tile scale, on labelled sheets
//   tilegen legacy [--out DIR]    the first look prototype (16 px): scenes,
//                                 material swatches and raw corner sets
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "spritegen/gif.hpp"
#include "spritegen/png.hpp"
#include "spritegen/tiles.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using namespace tilegen_tool;

namespace {

void usage(FILE* f) {
    std::fprintf(f,
                 "usage: tilegen <command> [--out DIR] [--seed N] [--codes N] [--biome NAME] ...\n"
                 "commands for tiles to use:\n"
                 "  set      a static tile set: every tile of pairs of grounds on one sheet (PNG), a JSON with the\n"
                 "           formula that finds a tile, and for classic sets a Tiled tileset (.tsx)\n"
                 "             --stack NAME     top, raised, village, badlands, woods, town, winter, works, station; side,\n"
                 "                              wall, platform\n"
                 "             --pairs LIST     all (the default), or pairs of grounds by name or number: grass/water,3/4\n"
                 "             --codes N        1 (the default): a classic set; 2 or 3: a rich set\n"
                 "             --variants N     interiors per tile: 1 (the default) to 4\n"
                 "             --span N         units of 16 tiles in a row of the sheet (chosen by the size of the sheet if left out)\n"
                 "             --weather N      how old the built grounds are: 0 (the default) to 2\n"
                 "             --tile N         pixels to a tile: 16, 24 or 32 (the default); all is drawn for that size\n"
                 "             --style S        classic, or a number N: the style of seed N (the seed's own if left out), or a\n"
                 "                              mix by hand in quotes: \"mix lush:0.6 tidy:0.4\" (weights above 0, at most 2)\n"
                 "             --freedom F      the loose mode: the biome and the style loosened, from 0 (as they are) to 1;\n"
                 "                              \"0.25 0.75\" for the biome's and the style's apart\n"
                 "           or, with --lines KIND instead of --stack, a static set of a line (fence, railing, wall, pipe,\n"
                 "           conduit, rails): its 16 shapes and its fittings, a JSON with each cell's shape and variant,\n"
                 "           and a Tiled tileset with an edge set to draw lines with; --design NAME for another design\n"
                 "           (fence: rails, pickets; railing: iron, green; pipe: iron, copper; conduit: cyan, amber;\n"
                 "           rails: mine, ballast); --tile, --style, --biome, --weather and --seed as for grounds\n"
                 "  bake     a baked map: per layer a sheet with every tile the map needs, a JSON with the table of\n"
                 "           which lies where and the detail layer, a picture of the map, and a map for Tiled (.tmx)\n"
                 "             --scene NAME     a sample map: coast, raised, village, badlands, woods, maze, town, walled,\n"
                 "                              winter, works, station, mine; side, cave\n"
                 "                              (also written as text)\n"
                 "             --map FILE       a map as text (what --scene writes shows the format)\n"
                 "             --weather N, --codes N, --details X (how much of the detail layer; 0: none),\n"
                 "             --tile N (16, 24 or 32 pixels to a tile; a map may say so too),\n"
                 "             --style S (classic, N: the style of seed N, or \"mix lush:0.6 tidy:0.4\"; a map may say so too),\n"
                 "             --freedom F (the loose mode: 0 to 1; or \"B S\", the biome's and the style's apart; a map may say so too),\n"
                 "             --seed N, --biome NAME: these go before what the map says\n"
                 "             --craft NAME     the craft of its things (see craft): every hand-made kind of a scene becomes the\n"
                 "                              craft's (its crates, barrels and goods its containers, its lamps its lights, its\n"
                 "                              signs its markers, the kinds of its yards its machinery, vessels and instruments),\n"
                 "                              and its places get the craft's things of every role; a map of one's own is given\n"
                 "                              the craft for its lines `object container X Y` (light, marker, monument,\n"
                 "                              machinery, vessel, instrument, cart). plain: as without\n"
                 "             --architecture NAME  the architecture of its buildings (see `architecture`): a built-in one,\n"
                 "                              generated-N, generated (that of the map's seed) or one of a file given with\n"
                 "                              --archetypes; a map may say so too\n"
                 "  set and bake name their files after what they make; --name BASE gives another name\n"
                 "  archetypes  the ten archetypes alone and mixes of them on a piece of the village (archetypes.png,\n"
                 "           mixes.png), and every biome of the files given with --archetypes on pieces of the coast,\n"
                 "           the village and the town at 32 and 16 pixels\n"
                 "             --print          write the built-in biomes, archetypes and axes as they are in the source\n"
                 "             --print NAME     write one record, built-in, of a file given or of the generator (generated-N),\n"
                 "                              as text to paste\n"
                 "             --check FILE     read a file of records: list them, and the rules of legibility a biome breaks;\n"
                 "                              or say the first error and its line\n"
                 "             --generate A-B   the biomes that the seeds A to B make (generated-A ...), on a piece of the village\n"
                 "                              at 32 and 16 pixels, with their schemes and notes (generated_A-B.png)\n"
                 "             --freedom        the loose mode: a piece of the village at freedom 0, 0.25, 0.5, 0.75 and 1 for six\n"
                 "                              seeds from --seed on, in temperate and in autumn (freedom.png); the town and the\n"
                 "                              works at freedom 1 for four seeds (freedom_town_works.png)\n"
                 "             --threads N      how many pieces are drawn at once (as many as the machine has if left out)\n"
                 "  flora    plants as records: every species known (built in, and of the files given with --archetypes), eight\n"
                 "           individuals each, top-down and from the side, at 32 pixels and at 16 shown twice as large, in\n"
                 "           temperate, autumn and the sample's amethyst, or in --biome NAME (flora_BIOME.png); and a piece of\n"
                 "           the woods and of the village in a biome that grows species of its own (flora_places_BIOME.png)\n"
                 "             --print          write the built-in species as they are in the source, with the note that\n"
                 "                              explains every line of a record\n"
                 "             --print NAME     write one species, built-in, of a file given or of the generator (generated-N)\n"
                 "             --check FILE     read a file of records: list its plants and what its biomes grow, and say\n"
                 "                              whether every individual stands in one piece; or the first error and its line\n"
                 "             --generate A-B   the plants that the seeds A to B make (generated-A ...): three individuals each\n"
                 "                              at 32 and 16 pixels, with their notes (flora_generated_A-B.png)\n"
                 "             --lean R T H O G P PULL   ... drawn with leanings (round, tall, heavy, ornate, order, glow, each\n"
                 "                              0 to 1, and how strongly they pull): a theme (flora_lean_A-B.png)\n"
                 "             --parts          every part kind at every place, every body, foot and mark, and every colour, as\n"
                 "                              a reference (flora_parts.png)\n"
                 "  craft    things as records, and crafts: the built-in things by their roles (craft_things.png), a sheet for\n"
                 "           each craft with its catalogue at 32 and 16 pixels, by day (new and old) and at dusk\n"
                 "           (craft_NAME.png), the crafts side by side (crafts.png), a street of the town, the village\n"
                 "           and the yards of the works and the station in each craft (craft_town.png, craft_village.png,\n"
                 "           craft_works.png, craft_station.png), and the thirteen hand-made kinds in six crafts\n"
                 "           (craft_kinds.png); the things and crafts of the files given with --archetypes too\n"
                 "             --print          write the built-in things and crafts as they are in the source\n"
                 "             --print NAME     write one thing, or one craft with its catalogue for --seed (generated-N: the\n"
                 "                              craft that seed N makes), as text to paste\n"
                 "             --check FILE     read a file of records: list its things and crafts, or say the first error\n"
                 "                              and its line\n"
                 "             --generate A-B   the crafts that the seeds A to B make, a row each with its catalogue\n"
                 "                              (craft_generated_A-B.png); with --lean and seven numbers from 0 to 1\n"
                 "                              (round, tall, heavy, ornate, order, glow, then the pull), leaning toward\n"
                 "                              a world's leanings\n"
                 "             --parts          every part, limb, layout, motion (eight frames) and dress (craft_parts.png),\n"
                 "                              and the motions in their loop (craft_motions.gif and .png)\n"
                 "             --kinds          the thirteen hand-made kinds in six crafts (craft_kinds.png)\n"
                 "             --yards          the yards of the works and the station in four crafts (craft_works.png,\n"
                 "                              craft_station.png)\n"
                 "             --themes         the catalogues of four worlds' leanings, three seeds each (craft_themes.png)\n"
                 "  architecture  how buildings are proportioned, as records: one street (the same lots and seeds) in every\n"
                 "           built-in architecture and in those of the files given with --archetypes, at 32 and at 16 pixels;\n"
                 "           a hall, a town wall and a module in each; a piece of the town in each\n"
                 "             --print          write the built-in architectures as they are in the source, with a note on\n"
                 "                              every line\n"
                 "             --print NAME     write one record, built-in, of a file given or of the generator (generated-N),\n"
                 "                              as text to paste\n"
                 "             --check FILE     read a file of records: list its architectures and how each builds (how many\n"
                 "                              houses of every size fit, whether the sample scenes can be built in it); or\n"
                 "                              say the first error and its line\n"
                 "             --generate A-B   a piece of the town in the architectures that the seeds A to B make\n"
                 "                              (generated-A ...), at 32 and 16 pixels (architecture_generated_A-B.png)\n"
                 "             --architecture NAME  that architecture alone\n"
                 "  gallery  the pictures of the README\n"
                 "commands for pictures to judge the look by:\n"
                 "  top      the top-down grounds at 32 px with rich matching: scenes, tiles, swatches;\n"
                 "           the scene in motion; the scene with raised ground\n"
                 "  side     the side view at 32 px: a scene in three layers of tiles, close-ups, swatches\n"
                 "  more     more top-down grounds: cracked earth, lava, thatch, rugs; a village and badlands\n"
                 "  dress    the detail layer and the weather: dressed scenes, the things by themselves,\n"
                 "           and the built grounds as laid, worn and old\n"
                 "  palettes the same scenes in every palette (biome): the two worlds, and the palettes\n"
                 "           painted over them\n"
                 "  woods    things with height: woods, a hedge maze and a cave with dripstone, in every palette\n"
                 "  built    more built grounds, and winter: a frozen pond in every palette; the designs of\n"
                 "           the floors and roofs; swatches\n"
                 "  machine  surfaces of the machine age: works and a station, in every palette and at three ages;\n"
                 "           the station in motion; designs; swatches\n"
                 "  lines    lines across tiles: every kind and design at 32, 24 and 16 pixels in four worlds and two\n"
                 "           styles, the static sets, the conduits in motion, poles with wires, the scenes with lines\n"
                 "  buildings buildings designed whole from their footprints: the town in every palette and at\n"
                 "           three ages, its smoke in motion; every wall, roof and shape of a house; contact sheets of\n"
                 "           houses over many seeds and every plan at 32 and 16 pixels; the roofs and where they meet;\n"
                 "           halls, ramparts and modules in their choices, contact sheets of them over many seeds at 32\n"
                 "           and 16 pixels\n"
                 "  objects  objects among the buildings (crates, barrels, lamps, signs, goods, boilers, tanks, engines,\n"
                 "           machines, consoles, racks, antennas, coils): every kind with all its choices at 32, 24 and 16\n"
                 "           pixels in four worlds and two styles, generated machines of the works and of the station over\n"
                 "           many seeds and sizes, the sample maps with objects, and the loops of lamps at dusk, boilers,\n"
                 "           engines, racks, antennas, coils and the cores of machines of the station\n"
                 "  hero     the hero materials in full colour (32 px)\n"
                 "  lab      the automata lab: every candidate rule on labelled sheets\n"
                 "  legacy   the first look prototype (16 px): scenes, swatches, corner sets\n"
                 "options:\n"
                 "  --out DIR      where the files go (the directory must be there; tiles_out if left out)\n"
                 "  --seed N       another seed, other tiles (1 if left out)\n"
                 "  --codes N      top, side, more, dress, palettes, woods, built, machine, buildings: values a corner code can take (1\n"
                 "                 to 16; 1 gives classic sets)\n"
                 "  --biome NAME   the palette (a name in quotes if it has a space), or generated-N: the biome that seed N makes\n"
                 "                 (generated alone: that of the seed); palettes, woods, built, machine, buildings: that one alone\n"
                 "  --archetypes FILE  biomes and archetypes of your own (see tilegen archetypes --print), for every command that\n"
                 "                 draws; may be given more than once. Their biomes join the built-in ones: --biome finds them,\n"
                 "                 and palettes, woods, built, machine and buildings draw them too; a mix finds their archetypes\n"
                 "                 (things and crafts of your own too: see tilegen craft --print; a map places them by their names)\n");
}

}  // namespace

namespace tilegen_tool {

[[noreturn]] void die(const std::string& msg) {
    std::fprintf(stderr, "tilegen: %s\n", msg.c_str());
    usage(stderr);
    std::exit(2);
}

[[noreturn]] void fail(const std::string& msg) {
    std::fprintf(stderr, "tilegen: %s\n", msg.c_str());
    std::exit(1);
}

void save(const std::string& path, const Image& img) {
    if (!write_png(path, img)) fail("cannot write " + path + " (does the directory exist?)");
}

void save_text(const std::string& path, const std::string& text) {
    if (!write_file(path, std::vector<uint8_t>(text.begin(), text.end()))) fail("cannot write " + path + " (does the directory exist?)");
}

// Writes frames as an animated PNG (exact colours) and as a GIF. A GIF holds
// 255 colours: of more it keeps the commonest, and every other pixel gets
// the nearest of them. Returns how many colours the GIF had to do without.
int save_animation(const std::string& base, const std::vector<Image>& frames, int centiseconds) {
    std::vector<ApngFrame> apng;
    for (const Image& f : frames) apng.push_back({&f, static_cast<uint16_t>(centiseconds), 100});
    if (!write_file(base + ".png", encode_apng(apng))) fail("cannot write " + base + ".png");
    const std::vector<uint16_t> delays(frames.size(), static_cast<uint16_t>(centiseconds));
    std::vector<uint8_t> gif = encode_gif(frames, delays);
    int dropped = 0;
    if (gif.empty()) {
        std::map<uint32_t, long> uses;
        for (const Image& f : frames)
            for (int y = 0; y < f.height; ++y)
                for (int x = 0; x < f.width; ++x) ++uses[f.get(x, y)];
        std::vector<std::pair<long, uint32_t>> order;
        for (const auto& [colour, n] : uses) order.push_back({-n, colour});
        std::sort(order.begin(), order.end());
        std::vector<uint32_t> keep;
        for (std::size_t k = 0; k < order.size() && k < 255; ++k) keep.push_back(order[k].second);
        dropped = static_cast<int>(order.size() - keep.size());
        PaletteMap palette;
        if (!palette.set(keep)) fail("cannot build a palette for " + base + ".gif");
        std::vector<std::vector<uint8_t>> indices;
        for (const Image& f : frames) indices.push_back(palette.indices(f));
        gif = encode_gif(frames[0].width, frames[0].height, palette, indices, delays);
    }
    if (!write_file(base + ".gif", gif)) fail("cannot write " + base + ".gif");
    return dropped;
}

// A backdrop to put tiles over: bands of colour from `top` down to `bottom`.
Image backdrop(int w, int h, uint32_t top, uint32_t bottom, int bands) {
    Image img;
    img.resize(w, h);
    for (int y = 0; y < h; ++y) {
        const int band = y * bands / h;
        uint32_t colour = 0xFF000000u;
        for (int k = 0; k < 3; ++k) {
            const int a = static_cast<int>((top >> (8 * k)) & 255), b = static_cast<int>((bottom >> (8 * k)) & 255);
            colour |= static_cast<uint32_t>(a + (b - a) * band / std::max(1, bands - 1)) << (8 * k);
        }
        for (int x = 0; x < w; ++x) img.set(x, y, colour);
    }
    return img;
}

Image crop(const Image& src, int x, int y, int w, int h) {
    Image out;
    out.resize(w, h);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) out.set(i, j, src.get(x + i, y + j));
    return out;
}

std::vector<ToolBiome> every_biome(const Options& o) {
    std::vector<ToolBiome> out;
    for (std::size_t b = 0; b < builtin_biomes().size(); ++b) out.push_back({static_cast<int>(b), &builtin_biomes()[b]});
    for (const BiomeRecord& r : o.records.biomes) {
        const int number = register_biome(r);
        const Tint tint{number, 1};
        if (number >= 0) out.push_back({number, &biome_of(tint)});
    }
    // a biome of the generator, if one is asked for by name
    uint64_t seed = 0;
    if (!o.biome.empty() && generated_seed(o.biome, o.seed, seed)) {
        const int number = register_biome(generated_biome(seed));
        if (number >= 0) out.push_back({number, &biome_of(Tint{number, 1})});
    }
    return out;
}

int biome_number(const Options& o, const std::string& name) {
    const int b = find_biome(name);
    if (b >= 0) return b;
    if (const BiomeRecord* r = o.records.biome(name)) return register_biome(*r);
    uint64_t seed = 0;
    return generated_seed(name, o.seed, seed) ? register_biome(generated_biome(seed)) : -1;
}

void parallel_for(int n, int threads, const std::function<void(int)>& work) {
    if (threads <= 0) threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    threads = std::min(threads, n);
    if (threads <= 1) {
        for (int k = 0; k < n; ++k) work(k);
        return;
    }
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (int k = next++; k < n; k = next++) work(k);
        });
    for (std::thread& t : pool) t.join();
}

int64_t style_value(const Options& o) {
    if (o.mix.empty()) return o.style;
    int64_t style = -1;
    std::string why;
    if (!mix_style(o.mix, &o.records, style, why)) die("--style: " + why);
    return style;
}

Tint tool_tint(const Options& o, const std::string& biome) {
    MapSpec spec;
    spec.seed = o.seed;
    spec.style = o.style;
    spec.mix = o.mix;
    spec.records = o.records;
    spec.freedom = o.freedom;
    spec.biome = biome;
    const int number = biome_number(o, biome);
    if (number >= 0 && find_biome(biome) < 0) set_biome(spec, number);
    Tint t = tint_of(spec);
    if (spec.freedom.none() && number >= 0) t.biome = number;
    return t;
}

std::string style_suffix(const Options& o) {
    if (!o.mix.empty()) {
        std::string s = "_mix";
        for (const MixPart& p : o.mix.parts) {
            std::string w = write_mix(StyleMix{{p}});
            s += "-" + p.archetype + w.substr(w.find(':') + 1);
        }
        return s;
    }
    if (o.style < 0) return "";
    return o.style == 0 ? "_classic" : "_style" + std::to_string(o.style);
}

void set_biome(MapSpec& spec, int number) {
    const Tint tint{number, 1};
    spec.biome = biome_of(tint).name;
    if (find_biome(spec.biome) < 0 && !generator_name(spec.biome) && !spec.records.biome(spec.biome)) spec.records.biomes.push_back(biome_record(number));
}

}  // namespace tilegen_tool

namespace {

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) die("missing value for " + a);
            return argv[++i];
        };
        // a whole number within limits
        const auto number = [&](int low, int high) {
            const std::string v = value();
            char* end = nullptr;
            const long n = std::strtol(v.c_str(), &end, 10);
            if (v.empty() || *end != 0 || n < low || n > high) die(a + " takes " + std::to_string(low) + " to " + std::to_string(high));
            return static_cast<int>(n);
        };
        if (a == "--out") o.out = value();
        else if (a == "--seed") {
            o.seed = std::strtoull(value().c_str(), nullptr, 10);
            o.seed_given = true;
        }
        else if (a == "--codes") o.codes = number(1, 16);
        else if (a == "--style") {
            const std::string v = value();
            if (v.rfind("mix", 0) == 0) {
                std::string why;
                if (!read_mix(v, o.mix, why)) die("--style: " + why);
                o.style = -1;
                continue;
            }
            char* end = nullptr;
            const unsigned long long n = v == "classic" ? 0 : std::strtoull(v.c_str(), &end, 10);
            if (v != "classic" && (v.empty() || v[0] < '0' || v[0] > '9' || *end != 0 || n == 0 || n > 9000000000000000000ULL))
                die("--style takes classic, a whole number above 0 (the style of that seed), or a mix in quotes: \"mix lush:0.6 tidy:0.4\"");
            o.style = static_cast<int64_t>(n);
            o.mix = StyleMix{};
        }
        else if (a == "--archetypes") o.archetypes.push_back(value());
        else if (a == "--freedom") {
            // a freedom for set and bake; alone (or before another option), the sheets of the loose mode for archetypes
            std::string why;
            Freedom f;
            if (i + 1 < argc && argv[i + 1][0] != '-' && read_freedom(argv[i + 1], f, why)) {
                o.freedom = f;
                o.freedom_given = true;
                ++i;
            } else if (i + 1 < argc && argv[i + 1][0] != '-' && std::string(argv[i + 1]).find_first_of("0123456789") == 0) {
                die("--freedom: " + why);
            }
            o.freedom_sheet = true;
        }
        else if (a == "--generate") {
            const std::string v = value();
            const std::size_t dash = v.find('-');
            char* end = nullptr;
            const unsigned long long from = std::strtoull(v.c_str(), &end, 10);
            const unsigned long long to = dash == std::string::npos ? from : std::strtoull(v.c_str() + dash + 1, nullptr, 10);
            if (v.empty() || v[0] < '0' || v[0] > '9' || (dash == std::string::npos ? *end != 0 : end != v.c_str() + dash) || to < from || from == 0 || to - from >= 1000 ||
                (dash != std::string::npos && v.find_first_not_of("0123456789", dash + 1) != std::string::npos))
                die("--generate takes the seeds of the generated biomes to draw, A-B (1-40), at most a thousand of them, from 1 on");
            o.generate_from = from;
            o.generate_to = to;
        }
        else if (a == "--parts") {
            o.parts_sheet = true;  // flora
            o.craft_sheet = "parts";  // craft
        }
        else if (a == "--lean") {
            // the six leanings in the order of the struct, then how strongly they pull: each 0 to 1, as seven
            // arguments or as seven numbers in one
            std::string v = value();
            if (v.find(' ') == std::string::npos)
                for (int k = 1; k < 7; ++k) v += " " + value();
            double x[7] = {};
            int n = 0;
            for (std::size_t at = 0; at < v.size();) {
                while (at < v.size() && v[at] == ' ') ++at;
                if (at == v.size()) break;
                char* end = nullptr;
                const double d = std::strtod(v.c_str() + at, &end);
                if (end == v.c_str() + at || (*end != 0 && *end != ' ') || n == 7 || !(d >= 0 && d <= 1))
                    die("--lean takes seven numbers from 0 to 1: round, tall, heavy, ornate, order, glow, and pull");
                x[n++] = d;
                at = static_cast<std::size_t>(end - v.c_str());
            }
            if (n != 7) die("--lean takes seven numbers from 0 to 1: round, tall, heavy, ornate, order, glow, and pull");
            o.lean = Leanings{x[0], x[1], x[2], x[3], x[4], x[5], x[6]};
            o.lean_given = true;
        }
        else if (a == "--threads") o.threads = number(1, 256);
        else if (a == "--check") o.check = value();
        else if (a == "--print") o.print = i + 1 < argc && argv[i + 1][0] != '-' ? value() : "*";
        else if (a == "--name") o.name = value();
        else if (a == "--stack") o.stack = value();
        else if (a == "--lines") o.lines = value();
        else if (a == "--design") o.design = value();
        else if (a == "--pairs") o.pairs = value();
        else if (a == "--variants") o.variants = number(1, 4);
        else if (a == "--span") o.span = number(1, 64);
        else if (a == "--weather") o.weather = number(0, 2);
        else if (a == "--tile") {
            o.tile = number(16, 32);
            if (!is_tile_size(o.tile)) die("--tile takes 16, 24 or 32");
        }
        else if (a == "--scene") o.scene = value();
        else if (a == "--map") o.map = value();
        else if (a == "--craft") o.craft = value();
        else if (a == "--kinds" || a == "--yards" || a == "--themes") o.craft_sheet = a.substr(2);
        else if (a == "--details") {
            const std::string v = value();
            char* end = nullptr;
            o.details = std::strtod(v.c_str(), &end);
            if (v.empty() || *end != 0 || !(o.details >= 0 && o.details <= 4)) die("--details takes 0 to 4");
        }
        else if (a == "--biome") o.biome = value();
        else if (a == "--architecture") o.architecture = value();
        else if (a == "--help" || a == "-h") {
            usage(stdout);
            std::exit(0);
        } else if (!a.empty() && a[0] == '-') die("unknown option " + a);
        else if (o.command.empty()) o.command = a;
        else die("unexpected argument " + a);
    }
    if (o.command.empty()) die("no command");
    // the records of the files given: they join the built-in ones
    for (const std::string& file : o.archetypes) {
        std::ifstream in(file, std::ios::binary);
        if (!in) fail("cannot read " + file);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        Records records;
        std::string why;
        if (!read_records(text, records, why, &o.records)) fail(file + ": " + why);
        if (!merge_records(o.records, records, why)) fail(file + ": " + why);
    }
    // `--biome generated`: the generated biome of the map's seed for bake, of --seed for the others
    if (o.biome == "generated" && o.command != "bake") o.biome = generated_name(o.seed);
    if (!o.biome.empty() && biome_number(o, o.biome) < 0) {
        std::string known;
        for (const ToolBiome& b : every_biome(o)) known += (known.empty() ? "" : ", ") + std::string(b.biome->name);
        die("no biome called " + o.biome + " (there are: " + known + ")");
    }
    if (!o.mix.empty()) {
        Knobs knobs{};
        std::string why;
        if (!mix_knobs(o.mix, &o.records, knobs, why)) die("--style: " + why);
    }
    if (!o.architecture.empty()) {
        // `--architecture generated`: that of the map's seed for bake, of --seed for the others
        if (o.command != "bake" && o.command != "buildings" && o.command != "architecture") die("--architecture goes with bake, buildings and architecture");
        if (o.architecture == "generated" && o.command != "bake") o.architecture = generated_name(o.seed);
        int number = 0;
        std::string why;
        if (o.architecture != "generated" && !architecture_number(o.architecture, &o.records, o.seed, number, why)) die("--architecture: " + why);
    }
    return o;
}

long differing_pixels(const Image& a, const Image& b) {
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

void run_lab(const Options& o) {
    for (const LabSheet& sheet : automata_lab(o.seed)) {
        save(o.out + "/" + sheet.name + ".png", sheet.image);
        std::printf("%s.png  %d x %d\n", sheet.name.c_str(), sheet.image.width, sheet.image.height);
    }
    std::vector<Image> lava;
    for (const Image& f : lab_lava_frames(o.seed)) lava.push_back(upscale(f, 4));
    save_animation(o.out + "/lab_lava", lava, 14);
    std::printf("lab_lava.png, lab_lava.gif  %zu frames\n", lava.size());
}

// The hero materials in full colour. Each is drawn as one piece of material
// without repeats (what rich matching aims for) and as one 32-pixel tile
// repeated, at three strengths of anti-aliasing. Two sheets put them next to
// the first prototype and next to each other.
void run_hero(const Options& o) {
    Tint tint;
    tint.seed = o.seed;
    struct Hero {
        const char* name;
        int legacy;  // the same material in the first prototype
        Inks (*inks)(const Tint&);
        Canvas (*draw)(Layout&, const Where&);
    };
    const Hero heroes[] = {{"grass", kGrass, grass_inks, draw_grass},
                           {"cobble", kCobble, cobble_inks, draw_cobble},
                           {"water", kWater, water_inks, draw_water},
                           {"brick", kBrick, brick_inks, draw_brick}};
    Ctx old;
    old.T = 32;
    old.S = 2;
    old.band = 4;
    old.seed = o.seed;
    const Palette old_pal = make_palette(old);
    std::vector<SheetItem> compare, smooth;
    for (const Hero& hero : heroes) {
        const Inks inks = hero.inks(tint);
        const Image before = swatch(old, old_pal, hero.legacy, 3, -1, 0);
        compare.push_back({before, {std::string(hero.name) + ": first prototype", std::to_string(count_colors(before)) + " colours, 3 x 3 tiles"}, 0});
        for (Smooth mode : {Smooth::none, Smooth::selective, Smooth::full}) {
            const char* tag = mode == Smooth::none ? "crisp" : (mode == Smooth::selective ? "sel" : "full");
            SmoothOptions so;
            so.mode = mode;
            TorusLayout wide(96, 96, o.seed);
            const Canvas cw = hero.draw(wide, {});
            Image iw = resolve(cw, inks);
            antialias(iw, cw, so);
            save(o.out + "/hero_" + hero.name + "_wide_" + tag + ".png", iw);
            TorusLayout one(32, 32, o.seed);
            const Canvas ct = hero.draw(one, {});
            Image it = resolve(ct, inks);
            antialias(it, ct, so);
            save(o.out + "/hero_" + hero.name + "_tile_" + tag + ".png", repeat(it, 3, 3));
            const std::string colours = std::to_string(count_colors(iw)) + " colours";
            if (mode == Smooth::selective) {
                compare.push_back({iw, {std::string(hero.name) + ": now", colours + ", one piece"}, 0});
                std::printf("%-7s %s in 96 x 96\n", hero.name, colours.c_str());
            }
            const char* label = mode == Smooth::none ? "no anti-aliasing" : (mode == Smooth::selective ? "selective" : "full");
            smooth.push_back({crop(iw, 8, 8, 40, 30), {std::string(hero.name) + ": " + label, colours}, 0});
        }
    }
    SheetOptions so;
    so.columns = 4;
    so.zoom = 3;
    save(o.out + "/hero_compare.png", make_sheet("Hero materials at 32 px: the first prototype and now", compare, so));
    so.columns = 3;
    so.zoom = 8;
    save(o.out + "/hero_antialias.png", make_sheet("Anti-aliasing at three strengths (8 x zoom)", smooth, so));
}

// The top-down grounds at 32 px with rich matching.
void run_top(const Options& o) {
    const std::vector<Ground> stack = top_grounds();
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    // The scene in two worlds, put together from tiles and drawn in one piece.
    std::vector<SheetItem> compare;
    for (int world = 0; world < 2; ++world) {
        const uint64_t seed = o.seed + static_cast<uint64_t>(world);
        const Tint tint{world, seed};
        Tiler tiler(stack, rich, tint, seed);
        const TileMap m = top_map(seed, rich);
        const Image scene = tiler.assemble(m);
        std::printf("top seed %llu, %d codes: %zu tiles for %d places, %d colours, assembled vs whole: %ld pixels differ\n",
                    static_cast<unsigned long long>(seed), rich.codes, tiler.tiles_made(), m.W * m.H, count_colors(scene),
                    differing_pixels(scene, tiler.render(m)));
        save(o.out + "/top" + tag(seed) + ".png", scene);
        if (world > 0) continue;
        // The scene in motion: every frame put together from tiles. And the pond, larger.
        {
            std::vector<Image> frames{scene};
            long diff = 0;
            for (int f = 1; f < tiler.frames(); ++f) {
                frames.push_back(tiler.assemble(m, f));
                diff += differing_pixels(frames.back(), tiler.render(m, f));
            }
            const int dropped = save_animation(o.out + "/top_anim" + tag(seed), frames, 12);
            std::printf("top seed %llu in motion: %d frames, %zu tiles, assembled vs whole: %ld pixels differ; the GIF does without %d rare colours\n",
                        static_cast<unsigned long long>(seed), tiler.frames(), tiler.tiles_made(), diff, dropped);
            int x0 = m.W, y0 = m.H, x1 = 0, y1 = 0;  // the corners that are water
            for (int j = 0; j <= m.H; ++j)
                for (int i = 0; i <= m.W; ++i)
                    if (stack[m.get(i, j)].water) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
            if (x0 <= x1) {
                const int T = rich.T;
                const int left = std::max(0, x0 * T - T), top = std::max(0, y0 * T - T);
                const int right = std::min(m.W * T, x1 * T + T), bottom = std::min(m.H * T, y1 * T + T);
                std::vector<Image> pond;
                for (const Image& f : frames) pond.push_back(upscale(crop(f, left, top, right - left, bottom - top), 3));
                save_animation(o.out + "/top_pond" + tag(seed), pond, 12);
            }
        }
        // the tiles it is made of, sorted by the grounds at their corners
        std::vector<TileId> order;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) order.push_back(tile_id(m, i, j));
        const auto rank = [](const TileId& id) {
            uint64_t r = 0;
            for (int c = 0; c < 4; ++c) r = (r << 8) | id.ground[c];
            for (int c = 0; c < 4; ++c) r = (r << 4) | id.code[c];
            return (r << 4) | id.variant;
        };
        std::sort(order.begin(), order.end(), [&](const TileId& a, const TileId& b) { return rank(a) < rank(b); });
        order.erase(std::unique(order.begin(), order.end()), order.end());
        const int T = rich.T, columns = 24, rows = (static_cast<int>(order.size()) + columns - 1) / columns;
        Image atlas;
        atlas.resize(columns * (T + 1) + 1, rows * (T + 1) + 1);
        fill_rect(atlas, 0, 0, atlas.width, atlas.height, 0xFF2A2320u);
        for (std::size_t k = 0; k < order.size(); ++k)
            blit(atlas, tiler.tile(order[k]), 1 + static_cast<int>(k % columns) * (T + 1), 1 + static_cast<int>(k / columns) * (T + 1));
        save(o.out + "/top_tiles" + tag(seed) + ".png", atlas);
        // the same scene as a classic set
        Tiler plain(stack, classic, tint, seed);
        const TileMap pm = top_map(seed, classic);
        const Image plain_scene = plain.assemble(pm);
        std::printf("top seed %llu, 1 code: %zu tiles, assembled vs whole: %ld pixels differ\n", static_cast<unsigned long long>(seed),
                    plain.tiles_made(), differing_pixels(plain_scene, plain.render(pm)));
        save(o.out + "/top_classic" + tag(seed) + ".png", plain_scene);
        compare.push_back({plain_scene, {"classic: 1 code, " + std::to_string(plain.tiles_made()) + " tiles", "any two tiles of the set fit together"}, 0});
        compare.push_back({scene, {"rich: " + std::to_string(rich.codes) + " codes, " + std::to_string(tiler.tiles_made()) + " tiles",
                                   "stones, tufts and borders run on across the tile grid"}, 0});
    }
    SheetOptions so;
    so.columns = 1;
    so.zoom = 2;
    save(o.out + "/top_compare.png", make_sheet("The same map from a classic set and with rich matching (32 px tiles)", compare, so));
    // Every ground over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    const int N = 8;
    for (std::size_t k = 0; k < stack.size(); ++k)
        for (const Staging* g : {&classic, &rich}) {
            Tiler tiler(stack, *g, Tint{0, o.seed}, o.seed);
            TileMap m(N, N, *g, o.seed);
            for (uint8_t& t : m.ground) t = static_cast<uint8_t>(k);
            const Image img = tiler.assemble(m);
            const std::string name = name_of(stack[k]);
            std::string file = name;
            std::replace(file.begin(), file.end(), ' ', '_');
            if (g == &rich) save(o.out + "/swatch_" + file + ".png", img);
            swatches.push_back({img, {name + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/top_swatches.png", make_sheet("Every ground over 8 x 8 tiles: classic and rich", swatches, so));

    // Raised ground: the scene without it and with it, and close-ups.
    {
        const std::vector<Ground> raised = raised_grounds();
        const Tint tint{0, o.seed};
        const int T = rich.T;
        Tiler level(stack, rich, tint, o.seed), high(raised, rich, tint, o.seed);
        const TileMap lm = raised_map(o.seed, rich, false), hm = raised_map(o.seed, rich, true);
        const Image without = level.assemble(lm), with = high.assemble(hm);
        std::printf("top seed %llu with raised ground: %zu tiles, assembled vs whole: %ld pixels differ\n", static_cast<unsigned long long>(o.seed),
                    high.tiles_made(), differing_pixels(with, high.render(hm)));
        save(o.out + "/top_raised" + tag(o.seed) + ".png", with);
        std::vector<SheetItem> both;
        both.push_back({without, {"without: all ground on one level", "higher ground has a rim and a shadow of a pixel or two"}, 0});
        both.push_back({with, {"with: a plateau and a mound on banks of earth, a terrace of stones, a deck",
                               "faces along the south side; shadows fall down and to the right"}, 0});
        so.columns = 1;
        so.zoom = 2;
        save(o.out + "/top_raised_compare.png", make_sheet("Raised ground: the same map without and with it (32 px tiles)", both, so));
        // close-ups: the first tile of each kind, with what is around it
        struct Spot {
            const char* title;
            const char* note;
            int upper, lower;  // the grounds at the tile's upper and lower corners; -1: any but the upper one
            int from_row;
            bool side;         // the grounds at its left and right corners instead
        };
        const Spot spots[] = {{"the bank of the plateau", "a cut through earth", 7, 4, 0, false},
                              {"the mound", "blades hang over its bank", 7, 4, 5, false},
                              {"the side of the mound", "no face east or west: a rim and the shadow", 7, 4, 5, true},
                              {"the terrace", "the fronts of its last stones", 5, -1, 0, false},
                              {"the deck", "a board in shadow under its edge", 6, -1, 0, false}};
        std::vector<SheetItem> close;
        for (const Spot& spot : spots) {
            bool found = false;
            for (int j = spot.from_row; j < hm.H && !found; ++j)
                for (int i = 2; i + 2 < hm.W && !found; ++i) {
                    const int a = hm.get(i, j), b = spot.side ? hm.get(i, j + 1) : hm.get(i + 1, j);
                    const int c = spot.side ? hm.get(i + 1, j) : hm.get(i, j + 1), d = hm.get(i + 1, j + 1);
                    if (a != spot.upper || b != spot.upper) continue;
                    if (spot.lower >= 0 ? (c != spot.lower || d != spot.lower) : (c == spot.upper || d == spot.upper)) continue;
                    const int w = 128, h = 80;
                    const int x = std::clamp(i * T + T / 2 - w / 2, 0, with.width - w), y = std::clamp(j * T + T / 2 - h / 2, 0, with.height - h);
                    close.push_back({crop(with, x, y, w, h), {spot.title, spot.note}, 0});
                    found = true;
                }
        }
        so.columns = 3;
        so.zoom = 4;
        save(o.out + "/top_raised_closeups.png", make_sheet("Raised ground, four times enlarged", close, so));
    }
}

// More top-down grounds: cracked earth, lava, thatch and rugs.
void run_more(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const int T = rich.T;
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    // Two scenes, each in two worlds and in motion. Close-ups: the first
    // tile with the given grounds at its corners (-1: any), and what is
    // around it.
    struct Spot {
        const char* title;
        const char* note;
        int corner[4];
    };
    struct Sample {
        const char* name;
        std::vector<Ground> stack;
        TileMap (*map)(uint64_t, const Staging&);
        std::vector<Spot> spots;
    };
    const Sample samples[] = {
        {"village", village_grounds(), village_map,
         {{"a hut", "thatch on a wall of boards, under the eaves", {7, 7, 2, 2}},
          {"the corner of a rug", "its band is mitred; a fringe at either end", {4, 4, 4, 5}},
          {"the second rug", "another design, from the same yarns", {4, 4, 6, 4}}}},
        {"badlands", badlands_grounds(), badlands_map,
         {{"the bank of the lava", "a line of crust; the earth beside it is scorched", {0, 0, 2, 2}},
          {"the mesa", "lighter dirt, standing on a cut through the earth", {4, 4, 1, 1}},
          {"cracked earth", "plates from a growth race; the cracks gape in places", {2, 2, 2, 2}}}},
    };
    std::vector<SheetItem> close;
    for (const Sample& sample : samples)
        for (int world = 0; world < 2; ++world) {
            const uint64_t seed = o.seed + static_cast<uint64_t>(world);
            Tiler tiler(sample.stack, rich, Tint{world, seed}, seed);
            const TileMap m = sample.map(seed, rich);
            std::vector<Image> frames;
            long diff = 0;
            for (int f = 0; f < tiler.frames(); ++f) {
                frames.push_back(tiler.assemble(m, f));
                diff += differing_pixels(frames.back(), tiler.render(m, f));
            }
            std::printf("%s seed %llu, %d codes: %d frames, %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", sample.name,
                        static_cast<unsigned long long>(seed), rich.codes, tiler.frames(), tiler.tiles_made(), count_colors(frames[0]), diff);
            save(o.out + "/" + sample.name + tag(seed) + ".png", frames[0]);
            if (world > 0) continue;
            const int dropped = save_animation(o.out + "/" + sample.name + "_anim" + tag(seed), frames, 12);
            std::printf("%s seed %llu in motion: the GIF does without %d rare colours\n", sample.name, static_cast<unsigned long long>(seed), dropped);
            for (const Spot& spot : sample.spots) {
                bool found = false;
                for (int j = 1; j + 1 < m.H && !found; ++j)
                    for (int i = 2; i + 2 < m.W && !found; ++i) {
                        bool fits = true;
                        for (int c = 0; c < 4; ++c) fits = fits && (spot.corner[c] < 0 || m.get(i + (c & 1), j + (c >> 1)) == spot.corner[c]);
                        if (!fits) continue;
                        const int w = 128, h = 80;
                        const int x = std::clamp(i * T + T / 2 - w / 2, 0, frames[0].width - w), y = std::clamp(j * T + T / 2 - h / 2, 0, frames[0].height - h);
                        close.push_back({crop(frames[0], x, y, w, h), {spot.title, spot.note}, 0});
                        found = true;
                    }
            }
            // the lava, larger
            if (std::string(sample.name) == "badlands") {
                int x0 = m.W, y0 = m.H, x1 = 0, y1 = 0;
                for (int j = 0; j <= m.H; ++j)
                    for (int i = 0; i <= m.W; ++i)
                        if (sample.stack[m.get(i, j)].molten) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
                if (x0 <= x1) {
                    const int left = std::max(0, x0 * T - T), top = std::max(0, y0 * T - T);
                    const int right = std::min(m.W * T, x1 * T + T), bottom = std::min(m.H * T, y1 * T + T);
                    std::vector<Image> lake;
                    for (const Image& f : frames) lake.push_back(upscale(crop(f, left, top, right - left, bottom - top), 2));
                    save_animation(o.out + "/badlands_lava" + tag(seed), lake, 12);
                }
            }
        }
    SheetOptions so;
    so.columns = 3;
    so.zoom = 4;
    save(o.out + "/more_closeups.png", make_sheet("New grounds, four times enlarged", close, so));

    // Every design of the rug on a floor of boards, in both worlds.
    std::vector<SheetItem> rugs;
    for (int world = 0; world < 2; ++world)
        for (int design = 0; design < kCarpetDesigns; ++design) {
            std::vector<Ground> stack(2);
            stack[0].material = find_material("planks");
            stack[1].material = find_material("carpet");
            stack[1].design = design;
            stack[1].straight = true;
            stack[1].rim_dark = -1;
            stack[1].shadow = 1;
            stack[1].fringe = 2;
            const uint64_t seed = o.seed + static_cast<uint64_t>(world);
            Tiler tiler(stack, rich, Tint{world, seed}, seed);
            TileMap m(4, 3, rich, seed);
            for (int j = 1; j <= 2; ++j)
                for (int i = 1; i <= 3; ++i) m.at(i, j) = 1;
            rugs.push_back({tiler.assemble(m), {"design " + std::to_string(design) + (world ? ", the other world" : ""), carpet_design(design)}, 0});
        }
    so.columns = 3;
    so.zoom = 3;
    save(o.out + "/more_rugs.png", make_sheet("Rugs: one-dimensional automata draw the border and the field", rugs, so));

    // Every new ground over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    for (const char* name : {"cracked", "lava", "thatch", "carpet"})
        for (const Staging* g : {&classic, &rich}) {
            std::vector<Ground> stack(1);
            stack[0].material = find_material(name);
            Tiler tiler(stack, *g, Tint{0, o.seed}, o.seed);
            const TileMap m(8, 8, *g, o.seed);
            const Image img = tiler.assemble(m);
            if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
            swatches.push_back({img, {std::string(name) + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/more_swatches.png", make_sheet("The new grounds over 8 x 8 tiles: classic and rich", swatches, so));
}

// Squares in two greys: what shows through is transparent.
Image chequers(int w, int h, int size) {
    Image img;
    img.resize(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) img.set(x, y, ((x / size + y / size) & 1) ? 0xFF4A4440u : 0xFF3A3430u);
    return img;
}

// The side view at 32 px: three layers of tiles, each a set of its own, put
// over a backdrop with their alpha.
void run_side(const Options& o) {
    Staging rich;
    rich.codes = o.codes > 0 ? o.codes : 6;  // level ground keeps to a third of the codes: six leave it two to choose from
    Staging classic = rich;
    classic.codes = 1;
    const std::vector<Ground> stacks[3] = {wall_grounds(), side_grounds(), platform_grounds()};
    const char* const names[3] = {"wall", "terrain", "platform"};
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    struct World {
        SideMaps maps;
        std::unique_ptr<Tiler> tiler[3];
        Image layer[3];
        std::size_t tiles = 0;
        long differ = 0;
        const TileMap& map(int k) const { return k == 0 ? maps.wall : (k == 1 ? maps.terrain : maps.platform); }
        Image over_backdrop(Image img) const {
            for (const Image& l : layer) over(img, l);
            return img;
        }
    };
    const auto build = [&](const Staging& g, const Tint& tint, uint64_t seed) {
        World world;
        world.maps = side_maps(seed, g);
        for (int k = 0; k < 3; ++k) {
            world.tiler[k] = std::make_unique<Tiler>(stacks[k], g, tint, seed);
            world.layer[k] = world.tiler[k]->assemble(world.map(k));
            world.differ += differing_pixels(world.layer[k], world.tiler[k]->render(world.map(k)));
            world.tiles += world.tiler[k]->tiles_made();
        }
        return world;
    };
    const int T = rich.T;
    const SideMaps shape = side_maps(o.seed, rich);
    const int w = shape.terrain.W * T, h = shape.terrain.H * T;
    const Image day = backdrop(w, h, 0xFFE4B884u, 0xFFF0DEBCu, 7), dusk = backdrop(w, h, 0xFFA06E68u, 0xFFA0BEECu, 7);
    const Image cave = backdrop(w, h, 0xFF2E1E1Eu, 0xFF3C2C34u, 4);
    std::vector<SheetItem> compare;
    for (int k = 0; k < 2; ++k) {
        const uint64_t seed = o.seed + static_cast<uint64_t>(k);
        const Tint tint{k, seed};
        const World world = build(rich, tint, seed);
        const Image scene = world.over_backdrop(k == 0 ? day : dusk);
        std::printf("side seed %llu, %d codes: %zu tiles in three layers, %d colours, assembled vs whole: %ld pixels differ\n",
                    static_cast<unsigned long long>(seed), rich.codes, world.tiles, count_colors(scene), world.differ);
        save(o.out + "/side" + tag(seed) + ".png", scene);
        if (k > 0) continue;
        // the same tiles over another backdrop, and the layers by themselves
        save(o.out + "/side_cave" + tag(seed) + ".png", world.over_backdrop(cave));
        for (int l = 0; l < 3; ++l) save(o.out + "/side_" + names[l] + tag(seed) + ".png", world.layer[l]);
        // the tiles of the terrain, sorted by the grounds at their corners
        const TileMap& m = world.maps.terrain;
        std::vector<TileId> order;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) order.push_back(tile_id(m, i, j));
        const auto rank = [](const TileId& id) {
            uint64_t r = 0;
            for (int c = 0; c < 4; ++c) r = (r << 8) | id.ground[c];
            for (int c = 0; c < 4; ++c) r = (r << 4) | id.code[c];
            return (r << 4) | id.variant;
        };
        std::sort(order.begin(), order.end(), [&](const TileId& a, const TileId& b) { return rank(a) < rank(b); });
        order.erase(std::unique(order.begin(), order.end()), order.end());
        const int columns = 24, rows = (static_cast<int>(order.size()) + columns - 1) / columns;
        Image atlas = chequers(columns * (T + 1) + 1, rows * (T + 1) + 1, 4), tiles;
        tiles.resize(atlas.width, atlas.height);
        for (std::size_t n = 0; n < order.size(); ++n)
            blit(tiles, world.tiler[1]->tile(order[n]), 1 + static_cast<int>(n % columns) * (T + 1), 1 + static_cast<int>(n / columns) * (T + 1));
        over(atlas, tiles);
        save(o.out + "/side_tiles" + tag(seed) + ".png", atlas);
        // close-ups: the first place in the map where a ground of one layer
        // has another above or below it (for the wall: where the terrain
        // leaves it open to view)
        struct Spot {
            const char* what;
            int layer, ground, dj, other;  // `ground` at a corner, `other` at the corner dj rows from it
            bool wide;                     // and the same at the corner to its right
        };
        const Spot spots[] = {{"turf on soil", 1, 1, -1, 0, true},    {"rock in the open", 1, 3, -1, 0, true}, {"brick with its cornice", 1, 4, -1, 0, true},
                              {"an underside", 1, 1, 1, 0, false},    {"bedrock under deep soil", 1, 3, -1, 2, true},
                              {"a platform", 2, 1, -1, 0, true},      {"the wall in the background", 0, 1, 1, 1, false}};
        std::vector<SheetItem> closeups;
        const int cw = 104, ch = 72;
        for (const Spot& spot : spots) {
            const TileMap& sm = world.map(spot.layer);
            int found_i = -1, found_j = -1;
            for (int j = 1; j < sm.H && found_i < 0; ++j)
                for (int i = 2; i + 1 < sm.W && found_i < 0; ++i) {
                    if (sm.get(i, j) != spot.ground || sm.get(i, j + spot.dj) != spot.other) continue;
                    if (spot.wide && sm.get(i + 1, j) != spot.ground) continue;
                    if (spot.layer == 0 && (world.maps.terrain.get(i, j) != 0 || world.maps.terrain.get(i, j + spot.dj) != 0)) continue;
                    found_i = i, found_j = j;
                }
            if (found_i < 0) continue;
            const int x = std::clamp(found_i * T + T / 2 - cw / 2, 0, w - cw), y = std::clamp(found_j * T - ch / 2, 0, h - ch);
            closeups.push_back({crop(scene, x, y, cw, ch), {spot.what}, 0});
        }
        SheetOptions so;
        so.columns = 4;
        so.zoom = 4;
        save(o.out + "/side_closeups.png", make_sheet("Side view, close up (4 x zoom)", closeups, so));
        // the same scene as classic sets
        const World plain = build(classic, tint, seed);
        const Image plain_scene = plain.over_backdrop(day);
        std::printf("side seed %llu, 1 code: %zu tiles, assembled vs whole: %ld pixels differ\n", static_cast<unsigned long long>(seed), plain.tiles,
                    plain.differ);
        save(o.out + "/side_classic" + tag(seed) + ".png", plain_scene);
        compare.push_back({plain_scene, {"classic: 1 code, " + std::to_string(plain.tiles) + " tiles", "any two tiles of a set fit together"}, 0});
        compare.push_back({scene, {"rich: " + std::to_string(rich.codes) + " codes, " + std::to_string(world.tiles) + " tiles",
                                   "boulders, turf and the lie of the land run on across the tile grid"}, 0});
    }
    SheetOptions so;
    so.columns = 1;
    so.zoom = 2;
    save(o.out + "/side_compare.png", make_sheet("The same map from classic sets and with rich matching (32 px tiles)", compare, so));
    // Every solid ground over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    const int N = 8;
    for (int layer = 1; layer >= 0; --layer)
        for (std::size_t k = 1; k < stacks[layer].size(); ++k)
            for (const Staging* g : {&classic, &rich}) {
                Tiler tiler(stacks[layer], *g, Tint{0, o.seed}, o.seed);
                TileMap m(N, N, *g, o.seed);
                for (uint8_t& t : m.ground) t = static_cast<uint8_t>(k);
                const Image img = tiler.assemble(m);
                const std::string name = stacks[layer][k].material->name;
                if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
                swatches.push_back({img, {name + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
            }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/side_swatches.png", make_sheet("Every solid ground of the side view over 8 x 8 tiles: classic and rich", swatches, so));
}

// The detail layer and the weather: scenes dressed with small things, the
// things by themselves, and the built grounds at three ages.
void run_dress(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging tall = rich;  // the side view
    tall.codes = o.codes > 0 ? o.codes : 6;
    const int T = rich.T;
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    // how many things of each kind were put, in words
    const auto tally = [](const DetailSet& set, const std::vector<Placed>& placed) {
        std::string out;
        for (const std::string& kind : set.kinds()) {
            int n = 0;
            for (const Placed& p : placed) n += set.details()[static_cast<std::size_t>(p.detail)].kind == kind;
            if (n > 0) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + kind;
        }
        return out;
    };
    const auto ground_named = [](const std::vector<Ground>& stack, const std::string& name) {
        for (std::size_t k = 0; k < stack.size(); ++k)
            if (name == name_of(stack[k])) return static_cast<int>(k);
        die("no ground called " + name);
    };
    // A close-up of every kind in a scene: of each, a thing that nothing drawn later stands before, the nearest such
    // to the middle of the picture.
    struct Note {
        const char* kind;
        const char* note;
    };
    const auto closeups = [&](const DetailSet& set, const std::vector<Placed>& placed, const Image& scene, const std::vector<Note>& notes, int cw, int ch) {
        std::vector<SheetItem> out;
        for (const Note& n : notes) {
            int best = -1;
            long best_d = 0;
            int bx = 0, by = 0;
            for (std::size_t i = 0; i < placed.size(); ++i) {
                const Detail& d = set.details()[static_cast<std::size_t>(placed[i].detail)];
                if (d.kind != n.kind) continue;
                const int x0 = placed[i].x - d.foot_x, y0 = placed[i].y - d.foot_y, cx = x0 + d.image.width / 2, cy = y0 + d.image.height / 2;
                long covered = 0;
                for (std::size_t j = i + 1; j < placed.size(); ++j) {
                    const Detail& e = set.details()[static_cast<std::size_t>(placed[j].detail)];
                    const int ex = placed[j].x - e.foot_x, ey = placed[j].y - e.foot_y;
                    covered += ex < x0 + d.image.width && x0 < ex + e.image.width && ey < y0 + d.image.height && y0 < ey + e.image.height;
                }
                const long dx = cx - scene.width / 2, dy = cy - scene.height / 2, dist = dx * dx + dy * dy + covered * 100000000L;
                if (best < 0 || dist < best_d) best = static_cast<int>(i), best_d = dist, bx = cx, by = cy;
            }
            if (best < 0) continue;
            out.push_back({crop(scene, std::clamp(bx - cw / 2, 0, scene.width - cw), std::clamp(by - ch / 2, 0, scene.height - ch), cw, ch), {n.kind, n.note}, 0});
        }
        return out;
    };

    // ---------------------------------------------------- top-down scenes --
    struct Scene {
        const char* name;
        std::vector<Ground> stack;
        TileMap (*map)(uint64_t, const Staging&);
        int world;
        int weather;
    };
    const Scene scenes[] = {
        {"top", top_grounds(), top_map, 0, 1},         {"top", top_grounds(), top_map, 1, 1},
        {"village", village_grounds(), village_map, 0, 1}, {"village_old", village_grounds(), village_map, 0, 2},
        {"badlands", badlands_grounds(), badlands_map, 0, 1}, {"raised", raised_grounds(), [](uint64_t seed, const Staging& g) { return raised_map(seed, g); }, 0, 1},
    };
    std::unique_ptr<DetailSet> things[2];
    for (int world = 0; world < 2; ++world) {
        const uint64_t seed = o.seed + static_cast<uint64_t>(world);
        things[world] = std::make_unique<DetailSet>(View::top, Tint{world, seed}, seed);
    }
    std::vector<SheetItem> compare;
    for (std::size_t n = 0; n < sizeof scenes / sizeof scenes[0]; ++n) {
        const Scene& sc = scenes[n];
        const uint64_t seed = o.seed + static_cast<uint64_t>(sc.world);
        const Tint tint{sc.world, seed};
        const std::vector<Ground> stack = weathered(sc.stack, sc.weather);
        Tiler tiler(stack, rich, tint, seed);
        const TileMap m = sc.map(seed, rich);
        Image scene = tiler.assemble(m);
        const long differ = differing_pixels(scene, tiler.render(m));
        const DetailSet& set = *things[sc.world];
        const std::vector<Placed> placed = set.scatter(tiler.grounds(m), stack, seed);
        set.draw(scene, placed);
        std::printf("dress %s seed %llu, weather %d: %zu things (%s), %d colours; the ground assembled vs whole: %ld pixels differ\n", sc.name,
                    static_cast<unsigned long long>(seed), sc.weather, placed.size(), tally(set, placed).c_str(), count_colors(scene), differ);
        save(o.out + "/dress_" + sc.name + tag(seed) + ".png", scene);
        if (n > 0) continue;
        // the same map as the tiles alone give it
        Tiler bare(sc.stack, rich, tint, seed);
        compare.push_back({bare.assemble(m), {"the tiles alone"}, 0});
        compare.push_back({scene, {"dressed: " + std::to_string(placed.size()) + " things, and the paving worn",
                                   "each kind keeps to its ground and gathers in drifts; most of the map stays calm"}, 0});
        SheetOptions so;
        so.columns = 1;
        so.zoom = 2;
        save(o.out + "/dress_compare_top.png", make_sheet("The detail layer: the same map without and with it (32 px tiles)", compare, so));
        const std::vector<Note> notes = {
            {"boulder", "of the cobbles' stone; some carry moss"},  {"stone", "small ones lie where the boulders are"},
            {"tall grass", "thickets in the lawn's greens"},        {"dry grass", "on earth and sand, in straw"},
            {"flowers", "beds of one or two kinds"},                {"lily pads", "a little way out from the bank"},
            {"reeds", "in the shallows along the bank"},            {"puddle", "standing water on bare earth"},
            {"leaves", "fallen: gold, rust and brown"},             {"mushrooms", "in the grass"},
        };
        so.columns = 5;
        so.zoom = 4;
        save(o.out + "/dress_closeups_top.png", make_sheet("Top-down things where they stand (4 x zoom)", closeups(set, placed, scene, notes, 80, 56), so));
    }

    // ------------------------------------------------------- side scenes --
    {
        const std::vector<Ground> plain_stacks[3] = {wall_grounds(), side_grounds(), platform_grounds()};
        std::vector<SheetItem> side_compare;
        for (int world = 0; world < 2; ++world) {
            const uint64_t seed = o.seed + static_cast<uint64_t>(world);
            const Tint tint{world, seed};
            const int weather = world + 1;
            const SideMaps maps = side_maps(seed, tall);
            const int w = maps.terrain.W * T, h = maps.terrain.H * T;
            const Image sky = world == 0 ? backdrop(w, h, 0xFFE4B884u, 0xFFF0DEBCu, 7) : backdrop(w, h, 0xFFA06E68u, 0xFFA0BEECu, 7);
            const DetailSet set(View::side, tint, seed);
            Image scene = sky, bare = sky;
            std::vector<Placed> placed;
            long differ = 0;
            for (int k = 0; k < 3; ++k) {
                const TileMap& m = k == 0 ? maps.wall : (k == 1 ? maps.terrain : maps.platform);
                const std::vector<Ground> stack = weathered(plain_stacks[k], weather);
                Tiler tiler(stack, tall, tint, seed);
                const Image layer = tiler.assemble(m);
                differ += differing_pixels(layer, tiler.render(m));
                over(scene, layer);
                if (world == 0) over(bare, Tiler(plain_stacks[k], tall, tint, seed).assemble(m));
                if (k != 1) continue;
                // the things grow on the terrain: behind the platforms, before the wall
                placed = set.scatter(tiler.grounds(m), stack, seed);
                set.draw(scene, placed);
            }
            std::printf("dress side seed %llu, weather %d: %zu things (%s), %d colours; the layers assembled vs whole: %ld pixels differ\n",
                        static_cast<unsigned long long>(seed), weather, placed.size(), tally(set, placed).c_str(), count_colors(scene), differ);
            save(o.out + "/dress_side" + tag(seed) + ".png", scene);
            if (world > 0) continue;
            side_compare.push_back({bare, {"the tiles alone"}, 0});
            side_compare.push_back({scene, {"dressed: " + std::to_string(placed.size()) + " things, and the brick worn",
                                            "things stand on floors, hang from ceilings and trail over edges"}, 0});
            SheetOptions so;
            so.columns = 1;
            so.zoom = 2;
            save(o.out + "/dress_compare_side.png", make_sheet("The detail layer in side view: the same map without and with it", side_compare, so));
            const std::vector<Note> notes = {
                {"tuft", "tall grass on the turf"},       {"flowers", "on stems, with leaves"},     {"toadstools", "in the turf"},
                {"stone", "half sunk in the ground"},     {"vine", "from a ceiling of earth"},      {"roots", "through the roof of a hollow"},
                {"hanging moss", "under rock and brick"}, {"creeper", "over the edge of a floor"},
            };
            so.columns = 4;
            so.zoom = 4;
            save(o.out + "/dress_closeups_side.png", make_sheet("Side-view things where they grow (4 x zoom)", closeups(set, placed, scene, notes, 80, 64), so));
        }
    }

    // ------------------------------------------ the things by themselves --
    {
        // top-down: every thing of a kind in rows, on the ground it is drawn for
        const Tint tint{0, o.seed};
        const DetailSet& set = *things[0];
        const std::vector<Ground> stack = top_grounds();
        Tiler tiler(stack, rich, tint, o.seed);
        std::vector<SheetItem> items;
        for (const std::string& kind : set.kinds())
            for (const uint8_t dress : {kOnBare, kOnGrass, kOnWater}) {
                std::vector<int> which;
                for (std::size_t i = 0; i < set.details().size(); ++i) {
                    const Detail& d = set.details()[i];
                    if (d.kind == kind && (d.suits & dress) && !(d.suits & (dress - 1))) which.push_back(static_cast<int>(i));  // (under the first ground it suits)
                }
                if (which.empty()) continue;
                const char* const on = dress == kOnGrass ? "grass" : (dress == kOnWater ? "water" : (kind == "leaves" ? "cobble" : "dirt"));
                const int tiles_wide = 8;
                std::vector<Placed> placed;
                int x = 10, y = 8, tallest = 0;
                for (const int i : which) {
                    const Detail& d = set.details()[static_cast<std::size_t>(i)];
                    if (x > 10 && x + d.image.width > tiles_wide * T - 8) x = 10, y += tallest + 6, tallest = 0;
                    placed.push_back({i, x + d.foot_x, y + d.foot_y});
                    x += d.image.width + 8;
                    tallest = std::max(tallest, d.image.height);
                }
                const int height = y + tallest + 8;
                TileMap m(tiles_wide, (height + T - 1) / T, rich, o.seed);
                for (uint8_t& c : m.ground) c = static_cast<uint8_t>(ground_named(stack, on));
                Image img = tiler.assemble(m);
                set.draw(img, placed);
                items.push_back({crop(img, 0, 0, img.width, height), {kind + ": " + std::to_string(which.size()) + (dress == kOnGrass ? ", in grass" : (dress == kOnWater ? ", in water" : ", on bare ground"))}, 0});
            }
        SheetOptions so;
        so.columns = 2;
        so.zoom = 3;
        save(o.out + "/dress_things_top.png", make_sheet("Top-down things: every one of a world, on the ground it is drawn for (3 x zoom)", items, so));
        std::printf("dress: %zu top-down things of %zu kinds\n", set.details().size(), set.kinds().size());
    }
    {
        // side view: along a floor, under a ceiling, and over the edges of pillars
        const Tint tint{0, o.seed};
        const DetailSet set(View::side, tint, o.seed);
        const std::vector<Ground> stack = side_grounds();
        Tiler tiler(stack, tall, tint, o.seed);
        const auto air_at = [&](const Grid& gr, int x, int y) { return gr.inside(x, y) && stack[gr.open(x, y)].air; };
        // which things, on which ground, and how the strip is cut (rows of tiles; what is kept of them)
        struct Strip {
            const char* title;
            Hold hold;
            uint8_t dress;
            const char* on;
            const char* only;  // these kinds (with commas between them), or null for all
            const char* skip;  // without these kinds, or null
        };
        const Strip strips[] = {
            {"trees", Hold::stands, kOnGrass, "soil", "tree", nullptr},
            {"pines and bare trees", Hold::stands, kOnGrass, "soil", "pine,bare tree", nullptr},
            {"bushes", Hold::stands, kOnGrass, "soil", "bush", nullptr},
            {"in the turf", Hold::stands, kOnGrass, "soil", nullptr, "stone,tree,pine,bare tree,bush"},
            {"stones in the turf", Hold::stands, kOnGrass, "soil", "stone", nullptr},
            {"on bare earth", Hold::stands, kOnBare, "deep", nullptr, "stalagmite"},
            {"vines, from a ceiling of earth", Hold::hangs, kOnBare, "soil", "vine", nullptr},
            {"roots, through the roof of a hollow", Hold::hangs, kOnBare, "soil", "roots", nullptr},
            {"hanging moss, under rock", Hold::hangs, kOnBare, "rock", "hanging moss", nullptr},
            {"stalactites, from the roof of a cave", Hold::hangs, kOnBare, "rock", "stalactite", nullptr},
            {"stalagmites, on its floor", Hold::stands, kOnBare, "rock", "stalagmite", nullptr},
            {"creepers, over the edges of floors", Hold::trails, kOnBare, "soil", nullptr, nullptr},
        };
        const auto among = [](const char* list, const std::string& kind) {
            return (std::string(",") + list + ",").find("," + kind + ",") != std::string::npos;
        };
        std::vector<SheetItem> items;
        for (const Strip& st : strips) {
            std::vector<int> which;
            for (std::size_t i = 0; i < set.details().size(); ++i) {
                const Detail& d = set.details()[i];
                if (d.hold != st.hold || !(d.suits & st.dress)) continue;
                if ((st.only && !among(st.only, d.kind)) || (st.skip && among(st.skip, d.kind))) continue;
                which.push_back(static_cast<int>(i));
            }
            if (which.empty()) continue;
            const int ground = ground_named(stack, st.on);
            std::vector<Placed> placed;
            Image img;
            int top = 0, bottom = 0;
            if (st.hold == Hold::trails) {
                // pillars two tiles wide, two tiles apart: a creeper at either edge of each
                const int W = 2 + 4 * static_cast<int>((which.size() + 1) / 2), H = 4;
                TileMap m(W, H, tall, o.seed);
                for (int j = 1; j <= H; ++j)
                    for (int i = 0; i <= W; ++i)
                        if (i % 4 < 2) m.at(i, j) = static_cast<uint8_t>(ground);
                img = backdrop(W * T, H * T, 0xFFE4B884u, 0xFFF0DEBCu, 4);
                over(img, tiler.assemble(m));
                const Grid gr = tiler.grounds(m);
                // the edges, from left to right: a floor pixel with air above it and beside it, as the scattering looks for them
                struct Edge {
                    int x, y, side;
                };
                std::vector<Edge> edges;
                for (int x = 1; x + 1 < gr.w; ++x)
                    for (int side = -1; side <= 1; side += 2)
                        for (int y = 1; y + 7 < gr.h; ++y) {
                            if (air_at(gr, x, y) || !air_at(gr, x, y - 1)) continue;
                            if (air_at(gr, x + side, y) && air_at(gr, x + side, y + 6) && air_at(gr, x + side, y - 1)) {
                                // (the outermost pixel of an edge: a later column of a right edge replaces an earlier one)
                                if (!edges.empty() && edges.back().side == side && x - edges.back().x < 12) {
                                    if (side > 0) edges.back() = {x, y, side};
                                } else {
                                    edges.push_back({x, y, side});
                                }
                            }
                            break;
                        }
                for (std::size_t i = 0; i < which.size() && i < edges.size(); ++i) placed.push_back({which[i], edges[i].x + edges[i].side, edges[i].y});
                top = 8, bottom = H * T - 24;
            } else {
                // along a floor or under a ceiling, a row of at most twelve tiles at a time
                const bool hangs = st.hold == Hold::hangs;
                const int limit = 12 * T - 12;
                std::size_t from = 0;
                while (from < which.size()) {
                    int need = 12, tallest = 0;
                    std::size_t to = from;
                    while (to < which.size()) {
                        const Detail& d = set.details()[static_cast<std::size_t>(which[to])];
                        if (to > from && need + d.image.width + 8 > limit) break;
                        need += d.image.width + 8;
                        tallest = std::max(tallest, d.image.height);
                        ++to;
                    }
                    // (as much air as the tallest of them needs)
                    const int air = std::max(2, (tallest + 12 + T - 1) / T);
                    const int W = (need + 12 + T - 1) / T, H = air + (hangs ? 2 : 1);
                    TileMap m(W, H, tall, o.seed);
                    for (int j = 0; j <= H; ++j)
                        for (int i = 0; i <= W; ++i)
                            if (hangs ? j < 2 : j >= air) m.at(i, j) = static_cast<uint8_t>(ground);
                    Image row = backdrop(W * T, H * T, 0xFFE4B884u, 0xFFF0DEBCu, 4);
                    over(row, tiler.assemble(m));
                    const Grid gr = tiler.grounds(m);
                    std::vector<Placed> here;
                    int x = 12, surface = hangs ? 0 : gr.h;
                    for (std::size_t n = from; n < to; ++n) {
                        const Detail& d = set.details()[static_cast<std::size_t>(which[n])];
                        const int px = x + d.foot_x;
                        int y = hangs ? gr.h - 1 : 0;
                        if (hangs) while (y > 0 && air_at(gr, px, y)) --y;   // the lowest pixel of the ceiling
                        else while (y < gr.h - 1 && air_at(gr, px, y)) ++y;   // the highest of the floor
                        here.push_back({which[n], px, y});
                        surface = hangs ? std::max(surface, y) : std::min(surface, y);
                        x += d.image.width + 8;
                    }
                    set.draw(row, here);
                    const int cut_top = hangs ? std::max(0, surface - 22) : std::max(0, surface - tallest - 6);
                    const int cut_bottom = hangs ? std::min(H * T, surface + tallest + 8) : std::min(H * T, surface + 22);
                    items.push_back({crop(row, 0, cut_top, row.width, cut_bottom - cut_top),
                                     {std::string(st.title) + (from > 0 ? ", more" : "") + ": " + std::to_string(to - from) + (to < which.size() || from > 0 ? " of " + std::to_string(which.size()) : "")}, 0});
                    from = to;
                }
                continue;
            }
            set.draw(img, placed);
            items.push_back({crop(img, 0, top, img.width, bottom - top), {std::string(st.title) + ": " + std::to_string(placed.size())}, 0});
        }
        SheetOptions so;
        so.columns = 1;
        so.zoom = 3;
        save(o.out + "/dress_things_side.png", make_sheet("Side-view things: every one of a world, where it grows (3 x zoom)", items, so));
        std::printf("dress: %zu side-view things of %zu kinds\n", set.details().size(), set.kinds().size());
    }

    // ------------------------------------------------------------ weather --
    {
        static const char* const kAge[3] = {"as laid", "worn", "old"};
        struct Built {
            const char* name;
            int layer;  // 0 top-down, 1 the side view's terrain, 2 its background wall
            const char* note[3];
        };
        const Built built[] = {
            {"cobble", 0, {"", "moss in the joints; stains; cracks", "the moss grown together"}},
            {"planks", 0, {"", "boards fade and split", "silver boards, shrunk apart"}},
            {"brick", 1, {"", "moss on the ledges; cracks", "thick moss; chips and gaps"}},
            {"wall", 2, {"", "the same, in the half-light", ""}},
        };
        std::vector<SheetItem> swatches, close;
        for (const Built& b : built)
            for (int level = 0; level < 3; ++level) {
                const Staging& g = b.layer == 0 ? rich : tall;
                const std::vector<Ground> stack = weathered(b.layer == 0 ? top_grounds() : (b.layer == 1 ? side_grounds() : wall_grounds()), level);
                Tiler tiler(stack, g, Tint{0, o.seed}, o.seed);
                TileMap m(6, 4, g, o.seed);
                for (uint8_t& c : m.ground) c = static_cast<uint8_t>(ground_named(stack, b.name));
                const Image img = tiler.assemble(m);
                const long differ = differing_pixels(img, tiler.render(m));
                std::printf("dress weather: %s %s, %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", b.name, kAge[level], tiler.tiles_made(),
                            count_colors(img), differ);
                std::vector<std::string> caption = {std::string(b.name) + ": " + kAge[level]};
                if (b.note[level][0]) caption.push_back(b.note[level]);
                swatches.push_back({img, caption, 0});
                if (level > 0 && b.layer < 2) close.push_back({crop(img, 40, 30, 96, 64), {std::string(b.name) + ": " + kAge[level]}, 0});
            }
        SheetOptions so;
        so.columns = 3;
        so.zoom = 2;
        save(o.out + "/dress_weather.png", make_sheet("Weather on built grounds: as laid, worn, and old (a level each ground can take)", swatches, so));
        so.columns = 2;
        so.zoom = 5;
        save(o.out + "/dress_weather_closeups.png", make_sheet("Weather, close up (5 x zoom)", close, so));
    }
}

// The palettes: four scenes (a coast, a village, badlands, a side view) with
// their things and a little weather, the same maps in every palette.
void run_palettes(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging tall = rich;  // the side view
    tall.codes = o.codes > 0 ? o.codes : 6;
    const int T = rich.T;
    const uint64_t seed = o.seed;
    struct Scene {
        const char* name;
        std::vector<Ground> stack;
        TileMap (*map)(uint64_t, const Staging&);
    };
    const Scene scenes[] = {{"coast", top_grounds(), top_map}, {"village", village_grounds(), village_map}, {"badlands", badlands_grounds(), badlands_map}};
    const TileMap maps[] = {scenes[0].map(seed, rich), scenes[1].map(seed, rich), scenes[2].map(seed, rich)};
    const SideMaps side = side_maps(seed, tall);
    const std::vector<Ground> side_stacks[3] = {weathered(wall_grounds(), 1), weathered(side_grounds(), 1), weathered(platform_grounds(), 1)};
    const std::vector<ToolBiome> all = every_biome(o);
    // how many things of each kind were put, in words
    const auto tally = [](const DetailSet& set, const std::vector<Placed>& placed) {
        std::string out;
        for (const std::string& kind : set.kinds()) {
            int n = 0;
            for (const Placed& p : placed) n += set.details()[static_cast<std::size_t>(p.detail)].kind == kind;
            if (n > 0) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + kind;
        }
        return out;
    };
    std::vector<SheetItem> sheets[4];
    for (std::size_t b = 0; b < all.size(); ++b) {
        const Biome& biome = *all[b].biome;
        if (!o.biome.empty() && o.biome != biome.name) continue;
        const Tint tint{all[b].number, seed};
        std::string file = biome.name;
        std::replace(file.begin(), file.end(), ' ', '_');
        const std::vector<std::string> caption = {biome.name, biome.note};
        std::vector<SheetItem> board;
        long differ = 0;
        std::size_t things = 0;
        int colours = 0;
        const DetailSet top_things(View::top, tint, seed);
        for (int n = 0; n < 3; ++n) {
            const std::vector<Ground> stack = weathered(scenes[n].stack, 1);
            Tiler tiler(stack, rich, tint, seed);
            Image scene = tiler.assemble(maps[n]);
            differ += differing_pixels(scene, tiler.render(maps[n]));
            const std::vector<Placed> placed = top_things.scatter(tiler.grounds(maps[n]), stack, seed);
            top_things.draw(scene, placed);
            things += placed.size();
            colours = std::max(colours, count_colors(scene));
            std::printf("  %s %s: %s\n", biome.name, scenes[n].name, tally(top_things, placed).c_str());
            save(o.out + "/palette_" + file + "_" + scenes[n].name + ".png", scene);
            board.push_back({scene, {scenes[n].name}, 0});
            sheets[n].push_back({scene, caption, 0});
        }
        {
            const int w = side.terrain.W * T, h = side.terrain.H * T;
            Image scene = backdrop(w, h, biome.sky_high, biome.sky_low, 7);
            const DetailSet side_things(View::side, tint, seed);
            for (int k = 0; k < 3; ++k) {
                const TileMap& m = k == 0 ? side.wall : (k == 1 ? side.terrain : side.platform);
                Tiler tiler(side_stacks[k], tall, tint, seed);
                const Image layer = tiler.assemble(m);
                differ += differing_pixels(layer, tiler.render(m));
                over(scene, layer);
                if (k != 1) continue;
                const std::vector<Placed> placed = side_things.scatter(tiler.grounds(m), side_stacks[k], seed);
                side_things.draw(scene, placed);
                things += placed.size();
                std::printf("  %s side view: %s\n", biome.name, tally(side_things, placed).c_str());
            }
            colours = std::max(colours, count_colors(scene));
            save(o.out + "/palette_" + file + "_side.png", scene);
            board.push_back({scene, {"side view"}, 0});
            sheets[3].push_back({scene, caption, 0});
        }
        SheetOptions so;
        so.columns = 2;
        so.zoom = 1;
        save(o.out + "/palette_" + file + ".png", make_sheet(std::string(biome.name) + ": " + biome.note, board, so));
        std::printf("palette %zu %s (over world %d): %zu things in four scenes, up to %d colours in one; assembled vs whole: %ld pixels differ\n", b, biome.name,
                    biome.world, things, colours, differ);
    }
    if (!o.biome.empty()) return;
    static const char* const kSheet[4] = {"coast", "village", "badlands", "side"};
    static const char* const kTitle[4] = {"The palettes: one coast in every biome (the same map and the same shapes; the inks change, and how much there is of each small thing)",
                                          "The palettes: one village in every biome", "The palettes: badlands in every biome",
                                          "The palettes: one side view in every biome"};
    for (int n = 0; n < 4; ++n) {
        SheetOptions so;
        so.columns = 3;
        so.zoom = 1;
        save(o.out + "/palettes_" + kSheet[n] + ".png", make_sheet(kTitle[n], sheets[n], so));
    }
}

// Woods and gardens: the floor of a forest with trees thick on it, and
// hedges; a woods and a hedge maze as scenes, the same maps in every palette.
void run_woods(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const int T = rich.T;
    const uint64_t seed = o.seed;
    const std::vector<Ground> stack = woods_grounds();
    const std::vector<ToolBiome> all = every_biome(o);
    const auto tally = [](const DetailSet& set, const std::vector<Placed>& placed) {
        std::string out;
        for (const std::string& kind : set.kinds()) {
            int n = 0;
            for (const Placed& p : placed) n += set.details()[static_cast<std::size_t>(p.detail)].kind == kind;
            if (n > 0) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + kind;
        }
        return out;
    };
    struct Sample {
        const char* name;
        TileMap (*map)(uint64_t, const Staging&);
    };
    const Sample samples[] = {{"woods", woods_map}, {"maze", maze_map}};
    std::vector<SheetItem> sheets[3];
    Staging tall = rich;  // the side view
    tall.codes = o.codes > 0 ? o.codes : 6;
    std::vector<SheetItem> close;
    for (std::size_t b = 0; b < all.size(); ++b) {
        const Biome& biome = *all[b].biome;
        if (!o.biome.empty() && o.biome != biome.name) continue;
        const Tint tint{all[b].number, seed};
        std::string file = biome.name;
        std::replace(file.begin(), file.end(), ' ', '_');
        const DetailSet things(View::top, tint, seed);
        for (int n = 0; n < 2; ++n) {
            Tiler tiler(stack, rich, tint, seed);
            const TileMap m = samples[n].map(seed, rich);
            Image scene = tiler.assemble(m);
            const long differ = differing_pixels(scene, tiler.render(m));
            const Image ground = scene;
            const std::vector<Placed> placed = things.scatter(tiler.grounds(m), stack, seed);
            things.draw(scene, placed);
            std::printf("%s in %s: %zu tiles, %zu things (%s), %d colours; the ground assembled vs whole: %ld pixels differ\n", samples[n].name, biome.name,
                        tiler.tiles_made(), placed.size(), tally(things, placed).c_str(), count_colors(scene), differ);
            save(o.out + "/" + samples[n].name + "_" + file + ".png", scene);
            sheets[n].push_back({scene, {biome.name, biome.note}, 0});
            if (b == 0) save(o.out + "/" + samples[n].name + "_ground.png", ground);
        }
        // the cave, in side view: three layers of tiles over the sky, the things on the terrain
        {
            const SideMaps maps = cave_maps(seed, tall);
            const std::vector<Ground> stacks[3] = {wall_grounds(), side_grounds(), platform_grounds()};
            const DetailSet side_things(View::side, tint, seed);
            Image scene = backdrop(maps.terrain.W * T, maps.terrain.H * T, biome.sky_high, biome.sky_low, 7);
            long differ = 0;
            std::vector<Placed> placed;
            for (int k = 0; k < 3; ++k) {
                const TileMap& m = k == 0 ? maps.wall : (k == 1 ? maps.terrain : maps.platform);
                Tiler tiler(stacks[k], tall, tint, seed);
                const Image layer = tiler.assemble(m);
                differ += differing_pixels(layer, tiler.render(m));
                over(scene, layer);
                if (k != 1) continue;
                placed = side_things.scatter(tiler.grounds(m), stacks[k], seed);
                side_things.draw(scene, placed);
            }
            std::printf("cave in %s: %zu things (%s), %d colours; the layers assembled vs whole: %ld pixels differ\n", biome.name, placed.size(),
                        tally(side_things, placed).c_str(), count_colors(scene), differ);
            save(o.out + "/cave_" + file + ".png", scene);
            sheets[2].push_back({scene, {biome.name, biome.note}, 0});
        }
    }
    if (!o.biome.empty()) return;
    static const char* const kTitle[3] = {"Woods in every palette: the same map and the same shapes", "A hedge maze in every palette: the maze rule (B3/S1234) lays out the walls",
                                          "A cave in every palette: trees on the hill, dripstone in the rock"};
    static const char* const kSheet[3] = {"woods", "maze", "cave"};
    for (int n = 0; n < 3; ++n) {
        SheetOptions so;
        so.columns = 3;
        so.zoom = 1;
        save(o.out + "/" + kSheet[n] + "_palettes.png", make_sheet(kTitle[n], sheets[n], so));
    }
    // The two grounds over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    for (const char* name : {"forest", "hedge"})
        for (const Staging* g : {&classic, &rich}) {
            std::vector<Ground> one(1);
            one[0].material = find_material(name);
            Tiler tiler(one, *g, Tint{0, seed}, seed);
            const TileMap m(8, 8, *g, seed);
            const Image img = tiler.assemble(m);
            if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
            swatches.push_back({img, {std::string(name) + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    SheetOptions so;
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/woods_swatches.png", make_sheet("Forest floor and hedge over 8 x 8 tiles: classic and rich", swatches, so));
}

// More built grounds, and winter: a walled town and a frozen pond, each in
// every palette; the town as it ages; every design of the floors and roofs;
// swatches of the new grounds.
void run_built(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const uint64_t seed = o.seed;
    const std::vector<ToolBiome> all = every_biome(o);
    const auto tally = [](const DetailSet& set, const std::vector<Placed>& placed) {
        std::string out;
        for (const std::string& kind : set.kinds()) {
            int n = 0;
            for (const Placed& p : placed) n += set.details()[static_cast<std::size_t>(p.detail)].kind == kind;
            if (n > 0) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + kind;
        }
        return out;
    };
    // a map dressed with its things; the ground alone in `ground`
    const auto dressed = [&](const std::vector<Ground>& stack, const TileMap& m, const Tint& tint, const char* what, const char* biome, Image* ground) {
        Tiler tiler(stack, rich, tint, seed);
        Image scene = tiler.assemble(m);
        const long differ = differing_pixels(scene, tiler.render(m));
        if (ground) *ground = scene;
        const DetailSet things(View::top, tint, seed);
        const std::vector<Placed> placed = things.scatter(tiler.grounds(m), stack, seed);
        things.draw(scene, placed);
        std::printf("%s in %s: %zu tiles, %zu things (%s), %d colours; the ground assembled vs whole: %ld pixels differ\n", what, biome, tiler.tiles_made(), placed.size(),
                    tally(things, placed).c_str(), count_colors(scene), differ);
        return scene;
    };
    struct Sample {
        const char* name;
        TileMap (*map)(uint64_t, const Staging&);
        std::vector<Ground> (*stack)();
    };
    const Sample samples[] = {{"winter", winter_map, winter_grounds}};
    std::vector<SheetItem> sheets[1];
    for (std::size_t b = 0; b < all.size(); ++b) {
        const Biome& biome = *all[b].biome;
        if (!o.biome.empty() && o.biome != biome.name) continue;
        const Tint tint{all[b].number, seed};
        std::string file = biome.name;
        std::replace(file.begin(), file.end(), ' ', '_');
        for (int n = 0; n < 1; ++n) {
            Image ground;
            const Image scene = dressed(weathered(samples[n].stack(), 1), samples[n].map(seed, rich), tint, samples[n].name, biome.name, &ground);
            save(o.out + "/" + samples[n].name + "_" + file + ".png", scene);
            sheets[n].push_back({scene, {biome.name, biome.note}, 0});
            if (b == 0) save(o.out + "/" + samples[n].name + "_ground.png", ground);
        }
    }
    if (!o.biome.empty()) return;
    static const char* const kTitle[1] = {"Winter in every palette: a pond frozen over, snow, pines and rocks under snow"};
    for (int n = 0; n < 1; ++n) {
        SheetOptions so;
        so.columns = 3;
        so.zoom = 1;
        save(o.out + "/" + samples[n].name + "_palettes.png", make_sheet(kTitle[n], sheets[n], so));
    }
    // Every design of the floors and the roofs, as laid and as old: a floor
    // in a street of cobbles, a house in the grass.
    {
        const std::vector<Ground> town = town_grounds();
        for (const char* name : {"mosaic", "glazed", "shingles"}) {
            const Material* mat = find_material(name);
            const bool roof = std::string_view(name) == "shingles";
            std::vector<SheetItem> designs;
            for (int d = 0; d < mat->designs; ++d)
                for (int level = 0; level <= 2; level += 2) {
                    std::vector<Ground> stack = {roof ? town[2] : town[3], roof ? town[7] : town[name == std::string_view("mosaic") ? 4 : 5]};
                    stack[1].design = d;
                    stack = weathered(stack, level);
                    TileMap m(roof ? 6 : 7, 5, rich, seed + static_cast<uint64_t>(d));
                    for (int j = 0; j <= m.H; ++j)
                        for (int i = 0; i <= m.W; ++i) m.at(i, j) = i >= 1 && i <= m.W - 1 && j >= 1 && j <= m.H - (roof ? 2 : 1) ? 1 : 0;
                    fit_codes(m, stack, rich);
                    Tiler tiler(stack, rich, Tint{d & 1, seed}, seed);
                    designs.push_back({tiler.assemble(m), {level ? std::string("old") : std::to_string(d) + ": " + mat->design(d), level ? "" : "as laid"}, 0});
                }
            SheetOptions so;
            so.columns = 2;
            so.zoom = 2;
            static const char* const kWhat[3] = {"Mosaic: figures drawn by a sandpile (grains dropped on the middle, or the identity of the group)",
                                                 "Glazed tiles: figures grown by parity rules (Replicator B1357/S1357; B13/S024V on four neighbours)",
                                                 "Roofs of shingles on half-timbered walls: some coloured by sums down the courses (rule 90)"};
            const int k = roof ? 2 : (std::string_view(name) == "mosaic" ? 0 : 1);
            save(o.out + "/" + name + "_designs.png", make_sheet(kWhat[k], designs, so));
        }
    }
    // The new grounds over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    for (const char* name : {"mosaic", "glazed", "shingles", "ashlar", "snow", "ice"})
        for (const Staging* g : {&classic, &rich}) {
            std::vector<Ground> one(1);
            one[0].material = find_material(name);
            Tiler tiler(one, *g, Tint{0, seed}, seed);
            const TileMap m(8, 8, *g, seed);
            const Image img = tiler.assemble(m);
            if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
            swatches.push_back({img, {std::string(name) + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    SheetOptions so;
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/built_swatches.png", make_sheet("Mosaic, glazed tiles, shingles, flags, snow and ice over 8 x 8 tiles: classic and rich", swatches, so));
}

// Surfaces of the machine age: works and a station, each in every palette and
// at three ages; the station in motion; every design; swatches.
void run_machine(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const uint64_t seed = o.seed;
    const std::vector<ToolBiome> all = every_biome(o);
    struct Sample {
        const char* name;
        TileMap (*map)(uint64_t, const Staging&);
        std::vector<Ground> (*stack)();
    };
    const Sample samples[] = {{"works", works_map, works_grounds}, {"station", station_map, station_grounds}};
    // a map with its buildings and things, at frame `frame`; the ground put together from tiles must be the ground drawn whole
    const auto dressed = [&](const Sample& s, int level, const Tint& tint, int frame, const char* what) {
        MapSpec spec;
        sample_map(s.name, seed, spec);
        set_biome(spec, tint.biome);
        spec.weather = level;
        if (o.codes > 0) spec.codes = o.codes;
        const Image scene = render_map(spec, frame);
        if (frame == 0) {
            const std::vector<Ground> stack = weathered(s.stack(), level);
            const TileMap m = tile_map(spec, 0);
            Tiler tiler(stack, staging_of(spec), Tint{tint.biome, seed}, seed);
            const long differ = differing_pixels(tiler.assemble(m, frame), tiler.render(m, frame));
            std::printf("%s in %s: %zu buildings, %d colours; the ground assembled vs whole: %ld pixels differ\n", s.name, what, spec.buildings.size(), count_colors(scene), differ);
        }
        return scene;
    };
    std::vector<SheetItem> sheets[2];
    for (std::size_t b = 0; b < all.size(); ++b) {
        const Biome& biome = *all[b].biome;
        if (!o.biome.empty() && o.biome != biome.name) continue;
        const Tint tint{all[b].number, seed};
        std::string file = biome.name;
        std::replace(file.begin(), file.end(), ' ', '_');
        for (int n = 0; n < 2; ++n) {
            const Image scene = dressed(samples[n], 1, tint, 0, biome.name);
            save(o.out + "/" + samples[n].name + "_" + file + ".png", scene);
            sheets[n].push_back({scene, {biome.name, biome.note}, 0});
        }
    }
    if (!o.biome.empty()) return;
    static const char* const kTitle[2] = {"Works in every palette: halls of brick and riveted iron with stacks, a yard of concrete, a canal with a quay",
                                          "A station in every palette: modules with lights that run, decks with loops of light (Wireworld), a pit under a grating"};
    for (int n = 0; n < 2; ++n) {
        SheetOptions so;
        so.columns = 3;
        so.zoom = 1;
        save(o.out + "/" + samples[n].name + "_palettes.png", make_sheet(kTitle[n], sheets[n], so));
    }
    // both at three ages; the station in motion
    for (int n = 0; n < 2; ++n) {
        std::vector<SheetItem> ages;
        static const char* const kAge[3] = {"new", "worn", "old"};
        for (int level = 0; level <= 2; ++level)
            ages.push_back({dressed(samples[n], level, Tint{n, seed}, 0, kAge[level]), {std::string("weather ") + std::to_string(level) + ": " + kAge[level]}, 0});
        SheetOptions so;
        so.columns = 3;
        so.zoom = 1;
        save(o.out + "/" + samples[n].name + "_weather.png", make_sheet(n == 0 ? "The works new, worn and old: rust, cracks, patina, weeds" : "The station new, worn and old: grime, scorch marks, scratches", ages, so));
    }
    for (int world = 0; world < 2; ++world) {
        std::vector<Image> frames;
        for (int f = 0; f < kDeckFrames; ++f) frames.push_back(dressed(samples[1], 0, Tint{world, seed}, f, "motion"));
        save_animation(o.out + "/station_motion_" + std::to_string(world), frames, kFrameMs / 10);
    }
    // every design, in a small map: a roof on its wall in a yard, a floor in a yard
    {
        const std::vector<Ground> works = works_grounds(), station = station_grounds();
        struct Show {
            const char* material;
            Ground ground;  // as it stands in a stack
            Ground around;
        };
        const Show shows[] = {{"tin", works[6], works[2]}, {"iron", works[5], works[2]}, {"copper", works[7], works[2]}, {"hull", station[4], station[1]}};
        std::vector<SheetItem> designs;
        for (const Show& s : shows) {
            const Material* mat = find_material(s.material);
            for (int d = 0; d < mat->designs; ++d)
                for (int level = 0; level <= 2; level += 2) {
                    std::vector<Ground> stack = {s.around, s.ground};
                    stack[1].design = d;
                    stack = weathered(stack, level);
                    TileMap m(6, 5, rich, seed + static_cast<uint64_t>(d));
                    for (int j = 0; j <= m.H; ++j)
                        for (int i = 0; i <= m.W; ++i) m.at(i, j) = i >= 1 && i <= m.W - 1 && j >= 1 && j <= m.H - 2 ? 1 : 0;
                    fit_codes(m, stack, rich);
                    Tiler tiler(stack, rich, Tint{d & 1, seed}, seed);
                    designs.push_back({tiler.assemble(m), {level ? std::string("old") : std::string(s.material) + " " + std::to_string(d) + ": " + mat->design(d), level ? "" : "new"}, 0});
                }
        }
        SheetOptions so;
        so.columns = 4;
        so.zoom = 2;
        save(o.out + "/machine_designs.png", make_sheet("Designs: sheet metal, riveted iron, copper and brass, plating and housing", designs, so));
    }
    // swatches
    std::vector<SheetItem> swatches;
    for (const char* name : {"concrete", "tread", "grating", "tin", "iron", "copper", "hull", "deck"})
        for (const Staging* g : {&classic, &rich}) {
            std::vector<Ground> one(1);
            one[0].material = find_material(name);
            Tiler tiler(one, *g, Tint{0, seed}, seed);
            const TileMap m(8, 8, *g, seed);
            const Image img = tiler.assemble(m);
            if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
            swatches.push_back({img, {std::string(name) + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    SheetOptions so;
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/machine_swatches.png", make_sheet("The surfaces of the machine age over 8 x 8 tiles: classic and rich", swatches, so));
}

// Buildings designed whole from their footprints, at the scale of the tiles:
// the town in every palette and at three ages, its smoke in motion; every
// wall and roofing of a house in each of the three shapes of its main roof;
// contact sheets of houses over many seeds and every plan at 32 and at 16
// pixels; the roofs and where they meet; halls, modules and ramparts in their
// choices, and contact sheets of them over many seeds at 32 and at 16 pixels;
// one house in the weathers and the lights of the palettes.
void run_buildings(const Options& o) {
    if (!o.architecture.empty()) return run_buildings_in(o);  // (the town in another architecture: see tilegen_architecture.cpp)
    const uint64_t seed = o.seed;
    const std::vector<ToolBiome> all = every_biome(o);
    MapSpec town;
    sample_map("town", seed, town);
    if (o.codes > 0) town.codes = o.codes;
    const auto file_of = [](std::string name) {
        std::replace(name.begin(), name.end(), ' ', '_');
        return name;
    };
    std::vector<SheetItem> palettes;
    for (const ToolBiome& tb : all) {
        const Biome& b = *tb.biome;
        if (!o.biome.empty() && o.biome != b.name) continue;
        set_biome(town, tb.number);
        town.weather = 1;
        const Image img = render_map(town, 0);
        std::printf("town in %s: %zu houses, %d colours\n", b.name, town.buildings.size(), count_colors(img));
        save(o.out + "/town_" + file_of(b.name) + ".png", img);
        palettes.push_back({img, {b.name, b.note}, 0});
    }
    if (!o.biome.empty()) return;
    SheetOptions so;
    so.columns = 3;
    so.zoom = 1;
    save(o.out + "/town_palettes.png", make_sheet("A town in every palette: houses designed whole from their footprints, streets of cobbles, a square, a canal",
                                                  palettes, so));
    // at three ages
    {
        std::vector<SheetItem> ages;
        static const char* const kAge[3] = {"new", "worn", "old"};
        town.biome = "temperate";
        for (int level = 0; level <= 2; ++level) {
            town.weather = level;
            ages.push_back({render_map(town, 0), {std::string("weather ") + std::to_string(level) + ": " + kAge[level]}, 0});
        }
        save(o.out + "/town_weather.png", make_sheet("The town new, worn and old: moss where the damp stays, gaps in the shingles, plaster fallen from the wattle",
                                                     ages, so));
    }
    // the smoke in motion, in a corner of the town
    {
        town.weather = 1;
        std::vector<Image> frames;
        for (int f = 0; f < kSmokeFrames; ++f) {
            const Image img = render_map(town, f);
            Image crop;
            crop.resize(std::min(640, img.width), std::min(448, img.height));
            for (int y = 0; y < crop.height; ++y)
                for (int x = 0; x < crop.width; ++x) crop.set(x, y, img.get(x, y));
            frames.push_back(crop);
        }
        save_animation(o.out + "/town_motion", frames, kFrameMs / 10);
    }
    // a house on a patch of grass by a street, on tiles of T pixels
    const auto alone_at = [&](const Building& house, const std::string& biome, int weather, int T) {
        MapSpec spec;
        spec.W = house.x + house.w + 1;
        spec.H = house.y + house.h + 2;
        spec.tile = T;
        spec.seed = seed;
        spec.biome = biome;
        spec.weather = weather;
        spec.details = 0;
        spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), 2)}};
        for (int j = house.y + house.h; j <= spec.H; ++j)
            for (int i = 0; i <= spec.W; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * (spec.W + 1) + i)] = 3;
        spec.buildings = {house};
        return render_map(spec, 0);
    };
    const auto alone = [&](const Building& house, const std::string& biome, int weather) { return alone_at(house, biome, weather, 32); };
    const std::vector<BuildingChoice>& choices = building_choices("house");
    const auto value = [&](const char* key, int v) {
        for (const BuildingChoice& c : choices)
            if (std::string_view(c.key) == key && v >= 0 && v < static_cast<int>(c.values.size())) return std::string(c.values[static_cast<std::size_t>(v)]);
        return std::string("?");
    };
    // what a house is made of, in a line or two
    const auto about = [&](const Building& house) {
        const Building s = settled(house, seed);
        std::string parts;
        for (const std::string& p : building_parts(house, seed)) parts += (parts.empty() ? "" : ", ") + p;
        return std::vector<std::string>{value("plan", s.plan) + ", " + value("shape", s.shape) + ", " + (s.storeys ? "two storeys" : "one storey"),
                                        value("wall", s.wall) + ", " + value("roof", s.roof) + (parts.empty() ? "" : ": " + parts)};
    };
    // every wall and roofing in each shape of the main roof: a block of one storey or two, as a house was
    for (int shape = 0; shape < 3; ++shape) {
        std::vector<SheetItem> designs;
        for (int roof = 0; roof < 4; ++roof)
            for (int wall = 0; wall < 4; ++wall) {
                Building house;
                house.x = 1, house.y = 1, house.w = 5, house.h = 6;
                house.wall = wall, house.roof = roof, house.shape = shape;
                house.storeys = (wall + roof) % 2;
                house.plan = 0, house.adds = 0;
                house.seed = seed * 131 + static_cast<uint64_t>(roof * 4 + wall) + 1;
                std::string why;
                if (!check_building(house, 20, 20, why)) house.storeys = 0;  // (a gable to the front of two storeys wants more room)
                designs.push_back({alone(house, "temperate", 0), {value("wall", wall) + ", " + value("roof", roof), house.storeys ? "two storeys" : "one storey"}, 0});
            }
        SheetOptions ds;
        ds.columns = 4;
        ds.zoom = 1;
        save(o.out + "/houses_" + value("shape", shape) + ".png",
             make_sheet("Blocks with the main roof's " + std::string(shape == 0 ? "gable along the front" : shape == 1 ? "four sides hipped" : "gable facing the front") +
                            ": every wall and roofing",
                        designs, ds));
    }
    // contact sheets: houses over many seeds and every plan, at 32 and at 16 pixels, each drawn anew for its size
    for (const int T : {32, 16}) {
        static const int kSizes[8][2] = {{5, 5}, {6, 6}, {7, 6}, {6, 7}, {8, 7}, {7, 7}, {5, 6}, {8, 6}};
        std::vector<SheetItem> items;
        int refused = 0;
        for (int plan = 0; plan < 5; ++plan)
            for (int k = 0; k < 8; ++k) {
                Building house;
                house.x = 1, house.y = 1;
                house.w = kSizes[k][0], house.h = kSizes[k][1];
                house.plan = plan;
                house.seed = seed * 1009 + static_cast<uint64_t>(plan * 61 + k) + 1;
                std::string why;
                if (!check_building(house, house.w + 2, house.h + 3, why, T)) {
                    ++refused;  // (a U wants a wider rectangle)
                    continue;
                }
                house.smoke = k % 3 == 0 ? 1 : 0;
                // (on the sheet at 16 pixels a short caption, so that the houses stand close)
                const Building s = settled(house, seed);
                items.push_back({alone_at(house, "temperate", 1, T), T == 32 ? about(house) : std::vector<std::string>{value("plan", s.plan) + ", " + value("shape", s.shape)}, 0});
            }
        SheetOptions cs;
        cs.columns = 8;
        cs.zoom = 1;
        cs.text_scale = 1;
        const std::string name = "/houses_contact_" + std::to_string(T) + ".png";
        save(o.out + name, make_sheet("Houses over many seeds, eight of each plan (block, ell, tee, you, tower), at " + std::to_string(T) + " pixels", items, cs));
        std::printf("%s: %zu houses (%d plans that do not fit their rectangles left out)\n", name.c_str() + 1, items.size(), refused);
    }
    // the details of houses, close: a window, a door, a dormer, a chimney, a ridge, a valley, a gutter, each on a house
    // that has it, at 32 pixels (four times as large) and at 16 (eight times), so that both show at one size; each house
    // drawn anew for its size
    {
        static const char* const kDetails[] = {"window", "door", "dormer", "chimney", "ridge", "valley", "gutter"};
        std::vector<SheetItem> items;
        for (const int T : {32, 16}) {
            for (int which = 0; which < 7; ++which) {
                const char* const want = kDetails[which];
                const std::string name = want;
                bool found = false;
                for (uint64_t tries = 0; tries < 400 && !found; ++tries) {
                    Building house;
                    house.x = 1, house.y = 1, house.w = 7, house.h = 7;
                    // (an ell for a valley, the rest on blocks; each on its own wall and roof first, then the others in turn, but
                    // thatch, which has no gutter)
                    static const int kWall[7] = {1, 2, 3, 2, 0, 1, 2}, kRoof[7] = {1, 2, 0, 2, 2, 1, 1};
                    house.plan = name == "valley" ? 1 : 0;
                    house.wall = (kWall[which] + static_cast<int>(tries % 4)) % 4, house.roof = (kRoof[which] + static_cast<int>((tries / 4) % 3)) % 3, house.smoke = 0;
                    house.seed = seed * 4099 + tries + 1;
                    std::string why;
                    if (!check_building(house, house.w + 2, house.h + 3, why, T)) continue;
                    for (const HouseDetail& d : house_details(house, seed, T)) {
                        if (d.name != name || found) continue;
                        found = true;
                        const Image img = alone_at(house, "temperate", 0, T);
                        const int side = T * 3 / 2;
                        const int x = std::clamp(d.x - side / 2, 0, img.width - side), y = std::clamp(d.y - side / 2, 0, img.height - side);
                        const Building s = settled(house, seed);
                        items.push_back({crop(img, x, y, side, side), {name + " (" + std::to_string(T) + " px)", value("wall", s.wall) + ", " + value("roof", s.roof)},
                                         T == 32 ? 4 : 8});
                    }
                }
                if (!found) std::printf("details: no house with a %s at %d pixels\n", want, T);
            }
        }
        SheetOptions ds;
        ds.columns = 7;
        ds.text_scale = 1;
        save(o.out + "/house_details.png", make_sheet("The details of houses at 32 pixels (x4) and at 16 (x8): a window set into its wall with its reveal, sill and head; a "
                                                      "door with its steps; a dormer; a chimney; a ridge and its cap; a valley and its lead; a gutter",
                                                      items, ds));
    }
    // the roofs: each shape, and where roofs meet (valleys where a lower roof runs into a higher one, hips), at 32
    // pixels; slate, whose courses show best, on walls of stone or timber
    {
        struct Want {
            int plan, shape, storeys, adds;
            const char* part;  // a part the house should have ("" none)
            const char* what;
        };
        static const Want kWants[] = {
            {0, 0, 0, 0, "", "a gable along the front"},
            {0, 1, 0, 0, "", "a hip: four slopes"},
            {0, 2, 0, 0, "", "a gable facing the front"},
            {1, 0, 0, 0, "", "an ell: the wing's roof runs into the main slope"},
            {2, 1, 0, 0, "", "a tee on a hip"},
            {3, 0, 0, 0, "", "a you: two wings, two valleys each"},
            {1, 2, 0, 1, "", "a gable to the front, a lower wing"},
            {0, 0, 0, 1, "wing behind", "a wing behind: its gable runs back"},
            {0, 0, 1, 1, "annex", "an annex: a lean-to under the eaves, or a gable of its own"},
            {0, 1, 0, 1, "annex", "an annex against a hip"},
            {4, 0, 0, 0, "", "a tower: a cone or a pyramid"},
            {0, 0, 0, 1, "turret", "a turret at a corner"},
            {0, 0, 0, 1, "porch", "a porch: a small gable on posts"},
            {1, 1, 1, 2, "", "an ell of two storeys, a lower wing"},
            {3, 1, 0, 2, "", "a you on a hip, with more"},
            {2, 2, 0, 1, "", "a tee before a gable to the front"},
        };
        std::vector<SheetItem> items;
        int k = 0;
        for (const Want& want : kWants) {
            Building house;
            house.x = 1, house.y = 1, house.w = 7, house.h = 7;
            house.plan = want.plan, house.shape = want.shape, house.storeys = want.storeys, house.adds = want.adds;
            house.roof = 1, house.wall = k % 2 ? 0 : 1, house.smoke = 0;
            // the first seed whose plan has the part wanted
            for (uint64_t tries = 0; tries < 200; ++tries) {
                house.seed = seed * 7919 + static_cast<uint64_t>(k) * 211 + tries + 1;
                if (std::string(want.part).empty()) break;
                const std::vector<std::string> parts = building_parts(house, seed);
                if (std::find(parts.begin(), parts.end(), std::string(want.part)) != parts.end()) break;
            }
            std::string why;
            if (!check_building(house, house.w + 2, house.h + 3, why)) {
                std::printf("roofs: %s is refused: %s\n", want.what, why.c_str());
                ++k;
                continue;
            }
            items.push_back({alone(house, "temperate", 0), {want.what, about(house)[1]}, 0});
            ++k;
        }
        SheetOptions rs;
        rs.columns = 4;
        rs.zoom = 1;
        rs.text_scale = 1;
        save(o.out + "/roofs.png", make_sheet("Roofs: gables, hips, lean-tos, cones and pyramids. Where they meet, the nearer slope is drawn: valleys and hips "
                                              "come from the geometry",
                                              items, rs));
    }
    // the walled town in four palettes
    {
        MapSpec walled;
        sample_map("walled", seed, walled);
        if (o.codes > 0) walled.codes = o.codes;
        std::vector<SheetItem> moods;
        for (const char* biome : {"temperate", "autumn", "frost", "twilight"}) {
            walled.biome = biome;
            walled.weather = 1;
            moods.push_back({render_map(walled, 0), {biome}, 0});
        }
        SheetOptions ws;
        ws.columns = 2;
        ws.zoom = 1;
        save(o.out + "/walled_palettes.png", make_sheet("A walled town in four palettes", moods, ws));
    }
    // Halls, modules and ramparts, each built as volumes on a plan grown from its seed and its rectangle: every wall, roofing
    // and shape of a hall; every wall and roof of a module; every wall, top and make of tower of a rampart; contact sheets of
    // each over many seeds at 32 and at 16 pixels, each drawn anew for its size
    {
        // a building on a patch of its ground with a street before it, on tiles of T pixels
        const auto on_ground = [&](const Building& b, const char* stack, uint8_t under, uint8_t street, const std::string& biome, int weather, int frame, int T) {
            MapSpec spec;
            spec.W = b.x + b.w + 2;
            spec.H = b.y + b.h + 2;
            spec.tile = T;
            spec.seed = seed;
            spec.biome = biome;
            spec.weather = weather;
            spec.details = 0;
            spec.layers = {{stack, std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), under)}};
            for (int j = b.y + b.h; j <= spec.H; ++j)
                for (int i = 0; i <= spec.W; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * (spec.W + 1) + i)] = street;
            spec.buildings = {b};
            return render_map(spec, frame);
        };
        const auto name_of_choice = [&](const char* kind, const char* key, int v) {
            for (const BuildingChoice& c : building_choices(kind))
                if (std::string_view(c.key) == key && v >= 0 && v < static_cast<int>(c.values.size())) return std::string(c.values[static_cast<std::size_t>(v)]);
            return std::string("?");
        };
        const auto parts_of = [&](const Building& b) {
            std::string parts;
            for (const std::string& q : building_parts(b, seed)) parts += (parts.empty() ? "" : ", ") + q;
            return parts.empty() ? std::string("no additions") : parts;
        };
        // (how each kind stands on its patch: its ground, the street before it, the world)
        struct Kind {
            const char* name;
            const char* stack;
            uint8_t under, street;
        };
        const Kind kHall{"hall", "works", 2, 3}, kModule{"module", "station", 1, 2}, kWall{"rampart", "town", 2, 3};
        std::vector<SheetItem> halls, modules, walls;
        for (int shape = 0; shape < 4; ++shape)
            for (int wall = 0; wall < 2; ++wall)
                for (int roof = 0; roof < 3; roof += (shape % 2 ? 2 : 1)) {
                    Building b;
                    b.kind = "hall", b.x = 1, b.y = 1, b.w = 8, b.h = 8, b.wall = wall, b.roof = roof, b.shape = shape, b.smoke = 1;
                    b.seed = seed * 37 + static_cast<uint64_t>(shape * 6 + wall * 3 + roof) + 1;
                    halls.push_back({on_ground(b, kHall.stack, kHall.under, kHall.street, "temperate", roof == 0 ? 1 : 0, 0, 32),
                                     {name_of_choice("hall", "shape", shape) + ": " + name_of_choice("hall", "wall", wall) + ", " + name_of_choice("hall", "roof", roof), parts_of(b)},
                                     0});
                }
        for (int wall = 0; wall < 2; ++wall)
            for (int shape = 0; shape < 2; ++shape)
                for (int storeys = 0; storeys < 2; ++storeys) {
                    Building b;
                    b.kind = "module", b.x = 1, b.y = 1, b.w = 7, b.h = 6, b.wall = wall, b.shape = shape, b.paint = (wall * 2 + shape + storeys) % 4, b.storeys = storeys;
                    b.seed = seed * 41 + static_cast<uint64_t>(wall * 4 + shape * 2 + storeys) + 1;
                    modules.push_back({on_ground(b, kModule.stack, kModule.under, kModule.street, wall ? "twilight" : "temperate", 0, 2, 32),
                                       {name_of_choice("module", "wall", wall) + ", " + name_of_choice("module", "shape", shape) + ", " + (storeys ? "two storeys" : "one storey"),
                                        parts_of(b)},
                                       0});
                }
        for (int wall = 0; wall < 2; ++wall)
            for (int roof = 0; roof < 2; ++roof)
                for (int shape = 0; shape < 2; ++shape) {
                    Building b;
                    b.kind = "rampart", b.x = 1, b.y = 1, b.w = 16, b.h = 16, b.wall = wall, b.roof = roof, b.shape = shape, b.storeys = (wall + shape) % 2;
                    b.seed = seed * 43 + static_cast<uint64_t>(wall * 4 + roof * 2 + shape) + 1;
                    walls.push_back({on_ground(b, kWall.stack, kWall.under, kWall.street, roof ? "frost" : "temperate", 1, 0, 32),
                                     {name_of_choice("rampart", "wall", wall) + ", " + name_of_choice("rampart", "roof", roof) + ", " + name_of_choice("rampart", "shape", shape),
                                      parts_of(b)},
                                     0});
                }
        SheetOptions ks;
        ks.columns = 4;
        ks.zoom = 1;
        ks.text_scale = 1;
        save(o.out + "/halls.png", make_sheet("Halls: a gable, a lantern, a sawtooth of north lights or a gable to the street; brick or iron; tin, copper or slate; additions "
                                              "from the seed",
                                              halls, ks));
        save(o.out + "/modules.png", make_sheet("Modules: plating or housing, vents or solar cells, one storey or two; additions from the seed", modules, ks));
        save(o.out + "/ramparts.png", make_sheet("Ramparts: stone or brick; towers open or roofed, square or round; gatehouse and wall towers from the seed", walls, ks));
        // contact sheets: each kind over many seeds and sizes, at 32 and at 16 pixels, each drawn anew for its size
        for (const int T : {32, 16}) {
            const struct {
                const Kind& kind;
                int count, columns;
                int sizes[4][2];
            } kSheets[] = {{kHall, 24, 6, {{6, 7}, {8, 8}, {7, 7}, {9, 8}}}, {kModule, 24, 6, {{5, 5}, {7, 6}, {4, 5}, {6, 6}}}, {kWall, 8, 4, {{14, 15}, {18, 17}, {16, 16}, {22, 18}}}};
            for (const auto& sh : kSheets) {
                std::vector<SheetItem> items;
                for (int k = 0; k < sh.count; ++k) {
                    Building b;
                    b.kind = sh.kind.name, b.x = 1, b.y = 1, b.w = sh.sizes[k % 4][0], b.h = sh.sizes[k % 4][1];
                    b.seed = seed * 7717 + static_cast<uint64_t>(k) * 104729 + 1;
                    if (std::string(sh.kind.name) == "hall") b.smoke = k % 3 == 0 ? 1 : 0;
                    std::string why;
                    if (!check_building(b, b.x + b.w + 2, b.y + b.h + 2, why, T)) continue;
                    const Building st = settled(b, seed);
                    const std::string what = std::string(sh.kind.name) == "hall" ? name_of_choice("hall", "shape", st.shape)
                                             : std::string(sh.kind.name) == "module" ? name_of_choice("module", "shape", st.shape)
                                                                                     : name_of_choice("rampart", "shape", st.shape) + ", " + name_of_choice("rampart", "roof", st.roof);
                    items.push_back({on_ground(b, sh.kind.stack, sh.kind.under, sh.kind.street, k % 5 == 4 ? "autumn" : "temperate", k % 3, 0, T),
                                     T == 32 ? std::vector<std::string>{what, parts_of(b)} : std::vector<std::string>{what}, 0});
                }
                SheetOptions cs;
                cs.columns = sh.columns;
                cs.zoom = 1;
                cs.text_scale = 1;
                const std::string name = std::string("/") + sh.kind.name + "s_contact_" + std::to_string(T) + ".png";
                save(o.out + name, make_sheet(std::string(sh.kind.name == std::string("hall") ? "Halls" : (sh.kind.name == std::string("module") ? "Modules" : "Ramparts")) +
                                                  " over many seeds and sizes, at " + std::to_string(T) + " pixels",
                                              items, cs));
                std::printf("%s: %zu\n", name.c_str() + 1, items.size());
            }
        }
    }
    // one house as new, worn and old, and in the lights of the palettes
    {
        std::vector<SheetItem> moods;
        Building house;
        house.x = 1, house.y = 1, house.w = 6, house.h = 6;
        house.wall = 0, house.roof = 0, house.shape = 0, house.storeys = 1, house.smoke = 1;
        house.seed = seed * 7 + 3;
        static const char* const kAge[3] = {"new", "worn", "old"};
        for (int level = 0; level <= 2; ++level) moods.push_back({alone(house, "temperate", level), {kAge[level]}, 0});
        for (const char* biome : {"autumn", "frost", "twilight"}) moods.push_back({alone(house, biome, 1), {biome}, 0});
        SheetOptions ms;
        ms.columns = 3;
        ms.zoom = 2;
        save(o.out + "/house_moods.png", make_sheet("A house new, worn and old; in autumn, in frost (snow on the roof), at dusk (lit windows)", moods, ms));
    }
}

// The first look prototype, kept as the baseline that later rounds are compared with.
void run_legacy(const Options& o) {
    static const int kShow[] = {kGrass, kDirt, kSand, kWater, kCobble, kPlanks, kSoil, kDeep, kRock, kBrick, kWood, kBgWall};
    const std::string& out = o.out;
    for (int seed = 1; seed <= 2; ++seed)
        for (int T : {16, 32}) {
            Ctx c;
            c.T = T;
            c.S = T / 16;
            c.band = 2 * c.S;
            c.seed = static_cast<uint64_t>(seed);
            c.biome = seed - 1;
            const Palette pal = make_palette(c);
            // every material as a 4 x 4-tile swatch with mixed variants
            double worst = 0;
            for (int m : kShow) {
                save(out + "/sw_" + mat_name(m) + "_s" + std::to_string(seed) + "_T" + std::to_string(T) + ".png",
                     swatch(c, pal, m, 4, -1, 0));
                for (int v = 0; v < kVariants; ++v) worst = std::max(worst, orphan_share(kFillFn[m](c, v, 0)));
            }
            std::printf("fills seed %d T %d: largest share of isolated pixels in a tile %.1f%%\n", seed, T, 100 * worst);
        }
    // raw corner sets (seed 1)
    {
        TileSet ts;
        ts.pal = make_palette(ts.c);
        ts.stack = top_stack();
        save(out + "/set_grass_dirt.png", corner_sheet(ts, 2, 3, 0));
        save(out + "/set_sand_water.png", corner_sheet(ts, 0, 1, 0));
        save(out + "/set_cobble_grass.png", corner_sheet(ts, 3, 4, 0));
        TileSet sd;
        sd.c.side = true;
        sd.pal = make_palette(sd.c);
        sd.stack = side_stack();
        save(out + "/set_soil_air.png", corner_sheet(sd, 0, 1, sd.pal.sky));
        save(out + "/set_brick_air.png", corner_sheet(sd, 0, 4, sd.pal.sky));
        TileSet pl;
        pl.c.side = true;
        pl.pal = make_palette(pl.c);
        pl.stack = plat_stack();
        save(out + "/set_platform.png", corner_sheet(pl, 0, 1, pl.pal.sky));
    }
    for (int seed = 1; seed <= 2; ++seed) {
        // top-down scene, assembled from tiles
        {
            TileSet ts;
            ts.c.seed = static_cast<uint64_t>(seed);
            ts.c.biome = seed - 1;
            ts.pal = make_palette(ts.c);
            ts.stack = top_stack();
            const Scene sc = top_scene(ts.c.seed);
            for (int frame = 0; frame < 2; ++frame) {
                const Image a = assemble(ts, sc, frame);
                const Image b = render_whole(ts, sc, frame);
                std::printf("top seed %d frame %d: %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", seed, frame,
                            ts.tiles.size(), count_colors(a), differing_pixels(a, b));
                save(out + "/top_s" + std::to_string(seed) + "_f" + std::to_string(frame) + ".png", a);
            }
        }
        // side-view scene: sky, background wall, terrain, platforms
        {
            Ctx c;
            c.seed = static_cast<uint64_t>(seed);
            c.biome = seed - 1;
            c.side = true;
            const Palette pal = make_palette(c);
            TileSet main, bg, plat;
            for (TileSet* t : {&main, &bg, &plat}) {
                t->c = c;
                t->pal = pal;
            }
            main.stack = side_stack();
            bg.stack = bg_stack();
            plat.stack = plat_stack();
            const SideScene sc = side_scene(c.seed);
            Image img;
            img.resize(sc.main.W * c.T, sc.main.H * c.T);
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) img.set(x, y, pal.sky);
            long diff = 0;
            const Scene* maps[3] = {&sc.bg, &sc.main, &sc.plat};
            TileSet* sets[3] = {&bg, &main, &plat};
            for (int k = 0; k < 3; ++k) {
                const Image a = assemble(*sets[k], *maps[k], 0);
                diff += differing_pixels(a, render_whole(*sets[k], *maps[k], 0));
                over(img, a);
            }
            std::printf("side seed %d: %zu + %zu + %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", seed,
                        main.tiles.size(), bg.tiles.size(), plat.tiles.size(), count_colors(img), diff);
            save(out + "/side_s" + std::to_string(seed) + ".png", img);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    const Options o = parse(argc, argv);
    if (o.command == "top") run_top(o);
    else if (o.command == "side") run_side(o);
    else if (o.command == "more") run_more(o);
    else if (o.command == "dress") run_dress(o);
    else if (o.command == "palettes") run_palettes(o);
    else if (o.command == "woods") run_woods(o);
    else if (o.command == "built") run_built(o);
    else if (o.command == "machine") run_machine(o);
    else if (o.command == "buildings") run_buildings(o);
    else if (o.command == "set") run_set(o);
    else if (o.command == "bake") run_bake(o);
    else if (o.command == "gallery") run_gallery(o);
    else if (o.command == "archetypes") run_archetypes(o);
    else if (o.command == "flora") run_flora(o);
    else if (o.command == "architecture") run_architecture(o);
    else if (o.command == "lines") run_lines(o);
    else if (o.command == "objects") run_objects(o);
    else if (o.command == "craft") run_craft(o);
    else if (o.command == "lab") run_lab(o);
    else if (o.command == "hero") run_hero(o);
    else if (o.command == "legacy") run_legacy(o);
    else die("unknown command " + o.command);
    return 0;
}
