// Tile sheets and baked maps (sheets.hpp):
//  * sheets_sets: the layout of a static set and its formula; a classic and a rich sheet put together into maps; the Tiled tileset and the JSON
//  * sheets_text: maps as text: the samples read back as they were written; what a map says; errors name their line
//  * sheets_bake: baked maps rebuilt from their sheets and tables are the maps the tiler draws, things and all; their JSON and Tiled files
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

bool same(const Image& a, const Image& b) { return a.width == b.width && a.height == b.height && a.rgba == b.rgba; }

// The cell `cell` of a sheet with `columns` cells in a row.
Image cell_of(const Image& sheet, int columns, int cell, int T) {
    Image out;
    out.resize(T, T);
    for (int y = 0; y < T; ++y)
        std::memcpy(out.pixel(0, y), sheet.pixel((cell % columns) * T, (cell / columns) * T + y), static_cast<std::size_t>(T) * 4);
    return out;
}

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        out.push_back(text.substr(pos, end - pos));
        pos = end + 1;
    }
    return out;
}

long count_of(const std::string& text, const std::string& what) {
    long n = 0;
    for (std::size_t pos = text.find(what); pos != std::string::npos; pos = text.find(what, pos + what.size())) ++n;
    return n;
}

bool has(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

// The whole numbers in a piece of text, in order.
std::vector<int> numbers_in(const std::string& text) {
    std::vector<int> out;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] < '0' || text[i] > '9') {
            ++i;
            continue;
        }
        const bool minus = i > 0 && text[i - 1] == '-';
        int v = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') v = v * 10 + (text[i++] - '0');
        out.push_back(minus ? -v : v);
    }
    return out;
}

// The animations of a Tiled tileset: for every tile that has one, its frames.
std::vector<std::pair<int, std::vector<int>>> animations_in(const std::string& tsx) {
    std::vector<std::pair<int, std::vector<int>>> out;
    for (const std::string& line : lines_of(tsx)) {
        int id = 0, ms = 0;
        if (std::sscanf(line.c_str(), " <tile id=\"%d\">", &id) == 1) out.push_back({id, {}});
        else if (std::sscanf(line.c_str(), " <frame tileid=\"%d\" duration=\"%d\"/>", &id, &ms) == 2 && !out.empty() && ms == kFrameMs) out.back().second.push_back(id);
    }
    return out;
}

// A map of random patches of the given grounds.
void fill_random(TileMap& m, const std::vector<int>& grounds, uint64_t seed) {
    FeatureRng r(seed, salt("sheets_test_map"));
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) m.at(i, j) = static_cast<uint8_t>(grounds[static_cast<std::size_t>(r.below(static_cast<uint32_t>(grounds.size())))]);
}

// The map as a game puts it together from a static set.
Image from_set(const StaticSet& set, const Image& sheet, const TileMap& m, int frame, int& missing) {
    const int T = set.tile_size();
    Image img;
    img.resize(m.W * T, m.H * T);
    for (int j = 0; j < m.H; ++j)
        for (int i = 0; i < m.W; ++i) {
            const int c = set.cell(tile_id(m, i, j), frame);
            if (c < 0) {
                ++missing;
                continue;
            }
            blit(img, cell_of(sheet, set.columns(), c, T), i * T, j * T);
        }
    return img;
}

}  // namespace

