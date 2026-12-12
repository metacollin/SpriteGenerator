// Tile generator checks for lines on maps (see lines.hpp and sheets.hpp):
//  * lines_text: a map with lines and poles reads from text and writes back as the same map; a row of a line is
//    not taken for a comment; a wrong line of the text is refused, and the error names it
//  * lines_bake: a map with lines, buildings and poles bakes into a layer per line after its ground, then what
//    stands, then the poles; every frame of the baked map is the map drawn whole (render_map) at every size;
//    the tiles of a line layer are those of its drawer, and of the static set; no thing stands on a line or at a
//    pole; the JSON names the layers of lines and their tiles' shapes and fittings, the map for Tiled has them
//  * lines_poles: poles stand at the points of their path and every few tiles between; a path off the map or a
//    pole on a building is refused; a pole stands some seven tiles high on the screen, its wires hang between the
//    poles, and its shadow falls on the ground to the right, in two steps
//  * lines_scenes: the sample maps with lines (the village, the town, the works, the station, the mine) for
//    several seeds: their lines keep to their ground, every layer has a line, and the map baked is the map drawn
//    whole; the mine has a line of poles from north to south, and no pole stands on its rails
#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// A field and a lane: grass with a dirt road, a picket garden, a wall, a conduit (it moves), a house and poles.
const char* const kFarm =
    "view top\n"
    "biome temperate\n"
    "seed 5\n"
    "style classic\n"
    "weather 1\n"
    "building house 7 0 5 5\n"
    "poles 1 5 11 5\n"
    "layer top\n"
    "4444444444444\n"
    "4444444444444\n"
    "4444444444444\n"
    "4444444444444\n"
    "4444444444444\n"
    "4444444444444\n"
    "3333333333333\n"
    "3333333333333\n"
    "4444444444444\n"
    "4444444444444\n"
    "4444444444444\n"
    "# a garden of pickets\n"
    "lines fence pickets\n"
    "#####.......\n"
    "#...#.......\n"
    "#...#.......\n"
    "##.##.......\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "lines wall\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "######.#####\n"
    "#..........#\n"
    "#..........#\n"
    "lines conduit\n"
    "............\n"
    ".....##.....\n"
    "......#.....\n"
    "......#.....\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n"
    "............\n";

}  // namespace

