// Tile generator checks for houses as volumes on a plan grown by a grammar (see buildings_house.cpp):
//  * houses_plans: every plan, shape, number of storeys and of more parts, on rectangles of several sizes: the plan
//    keeps its volumes inside the rectangle, on the ground and on the screen; no volume overlaps another but where a
//    part joins the main block; every volume stands under a roof; a wing behind shows well above the main roof (so that it
//    reads as a wing, not as a small peak), its caps too; there is exactly one door, the first of the
//    openings, on a front that faces the street (of the main block or of a wing), and nothing stands between it and
//    the street; drawn at 16, 24 and 32 pixels a house stays inside its rectangle and its reach (nothing at the edge
//    of its picture, nothing west of its rectangle), comes out the same twice, its openings where they are at 32
//    scaled, and its choices are the same whatever the size of the tiles; over every rectangle a house may have and
//    every choice, what check_building passes is laid out as it was settled, its chimney on the screen too
//  * houses_symmetry: a U or a T with no part that breaks it is its own mirror image: its volumes and fronts come in
//    mirrored pairs, and drawn at 16 pixels, its solid pixels are their own mirror image; every front of every house
//    has its windows mirrored about its middle or its door
//  * houses_roofs: the courses of a roof's slopes run along their eaves (on a slope that faces the south a course is
//    a row of the screen, on one that faces east or west a column), and meet the next slope's in a hip; where a lower
//    roof runs into a higher one, what is drawn is the nearer surface, whatever the order they are drawn in
//  * houses_variety: over 60 seeds on a few rectangles, many plans, many sets of parts, many silhouettes
//  * houses_dusk: in no row of windows of a house (a row of dormers too) are two lit alone that are mirror images about
//    its door or about the middle of their front (of the row), over many seeds; some are lit
//  * houses_maps: maps with the new choices read back from text, and the JSON lists the parts of a house; what a
//    house asks for that does not fit is refused, and the reason names the size it needs, which is enough; the town
//    baked is the town drawn whole
//  * houses_view: the view houses (and everything else that stands) are seen in (tops at a half): a level circle is an
//    ellipse twice as wide as it is deep, at a height the same ellipse moved up as many rows; the top of a box shows half
//    as deep as it is, its south face as tall; the shadow of a post falls 0.4 of its height east and 0.2 south on the
//    screen; a point found from its row and depth is the point
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/buildings_internal.hpp"
#include "../src/tiles/solids.hpp"
#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "tiles_houses_checks.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using building_detail::HousePlan;
using building_detail::plan_house;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

Building a_house(int w, int h, uint64_t seed, int plan = -1, int shape = -1, int storeys = -1, int adds = -1) {
    Building b;
    b.x = 2, b.y = 3, b.w = w, b.h = h;
    b.plan = plan, b.shape = shape, b.storeys = storeys, b.adds = adds;
    b.seed = seed;
    return b;
}

// (The rules that every house keeps are worked out in architecture_rules.cpp, which these checks share with the checks
// of architectures and with the generator of architectures: house_volumes_broken, house_door_broken,
// house_mirror_broken, house_lights_broken; each gives the first rule a plan breaks, or nothing. What holds of a house
// as it is drawn, and of every house that check_building passes, is in tiles_houses_checks.hpp, which the checks of
// architectures share too.)
using house_checks::house_drawn_broken;
using house_checks::house_mirror_drawn_broken;
using house_checks::houses_not_as_settled;
using building_detail::house_door_broken;
using building_detail::house_lights_broken;
using building_detail::house_lit_windows;
using building_detail::house_mirror_broken;
using building_detail::house_volumes_broken;

}  // namespace

