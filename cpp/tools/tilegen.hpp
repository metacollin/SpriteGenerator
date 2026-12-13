// tilegen: what its source files share.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/materials.hpp"

namespace tilegen_tool {

struct Options {
    std::string command;
    std::string out = "tiles_out";
    uint64_t seed = 1;
    bool seed_given = false;
    int64_t style = -1;       // set and bake: 0 classic, k >= 1 the style of seed k; -1: not given (the seed's)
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
};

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
// A small map of a line on its ground, and the line drawn whole over it, for
// tiles of `tile` pixels: what the pictures of lines show it on (in the first
// view, with the ground in full, to compare).
spritegen::Image line_scene(const std::string& kind, int design, const spritegen::tiles::Tint& tint, int weather, int tile, uint64_t seed, int frame = 0,
                            bool first_view = false);

}  // namespace tilegen_tool