TEST_SUITE(sheets_sets) {
    // The stacks by name.
    for (const StackInfo& info : stacks()) {
        const std::vector<Ground> stack = stack_of(info.name);
        CHECK(stack.size() >= 2, "stack %s has %zu grounds", info.name, stack.size());
        if (stack.empty()) continue;
        CHECK(stack[0].air == (info.view == View::side), "stack %s: its view and its lowest ground do not agree", info.name);
        for (const Ground& ground : stack) CHECK(has(info.note, name_of(ground)), "stack %s: its note does not name %s", info.name, name_of(ground));
    }
    CHECK(stacks().size() == 12 && !stack_of("woods").empty() && !stack_of("town").empty() && !stack_of("winter").empty() && !stack_of("works").empty() &&
              !stack_of("station").empty(),
          "there are %zu stacks", stacks().size());
    // (a name stands for the stack that the engine makes under it: the same grounds, as high)
    const std::pair<const char*, std::vector<Ground> (*)()> made[] = {{"top", top_grounds},     {"raised", raised_grounds}, {"village", village_grounds}, {"badlands", badlands_grounds},
                                                                      {"woods", woods_grounds}, {"town", town_grounds},     {"winter", winter_grounds},   {"works", works_grounds},
                                                                      {"station", station_grounds}, {"side", side_grounds}, {"wall", wall_grounds},       {"platform", platform_grounds}};
    for (const auto& [name, make] : made) {
        const std::vector<Ground> named = stack_of(name), direct = make();
        bool same = named.size() == direct.size();
        for (std::size_t k = 0; same && k < named.size(); ++k)
            same = named[k].material == direct[k].material && named[k].raised == direct[k].raised && std::string_view(name_of(named[k])) == name_of(direct[k]);
        CHECK(same, "the stack named %s is another than the one the engine makes", name);
    }
    CHECK(stack_of("nowhere").empty(), "a stack that there is not has grounds");

    const std::vector<Ground> stack = top_grounds();
    const int kWater = 1, kSand = 2, kDirt = 3, kGrass = 4, kCobble = 5;

    // ---- a classic set: three pairs, two variants
    Staging classic;
    classic.codes = 1;
    Tiler tiler(stack, classic, Tint{0, 5}, 5);
    SetOptions so;
    so.pairs = {{kWater, kGrass}, {kCobble, kGrass}, {kDirt, kGrass}, {kGrass, kWater}, {9, 2}, {3, 3}};  // one twice, two that are none
    so.variants = 2;
    const StaticSet set(tiler, stack, so);
    const int T = set.tile_size();
    CHECK(set.blocks().size() == 6, "three pairs in two variants are %zu blocks", set.blocks().size());
    CHECK(set.units() == 20 && set.rows() == 20 && set.columns() == 16, "the set has %d units in %d rows of %d", set.units(), set.rows(), set.columns());
    CHECK(set.frames() == kWaterFrames && set.codes() == 1 && set.variants() == 2, "frames %d, codes %d, variants %d", set.frames(), set.codes(), set.variants());
    if (set.blocks().size() == 6) {
        static const int kExpect[6][5] = {{1, 4, 0, 0, 8}, {4, 5, 0, 8, 1}, {3, 4, 0, 9, 1}, {1, 4, 1, 10, 8}, {4, 5, 1, 18, 1}, {3, 4, 1, 19, 1}};
        for (int k = 0; k < 6; ++k) {
            const SetBlock& b = set.blocks()[static_cast<std::size_t>(k)];
            CHECK(b.low == kExpect[k][0] && b.high == kExpect[k][1] && b.variant == kExpect[k][2] && b.unit == kExpect[k][3] && b.frames == kExpect[k][4],
                  "block %d is %d/%d variant %d at unit %d with %d frames", k, b.low, b.high, b.variant, b.unit, b.frames);
        }
    }
    // the tile numbers: NE + 2 SE + 4 SW + 8 NW
    {
        static const int kCorner[4] = {8, 1, 4, 2};  // NW, NE, SW, SE
        for (int number = 0; number < 16; ++number) {
            TileId id;
            for (int c = 0; c < 4; ++c) id.ground[c] = static_cast<uint8_t>((number & kCorner[c]) ? kGrass : kWater);
            CHECK(set.cell(id) == number, "water and grass, tile %d is in cell %d", number, set.cell(id));
            CHECK(set.cell(id, 3) == 3 * 16 + number && set.cell(id, 3 + kWaterFrames) == set.cell(id, 3) && set.cell(id, -5) == set.cell(id, 3),
                  "water and grass, tile %d in frame 3 is in cell %d", number, set.cell(id, 3));
            id.variant = 1;
            CHECK(set.cell(id) == 10 * 16 + number, "water and grass in the second variant, tile %d is in cell %d", number, set.cell(id));
            id.variant = 3;
            CHECK(set.cell(id) == 10 * 16 + number, "variants do not count modulo those of the set");
        }
        TileId three;
        three.ground[0] = kWater, three.ground[1] = kGrass, three.ground[2] = kCobble, three.ground[3] = kGrass;
        CHECK(set.cell(three) == -1, "the set has a tile of three grounds");
        TileId none;
        none.ground[0] = kSand, none.ground[1] = kDirt, none.ground[2] = kDirt, none.ground[3] = kDirt;
        CHECK(set.cell(none) == -1, "the set has a tile of a pair it has no block for");
        TileId sand;
        for (uint8_t& t : sand.ground) t = kSand;
        CHECK(set.cell(sand) == -1, "the set has a tile of a ground it has no block for");
        TileId coded;
        coded.code[2] = 1;
        for (uint8_t& t : coded.ground) t = kGrass;
        CHECK(set.cell(coded) == -1, "a classic set has a tile with a code");
        CHECK(set.at(-1).block == -1 && set.at(set.rows() * set.columns()).block == -1, "cells beyond the sheet are not empty");
    }
    // every cell: what it shows, and that the formula leads back to it
    const Image sheet = set.sheet();
    CHECK(sheet.width == 16 * T && sheet.height == 20 * T, "the sheet is %d x %d", sheet.width, sheet.height);
    int wrong_cell = 0, wrong_picture = 0, moving = 0;
    for (int cell = 0; cell < set.rows() * set.columns(); ++cell) {
        const SetCell c = set.at(cell);
        if (c.block < 0) {
            ++wrong_cell;
            continue;
        }
        const bool pure = c.id.ground[0] == c.id.ground[1] && c.id.ground[0] == c.id.ground[2] && c.id.ground[0] == c.id.ground[3];
        const int back = set.cell(c.id, c.frame);
        const SetCell again = set.at(back);
        if (!(again.id == c.id) || (!pure && back != cell) || (frames_of(stack, c.id) > 1 && again.frame != c.frame)) ++wrong_cell;
        if (!same(cell_of(sheet, set.columns(), cell, T), tiler.tile(c.id, c.frame))) ++wrong_picture;
        moving += c.frame == 0 && frames_of(stack, c.id) > 1;
    }
    CHECK(wrong_cell == 0, "%d cells are not where the formula says", wrong_cell);
    CHECK(wrong_picture == 0, "%d cells do not show the tiler's tile", wrong_picture);
    CHECK(moving == 2 * 15, "%d tiles of the set move", moving);  // all of water and grass but the tile of grass alone
    // maps of two grounds, put together from the sheet
    for (const std::vector<int>& grounds : {std::vector<int>{kWater, kGrass}, std::vector<int>{kGrass, kCobble}, std::vector<int>{kDirt, kGrass}}) {
        TileMap m(6, 5, classic, 11);
        fill_random(m, grounds, 11 + static_cast<uint64_t>(grounds[0]));
        for (uint8_t& v : m.codes.variant) v %= 2;  // the variants the set has
        for (const int frame : {0, 5}) {
            int missing = 0;
            const Image got = from_set(set, sheet, m, frame, missing);
            CHECK(missing == 0, "grounds %d and %d: the set lacks %d tiles of the map", grounds[0], grounds[1], missing);
            CHECK(same(got, tiler.render(m, frame)), "grounds %d and %d, frame %d: the map from the classic sheet is not the map the tiler draws", grounds[0],
                  grounds[1], frame);
        }
    }

    // ---- the Tiled tileset of the classic set
    {
        SetInfo info;
        info.image = "set_top.png";
        info.stack = "top";
        info.biome = "temperate";
        info.seed = 5;
        const std::string tsx = set_tsx(set, sheet, info);
        CHECK(has(tsx, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<tileset version=\"1.5\" name=\"set_top\" tilewidth=\"32\" tileheight=\"32\" tilecount=\"320\" columns=\"16\">"),
              "the tileset does not begin as it should");
        CHECK(has(tsx, " <image source=\"set_top.png\" width=\"512\" height=\"640\"/>"), "the tileset does not name its picture");
        CHECK(has(tsx, "<wangset name=\"grounds\" type=\"corner\" tile=\"-1\">") && has(tsx, "</wangset>\n </wangsets>\n</tileset>\n"), "the terrain set is not there");
        CHECK(count_of(tsx, "<wangcolor ") == static_cast<long>(stack.size()), "%ld colours for %zu grounds", count_of(tsx, "<wangcolor "), stack.size());
        CHECK(has(tsx, "<wangcolor name=\"grass\" color=\"#") && has(tsx, "<wangcolor name=\"sand\" color=\"#808080\" tile=\"-1\""), "the colours are not named after the grounds");
        int tiles = 0, wrong = 0;
        for (const std::string& line : lines_of(tsx)) {
            int id = 0, ne = 0, se = 0, sw = 0, nw = 0;
            if (std::sscanf(line.c_str(), " <wangtile tileid=\"%d\" wangid=\"0,%d,0,%d,0,%d,0,%d\"/>", &id, &ne, &se, &sw, &nw) != 5) continue;
            ++tiles;
            const SetCell c = set.at(id);
            wrong += c.block < 0 || c.frame != 0 || c.id.ground[0] != nw - 1 || c.id.ground[1] != ne - 1 || c.id.ground[2] != sw - 1 || c.id.ground[3] != se - 1;
        }
        CHECK(tiles == 6 * 16 && wrong == 0, "%d tiles have their corners named, %d of them wrongly", tiles, wrong);
        const auto animations = animations_in(tsx);
        CHECK(static_cast<int>(animations.size()) == moving, "%zu tiles are animated, %d move", animations.size(), moving);
        int bad_frames = 0;
        for (const auto& [id, frames] : animations) {
            const SetCell c = set.at(id);
            if (c.block < 0 || static_cast<int>(frames.size()) != kWaterFrames || frames[0] != id) {
                ++bad_frames;
                continue;
            }
            for (int f = 0; f < kWaterFrames; ++f) bad_frames += !same(cell_of(sheet, set.columns(), frames[static_cast<std::size_t>(f)], T), tiler.tile(c.id, f));
        }
        CHECK(bad_frames == 0, "%d frames of the animations are not the tiler's", bad_frames);
        // the JSON
        const std::string json = set_json(set, info);
        for (const char* part : {"\"kind\": \"set\"", "\"image\": \"set_top.png\"", "\"tile\": 32", "\"columns\": 16", "\"rows\": 20", "\"span\": 1", "\"units\": 20",
                                 "\"codes\": 1", "\"variants\": 2", "\"frames\": 8", "\"frame_ms\": 120", "\"stack\": \"top\"", "\"biome\": \"temperate\"", "\"seed\": 5",
                                 "\"grounds\": [\"deep water\", \"water\", \"sand\", \"dirt\", \"grass\", \"cobble\", \"planks\"]", "\"ground_frames\": [8, 8, 1, 1, 1, 1, 1]",
                                 "{\"low\": 1, \"high\": 4, \"variant\": 0, \"unit\": 0, \"frames\": 8}", "{\"low\": 3, \"high\": 4, \"variant\": 1, \"unit\": 19, \"frames\": 1}"})
            CHECK(has(json, part), "the JSON of the set does not say %s", part);
        CHECK(count_of(json, "{\"low\": ") == 6, "the JSON lists %ld blocks", count_of(json, "{\"low\": "));
        for (const SetBlock& block : set.blocks()) {
            const std::string line = "{\"low\": " + std::to_string(block.low) + ", \"high\": " + std::to_string(block.high) + ", \"variant\": " + std::to_string(block.variant) +
                                     ", \"unit\": " + std::to_string(block.unit) + ", \"frames\": " + std::to_string(block.frames) + "}";
            CHECK(has(json, line), "the JSON of the set does not list the block %s", line.c_str());
        }
    }

    // ---- a rich set: two codes, one pair; and the same four units to a row
    {
        Staging rich;
        rich.codes = 2;
        Tiler coded(stack, rich, Tint{1, 9}, 9);
        SetOptions one;
        one.pairs = {{kSand, kGrass}};
        const StaticSet narrow(coded, stack, one);
        one.span = 4;
        const StaticSet wide(coded, stack, one);
        CHECK(narrow.units() == 16 && narrow.rows() == 16 && narrow.columns() == 16, "two codes: %d units in %d rows", narrow.units(), narrow.rows());
        CHECK(wide.units() == 16 && wide.rows() == 4 && wide.columns() == 64, "four units to a row: %d units in %d rows of %d", wide.units(), wide.rows(), wide.columns());
        // the combination of the codes: ((NW * 2 + NE) * 2 + SW) * 2 + SE
        TileId id;
        id.ground[0] = kGrass, id.ground[1] = kSand, id.ground[2] = kSand, id.ground[3] = kSand;
        id.code[0] = 1, id.code[1] = 0, id.code[2] = 1, id.code[3] = 1;
        CHECK(narrow.cell(id) == 11 * 16 + 8, "the tile is in cell %d", narrow.cell(id));
        CHECK(wide.cell(id) == 2 * 64 + 3 * 16 + 8, "four units to a row: the tile is in cell %d", wide.cell(id));
        id.code[1] = 2;
        CHECK(narrow.cell(id) == -1, "a set of two codes has a tile with code 2");
        const Image narrow_sheet = narrow.sheet(), wide_sheet = wide.sheet();
        int wrong = 0;
        for (int cell = 0; cell < 256; ++cell) {
            const SetCell c = narrow.at(cell);
            const bool pure = c.id.ground[0] == c.id.ground[1] && c.id.ground[0] == c.id.ground[2] && c.id.ground[0] == c.id.ground[3];
            if (c.block != 0 || (!pure && narrow.cell(c.id) != cell)) {
                ++wrong;
                continue;
            }
            const int there = wide.cell(c.id);
            wrong += !(wide.at(there).id == c.id) || !same(cell_of(narrow_sheet, 16, narrow.cell(c.id), T), coded.tile(c.id)) ||
                     !same(cell_of(wide_sheet, 64, there, T), coded.tile(c.id));
        }
        CHECK(wrong == 0, "%d of the 256 tiles of a pair are not where they should be, or not the tiler's", wrong);
        // a map with codes as the map likes them
        TileMap m(6, 5, rich, 21);
        fill_random(m, {kSand, kGrass}, 21);
        for (uint8_t& v : m.codes.variant) v = 0;
        for (const bool fitted : {false, true}) {
            if (fitted) fit_codes(m, stack, rich);
            int missing = 0;
            const Image got = from_set(wide, wide_sheet, m, 0, missing);
            CHECK(missing == 0 && same(got, coded.render(m)), "codes %s: the map from the rich sheet is not the map the tiler draws (%d tiles missing)",
                  fitted ? "fitted" : "hashed", missing);
        }
        CHECK(set_tsx(narrow, narrow_sheet, SetInfo{}).empty(), "a rich set has a Tiled terrain set");
        CHECK(has(set_json(wide, SetInfo{}), "\"span\": 4") && has(set_json(wide, SetInfo{}), "\"codes\": 2"), "the JSON of the rich set does not say its span and codes");
    }
}