TEST_SUITE(houses_plans) {
    const Tint tint{0, 5};
    const int rects[][2] = {{5, 6}, {6, 7}, {7, 8}, {8, 8}, {6, 6}, {5, 8}, {8, 7}};
    int laid = 0, refused = 0, drawn = 0;
    std::set<int> plans_laid, shapes_laid, adds_laid, storeys_laid, walls_drawn, roofs_drawn, plans_drawn;
    for (int plan = 0; plan < 5; ++plan)
        for (int shape = 0; shape < 3; ++shape)
            for (int storeys = 0; storeys < 2; ++storeys)
                for (int adds = 0; adds < 4; ++adds)
                    for (const auto& r : rects) {
                        const uint64_t seed = static_cast<uint64_t>(((plan * 3 + shape) * 2 + storeys) * 4 + adds) * 97 + static_cast<uint64_t>(r[0] * 10 + r[1]);
                        const Building b = a_house(r[0], r[1], seed, plan, shape, storeys, adds);
                        std::string why;
                        if (!check_building(b, 40, 40, why)) {
                            ++refused;
                            CHECK(why.find("needs") != std::string::npos || why.find("room for") != std::string::npos, "a refusal that names nothing: %s", why.c_str());
                            continue;
                        }
                        ++laid;
                        const Building s = settled(b, 9);
                        CHECK(s.plan == plan && s.shape == shape && s.storeys == storeys && s.adds == adds, "the choices of the map are not kept (plan %d)", plan);
                        const HousePlan P = plan_house(s);
                        const std::string name = "plan " + std::to_string(plan) + " shape " + std::to_string(shape) + " storeys " + std::to_string(storeys + 1) +
                                                 " adds " + std::to_string(adds) + " in " + std::to_string(r[0]) + "x" + std::to_string(r[1]);
                        plans_laid.insert(plan), shapes_laid.insert(shape), adds_laid.insert(adds), storeys_laid.insert(storeys);
                        // the volumes: the main block first, as many more parts as were asked for, every one under a roof, inside
                        // the rectangle on the ground and on the screen (a tower's roof, a round one too, within its square and
                        // its eaves), its shadow in the reach; a wing behind shows well above the main roof (so that it reads as
                        // a wing, not as a small peak); no volume overlaps another but where a part joins the main block, or a
                        // porch the front it stands before
                        const std::string volumes = house_volumes_broken(s, P);
                        CHECK(volumes.empty(), "%s: %s", name.c_str(), volumes.c_str());
                        // one door, first, on the street side of the main block or of a wing, on the foot of its front; nothing
                        // between it and the street
                        const std::string door = house_door_broken(s, P, 9);
                        CHECK(door.empty(), "%s: %s", name.c_str(), door.c_str());
                        if (P.fronts.empty()) continue;
                        // drawn at every size, for a share of them: every plan, and every wall and roof among them
                        if (laid % 9 != 0) continue;
                        Building d = s;
                        d.wall = drawn % 4, d.roof = (drawn / 4) % 4, d.smoke = drawn % 2;
                        walls_drawn.insert(d.wall), roofs_drawn.insert(d.roof), plans_drawn.insert(plan);
                        ++drawn;
                        // at 16, 24 and 32 pixels: inside its rectangle and its reach (nothing at the edge of its picture, nothing to
                        // the west of its rectangle, nothing far below it), the same twice, its openings where they are at 32,
                        // scaled, and its choices the same whatever the size of the tiles
                        const std::string as_drawn = house_drawn_broken(d, tint, 9);
                        CHECK(as_drawn.empty(), "%s: %s", name.c_str(), as_drawn.c_str());
                    }
    CHECK(laid > 300 && refused > 20 && plans_laid.size() == 5 && shapes_laid.size() == 3 && adds_laid.size() == 4 && storeys_laid.size() == 2,
          "%d houses laid out, %d refused; plans %zu, shapes %zu, numbers of parts %zu, storeys %zu", laid, refused, plans_laid.size(), shapes_laid.size(),
          adds_laid.size(), storeys_laid.size());
    CHECK(drawn >= 30 && plans_drawn.size() == 5 && walls_drawn.size() == 4 && roofs_drawn.size() == 4, "%d houses drawn at three sizes: plans %zu, walls %zu, roofs %zu", drawn,
          plans_drawn.size(), walls_drawn.size(), roofs_drawn.size());

    // Every rectangle a house may have, every choice of plan, shape, storeys and more parts (each given, or left to the
    // seed), two seeds: what check_building passes is laid out as it was settled (its plan, as many more parts), every
    // volume and the top of its chimney inside the rectangle on the screen. (Room counted with some parts and not with
    // fewer would leave a house the seed settled without its plan.)
    int passed = 0;
    const std::vector<std::string> wrong = houses_not_as_settled(0, 2, passed);
    for (std::size_t k = 0; k < wrong.size() && k < 5; ++k) CHECK(false, "%s", wrong[k].c_str());
    CHECK(passed > 10000 && wrong.empty(), "%d houses passed over every rectangle and choice, %zu not laid out as settled", passed, wrong.size());
}

