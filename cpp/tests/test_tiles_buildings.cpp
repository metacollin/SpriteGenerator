// Tile generator checks for buildings, each designed whole from its footprint:
//  * buildings_choices: every choice left to the seed is made, and made the same way again; the choices a map
//    makes are kept; a building that does not fit its map, or is of no kind, is refused, and the reason says why
//  * buildings_draw: a house draws inside its rectangle and its reach, nothing to the left of it; its front is
//    opaque; its door is in the middle of its foot; its windows clear of the door and of each other, and the whole
//    front a mirror image about the door; every wall, roof, shape and number of storeys can be drawn
//  * buildings_motion: smoke rises in a loop of eight frames; a cold chimney does not move
//  * buildings_weather: an old roof has moss and gaps; frost lays snow on the roofs; at dusk windows are lit
//  * buildings_bake: a map with houses bakes into a layer of buildings cut from the houses drawn whole: the baked
//    map in every frame is the ground with the houses over it; no thing of the detail layer stands on a house; a map
//    with buildings reads back from text, and a wrong building line names its line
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

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

Building house(int w, int h, uint64_t seed, int wall = -1, int roof = -1, int shape = -1, int storeys = -1) {
    Building b;
    b.x = 2, b.y = 2, b.w = w, b.h = h;
    b.wall = wall, b.roof = roof, b.shape = shape, b.storeys = storeys;
    b.seed = seed;
    return b;
}

}  // namespace

TEST_SUITE(buildings_choices) {
    // The kinds and the choices, and how a map names them.
    CHECK(find_building_kind("house") && !find_building_kind("castle") && building_kinds().size() >= 1, "the kinds of building");
    const std::vector<BuildingChoice>& choices = building_choices();
    std::set<std::string> keys;
    for (const BuildingChoice& c : choices) keys.insert(c.key);
    CHECK(keys == std::set<std::string>({"storeys", "wall", "roof", "shape", "paint", "smoke"}), "the choices of a building");
    Building b;
    int* wall = building_choice(b, "wall");
    CHECK(wall == &b.wall && !building_choice(b, "colour") && building_choice(static_cast<const Building&>(b), "roof") == -1, "the choices are not found by name");

    // Every choice is made, and made again the same way; a choice that is made already is kept.
    std::set<std::vector<int>> seen;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        const Building a = settled(house(5, 6, 0), seed), again = settled(house(5, 6, 0), seed);
        CHECK(a == again && a.seed != 0, "seed %d: a house is not settled the same way twice", static_cast<int>(seed));
        for (const BuildingChoice& c : choices) {
            const int v = building_choice(a, c.key);
            CHECK(v >= 0 && v < static_cast<int>(c.values.size()), "seed %d: the %s of a house is %d", static_cast<int>(seed), c.key, v);
        }
        seen.insert({a.storeys, a.wall, a.roof, a.shape, a.paint, a.smoke});
        Building fixed = house(5, 6, 0, 1, 3, 2, 0);
        fixed.paint = 2;
        fixed.smoke = 0;
        const Building f = settled(fixed, seed);
        CHECK(f.wall == 1 && f.roof == 3 && f.shape == 2 && f.storeys == 0 && f.paint == 2 && f.smoke == 0, "seed %d: the choices of the map are not kept", static_cast<int>(seed));
        // what the seed chooses for the others does not change when a map makes one of the choices
        Building one = house(5, 6, 0);
        one.wall = a.wall;
        CHECK(settled(one, seed) == a, "seed %d: making one choice changes the others", static_cast<int>(seed));
        // a house too low for two storeys has one
        CHECK(settled(house(5, 4, 0), seed).storeys == 0, "seed %d: a house four tiles high has two storeys", static_cast<int>(seed));
    }
    CHECK(seen.size() >= 30, "40 seeds make %zu different houses", seen.size());
    // two houses at two places of one map differ
    Building left = house(5, 6, 0), right = house(5, 6, 0);
    right.x = 9;
    CHECK(settled(left, 3).seed != settled(right, 3).seed, "two houses of a map have one seed");

    // What is refused, and why.
    struct Bad {
        Building b;
        const char* says;
    };
    Building unknown = house(5, 5, 1);
    unknown.kind = "castle";
    Building beyond = house(5, 5, 1);
    beyond.x = 18;
    Building tiny = house(2, 5, 1);
    Building wrong = house(5, 5, 1);
    wrong.roof = 9;
    Building low = house(5, 4, 1);
    low.storeys = 1;
    const Bad bad[] = {{unknown, "castle"}, {beyond, "does not lie inside the map"}, {tiny, "3 to 12 tiles wide"}, {wrong, "roof is 9"}, {low, "two storeys needs 5"}};
    for (const Bad& x : bad) {
        std::string why;
        CHECK(!check_building(x.b, 20, 12, why) && why.find(x.says) != std::string::npos, "a wrong building is passed, or not said why (\"%s\")", why.c_str());
    }
    std::string why;
    CHECK(check_building(house(5, 5, 1), 20, 12, why), "a good building is refused: %s", why.c_str());
}