TEST_SUITE(sheets_text) {
    // The samples: written and read back they are the same maps; and they are the maps of scenes.hpp.
    CHECK(sample_names().size() == 14, "there are %zu samples", sample_names().size());
    for (const std::string& name : sample_names()) {
        MapSpec spec;
        CHECK(sample_map(name, 3, spec), "there is no sample %s", name.c_str());
        std::string error;
        CHECK(check_map(spec, error), "sample %s: %s", name.c_str(), error.c_str());
        const std::string text = write_map(spec);
        MapSpec back;
        const bool ok = read_map(text, back, error);
        CHECK(ok, "sample %s does not read back: %s", name.c_str(), error.c_str());
        if (!ok) continue;
        CHECK(back.view == spec.view && back.biome == spec.biome && back.seed == spec.seed && back.weather == spec.weather && back.codes == spec.codes &&
                  back.details == spec.details && back.W == spec.W && back.H == spec.H && back.layers.size() == spec.layers.size() &&
                  back.lines.size() == spec.lines.size() && back.poles == spec.poles && back.buildings == spec.buildings,
              "sample %s reads back as another map", name.c_str());
        for (std::size_t l = 0; l < spec.lines.size() && l < back.lines.size(); ++l)
            CHECK(back.lines[l].kind == spec.lines[l].kind && back.lines[l].design == spec.lines[l].design && back.lines[l].on == spec.lines[l].on,
                  "sample %s, line %zu reads back as another", name.c_str(), l);
        for (std::size_t l = 0; l < spec.layers.size() && l < back.layers.size(); ++l)
            CHECK(back.layers[l].stack == spec.layers[l].stack && back.layers[l].ground == spec.layers[l].ground, "sample %s, layer %zu reads back as another",
                  name.c_str(), l);
        const bool side = name == "side" || name == "cave";
        CHECK(side == (spec.view == View::side) && spec.layers.size() == (side ? 3u : 1u), "sample %s has %zu layers", name.c_str(), spec.layers.size());
        CHECK(main_layer(spec) == (side ? 1 : 0), "sample %s: its main layer is %d", name.c_str(), main_layer(spec));
    }
    {
        MapSpec spec;
        CHECK(!sample_map("nowhere", 1, spec), "there is a sample that there is not");
        // as the baker lays them out, they are the maps of the scenes
        const Staging top = staging_of(spec);
        CHECK(top.codes == 4, "top-down maps are baked with %d codes", top.codes);
        sample_map("coast", 3, spec);
        const TileMap coast = tile_map(spec, 0), scene = top_map(3, top);
        CHECK(coast.W == scene.W && coast.H == scene.H && coast.ground == scene.ground && coast.codes.code == scene.codes.code && coast.codes.variant == scene.codes.variant,
              "the coast as the baker lays it out is not top_map()");
        sample_map("raised", 3, spec);
        const TileMap raised = tile_map(spec, 0), raised_scene = raised_map(3, top);
        CHECK(raised.ground == raised_scene.ground && raised.codes.code == raised_scene.codes.code, "the raised coast as the baker lays it out is not raised_map()");
        sample_map("side", 3, spec);
        const Staging side = staging_of(spec);
        CHECK(side.codes == 6, "side views are baked with %d codes", side.codes);
        const SideMaps maps = side_maps(3, side);
        const TileMap wall = tile_map(spec, 0), terrain = tile_map(spec, 1), platform = tile_map(spec, 2);
        CHECK(wall.ground == maps.wall.ground && wall.codes.code == maps.wall.codes.code && terrain.ground == maps.terrain.ground &&
                  terrain.codes.code == maps.terrain.codes.code && platform.ground == maps.platform.ground && platform.codes.code == maps.platform.codes.code,
              "the side view as the baker lays it out is not side_maps()");
        // the scenes of the woods: two maps of one stack; and the cave, in the three layers of the side view
        sample_map("woods", 3, spec);
        const TileMap woods = tile_map(spec, 0), woods_scene = woods_map(3, top);
        CHECK(spec.layers[0].stack == "woods" && woods.ground == woods_scene.ground && woods.codes.code == woods_scene.codes.code, "the woods as the baker lays them out are not woods_map()");
        sample_map("maze", 3, spec);
        const TileMap maze = tile_map(spec, 0), maze_scene = maze_map(3, top);
        CHECK(spec.layers[0].stack == "woods" && maze.ground == maze_scene.ground && maze.codes.code == maze_scene.codes.code && maze.ground != woods.ground,
              "the maze as the baker lays it out is not maze_map()");
        // the town and winter: maps of their own stacks
        sample_map("town", 3, spec);
        const TileMap town = tile_map(spec, 0), town_scene = town_map(3, top);
        CHECK(spec.layers[0].stack == "town" && town.ground == town_scene.ground && town.codes.code == town_scene.codes.code, "the town as the baker lays it out is not town_map()");
        sample_map("winter", 3, spec);
        const TileMap cold = tile_map(spec, 0), cold_scene = winter_map(3, top);
        CHECK(spec.layers[0].stack == "winter" && cold.ground == cold_scene.ground && cold.codes.code == cold_scene.codes.code, "the winter as the baker lays it out is not winter_map()");
        // the works and the station
        sample_map("works", 3, spec);
        const TileMap works = tile_map(spec, 0), works_scene = works_map(3, top);
        CHECK(spec.layers[0].stack == "works" && works.ground == works_scene.ground && works.codes.code == works_scene.codes.code, "the works as the baker lays them out are not works_map()");
        sample_map("station", 3, spec);
        const TileMap station = tile_map(spec, 0), station_scene = station_map(3, top);
        CHECK(spec.layers[0].stack == "station" && station.ground == station_scene.ground && station.codes.code == station_scene.codes.code,
              "the station as the baker lays it out is not station_map()");
        sample_map("cave", 3, spec);
        const SideMaps cave = cave_maps(3, side);
        const TileMap back = tile_map(spec, 0), ground = tile_map(spec, 1), landing = tile_map(spec, 2);
        CHECK(spec.layers[0].stack == "wall" && spec.layers[1].stack == "side" && spec.layers[2].stack == "platform" && back.ground == cave.wall.ground &&
                  back.codes.code == cave.wall.codes.code && ground.ground == cave.terrain.ground && ground.codes.code == cave.terrain.codes.code &&
                  landing.ground == cave.platform.ground && ground.ground != terrain.ground,
              "the cave as the baker lays it out is not cave_maps()");
        spec.codes = 3;
        CHECK(staging_of(spec).codes == 3, "a map that says its codes is baked with others");
    }
    // A map by hand.
    {
        const char* const kPond =
            "# a pond\n"
            "view top\n"
            "biome pine coast\n"
            "  seed 7  \n"
            "weather 2\n"
            "details 0.5\n"
            "\n"
            "layer top\r\n"
            "44444\n"
            "41114\n"
            "41.14\n"
            "# the far bank\n"
            "44444";
        MapSpec spec;
        std::string error;
        const bool ok = read_map(kPond, spec, error);
        CHECK(ok, "the pond does not read: %s", error.c_str());
        if (ok) {
            CHECK(spec.view == View::top && spec.biome == "pine coast" && spec.seed == 7 && spec.weather == 2 && spec.details == 0.5 && spec.codes == 0, "the pond says other things");
            CHECK(spec.W == 4 && spec.H == 3 && spec.layers.size() == 1 && spec.layers[0].stack == "top", "the pond is %d x %d tiles", spec.W, spec.H);
            const std::vector<uint8_t> expect = {4, 4, 4, 4, 4, 4, 1, 1, 1, 4, 4, 1, 0, 1, 4, 4, 4, 4, 4, 4};
            CHECK(spec.layers[0].ground == expect, "the pond has other grounds");
        }
        const char* const kCave =
            "view side\n"
            "layer wall\n"
            "....\n"
            ".11.\n"
            "layer side\n"
            "....\n"
            "3344\n"
            "layer platform\n"
            ".1..\n"
            "....\n";
        const bool cave = read_map(kCave, spec, error);
        CHECK(cave, "the cave does not read: %s", error.c_str());
        if (cave) {
            CHECK(spec.view == View::side && spec.W == 3 && spec.H == 1 && spec.layers.size() == 3 && spec.biome == "temperate" && spec.seed == 1 && spec.details == 1.0,
                  "the cave says other things");
            CHECK(spec.layers[1].ground == (std::vector<uint8_t>{0, 0, 0, 0, 3, 3, 4, 4}) && spec.layers[2].ground[1] == 1 && main_layer(spec) == 1, "the cave has other grounds");
            // written, air is a dot
            CHECK(has(write_map(spec), "layer side\n....\n3344\n"), "the cave is not written as it was read");
        }
    }
    // What is wrong with a map, and on which line.
    {
        struct Case {
            const char* text;
            const char* begins;  // the error
        };
        const Case cases[] = {
            {"view top\nlayer top\n44\n44\ncolour blue\n", "line 5: 'colour' is not"},
            {"view up\n", "line 1: the view is"},
            {"view top\nbiome mars\n", "line 2: no biome called 'mars'"},
            {"seed x1\n", "line 1: the seed is"},
            {"view top\nweather 3\n", "line 2: weather goes"},
            {"codes 0\n", "line 1: codes go"},
            {"details lots\n", "line 1: details go"},
            {"view top\n444\n", "line 2: the rows of a map come after"},
            {"view top\nlayer top\n444\n44\n", "line 4: this row has 2 corners, the rows before it have 3"},
            {"view top\nlayer top\n44\n4x\n", "line 4: 'x' is not a ground"},
            {"view top\nlayer top\n44\n47\n", "line 4: ground 7: the stack 'top' has grounds 0 to 6"},
            {"view top\nlayer moon\n44\n44\n", "line 2: no stack called 'moon'"},
            {"view top\n\nlayer side\n..\n11\n", "line 3: the stack 'side' is for the side view"},
            {"layer top\n44\n44\nview side\n", "line 1: the stack 'top' is for the top-down view"},
            {"view top\nlayer top\n44\n44\nlayer raised\n44\n44\n", "line 5: a top-down map has one layer"},
            {"view top\nlayer top\n444\n", "line 2: layer 'top' has 1 rows"},
            {"view side\nlayer wall\n..\n..\nlayer side\n..\n..\n11\n", "line 5: layer 'side' has 3 rows, layer 'wall' has 2"},
            {"view top\nlayer top\n4\n4\n", "line 2: a row has at least two corners"},
            {"# nothing\nview top\n", "the map has no layer"},
            {"", "the map has no layer"},
        };
        for (const Case& c : cases) {
            MapSpec spec;
            std::string error;
            const bool ok = read_map(c.text, spec, error);
            CHECK(!ok && error.rfind(c.begins, 0) == 0, "a map that should fail with \"%s\" %s: %s", c.begins, ok ? "reads" : "fails with", error.c_str());
        }
        // a map made by hand can be wrong too
        MapSpec spec;
        sample_map("coast", 1, spec);
        std::string error;
        spec.layers[0].ground.pop_back();
        CHECK(!check_map(spec, error) && has(error, "corners"), "a layer that lacks a corner passes: %s", error.c_str());
        sample_map("coast", 1, spec);
        spec.layers[0].ground[5] = 7;
        CHECK(!check_map(spec, error) && has(error, "ground 7"), "a ground beyond the stack passes: %s", error.c_str());
        sample_map("coast", 1, spec);
        spec.biome = "mars";
        CHECK(!check_map(spec, error) && has(error, "mars"), "a biome that there is not passes: %s", error.c_str());
        sample_map("coast", 1, spec);
        spec.W = 0;
        CHECK(!check_map(spec, error), "a map without tiles passes");
    }
}