TEST_SUITE(houses_symmetry) {
    const Tint tint{0, 5};
    int symmetric = 0, fronts = 0;
    const int rects[][2] = {{7, 8}, {8, 8}, {6, 7}, {8, 7}};
    for (uint64_t seed = 1; seed <= 24; ++seed)
        for (const int plan : {2, 3}) {
            const auto& r = rects[seed % 4];
            Building b = a_house(r[0], r[1], seed * 13 + static_cast<uint64_t>(plan), plan, static_cast<int>(seed % 3), -1, static_cast<int>(seed % 3));
            std::string why;
            if (!check_building(b, 40, 40, why)) b.adds = 0;
            if (!check_building(b, 40, 40, why)) continue;
            b.smoke = 0;  // (its smoke leans with the wind)
            const Building s = settled(b, 3);
            const HousePlan P = plan_house(s);
            CHECK(P.symmetric, "a %s (seed %d) is not its own mirror image", plan == 2 ? "T" : "U", static_cast<int>(seed));
            if (!P.symmetric) continue;
            ++symmetric;
            // its volumes and fronts in mirrored pairs about the axis
            const std::string mirror = house_mirror_broken(P);
            CHECK(mirror.empty(), "a %s (seed %d): %s", plan == 2 ? "T" : "U", static_cast<int>(seed), mirror.c_str());
            // drawn at 16 pixels, its solid pixels are their own mirror image (its smoke and shadow are not solid)
            const std::string drawn = house_mirror_drawn_broken(s, P, tint, 3);
            CHECK(drawn.empty(), "a %s (seed %d) %s", plan == 2 ? "T" : "U", static_cast<int>(seed), drawn.c_str());
        }
    CHECK(symmetric >= 30, "%d houses that are their own mirror image", symmetric);
    // every front of every house: its windows mirrored about its middle or its door
    for (uint64_t seed = 1; seed <= 120; ++seed) {
        const Building s = settled(a_house(5 + static_cast<int>(seed % 4), 6 + static_cast<int>(seed % 3), seed * 7), 1);
        const HousePlan P = plan_house(s);
        fronts += static_cast<int>(P.fronts.size());
        const std::string mirror = house_mirror_broken(P);
        CHECK(mirror.empty(), "seed %d: %s", static_cast<int>(seed), mirror.c_str());
    }
    CHECK(fronts > 200, "%d fronts looked at", fronts);
}