TEST_SUITE(lines_text) {
    MapSpec spec;
    std::string error;
    const bool ok = read_map(kFarm, spec, error);
    CHECK(ok, "the farm does not read: %s", error.c_str());
    if (!ok) return;
    CHECK(spec.W == 12 && spec.H == 10 && spec.lines.size() == 3 && spec.poles.size() == 1 && spec.buildings.size() == 1, "the farm reads as %d x %d with %zu lines",
          spec.W, spec.H, spec.lines.size());
    CHECK(spec.lines[0].kind == "fence" && spec.lines[0].design == 1 && spec.lines[1].kind == "wall" && spec.lines[1].design == 0 && spec.lines[2].kind == "conduit",
          "the farm's lines are of other kinds");
    // the row "#####......." is a row of the line, not a comment
    CHECK(spec.lines[0].on[0] == 1 && spec.lines[0].on[4] == 1 && spec.lines[0].on[5] == 0 && spec.lines[0].on[12] == 1, "the first rows of the fence are read wrongly");
    CHECK(spec.poles[0].points == (std::vector<std::pair<int, int>>{{1, 5}, {11, 5}}), "the poles are read wrongly");
    // written and read back, the same map
    const std::string text = write_map(spec);
    MapSpec back;
    const bool again = read_map(text, back, error);
    CHECK(again, "the farm does not read back: %s", error.c_str());
    if (again) {
        bool same = back.lines.size() == spec.lines.size() && back.poles == spec.poles && back.buildings == spec.buildings && back.layers[0].ground == spec.layers[0].ground;
        for (std::size_t k = 0; same && k < spec.lines.size(); ++k)
            same = back.lines[k].kind == spec.lines[k].kind && back.lines[k].design == spec.lines[k].design && back.lines[k].on == spec.lines[k].on;
        CHECK(same, "the farm reads back as another map");
    }
    CHECK(has(text, "lines fence pickets\n#####.......\n") && has(text, "poles 1 5 11 5\n"), "the farm as text");
    // wrong lines are refused, and named
    struct Wrong {
        const char* text;
        int line;
        const char* says;
    };
    const std::string head = "view top\nlayer top\n44444\n44444\n44444\n";  // a map of 4 x 2 tiles; its rows are lines 3 to 5
    const Wrong wrong[] = {
        {"lines hedge\n####\n####\n", 6, "no kind of line called 'hedge'"},
        {"lines fence wire\n####\n####\n", 6, "has no design 'wire'"},
        {"lines fence\n###\n####\n", 7, "has 3 tiles, the map is 4 tiles wide"},
        {"lines fence\n####\n####\n....\n", 9, "a row too many"},
        {"lines fence\n####\n", 6, "has 1 rows of tiles; the map is 2 tiles high"},
        {"lines fence\n#.#.\n....\n", 6, "with no neighbour on the line"},
        {"lines fence\n####\n####\nlayer top\n", 9, "the layers of ground come before the lines"},
        {"lines fence\nx###\n", 7, "is not a row of a line"},
        {"poles 1 1 3\n", 6, "two points at least"},
        {"poles 1 1 9 1\n", 6, "does not lie on the map"},
        {"poles 1 1 1 1\n", 6, "twice in a row"},
    };
    for (const Wrong& w : wrong) {
        MapSpec s;
        std::string e;
        const bool read = read_map(head + w.text, s, e);
        CHECK(!read && has(e, w.says) && e.rfind("line " + std::to_string(w.line) + ":", 0) == 0, "the map ending \"%s\" is %s (%s)", w.text,
              read ? "read" : "refused, but not as it should be", e.c_str());
    }
    {
        // lines come after the ground; a pole may not stand on a building
        MapSpec s;
        std::string e;
        CHECK(!read_map("view top\nlines fence\n##\n", s, e) && has(e, "line 2:") && has(e, "after the layer of ground"), "lines before the ground: %s", e.c_str());
        CHECK(!read_map("view top\nbuilding house 1 1 4 4\npoles 2 2 5 2\nlayer town\n2222222\n2222222\n2222222\n2222222\n2222222\n2222222\n", s, e) &&
                  has(e, "line 3:") && has(e, "stands on the house"),
              "a pole on a house: %s", e.c_str());
        CHECK(!read_map("view side\nlayer side\n11\n11\nlines fence\n#\n", s, e) && has(e, "line 5:"), "lines in a side view: %s", e.c_str());
    }
}

