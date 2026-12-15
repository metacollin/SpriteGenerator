// Golden table for the tiles: hashes of what the tile generator makes.
//
// The look of the tiles is still worked on, so this table is not frozen like
// the one of the classic sprites. It is there so that a change shows: a round
// of look work writes golden_tiles.inc anew (`spritegen_tests golden_tiles
// --print`) in a commit that says why, and the rows that change tell what the
// round touched. A change that should leave the pictures alone (a refactor,
// another compiler, another machine) must leave every row alone.
//
// The rows:
//   inks/<biome>                      every ramp of every material
//   tiles/<map>/...                   a map put together from its tiles, without the things: the eight sample
//                                     maps whole, and small maps of patches of all grounds of a stack
//                                     (patch.<stack>) in the biomes and the weather
//   things/<view>/<biome>             every thing of the detail layer: picture, foot, room
//   scatter/<map>/...                 where the things are put on those maps
//   set/...                           static sets: sheet, JSON, Tiled tileset
//   baked/...                         baked maps: sheets, tables and the files for Tiled
//   text/<map>/...                    the sample maps written as text
//   houses/..., buildings/...         houses of every plan, alone; the buildings of the sample maps that have them
//   architecture/<name>/...           architectures as records (see architecture.hpp): the record of every built-in
//                                     architecture and of three that seeds make, as text; three houses in each but
//                                     the classic one (those are the rows of houses) at 32 and at 16 pixels; a hall,
//                                     a town wall and a module in two of them; the town baked in one built-in
//                                     architecture and in one from a seed
//   styled/..., */styled.<map>/...    the same in styles (see style.hpp): the inks and the things of a few
//                                     styles, sample maps in the styles of their seeds, a baked map
//   lines/<map>/..., poles/<map>/...  the lines of a map drawn whole (see lines.hpp), and its poles
//   lineset/<kind>/...                static sets of lines: sheet, JSON, Tiled tileset with its edge set
//   objects/<kind>/..., standing/...  every object kind in its choices (boilers, tanks, engines and generated
//                                     machines, of the works and of the station; consoles, racks, antennas, coils),
//                                     and what stands on the sample maps that have objects (their buildings and
//                                     objects drawn together, with the inlets of the lines that run into them)
//   custom/..., mixed/...             biomes of one's own (see archetypes.hpp): the inks of every biome of the
//                                     sample records, and the village baked in one of them; a style mixed by hand:
//                                     its inks, and a baked map in it
//   generated/..., loose/...          biomes from a seed: the inks of five generated biomes, and the village baked in
//                                     one; the loose mode: the inks of three looks at freedom 0.5 and 1 (their loose
//                                     biomes in their loose styles), and the village baked at freedom 1
//   flora/...                         plants as records (see flora.hpp): the built-in records and the sample as
//                                     text; every built-in species (its eight individuals, top-down at 32 and at 16
//                                     pixels and from the side, with foot and room); three plants from seeds (record
//                                     and pictures); the records the generator makes with four sets of leanings
//                                     far apart (see leanings.hpp); the woods baked in the biome of the sample,
//                                     which grows species of its own
//   craft/...                         things as records, and crafts (see craft.hpp): every built-in thing drawn, the
//                                     catalogue of every built-in craft and of three generated ones as text and
//                                     drawn, the reference of the kit group by group, the thirteen hand-made kinds
//                                     in three crafts, the town, the village and the yards of the works and the
//                                     station baked with a craft
// Every row but the styled ones is made in the classic style (style 0), so that
// a round of styles shows that it left the classic look alone.
#include <cinttypes>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/flora.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

// The rows for things as records, and crafts (see test_tiles_craft.cpp): craft/...
std::vector<std::pair<std::string, uint64_t>> craft_golden_rows();

