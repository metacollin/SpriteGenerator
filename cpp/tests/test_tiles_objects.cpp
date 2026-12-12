// Tile generator checks for objects (see objects.hpp) and the patterns of a dry-stone wall (see lines.hpp):
//  * objects_kinds: every kind with every value of every choice, and every size it may have, at 16, 24 and 32
//    pixels in two worlds: it draws inside its rectangle and reach (what stands up above its ground, its shadow
//    within building_reach), stands on its ground tiles (its lowest row on the last row of them, nothing below
//    or beside them), comes out the same twice, and has choices that do not depend on the size of the tiles (it is
//    as high and as wide in tiles at every size); in a pile of goods a stack of two or more stands only before what
//    is higher (a barrel counts as a crate), so nothing of the pile is hidden
//  * objects_loop: a lamp lit at dusk flickers in a loop of kSmokeFrames frames (frame 8 is frame 0); an object that
//    does not move has one frame, every frame alike; a map's frames are the longest loop of what stands on it
//  * objects_maps: a map with objects reads from text and writes back as the same map (the kind's own size left
//    out, another written); the map baked is the map drawn whole in every frame, at 32 and at 16; what stands is one
//    layer, "standing", buildings and objects drawn north to south; no thing of the detail layer stands on an
//    object; an object may not share a ground tile with a building or another object, nor stand off the map, nor
//    have a size its kind has not; refusals name their reason and their line; the JSON and the map for Tiled list
//    the objects with their choices
//  * lines_patterns: a long straight wall of dry stone in a baked map shows at least two patterns along it, each
//    way; every pattern differs from the plain tile at every size; the patterns come from the seed and the place
#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../src/tiles/objects_internal.hpp"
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

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

// Every object of every kind that its choices and sizes make, at 0, 0.
std::vector<Building> every_object() {
    std::vector<Building> out;
    for (const ObjectKind& k : object_kinds()) {
        const std::vector<BuildingChoice>& choices = object_choices(k.name);
        std::vector<int> count(choices.size(), 0);
        for (bool more = true; more;) {
            for (int w = k.min_w; w <= k.max_w; ++w)
                for (int h = k.min_h; h <= k.max_h; ++h) {
                    Building b;
                    b.kind = k.name;
                    b.w = w, b.h = h;
                    b.seed = 11 + out.size();
                    for (std::size_t c = 0; c < choices.size(); ++c) *object_choice(b, choices[c].key) = count[c];
                    out.push_back(b);
                }
            more = false;
            for (std::size_t c = 0; c < choices.size() && !more; ++c) {
                if (++count[c] < static_cast<int>(choices[c].values.size())) more = true;
                else count[c] = 0;
            }
        }
    }
    return out;
}

std::string name_of_object(const Building& b) {
    std::string s = b.kind + " " + std::to_string(b.w) + "x" + std::to_string(b.h);
    for (const BuildingChoice& c : object_choices(b.kind)) s += std::string(" ") + c.key + "=" + c.values[static_cast<std::size_t>(object_choice(b, c.key))];
    return s;
}

// A street with houses, crates, barrels, a lamp, a sign and goods on it.
const char* const kYard =
    "view top\n"
    "biome twilight\n"
    "seed 6\n"
    "style classic\n"
    "weather 1\n"
    "details 0\n"
    "building house 1 0 5 5\n"
    "building hall 9 0 6 6 smoke no\n"
    "# the kind's own size; another; choices\n"
    "object crate 1 6\n"
    "object barrel 3 6 make drum count 2 paint red\n"
    "object lamp 6 5 make lantern\n"
    "object sign 7 7 2 1 shows arrow points west\n"
    "object goods 11 6 3 2 high 3\n"
    "object goods 15 6 1 1 seed 9\n"
    "layer town\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "3333333333333333333\n"
    "3333333333333333333\n"
    "3333333333333333333\n"
    "2222222222222222222\n";

}  // namespace