TEST_SUITE(buildings_draw) {
    const Tint tint{0, 5};
    std::set<uint64_t> looks;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        const Building b = house(4 + static_cast<int>(seed % 4), 5 + static_cast<int>(seed % 3), seed);
        const Building s = settled(b, 9);
        const Image img = draw_building(b, tint, 9);
        const int W = 32 * b.w, H = 32 * b.h, M = kBuildingReach;
        CHECK(img.width == W + 2 * M && img.height == H + 2 * M, "seed %d: the picture of a house is %d x %d", static_cast<int>(seed), img.width, img.height);
        CHECK(differing_pixels(img, draw_building(b, tint, 9)) == 0, "seed %d: a house is not drawn the same way twice", static_cast<int>(seed));
        looks.insert(image_hash(img));
        // nothing to the left of it; nothing far below or right of it
        long stray = 0;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                const bool left = x < M, low = y >= M + H + 10, right = x >= M + W + 16;
                if (left || low || right) stray += alpha(img.get(x, y)) != 0;
            }
        CHECK(stray == 0, "seed %d: %ld pixels drawn to the left of the house, or far below or right of it", static_cast<int>(seed), stray);
        // the front is solid, from wall to wall, along its foot
        long holes = 0;
        for (int y = M + H - 20; y < M + H; ++y)
            for (int x = M + 4; x < M + W - 4; ++x) holes += alpha(img.get(x, y)) != 255;
        CHECK(holes == 0, "seed %d: %ld pixels of the foot of the front are not opaque", static_cast<int>(seed), holes);
        // the door in the middle of the foot; the windows inside the front, clear of the door and of each other, and
        // the whole front its own mirror image
        const std::vector<BuildingOpening> open = building_openings(b, 9);
        CHECK(!open.empty() && open[0].door, "seed %d: the first opening is not a door", static_cast<int>(seed));
        if (open.empty()) continue;
        const int ox = 32 * b.x, oy = 32 * b.y;
        const BuildingOpening& door = open[0];
        CHECK(door.y1 == oy + H && door.x0 + door.x1 == 2 * ox + W && door.x1 - door.x0 >= 24 && door.y1 - door.y0 >= 40, "seed %d: the door is at %d..%d, %d..%d",
              static_cast<int>(seed), door.x0 - ox, door.x1 - ox, door.y0 - oy, door.y1 - oy);
        int doors = 0, outside = 0, overlaps = 0, unmatched = 0;
        for (std::size_t k = 0; k < open.size(); ++k) {
            const BuildingOpening& o = open[k];
            doors += o.door;
            outside += o.x0 < ox + 4 || o.x1 > ox + W - 4 || o.y0 < oy || o.y1 > oy + H;
            for (std::size_t q = k + 1; q < open.size(); ++q) {
                const BuildingOpening& p = open[q];
                overlaps += o.x0 < p.x1 && p.x0 < o.x1 && o.y0 < p.y1 && p.y0 < o.y1;
            }
            bool mirrored = false;
            for (const BuildingOpening& p : open)
                mirrored = mirrored || (p.door == o.door && p.y0 == o.y0 && p.y1 == o.y1 && p.x0 - ox == ox + W - o.x1 && p.x1 - ox == ox + W - o.x0);
            unmatched += !mirrored;
        }
        CHECK(doors == 1 && outside == 0 && overlaps == 0 && unmatched == 0, "seed %d (%d storeys, shape %d): %d doors, %d openings outside the front, %d overlap, %d not mirrored",
              static_cast<int>(seed), s.storeys + 1, s.shape, doors, outside, overlaps, unmatched);
    }
    CHECK(looks.size() == 24, "24 seeds draw %zu different houses", looks.size());
    // every wall, roof and shape, of one or of two storeys, can be drawn, and each choice changes the picture
    std::set<uint64_t> all;
    int poor = 0;
    for (int wall = 0; wall < 4; ++wall)
        for (int roof = 0; roof < 4; ++roof)
            for (int shape = 0; shape < 3; ++shape) {
                const int storeys = (wall + roof + shape) % 2;
                const Image img = draw_building(house(4, 5 + storeys, 77, wall, roof, shape, storeys), tint, 9);
                all.insert(image_hash(img));
                std::set<uint32_t> colours;
                for (int y = 0; y < img.height; ++y)
                    for (int x = 0; x < img.width; ++x)
                        if (alpha(img.get(x, y)) == 255) colours.insert(img.get(x, y));
                poor += colours.size() < 40;
            }
    CHECK(all.size() == 48 && poor == 0, "48 designs draw %zu different houses, %d of them in fewer than 40 colours", all.size(), poor);
}