namespace {

struct GoldenEntry {
    const char* id;
    uint64_t hash;
};

const GoldenEntry kGolden[] = {
#include "golden_tiles.inc"
    {nullptr, 0}};

const uint64_t kStart = 1469598103934665603ULL;

uint64_t add(uint64_t h, const Image& img) {
    const int32_t wh[2] = {img.width, img.height};
    h = sgtest::fnv64(wh, sizeof wh, h);
    return img.rgba.empty() ? h : sgtest::fnv64(img.rgba.data(), img.rgba.size(), h);
}

uint64_t add(uint64_t h, const std::string& text) { return sgtest::fnv64(text, h); }

uint64_t add(uint64_t h, long long value) {
    const int64_t v = value;
    return sgtest::fnv64(&v, sizeof v, h);
}

using Rows = std::vector<std::pair<std::string, uint64_t>>;

// The layers of a map as the tiler makes them (put together from its tiles;
// that this is the map drawn whole is what the seam tests check), and where
// the things go on its main layer.
void spec_rows(Rows& out, const std::string& name, const MapSpec& spec, std::initializer_list<int> frames) {
    const Staging g = staging_of(spec);
    const Tint tint = tint_of(spec);
    const std::string tail = "/" + spec.biome + "/w" + std::to_string(spec.weather) + "/s" + std::to_string(spec.seed);
    for (std::size_t l = 0; l < spec.layers.size(); ++l) {
        const std::vector<Ground> stack = weathered(stack_of(spec.layers[l].stack), spec.weather);
        const TileMap m = tile_map(spec, l);
        Tiler tiler(stack, g, tint, spec.seed);
        const std::string layer = spec.layers.size() > 1 ? name + "." + spec.layers[l].stack : name;
        for (const int f : frames) out.push_back({"tiles/" + layer + tail + "/f" + std::to_string(f), add(kStart, tiler.assemble(m, f))});
        if (static_cast<int>(l) != main_layer(spec)) continue;
        const DetailSet set(spec.view, tint, spec.seed, g.T);
        uint64_t h = kStart;
        for (const Placed& p : set.scatter(tiler.grounds(m), stack, spec.seed)) h = add(add(add(h, p.detail), p.x), p.y);
        out.push_back({"scatter/" + name + tail, h});
    }
    if (!spec.buildings.empty())
        for (const int f : frames)
            out.push_back({"buildings/" + name + tail + "/f" + std::to_string(f),
                           add(kStart, draw_buildings(spec.buildings, spec.W, spec.H, tint, spec.seed, spec.weather, f, spec.tile))});
    if (!spec.objects.empty())
        for (const int f : frames)
            out.push_back({"standing/" + name + tail + "/f" + std::to_string(f),
                           add(kStart, draw_standing(spec.buildings, spec.objects, spec.W, spec.H, tint, spec.seed, spec.weather, f, spec.tile, map_inlets(spec)))});
    for (std::size_t k = 0; k < spec.lines.size(); ++k) {
        LineLook look;
        look.kind = spec.lines[k].kind;
        look.design = spec.lines[k].design;
        look.tint = tint;
        look.weather = spec.weather;
        look.tile = spec.tile;
        look.seed = spec.seed;
        const LineDrawer d(look);
        for (const int f : frames)
            out.push_back({"lines/" + name + "." + std::to_string(k) + "." + spec.lines[k].kind + tail + "/f" + std::to_string(f), add(kStart, d.draw(line_grid(spec, k), f))});
    }
    if (!spec.poles.empty())
        out.push_back({"poles/" + name + tail, add(kStart, draw_poles(spec.poles, spec.W, spec.H, tint, spec.seed, spec.weather, spec.tile))});
}

// A sample map, whole, in the classic style.
void sample_rows(Rows& out, const char* scene, uint64_t seed, std::initializer_list<int> frames) {
    MapSpec spec;
    if (!sample_map(scene, seed, spec)) return;
    spec.style = 0;
    spec_rows(out, scene, spec, frames);
}

// A small map of patches of all grounds of a stack: what a biome or the
// weather does to every ground shows on it for a tenth of the work.
void patch_rows(Rows& out, const char* stack_name, const char* biome, int weather, uint64_t seed) {
    const std::vector<Ground> stack = stack_of(stack_name);
    MapSpec spec;
    spec.view = stack[0].air ? View::side : View::top;
    spec.biome = biome;
    spec.weather = weather;
    spec.seed = seed;
    spec.style = 0;
    spec.W = 6;
    spec.H = 4;
    FeatureRng r(seed, salt(stack_name));
    struct Site {
        int x, y, ground;
    };
    std::vector<Site> sites;
    for (int k = 0; k < 2 * static_cast<int>(stack.size()); ++k) sites.push_back({r.below(spec.W + 1), r.below(spec.H + 1), k % static_cast<int>(stack.size())});
    MapLayer layer;
    layer.stack = stack_name;
    for (int j = 0; j <= spec.H; ++j)
        for (int i = 0; i <= spec.W; ++i) {
            int best = 1 << 30, ground = 0;
            for (const Site& site : sites) {
                const int d = (i - site.x) * (i - site.x) + (j - site.y) * (j - site.y);
                if (d < best) best = d, ground = site.ground;
            }
            layer.ground.push_back(static_cast<uint8_t>(ground));
        }
    spec.layers.push_back(layer);
    spec_rows(out, std::string("patch.") + stack_name, spec, {0});
}

uint64_t baked_hash(const Baked& b) {
    uint64_t h = add(kStart, baked_json(b, "map"));
    h = add(h, baked_tmx(b, "map"));
    for (std::size_t l = 0; l < b.layers.size(); ++l) h = add(add(h, baked_tsx(b, l, "map")), b.layers[l].sheet);
    return add(h, b.things);
}

// ---- plants as records (see flora.hpp)
void flora_rows(Rows& out) {
    const Tint tint{0, 1, 0};
    // the pictures of a species: its eight individuals top-down on bare ground at 32 and at 16 pixels, and from the
    // side in the turf, each with its foot and the room it takes
    const auto pictures = [&](uint64_t h, const PlantRecord& p) {
        const struct {
            View view;
            int tile;
            uint8_t dress;
        } kShown[] = {{View::top, 32, kOnBare}, {View::top, 16, kOnBare}, {View::side, 32, kOnGrass}};
        for (const auto& shown : kShown)
            for (int i = 0; i < kIndividuals; ++i) {
                const PlantPicture q = draw_plant(p, tint, 1, i, shown.view, shown.tile, shown.dress);
                h = add(add(add(add(h, q.image), q.foot_x), q.foot_y), q.radius);
            }
        return h;
    };
    out.push_back({"flora/text/builtin", add(kStart, std::string(flora_text()))});
    out.push_back({"flora/text/sample", add(kStart, std::string(flora_sample_text()))});
    for (const PlantRecord& p : builtin_plants()) out.push_back({"flora/plant/" + p.name, pictures(kStart, p)});
    for (const uint64_t seed : {8, 15, 21}) {
        const PlantRecord& p = generated_plant(seed);
        out.push_back({"flora/generated/" + p.name, pictures(add(kStart, write_record(p)), p)});
    }
    // the generator with leanings: the records of the seeds 1 to 8 with four sets of leanings far apart
    const struct {
        const char* name;
        Leanings lean;
    } kThemes[] = {{"glass", {0.05, 0.85, 0.25, 0.55, 0.95, 0.95, 0.8}},
                   {"fungal", {0.95, 0.15, 0.9, 0.3, 0.5, 0.3, 0.8}},
                   {"thread", {0.5, 0.95, 0.05, 0.1, 0.05, 0.05, 0.8}},
                   {"ornate", {0.75, 0.5, 0.5, 1.0, 0.9, 0.55, 0.8}}};
    for (const auto& theme : kThemes) {
        uint64_t h = kStart;
        for (uint64_t seed = 1; seed <= 8; ++seed) h = add(h, write_record(generate_plant(seed, theme.lean).record));
        out.push_back({std::string("flora/leaned/") + theme.name, h});
    }
    Records sample;
    std::string error;
    const bool ok = read_records(flora_sample_text(), sample, error);
    CHECK(ok, "the sample of plants does not read: %s", error.c_str());
    MapSpec woods;
    if (ok && sample_map("woods", 1, woods)) {
        woods.style = 0;
        woods.biome = "strange";
        const bool carried = carry_records(woods, sample, error) && check_map(woods, error);
        CHECK(carried, "the woods in strange: %s", error.c_str());
        if (carried) out.push_back({"flora/baked/woods/strange", baked_hash(bake(woods))});
    }
}

// Architectures as records: the records themselves, what they build, and the town baked in two of them.
void architecture_rows(Rows& out) {
    std::vector<ArchitectureRecord> all;
    for (const ArchitectureRecord& r : builtin_architectures()) all.push_back(r);
    for (const uint64_t seed : {1, 2, 3}) all.push_back(generated_architecture(seed));
    for (const ArchitectureRecord& r : all) {
        const std::string name = "architecture/" + r.name;
        out.push_back({name + "/record", add(kStart, write_record(r))});
        const int number = register_architecture(r);
        if (number == 0) continue;
        // three houses, as the architecture and their seeds choose them
        const struct {
            int w, h;
            uint64_t seed;
        } kHouses[] = {{6, 6, 11}, {7, 7, 12}, {8, 8, 13}};
        for (const auto& k : kHouses) {
            Building b;
            b.x = 1, b.y = 1, b.w = k.w, b.h = k.h;
            b.seed = k.seed;
            b.architecture = number;
            const std::string house = name + "/house/" + std::to_string(k.w) + "x" + std::to_string(k.h);
            std::string why;
            if (!check_building(b, k.w + 4, k.h + 4, why)) {
                out.push_back({house + "/refused", add(kStart, why)});
                continue;
            }
            uint64_t h = add(kStart, draw_building(b, Tint{0, 3, 0}, 3, 1, 0));
            for (const BuildingOpening& o : building_openings(b, 3)) h = add(add(add(add(add(h, o.door), o.x0), o.y0), o.x1), o.y1);
            out.push_back({house + "/t32", h});
            out.push_back({house + "/t16", add(kStart, draw_building(b, Tint{0, 3, 0}, 3, 1, 0, 16))});
        }
    }
    // a hall, a town wall and a module in two architectures whose records say them otherwise than the classic one
    for (const char* in : {"tall pantiles", "slate spires"}) {
        const ArchitectureRecord* r = find_architecture_record(in);
        if (!r) continue;
        const struct {
            const char* kind;
            int w, h;
        } kOthers[] = {{"hall", 8, 7}, {"rampart", 16, 16}, {"module", 6, 6}};
        for (const auto& k : kOthers) {
            Building b;
            b.kind = k.kind;
            b.x = 1, b.y = 1, b.w = k.w, b.h = k.h;
            b.seed = 5;
            b.architecture = register_architecture(*r);
            out.push_back({std::string("architecture/") + in + "/" + k.kind + "/" + std::to_string(k.w) + "x" + std::to_string(k.h), add(kStart, draw_building(b, Tint{0, 4, 0}, 4, 1, 0))});
        }
    }
    // the town baked: in a built-in architecture, and in one that a seed makes
    for (const char* in : {"steep thatch", "generated-4"}) {
        MapSpec town;
        std::string why;
        if (sample_map_in("town", 1, in, nullptr, town, why)) {
            town.style = 0;
            out.push_back({std::string("architecture/baked/town/") + in, baked_hash(bake(town))});
        }
    }
}

Rows compute_rows() {
    Rows out;
    // ---- the inks of every biome
    for (std::size_t b = 0; b < builtin_biomes().size(); ++b) {
        uint64_t h = kStart;
        for (const Material& m : materials())
            for (const Ramp& ramp : m.inks(Tint{static_cast<int>(b), 1, 0}).ramps)
                for (const uint32_t tone : ramp) h = add(h, static_cast<long long>(tone));
        out.push_back({std::string("inks/") + builtin_biomes()[b].name, h});
    }
    // ---- the sample maps, whole: grounds, and where the things go
    sample_rows(out, "coast", 1, {0, 3});
    sample_rows(out, "raised", 1, {0, 3});
    sample_rows(out, "village", 1, {0});
    sample_rows(out, "badlands", 1, {0, 3});
    sample_rows(out, "woods", 1, {0, 3});
    sample_rows(out, "maze", 1, {0});
    sample_rows(out, "town", 1, {0, 3});
    sample_rows(out, "walled", 1, {0, 3});
    sample_rows(out, "winter", 1, {0});
    sample_rows(out, "works", 1, {0, 3});
    sample_rows(out, "station", 1, {0, 3});
    sample_rows(out, "mine", 1, {0});
    sample_rows(out, "side", 1, {0});
    sample_rows(out, "cave", 1, {0});
    // ---- patches of every stack in other biomes and other weather. (The inks
    // of all biomes have rows of their own, and what is drawn in ink is the
    // same in every biome: these rows pin what remains, the smoothing, which
    // goes by the contrast of the colours, and the habits of the things.)
    for (const char* biome : {"pine coast", "frost", "twilight", "lagoon"}) patch_rows(out, "top", biome, 0, 2);
    patch_rows(out, "raised", "autumn", 1, 3);
    patch_rows(out, "village", "temperate", 0, 4);
    patch_rows(out, "village", "temperate", 2, 4);
    patch_rows(out, "village", "autumn", 1, 4);
    patch_rows(out, "badlands", "ashlands", 1, 5);
    patch_rows(out, "badlands", "savanna", 1, 5);
    patch_rows(out, "woods", "autumn", 1, 8);
    patch_rows(out, "woods", "frost", 0, 8);
    patch_rows(out, "town", "twilight", 2, 9);
    patch_rows(out, "town", "autumn", 0, 9);
    patch_rows(out, "winter", "frost", 0, 9);
    patch_rows(out, "winter", "ashlands", 0, 9);
    patch_rows(out, "works", "savanna", 2, 10);
    patch_rows(out, "works", "frost", 0, 10);
    patch_rows(out, "station", "twilight", 1, 10);
    patch_rows(out, "station", "pine coast", 2, 10);
    patch_rows(out, "side", "temperate", 0, 6);
    patch_rows(out, "side", "temperate", 2, 6);
    patch_rows(out, "side", "twilight", 1, 6);
    patch_rows(out, "side", "swamp", 1, 6);
    patch_rows(out, "wall", "twilight", 2, 7);
    patch_rows(out, "platform", "twilight", 2, 7);
    // ---- houses: every plan and shape of the main roof, each wall and roofing, more parts from none to three, new,
    // old, in frost and at dusk
    {
        const struct {
            int wall, roof, shape, storeys, weather;
            const char* biome;
            int plan, adds, w, h;
        } kHouses[] = {{0, 0, 0, 0, 0, "temperate", 0, 0, 5, 6}, {1, 1, 1, 1, 2, "temperate", 1, 1, 6, 8}, {2, 2, 2, 0, 1, "autumn", 2, 1, 7, 8},
                       {3, 3, 0, 1, 1, "frost", 3, 2, 8, 8},     {0, 2, 2, 0, 1, "twilight", 4, 1, 7, 8},  {1, 3, 1, 0, 2, "swamp", 0, 2, 6, 7},
                       {2, 1, 0, 1, 0, "pine coast", 1, 2, 7, 8}, {3, 0, 2, 0, 2, "frost", 2, 0, 6, 7},    {0, 1, 0, 0, 1, "lagoon", 3, 3, 8, 8},
                       {1, 0, 1, 0, 0, "savanna", 4, 2, 6, 7}};
        for (const auto& k : kHouses) {
            Building b;
            b.x = 1, b.y = 1, b.w = k.w, b.h = k.h;
            b.wall = k.wall, b.roof = k.roof, b.shape = k.shape, b.storeys = k.storeys, b.smoke = 1, b.plan = k.plan, b.adds = k.adds;
            const std::string name = "houses/" + std::to_string(k.wall) + std::to_string(k.roof) + std::to_string(k.shape) + std::to_string(k.storeys) + "p" +
                                     std::to_string(k.plan) + "a" + std::to_string(k.adds) + "/" + k.biome + "/w" + std::to_string(k.weather);
            out.push_back({name + "/f0", add(kStart, draw_building(b, Tint{find_biome(k.biome), 3, 0}, 3, k.weather, 0))});
            out.push_back({name + "/f5", add(kStart, draw_building(b, Tint{find_biome(k.biome), 3, 0}, 3, k.weather, 5))});
            uint64_t h = kStart;
            for (const BuildingOpening& o : building_openings(b, 3)) h = add(add(add(add(add(h, o.door), o.x0), o.y0), o.x1), o.y1);
            out.push_back({name + "/openings", h});
        }
    }
    // ---- the other kinds of building: every wall and roof of a rampart, a hall and a module, in two frames
    {
        const struct {
            const char* kind;
            int w, h, wall, roof, shape, storeys, weather;
            const char* biome;
        } kOthers[] = {{"rampart", 16, 16, 0, 0, -1, 0, 0, "temperate"}, {"rampart", 18, 20, 1, 1, -1, 1, 2, "frost"},
                       {"hall", 8, 7, 0, 0, 1, 0, 1, "temperate"},     {"hall", 7, 8, 1, 2, 0, 1, 2, "autumn"},
                       {"hall", 6, 6, 0, 1, 0, 0, 0, "twilight"},      {"module", 6, 6, 0, -1, 0, 0, 0, "temperate"},
                       {"module", 8, 7, 1, -1, 1, 1, 2, "twilight"},   {"module", 4, 5, 0, -1, 1, 0, 1, "lagoon"}};
        for (const auto& k : kOthers) {
            Building b;
            b.kind = k.kind;
            b.x = 1, b.y = 1, b.w = k.w, b.h = k.h;
            b.wall = k.wall, b.roof = k.roof, b.shape = k.shape, b.storeys = k.storeys;
            if (std::string_view(k.kind) == "hall") b.smoke = 1;
            const std::string name = std::string(k.kind) + "s/" + std::to_string(k.w) + "x" + std::to_string(k.h) + "/" + k.biome + "/w" + std::to_string(k.weather);
            out.push_back({name + "/f0", add(kStart, draw_building(b, Tint{find_biome(k.biome), 4, 0}, 4, k.weather, 0))});
            out.push_back({name + "/f5", add(kStart, draw_building(b, Tint{find_biome(k.biome), 4, 0}, 4, k.weather, 5))});
            uint64_t h = kStart;
            for (const BuildingOpening& o : building_openings(b, 4)) h = add(add(add(add(add(h, o.door), o.x0), o.y0), o.x1), o.y1);
            for (const Box& r : building_ground(b, 4)) h = add(add(add(add(h, r.x0), r.y0), r.x1), r.y1);
            out.push_back({name + "/plan", h});
        }
    }
    // ---- architectures as records
    architecture_rows(out);
    // ---- objects: every value of every choice of every kind once, at 32 and 16, by day and at dusk (frame 2: the
    // lamps are lit, the boilers let off steam, the engines have turned), with where they keep things off
    {
        struct Show {
            const char* kind;
            int w, h;
            std::vector<std::pair<const char*, const char*>> choices;
        };
        const Show shows[] = {
            {"crate", 1, 1, {{"make", "boards"}, {"stack", "1"}}},     {"crate", 1, 1, {{"make", "iron"}, {"stack", "3"}}},
            {"crate", 1, 1, {{"make", "boards"}, {"stack", "2"}}},     {"barrel", 1, 1, {{"make", "staves"}, {"count", "1"}, {"paint", "green"}}},
            {"barrel", 1, 1, {{"make", "drum"}, {"count", "2"}, {"paint", "blue"}}}, {"barrel", 1, 1, {{"make", "drum"}, {"count", "1"}, {"paint", "red"}}},
            {"barrel", 1, 1, {{"make", "staves"}, {"count", "2"}, {"paint", "ochre"}}}, {"lamp", 1, 1, {{"make", "lantern"}}},
            {"lamp", 1, 1, {{"make", "electric"}}},                     {"sign", 1, 1, {{"shows", "arrow"}, {"points", "east"}, {"paint", "green"}}},
            {"sign", 2, 1, {{"shows", "arrow"}, {"points", "west"}, {"paint", "blue"}}}, {"sign", 1, 1, {{"shows", "bars"}, {"points", "east"}, {"paint", "red"}}},
            {"sign", 2, 1, {{"shows", "blank"}, {"points", "east"}, {"paint", "ochre"}}}, {"goods", 3, 1, {{"high", "3"}}},
            {"goods", 2, 1, {{"high", "2"}}},                           {"goods", 1, 1, {{"high", "1"}}},
            {"boiler", 3, 1, {{"make", "riveted"}, {"stack", "iron"}, {"fire", "west"}, {"size", "small"}}},
            {"boiler", 4, 1, {{"make", "lagged"}, {"stack", "brick"}, {"fire", "east"}, {"size", "large"}}},
            {"tank", 2, 1, {{"high", "3"}, {"roof", "flat"}, {"paint", "green"}}},      {"tank", 3, 2, {{"high", "4"}, {"roof", "cone"}, {"paint", "red"}}},
            {"tank", 1, 1, {{"high", "2"}, {"roof", "dome"}, {"paint", "blue"}}},       {"tank", 3, 1, {{"high", "2"}, {"roof", "flat"}, {"paint", "ochre"}}},
            {"engine", 3, 1, {{"bed", "stone"}, {"wheel", "east"}, {"paint", "green"}}}, {"engine", 2, 1, {{"bed", "iron"}, {"wheel", "west"}, {"paint", "blue"}}},
            {"engine", 2, 1, {{"bed", "stone"}, {"wheel", "west"}, {"paint", "red"}}},   {"engine", 3, 1, {{"bed", "iron"}, {"wheel", "east"}, {"paint", "ochre"}}},
            {"machine", 2, 1, {{"body", "box"}, {"metal", "iron"}, {"paint", "green"}}},
            {"machine", 3, 1, {{"body", "upright"}, {"metal", "copper"}, {"paint", "blue"}}},
            {"machine", 4, 2, {{"body", "lying"}, {"metal", "brass"}, {"paint", "red"}}},
            {"machine", 1, 1, {{"body", "box"}, {"metal", "copper"}, {"paint", "ochre"}}},
            {"machine", 2, 1, {{"body", "box"}, {"metal", "iron"}, {"paint", "blue"}, {"make", "station"}}},
            {"machine", 3, 1, {{"body", "lying"}, {"metal", "copper"}, {"paint", "green"}, {"make", "station"}}},
            {"machine", 2, 2, {{"body", "upright"}, {"metal", "brass"}, {"paint", "red"}, {"make", "station"}}},
            {"console", 2, 1, {{"screens", "row"}, {"shows", "text"}, {"light", "cyan"}, {"make", "light"}, {"size", "small"}}},
            {"console", 3, 1, {{"screens", "wide"}, {"shows", "trace"}, {"light", "amber"}, {"make", "dark"}, {"size", "large"}}},
            {"console", 1, 1, {{"screens", "row"}, {"shows", "grid"}, {"light", "lime"}, {"make", "light"}}},
            {"rack", 2, 1, {{"rule", "30"}, {"light", "cyan"}, {"doors", "solid"}, {"make", "light"}}},
            {"rack", 4, 1, {{"rule", "110"}, {"light", "amber"}, {"doors", "mesh"}, {"make", "dark"}}},
            {"rack", 1, 1, {{"rule", "30"}, {"light", "lime"}, {"doors", "mesh"}, {"make", "light"}}},
            {"antenna", 2, 1, {{"make", "mast"}, {"light", "red"}, {"paint", "bands"}}},
            {"antenna", 1, 1, {{"make", "whip"}, {"light", "amber"}, {"paint", "plain"}}},
            {"antenna", 2, 1, {{"make", "array"}, {"light", "red"}, {"paint", "plain"}}},
            {"coil", 1, 1, {{"base", "box"}, {"wire", "copper"}, {"arcs", "cyan"}}},
            {"coil", 2, 1, {{"base", "drum"}, {"wire", "brass"}, {"arcs", "white"}}},
        };
        for (const Show& sh : shows) {
            Building b;
            b.kind = sh.kind;
            b.x = 1, b.y = 1, b.w = sh.w, b.h = sh.h;
            std::string name = std::string("objects/") + sh.kind + "/" + std::to_string(sh.w) + "x" + std::to_string(sh.h);
            for (const auto& [key, value] : sh.choices) {
                for (const BuildingChoice& c : object_choices(sh.kind))
                    if (std::string(c.key) == key)
                        for (std::size_t v = 0; v < c.values.size(); ++v)
                            if (std::string(c.values[v]) == value) *object_choice(b, key) = static_cast<int>(v);
                name += std::string(".") + value;
            }
            for (const int T : {32, 16}) {
                out.push_back({name + "/temperate/t" + std::to_string(T), add(kStart, draw_object(b, Tint{0, 6, 0}, 6, 1, 0, T))});
                out.push_back({name + "/twilight/w2/t" + std::to_string(T) + "/f2", add(kStart, draw_object(b, Tint{find_biome("twilight"), 6, 0}, 6, 2, 2, T))});
            }
            out.push_back({name + "/frost/t24", add(kStart, draw_object(b, Tint{find_biome("frost"), 6, 0}, 6, 1, 0, 24))});
            uint64_t h = kStart;
            {
                // where things keep off it, on a map of its own rectangle and a tile round it
                Building at = b;
                at.x = 1, at.y = 1;
                const std::vector<uint8_t> off = object_keep_out({at}, sh.w + 2, sh.h + 2, Tint{0, 6, 0}, 6, 1, 32);
                h = sgtest::fnv64(off.data(), off.size(), h);
            }
            const Building settled = settled_object(b, 6);
            for (const BuildingChoice& c : object_choices(sh.kind)) h = add(h, static_cast<long long>(object_choice(settled, c.key)));
            out.push_back({name + "/plan", add(h, static_cast<long long>(settled.seed))});
        }
    }
    // ---- the things of every biome
    for (const View view : {View::top, View::side})
        for (std::size_t b = 0; b < builtin_biomes().size(); ++b) {
            const DetailSet set(view, Tint{static_cast<int>(b), 1, 0}, 1);
            uint64_t h = kStart;
            for (const Detail& d : set.details()) {
                h = add(add(h, d.kind), d.image);
                h = add(add(add(h, d.foot_x), d.foot_y), d.flat);
                h = add(add(add(h, d.suits), static_cast<long long>(d.hold)), d.radius);
            }
            out.push_back({std::string("things/") + (view == View::top ? "top/" : "side/") + builtin_biomes()[b].name, h});
        }
    // ---- static sets
    {
        Staging classic;
        classic.codes = 1;
        SetInfo info;
        info.image = "set.png";
        info.biome = "temperate";
        info.style = 0;
        for (const char* name : {"top", "woods", "side"}) {
            const std::vector<Ground> stack = stack_of(name);
            Tiler tiler(stack, classic, Tint{0, 1, 0}, 1);
            const StaticSet set(tiler, stack);
            const Image sheet = set.sheet();
            info.stack = name;
            out.push_back({std::string("set/") + name + "/classic/sheet", add(kStart, sheet)});
            out.push_back({std::string("set/") + name + "/classic/json", add(kStart, set_json(set, info))});
            out.push_back({std::string("set/") + name + "/classic/tsx", add(kStart, set_tsx(set, sheet, info))});
        }
        Staging rich;
        rich.codes = 2;
        const std::vector<Ground> stack = weathered(stack_of("village"), 2);
        Tiler tiler(stack, rich, Tint{find_biome("autumn"), 5, 0}, 5);
        SetOptions so;
        so.pairs = {{1, 2}, {2, 3}, {3, 4}};  // dirt/grass, grass/cobbles, cobbles/planks
        so.variants = 2;
        so.span = 4;
        const StaticSet set(tiler, stack, so);
        info.stack = "village";
        info.biome = "autumn";
        info.seed = 5;
        info.weather = 2;
        out.push_back({"set/village/rich2/sheet", add(kStart, set.sheet())});
        out.push_back({"set/village/rich2/json", add(kStart, set_json(set, info))});
    }
    // ---- baked maps
    {
        const char* const kMesa =
            "view top\n"
            "biome ashlands\n"
            "seed 4\n"
            "style classic\n"
            "codes 3\n"
            "weather 2\n"
            "details 2\n"
            "layer badlands\n"
            "111111111\n"
            "112222111\n"
            "122002211\n"
            "122002441\n"
            "112224441\n"
            "111333441\n"
            "111331111\n";
        const char* const kCave =
            "view side\n"
            "biome twilight\n"
            "seed 9\n"
            "style classic\n"
            "weather 1\n"
            "details 2\n"
            "layer wall\n"
            ".........\n"
            "..1111...\n"
            "..1111...\n"
            ".........\n"
            ".........\n"
            "layer side\n"
            ".........\n"
            "......44.\n"
            "11....44.\n"
            "1133..111\n"
            "223311122\n"
            "layer platform\n"
            ".........\n"
            "...11....\n"
            ".........\n"
            ".........\n"
            ".........\n";
        const char* const kPond =
            "view top\n"
            "seed 3\n"
            "style classic\n"
            "weather 1\n"
            "layer top\n"
            "4444444\n"
            "4422244\n"
            "4211024\n"
            "4221224\n"
            "4433355\n"
            "4436655\n";
        const std::pair<const char*, const char*> maps[] = {{"mesa", kMesa}, {"cave", kCave}, {"pond", kPond}};
        for (const auto& [name, text] : maps) {
            MapSpec spec;
            std::string error;
            const bool ok = read_map(text, spec, error);
            CHECK(ok, "the map %s does not read: %s", name, error.c_str());
            if (ok) out.push_back({std::string("baked/") + name, baked_hash(bake(spec))});
        }
    }
    // ---- static sets of every line, classic, at 32; two at 16 and 24 in styles and other worlds
    {
        SetInfo info;
        info.image = "lines.png";
        info.biome = "temperate";
        info.style = 0;
        const auto set_rows = [&](const LineKind& kind, int design, int T, const Tint& tint, int weather, const std::string& name) {
            LineLook look;
            look.kind = kind.name;
            look.design = design;
            look.tint = tint;
            look.weather = weather;
            look.tile = T;
            look.seed = tint.seed;
            LineDrawer d(look);
            const LineSet set(d);
            const Image sheet = set.sheet();
            info.stack = kind.name;
            info.seed = tint.seed;
            info.style = tint.style;
            info.weather = weather;
            out.push_back({name + "/sheet", add(kStart, sheet)});
            out.push_back({name + "/json", add(kStart, line_set_json(set, info))});
            out.push_back({name + "/tsx", add(kStart, line_set_tsx(set, sheet, info))});
        };
        for (const LineKind& kind : line_kinds())
            for (int design = 0; design < static_cast<int>(kind.designs.size()); ++design)
                set_rows(kind, design, 32, Tint{0, 1, 0}, 0, std::string("lineset/") + kind.name + "/" + kind.designs[static_cast<std::size_t>(design)] + "/classic");
        set_rows(*find_line_kind("fence"), 1, 16, Tint{find_biome("autumn"), 3, 3}, 2, "lineset/fence/pickets/t16/autumn/style3/w2");
        set_rows(*find_line_kind("conduit"), 1, 24, Tint{find_biome("twilight"), 4, 4}, 1, "lineset/conduit/amber/t24/twilight/style4/w1");
        set_rows(*find_line_kind("wall"), 0, 24, Tint{find_biome("frost"), 5, 0}, 1, "lineset/wall/dry/t24/frost/w1");
    }
    // ---- a baked map with lines of three kinds (one moves), a house and poles
    {
        const char* const kFarm =
            "view top\n"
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
        MapSpec spec;
        std::string error;
        const bool ok = read_map(kFarm, spec, error);
        CHECK(ok, "the farm does not read: %s", error.c_str());
        if (ok) {
            out.push_back({"baked/farm", baked_hash(bake(spec))});
            spec.tile = 16;
            out.push_back({"baked/farm/t16", baked_hash(bake(spec))});
        }
    }
    // ---- the sample maps as text
    for (const std::string& name : sample_names())
        for (const uint64_t seed : {1ULL, 7ULL}) {
            MapSpec spec;
            sample_map(name, seed, spec);
            out.push_back({"text/" + name + "/s" + std::to_string(seed), add(kStart, write_map(spec))});
        }
    // ---- smaller tiles: the sample maps at 16 and 24 pixels, and the things of both views
    for (const int T : {16, 24}) {
        const std::string size = "t" + std::to_string(T) + "/";
        for (const char* scene : {"coast", "raised", "village", "badlands", "woods", "town", "winter", "works", "station", "walled", "mine", "side", "cave"}) {
            MapSpec spec;
            if (!sample_map(scene, 1, spec)) continue;
            spec.tile = T;
            spec.style = 0;
            const bool moves = std::string(scene) == "coast" || std::string(scene) == "works" || std::string(scene) == "station";
            spec_rows(out, size + scene, spec, moves ? std::initializer_list<int>{0, 3} : std::initializer_list<int>{0});
        }
        for (const View view : {View::top, View::side}) {
            const DetailSet set(view, Tint{0, 1, 0}, 1, T);
            uint64_t h = kStart;
            for (const Detail& d : set.details()) h = add(add(add(h, d.image), d.foot_x), d.foot_y);
            out.push_back({size + "things/" + (view == View::top ? "top" : "side"), h});
        }
    }
    // ---- styles (every row above is in the classic style): the inks of three styles, the coast, the village and
    // the woods in the styles of their seeds, the woods on 16-pixel tiles, the things of a style, a baked map
    for (const int64_t style : {int64_t{1}, int64_t{2}, int64_t{3}}) {
        uint64_t h = kStart;
        for (const Material& m : materials())
            for (const Ramp& ramp : m.inks(Tint{0, 1, style}).ramps)
                for (const uint32_t tone : ramp) h = add(h, static_cast<long long>(tone));
        out.push_back({"styled/inks/temperate/style" + std::to_string(style), h});
    }
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL})
        for (const char* scene : {"coast", "village", "woods"}) {
            MapSpec spec;
            if (sample_map(scene, seed, spec)) spec_rows(out, std::string("styled.") + scene, spec, {0});
        }
    {
        MapSpec spec;
        if (sample_map("woods", 2, spec)) {
            spec.tile = 16;
            spec_rows(out, "t16/styled.woods", spec, {0});
        }
    }
    for (const View view : {View::top, View::side}) {
        const DetailSet set(view, Tint{0, 1, 3}, 1);
        uint64_t h = kStart;
        for (const Detail& d : set.details()) h = add(add(add(h, d.image), d.foot_x), d.foot_y);
        out.push_back({std::string("styled/things/") + (view == View::top ? "top" : "side") + "/style3", h});
    }
    {
        const char* const kStyledPond =
            "view top\n"
            "seed 3\n"
            "style 7\n"
            "weather 1\n"
            "layer top\n"
            "4444444\n"
            "4422244\n"
            "4211024\n"
            "4221224\n"
            "4433355\n"
            "4436655\n";
        MapSpec spec;
        std::string error;
        const bool ok = read_map(kStyledPond, spec, error);
        CHECK(ok, "the styled pond does not read: %s", error.c_str());
        if (ok) out.push_back({"styled/baked/pond", baked_hash(bake(spec))});
    }
    // ---- biomes of one's own: the inks of every sample biome, the village baked in one of them; a mix: its inks, a baked map
    {
        Records sample;
        std::string error;
        const bool ok = read_records(sample_text(), sample, error);
        CHECK(ok, "the sample records do not read: %s", error.c_str());
        for (const BiomeRecord& b : sample.biomes) {
            const int n = register_biome(b);
            uint64_t h = kStart;
            for (const Material& m : materials())
                for (const Ramp& ramp : m.inks(Tint{n, 1, 0}).ramps)
                    for (const uint32_t tone : ramp) h = add(h, static_cast<long long>(tone));
            out.push_back({"custom/inks/" + b.name, h});
        }
        MapSpec village;
        if (ok && sample_map("village", 1, village)) {
            village.style = 0;
            village.biome = "amethyst";
            const bool carried = carry_records(village, sample, error) && check_map(village, error);
            CHECK(carried, "the village in amethyst: %s", error.c_str());
            if (carried) out.push_back({"custom/baked/village/amethyst", baked_hash(bake(village))});
        }
        StyleMix mix;
        if (read_mix("mix lush:0.6 tidy:0.4", mix, error)) {
            int64_t style = -1;
            mix_style(mix, nullptr, style, error);
            uint64_t h = kStart;
            for (const Material& m : materials())
                for (const Ramp& ramp : m.inks(Tint{0, 1, style}).ramps)
                    for (const uint32_t tone : ramp) h = add(h, static_cast<long long>(tone));
            out.push_back({"mixed/inks/temperate/" + write_mix(mix), h});
        }
        const char* const kMixedPond =
            "view top\n"
            "seed 3\n"
            "style mix lush:0.6 tidy:0.4\n"
            "weather 1\n"
            "layer top\n"
            "4444444\n"
            "4422244\n"
            "4211024\n"
            "4221224\n"
            "4433355\n"
            "4436655\n";
        MapSpec spec;
        const bool read = read_map(kMixedPond, spec, error);
        CHECK(read, "the mixed pond does not read: %s", error.c_str());
        if (read) out.push_back({"mixed/baked/pond", baked_hash(bake(spec))});
    }
    // ---- biomes from a seed: the inks of five generated biomes, the village baked in one; the loose mode: the inks of
    // three looks at freedom 0.5 and 1, the village baked at freedom 1
    {
        const auto inks_of = [](const Tint& t) {
            uint64_t h = kStart;
            for (const Material& m : materials())
                for (const Ramp& ramp : m.inks(t).ramps)
                    for (const uint32_t tone : ramp) h = add(h, static_cast<long long>(tone));
            return h;
        };
        for (uint64_t seed = 1; seed <= 5; ++seed) out.push_back({"generated/inks/" + generated_name(seed), inks_of(Tint{register_biome(generated_biome(seed)), 1, 0})});
        MapSpec village;
        if (sample_map("village", 1, village)) {
            village.style = 0;
            village.biome = "generated-7";
            out.push_back({"generated/baked/village/generated-7", baked_hash(bake(village))});
        }
        const struct {
            const char* biome;
            uint64_t seed;
        } kLooks[] = {{"temperate", 2}, {"autumn", 3}, {"twilight", 4}};
        for (const auto& look : kLooks)
            for (const double f : {0.5, 1.0}) {
                MapSpec spec;
                spec.biome = look.biome;
                spec.seed = look.seed;
                spec.freedom = Freedom{f, f};
                out.push_back({std::string("loose/inks/") + look.biome + "/s" + std::to_string(look.seed) + "/freedom" + write_freedom(spec.freedom), inks_of(tint_of(spec))});
            }
        MapSpec loose;
        if (sample_map("village", 1, loose)) {
            loose.freedom = Freedom{1, 1};
            out.push_back({"loose/baked/village/freedom1", baked_hash(bake(loose))});
        }
    }
    flora_rows(out);
    // ---- things as records, and crafts: the rows of test_tiles_craft.cpp
    for (const auto& row : craft_golden_rows()) out.push_back(row);
    return out;
}

}  // namespace

TEST_SUITE(golden_tiles) {
    const Rows rows = compute_rows();
    if (sgtest::print_mode()) {
        for (const auto& [id, h] : rows) std::printf("    {\"%s\", 0x%016" PRIx64 "ULL},\n", id.c_str(), h);
        return;
    }
    std::map<std::string, uint64_t> table;
    for (const GoldenEntry* e = kGolden; e->id; ++e) table[e->id] = e->hash;
    CHECK(table.size() == rows.size(), "golden_tiles.inc has %zu rows, %zu were computed", table.size(), rows.size());
    std::map<std::string, int> seen;
    for (const auto& [id, h] : rows) {
        CHECK(++seen[id] == 1, "row %s is computed twice", id.c_str());
        const auto it = table.find(id);
        if (it == table.end()) {
            CHECK(false, "row %s is not in golden_tiles.inc", id.c_str());
            continue;
        }
        CHECK(it->second == h, "the tiles changed: %s", id.c_str());
    }
}