TEST_SUITE(objects_kinds) {
    const std::vector<Building> all = every_object();
    CHECK(object_kinds().size() == 5 && all.size() > 60, "%zu kinds of object, %zu objects with their choices", object_kinds().size(), all.size());
    for (const char* name : {"crate", "barrel", "lamp", "sign", "goods"}) CHECK(find_object_kind(name) != nullptr, "no kind of object called %s", name);
    CHECK(find_object_kind("house") == nullptr && object_choices("hall").empty(), "a building is taken for an object");
    int broken = 0;
    for (const Building& b : all) {
        const std::string what = name_of_object(b);
        // its choices are made the same way however large the tiles are: it is as high and as wide in tiles at every size
        double high[3] = {0, 0, 0}, wide[3] = {0, 0, 0};
        int n = 0;
        for (const int T : tile_sizes()) {
            const int M = object_reach(T), reach = building_reach(T);
            for (const char* biome : {"temperate", "frost"}) {
                const Tint tint{find_biome(biome), 5, 0};
                const Image img = draw_object(b, tint, 5, 1, 0, T);
                const Image again = draw_object(b, tint, 5, 1, 0, T);
                const bool same = img.rgba == again.rgba;
                const bool sized = img.width == b.w * T + 2 * M && img.height == b.h * T + 2 * M;
                // what is solid (the object) and what is not (its shadow, its smoothed edge)
                int x0 = 1 << 20, x1 = -1, y0 = 1 << 20, y1 = -1, shade_out = 0, border = 0;
                for (int y = 0; y < img.height; ++y)
                    for (int x = 0; x < img.width; ++x) {
                        const int a = alpha(img.get(x, y));
                        if (a == 0) continue;
                        const int gx = x - M, gy = y - M;  // in pixels of its rectangle
                        border += x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1;
                        if (a == 255) x0 = std::min(x0, gx), x1 = std::max(x1, gx), y0 = std::min(y0, gy), y1 = std::max(y1, gy);
                        else shade_out += gx < -reach || gy < -M || gx >= b.w * T + reach || gy >= b.h * T + reach;
                    }
                // it stands on its ground: its lowest row on the last row of its tiles, nothing below them or beside them
                const bool stands = y1 >= (b.h - 1) * T && y1 < b.h * T && x0 >= -1 && x1 <= b.w * T;
                const bool ok = same && sized && border == 0 && shade_out == 0 && stands && x1 >= 0;
                if (!ok && ++broken <= 12)
                    CHECK(false, "%s at %d in %s: %s%s%d pixels at the edge of the picture, %d of shadow beyond the reach; its solid part spans %d..%d x %d..%d", what.c_str(), T,
                          biome, same ? "" : "not the same twice; ", sized ? "" : "a picture of another size; ", border, shade_out, x0, x1, y0, y1);
                if (std::string(biome) == "temperate" && x1 >= 0) {
                    high[n] = static_cast<double>(y1 - y0 + 1) / T;
                    wide[n] = static_cast<double>(x1 - x0 + 1) / T;
                }
            }
            ++n;
        }
        const double hmin = std::min({high[0], high[1], high[2]}), hmax = std::max({high[0], high[1], high[2]});
        const double wmin = std::min({wide[0], wide[1], wide[2]}), wmax = std::max({wide[0], wide[1], wide[2]});
        if ((hmax - hmin > 0.25 || wmax - wmin > 0.25) && ++broken <= 12)
            CHECK(false, "%s: %.2f to %.2f tiles high and %.2f to %.2f wide at 16, 24 and 32 pixels: its choices change with the size", what.c_str(), hmin, hmax, wmin, wmax);
    }
    CHECK(broken == 0, "%d objects break the rules", broken);
    // the choices: every one made, the same again, kept where given; checked against their lists
    for (const Building& b : all) {
        Building open = b;
        for (const BuildingChoice& c : object_choices(b.kind)) *object_choice(open, c.key) = -1;
        const Building s = settled_object(open, 3), t = settled_object(open, 3);
        bool made = s == t;
        for (const BuildingChoice& c : object_choices(b.kind)) made = made && object_choice(s, c.key) >= 0;
        CHECK(made, "%s: the choices left to the seed are not made, or not made the same way twice", name_of_object(b).c_str());
        CHECK(settled_object(b, 3) == b, "%s: a choice that is made is not kept", name_of_object(b).c_str());
    }
    std::string why;
    Building wrong;
    wrong.kind = "crate", wrong.w = 1, wrong.h = 1, wrong.wall = 2;
    CHECK(!check_object(wrong, 8, 8, why) && has(why, "its make is 2"), "a make of crate that is not one: %s", why.c_str());
    // goods: a stack in front of another is lower than what stands there (a barrel, on the ground, counts as a crate),
    // so nothing of the pile hides behind it; a single crate, lower than a tile is deep, may stand before anything
    int piles = 0, before = 0, hidden = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed)
        for (const auto& [w, h] : {std::pair<int, int>{3, 2}, std::pair<int, int>{2, 2}, std::pair<int, int>{1, 2}})
            for (int high = 0; high < 3; ++high) {
                Building g;
                g.kind = "goods", g.w = w, g.h = h, g.storeys = high, g.seed = seed;
                std::vector<int> tall(static_cast<std::size_t>(w * h), 0);  // how high each cell stands, in crates
                for (const building_detail::Good& q : building_detail::plan_goods(g)) {
                    const std::size_t c = static_cast<std::size_t>(static_cast<int>(q.y) * w + static_cast<int>(q.x));
                    tall[c] = std::max(tall[c], q.what == 1 ? 1 : q.level + 1);
                }
                for (int c = w; c < w * h; ++c) {
                    const int front = tall[static_cast<std::size_t>(c)], back = tall[static_cast<std::size_t>(c - w)];
                    if (front < 2 || back == 0) continue;
                    ++before;
                    hidden += front >= back;
                }
                ++piles;
            }
    CHECK(before > 0 && hidden == 0, "goods: of %d stacks of two or more before another, in %d piles, %d are as high as what stands behind them",
          before, piles, hidden);
}

