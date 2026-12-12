// tilegen: objects that stand among the buildings (`tilegen objects`): a sheet
// per kind with every choice, at 32, 24 and 16 pixels in four worlds and two
// styles; the sample maps that have objects; the loop of the lamps at dusk.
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
        Show s{"goods", 17, 6, "works", 2, {}, "1 x 1, 2 x 1, 3 x 1, 2 x 2, 3 x 2; highest 3, 2, 3, 2, 3"};
        const struct {
            int w, h;
            const char* high;
        } kinds[] = {{1, 1, "3"}, {2, 1, "2"}, {3, 1, "3"}, {2, 2, "2"}, {3, 2, "3"}};
        int x = 1;
        for (const auto& k : kinds) {
            s.objects.push_back(object("goods", x, 5 - k.h, k.w, k.h, {{"high", k.high}}, seed * 47 + static_cast<uint64_t>(x)));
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
    // The sample maps with objects, at 32, 24 and 16 pixels.
    for (const char* scene : {"works", "town", "mine"}) {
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
}

}  // namespace tilegen_tool