TEST_SUITE(buildings_motion) {
    const Tint tint{0, 5};
    Building smoking = house(5, 6, 31);
    smoking.smoke = 1;
    Building cold = smoking;
    cold.smoke = 0;
    std::set<uint64_t> frames;
    for (int f = 0; f < kSmokeFrames; ++f) {
        const Image img = draw_building(smoking, tint, 1, 0, f);
        frames.insert(image_hash(img));
        CHECK(differing_pixels(img, draw_building(smoking, tint, 1, 0, f + kSmokeFrames)) == 0, "frame %d: the smoke does not come round in %d frames", f, kSmokeFrames);
        CHECK(differing_pixels(draw_building(cold, tint, 1, 0, f), draw_building(cold, tint, 1, 0, 0)) == 0, "frame %d: a cold chimney moves", f);
        // the smoke stays above the roof: frames differ only above the house's rectangle
        const Image first = draw_building(smoking, tint, 1, 0, 0);
        long low = 0;
        for (int y = kBuildingReach + 16; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) low += img.get(x, y) != first.get(x, y);
        CHECK(low == 0, "frame %d: %ld pixels of the house below its top change with the smoke", f, low);
    }
    CHECK(frames.size() == static_cast<std::size_t>(kSmokeFrames), "the smoke has %zu different frames of %d", frames.size(), kSmokeFrames);
    // The smoke rises two pixels a frame, the step from the last frame round to the first too: the next frame is
    // this one moved up two pixels, but for what the plume's shape and shading change, and the step round the loop
    // changes no more than the others. And no dark dot in the middle of a puff: no clear pixel that the smoke all
    // but closes in on.
    {
        Building b = house(5, 6, 13);
        b.smoke = 1;
        std::vector<Image> fr;
        for (int f = 0; f < kSmokeFrames; ++f) fr.push_back(draw_building(b, tint, 1, 0, f));
        const int top = kBuildingReach - 16;  // above the chimney: smoke alone
        const auto smoky = [&](const Image& img, int x, int y) { return alpha(img.get(x, y)) >= 100; };
        long worst = 0, last = 0, still_least = 1L << 30;
        for (int f = 0; f < kSmokeFrames; ++f) {
            const Image &a = fr[static_cast<std::size_t>(f)], &c = fr[static_cast<std::size_t>((f + 1) % kSmokeFrames)];
            long still = 0, risen = 0;
            for (int y = 0; y + 2 < top; ++y)
                for (int x = 0; x < a.width; ++x) {
                    still += smoky(a, x, y) != smoky(c, x, y);
                    risen += smoky(a, x, y + 2) != smoky(c, x, y);
                }
            still_least = std::min(still_least, still);
            if (f + 1 < kSmokeFrames) worst = std::max(worst, risen);
            else last = risen;
        }
        CHECK(still_least > 0 && last * 2 <= worst * 3, "the smoke does not rise evenly: a step changes %ld pixels at least; moved up two pixels, the step round the loop "
              "differs in %ld, the others in %ld at most", still_least, last, worst);
        // (the waves lie where they lie in the picture: houses whose chimneys stand higher or lower see other parts)
        std::vector<Image> more;
        for (int shape = 0; shape < 3; ++shape)
            for (int h = 5; h <= 8; ++h) {
                Building other = house(5, h, 17 + static_cast<uint64_t>(h), -1, -1, shape, 0);
                other.smoke = 1;
                for (int f = 0; f < kSmokeFrames; ++f) more.push_back(draw_building(other, tint, 1, 0, f));
            }
        // a clear pixel with smoke on seven sides or all eight is a dark dot in a puff
        int holes = 0;
        for (const Image& img : more)
            for (int y = 1; y < top; ++y)
                for (int x = 1; x + 1 < img.width; ++x) {
                    if (smoky(img, x, y)) continue;
                    int around = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) around += (dx || dy) && smoky(img, x + dx, y + dy);
                    holes += around >= 7;
                }
        CHECK(holes == 0, "%d dark dots in the smoke of %zu pictures", holes, more.size());
    }
    CHECK(building_frames({smoking}, 1) == kSmokeFrames && building_frames({cold}, 1) == 1 && building_frames({}, 1) == 1, "the loop of the buildings of a map");
}