TEST_SUITE(objects_loop) {
    const Tint dusk{find_biome("twilight"), 2, 0}, day{0, 2, 0};
    Building lamp;
    lamp.kind = "lamp", lamp.x = 1, lamp.y = 1, lamp.w = 1, lamp.h = 1;
    for (const int make : {0, 1})
        for (const int T : tile_sizes()) {
            lamp.wall = make;
            const std::string what = std::string(make ? "an electric lamp" : "a lantern") + " at " + std::to_string(T);
            CHECK(object_moves(lamp, dusk, 2) && !object_moves(lamp, day, 2), "%s: moves by day, or not at dusk", what.c_str());
            CHECK(object_frames({lamp}, dusk, 2) == kSmokeFrames && object_frames({lamp}, day, 2) == 1, "%s: %d frames at dusk, %d by day", what.c_str(),
                  object_frames({lamp}, dusk, 2), object_frames({lamp}, day, 2));
            std::set<uint64_t> looks;
            for (int f = 0; f < kSmokeFrames; ++f) looks.insert(image_hash(draw_object(lamp, dusk, 2, 0, f, T)));
            CHECK(looks.size() > 1, "%s: its light does not flicker at dusk", what.c_str());
            // the loop comes round: every frame f is frame f + 8 and f + 16 (and f - 8)
            int off_loop = 0;
            for (int f = 0; f < kSmokeFrames; ++f) {
                const Image one = draw_object(lamp, dusk, 2, 0, f, T);
                off_loop += draw_object(lamp, dusk, 2, 0, f + kSmokeFrames, T).rgba != one.rgba || draw_object(lamp, dusk, 2, 0, f + 2 * kSmokeFrames, T).rgba != one.rgba ||
                            draw_object(lamp, dusk, 2, 0, f - kSmokeFrames, T).rgba != one.rgba;
            }
            CHECK(off_loop == 0, "%s: %d frames of the loop are not those %d frames later or earlier (frame %d is not frame 0)", what.c_str(), off_loop, kSmokeFrames,
                  kSmokeFrames);
            for (int f = 1; f < kSmokeFrames; ++f)
                CHECK(draw_object(lamp, day, 2, 0, f, T).rgba == draw_object(lamp, day, 2, 0, 0, T).rgba, "%s: by day its frame %d is not frame 0", what.c_str(), f);
        }
    // what does not move has one frame, in every world
    for (const Building& kind : {Building{"crate", 1, 1, 1, 1}, Building{"barrel", 1, 1, 1, 1}, Building{"sign", 1, 1, 2, 1}, Building{"goods", 1, 1, 3, 2}}) {
        CHECK(object_frames({kind}, dusk, 2) == 1 && object_frames({kind}, day, 2) == 1, "a %s moves", kind.kind.c_str());
        CHECK(draw_object(kind, dusk, 2, 1, 5).rgba == draw_object(kind, dusk, 2, 1, 0).rgba, "a %s is not the same in every frame", kind.kind.c_str());
    }
    // the frames of what stands: the longest loop of its buildings and objects
    Building hall;
    hall.kind = "hall", hall.x = 4, hall.y = 0, hall.w = 6, hall.h = 6, hall.smoke = 0;
    CHECK(standing_frames({hall}, {}, dusk, 2) == 1 && standing_frames({hall}, {lamp}, dusk, 2) == kSmokeFrames && standing_frames({hall}, {lamp}, day, 2) == 1,
          "the frames of what stands are not the longest loop of its parts");
}