TEST_SUITE(lines_bake) {
    MapSpec spec;
    std::string error;
    CHECK(read_map(kFarm, spec, error), "the farm does not read: %s", error.c_str());
    for (const int T : tile_sizes()) {
        spec.tile = T;
        CHECK(check_map(spec, error), "the farm at %d is refused: %s", T, error.c_str());
        const Baked b = bake(spec);
        // the layers: the ground, a layer per line, the buildings, the poles; the things after them all
        const bool order = b.layers.size() == 6 && !b.layers[0].is_line && b.layers[1].is_line && b.layers[1].name == "fence" && b.layers[2].name == "wall" &&
                           b.layers[3].name == "conduit" && b.layers[4].whole && b.layers[4].name == "standing" && b.layers[5].poles && b.layers[5].name == "poles";
        CHECK(order, "at %d: the farm bakes into %zu layers, not ground, fence, wall, conduit, standing and poles", T, b.layers.size());
        CHECK(b.frames == kLineFrames && (b.things_after < 0 || b.things_after == static_cast<int>(b.layers.size()) - 1), "at %d: %d frames, things after layer %d", T, b.frames,
              b.things_after);
        for (const int f : {0, 3, 7}) {
            const long diff = differing_pixels(b.picture(f), render_map(spec, f));
            CHECK(diff == 0, "at %d, frame %d: the farm baked differs from the farm drawn whole in %ld pixels", T, f, diff);
        }
        if (!order) continue;
        // the tiles of a line layer are the drawer's (and so the static set's), in every frame
        for (std::size_t k = 0; k < spec.lines.size(); ++k) {
            const BakedLayer& layer = b.layers[1 + k];
            LineLook look;
            look.kind = spec.lines[k].kind;
            look.design = spec.lines[k].design;
            look.tint = tint_of(spec);
            look.weather = spec.weather;
            look.tile = T;
            look.seed = spec.seed;
            LineDrawer d(look);
            int wrong = 0;
            for (std::size_t t = 0; t < layer.tiles.size(); ++t)
                for (std::size_t f = 0; f < layer.tiles[t].cells.size(); ++f) {
                    const int c = layer.tiles[t].cells[f];
                    Image cut;
                    cut.resize(T, T);
                    for (int y = 0; y < T; ++y) std::memcpy(cut.pixel(0, y), layer.sheet.pixel((c % layer.columns) * T, (c / layer.columns) * T + y), static_cast<std::size_t>(T) * 4);
                    wrong += cut.rgba != d.tile(layer.line[t], static_cast<int>(f)).rgba;
                }
            CHECK(wrong == 0 && layer.line.size() == layer.tiles.size(), "at %d, the line %s: %d of its baked tiles are not the drawer's", T, layer.name.c_str(), wrong);
            // every place of the line has a tile, every other none
            const LineGrid g = line_grid(spec, k);
            int places = 0;
            for (int j = 0; j < spec.H; ++j)
                for (int i = 0; i < spec.W; ++i) {
                    const int idx = layer.index[static_cast<std::size_t>(j) * spec.W + i];
                    places += (idx >= 0) != g.at(i, j) || (idx >= 0 && !(layer.line[static_cast<std::size_t>(idx)] == g.tile(i, j)));
                }
            CHECK(places == 0, "at %d, the line %s: %d places hold the wrong tile", T, layer.name.c_str(), places);
        }
        // the files
        const std::string json = baked_json(b, "farm"), tmx = baked_tmx(b, "farm");
        CHECK(has(json, "\"kind\": \"lines\"") && has(json, "\"line\": \"fence\"") && has(json, "\"design\": \"pickets\"") && has(json, "{\"mask\": 6, \"variant\": 0") &&
                  has(json, "\"kind\": \"poles\"") && has(json, "\"poles\": [\n    {\"points\": [[1, 5], [11, 5]]"),
              "at %d: the JSON does not tell of the lines and poles", T);
        CHECK(has(tmx, "name=\"fence\"") && has(tmx, "name=\"conduit\"") && has(tmx, "name=\"poles\"") && has(tmx, "farm_wall.tsx"), "at %d: the map for Tiled lacks layers", T);
        // the conduit moves: its tiles have eight frames, the tileset its animations
        CHECK(b.layers[3].tiles.size() > 0 && b.layers[3].tiles[0].cells.size() == static_cast<std::size_t>(kLineFrames) && has(baked_tsx(b, 3, "farm"), "<animation>"),
              "at %d: the conduit does not move", T);
    }
    // no thing stands on a line or by a pole
    spec.tile = 32;
    spec.details = 3;
    const Baked d = bake(spec);
    int on_line = 0;
    for (const BakedPlaced& p : d.placed) {
        const BakedThing& t = d.thing[static_cast<std::size_t>(p.thing)];
        const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y, x1 = x0 + t.w, y1 = y0 + t.h;
        for (const MapLines& l : spec.lines)
            for (int j = std::max(0, y0 / 32); j <= std::min(spec.H - 1, (y1 - 1) / 32); ++j)
                for (int i = std::max(0, x0 / 32); i <= std::min(spec.W - 1, (x1 - 1) / 32); ++i) on_line += l.on[static_cast<std::size_t>(j) * spec.W + i] != 0;
    }
    CHECK(!d.placed.empty() && on_line == 0, "%zu things placed, %d of them on a tile of a line", d.placed.size(), on_line);
    CHECK(differing_pixels(d.picture(5), render_map(spec, 5)) == 0, "the farm with things, frame 5: baked and drawn whole differ");
}