TEST_SUITE(buildings_weather) {
    // An old roof has moss and gaps: it changes, and only above the walls' tops it changes most.
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        const Building b = house(5, 6, seed, -1, static_cast<int>(seed % 2), 0, 0);
        const Image fresh = draw_building(b, Tint{0, 5}, 1, 0), old = draw_building(b, Tint{0, 5}, 1, 2), worn = draw_building(b, Tint{0, 5}, 1, 1);
        const long changed_old = differing_pixels(fresh, old), changed_worn = differing_pixels(fresh, worn);
        const long roof = 32 * 5 * (32 * 6 - 64);
        CHECK(changed_worn > roof / 200 && changed_old > 2 * changed_worn && changed_old < roof / 3, "seed %d: weather changes %ld pixels when worn, %ld when old, of %ld of roof",
              static_cast<int>(seed), changed_worn, changed_old, roof);
    }
    // Frost lays snow on the roofs; at dusk the windows are lit.
    const int frost = find_biome("frost"), dusk = find_biome("twilight");
    CHECK(frost >= 0 && dusk >= 0, "the biomes frost and twilight");
    const Building b = house(6, 6, 12, 0, 1, 0, 1);
    const Image snowy = draw_building(b, Tint{frost, 5}, 1), plain = draw_building(b, Tint{0, 5}, 1);
    long white_snow = 0, white_plain = 0;
    const int roof_rows = 32 * 6 - 118;  // two storeys
    for (const auto& [img, count] : {std::pair<const Image*, long*>{&snowy, &white_snow}, {&plain, &white_plain}})
        for (int y = kBuildingReach; y < kBuildingReach + roof_rows; ++y)
            for (int x = kBuildingReach; x < kBuildingReach + 32 * 6; ++x) {
                const uint32_t p = img->get(x, y);
                const int r = p & 255, g = (p >> 8) & 255, bl = (p >> 16) & 255;
                *count += alpha(p) == 255 && r > 200 && g > 200 && bl > 200;
            }
    CHECK(white_snow > (32 * 6) * roof_rows / 2 && white_plain < 100, "%ld white pixels on a roof in frost, %ld in the temperate world", white_snow, white_plain);
    const Image lit = draw_building(b, Tint{dusk, 5}, 1);
    long warm = 0;
    for (int y = 0; y < lit.height; ++y)
        for (int x = 0; x < lit.width; ++x) {
            const uint32_t p = lit.get(x, y);
            const int r = p & 255, g = (p >> 8) & 255, bl = (p >> 16) & 255;
            warm += alpha(p) == 255 && r > 190 && g > 140 && bl < 140;
        }
    CHECK(warm > 100, "at dusk only %ld pixels of lit windows", warm);
}