TEST_SUITE(objects_maps) {
    MapSpec spec;
    std::string error;
    const bool ok = read_map(kYard, spec, error);
    CHECK(ok, "the yard does not read: %s", error.c_str());
    if (!ok) return;
    CHECK(spec.objects.size() == 6 && spec.buildings.size() == 2, "the yard reads with %zu objects and %zu buildings", spec.objects.size(), spec.buildings.size());
    if (spec.objects.size() != 6) return;
    // a size left out is the kind's own; the choices as written
    CHECK(spec.objects[0].w == 1 && spec.objects[0].h == 1 && spec.objects[4].w == 3 && spec.objects[4].h == 2 && spec.objects[3].w == 2,
          "the sizes of the objects are read wrongly");
    const std::vector<Building>& read = spec.objects;
    CHECK(object_choice(read[1], "make") == 1 && object_choice(read[1], "paint") == 2 && object_choice(read[3], "points") == 1 && read[5].seed == 9 &&
              object_choice(read[0], "stack") == -1,
          "the choices of the objects are read wrongly");
    // written and read back: the same map; the own size not written
    const std::string text = write_map(spec);
    MapSpec back;
    CHECK(read_map(text, back, error) && back.objects == spec.objects && back.buildings == spec.buildings && back.layers[0].ground == spec.layers[0].ground,
          "the yard does not read back as the same map: %s", error.c_str());
    CHECK(has(text, "object crate 1 6\n") && has(text, "object barrel 3 6 make drum count 2 paint red\n") && has(text, "object sign 7 7 2 1 shows arrow points west\n") &&
              has(text, "object goods 15 6 seed 9\n") == false && has(text, "object goods 15 6 1 1 seed 9\n"),
          "the objects as text:\n%s", text.c_str());

    // baked: one layer of what stands, after the ground; every frame of the map baked is the map drawn whole
    for (const int T : {32, 16}) {
        spec.tile = T;
        const Baked b = bake(spec);
        CHECK(b.layers.size() == 2 && b.layers[1].whole && !b.layers[1].poles && b.layers[1].name == "standing", "at %d: the yard bakes into %zu layers", T, b.layers.size());
        CHECK(b.frames == kSmokeFrames && b.objects.size() == 6 && object_choice(static_cast<const Building&>(b.objects[0]), "stack") >= 0,
              "at %d: %d frames; the objects of the baked map", T, b.frames);
        for (int f = 0; f < kSmokeFrames; ++f) {
            const long diff = differing_pixels(b.picture(f), render_map(spec, f));
            CHECK(diff == 0, "at %d, frame %d: the yard baked differs from the yard drawn whole in %ld pixels", T, f, diff);
        }
        // the files: the JSON lists the objects with their choices, the map for Tiled has them as objects
        const std::string json = baked_json(b, "yard"), tmx = baked_tmx(b, "yard");
        CHECK(has(json, "\"kind\": \"standing\"") && has(json, "\"objects\": [\n    {\"kind\": \"crate\", \"x\": 1, \"y\": 6, \"w\": 1, \"h\": 1, \"make\": ") &&
                  has(json, "\"kind\": \"sign\", \"x\": 7, \"y\": 7, \"w\": 2, \"h\": 1, \"shows\": \"arrow\", \"points\": \"west\""),
              "at %d: the JSON does not list the objects", T);
        CHECK(has(tmx, "<objectgroup") && has(tmx, "name=\"goods\" type=\"goods\" x=\"" + std::to_string(11 * T) + "\" y=\"" + std::to_string(6 * T) + "\" width=\"" +
                                                       std::to_string(3 * T) + "\" height=\"" + std::to_string(2 * T) + "\"") &&
                  has(tmx, "<property name=\"high\" value=\"3\"/>") && has(tmx, "nextobjectid=\"7\""),
              "at %d: the map for Tiled does not list the objects", T);
    }
    spec.tile = 32;

    // a lamp in front of a building stands in front of it: drawn after it, over it
    {
        MapSpec street = spec;
        street.objects = {spec.objects[2]};
        street.buildings = {spec.buildings[0]};
        street.objects[0].x = 3, street.objects[0].y = 5;  // in the street before the house's door
        CHECK(check_map(street, error), "a lamp before a house is refused: %s", error.c_str());
        const Image house = draw_standing(street.buildings, {}, street.W, street.H, tint_of(street), street.seed, 1, 0);
        const Image both = draw_standing(street.buildings, street.objects, street.W, street.H, tint_of(street), street.seed, 1, 0);
        const Image lamp = draw_standing({}, street.objects, street.W, street.H, tint_of(street), street.seed, 1, 0);
        int over = 0, under = 0;
        for (int y = 0; y < both.height; ++y)
            for (int x = 0; x < both.width; ++x)
                if (alpha(lamp.get(x, y)) == 255 && alpha(house.get(x, y)) == 255) (both.get(x, y) == lamp.get(x, y) ? over : under)++;
        CHECK(over > 20 && under == 0, "a lamp before a house: %d of its pixels over the house, %d under it", over, under);
    }

    // no thing of the detail layer stands on an object, or comes near what it draws
    {
        MapSpec dressed = spec;
        dressed.details = 3;
        dressed.biome = "temperate";
        const Baked d = bake(dressed);
        const Image objects = draw_standing({}, dressed.objects, dressed.W, dressed.H, tint_of(dressed), dressed.seed, dressed.weather, 0);
        int on = 0;
        for (const BakedPlaced& p : d.placed) {
            const BakedThing& t = d.thing[static_cast<std::size_t>(p.thing)];
            const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y;
            bool hit = false;
            for (int y = std::max(0, y0); y < std::min(objects.height, y0 + t.h) && !hit; ++y)
                for (int x = std::max(0, x0); x < std::min(objects.width, x0 + t.w) && !hit; ++x) hit = alpha(objects.get(x, y)) != 0;
            on += hit;
        }
        CHECK(!d.placed.empty() && on == 0, "%zu things placed, %d of them on an object or its shadow", d.placed.size(), on);
        CHECK(differing_pixels(d.picture(0), render_map(dressed, 0)) == 0, "the dressed yard baked is not the yard drawn whole");
    }

    // what is refused, and why: off the map, of a size its kind has not, on a building's tile or another object's
    struct Wrong {
        const char* line;
        const char* says;
    };
    const Wrong wrong[] = {
        {"object crate 19 1", "does not lie inside the map"},
        {"object crate 1 1 2 2", "is 2 x 2 tiles; a crate is 1 x 1 tiles"},
        {"object goods 1 1 4 1", "are 4 x 1 tiles; goods are 1 x 1 to 3 x 2 tiles"},
        {"object anvil 1 1", "no kind of object called 'anvil'"},
        {"object lamp 1 1 make gas", "'gas' is not a make of a lamp"},
        {"object lamp 1 1 colour red", "'colour' is not a choice of a lamp"},
        {"object lamp 1 1 make", "has no value"},
        {"object crate 1 1 1", "size is two whole numbers"},
        {"object crate 7 2", "stands on a tile of the house at 6, 1"},
        {"object goods 1 1 3 2\nobject barrel 3 2", "the barrel at 3, 2 stands on a tile of the goods at 1, 1"},
    };
    for (const Wrong& w : wrong) {
        const std::string bad = "view top\nbuilding house 6 1 4 4\n" + std::string(w.line) + "\nlayer town\n" + std::string(20, '2') + "\n" + std::string(20, '2') + "\n" +
                                std::string(20, '2') + "\n" + std::string(20, '2') + "\n" + std::string(20, '2') + "\n" + std::string(20, '2') + "\n";
        MapSpec s;
        std::string e;
        const bool read = read_map(bad, s, e);
        CHECK(!read && has(e, w.says), "the line \"%s\" is %s (%s)", w.line, read ? "read" : "refused, but not as it should be", e.c_str());
        const bool alone = std::string(w.line).find('\n') == std::string::npos && !has(w.says, "stands on");
        if (alone) CHECK(e.rfind("line 3:", 0) == 0, "the error for \"%s\" does not name its line: %s", w.line, e.c_str());
    }
    // the sample maps' objects: on the town's quay and streets and by the works' doors, off the lines and the buildings,
    // the way in to every hall clear: no object on its door's tiles, nor a tile either side of them, in front of it
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL, 5ULL})
        for (const char* scene : {"town", "works"}) {
            MapSpec s;
            sample_map(scene, seed, s);
            CHECK(check_map(s, error), "%s, seed %d: %s", scene, static_cast<int>(seed), error.c_str());
            int on_line = 0, kinds = 0, blocking = 0;
            std::set<std::string> seen;
            for (const Building& o : s.objects) {
                seen.insert(o.kind);
                for (const MapLines& l : s.lines)
                    for (int j = o.y; j < o.y + o.h; ++j)
                        for (int i = o.x; i < o.x + o.w; ++i) on_line += l.on[static_cast<std::size_t>(j) * s.W + i] != 0;
                for (const Building& h : s.buildings) {
                    if (h.kind != "hall") continue;
                    const BuildingOpening door = building_openings(h, s.seed)[0];
                    const int d0 = door.x0 / 32 - 1, d1 = (door.x1 - 1) / 32 + 1, y = h.y + h.h;
                    blocking += o.x < d1 + 1 && o.x + o.w > d0 && o.y <= y + 1 && o.y + o.h > y;
                }
            }
            kinds = static_cast<int>(seen.size());
            const bool town = std::string(scene) == "town";
            CHECK(on_line == 0 && blocking == 0 && (town ? seen.count("lamp") && seen.count("sign") : seen.count("goods") && kinds == 1),
                  "%s, seed %d: %zu objects of %d kinds, %d tiles of them on a line, %d before a door", scene, static_cast<int>(seed), s.objects.size(), kinds, on_line,
                  blocking);
        }
    // a building may not stand on an object's tile either, nor a pole
    {
        MapSpec s = spec;
        Building over = s.buildings[0];
        over.x = 0, over.y = 2, over.w = 4, over.h = 5;
        s.buildings = {over};
        CHECK(!check_map(s, error) && has(error, "the crate at 1, 6 stands on a tile of the house at 0, 2"), "an object under a house: %s", error.c_str());
        s = spec;
        s.poles = {PoleLine{{{6, 5}, {6, 8}}}};
        CHECK(!check_map(s, error) && has(error, "the pole at 6, 5 stands on the lamp at 6, 5"), "a pole on a lamp: %s", error.c_str());
    }
}