TEST_SUITE(lines_poles) {
    const PoleLine line{{{1, 8}, {13, 8}, {13, 2}}};
    const std::vector<std::pair<int, int>> sites = pole_sites(line);
    CHECK(sites.size() >= 4 && sites.front() == line.points[0] && sites.back() == line.points[2] &&
              std::find(sites.begin(), sites.end(), std::make_pair(13, 8)) != sites.end(),
          "%zu poles, not at the points of the path", sites.size());
    for (std::size_t k = 0; k + 1 < sites.size(); ++k) {
        const int dx = sites[k + 1].first - sites[k].first, dy = sites[k + 1].second - sites[k].second;
        CHECK(dx * dx + dy * dy <= 64 && dx * dx + dy * dy >= 9, "poles %zu and %zu stand %d, %d apart", k, k + 1, dx, dy);
    }
    std::string why;
    CHECK(!check_poles(PoleLine{{{1, 1}}}, 16, 12, why) && has(why, "two points"), "one point: %s", why.c_str());
    CHECK(!check_poles(PoleLine{{{1, 1}, {16, 1}}}, 16, 12, why) && has(why, "does not lie on the map"), "off the map: %s", why.c_str());
    for (const int T : tile_sizes()) {
        const Image img = draw_poles({PoleLine{{{2, 10}, {10, 10}}}}, 16, 12, Tint{0, 1, 0}, 1, 0, T);
        CHECK(img.width == 16 * T && img.height == 12 * T, "at %d: the poles are drawn on %d x %d", T, img.width, img.height);
        // the pole at (2, 10): solid from its foot up some seven tiles; its shadow to the right of its foot
        const int fx = 2 * T + T / 2, fy = 10 * T + T / 2;
        int high = 0;
        while (fy - high - 1 >= 0 && (img.get(fx, fy - high - 1) >> 24) == 255) ++high;
        CHECK(high >= 6 * T && high <= 8 * T, "at %d: the pole stands %d pixels high (%.1f tiles)", T, high, static_cast<double>(high) / T);
        int shade = 0;
        for (int k = 2; k < T; ++k) {
            const uint32_t a = img.get(fx + k, fy + k / 2) >> 24;
            shade += a > 0 && a < 255;
        }
        CHECK(shade > T / 3, "at %d: %d pixels of shadow down and to the right of the pole's foot", T, shade);
        // a wire between the poles: something drawn high up halfway between them
        bool wire = false;
        for (int y = 0; y < fy - 4 * T && !wire; ++y) wire = (img.get(6 * T + T / 2, y) >> 24) == 255;
        CHECK(wire, "at %d: no wire halfway between the poles", T);
    }
    // a map with poles alone bakes into a layer of them, the map baked is the map drawn whole
    MapSpec spec;
    spec.W = 14;
    spec.H = 10;
    spec.seed = 3;
    spec.details = 1;
    spec.layers = {{"top", std::vector<uint8_t>(static_cast<std::size_t>(15 * 11), 4)}};
    spec.poles = {PoleLine{{{1, 8}, {12, 8}}}};
    CHECK(check_map(spec, why), "poles on grass are refused: %s", why.c_str());
    const Baked b = bake(spec);
    CHECK(b.layers.size() == 2 && b.layers[1].poles && differing_pixels(b.picture(0), render_map(spec, 0)) == 0, "a map with poles: %zu layers, or baked and drawn whole differ",
          b.layers.size());
    const std::vector<Box> keep = pole_keep_out(spec.poles);
    int near = 0;
    for (const BakedPlaced& p : b.placed)
        for (const auto& [i, j] : pole_sites(spec.poles[0])) near += std::abs(p.x - (i * 32 + 16)) < 8 && p.y > j * 32 && p.y < j * 32 + 32;
    CHECK(!keep.empty() && near == 0, "%d things stand at the foot of a pole", near);
}