TEST_SUITE(houses_roofs) {
    using namespace building_detail;
    // On each slope of a roof, the courses run along its eaves: on one that faces the south, the run up from the eaves
    // is the same all along a row of the screen; on one that faces east or west, all down a column.
    for (const Roof::Kind kind : {Roof::gable_x, Roof::hip, Roof::gable_y}) {
        Pic p(200, 220, 0);
        Solids so(p, standing_view(200));
        Roof r;
        r.kind = kind;
        r.pitch = building_detail::kHousePitch;
        r.x0 = 40, r.x1 = 150, r.y0 = 90, r.y1 = 180, r.zw = 60;
        std::vector<Surf> seen(static_cast<std::size_t>(200 * 220));
        std::vector<uint8_t> has(seen.size(), 0);
        add_roof(so, r, [&](const Surf& f) {
            const int x = f.sx, y = f.sy;
            if (x >= 0 && y >= 0 && x < 200 && y < 220) {
                seen[static_cast<std::size_t>(y) * 200 + x] = f;
                has[static_cast<std::size_t>(y) * 200 + x] = 1;
            }
            return building_detail::Paint{kSlate, 5};
        });
        // (what the skin was told last at a pixel is what shows there: a roof drawn alone)
        int rows = 0, cols = 0, bent = 0, slopes[4] = {0, 0, 0, 0};
        for (int y = 0; y < 220; ++y)
            for (int x = 0; x + 1 < 200; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * 200 + x;
                if (!has[i] || !has[i + 1] || seen[i].face != building_detail::Face::roof || seen[i + 1].face != building_detail::Face::roof || seen[i].slope != seen[i + 1].slope) continue;
                ++slopes[seen[i].slope];
                if (seen[i].slope == 0 || seen[i].slope == 3) {
                    ++rows;
                    bent += std::fabs(seen[i].v - seen[i + 1].v) > 1e-6;  // along a row: the same run up from the eaves
                }
            }
        for (int x = 0; x < 200; ++x)
            for (int y = 0; y + 1 < 220; ++y) {
                const std::size_t i = static_cast<std::size_t>(y) * 200 + x, j = i + 200;
                if (!has[i] || !has[j] || seen[i].face != building_detail::Face::roof || seen[j].face != building_detail::Face::roof || seen[i].slope != seen[j].slope) continue;
                if (seen[i].slope == 1 || seen[i].slope == 2) {
                    ++cols;
                    bent += std::fabs(seen[i].v - seen[j].v) > 1e-6;  // down a column: the same
                }
            }
        CHECK(bent == 0 && (kind == Roof::gable_y || rows > 1000) && (kind == Roof::gable_x || cols > 1000),
              "a roof of kind %d: %d pairs of pixels along a course whose runs differ (%d along rows, %d down columns)", static_cast<int>(kind), bent, rows, cols);
        // where two slopes meet in a hip, the courses meet: pixels side by side on either side of it lie at runs a pixel apart
        if (kind == Roof::hip) {
            int hips = 0, apart = 0;
            for (int y = 0; y < 220; ++y)
                for (int x = 0; x + 1 < 200; ++x) {
                    const std::size_t i = static_cast<std::size_t>(y) * 200 + x;
                    if (!has[i] || !has[i + 1] || seen[i].face != building_detail::Face::roof || seen[i + 1].face != building_detail::Face::roof || seen[i].slope == seen[i + 1].slope) continue;
                    if (!(seen[i].slope == 0 || seen[i + 1].slope == 0)) continue;
                    ++hips;
                    apart += std::fabs(seen[i].v - seen[i + 1].v) > 1.5;
                }
            CHECK(hips > 20 && apart == 0, "a hip: %d pixels across its hips, %d of them with courses that do not meet", hips, apart);
        }
    }
    // A lower roof running into a higher one: the main roof of a house and the roof of a wing whose gable faces the
    // south. Drawn in either order, the picture is the same, and each pixel shows the surface nearest the viewer of the
    // two (each drawn alone tells how near its own is).
    for (const Roof::Kind main_kind : {Roof::gable_x, Roof::hip, Roof::gable_y}) {
        Roof main;
        main.kind = main_kind;
        main.pitch = building_detail::kHousePitch;
        main.x0 = 30, main.x1 = 190, main.y0 = 60, main.y1 = 150, main.zw = 64;
        // (off the main roof's round numbers: where two surfaces pass through a pixel's point at exactly one depth, the order
        // they are drawn in decides, and the test is of the geometry)
        Roof wing;
        wing.kind = Roof::gable_y;
        wing.pitch = building_detail::kHousePitch;
        wing.x0 = 40.3, wing.x1 = 100.3, wing.y0 = 105.2, wing.y1 = 210.2, wing.zw = 63.7;
        const auto skin_of = [](uint8_t ramp) { return [ramp](const Surf& f) { return building_detail::Paint{ramp, f.face == building_detail::Face::roof ? 5 : 3}; }; };
        Pic a(240, 260, 0), b(240, 260, 0), main_alone(240, 260, 0), wing_alone(240, 260, 0);
        const Projection view = standing_view(240);
        Solids sa(a, view), sb(b, view), sm(main_alone, view), sw(wing_alone, view);
        add_walls(sa, main, 0, skin_of(kStone)), add_roof(sa, main, skin_of(kSlate)), add_walls(sa, wing, 0, skin_of(building_detail::kBrick)), add_roof(sa, wing, skin_of(kClay));
        add_walls(sb, wing, 0, skin_of(building_detail::kBrick)), add_roof(sb, wing, skin_of(kClay)), add_walls(sb, main, 0, skin_of(kStone)), add_roof(sb, main, skin_of(kSlate));
        add_walls(sm, main, 0, skin_of(kStone)), add_roof(sm, main, skin_of(kSlate));
        add_walls(sw, wing, 0, skin_of(building_detail::kBrick)), add_roof(sw, wing, skin_of(kClay));
        int differ = 0, wrong = 0, both = 0, valley = 0;
        for (int y = 0; y < 260; ++y)
            for (int x = 0; x < 240; ++x) {
                differ += !(a.get(x, y) == b.get(x, y));
                // where they meet: the wing's roof beside the main roof (a valley), or beside the main block's gable, where
                // the main roof's ridge runs north and south too
                const auto main_at = [&](int xx) { return a.get(xx, y).ramp == kSlate || a.get(xx, y).ramp == kStone; };
                valley += (a.get(x, y).ramp == kClay && main_at(x + 1)) || (main_at(x) && a.get(x + 1, y).ramp == kClay);
                const double dm = sm.depth(x, y), dw = sw.depth(x, y);
                if (dm == Solids::lowest() || dw == Solids::lowest()) continue;
                ++both;
                const uint8_t want_main = dm > dw;
                const uint8_t shown = a.get(x, y).ramp;
                const bool is_main = shown == kSlate || shown == kStone, is_wing = shown == kClay || shown == building_detail::kBrick;
                wrong += want_main ? !is_main : !is_wing;
            }
        CHECK(differ == 0 && both > 500 && wrong == 0 && valley > 10, "a wing running into a main roof of kind %d: %d pixels depend on the order, %d of %d pixels where both "
              "stand do not show the nearer, %d pixels where they meet", static_cast<int>(main_kind), differ, wrong, both, valley);
    }
}