namespace {

// What a baked map must be: the layers drawn by tilers set up as sheets.hpp says, and the things of the detail layer.
struct Direct {
    std::vector<Image> picture;  // per frame asked for
    std::vector<Placed> placed;
    std::vector<Detail> details;
    std::vector<std::vector<TileId>> id;   // per layer: the tile at every place
    std::vector<std::vector<char>> shows;  // per layer and place: the tile shows something in a frame of its loop
};

// True if a pixel of the w x h rectangle at (x, y) is not fully transparent.
bool shows_in(const Image& img, int x, int y, int w, int h) {
    for (int v = y; v < y + h; ++v)
        for (int u = x; u < x + w; ++u)
            if (img.pixel(u, v)[3] != 0) return true;
    return false;
}

Direct direct(const MapSpec& spec, const std::vector<int>& frames) {
    Direct out;
    const Staging g = staging_of(spec);
    const Tint tint{find_biome(spec.biome), spec.seed};
    const int main = spec.details > 0 ? main_layer(spec) : -1;
    out.picture.resize(frames.size());
    for (Image& img : out.picture) img.resize(spec.W * g.T, spec.H * g.T);
    for (std::size_t l = 0; l < spec.layers.size(); ++l) {
        const std::vector<Ground> stack = weathered(stack_of(spec.layers[l].stack), spec.weather);
        const TileMap m = tile_map(spec, l);
        Tiler tiler(stack, g, tint, spec.seed);
        std::vector<TileId> ids;
        std::vector<char> shows;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) {
                const TileId id = tile_id(m, i, j);
                bool any = false;
                for (int f = 0; f < frames_of(stack, id) && !any; ++f) any = shows_in(tiler.tile(id, f), 0, 0, g.T, g.T);
                ids.push_back(id);
                shows.push_back(any);
            }
        out.id.push_back(ids);
        out.shows.push_back(shows);
        std::vector<Placed> placed;
        const DetailSet set(spec.view, tint, spec.seed);
        if (static_cast<int>(l) == main) {
            ScatterOptions so;
            so.density = spec.details;
            placed = set.scatter(tiler.grounds(m), stack, spec.seed, so);
            out.placed = placed;
            out.details = set.details();
        }
        for (std::size_t f = 0; f < frames.size(); ++f) {
            over(out.picture[f], tiler.render(m, frames[f]));
            set.draw(out.picture[f], placed);
        }
    }
    return out;
}

