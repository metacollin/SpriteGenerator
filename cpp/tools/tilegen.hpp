// tilegen: what its source files share.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/sheets.hpp"

namespace tilegen_tool {

struct Options {
    std::string command;
    std::string out = "tiles_out";
    uint64_t seed = 1;
    bool seed_given = false;
    int64_t style = -1;       // set and bake: 0 classic, k >= 1 the style of seed k; -1: not given (the seed's)
    spritegen::tiles::StyleMix mix;  // set and bake: a style mixed by hand (`--style "mix lush:0.6 tidy:0.4"`)
    std::vector<std::string> archetypes;  // files of records (--archetypes FILE, any number of times)
    spritegen::tiles::Records records;    // what they hold, together
    std::string print;        // archetypes --print NAME: a record to print; "*": the built-in file
    std::string check;        // archetypes --check FILE
    spritegen::tiles::Freedom freedom;  // set and bake: the loose mode (--freedom 0.5, --freedom "0.25 0.75")
    bool freedom_given = false;
    bool freedom_sheet = false;  // archetypes --freedom: the sheets of the loose mode
    uint64_t generate_from = 0, generate_to = 0;  // archetypes --generate A-B: the generated biomes of seeds A to B; 0 to 0: none
    int threads = 0;          // archetypes, gallery: threads that draw pieces at once; 0: as many as the machine has
    int codes = 0;      // 0: as the command has it
    std::string biome;  // empty: not given
    // set and bake
    std::string name;         // the files' base name; empty: made from the other options
    std::string stack;        // set
    std::string lines;        // set: a kind of line (instead of a stack)
    std::string design;       // set --lines: the line's design; empty: the first
    std::string pairs = "all";
    int variants = 1;
    int span = 0;             // 0: chosen by the size of the sheet
    int weather = -1;         // -1: not given
    std::string scene;        // bake: a sample map
    std::string map;          // bake: a map as a text file
    double details = -1;      // -1: not given
    int tile = 0;             // set and bake: pixels to a tile (16, 24, 32); 0: not given
    // bake: the craft of the things of a scene or a map (--craft NAME); empty: not given
    std::string craft;
    std::string architecture; // bake, buildings and architecture: an architecture by name (see architecture.hpp); empty: not given
    // flora: --parts, the sheet of every part kind at every place, every body, foot, mark and colour; --lean R T H O G
    // P PULL, the leanings of the plants --generate draws (see leanings.hpp)
    bool parts_sheet = false;
    bool lean_given = false;
    spritegen::tiles::Leanings lean;
    // craft: a sheet of its own (--parts, --kinds, --yards, --themes); empty: none. Its --generate leans as
    // flora's does, by --lean (above)
    std::string craft_sheet;
};

// A biome the tool draws: its number (see register_biome) and what it is.
struct ToolBiome {
    int number = 0;
    const spritegen::tiles::Biome* biome = nullptr;
};
// The built-in biomes, then those of the files given with --archetypes, in
// their order.
std::vector<ToolBiome> every_biome(const Options& o);
// The number of a biome by name: built-in, or of the files given (then
// registered); -1 if there is none.
int biome_number(const Options& o, const std::string& name);
// What the tool's options say of the style, for a Tint: a mix (registered),
// or the number given.
int64_t style_value(const Options& o);
// The tint that the options give a biome by name (see biome_number), with the
// seed, the style and the freedom given (as tint_of gives a map's).
spritegen::tiles::Tint tool_tint(const Options& o, const std::string& biome);
// For the names of files: "_classic", "_style12", "_mix-lush0.6-tidy0.4";
// nothing if no style was given.
std::string style_suffix(const Options& o);
// Sets a map's biome by its number; one that is not built in goes into the
// map's records, so that the map draws it (a biome of the generator is named,
// generated-N, and needs no record).
void set_biome(spritegen::tiles::MapSpec& spec, int number);
// Runs work(0) to work(n - 1) on `threads` threads at once (0: as many as the
// machine has). Each must write only what is its own, so that what comes out
// is the same whatever the number of threads.
void parallel_for(int n, int threads, const std::function<void(int)>& work);

// A mistake in the command line: says so, prints the usage, and ends with status 2.
[[noreturn]] void die(const std::string& msg);
// Something that went wrong while working: says so and ends with status 1.
[[noreturn]] void fail(const std::string& msg);

void save(const std::string& path, const spritegen::Image& img);
void save_text(const std::string& path, const std::string& text);
// Writes frames as an animated PNG (exact colours) and as a GIF. A GIF holds
// 255 colours: of more it keeps the commonest, and every other pixel gets
// the nearest of them. Returns how many colours the GIF had to do without.
int save_animation(const std::string& base, const std::vector<spritegen::Image>& frames, int centiseconds);
// A backdrop to put tiles over: bands of colour from `top` down to `bottom`.
spritegen::Image backdrop(int w, int h, uint32_t top, uint32_t bottom, int bands);
spritegen::Image crop(const spritegen::Image& src, int x, int y, int w, int h);

// tilegen_export.cpp
void run_set(const Options& o);
void run_bake(const Options& o);
void run_gallery(const Options& o);
// tilegen_lines.cpp
void run_line_set(const Options& o);
void run_lines(const Options& o);
// tilegen_objects.cpp
void run_objects(const Options& o);
// tilegen_archetypes.cpp
void run_archetypes(const Options& o);
// tilegen_flora.cpp: plants as records
void run_flora(const Options& o);
// Eight individuals of every plant given, top-down and from the side, at 32 pixels and at 16 shown twice as large.
spritegen::Image flora_sheet(const std::vector<spritegen::tiles::PlantRecord>& plants, const spritegen::tiles::Tint& tint, uint64_t seed, const std::string& title);
// The plants given on a page of `columns`: three individuals each at 32 pixels and at 16 shown twice as large, name and note.
spritegen::Image flora_page(const std::vector<spritegen::tiles::PlantRecord>& plants, const spritegen::tiles::Tint& tint, uint64_t seed, int columns, const std::string& title);
// The generated plants of the seeds `from` to `to`: three individuals each at 32 pixels and at 16, name and note.
spritegen::Image flora_generated_sheet(uint64_t from, uint64_t to, const spritegen::tiles::Tint& tint, uint64_t seed, int columns, int threads, const std::string& title);
// A piece of a sample map (tiles x, y, w, h) in a biome of the records given, in the classic style.
spritegen::Image flora_place(const spritegen::tiles::Records& records, const std::string& biome, const char* map, uint64_t seed, int tile, int x, int y, int w, int h);
// tilegen_craft.cpp: things as records, and crafts; and the sheets of them that the gallery keeps
void run_craft(const Options& o);
spritegen::Image craft_things_sheet(const Options& o, bool all);
spritegen::Image crafts_sheet(const Options& o, bool page);
spritegen::Image craft_generated_sheet(const Options& o, uint64_t from, uint64_t to, bool page);
spritegen::Image craft_town_sheet(const Options& o, const std::vector<std::string>& crafts, bool both);
spritegen::Image craft_village_sheet(const Options& o, const std::vector<std::string>& crafts, bool both);
spritegen::Image craft_parts_sheet(const Options& o, bool page);
spritegen::Image craft_kinds_sheet(const Options& o, const std::vector<std::string>& crafts);
spritegen::Image craft_yard_sheet(const Options& o, const char* scene, const std::vector<std::string>& crafts, bool both);
spritegen::Image craft_themes_sheet(const Options& o);
void craft_gallery(const Options& o);
// tilegen_architecture.cpp
void run_architecture(const Options& o);
void run_buildings_in(const Options& o);      // buildings --architecture NAME
void architecture_gallery(const Options& o);  // the gallery's pictures of architectures
// The sheet of every part kind at every place, every body, foot and mark, and every colour (flora_parts.png).
spritegen::Image flora_parts_sheet(const spritegen::tiles::Tint& tint, uint64_t seed, int threads);
// Plants of themes: for each of four sets of leanings far apart, eight species at 32 pixels (flora_themes.png); and a
// piece of the woods in a biome that grows six species of one theme beside one that grows six without leanings
// (theme_woods.png).
spritegen::Image flora_themes_sheet(const spritegen::tiles::Tint& tint, uint64_t seed, int threads);
spritegen::Image flora_theme_woods(uint64_t seed, int threads);
// A small map of a line on its ground, and the line drawn whole over it, for
// tiles of `tile` pixels: what the pictures of lines show it on.
spritegen::Image line_scene(const std::string& kind, int design, const spritegen::tiles::Tint& tint, int weather, int tile, uint64_t seed, int frame = 0);

}  // namespace tilegen_tool