TEST_SUITE(houses_variety) {
    const Tint tint{0, 5};
    const int rects[][2] = {{6, 7}, {7, 8}, {8, 8}};
    for (const auto& r : rects) {
        std::set<int> plans;
        std::set<std::vector<int>> kinds;
        std::set<uint64_t> silhouettes;
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            const Building s = settled(a_house(r[0], r[1], seed * 1237 + static_cast<uint64_t>(r[0])), 5);
            const HousePlan P = plan_house(s);
            plans.insert(s.plan);
            std::vector<int> kind = {s.plan, s.shape, s.storeys};
            for (const HousePlan::Volume& v : P.volumes) kind.push_back(v.role * 10 + v.top);
            kinds.insert(kind);
            const Image img = draw_building(s, tint, 5, 0, 0, 16);
            std::vector<uint8_t> mask;
            for (std::size_t i = 3; i < img.rgba.size(); i += 4) mask.push_back(img.rgba[i] == 255);
            silhouettes.insert(sgtest::fnv64(mask.data(), mask.size()));
        }
        CHECK(plans.size() == 5 && kinds.size() >= 30 && silhouettes.size() >= 50, "%d x %d: 60 seeds give %zu plans, %zu kinds of house, %zu silhouettes at 16 pixels",
              r[0], r[1], plans.size(), kinds.size(), silhouettes.size());
    }
}