TEST_SUITE(lines_scenes) {
    struct Want {
        const char* scene;
        std::vector<std::string> kinds;
        bool poles;
    };
    const Want wants[] = {{"village", {"fence", "fence", "wall"}, false},
                          {"town", {"railing", "fence"}, false},
                          {"works", {"railing", "pipe"}, true},
                          {"station", {"conduit"}, false},
                          {"mine", {"rails"}, true}};
    for (const Want& w : wants)
        for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL}) {
            MapSpec spec;
            CHECK(sample_map(w.scene, seed, spec), "no sample %s", w.scene);
            std::string why;
            CHECK(check_map(spec, why), "%s, seed %d: %s", w.scene, static_cast<int>(seed), why.c_str());
            CHECK(spec.lines.size() == w.kinds.size() && spec.poles.empty() != w.poles, "%s, seed %d: %zu lines, %zu lines of poles", w.scene, static_cast<int>(seed),
                  spec.lines.size(), spec.poles.size());
            for (std::size_t k = 0; k < spec.lines.size() && k < w.kinds.size(); ++k) {
                long tiles = 0;
                for (const uint8_t v : spec.lines[k].on) tiles += v;
                CHECK(spec.lines[k].kind == w.kinds[k] && tiles >= 3, "%s, seed %d: line %zu is a %s of %ld tiles", w.scene, static_cast<int>(seed), k, spec.lines[k].kind.c_str(),
                      tiles);
            }
            if (seed > 1) continue;
            // the map baked is the map drawn whole (the larger maps on smaller tiles, to be quick)
            const bool large = spec.W * spec.H > 500;
            if (large) spec.tile = 16;
            const Baked b = bake(spec);
            for (const int f : {0, 5}) {
                if (f > 0 && b.frames < 2) break;
                const long diff = differing_pixels(b.picture(f), render_map(spec, f));
                CHECK(diff == 0, "%s at %d, seed %d, frame %d: baked and drawn whole differ in %ld pixels", w.scene, spec.tile, static_cast<int>(seed), f, diff);
            }
        }
    // the lines keep to their grounds: the town's railing to the edge of the quay, the mine's rails off the mesa
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL}) {
        MapSpec spec;
        sample_map("town", seed, spec);
        const TileMap m = tile_map(spec, 0);
        int off = 0;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i)
                if (spec.lines[0].on[static_cast<std::size_t>(j) * spec.W + i]) off += m.get(i, j) != 3 || m.get(i + 1, j) != 0 || m.get(i, j + 1) != 3 || m.get(i + 1, j + 1) != 0;
        CHECK(off == 0, "town seed %d: %d tiles of the railing are not on the edge of the quay", static_cast<int>(seed), off);
        sample_map("mine", seed, spec);
        const TileMap mine = tile_map(spec, 0);
        off = 0;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i)
                if (spec.lines[0].on[static_cast<std::size_t>(j) * spec.W + i])
                    for (int c = 0; c < 4; ++c) off += mine.get(i + c % 2, j + c / 2) == 4;
        CHECK(off == 0, "mine seed %d: %d corners of the rails on the mesa", static_cast<int>(seed), off);
        // the mine's poles: one line of them from north to south, and none of them on a tile of the rails
        int on_rails = 0, north_south = 0;
        for (const PoleLine& line : spec.poles) {
            north_south += line.points.size() == 2 && line.points[0].first == line.points[1].first;
            for (const auto& [i, j] : pole_sites(line)) on_rails += spec.lines[0].on[static_cast<std::size_t>(j) * spec.W + i] != 0;
        }
        CHECK(north_south == 1 && on_rails == 0, "mine seed %d: %d lines of poles from north to south, %d poles on the rails", static_cast<int>(seed), north_south, on_rails);
    }
}