// A map of patches: every corner takes the ground of the nearest of a few sites.
MapSpec patches(View view, const std::vector<std::pair<const char*, std::vector<int>>>& layers, int W, int H, uint64_t seed) {
    MapSpec spec;
    spec.view = view;
    spec.seed = seed;
    spec.W = W;
    spec.H = H;
    for (const auto& [stack, grounds] : layers) {
        FeatureRng r(seed, salt(stack));
        struct Site {
            int x, y, ground;
        };
        std::vector<Site> sites;
        for (int k = 0; k < 9; ++k)
            sites.push_back({static_cast<int>(r.below(static_cast<uint32_t>(W + 1))), static_cast<int>(r.below(static_cast<uint32_t>(H + 1))),
                             grounds[static_cast<std::size_t>(k) % grounds.size()]});
        MapLayer layer;
        layer.stack = stack;
        for (int j = 0; j <= H; ++j)
            for (int i = 0; i <= W; ++i) {
                long best = 1L << 40;
                int ground = 0;
                for (const Site& s : sites) {
                    const long d = static_cast<long>(i - s.x) * (i - s.x) + static_cast<long>(j - s.y) * (j - s.y);
                    if (d < best) best = d, ground = s.ground;
                }
                layer.ground.push_back(static_cast<uint8_t>(ground));
            }
        spec.layers.push_back(layer);
    }
    return spec;
}

}  // namespace