TEST_SUITE(lines_patterns) {
    const LineKind& wall = *find_line_kind("wall");
    CHECK(wall.patterns == 4, "the wall has %d patterns", wall.patterns);
    for (const LineKind& k : line_kinds())
        if (std::string(k.name) != "wall") CHECK(k.patterns == 1, "a %s has patterns", k.name);
    // every pattern differs from the plain tile, and from the others, at every size, each way
    for (const int T : tile_sizes()) {
        LineLook look;
        look.kind = "wall";
        look.tile = T;
        look.tint = Tint{0, 4, 0};
        look.seed = 4;
        LineDrawer d(look);
        for (const uint8_t m : {static_cast<uint8_t>(kLineE | kLineW), static_cast<uint8_t>(kLineN | kLineS)}) {
            std::set<uint64_t> looks;
            for (int p = 0; p < d.patterns(); ++p) looks.insert(image_hash(d.tile(LineTile{m, 0, static_cast<uint8_t>(p)})));
            CHECK(static_cast<int>(looks.size()) == d.patterns(), "at %d, mask %d: of %d patterns %zu differ", T, m, d.patterns(), looks.size());
            // a pattern does not go with a fitting, nor on a tile that is not straight
            CHECK(d.tile(LineTile{m, 1, 2}).rgba == d.tile(LineTile{m, 1, 0}).rgba && d.tile(LineTile{kLineN | kLineE, 0, 2}).rgba == d.tile(LineTile{kLineN | kLineE, 0, 0}).rgba,
                  "at %d: a pattern changes a tile with a fitting, or a corner", T);
        }
    }
    // a long straight wall in a baked map: at least two patterns along it, each way; the map baked is the map drawn whole
    MapSpec spec;
    spec.W = 16;
    spec.H = 12;
    spec.seed = 8;
    spec.style = 0;
    spec.details = 0;
    spec.layers = {{"top", std::vector<uint8_t>(static_cast<std::size_t>(17 * 13), 4)}};
    MapLines line;
    line.kind = "wall";
    line.on.assign(static_cast<std::size_t>(16 * 12), 0);
    for (int i = 1; i <= 14; ++i) line.on[static_cast<std::size_t>(3 * 16 + i)] = 1;  // from west to east
    for (int j = 3; j <= 11; ++j) line.on[static_cast<std::size_t>(j * 16 + 14)] = 1;  // and down the east side
    spec.lines = {line};
    std::string why;
    CHECK(check_map(spec, why), "the wall is refused: %s", why.c_str());
    for (const int T : tile_sizes()) {
        spec.tile = T;
        const Baked b = bake(spec);
        if (b.layers.size() != 2) {
            CHECK(false, "at %d: the wall bakes into %zu layers", T, b.layers.size());
            continue;
        }
        const BakedLayer& layer = b.layers[1];
        std::set<int> ew, ns;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                const int k = layer.index[static_cast<std::size_t>(j * spec.W + i)];
                if (k < 0) continue;
                const LineTile& t = layer.line[static_cast<std::size_t>(k)];
                if (t.variant == 0 && t.mask == (kLineE | kLineW)) ew.insert(t.pattern);
                if (t.variant == 0 && t.mask == (kLineN | kLineS)) ns.insert(t.pattern);
            }
        CHECK(ew.size() >= 2 && ns.size() >= 2, "at %d: the straight wall shows %zu patterns from west to east and %zu from north to south", T, ew.size(), ns.size());
        CHECK(differing_pixels(b.picture(0), render_map(spec, 0)) == 0, "at %d: the wall baked is not the wall drawn whole", T);
        CHECK(has(baked_json(b, "wall"), "\"patterns\": 4") && has(baked_json(b, "wall"), "\"pattern\": "), "at %d: the JSON does not tell of the patterns", T);
    }
    // the patterns come from the seed and the place: the same again, others with another seed or another salt
    LineGrid g(16, 12);
    g.on = line.on;
    fit_fittings(g, wall, 8);
    LineGrid again = g, other = g, salted = g;
    fit_fittings(again, wall, 8);
    fit_fittings(other, wall, 9);
    fit_fittings(salted, wall, 8, 1);
    CHECK(again.pattern == g.pattern && other.pattern != g.pattern && salted.pattern != g.pattern, "the patterns do not come from the seed and the place");
    int off = 0;
    for (int j = 0; j < g.H; ++j)
        for (int i = 0; i < g.W; ++i) off += g.pattern[static_cast<std::size_t>(j * g.W + i)] != 0 && !straight_mask(g.mask(i, j));
    CHECK(off == 0, "%d tiles that are not straight have a pattern", off);
}
