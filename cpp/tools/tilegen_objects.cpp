// tilegen: objects that stand among the buildings (`tilegen objects`): a sheet
// per kind with every choice, at 32, 24 and 16 pixels in four worlds and two
// styles; every kind before and after the view of what stands (the ground in
// full, then tops at a half) at 32; contact sheets of generated machines over
// many seeds and sizes, at 32 and at 16 pixels, of the works and of the
// station; the sample maps that have objects; the loops of the lamps at dusk,
// of a boiler's steam, of an engine, of the lights of racks, the light of an
// antenna, the arcs of a coil and the cores of machines of the station.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "spritegen/png.hpp"
#include "spritegen/tiles.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace tilegen_tool {

namespace {

// The worlds of the sheets: those of the lines' sheets.
struct World {
    const char* biome;
    int64_t style;
    int weather;
};
const World kWorlds[] = {{"temperate", 0, 0}, {"autumn", 0, 1}, {"frost", 5, 1}, {"twilight", 5, 2}};

Building object(const char* kind, int x, int y, int w, int h, std::initializer_list<std::pair<const char*, const char*>> choices, uint64_t seed) {
    Building b;
    b.kind = kind;
    b.x = x, b.y = y, b.w = w, b.h = h;
    b.seed = seed;
    for (const auto& [key, value] : choices) {
        int* field = object_choice(b, key);
        if (!field) fail(std::string("no choice ") + key + " of a " + kind);
        for (const BuildingChoice& c : object_choices(kind))
            if (std::string(c.key) == key)
                for (std::size_t v = 0; v < c.values.size(); ++v)
                    if (std::string(c.values[v]) == value) *field = static_cast<int>(v);
        if (*field < 0) fail(std::string("no ") + key + " " + value + " of a " + kind);
    }
    return b;
}

// A kind and its choices, in a row on a patch of ground.
struct Show {
    const char* kind;
    int W, H;
    const char* stack;
    uint8_t ground;
    std::vector<Building> objects;
    std::string what;  // the choices, in order
};

std::vector<Show> shows(uint64_t seed) {
    std::vector<Show> out;
    {
        Show s{"crate", 13, 6, "works", 2, {}, "boards: 1, 2 and 3 stacked; bound with iron: 1, 2 and 3"};
        int x = 1;
        for (const char* make : {"boards", "iron"})
            for (const char* stack : {"1", "2", "3"}) {
                s.objects.push_back(object("crate", x, 4, 1, 1, {{"make", make}, {"stack", stack}}, seed * 31 + static_cast<uint64_t>(x)));
                x += 2;
            }
        out.push_back(s);
    }
    {
        Show s{"barrel", 13, 6, "works", 2, {}, "staves: one, two; drums: one, two, and painted green, blue, red, ochre"};
        const struct {
            const char* make;
            const char* count;
            const char* paint;
        } kinds[] = {{"staves", "1", "green"}, {"staves", "2", "green"}, {"drum", "1", "green"}, {"drum", "2", "blue"}, {"drum", "1", "red"}, {"drum", "1", "ochre"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("barrel", x, 4, 1, 1, {{"make", k.make}, {"count", k.count}, {"paint", k.paint}}, seed * 37 + static_cast<uint64_t>(x)));
            x += 2;
        }
        out.push_back(s);
    }
    {
        Show s{"lamp", 7, 6, "town", 2, {}, "a lantern on an iron post; an electric lamp"};
        s.objects.push_back(object("lamp", 1, 4, 1, 1, {{"make", "lantern"}}, seed * 41 + 1));
        s.objects.push_back(object("lamp", 4, 4, 1, 1, {{"make", "electric"}}, seed * 41 + 2));
        out.push_back(s);
    }
    {
        Show s{"sign", 16, 6, "town", 2, {}, "an arrow east, west; bars; blank: on one post and on two"};
        const struct {
            const char* shows;
            const char* points;
            int w;
            const char* paint;
        } kinds[] = {{"arrow", "east", 1, "green"}, {"arrow", "west", 2, "blue"}, {"bars", "east", 1, "red"}, {"bars", "east", 2, "ochre"},
                     {"blank", "east", 1, "blue"},  {"blank", "east", 2, "green"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("sign", x, 4, k.w, 1, {{"shows", k.shows}, {"points", k.points}, {"paint", k.paint}}, seed * 43 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        out.push_back(s);
    }
    {
        Show s{"boiler", 27, 7, "works", 2, {}, "riveted, an iron stack, the fire west; lagged, brick, east; small and large: at 2 x 1, 3 x 1, 4 x 1"};
        const struct {
            int w;
            const char* make;
            const char* stack;
            const char* fire;
            const char* size;
        } kinds[] = {{3, "riveted", "iron", "west", "small"}, {3, "lagged", "brick", "east", "small"}, {2, "riveted", "brick", "east", "small"},
                     {4, "lagged", "iron", "west", "small"},  {2, "lagged", "iron", "west", "large"},  {4, "riveted", "brick", "east", "large"},
                     {3, "riveted", "iron", "east", "large"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("boiler", x, 5, k.w, 1, {{"make", k.make}, {"stack", k.stack}, {"fire", k.fire}, {"size", k.size}}, seed * 53 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"tank", 21, 8, "works", 2, {}, "2, 3 and 4 m high; flat, cone, dome; green, blue, red, ochre; 1 x 1 to 3 x 2"};
        const struct {
            int w, h;
            const char* high;
            const char* roof;
            const char* paint;
        } kinds[] = {{1, 1, "2", "flat", "green"}, {2, 1, "3", "cone", "blue"}, {3, 2, "4", "dome", "red"}, {2, 1, "4", "flat", "ochre"}, {1, 1, "3", "dome", "blue"},
                     {3, 1, "2", "cone", "green"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("tank", x, 7 - k.h, k.w, k.h, {{"high", k.high}, {"roof", k.roof}, {"paint", k.paint}}, seed * 59 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"engine", 15, 5, "works", 2, {}, "a bed of stone, the wheel east; of iron, west; at 3 x 1 and 2 x 1"};
        const struct {
            int w;
            const char* bed;
            const char* wheel;
            const char* paint;
        } kinds[] = {{3, "stone", "east", "green"}, {2, "iron", "west", "red"}, {3, "iron", "east", "blue"}, {2, "stone", "west", "ochre"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("engine", x, 3, k.w, 1, {{"bed", k.bed}, {"wheel", k.wheel}, {"paint", k.paint}}, seed * 61 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"machine", 20, 6, "works", 2, {}, "a box, an upright drum, a drum lying; iron, copper, brass; green, blue, red, ochre"};
        const struct {
            int w, h;
            const char* body;
            const char* metal;
            const char* paint;
        } kinds[] = {{2, 1, "box", "iron", "green"}, {2, 1, "upright", "copper", "blue"}, {3, 1, "lying", "brass", "red"}, {4, 2, "box", "copper", "ochre"},
                     {1, 1, "upright", "iron", "red"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("machine", x, 5 - k.h, k.w, k.h, {{"body", k.body}, {"metal", k.metal}, {"paint", k.paint}}, seed * 67 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"console", 22, 6, "station", 1, {}, "one wide screen, a row; text, a trace, a grid; cyan, amber, lime; light and dark; small and large: at 1 x 1, 2 x 1, 3 x 1"};
        const struct {
            int w;
            const char* screens;
            const char* shows;
            const char* light;
            const char* make;
            const char* size;
        } kinds[] = {{1, "row", "text", "cyan", "light", "small"},  {2, "wide", "trace", "amber", "dark", "small"}, {3, "row", "grid", "lime", "light", "small"},
                     {1, "wide", "grid", "amber", "light", "large"}, {2, "row", "text", "lime", "dark", "large"},    {3, "wide", "text", "cyan", "dark", "large"},
                     {2, "row", "trace", "cyan", "light", "small"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("console", x, 4, k.w, 1, {{"screens", k.screens}, {"shows", k.shows}, {"light", k.light}, {"make", k.make}, {"size", k.size}},
                                       seed * 79 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"rack", 22, 6, "station", 1, {}, "rule 30, rule 110; cyan, amber, lime; doors solid, mesh; light and dark: at 1 x 1 to 4 x 1"};
        const struct {
            int w;
            const char* rule;
            const char* light;
            const char* doors;
            const char* make;
        } kinds[] = {{1, "30", "cyan", "solid", "light"}, {2, "110", "amber", "mesh", "dark"}, {3, "30", "lime", "mesh", "light"},
                     {4, "110", "cyan", "solid", "dark"}, {4, "30", "amber", "solid", "light"}, {2, "30", "lime", "mesh", "dark"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("rack", x, 4, k.w, 1, {{"rule", k.rule}, {"light", k.light}, {"doors", k.doors}, {"make", k.make}}, seed * 83 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"antenna", 20, 8, "station", 1, {}, "a lattice mast, a whip, an array of rods; a red light, amber; plain, in bands: at 1 x 1 and 2 x 1"};
        const struct {
            int w;
            const char* make;
            const char* light;
            const char* paint;
        } kinds[] = {{2, "mast", "red", "bands"}, {1, "mast", "amber", "plain"}, {1, "whip", "red", "plain"},
                     {2, "whip", "amber", "bands"}, {1, "array", "red", "plain"}, {2, "array", "amber", "bands"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("antenna", x, 6, k.w, 1, {{"make", k.make}, {"light", k.light}, {"paint", k.paint}}, seed * 89 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"coil", 15, 7, "station", 1, {}, "a base of plating, a drum; wound with copper, brass; arcs cyan, white: at 1 x 1 and 2 x 1"};
        const struct {
            int w;
            const char* base;
            const char* wire;
            const char* arcs;
        } kinds[] = {{1, "box", "copper", "cyan"}, {2, "drum", "brass", "white"}, {1, "drum", "copper", "white"}, {2, "box", "copper", "cyan"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("coil", x, 5, k.w, 1, {{"base", k.base}, {"wire", k.wire}, {"arcs", k.arcs}}, seed * 97 + static_cast<uint64_t>(x)));
            x += k.w + 2;
        }
        s.W = x;
        out.push_back(s);
    }
    {
        Show s{"goods", 18, 5, "works", 2, {}, "1 x 1, 2 x 1, 3 x 1 (two rows of cells of a metre to a tile); highest 3, 2, 3, 1, 3"};
        const struct {
            int w;
            const char* high;
        } kinds[] = {{1, "3"}, {2, "2"}, {3, "3"}, {2, "1"}, {3, "3"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("goods", x, 3, k.w, 1, {{"high", k.high}}, seed * 47 + static_cast<uint64_t>(x)));
            x += k.w + 1;
        }
        out.push_back(s);
    }
    return out;
}

Image shown(const Show& s, const World& w, int T, uint64_t seed, int frame = 0) {
    MapSpec spec;
    spec.W = s.W;
    spec.H = s.H;
    spec.tile = T;
    spec.seed = seed;
    spec.biome = w.biome;
    spec.style = w.style;
    spec.weather = w.weather;
    spec.details = 0;
    spec.layers = {{s.stack, std::vector<uint8_t>(static_cast<std::size_t>((s.W + 1) * (s.H + 1)), s.ground)}};
    spec.objects = s.objects;
    std::string error;
    if (!check_map(spec, error)) fail(std::string("the sheet of ") + s.kind + ": " + error);
    return render_map(spec, frame);
}

// An object on a patch of its ground at 32 pixels, drawn in the first view (the ground in full, as everything that
// stood was seen at first) or in the view of what stands (tops at a half), its rectangle at the same place in both: the
// patch reaches a tile beyond its rectangle to the west and the south, as far as its shadow may fall to the east, and
// above it as far as its kind reaches and again as far as the rectangle is deep (where the first view shows it).
Image on_its_ground(const Building& b, const World& w, const char* stack, uint8_t ground, uint64_t seed, bool first) {
    const int T = 32, M = object_reach(b.kind, T), up = M + T * b.h;
    const int side = 1, east = std::max(1, (2 * M / 5 + T - 1) / T), top = (up + T - 1) / T;
    MapSpec spec;
    spec.W = b.w + side + east;
    spec.H = b.h + top + 1;
    spec.tile = T;
    spec.seed = seed;
    spec.biome = w.biome;
    spec.style = w.style;
    spec.weather = w.weather;
    spec.details = 0;
    spec.layers = {{stack, std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), ground)}};
    Image patch = render_map(spec, 0);
    Building at = b;
    at.x = side, at.y = top;  // (its place on the patch; the seed is its own)
    const Tint tint{find_biome(w.biome), seed, w.style};
    if (first) over_at(patch, draw_object_first_view(at, tint, seed, w.weather, 0, T), side * T - up, top * T - up);
    else over_at(patch, draw_object(at, tint, seed, w.weather, 0, T), side * T - M, top * T - M);
    return patch;
}

}  // namespace

void run_objects(const Options& o) {
    const uint64_t seed = o.seed;
    const std::string dir = o.out + "/";
    SheetOptions so;
    so.zoom = 2;
    so.text_scale = 1;
    so.gap = 10;
    so.columns = 4;
    // Every kind with all its choices: at the three sizes, in four worlds and two styles.
    for (const Show& s : shows(seed)) {
        std::vector<SheetItem> items;
        for (const int T : tile_sizes())
            for (const World& w : kWorlds) {
                const Tint tint{find_biome(w.biome), seed, w.style};
                const std::string style = w.style == 0 ? "classic" : "style " + std::to_string(w.style) + ": " + style_name(style_of(tint));
                items.push_back({shown(s, w, T, seed), {std::to_string(T) + " px, " + w.biome + ", weather " + std::to_string(w.weather), style},
                                 T == 16 ? 4 : (T == 24 ? 3 : 2)});
            }
        const ObjectKind* kind = find_object_kind(s.kind);
        const std::string name = std::string("objects_") + s.kind;
        save(dir + name + ".png", make_sheet(std::string(s.kind) + ": " + kind->note + " (" + s.what + ")", items, so));
        std::printf("%s.png  %zu pictures\n", name.c_str(), items.size());
    }
    // Every kind before and after the view of what stands, at 32 pixels: each object drawn as everything that stood was
    // seen at first (the ground in full) and with its tops at a half, on a patch of its ground, its rectangle at the
    // same place in both.
    {
        const struct {
            Building b;
            const char* stack;
            uint8_t ground;
        } kShow[] = {
            {object("crate", 0, 0, 1, 1, {{"make", "boards"}, {"stack", "2"}}, seed * 31 + 1), "works", 2},
            {object("barrel", 0, 0, 1, 1, {{"make", "drum"}, {"count", "2"}, {"paint", "blue"}}, seed * 37 + 1), "works", 2},
            {object("lamp", 0, 0, 1, 1, {{"make", "lantern"}}, seed * 41 + 1), "town", 2},
            {object("sign", 0, 0, 2, 1, {{"shows", "arrow"}, {"points", "east"}, {"paint", "blue"}}, seed * 43 + 1), "town", 2},
            {object("goods", 0, 0, 3, 1, {{"high", "3"}}, seed * 47 + 1), "works", 2},
            {object("boiler", 0, 0, 4, 1, {{"make", "riveted"}, {"stack", "brick"}, {"fire", "west"}, {"size", "large"}}, seed * 53 + 1), "works", 2},
            {object("tank", 0, 0, 2, 1, {{"high", "3"}, {"roof", "dome"}, {"paint", "red"}}, seed * 59 + 1), "works", 2},
            {object("engine", 0, 0, 3, 1, {{"bed", "stone"}, {"wheel", "east"}, {"paint", "green"}}, seed * 61 + 1), "works", 2},
            {object("machine", 0, 0, 2, 1, {{"body", "upright"}, {"metal", "copper"}, {"paint", "blue"}}, seed * 67 + 1), "works", 2},
            {object("machine", 0, 0, 3, 1, {{"body", "box"}, {"metal", "iron"}, {"paint", "ochre"}}, seed * 67 + 2), "works", 2},
            {object("console", 0, 0, 2, 1, {{"screens", "row"}, {"shows", "grid"}, {"light", "lime"}, {"size", "large"}}, seed * 79 + 1), "station", 1},
            {object("rack", 0, 0, 3, 1, {{"rule", "30"}, {"light", "cyan"}}, seed * 83 + 1), "station", 1},
            {object("antenna", 0, 0, 2, 1, {{"make", "mast"}, {"paint", "bands"}}, seed * 89 + 1), "station", 1},
            {object("coil", 0, 0, 2, 1, {{"arcs", "cyan"}}, seed * 97 + 1), "station", 1},
            {object("machine", 0, 0, 3, 1, {{"make", "station"}, {"body", "lying"}, {"paint", "green"}}, seed * 101 + 1), "station", 1},
        };
        const World day{"temperate", 0, 1};
        std::vector<SheetItem> items;
        for (const auto& k : kShow) {
            std::string what = std::string(k.b.kind) + " " + std::to_string(k.b.w) + " x " + std::to_string(k.b.h);
            items.push_back({on_its_ground(k.b, day, k.stack, k.ground, seed, true), {what, "before: the ground in full"}, 0});
            items.push_back({on_its_ground(k.b, day, k.stack, k.ground, seed, false), {what, "after: tops at a half"}, 0});
        }
        SheetOptions vo = so;
        vo.zoom = 1;
        vo.columns = 6;
        save(dir + "objects_views.png",
             make_sheet("Every kind before and after the view of what stands, at 32 pixels: the ground in full, then tops at a half (its rectangle where it was)", items, vo));
        std::printf("objects_views.png  %zu pictures, before and after\n", items.size());
    }
    // Generated machines over many seeds and sizes, each on a patch of concrete (the works) or of plating (the station),
    // at 32 and at 16 pixels; those of the station by day and, every fourth, at dusk.
    for (const bool station : {false, true}) {
        const std::pair<int, int> sizes[] = {{2, 1}, {1, 1}, {3, 1}, {4, 1}, {2, 2}, {3, 2}, {4, 2}, {1, 2}, {3, 1}, {2, 1}};
        for (const int T : {32, 16}) {
            std::vector<SheetItem> items;
            for (int k = 0; k < 40; ++k) {
                const auto [w, h] = sizes[k % 10];
                Show s{"machine", w + 2, h + 4, station ? "station" : "works", static_cast<uint8_t>(station ? 1 : 2), {}, ""};
                if (station) s.objects.push_back(object("machine", 1, 3, w, h, {{"make", "station"}}, seed * 1000 + static_cast<uint64_t>(k + 1)));
                else s.objects.push_back(object("machine", 1, 3, w, h, {}, seed * 1000 + static_cast<uint64_t>(k + 1)));
                const Building settled = settled_object(s.objects[0], seed);
                std::string what;
                for (const BuildingChoice& c : object_choices("machine")) {
                    if (std::string(c.key) == "make") continue;
                    what += std::string(what.empty() ? "" : ", ") + c.values[static_cast<std::size_t>(object_choice(settled, c.key))];
                }
                const World world = station ? (k % 4 == 3 ? World{"twilight", 0, 1} : World{"temperate", 0, 1}) : kWorlds[k % 4 == 3 ? 1 : 0];
                items.push_back({shown(s, world, T, seed), {"seed " + std::to_string(settled.seed % 100000) + ", " + std::to_string(w) + " x " + std::to_string(h), what},
                                 T == 16 ? 2 : 1});
            }
            SheetOptions mo = so;
            mo.columns = 8;
            mo.zoom = 1;
            const std::string name = std::string(station ? "objects_station_machines" : "objects_machines") + (T == 32 ? "" : "_t16");
            const std::string title = station ? "Machines of the station (make station): 40 seeds and ten sizes, at " : "Generated machines: 40 seeds and ten sizes, at ";
            save(dir + name + ".png", make_sheet(title + std::to_string(T) + " pixels" + (T == 16 ? " (twice as large)" : "") + (station ? "; every fourth at dusk" : ""), items, mo));
            std::printf("%s.png  %zu machines\n", name.c_str(), items.size());
        }
    }
    // The sample maps with objects, at 32, 24 and 16 pixels.
    for (const char* scene : {"works", "town", "mine", "station"}) {
        MapSpec spec;
        if (!sample_map(scene, seed, spec)) continue;
        spec.style = 0;
        for (const int T : tile_sizes()) {
            spec.tile = T;
            const std::string name = std::string("objects_scene_") + scene + (T == 32 ? "" : "_t" + std::to_string(T));
            save(dir + name + ".png", render_map(spec, 0));
            std::printf("%s.png  %zu objects\n", name.c_str(), spec.objects.size());
        }
    }
    // The lamps at dusk in their loop: a lantern and an electric lamp by a street, at 32 pixels, twice as large.
    {
        Show s{"lamp", 7, 6, "town", 3, {}, ""};
        s.objects.push_back(object("lamp", 1, 4, 1, 1, {{"make", "lantern"}}, seed * 41 + 1));
        s.objects.push_back(object("lamp", 4, 4, 1, 1, {{"make", "electric"}}, seed * 41 + 2));
        const World dusk{"twilight", 0, 1};
        std::vector<Image> frames;
        for (int f = 0; f < kSmokeFrames; ++f) frames.push_back(upscale(shown(s, dusk, 32, seed, f), 2));
        save_animation(dir + "objects_lamps", frames, kFrameMs / 10);
        std::printf("objects_lamps.gif (and .png)  the lamps at dusk, %d frames\n", kSmokeFrames);
    }
    // A boiler letting off steam, and an engine turning, in their loops: at 32 pixels and at 16, twice as large.
    for (const char* kind : {"boiler", "engine"}) {
        const bool boiler = std::string(kind) == "boiler";
        Show s{kind, 11, boiler ? 6 : 5, "works", 2, {}, ""};
        if (boiler) {
            s.objects.push_back(object("boiler", 1, 5, 4, 1, {{"make", "riveted"}, {"stack", "iron"}, {"fire", "west"}, {"size", "large"}}, seed * 71 + 1));
            s.objects.push_back(object("boiler", 6, 5, 3, 1, {{"make", "lagged"}, {"stack", "brick"}, {"fire", "east"}, {"size", "small"}}, seed * 71 + 2));
        } else {
            s.objects.push_back(object("engine", 1, 3, 3, 1, {{"bed", "stone"}, {"wheel", "east"}, {"paint", "green"}}, seed * 73 + 1));
            s.objects.push_back(object("engine", 6, 3, 2, 1, {{"bed", "iron"}, {"wheel", "west"}, {"paint", "red"}}, seed * 73 + 2));
        }
        const World day{"temperate", 0, 1}, dusk{"twilight", 0, 1};
        for (const int T : {32, 16}) {
            std::vector<Image> frames;
            for (int f = 0; f < kSmokeFrames; ++f) {
                // by day, and (the boiler) at dusk, when its door glows
                const Image a = shown(s, day, T, seed, f);
                Image both = a;
                if (boiler) {
                    const Image b = shown(s, dusk, T, seed, f);
                    both.resize(a.width, a.height * 2);
                    blit(both, a, 0, 0);
                    blit(both, b, 0, a.height);
                }
                frames.push_back(upscale(both, T == 16 ? 4 : 2));
            }
            const std::string name = std::string("objects_") + kind + "_loop" + (T == 32 ? "" : "_t16");
            save_animation(dir + name, frames, kFrameMs / 10);
            std::printf("%s.gif (and .png)  %s in its loop, %d frames\n", name.c_str(), boiler ? "boilers letting off steam, by day and at dusk" : "engines turning", kSmokeFrames);
        }
    }
    // The loops of the station, by day and at dusk, at 32 pixels and at 16: the lights of racks (rule 30 and 110), the
    // light of an antenna, the arcs of coils, the cores of machines of the station.
    {
        struct Loop {
            const char* name;
            const char* what;
            int W, H;
            std::vector<Building> objects;
        };
        std::vector<Loop> loops;
        loops.push_back({"rack", "racks: their lights run by rule 30 and 110 on rings, a generation a frame, each row a generation on", 14, 4,
                         {object("rack", 1, 2, 3, 1, {{"rule", "30"}, {"light", "lime"}}, seed * 83 + 1), object("rack", 5, 2, 4, 1, {{"rule", "30"}, {"light", "amber"}}, seed * 83 + 2),
                          object("rack", 10, 2, 2, 1, {{"rule", "110"}, {"light", "cyan"}}, seed * 83 + 3), object("rack", 13, 2, 1, 1, {{"rule", "110"}, {"light", "lime"}}, seed * 83 + 4)}});
        loops.push_back({"antenna", "antennas: one light at the top that blinks", 10, 7,
                         {object("antenna", 1, 5, 2, 1, {{"make", "mast"}, {"paint", "bands"}}, seed * 89 + 1), object("antenna", 4, 5, 1, 1, {{"make", "whip"}}, seed * 89 + 2),
                          object("antenna", 6, 5, 2, 1, {{"make", "array"}, {"light", "amber"}}, seed * 89 + 3)}});
        loops.push_back({"coil", "coils: arcs grown by diffusion-limited aggregation, new each frame", 9, 6,
                         {object("coil", 1, 4, 2, 1, {{"arcs", "cyan"}}, seed * 97 + 1), object("coil", 5, 4, 1, 1, {{"arcs", "white"}}, seed * 97 + 2)}});
        loops.push_back({"core", "machines of the station: cores that glow by a cyclic automaton", 12, 5,
                         {object("machine", 1, 3, 2, 1, {{"make", "station"}, {"body", "box"}, {"paint", "blue"}}, seed * 101 + 11),
                          object("machine", 4, 3, 3, 1, {{"make", "station"}, {"body", "lying"}, {"paint", "green"}}, seed * 101 + 12),
                          object("machine", 8, 2, 3, 2, {{"make", "station"}, {"body", "upright"}, {"paint", "ochre"}, {"metal", "copper"}}, seed * 101 + 13)}});
        const World day{"temperate", 0, 1}, dusk{"twilight", 0, 1};
        for (const Loop& l : loops)
            for (const int T : {32, 16}) {
                Show s{l.name, l.W, l.H, "station", 1, l.objects, ""};
                std::vector<Image> frames;
                for (int f = 0; f < kSmokeFrames; ++f) {
                    const Image a = shown(s, day, T, seed, f), b = shown(s, dusk, T, seed, f);
                    Image both;
                    both.resize(a.width, a.height * 2);
                    blit(both, a, 0, 0);
                    blit(both, b, 0, a.height);
                    frames.push_back(upscale(both, T == 16 ? 4 : 2));
                }
                const std::string name = std::string("objects_") + l.name + "_loop" + (T == 32 ? "" : "_t16");
                save_animation(dir + name, frames, kFrameMs / 10);
                std::printf("%s.gif (and .png)  %s, by day and at dusk, %d frames\n", name.c_str(), l.what, kSmokeFrames);
            }
    }
}

}  // namespace tilegen_tool