TEST_SUITE(sheets_bake) {
    struct Case {
        const char* name;
        MapSpec spec;
        bool moves, things;
        bool repeats = false;  // tiles lie at more than one place
    };
    std::vector<Case> cases;
    {
        Case c{"a coast in autumn", patches(View::top, {{"top", {4, 1, 4, 2, 5, 0, 3, 4, 6}}}, 8, 6, 31), true, true};
        c.spec.biome = "autumn";
        c.spec.weather = 1;
        c.spec.details = 1.5;
        cases.push_back(c);
    }
    {
        Case c{"raised ground without things", patches(View::top, {{"raised", {4, 7, 5, 4, 6, 3, 7, 4, 2}}}, 7, 6, 32), false, false};
        c.spec.details = 0;
        c.spec.codes = 3;
        cases.push_back(c);
    }
    {
        Case c{"badlands", patches(View::top, {{"badlands", {1, 0, 2, 1, 4, 3, 2, 0, 1}}}, 10, 8, 33), true, true};
        c.spec.biome = "ashlands";
        c.spec.details = 2;
        cases.push_back(c);
    }
    {
        Case c{"a side view", patches(View::side, {{"wall", {0, 1, 0, 0, 1, 0, 0, 0, 1}}, {"side", {0, 1, 0, 3, 0, 2, 4, 0, 1}}, {"platform", {0, 0, 1, 0, 0, 0, 1, 0, 0}}}, 9, 6, 34),
               false, true};
        c.spec.biome = "twilight";
        c.spec.weather = 2;
        c.spec.details = 2;
        cases.push_back(c);
    }
    {
        // classic matching: few tiles, at many places; and a layer of air alone
        Case c{"a classic side view", patches(View::side, {{"wall", {0, 1, 0, 0, 1, 0, 0, 0, 1}}, {"side", {0, 1, 0, 3, 0, 2, 4, 0, 1}}, {"platform", {0}}}, 9, 6, 35), false,
               false, true};
        c.spec.codes = 1;
        c.spec.details = 0;
        cases.push_back(c);
    }
    for (const Case& c : cases) {
        const MapSpec& spec = c.spec;
        std::string error;
        CHECK(check_map(spec, error), "%s: %s", c.name, error.c_str());
        const Baked b = bake(spec);
        const std::vector<int> frames = {0, 3, kWaterFrames - 1};
        const Direct d = direct(spec, frames);
        const int T = b.T;
        CHECK(b.view == spec.view && T == 32 && b.W == spec.W && b.H == spec.H && b.biome == spec.biome && b.seed == spec.seed && b.weather == spec.weather &&
                  b.codes == staging_of(spec).codes,
              "%s: the baked map says other things than the map", c.name);
        CHECK(b.frames == (c.moves ? kWaterFrames : 1), "%s: the loop has %d frames", c.name, b.frames);
        CHECK(b.layers.size() == spec.layers.size(), "%s: %zu layers baked", c.name, b.layers.size());
        if (b.layers.size() != spec.layers.size()) continue;
        // the pictures: from the sheets and tables alone
        for (std::size_t f = 0; f < frames.size(); ++f)
            CHECK(same(b.picture(frames[f]), d.picture[f]), "%s, frame %d: the baked map is not the map the tiler draws", c.name, frames[f]);
        CHECK(same(b.picture(frames[1] + b.frames), b.picture(frames[1])) && same(b.picture(-1), b.picture(b.frames - 1)), "%s: frames do not count around the loop", c.name);
        // the tables
        for (std::size_t l = 0; l < b.layers.size(); ++l) {
            const BakedLayer& layer = b.layers[l];
            const std::vector<Ground> stack = stack_of(spec.layers[l].stack);
            CHECK(layer.name == spec.layers[l].stack && layer.grounds.size() == stack.size() && layer.grounds[0] == name_of(stack[0]), "%s, layer %zu: its name or grounds",
                  c.name, l);
            CHECK(layer.index.size() == static_cast<std::size_t>(spec.W) * static_cast<std::size_t>(spec.H), "%s, layer %s: the table has %zu places", c.name,
                  layer.name.c_str(), layer.index.size());
            if (layer.index.size() != d.id[l].size()) continue;
            // every place holds the tile of the map, or -1 where that tile shows nothing; no tile is listed twice
            std::set<uint64_t> needed, listed;
            int misplaced = 0, shown = 0;
            for (std::size_t p = 0; p < layer.index.size(); ++p) {
                const int k = layer.index[p];
                if (!d.shows[l][p]) {
                    misplaced += k != -1;
                    continue;
                }
                ++shown;
                needed.insert(d.id[l][p].key());
                misplaced += k < 0 || k >= static_cast<int>(layer.tiles.size()) || !(layer.tiles[static_cast<std::size_t>(k)].id == d.id[l][p]);
            }
            for (const BakedTile& tile : layer.tiles) listed.insert(tile.id.key());
            CHECK(misplaced == 0, "%s, layer %s: %d places do not hold the tile of the map (-1 where it shows nothing)", c.name, layer.name.c_str(), misplaced);
            CHECK(layer.tiles.size() == needed.size() && listed == needed, "%s, layer %s: %zu tiles on the sheet (%zu different), the map needs %zu", c.name, layer.name.c_str(),
                  layer.tiles.size(), listed.size(), needed.size());
            // air is left out in a side view; top-down every place shows something
            const int places = static_cast<int>(layer.index.size());
            const bool all_air = spec.view == View::side && std::count(spec.layers[l].ground.begin(), spec.layers[l].ground.end(), 0) == static_cast<long>(spec.layers[l].ground.size());
            CHECK(spec.view == View::side ? shown < places && (shown == 0) == all_air : shown == places, "%s, layer %s: %d of %d places show something", c.name,
                  layer.name.c_str(), shown, places);
            if (c.repeats && !all_air)
                CHECK(static_cast<int>(layer.tiles.size()) < shown, "%s, layer %s: %zu tiles for %d places, none lies at two", c.name, layer.name.c_str(), layer.tiles.size(), shown);
            int blanks = 0;
            for (const BakedTile& tile : layer.tiles) {
                bool any = false;
                for (const int cell : tile.cells) any = any || shows_in(layer.sheet, (cell % layer.columns) * T, (cell / layer.columns) * T, T, T);
                blanks += !any;
            }
            CHECK(blanks == 0, "%s, layer %s: %d tiles on the sheet show nothing", c.name, layer.name.c_str(), blanks);
            // every cell from 0 on is used once: frame 0 of the tiles first
            std::vector<int> cells;
            int wrong_loop = 0, used = 0;
            std::vector<char> asked(layer.tiles.size(), 0);
            for (const int k : layer.index)
                if (k >= 0 && k < static_cast<int>(layer.tiles.size())) asked[static_cast<std::size_t>(k)] = 1;
            for (std::size_t k = 0; k < layer.tiles.size(); ++k) {
                const BakedTile& tile = layer.tiles[k];
                wrong_loop += static_cast<int>(tile.cells.size()) != frames_of(stack, tile.id) || tile.cells[0] != static_cast<int>(k);
                cells.insert(cells.end(), tile.cells.begin(), tile.cells.end());
                used += asked[k];
            }
            std::sort(cells.begin(), cells.end());
            int gaps = 0;
            for (std::size_t k = 0; k < cells.size(); ++k) gaps += cells[k] != static_cast<int>(k);
            CHECK(wrong_loop == 0 && gaps == 0 && used == static_cast<int>(layer.tiles.size()), "%s, layer %s: %d tiles with a wrong loop, %d cells out of order, %d tiles used of %zu",
                  c.name, layer.name.c_str(), wrong_loop, gaps, used, layer.tiles.size());
            // the sheet: rows of `columns` cells, as many as the cells need and one at least; nothing in the cells left over
            const int rows = std::max(1, (static_cast<int>(cells.size()) + layer.columns - 1) / std::max(1, layer.columns));
            CHECK(layer.columns >= 8 && layer.sheet.width == layer.columns * T && layer.sheet.height == rows * T, "%s, layer %s: %zu cells on a sheet of %d x %d",
                  c.name, layer.name.c_str(), cells.size(), layer.sheet.width, layer.sheet.height);
            int left_over = 0;
            for (int cell = static_cast<int>(cells.size()); layer.sheet.height == rows * T && cell < layer.columns * rows; ++cell)
                left_over += shows_in(layer.sheet, (cell % layer.columns) * T, (cell / layer.columns) * T, T, T);
            CHECK(left_over == 0, "%s, layer %s: %d cells beyond the last tile show something", c.name, layer.name.c_str(), left_over);
        }
        // the things
        CHECK((b.things_after >= 0) == c.things && b.things_after == (c.things ? main_layer(spec) : -1), "%s: the things come after layer %d", c.name, b.things_after);
        CHECK(b.placed.size() == d.placed.size() && (b.placed.size() >= 4) == c.things, "%s: %zu things baked, %zu scattered", c.name, b.placed.size(), d.placed.size());
        if (b.placed.size() == d.placed.size()) {
            int wrong = 0;
            for (std::size_t k = 0; k < b.placed.size(); ++k) {
                const BakedPlaced& p = b.placed[k];
                const BakedThing& t = b.thing[static_cast<std::size_t>(p.thing)];
                const Detail& detail = d.details[static_cast<std::size_t>(d.placed[k].detail)];
                Image cut;
                cut.resize(t.w, t.h);
                for (int y = 0; y < t.h; ++y) std::memcpy(cut.pixel(0, y), b.things.pixel(t.x, t.y + y), static_cast<std::size_t>(t.w) * 4);
                wrong += p.x != d.placed[k].x || p.y != d.placed[k].y || t.kind != detail.kind || t.foot_x != detail.foot_x || t.foot_y != detail.foot_y ||
                         t.flat != detail.flat || !same(cut, detail.image);
            }
            CHECK(wrong == 0, "%s: %d of the things are not the things of the detail layer", c.name, wrong);
            // on the sheet they lie apart, with a pixel of nothing between them
            int touching = 0;
            for (std::size_t a = 0; a < b.thing.size(); ++a)
                for (std::size_t o = a + 1; o < b.thing.size(); ++o) {
                    const BakedThing& s = b.thing[a];
                    const BakedThing& t = b.thing[o];
                    touching += s.x < t.x + t.w + 1 && t.x < s.x + s.w + 1 && s.y < t.y + t.h + 1 && t.y < s.y + s.h + 1;
                }
            std::set<int> used;
            for (const BakedPlaced& p : b.placed) used.insert(p.thing);
            CHECK(touching == 0 && used.size() == b.thing.size(), "%s: %d pairs of things touch on their sheet; %zu of %zu are used", c.name, touching, used.size(),
                  b.thing.size());
            // by themselves
            Image alone;
            alone.resize(spec.W * T, spec.H * T);
            DetailSet(spec.view, Tint{find_biome(spec.biome), spec.seed}, spec.seed).draw(alone, d.placed);
            CHECK(same(b.things_layer(), alone), "%s: the things by themselves are not the detail layer", c.name);
        }
        // twice the same
        const Baked again = bake(spec);
        const std::string json = baked_json(b, "map");
        CHECK(baked_json(again, "map") == json && image_hash(again.layers[0].sheet) == image_hash(b.layers[0].sheet) && image_hash(again.things) == image_hash(b.things),
              "%s: baked twice, the map is not the same", c.name);

        // ---- the JSON
        for (const char* part : {"\"kind\": \"map\"", "\"tile\": 32", "\"frame_ms\": 120", "\"corners\": \"NW, NE, SW, SE\"", "\"empty\": -1"})
            CHECK(has(json, part), "%s: the JSON does not say %s", c.name, part);
        CHECK(has(json, "\"width\": " + std::to_string(spec.W) + ",") && has(json, "\"height\": " + std::to_string(spec.H) + ",") &&
                  has(json, "\"frames\": " + std::to_string(b.frames) + ",") && has(json, "\"biome\": \"" + spec.biome + "\"") &&
                  has(json, std::string("\"view\": \"") + (spec.view == View::top ? "top" : "side") + "\""),
              "%s: the JSON does not say the size, the loop, the biome or the view", c.name);
        CHECK(c.things ? has(json, "\"after_layer\": " + std::to_string(b.things_after)) && has(json, "\"image\": \"map_things.png\"") : has(json, "\"things\": null"),
              "%s: the JSON and the things", c.name);
        {
            // every layer: its tiles and its table, read back from the text
            const std::vector<std::string> lines = lines_of(json);
            std::size_t at = 0;
            for (const BakedLayer& layer : b.layers) {
                while (at < lines.size() && !has(lines[at], "\"name\": \"" + layer.name + "\"")) ++at;
                CHECK(at + 5 < lines.size() && has(lines[at + 1], "\"kind\": \"ground\"") && has(lines[at + 2], "\"image\": \"map_" + layer.name + ".png\"") &&
                          has(lines[at + 3], "\"columns\": " + std::to_string(layer.columns)),
                      "%s: the JSON does not name layer %s, its kind, its sheet and its columns", c.name, layer.name.c_str());
                while (at < lines.size() && !has(lines[at], "\"tiles\": [")) ++at;
                int wrong = 0;
                std::size_t k = 0;
                for (++at; at < lines.size() && has(lines[at], "{\"grounds\": "); ++at, ++k) {
                    if (k >= layer.tiles.size()) continue;
                    const BakedTile& tile = layer.tiles[k];
                    std::vector<int> expect;
                    for (const uint8_t t : tile.id.ground) expect.push_back(t);
                    for (const uint8_t code : tile.id.code) expect.push_back(code);
                    expect.push_back(tile.id.variant);
                    expect.insert(expect.end(), tile.cells.begin(), tile.cells.end());
                    wrong += numbers_in(lines[at]) != expect;
                }
                CHECK(k == layer.tiles.size() && wrong == 0, "%s, layer %s: the JSON lists %zu tiles, %d of them wrongly", c.name, layer.name.c_str(), k, wrong);
                while (at < lines.size() && !has(lines[at], "\"map\": [")) ++at;
                std::vector<int> table;
                for (++at; at < lines.size() && !has(lines[at], "]"); ++at) {
                    const std::vector<int> row = numbers_in(lines[at]);
                    table.insert(table.end(), row.begin(), row.end());
                }
                CHECK(table == layer.index, "%s, layer %s: the table of the JSON is not the layer's", c.name, layer.name.c_str());
            }
            if (c.things) {
                std::vector<int> placed;
                while (at < lines.size() && !has(lines[at], "\"placed\": [")) ++at;
                for (++at; at < lines.size() && !has(lines[at], "]\n") && lines[at].find('[') != std::string::npos; ++at) {
                    const std::vector<int> one = numbers_in(lines[at]);
                    placed.insert(placed.end(), one.begin(), one.end());
                }
                std::vector<int> expect;
                for (const BakedPlaced& p : b.placed) expect.insert(expect.end(), {p.thing, p.x, p.y});
                CHECK(placed == expect, "%s: the JSON places %zu numbers of things, the map has %zu", c.name, placed.size(), expect.size());
                CHECK(count_of(json, "{\"kind\": ") == static_cast<long>(b.thing.size()), "%s: the JSON lists %ld kinds of things for %zu", c.name, count_of(json, "{\"kind\": "),
                      b.thing.size());
            }
        }

        // ---- the files for Tiled
        const std::string tmx = baked_tmx(b, "map");
        CHECK(has(tmx, "<map version=\"1.5\" orientation=\"orthogonal\" renderorder=\"right-down\" width=\"" + std::to_string(spec.W) + "\" height=\"" + std::to_string(spec.H) +
                           "\" tilewidth=\"32\" tileheight=\"32\" infinite=\"0\"") &&
                  has(tmx, "</map>\n"),
              "%s: the Tiled map does not begin or end as it should", c.name);
        CHECK(count_of(tmx, "<tileset firstgid=") == static_cast<long>(b.layers.size()) && count_of(tmx, "<layer id=") == static_cast<long>(b.layers.size()) &&
                  count_of(tmx, "<imagelayer ") == (c.things ? 1 : 0),
              "%s: the Tiled map has other layers than the baked map", c.name);
        {
            const std::vector<std::string> lines = lines_of(tmx);
            std::vector<int> first;
            int next = 1;
            for (const BakedLayer& layer : b.layers) {
                first.push_back(next);
                CHECK(has(tmx, " <tileset firstgid=\"" + std::to_string(next) + "\" source=\"map_" + layer.name + ".tsx\"/>"), "%s: the Tiled map does not name the tileset of %s",
                      c.name, layer.name.c_str());
                next += layer.columns * (layer.sheet.height / T);
            }
            std::size_t at = 0;
            for (std::size_t l = 0; l < b.layers.size(); ++l) {
                while (at < lines.size() && !has(lines[at], "<layer id=\"") ) ++at;
                CHECK(at + 1 < lines.size() && has(lines[at], "name=\"" + b.layers[l].name + "\" width=\"" + std::to_string(spec.W) + "\" height=\"" + std::to_string(spec.H) + "\">") &&
                          has(lines[at + 1], "<data encoding=\"csv\">"),
                      "%s: layer %s of the Tiled map", c.name, b.layers[l].name.c_str());
                std::vector<int> gids;
                int rows = 0;
                for (at += 2; at < lines.size() && !has(lines[at], "</data>"); ++at, ++rows) {
                    const std::vector<int> row = numbers_in(lines[at]);
                    gids.insert(gids.end(), row.begin(), row.end());
                }
                int wrong = rows != spec.H || gids.size() != b.layers[l].index.size();
                int none = 0;
                for (std::size_t k = 0; !wrong && k < gids.size(); ++k) {
                    const int cell = b.cell(l, static_cast<int>(k) % spec.W, static_cast<int>(k) / spec.W);
                    wrong += gids[k] != (cell < 0 ? 0 : first[l] + cell);  // 0 is no tile
                    none += cell < 0;
                }
                CHECK(wrong == 0, "%s: the tiles of layer %s in the Tiled map are not the baked ones", c.name, b.layers[l].name.c_str());
                CHECK(none == std::count(b.layers[l].index.begin(), b.layers[l].index.end(), -1), "%s, layer %s: %d places without a tile", c.name, b.layers[l].name.c_str(), none);
                if (static_cast<int>(l) == b.things_after) {
                    while (at < lines.size() && !has(lines[at], "<imagelayer ")) ++at;
                    CHECK(at + 1 < lines.size() && has(lines[at + 1], "<image source=\"map_things_layer.png\" width=\"" + std::to_string(spec.W * T) + "\" height=\"" +
                                                                         std::to_string(spec.H * T) + "\"/>"),
                          "%s: the things of the Tiled map", c.name);
                }
            }
            if (b.things_after >= 0)
                CHECK(tmx.find("<imagelayer ") > tmx.find("name=\"" + b.layers[static_cast<std::size_t>(b.things_after)].name + "\""), "%s: the things come before their layer", c.name);
        }
        for (std::size_t l = 0; l < b.layers.size(); ++l) {
            const BakedLayer& layer = b.layers[l];
            const std::string tsx = baked_tsx(b, l, "map");
            CHECK(has(tsx, "<tileset version=\"1.5\" name=\"map_" + layer.name + "\" tilewidth=\"32\" tileheight=\"32\" tilecount=\"" +
                               std::to_string(layer.columns * (layer.sheet.height / T)) + "\" columns=\"" + std::to_string(layer.columns) + "\">") &&
                      has(tsx, " <image source=\"map_" + layer.name + ".png\" width=\"" + std::to_string(layer.sheet.width) + "\" height=\"" + std::to_string(layer.sheet.height) + "\"/>"),
                  "%s: the tileset of layer %s does not begin as it should", c.name, layer.name.c_str());
            const auto animations = animations_in(tsx);
            std::size_t moving = 0;
            int wrong = 0;
            for (const BakedTile& tile : layer.tiles) {
                if (tile.cells.size() < 2) continue;
                wrong += moving >= animations.size() || animations[moving].first != tile.cells[0] || animations[moving].second != tile.cells;
                ++moving;
            }
            CHECK(animations.size() == moving && wrong == 0 && (moving > 0) == (c.moves && l == 0), "%s, layer %s: %zu animations for %zu tiles that move, %d wrong", c.name,
                  layer.name.c_str(), animations.size(), moving, wrong);
        }
    }
    // Two layers of one stack get names of their own.
    {
        MapSpec spec = patches(View::side, {{"side", {0, 1, 0, 3}}, {"side", {0, 0, 4, 0}}}, 3, 2, 5);
        spec.details = 0;
        const Baked b = bake(spec);
        CHECK(b.layers.size() == 2 && b.layers[0].name == "side" && b.layers[1].name == "side2", "two layers of one stack are not told apart");
    }
}