TEST_SUITE(buildings_bake) {
    // A small street: grass, a street of cobbles, three houses with their fronts on it.
    MapSpec spec;
    spec.W = 18;
    spec.H = 10;
    spec.seed = 4;
    spec.weather = 1;
    spec.details = 0;
    spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>(19 * 11), 2)}};
    for (int j = 7; j <= 8; ++j)
        for (int i = 0; i <= 18; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * 19 + i)] = 3;
    const auto add = [&](int x, int y, int w, int h) {
        Building b;
        b.x = x, b.y = y, b.w = w, b.h = h;
        spec.buildings.push_back(b);
    };
    add(1, 2, 5, 5);
    add(7, 1, 5, 6);
    add(13, 2, 4, 5);
    spec.buildings[1].smoke = 1;
    std::string why;
    CHECK(check_map(spec, why), "the street is refused: %s", why.c_str());
    const Baked b = bake(spec);
    CHECK(b.layers.size() == 2 && b.layers[1].buildings && b.layers[1].name == "buildings" && !b.layers[0].buildings, "a map with houses bakes into %zu layers", b.layers.size());
    CHECK(b.frames == kSmokeFrames && b.buildings.size() == 3 && b.buildings[1].smoke == 1 && b.buildings[0].wall >= 0, "the loop, or the buildings of the baked map");
    if (b.layers.size() != 2) return;
    const Tint tint{0, spec.seed};
    Tiler tiler(weathered(stack_of("town"), spec.weather), staging_of(spec), tint, spec.seed);
    const TileMap m = tile_map(spec, 0);
    for (const int f : {0, 3, 7}) {
        Image expect = tiler.assemble(m, f);
        over(expect, draw_buildings(spec.buildings, spec.W, spec.H, tint, spec.seed, spec.weather, f));
        CHECK(differing_pixels(b.picture(f), expect) == 0, "frame %d: %ld pixels of the baked map are not those of the ground with the houses over it", f,
              differing_pixels(b.picture(f), expect));
    }
    // the layer of buildings: tiles that look alike in every frame are one tile; still places have one frame
    const BakedLayer& layer = b.layers[1];
    std::set<std::vector<uint64_t>> distinct;
    int moving = 0, empty = 0;
    for (const BakedTile& t : layer.tiles) {
        std::vector<uint64_t> key;
        for (const int c : t.cells) {
            Image cut;
            cut.resize(32, 32);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) cut.set(x, y, layer.sheet.get((c % layer.columns) * 32 + x, (c / layer.columns) * 32 + y));
            key.push_back(image_hash(cut));
        }
        distinct.insert(key);
        moving += t.cells.size() > 1;
        CHECK(t.cells.size() == 1 || t.cells.size() == static_cast<std::size_t>(kSmokeFrames), "a tile of the buildings has a loop of %zu frames", t.cells.size());
    }
    for (const int k : layer.index) empty += k < 0;
    CHECK(distinct.size() == layer.tiles.size() && moving > 0 && moving < 12 && empty > 0, "%zu tiles of buildings, %zu different, %d move, %d places empty", layer.tiles.size(),
          distinct.size(), moving, empty);
    // the JSON says where the doors are
    const std::string json = baked_json(b, "map");
    const BuildingOpening door = building_openings(spec.buildings[0], spec.seed)[0];
    CHECK(json.find("\"kind\": \"buildings\"") != std::string::npos &&
              json.find("{\"door\": true, \"box\": [" + std::to_string(door.x0) + ", " + std::to_string(door.y0) + ", " + std::to_string(door.x1) + ", " + std::to_string(door.y1) +
                        "]}") != std::string::npos,
          "the JSON does not name the layer of buildings or the door of the first house");

    // With the detail layer, nothing stands on a house, in its shadow or on its step: no thing's picture comes
    // near a pixel that the houses draw (smoke aside: it drifts over things).
    MapSpec dressed = spec;
    dressed.details = 2;
    for (Building& h : dressed.buildings) h.smoke = 0;
    const Baked d = bake(dressed);
    const Image houses = draw_buildings(dressed.buildings, spec.W, spec.H, tint, spec.seed, spec.weather, 0);
    int on_house = 0;
    for (const BakedPlaced& p : d.placed) {
        const BakedThing& t = d.thing[static_cast<std::size_t>(p.thing)];
        const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y;
        bool hit = false;
        for (int y = std::max(0, y0); y < std::min(houses.height, y0 + t.h) && !hit; ++y)
            for (int x = std::max(0, x0); x < std::min(houses.width, x0 + t.w) && !hit; ++x) hit = alpha(houses.get(x, y)) != 0;
        on_house += hit;
    }
    CHECK(!d.placed.empty() && on_house == 0 && d.things_after == 1, "%zu things placed, %d of them on a house or its shadow; drawn after layer %d", d.placed.size(),
          on_house, d.things_after);
    // A map drawn whole is the map baked: with houses and things, and in side view, where things stand between layers.
    for (const int f : {0, 4})
        CHECK(differing_pixels(render_map(dressed, f), d.picture(f)) == 0, "frame %d: the street drawn whole is not the street baked (%ld pixels differ)", f,
              differing_pixels(render_map(dressed, f), d.picture(f)));
    MapSpec side;
    CHECK(sample_map("side", 3, side), "no side view to draw");
    const Baked bs = bake(side);
    CHECK(differing_pixels(render_map(side, 1), bs.picture(1)) == 0, "the side view drawn whole is not the side view baked (%ld pixels differ)",
          differing_pixels(render_map(side, 1), bs.picture(1)));

    // The map as text, and back.
    spec.buildings[0].wall = 2;
    spec.buildings[0].roof = 3;
    spec.buildings[2].seed = 77;
    MapSpec back;
    std::string error;
    const std::string text = write_map(spec);
    CHECK(read_map(text, back, error) && back.buildings == spec.buildings && back.layers[0].ground == spec.layers[0].ground, "a map with houses does not read back: %s",
          error.c_str());
    CHECK(text.find("building house 1 2 5 5 wall brick roof thatch\n") != std::string::npos && text.find("seed 77") != std::string::npos, "the buildings of the map as text");
    // wrong lines are refused, and named
    struct Wrong {
        const char* line;
        const char* says;
    };
    const Wrong wrong[] = {
        {"building castle 1 1 4 4", "no kind of building called 'castle'"},
        {"building house 1 1 4", "building KIND X Y W H"},
        {"building house 1 1 4 x", "whole numbers"},
        {"building house 1 1 5 5 wall", "has no value"},
        {"building house 1 1 5 5 colour red", "'colour' is not a choice"},
        {"building house 1 1 5 5 roof tin", "'tin' is not a roof"},
        {"building house 15 1 5 5", "does not lie inside the map"},
        {"building house 1 1 5 5\nbuilding house 3 1 5 5", "overlap"},
    };
    for (const Wrong& w : wrong) {
        const std::string bad = "view top\nbuilding house 6 1 4 4\n" + std::string(w.line) + "\nlayer town\n" + std::string(11, '2') + "\n" + std::string(11, '2') + "\n" +
                                std::string(11, '2') + "\n" + std::string(11, '2') + "\n" + std::string(11, '2') + "\n" + std::string(11, '2') + "\n" + std::string(11, '2') + "\n";
        MapSpec s;
        std::string e;
        const bool read = read_map(bad, s, e);
        CHECK(!read && e.find(w.says) != std::string::npos, "the line \"%s\" is %s (%s)", w.line, read ? "read" : "refused, but not as it should be", e.c_str());
        if (std::string(w.says) != "overlap") CHECK(e.rfind("line 3:", 0) == 0, "the error for \"%s\" does not name its line: %s", w.line, e.c_str());
    }
}