TEST_SUITE(houses_dusk) {
    int houses = 0, lit_houses = 0, pairs = 0, dormer_rows = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed) {
        const Building s = settled(a_house(5 + static_cast<int>(seed % 4), 6 + static_cast<int>(seed % 3), seed * 101), 2);
        const HousePlan P = plan_house(s);
        ++houses;
        // (the rows of windows: those of one floor of the fronts that stand on one line; the dormers, a row of their own)
        const std::string lights = house_lights_broken(P);
        if (!lights.empty()) {
            ++pairs;
            CHECK(false, "seed %d: %s", static_cast<int>(seed), lights.c_str());
        }
        dormer_rows += !P.dormers.empty();
        lit_houses += house_lit_windows(P) > 0;
    }
    CHECK(pairs == 0 && lit_houses > houses / 2 && dormer_rows > 30, "%d houses, %d with lit windows at dusk, %d mirrored pairs; %d rows of dormers", houses, lit_houses, pairs,
          dormer_rows);
}

TEST_SUITE(houses_maps) {
    // A street of houses with the new choices, as text and back; the JSON lists their parts.
    MapSpec spec;
    spec.W = 30;
    spec.H = 11;
    spec.seed = 6;
    spec.details = 0;
    spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>(31 * 12), 2)}};
    for (int j = 9; j <= 10; ++j)
        for (int i = 0; i <= 30; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * 31 + i)] = 3;
    const auto add = [&](int x, int w, int h, int plan, int adds) {
        Building b = a_house(w, h, 0, plan, -1, -1, adds);
        b.x = x, b.y = 9 - h;
        spec.buildings.push_back(b);
    };
    add(1, 7, 8, 3, 1);
    add(9, 6, 7, 1, 2);
    add(16, 6, 8, 4, 0);
    add(23, 6, 7, 2, -1);
    std::string why;
    CHECK(check_map(spec, why), "the street is refused: %s", why.c_str());
    const std::string text = write_map(spec);
    MapSpec back;
    std::string error;
    CHECK(read_map(text, back, error) && back.buildings == spec.buildings, "a map of houses with plans does not read back: %s", error.c_str());
    CHECK(text.find("building house 1 1 7 8 plan you adds 1\n") != std::string::npos && text.find("plan tower adds 0") != std::string::npos,
          "the plans of the houses are not written");
    const Baked baked = bake(spec);
    const std::string json = baked_json(baked, "map");
    const std::vector<std::string> parts = building_parts(spec.buildings[0], spec.seed);
    CHECK(parts.size() == 3 && std::count(parts.begin(), parts.end(), "wing") == 2 && json.find("\"plan\": \"you\"") != std::string::npos &&
              json.find("\"parts\": [\"wing\", \"wing\", ") != std::string::npos,
          "the JSON does not list the plan and the parts of a house (%zu parts)", parts.size());
    for (const int f : {0, 3})
        CHECK(differing_pixels(render_map(spec, f), baked.picture(f)) == 0, "frame %d: the street drawn whole is not the street baked", f);
    // What does not fit is refused, the reason naming the size it needs; that size is enough, and one less is not.
    struct Ask {
        Building b;
        const char* says;
        bool wide;  // the reason names a width (else a height)
    };
    const Ask asks[] = {
        {a_house(5, 8, 1, 3), "of plan you needs", true},
        {a_house(6, 5, 1, 1, -1, 1), "of plan ell, of two storeys, needs", false},
        {a_house(7, 4, 1, -1, 2), "needs", false},
        {a_house(4, 5, 1, 0, -1, -1, 3), "needs", false},
        {a_house(5, 6, 1, 4, -1, 1), "needs", false},
    };
    for (const Ask& a : asks) {
        std::string reason;
        const bool ok = check_building(a.b, 40, 40, reason);
        const std::size_t at = reason.find("needs ");
        CHECK(!ok && reason.find(a.says) != std::string::npos && at != std::string::npos, "a house %d x %d that does not fit is %s (%s)", a.b.w, a.b.h,
              ok ? "passed" : "refused, but not as it should be", reason.c_str());
        if (ok || at == std::string::npos) continue;
        const int need = std::atoi(reason.c_str() + at + 6);
        Building enough = a.b, less = a.b;
        (a.wide ? enough.w : enough.h) = need;
        (a.wide ? less.w : less.h) = need - 1;
        std::string e1, e2;
        CHECK(check_building(enough, 40, 40, e1) && !check_building(less, 40, 40, e2), "a house %d x %d: the refusal names %d tiles (%s)", a.b.w, a.b.h, need, e1.c_str());
    }
    {
        // more parts than there is room for: the reason says how many there is room for
        Building crowded = a_house(5, 6, 1, 2, -1, -1, 3);
        std::string reason;
        CHECK(!check_building(crowded, 40, 40, reason) && (reason.find("room for") != std::string::npos || reason.find("needs") != std::string::npos),
              "a T 5 x 6 with three more parts: %s", reason.c_str());
    }
    // The town baked is the town drawn whole (at 16 pixels, for time).
    MapSpec town;
    CHECK(sample_map("town", 2, town), "no sample town");
    town.tile = 16;
    CHECK(check_map(town, why), "the town is refused: %s", why.c_str());
    const Baked bt = bake(town);
    CHECK(differing_pixels(render_map(town, 2), bt.picture(2)) == 0, "the town drawn whole is not the town baked");
}

TEST_SUITE(houses_view) {
    using namespace building_detail;
    const auto drawn = [](const Pic& p, uint8_t ramp) {
        std::vector<std::pair<int, int>> out;
        for (int y = -p.M; y < p.c.h - p.M; ++y)
            for (int x = -p.M; x < p.c.w - p.M; ++x)
                if (p.get(x, y).ramp == ramp) out.push_back({x, y});
        return out;
    };
    const auto bounds = [](const std::vector<std::pair<int, int>>& px, int& x0, int& x1, int& y0, int& y1) {
        x0 = y0 = 9999, x1 = y1 = -9999;
        for (const auto& [x, y] : px) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    };
    // A level circle is an ellipse twice as wide as it is deep, its own mirror image; at a height, the same ellipse
    // moved up as many rows.
    for (const double r : {4.0, 7.5, 12.0, 16.0}) {
        const Projection view = standing_view(70);
        Pic ground(90, 80, 0);
        Solids(ground, view).disc(V3{45, 50, 0}, r, [](const Surf&) { return building_detail::Paint{kStone, 5}; });
        const std::vector<std::pair<int, int>> flat = drawn(ground, kStone);
        int x0, x1, y0, y1;
        bounds(flat, x0, x1, y0, y1);
        CHECK(!flat.empty() && std::abs((x1 - x0 + 1) - 2 * (y1 - y0 + 1)) <= 2, "a level circle of radius %.1f is %d wide and %d deep on the screen", r, x1 - x0 + 1,
              y1 - y0 + 1);
        CHECK(std::fabs((y0 + y1 + 1) / 2.0 - view.row(V3{45, 50, 0})) <= 1.0, "a level circle of radius %.1f is not about the row of its middle", r);
        std::set<std::pair<int, int>> set(flat.begin(), flat.end());
        int odd = 0;
        for (const auto& [x, y] : flat) odd += !set.count({x0 + x1 - x, y}) + !set.count({x, y0 + y1 - y});
        CHECK(odd == 0, "a level circle of radius %.1f is not its own mirror image (%d pixels)", r, odd);
        for (const int z : {5, 18}) {
            Pic up(90, 80, 0);
            Solids(up, view).disc(V3{45, 50, static_cast<double>(z)}, r, [](const Surf&) { return building_detail::Paint{kStone, 5}; });
            std::vector<std::pair<int, int>> raised = drawn(up, kStone), lowered;
            for (const auto& [x, y] : raised) lowered.push_back({x, y + z});
            const bool same = std::set<std::pair<int, int>>(lowered.begin(), lowered.end()) == set;
            CHECK(same, "a level circle of radius %.1f at height %d is not the one on the ground moved up", r, z);
        }
    }
    // The top of a box shows half as deep as it is, its south face as tall as it is; its front edge on the ground is
    // where the view is anchored when it stands on the front edge of the rectangle.
    {
        Pic p(60, 70, 0);
        Solids so(p, standing_view(60));
        so.box(V3{20, 20, 0}, V3{40, 60, 30}, [](const Surf& f) { return building_detail::Paint{f.face == building_detail::Face::top ? kStone : building_detail::kBrick, 5}; });
        int top = 0, south = 0, first = 9999, last = -9999;
        for (int y = 0; y < 70; ++y) {
            const uint8_t ramp = p.get(30, y).ramp;
            top += ramp == kStone, south += ramp == building_detail::kBrick;
            if (ramp == kStone || ramp == building_detail::kBrick) first = std::min(first, y), last = std::max(last, y);
        }
        CHECK(top == 20 && south == 30 && first == 10 && last == 59, "a box 40 deep and 30 high shows a top %d rows deep and a front %d rows tall, from row %d to %d", top,
              south, first, last);
    }
    // The shadow of a post ends 0.4 of its height east of its foot and 0.2 of it south, on the screen (as the poles cast
    // theirs); the light is kept off the ground there.
    for (const int h : {8, 20, 37, 60}) {
        Pic p(60, 60, 64);
        const Projection view = standing_view(40);
        Solids so(p, view);
        const double fx = 10.5, fy = 30.5;
        so.cylinder(V3{fx, fy, 0}, 1.2, h, [](const Surf&) { return building_detail::Paint{kIron, 5}; });
        so.shadow(0, so.count(), kThingShade, kThingShade2);
        const std::vector<std::pair<int, int>> core = drawn(p, kThingShade);
        int far_x = -999, far_y = -999;
        for (const auto& [x, y] : core)
            if (x > far_x) far_x = x, far_y = y;
        const double ex = fx + kShadowEast * h, ey = view.row(V3{fx, fy, 0}) + kShadowSouth * h;
        CHECK(!core.empty() && std::fabs(far_x + 0.5 - ex) <= 1.5 && std::fabs(far_y + 0.5 - ey) <= 1.5, "a post %d high: its shadow ends at %d, %d on the screen, not at %.1f, %.1f",
              h, far_x, far_y, ex, ey);
        const V3 behind = view.ground(fx + 0.2 * h, view.row(V3{fx, fy, 0}) + 0.1 * h);
        CHECK(!so.lit(behind) && so.lit(V3{fx - 3, fy + 4, 0}), "a post %d high does not keep the light off the ground behind it", h);
    }
    // In the view of houses a point is found again from its row and its depth, and the ground from its row.
    const Projection houses = standing_view(57);
    int off = 0;
    for (const V3 q : {V3{1.25, 33.5, 7.75}, V3{-4, 0.1, 0.3}, V3{80.5, 61.25, 0}, V3{3, 1e-3, 19.125}}) {
        const V3 back = houses.point(q.x, houses.row(q), houses.depth(q)), ground = houses.ground(q.x, houses.row(V3{q.x, q.y, 0}));
        off += std::fabs(back.x - q.x) > 1e-9 || std::fabs(back.y - q.y) > 1e-9 || std::fabs(back.z - q.z) > 1e-9 || std::fabs(ground.y - q.y) > 1e-9 || ground.z != 0;
        off += std::fabs(houses.row(q) - (57 + 0.5 * (q.y - 57) - q.z)) > 1e-9 || std::fabs(houses.depth(q) - (q.y + 0.5 * q.z)) > 1e-9;
    }
    CHECK(off == 0, "%d points out in the views", off);
}
