// Tile generator checks for the halls of works, the ramparts and the modules of stations built as volumes (see
// buildings_works.cpp, buildings_walls.cpp, buildings_station.cpp):
//  * volumes_plans: every kind, every value of every choice that shapes it, on rectangles of several sizes and seeds:
//    what check_building passes is laid out inside its rectangle on the ground and on the screen (a hall's stack, a
//    rampart's towers behind no further above it than they may rise), every shadow inside the reach; the plan is
//    the same again; between them, every roof of a hall and every addition of each kind (an office, a lean-to, an
//    entrance block, a canopy; a wing, an airlock, a dome, a mast; a gatehouse with towers and one without, towers on
//    long walls, round towers and square ones, roofed and open) comes; two halls, two modules, two ramparts of a map
//    differ, and so do the towers of one rampart
//  * volumes_draw: every kind, every choice and every addition at 16, 24 and 32 pixels: the picture is its rectangle
//    with the reach round it, drawn the same way twice, nothing west of the rectangle (but the eaves of a tower) nor
//    at the edge of the picture; its choices and its plan do not depend on the size of the tiles; its openings are
//    where they are at 32, scaled, the door first; it stands on the same tiles at every size (a rampart on the ring
//    round its court); the boxes the detail layer keeps out of cover every pixel it draws (its smoke aside), inside
//    its rectangle and its reach
//  * volumes_symmetry: a rampart drawn at 16 pixels, new and old, is its own mirror image about its gate (its solid
//    pixels: its gatehouse, its towers, the merlons that stand out of its outline, those an old wall has lost); a hall or a module that is its own mirror image has its openings mirrored
//    about the door, and a module's front, drawn at 16 by day, the glass of its windows mirrored about the door
//  * volumes_lights: no front of any kind shows exactly two lit windows that are mirror images about the door or the
//    middle of their front, as a pair of eyes would: of halls and of modules at dusk, in their plans and their pictures
//    (at 16 pixels, every window of a module a run of the light of its paint); by day no window of a module glows;
//    round windows stand alone on an axis (a hall's half-round window in a gable, a module's dome)
//  * volumes_view: halls, ramparts and modules are drawn in the view of what stands, as houses and objects are: the top
//    of a hall's stack, of a module's dome and of a rampart's round tower are level circles that show as ellipses
//    twice as wide as they are deep; a front shows as many rows as it is high, the walk of a wall and the roof of a
//    module half as many as they are deep
//  * volumes_maps: maps with halls, ramparts and modules of every new choice read back from text; the JSON lists their
//    parts; baked, a map is the map drawn whole (the works, the walled town and the station too, at 16); what does
//    not fit is refused, the reason naming the height it needs, which is enough
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/buildings_internal.hpp"
#include "../src/tiles/solids.hpp"
#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using building_detail::HallPlan;
using building_detail::ModulePlan;
using building_detail::RampartPlan;
using building_detail::Projection;
using building_detail::V3;
using building_detail::Pic;

namespace {

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

Building make(const char* kind, int w, int h, uint64_t seed, int storeys = -1, int wall = -1, int roof = -1, int shape = -1) {
    Building b;
    b.kind = kind;
    b.x = 2, b.y = 3, b.w = w, b.h = h;
    b.storeys = storeys, b.wall = wall, b.roof = roof, b.shape = shape;
    b.seed = seed;
    return b;
}

const double kShadowRoom = kBuildingReach / 32.0 - 0.125;

// The rectangles looked at, of each kind.
const int kHallRects[][2] = {{5, 5}, {6, 6}, {7, 7}, {8, 7}, {9, 8}, {6, 8}, {11, 9}, {7, 10}};
const int kModuleRects[][2] = {{3, 4}, {4, 5}, {5, 5}, {6, 6}, {7, 5}, {8, 7}, {5, 7}};
const int kRampartRects[][2] = {{12, 15}, {16, 17}, {20, 18}, {26, 22}, {14, 20}, {30, 24}};

// The highest row of the screen a hall's volume reaches (its eaves at the back, its ridge with its cap; a sawtooth its
// back tooth), in tiles, worked out anew from the plan.
double hall_top(const HallPlan::Volume& v, int h) {
    const Projection V = building_detail::standing_view(h);
    const double ov = building_detail::kHouseOver, t = building_detail::kHouseThick, cap = building_detail::kHouseCapR - building_detail::kHouseCapSink;
    switch (v.top) {
        case HallPlan::gable_x: return std::min(V.row(V3{0, v.y0 - ov, v.zw + t - v.pitch * ov}), V.row(V3{0, (v.y0 + v.y1) / 2, v.zw + t + v.pitch * (v.y1 - v.y0) / 2 + cap}));
        case HallPlan::hip: return std::min(V.row(V3{0, v.y0 - ov, v.zw + t - v.pitch * ov}), V.row(V3{0, (v.y0 + v.y1) / 2, v.zw + t + v.pitch * std::min(v.x1 - v.x0, v.y1 - v.y0) / 2 + cap}));
        case HallPlan::gable_y: return V.row(V3{0, v.y0 - ov, v.zw + t + v.pitch * (v.x1 - v.x0) / 2 + cap});
        case HallPlan::saw: return V.row(V3{0, v.y0, v.zw + t + v.pitch * (v.y1 - v.y0) / v.teeth});
        default: return V.row(V3{0, v.y0 - ov, v.zw + t});
    }
}

// The building a test looks at: every choice of its kind given, in turn.
struct Design {
    Building b;
    std::string name;
};

std::vector<Design> designs() {
    std::vector<Design> out;
    int k = 0;
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int wall = 0; wall < 2; ++wall)
            for (int roof = 0; roof < 3; ++roof)
                for (int shape = 0; shape < 4; ++shape, ++k) {
                    const auto& r = kHallRects[k % 8];
                    Building b = make("hall", r[0], r[1], 500 + static_cast<uint64_t>(k) * 37, storeys, wall, roof, shape);
                    b.smoke = k % 2;
                    std::string why;
                    while (!check_building(b, 80, 80, why) && b.h < 12) ++b.h;
                    out.push_back({b, "hall " + std::to_string(b.w) + "x" + std::to_string(b.h) + " storeys " + std::to_string(storeys + 1) + " wall " + std::to_string(wall) +
                                          " roof " + std::to_string(roof) + " shape " + std::to_string(shape)});
                }
    k = 0;
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int wall = 0; wall < 2; ++wall)
            for (int shape = 0; shape < 2; ++shape)
                for (int seed = 0; seed < 3; ++seed, ++k) {
                    const auto& r = kModuleRects[k % 7];
                    Building b = make("module", r[0], r[1], 700 + static_cast<uint64_t>(k) * 41, storeys, wall, -1, shape);
                    b.paint = k % 4;
                    std::string why;
                    while (!check_building(b, 80, 80, why) && b.h < 10) ++b.h;
                    out.push_back({b, "module " + std::to_string(b.w) + "x" + std::to_string(b.h) + " storeys " + std::to_string(storeys + 1) + " wall " + std::to_string(wall) +
                                          " shape " + std::to_string(shape)});
                }
    k = 0;
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int wall = 0; wall < 2; ++wall)
            for (int roof = 0; roof < 2; ++roof)
                for (int shape = 0; shape < 2; ++shape, ++k) {
                    const auto& r = kRampartRects[k % 5];
                    Building b = make("rampart", r[0], r[1], 900 + static_cast<uint64_t>(k) * 43, storeys, wall, roof, shape);
                    std::string why;
                    while (!check_building(b, 80, 80, why) && b.h < 40) ++b.h;
                    out.push_back({b, "rampart " + std::to_string(b.w) + "x" + std::to_string(b.h) + " storeys " + std::to_string(storeys + 1) + " wall " + std::to_string(wall) +
                                          " roof " + std::to_string(roof) + " shape " + std::to_string(shape)});
                }
    return out;
}

// The parts of a building, as text, for comparing plans.
std::string signature(const Building& s) {
    std::string out = s.kind;
    if (s.kind == "hall") {
        const HallPlan P = building_detail::plan_hall(s);
        for (const HallPlan::Volume& v : P.volumes) out += " v" + std::to_string(v.role) + "." + std::to_string(v.top) + ":" + std::to_string(v.x0) + "," + std::to_string(v.x1) + "," + std::to_string(v.y0) + "," + std::to_string(v.y1) + "," + std::to_string(v.zw);
        out += " st" + std::to_string(P.stack.x) + "," + std::to_string(P.stack.top) + (P.lantern.has ? " lantern" : "") + (P.canopy.has ? " canopy" : "");
        for (const HallPlan::Front& f : P.fronts)
            for (std::size_t i = 0; i < f.slot.size(); ++i) out += " w" + std::to_string(f.slot[i]) + std::to_string(f.window[i]) + std::to_string(f.lit[i]);
    } else if (s.kind == "module") {
        const ModulePlan P = building_detail::plan_module(s);
        for (const ModulePlan::Volume& v : P.volumes) out += " v" + std::to_string(v.role) + ":" + std::to_string(v.x0) + "," + std::to_string(v.x1) + "," + std::to_string(v.y0) + "," + std::to_string(v.zw);
        for (const ModulePlan::Kit& k : P.kit) out += " k" + std::to_string(k.what) + ":" + std::to_string(k.x0) + "," + std::to_string(k.y0);
        for (const ModulePlan::Front& f : P.fronts) {
            out += f.band ? " band" : "";
            for (std::size_t i = 0; i < f.slot.size(); ++i) out += " w" + std::to_string(f.slot[i]) + std::to_string(f.window[i]);
        }
    } else {
        const RampartPlan P = building_detail::plan_rampart(s);
        out += " yn" + std::to_string(P.yn) + (P.gate.twin ? " twin" : "") + (P.gate.roofed ? " roofed" : "");
        for (const RampartPlan::Tower& t : P.towers) out += " t" + std::to_string(t.role) + ":" + std::to_string(t.x) + "," + std::to_string(t.y) + "," + std::to_string(t.zw) + (t.round ? "r" : "s") + (t.roofed ? "R" : "o");
    }
    return out;
}

}  // namespace

TEST_SUITE(volumes_plans) {
    std::set<std::string> hall_parts, module_parts, rampart_parts;
    std::set<int> roofs;
    int halls = 0, modules = 0, ramparts = 0;
    for (const auto& r : kHallRects)
        for (int storeys = -1; storeys < 2; ++storeys)
            for (int shape = -1; shape < 4; ++shape)
                for (uint64_t seed = 1; seed <= 6; ++seed) {
                    const Building b = make("hall", r[0], r[1], seed * 7919 + static_cast<uint64_t>(r[0] * 31 + r[1]) + static_cast<uint64_t>(shape + 1) * 3, storeys, -1, -1, shape);
                    std::string why;
                    if (!check_building(b, 80, 80, why)) {
                        CHECK(why.find("needs") != std::string::npos || why.find("no room") != std::string::npos, "a refusal of a hall that names nothing: %s", why.c_str());
                        continue;
                    }
                    ++halls;
                    const Building s = settled(b, 9);
                    const HallPlan P = building_detail::plan_hall(s);
                    CHECK(signature(s) == signature(settled(b, 9)), "a hall is not laid out the same way twice");
                    const Projection V = building_detail::standing_view(s.h);
                    const double reach = s.w + kShadowRoom + 1e-9, east = -V.to_light().x;
                    int outside = 0, off_screen = 0, shade_out = 0;
                    for (const HallPlan::Volume& v : P.volumes) {
                        outside += v.x0 - building_detail::kHouseOver < -1e-9 || v.x1 + building_detail::kHouseOver > s.w + 1e-9 || v.y1 > s.h + 1e-9 || v.y0 < -s.h - 1e-9;
                        off_screen += hall_top(v, s.h) < -1e-9;
                        const double top = v.top == HallPlan::lean_e || v.top == HallPlan::lean_w ? v.zw + building_detail::kHouseThick : v.zw + 2 * v.pitch * (v.x1 - v.x0);
                        (void)top;
                        shade_out += v.x1 + building_detail::kHouseOver + east * (v.top == HallPlan::lean_e ? v.zw + building_detail::kHouseThick - v.pitch * (v.x1 - v.x0) : v.zw) > reach;
                    }
                    // the stack: its crown's back no further than a tile and a quarter above the rectangle, its shadow in the reach
                    const HallPlan::Stack& st = P.stack;
                    off_screen += V.row(V3{st.x, st.y - st.crown, st.top}) < -1.25 - 1e-9 || st.top <= st.foot;
                    shade_out += st.x + st.crown + east * st.top > reach;
                    CHECK(outside == 0 && off_screen == 0 && shade_out == 0, "hall %d x %d (storeys %d, shape %d, seed %d): %d volumes outside its rectangle, %d off the screen, %d shadows beyond the reach",
                          s.w, s.h, s.storeys, s.shape, static_cast<int>(seed), outside, off_screen, shade_out);
                    roofs.insert(s.shape);
                    for (const std::string& p : building_parts(b, 9)) hall_parts.insert(p);
                }
    for (const auto& r : kModuleRects)
        for (int storeys = -1; storeys < 2; ++storeys)
            for (int shape = 0; shape < 2; ++shape)
                for (uint64_t seed = 1; seed <= 8; ++seed) {
                    const Building b = make("module", r[0], r[1], seed * 6151 + static_cast<uint64_t>(r[0] * 31 + r[1]), storeys, -1, -1, shape);
                    std::string why;
                    if (!check_building(b, 80, 80, why)) {
                        CHECK(why.find("needs") != std::string::npos || why.find("no room") != std::string::npos, "a refusal of a module that names nothing: %s", why.c_str());
                        continue;
                    }
                    ++modules;
                    const Building s = settled(b, 9);
                    const ModulePlan P = building_detail::plan_module(s);
                    CHECK(signature(s) == signature(settled(b, 9)), "a module is not laid out the same way twice");
                    const Projection V = building_detail::standing_view(s.h);
                    const double reach = s.w + kShadowRoom + 1e-9, east = -V.to_light().x;
                    int outside = 0, off_screen = 0, shade_out = 0;
                    for (const ModulePlan::Volume& v : P.volumes) {
                        outside += v.x0 < -1e-9 || v.x1 > s.w + 1e-9 || v.y1 > s.h + 1e-9;
                        off_screen += V.row(V3{0, v.y0, v.zw + 5.0 / 32}) < -1e-9;
                        shade_out += v.x1 + east * (v.zw + 5.0 / 32) > reach;
                    }
                    for (const ModulePlan::Kit& k : P.kit) {
                        const ModulePlan::Volume& v = P.volumes[static_cast<std::size_t>(k.volume)];
                        off_screen += V.row(V3{0, k.what == ModulePlan::Kit::dome ? (k.y0 + k.y1) / 2 : k.y0, v.zw + k.h}) < -1e-9;
                        shade_out += (k.what == ModulePlan::Kit::dome ? (k.x0 + k.x1) / 2 : k.x1) + east * (v.zw + k.h) > reach;
                    }
                    CHECK(outside == 0 && off_screen == 0 && shade_out == 0, "module %d x %d (storeys %d, seed %d): %d volumes outside, %d things off the screen, %d shadows beyond the reach",
                          s.w, s.h, s.storeys, static_cast<int>(seed), outside, off_screen, shade_out);
                    for (const std::string& p : building_parts(b, 9)) module_parts.insert(p);
                }
    std::set<std::string> tower_makes;
    for (const auto& r : kRampartRects)
        for (int storeys = 0; storeys < 2; ++storeys)
            for (int roof = 0; roof < 2; ++roof)
                for (int shape = 0; shape < 2; ++shape)
                    for (uint64_t seed = 1; seed <= 3; ++seed) {
                        const Building b = make("rampart", r[0], r[1], seed * 4241 + static_cast<uint64_t>(r[0] * 31 + r[1]), storeys, -1, roof, shape);
                        std::string why;
                        if (!check_building(b, 80, 80, why)) {
                            CHECK(why.find("court") != std::string::npos && why.find("needs") != std::string::npos, "a refusal of a rampart that names nothing: %s", why.c_str());
                            continue;
                        }
                        ++ramparts;
                        const Building s = settled(b, 9);
                        const RampartPlan P = building_detail::plan_rampart(s);
                        CHECK(signature(s) == signature(settled(b, 9)), "a rampart is not laid out the same way twice");
                        const Projection V = building_detail::standing_view(s.h);
                        const double reach = s.w + kShadowRoom + 1e-9, east = -V.to_light().x;
                        int outside = 0, off_screen = 0, shade_out = 0;
                        std::set<std::string> makes;
                        for (const RampartPlan::Tower& t : P.towers) {
                            outside += t.x - t.half < -1e-9 || t.x + t.half > s.w + 1e-9 || t.y + t.half > s.h + 1e-9;
                            const double top = t.roofed ? t.zw + 3.0 / 32 + 1.75 * (t.half + 0.0625) : t.zw + 0.3125;
                            off_screen += V.row(V3{0, t.roofed ? t.y : t.y - t.half, top}) < -1.5 - 1e-9;
                            shade_out += (t.roofed ? t.x + t.half + 0.0625 : t.x + t.half) + east * (t.roofed ? t.zw + 3.0 / 32 : top) > reach;
                            makes.insert(std::string(t.round ? "round" : "square") + (t.roofed ? " roofed" : " open"));
                            tower_makes.insert(std::string(t.round ? "round" : "square") + (t.roofed ? " roofed" : " open"));
                        }
                        // the walls: inside the rectangle, the court between them showing three tiles of ground at least
                        outside += P.yn < -s.h - 1e-9 || P.ys + P.t > s.h + 1e-9 || P.gate.y1 > s.h + 1e-9;
                        off_screen += V.row(V3{0, P.yn, P.zw + 0.3125}) < -1e-9;
                        CHECK(V.row(V3{0, P.ys, P.zw}) - V.row(V3{0, P.yn + P.t, 0}) >= 3.0 - 1e-9, "rampart %d x %d: its court shows less than three tiles", s.w, s.h);
                        CHECK(outside == 0 && off_screen == 0 && shade_out == 0, "rampart %d x %d (storeys %d, roof %d, shape %d): %d parts outside its rectangle, %d too high, %d shadows beyond the reach",
                              s.w, s.h, s.storeys, s.roof, s.shape, outside, off_screen, shade_out);
                        for (const std::string& p : building_parts(b, 9)) rampart_parts.insert(p);
                        // the towers of a long wall differ from those at its corners, more often than not: noted over all
                        if (makes.size() >= 2) rampart_parts.insert("towers of two makes");
                    }
    CHECK(halls > 300 && modules > 100 && ramparts > 60, "%d halls, %d modules, %d ramparts laid out", halls, modules, ramparts);
    CHECK(roofs.size() == 4 && hall_parts == std::set<std::string>({"office", "lean-to", "entrance", "canopy"}), "halls: %zu roofs, %zu kinds of addition", roofs.size(), hall_parts.size());
    CHECK(module_parts == std::set<std::string>({"wing", "airlock", "dome", "mast"}), "modules: %zu kinds of addition", module_parts.size());
    CHECK(rampart_parts.count("gatehouse") && rampart_parts.count("gatehouse with towers") && rampart_parts.count("wall tower") && rampart_parts.count("towers of two makes") &&
              tower_makes.size() == 4,
          "ramparts: %zu kinds of part, %zu makes of tower", rampart_parts.size(), tower_makes.size());

    // Two halls, two modules, two ramparts of a map differ: at two places, with the same choices
    for (const char* kind : {"hall", "module", "rampart"}) {
        std::set<std::string> seen;
        int n = 0;
        for (int i = 0; i < 12; ++i) {
            Building b;
            b.kind = kind;
            b.x = 1 + i * 3, b.y = 2, b.w = std::string(kind) == "rampart" ? 20 : 7, b.h = std::string(kind) == "rampart" ? 20 : 7;
            ++n;
            seen.insert(signature(settled(b, 5)));
        }
        CHECK(static_cast<int>(seen.size()) >= n - 1, "%s: 12 places of a map give %zu different plans", kind, seen.size());
    }
}

TEST_SUITE(volumes_draw) {
    const Tint tint{0, 5};
    const std::vector<Design> all = designs();
    std::set<uint64_t> looks[3];
    int drawn = 0;
    for (std::size_t d = 0; d < all.size(); ++d) {
        const Building& b = all[d].b;
        const std::string& name = all[d].name;
        std::string why32;
        CHECK(check_building(b, 80, 80, why32), "%s is refused: %s", name.c_str(), why32.c_str());
        const Building s = settled(b, 9);
        const std::string plan32 = signature(s);
        const std::vector<BuildingOpening> open32 = building_openings(b, 9);
        const std::vector<Box> ground32 = building_ground(b, 9);
        for (const int T : tile_sizes()) {
            const Scale S{T};
            const int M = building_reach(T), W = T * b.w, H = T * b.h;
            std::string why;
            CHECK(check_building(b, 80, 80, why, T), "%d: %s is refused: %s", T, name.c_str(), why.c_str());
            CHECK(settled(s, 9) == s && signature(s) == plan32, "%d: %s: its choices or its plan change with the size", T, name.c_str());
            const Image img = draw_building(b, tint, 9, 1, 2, T);
            ++drawn;
            CHECK(img.width == W + 2 * M && img.height == H + 2 * M, "%d: %s: the picture is %d x %d", T, name.c_str(), img.width, img.height);
            if (img.width != W + 2 * M || img.height != H + 2 * M) continue;
            if (d % 3 == 0) CHECK(differing_pixels(img, draw_building(b, tint, 9, 1, 2, T)) == 0, "%d: %s is not drawn the same way twice", T, name.c_str());
            looks[T == 16 ? 0 : (T == 24 ? 1 : 2)].insert(image_hash(img));
            const int eaves = b.kind == "rampart" ? S.px(2) : 0;
            long stray = 0;
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) {
                    const bool edge = x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1;
                    if (x < M - eaves || edge) stray += alpha(img.get(x, y)) != 0;
                }
            CHECK(stray == 0, "%d: %s: %ld pixels west of its rectangle or at the edge of its picture", T, name.c_str(), stray);
            // its openings, the door first, inside its rectangle and apart, where they are at 32 scaled
            const std::vector<BuildingOpening> open = building_openings(b, 9, T);
            const int ox = T * b.x, oy = T * b.y;
            int doors = 0, outside = 0, overlaps = 0, moved = 0;
            for (std::size_t k = 0; k < open.size(); ++k) {
                const BuildingOpening& o = open[k];
                doors += o.door;
                outside += o.x0 < ox || o.x1 > ox + W || o.y0 < oy || o.y1 > oy + H || o.x0 >= o.x1 || o.y0 >= o.y1;
                for (std::size_t j = k + 1; j < open.size(); ++j) overlaps += o.x0 < open[j].x1 && open[j].x0 < o.x1 && o.y0 < open[j].y1 && open[j].y0 < o.y1;
                if (k < open32.size()) {
                    const BuildingOpening& q = open32[k];
                    const auto off = [&](int a32, int a) { return std::abs(a * 32 - a32 * T); };
                    moved += q.door != o.door || off(q.x0 + q.x1 - 2 * 32 * b.x, o.x0 + o.x1 - 2 * ox) > 2 * 32 || off(q.y0 + q.y1 - 2 * 32 * b.y, o.y0 + o.y1 - 2 * oy) > 2 * 32;
                }
            }
            CHECK(!open.empty() && open[0].door && doors == 1 && open.size() == open32.size() && outside == 0 && overlaps == 0 && moved == 0,
                  "%d: %s: %zu openings (%zu at 32), %d doors, %d outside, %d overlap, %d not where they are at 32", T, name.c_str(), open.size(), open32.size(), doors, outside,
                  overlaps, moved);
            // its ground: the same tiles at every size; a ring of four for a rampart
            const std::vector<Box> ground = building_ground(b, 9, T);
            bool same = ground.size() == ground32.size() && ground.size() == (b.kind == "rampart" ? 4u : 1u);
            for (std::size_t k = 0; same && k < ground.size(); ++k)
                same = ground[k].x0 == ground32[k].x0 && ground[k].y0 == ground32[k].y0 && ground[k].x1 == ground32[k].x1 && ground[k].y1 == ground32[k].y1;
            CHECK(same, "%d: %s stands on other tiles than at 32", T, name.c_str());
            // the boxes the things keep out of: inside its rectangle and its reach, covering every pixel it draws (its smoke aside)
            if (d % 2 == 0 || T == 16) {
                Building cold = b;
                cold.smoke = 0;
                const Image still = draw_building(cold, Tint{0, s.seed}, 9, 0, 0, T);
                std::vector<uint8_t> covered(static_cast<std::size_t>(still.width) * static_cast<std::size_t>(still.height), 0);
                long beyond = 0, bare = 0;
                for (const Box& r : building_keep_out({b}, 9, T)) {
                    beyond += r.x0 < ox - M || r.y0 < oy - M || r.x1 > ox + W + M || r.y1 > oy + H + M;
                    for (int y = std::max(r.y0, oy - M); y < std::min(r.y1, oy + H + M); ++y)
                        for (int x = std::max(r.x0, ox - M); x < std::min(r.x1, ox + W + M); ++x)
                            covered[static_cast<std::size_t>(y - oy + M) * static_cast<std::size_t>(still.width) + static_cast<std::size_t>(x - ox + M)] = 1;
                }
                for (int y = 0; y < still.height; ++y)
                    for (int x = 0; x < still.width; ++x) bare += alpha(still.get(x, y)) != 0 && !covered[static_cast<std::size_t>(y) * static_cast<std::size_t>(still.width) + static_cast<std::size_t>(x)];
                CHECK(beyond == 0 && bare == 0, "%d: %s: %ld boxes kept free of things beyond its reach, %ld pixels it draws not in one", T, name.c_str(), beyond, bare);
            }
        }
    }
    CHECK(looks[0].size() == all.size() && looks[1].size() == all.size() && looks[2].size() == all.size(), "%zu designs draw %zu, %zu and %zu different pictures at 16, 24 and 32",
          all.size(), looks[0].size(), looks[1].size(), looks[2].size());
    CHECK(drawn >= 3 * 80, "%d pictures drawn", drawn);
}

TEST_SUITE(volumes_symmetry) {
    const Tint tint{0, 5};
    // a rampart drawn new at 16 pixels: its solid pixels are their own mirror image about the middle of its gate; new and
    // old (an old wall has lost merlons, the same either side of the gate)
    int ramparts = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        const auto& r = kRampartRects[seed % 6];
        Building b = make("rampart", r[0], r[1], seed * 977, static_cast<int>(seed % 2), static_cast<int>((seed / 2) % 2), static_cast<int>((seed / 4) % 2), static_cast<int>((seed / 3) % 2));
        std::string why;
        while (!check_building(b, 80, 80, why) && b.h < 40) ++b.h;
        const int weather = seed > 12 ? 2 : 0;
        const Image img = draw_building(b, tint, 3, weather, 0, 16);
        const BuildingOpening gate = building_openings(b, 3, 16)[0];
        const int M = building_reach(16), axis2 = 2 * M + gate.x0 + gate.x1 - 2 * 16 * b.x;
        long odd = 0, solid = 0;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x) {
                const bool here = alpha(img.get(x, y)) == 255;
                solid += here;
                const int mx = axis2 - 1 - x;
                odd += here != (mx >= 0 && mx < img.width && alpha(img.get(mx, y)) == 255);
            }
        ++ramparts;
        CHECK(solid > 0 && odd == 0, "rampart %d x %d (seed %d, weather %d): %ld of %ld solid pixels without their mirror image about the gate", b.w, b.h, static_cast<int>(seed),
              weather, odd, solid);
    }
    // halls and modules that are their own mirror images: every opening mirrored about the door; a module's front, the
    // glass of its windows mirrored about the door, drawn at 16 by day
    int symmetric_halls = 0, symmetric_modules = 0, panes = 0;
    for (const char* kind : {"hall", "module"})
        for (uint64_t seed = 1; seed <= 60; ++seed) {
            const bool hall = std::string(kind) == "hall";
            Building b = make(kind, hall ? 6 + static_cast<int>(seed % 4) : 4 + static_cast<int>(seed % 4), hall ? 7 + static_cast<int>(seed % 2) : 5 + static_cast<int>(seed % 2), seed * 313);
            const Building s = settled(b, 3);
            double door = 0;
            bool symmetric = false;
            std::vector<std::pair<int, int>> rows_of_band;
            if (hall) {
                const HallPlan P = building_detail::plan_hall(s);
                door = P.door, symmetric = P.symmetric;
            } else {
                const ModulePlan P = building_detail::plan_module(s);
                door = P.door, symmetric = P.symmetric;
            }
            if (!symmetric) continue;
            (hall ? symmetric_halls : symmetric_modules)++;
            const std::vector<BuildingOpening> open = building_openings(b, 3, 16);
            const int axis2 = 2 * 16 * b.x + 2 * static_cast<int>(std::lround(door * 16));
            int unmatched = 0;
            for (const BuildingOpening& o : open) {
                bool mirrored = false;
                for (const BuildingOpening& q : open) mirrored = mirrored || (q.door == o.door && q.y0 == o.y0 && q.y1 == o.y1 && q.x0 == axis2 - o.x1 && q.x1 == axis2 - o.x0);
                unmatched += !mirrored;
            }
            CHECK(unmatched == 0, "%s %d: %d of %zu openings not mirrored about the door of one that is its own mirror image", kind, static_cast<int>(seed), unmatched, open.size());
            if (hall) continue;
            // the glass of the module's windows on its fronts (by day it is dark: the ink of glass), but the band of lights
            // under its rim: mirrored about the door
            const ModulePlan P = building_detail::plan_module(s);
            const Image img = draw_building(b, tint, 3, 0, 0, 16);
            const Inks inks = building_detail::building_inks(tint);
            const Ramp& light = inks.ramps[static_cast<std::size_t>(building_detail::kGlass)];
            const std::set<uint32_t> glow(light.begin(), light.end());
            const Projection V = building_detail::standing_view(16.0 * s.h);
            const ModulePlan::Volume& m = P.volumes[0];
            const int M = building_reach(16), band_top = static_cast<int>(V.row(V3{0, m.y1 * 16, m.zw * 16})) + 1, band_low = band_top + 4;
            // (its panes of glass, as boxes of the pixels of glass that touch, but the band of lights; each with one that is its
            // mirror image about the door, within the reveal that each window's glass stands behind)
            std::vector<std::vector<uint8_t>> seen(static_cast<std::size_t>(img.height), std::vector<uint8_t>(static_cast<std::size_t>(img.width), 0));
            struct Box4 {
                int x0, x1, y0, y1;
            };
            std::vector<Box4> parts;
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) {
                    if (seen[y][x] || !glow.count(img.get(x, y)) || (y - M >= band_top - 1 && y - M <= band_low)) continue;
                    Box4 bx{x, x, y, y};
                    std::vector<std::pair<int, int>> stack = {{x, y}};
                    seen[y][x] = 1;
                    while (!stack.empty()) {
                        const auto [cx, cy] = stack.back();
                        stack.pop_back();
                        bx.x0 = std::min(bx.x0, cx), bx.x1 = std::max(bx.x1, cx), bx.y0 = std::min(bx.y0, cy), bx.y1 = std::max(bx.y1, cy);
                        for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                            const int nx = cx + dx, ny = cy + dy;
                            if (nx < 0 || ny < 0 || nx >= img.width || ny >= img.height || seen[ny][nx] || !glow.count(img.get(nx, ny)) ||
                                (ny - M >= band_top - 1 && ny - M <= band_low))
                                continue;
                            seen[ny][nx] = 1;
                            stack.push_back({nx, ny});
                        }
                    }
                    parts.push_back(bx);
                }
            const int axis = 2 * M + axis2 - 2 * 16 * b.x;  // (twice the door's column on the picture)
            int odd = 0;
            for (const Box4& a : parts) {
                bool mirrored = false;
                for (const Box4& c : parts)
                    mirrored = mirrored || (a.y0 == c.y0 && a.y1 == c.y1 && std::abs((a.x1 - a.x0) - (c.x1 - c.x0)) <= 1 && std::abs((a.x0 + a.x1 + 1) + (c.x0 + c.x1 + 1) - 2 * axis) <= 4);
                odd += !mirrored;
            }
            CHECK(odd == 0, "module %d: %d of %zu panes of its front without their mirror image about the door", static_cast<int>(seed), odd, parts.size());
            panes += !parts.empty();
        }
    CHECK(ramparts == 24 && symmetric_halls >= 5 && symmetric_modules >= 5 && panes >= 3, "%d ramparts, %d halls and %d modules that are their own mirror images (%d with windows)",
          ramparts, symmetric_halls, symmetric_modules, panes);
}

TEST_SUITE(volumes_lights) {
    // The lit windows of a front, as a picture shows them: runs of lit pixels in a row of the screen, grouped into windows
    // (the pixels of the light that touch), each with its middle. Two windows alone in a band of rows, mirror images about
    // the door or the middle of their front, are a pair of eyes.
    struct Win {
        int x0, x1, y0, y1;
    };
    const auto windows_of = [](const Image& img, const std::set<uint32_t>& lit, int y_from, int y_to) {
        std::vector<Win> out;
        std::vector<uint8_t> seen(static_cast<std::size_t>(img.width) * static_cast<std::size_t>(img.height), 0);
        for (int y = std::max(0, y_from); y < std::min(img.height, y_to); ++y)
            for (int x = 0; x < img.width; ++x) {
                if (!lit.count(img.get(x, y)) || seen[static_cast<std::size_t>(y) * img.width + x]) continue;
                Win w{x, x, y, y};
                std::vector<std::pair<int, int>> stack = {{x, y}};
                seen[static_cast<std::size_t>(y) * img.width + x] = 1;
                while (!stack.empty()) {
                    const auto [cx, cy] = stack.back();
                    stack.pop_back();
                    w.x0 = std::min(w.x0, cx), w.x1 = std::max(w.x1, cx), w.y0 = std::min(w.y0, cy), w.y1 = std::max(w.y1, cy);
                    // (lit pixels within three of each other: the bars and mullions of a window bridged)
                    for (int dy = -3; dy <= 3; ++dy)
                        for (int dx = -3; dx <= 3; ++dx) {
                            const int nx = cx + dx, ny = cy + dy;
                            if (nx < 0 || ny < std::max(0, y_from) || nx >= img.width || ny >= std::min(img.height, y_to)) continue;
                            const std::size_t i = static_cast<std::size_t>(ny) * img.width + nx;
                            if (seen[i] || !lit.count(img.get(nx, ny))) continue;
                            seen[i] = 1;
                            stack.push_back({nx, ny});
                        }
                }
                out.push_back(w);
            }
        return out;
    };
    // pairs: two windows that share their rows, alone in that band of rows, their middles mirror images about an axis
    // (twice its column), within the reveal of a window (its glass stands behind the reveal on its west side, a pixel or
    // two), and as wide as each other: a pair of eyes
    const auto pairs_in = [](std::vector<Win> wins, const std::vector<int>& axes2) {
        std::sort(wins.begin(), wins.end(), [](const Win& a, const Win& b) { return std::tie(a.x0, a.y0, a.x1, a.y1) < std::tie(b.x0, b.y0, b.x1, b.y1); });
        wins.erase(std::unique(wins.begin(), wins.end(), [](const Win& a, const Win& b) { return a.x0 == b.x0 && a.x1 == b.x1 && a.y0 == b.y0 && a.y1 == b.y1; }), wins.end());
        int pairs = 0;
        for (std::size_t a = 0; a < wins.size(); ++a)
            for (std::size_t b = a + 1; b < wins.size(); ++b) {
                const Win &p = wins[a], &q = wins[b];
                if (p.y0 != q.y0 || p.y1 != q.y1 || std::abs((p.x1 - p.x0) - (q.x1 - q.x0)) > 1) continue;
                int in_band = 0;
                for (const Win& r : wins) in_band += r.y0 <= p.y1 && p.y0 <= r.y1;
                if (in_band != 2) continue;
                bool pair = false;
                for (const int axis2 : axes2) pair = pair || std::abs((p.x0 + p.x1 + 1) + (q.x0 + q.x1 + 1) - 2 * axis2) <= 4;
                pairs += pair;
            }
        return pairs;
    };
    // Halls at dusk: the plans (lit windows alone in a row of one front, or of fronts at one height) and the pictures
    const Tint dusk{find_biome("twilight"), 5};
    const Inks inks = building_detail::building_inks(dusk);
    const Ramp& lamp = inks.ramps[building_detail::kLamp];
    const std::set<uint32_t> lamp_px(lamp.begin(), lamp.end());
    int halls = 0, lit_halls = 0, plan_pairs = 0, picture_pairs = 0;
    for (uint64_t seed = 1; seed <= 160; ++seed) {
        const Building b = make("hall", 5 + static_cast<int>(seed % 6), 6 + static_cast<int>(seed % 4), seed * 211);
        std::string why;
        if (!check_building(b, 80, 80, why)) continue;
        ++halls;
        const Building s = settled(b, 4);
        const HallPlan P = building_detail::plan_hall(s);
        std::map<std::pair<long, int>, std::vector<std::pair<double, int>>> rows;  // (foot, floor) -> (middle, front)
        int any = 0;
        for (std::size_t k = 0; k < P.fronts.size(); ++k) {
            const HallPlan::Front& f = P.fronts[k];
            const HallPlan::Volume& v = P.volumes[static_cast<std::size_t>(f.volume)];
            for (std::size_t i = 0; i < f.slot.size(); ++i)
                if (f.window[i] && f.lit[i]) rows[{std::lround(v.y1 * 64), v.role}].push_back({f.slot[i], static_cast<int>(k)}), ++any;
        }
        lit_halls += any > 0;
        for (const auto& [key, row] : rows) {
            if (row.size() != 2) continue;
            const double sum = row[0].first + row[1].first;
            const HallPlan::Front& f = P.fronts[static_cast<std::size_t>(row[0].second)];
            plan_pairs += std::fabs(sum - 2 * P.door) < 1e-9 || (row[0].second == row[1].second && std::fabs(sum - 2 * f.axis) < 1e-9);
        }
        if (seed % 4 == 0) {
            const Image img = draw_building(b, dusk, 4, 0, 0, 16);
            const int M = building_reach(16);
            std::vector<int> axes = {2 * M + 2 * static_cast<int>(std::lround(P.door * 16))};
            for (const HallPlan::Front& f : P.fronts) axes.push_back(2 * M + 2 * static_cast<int>(std::lround(f.axis * 16)));
            picture_pairs += pairs_in(windows_of(img, lamp_px, 0, img.height), axes);
        }
    }
    CHECK(plan_pairs == 0 && picture_pairs == 0 && lit_halls > halls * 3 / 4, "%d halls, %d lit at dusk: %d pairs of lit windows alone in their plans, %d in their pictures", halls,
          lit_halls, plan_pairs, picture_pairs);
    // Modules: by day the glass of their windows is dark, at dusk lit: in their plans (lit windows alone in a row of fronts
    // that stand on one line, but where a band stands in it) and in their pictures at 16, every front but the band of lights
    // under the rim; by day no window glows
    int modules = 0, at_dusk = 0, glowing = 0, glowing_by_day = 0, module_pairs = 0, module_plan_pairs = 0;
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        const Building b = make("module", 3 + static_cast<int>(seed % 6), 4 + static_cast<int>(seed % 4), seed * 389);
        std::string why;
        if (!check_building(b, 80, 80, why)) continue;
        ++modules;
        const Building s = settled(b, 4);
        const ModulePlan P = building_detail::plan_module(s);
        std::map<long, std::vector<std::pair<double, int>>> rows;  // foot -> (middle, front)
        std::map<long, int> bands;
        for (std::size_t k = 0; k < P.fronts.size(); ++k) {
            const ModulePlan::Front& f = P.fronts[k];
            const long key = std::lround(P.volumes[static_cast<std::size_t>(f.volume)].y1 * 64);
            if (f.band && !f.door) ++bands[key];
            for (std::size_t i = 0; i < f.slot.size(); ++i)
                if (f.window[i] && f.lit[i]) rows[key].push_back({f.slot[i], static_cast<int>(k)});
        }
        for (const auto& [key, row] : rows) {
            if (row.size() != 2 || bands[key] > 0) continue;
            const double sum = row[0].first + row[1].first;
            const ModulePlan::Front& f = P.fronts[static_cast<std::size_t>(row[0].second)];
            module_plan_pairs += std::fabs(sum - 2 * P.door) < 1e-9 || (row[0].second == row[1].second && std::fabs(sum - 2 * f.axis) < 1e-9);
        }
        const bool dusk_now = seed % 2;
        const Tint tint = dusk_now ? dusk : Tint{0, 5};
        const Inks ink = building_detail::building_inks(tint);
        const Ramp& light = ink.ramps[static_cast<std::size_t>(building_detail::kCyan + s.paint)];
        const std::set<uint32_t> glow(light.begin(), light.end());
        Image img = draw_building(b, tint, 4, 0, 0, 16);
        const int M = building_reach(16);
        const Projection V = building_detail::standing_view(16.0 * s.h);
        // the door's frame glows too: it is not a window (it stands on the axis, alone), and is left out with the door
        const BuildingOpening door = building_openings(b, 4, 16)[0];
        for (int y = door.y0 - 3; y < door.y1; ++y)
            for (int x = door.x0 - 3; x < door.x1 + 3; ++x) img.set(x - 16 * b.x + M, y - 16 * b.y + M, 0);
        // (the windows lie between the sills and heads of the fronts: under the band of lights under the rim, above the
        // door's sill)
        std::vector<int> axes = {2 * M + 2 * static_cast<int>(std::lround(P.door * 16))};
        for (const ModulePlan::Front& f : P.fronts) axes.push_back(2 * M + 2 * static_cast<int>(std::lround(f.axis * 16)));
        std::vector<Win> wins;
        for (const ModulePlan::Volume& v : P.volumes) {
            const int foot = M + static_cast<int>(std::lround(V.row(V3{0, v.y1 * 16, 0})));
            for (const Win& w : windows_of(img, glow, foot - static_cast<int>(std::lround((v.zw - 0.25) * 16)), foot - static_cast<int>(std::lround(0.4 * 16))))
                if (w.y1 - w.y0 >= 3) wins.push_back(w);
        }
        if (dusk_now) {
            ++at_dusk;
            glowing += !wins.empty();
            module_pairs += pairs_in(wins, axes);
        } else {
            glowing_by_day += !wins.empty();
        }
    }
    CHECK(module_pairs == 0 && module_plan_pairs == 0 && glowing_by_day == 0 && glowing > at_dusk / 2,
          "%d modules, %d at dusk, %d of them with lit windows: %d pairs of lit windows alone in their plans, %d in their pictures; by day %d with glowing windows", modules,
          at_dusk, glowing, module_plan_pairs, module_pairs, glowing_by_day);
    // round windows: a hall's half-round window stands on the axis of a gable, alone on its front; a module's dome on the
    // axis of its roof, alone
    int lunettes = 0, domes = 0, astray = 0;
    for (uint64_t seed = 1; seed <= 120; ++seed) {
        const HallPlan P = building_detail::plan_hall(settled(make("hall", 7, 8, seed * 17), 2));
        for (const HallPlan::Front& f : P.fronts)
            if (f.lunette) {
                ++lunettes;
                const HallPlan::Volume& v = P.volumes[static_cast<std::size_t>(f.volume)];
                astray += std::fabs(f.axis - (v.x0 + v.x1) / 2) > 1e-9 || v.top != HallPlan::gable_y;
            }
        const ModulePlan Q = building_detail::plan_module(settled(make("module", 6, 6, seed * 19), 2));
        int n = 0;
        for (const ModulePlan::Kit& k : Q.kit)
            if (k.what == ModulePlan::Kit::dome) {
                ++n, ++domes;
                astray += std::fabs((k.x0 + k.x1) / 2 - Q.door) > 1e-9;
            }
        astray += n > 1;
    }
    CHECK(lunettes > 10 && domes > 10 && astray == 0, "%d half-round windows and %d domes, %d not alone on their axes", lunettes, domes, astray);
}

TEST_SUITE(volumes_view) {
    // Halls, ramparts and modules are drawn in the view of what stands (depth on the ground at a half, heights in full),
    // as houses and objects are: at 16, 24 and 32 pixels
    const Tint tint{0, 5};
    for (const int T : tile_sizes()) {
        const Scale S{T};
        const int M = building_reach(T);
        // the top of a module's dome: the ring under it, a level circle, an ellipse twice as wide as it is deep; its front
        // as many rows as its walls are high, its roof half as many as it is deep
        int domes = 0;
        for (uint64_t seed = 1; seed <= 80 && domes < 2; ++seed) {
            Building b = make("module", 6, 6, seed * 53, 0, 0, -1, 0);
            const Building s = settled(b, 1);
            const ModulePlan P = building_detail::plan_module(s);
            const ModulePlan::Kit* dome = nullptr;
            for (const ModulePlan::Kit& k : P.kit)
                if (k.what == ModulePlan::Kit::dome) dome = &k;
            if (!dome || P.volumes.size() != 1) continue;
            ++domes;
            Pic p(T * s.w, T * s.h, M);
            building_detail::draw_module_checked(S, p, s, tint, 0, 0, true);
            const ModulePlan::Volume& m = P.volumes[0];
            const Projection V = building_detail::standing_view(T * s.h);
            // the dome's span on the screen above the roof: across, 2 r; from its back edge to its front, r (its ring's front
            // half and its back half), and the height of the cap over it
            const double r = (dome->x1 - dome->x0) / 2 * T, cx = (dome->x0 + dome->x1) / 2 * T, cy = (dome->y0 + dome->y1) / 2 * T, z = m.zw * T;
            // (its glass, between ribs: the only glass that shows the sky on a module)
            int x0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
            for (int y = -M; y < p.c.h - M; ++y)
                for (int x = -M; x < p.c.w - M; ++x)
                    if (p.get(x, y).ramp == building_detail::kSky) x0 = std::min(x0, x), x1 = std::max(x1, x), y1 = std::max(y1, y);
            // (the glass begins over its ring, three pixels high at 32: the front of the level circle there)
            const double front = V.row(V3{cx, cy + r, z + S.d(3)});
            CHECK(x1 >= x0 && std::abs((x1 - x0 + 1) - 2 * r) <= 3 && std::fabs(y1 + 1 - front) <= 2.5, "%d: a dome of radius %.1f shows %d columns of glass, down to row %d (its ring's front on row %.1f)", T,
                  r, x1 - x0 + 1, y1, front);
            // the front of the main module, on a column clear of the door and the windows: as many rows as it is high, from
            // its foot; the roof above it half as many as it is deep (from its rim's front to its rim's back)
            const int col = static_cast<int>(std::lround((m.x0 + 0.1) * T));
            int first = 1 << 20, last = -(1 << 20);
            for (int y = -M; y < p.c.h - M; ++y)
                if (p.get(col, y).ramp != building_detail::kAir && building_detail::stands(p.get(col, y).ramp)) first = std::min(first, y), last = std::max(last, y);
            // (its rim's back stands its height above the roof; the pillar at the corner stands out before the front, half as
            // many rows lower)
            const double out = S.pick(1.0, 1.5, 2.0), want = (m.y1 - m.y0) * T * 0.5 + z + 5.0 / 32 * T + V.rows_back(out);
            CHECK(std::fabs((last - first + 1) - want) <= 2.0 && std::abs(last + 1 - static_cast<int>(std::lround(V.row(V3{0, m.y1 * T + out, 0})))) <= 1,
                  "%d: a module %.2f m deep with walls %.2f m high shows %d rows on its west column (%.1f wanted), its foot on row %d", T, m.y1 - m.y0, m.zw, last - first + 1, want, last + 1);
        }
        CHECK(domes >= 1, "%d: no module with a dome looked at", T);
        // a rampart: the top of a round tower, a level circle (its platform's edge, open), an ellipse twice as wide as it is
        // deep; a wall as many rows high as it is, its walk half as many rows deep as it is thick
        {
            const Building b = make("rampart", 20, 18, 31, 0, 0, 0, 1);
            const Building s = settled(b, 1);
            const RampartPlan P = building_detail::plan_rampart(s);
            Pic p(T * s.w, T * s.h, M);
            building_detail::kind_of("rampart")->draw(S, p, s, tint, 0, 0, 0);
            const Projection V = building_detail::standing_view(T * s.h);
            // (the south-west corner tower, round: its foot, where it stands before the south wall, the front half of the
            // ellipse of its base: on the middle half of its columns its lowest row is where that level circle's front shows)
            const RampartPlan::Tower* sw = nullptr;
            for (const RampartPlan::Tower& t : P.towers)
                if (t.role == RampartPlan::Tower::corner && t.part == 2 && !sw) sw = &t;
            CHECK(sw && sw->round, "%d: the south-west tower looked at is not round", T);
            if (!sw) continue;
            const double cx = sw->x * T, cy = sw->y * T, a = sw->half * T;
            int off = 0, cols = 0;
            for (int x = static_cast<int>(cx - a / 2); x < static_cast<int>(cx + a / 2); ++x) {
                const double dx = x + 0.5 - cx;
                int low = -(1 << 20);
                for (int y = -M; y < p.c.h - M; ++y)
                    if (building_detail::stands(p.get(x, y).ramp)) low = y;
                const double want = V.row(V3{x + 0.5, cy + std::sqrt(a * a - dx * dx), 0});
                off += std::fabs(low + 1 - want) > 1.0;
                ++cols;
            }
            CHECK(cols > 0 && off == 0, "%d: on %d of %d columns the foot of a round tower is not the front half of the ellipse of its base", T, off, cols);
            // the south wall, on a column of it between two merlons, clear of towers and the gate: its face as many rows as it
            // is high (from the top of its batter to its walk), its walk half as many as it is thick
            int x = static_cast<int>((P.gate.x0 - 0.75) * T);
            const int so_row = static_cast<int>(std::lround(V.row(V3{0, (P.ys + P.t) * T, 0})));
            const auto solid_rows = [&](int col) {
                int n = 0;
                for (int y = so_row - static_cast<int>(P.zw * T) - static_cast<int>(P.t * T); y < so_row; ++y) n += building_detail::stands(p.get(col, y).ramp);
                return n;
            };
            // (a column between merlons shows the fewest rows: its face and its walk, nothing standing on the walk)
            for (int c = x - S.px(16); c < x; ++c)
                if (solid_rows(c) < solid_rows(x)) x = c;
            const int want = static_cast<int>(std::lround(P.zw * T)) + static_cast<int>(std::lround(P.t * T / 2));
            CHECK(std::abs(solid_rows(x) - want) <= 1, "%d: the south wall shows %d rows on a column between its merlons (%d wanted: %.0f of face, %.0f of walk)", T, solid_rows(x), want,
                  P.zw * T, P.t * T / 2);
        }
        // a hall: the top of its stack's crown, an ellipse twice as wide as it is deep (see solids_stack); its main front as
        // many rows as its walls are high, on a column of a pilaster
        for (uint64_t seed = 41; seed < 400; seed += 7) {
            Building b = make("hall", 8, 8, seed, 0, 0, 0, 0);
            b.smoke = 0;
            const Building s = settled(b, 1);
            const HallPlan P = building_detail::plan_hall(s);
            if (!P.parts.empty()) continue;
            Pic p(T * s.w, T * s.h, M);
            building_detail::draw_hall_checked(S, p, s, tint, 0, 0, true);
            const Projection V = building_detail::standing_view(T * s.h);
            const HallPlan::Stack& st = P.stack;
            const double cx = st.x * T, cy = st.y * T, crown = st.crown * T, top = st.top * T;
            int x0 = 1 << 20, x1 = -(1 << 20), y0 = 1 << 20, y1 = -(1 << 20);
            for (int y = -M; y < p.c.h - M; ++y)
                for (int x = static_cast<int>(cx - crown) - 2; x <= static_cast<int>(cx + crown) + 2; ++x) {
                    const V3 g = V.ground(x + 0.5, y + 0.5 + top);
                    if ((g.x - cx) * (g.x - cx) + (g.y - cy) * (g.y - cy) > crown * crown || !building_detail::stands(p.get(x, y).ramp)) continue;
                    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            CHECK(std::abs((x1 - x0 + 1) - 2 * (y1 - y0 + 1)) <= 3, "%d: the top of a stack's crown shows %d x %d pixels, not twice as wide as deep", T, x1 - x0 + 1, y1 - y0 + 1);
            const HallPlan::Volume& m = P.volumes[0];
            const int foot = static_cast<int>(std::lround(V.row(V3{0, m.y1 * T, 0})));
            // (the column of the pilaster east of the door: its wall, plinth, pilaster and cornice, from its foot up to the
            // eaves of the roof over it, which reach a little below the top of the wall)
            const int col = static_cast<int>(std::lround((P.door + 1.0) * T));
            int up = 0;
            for (int y = foot - 1; y > foot - 3 * static_cast<int>(m.zw * T); --y) {
                const uint8_t k = p.get(col, y).ramp;
                if (k != building_detail::kBrick && k != building_detail::kBrickOrange && k != building_detail::kBrickBurnt && k != building_detail::kMortar &&
                    k != building_detail::kPlate && k != building_detail::kStonePale)
                    break;
                ++up;
            }
            CHECK(up >= static_cast<int>(m.zw * T) - S.px(8) && up <= static_cast<int>(m.zw * T) + 1, "%d: the main front of a hall %.1f m high shows %d rows on a pilaster", T, m.zw,
                  up);
            break;
        }
    }
}

TEST_SUITE(volumes_maps) {
    // A yard with halls of every roof, modules and a rampart of the new choices, as text and back; the JSON lists parts
    MapSpec spec;
    spec.W = 40;
    spec.H = 40;
    spec.seed = 8;
    spec.details = 1;
    spec.layers = {{"works", std::vector<uint8_t>(static_cast<std::size_t>(41 * 41), 2)}};
    const auto add = [&](const char* kind, int x, int y, int w, int h, int shape, int storeys) {
        Building b = make(kind, w, h, 0, storeys, -1, -1, shape);
        b.x = x, b.y = y;
        spec.buildings.push_back(b);
    };
    add("hall", 1, 1, 8, 8, 2, 0);
    add("hall", 10, 1, 8, 8, 3, -1);
    add("hall", 19, 1, 7, 7, 1, 1);
    add("module", 27, 2, 6, 6, 1, 1);
    add("module", 34, 2, 5, 5, 0, -1);
    add("rampart", 1, 12, 20, 18, 1, 1);
    std::string why;
    CHECK(check_map(spec, why), "the yard is refused: %s", why.c_str());
    const std::string text = write_map(spec);
    MapSpec back;
    std::string error;
    CHECK(read_map(text, back, error) && back.buildings == spec.buildings, "a map of halls, modules and a rampart does not read back: %s", error.c_str());
    CHECK(text.find("building hall 1 1 8 8 storeys 1 shape sawtooth\n") != std::string::npos && text.find("shape facing") != std::string::npos &&
              text.find("building rampart 1 12 20 18 storeys 2 shape round") != std::string::npos,
          "the new choices are not written");
    const Baked baked = bake(spec);
    const std::string json = baked_json(baked, "map");
    const std::vector<std::string> parts = building_parts(spec.buildings[5], spec.seed);
    CHECK(!parts.empty() && json.find("\"parts\": [\"" + parts[0] + "\"") != std::string::npos, "the JSON does not list the parts of a rampart");
    for (const int f : {0, 5})
        CHECK(differing_pixels(render_map(spec, f), baked.picture(f)) == 0, "frame %d: the yard drawn whole is not the yard baked", f);
    // the sample maps with halls, modules and a rampart: baked, the map drawn whole (at 16, for time)
    for (const char* name : {"works", "walled", "station"}) {
        MapSpec m;
        CHECK(sample_map(name, 3, m), "no sample %s", name);
        m.tile = 16;
        CHECK(check_map(m, why), "%s is refused: %s", name, why.c_str());
        const Baked b = bake(m);
        CHECK(differing_pixels(render_map(m, 1), b.picture(1)) == 0, "%s drawn whole is not %s baked", name, name);
        // and as text and back
        MapSpec again;
        CHECK(read_map(write_map(m), again, error) && again.buildings == m.buildings && differing_pixels(render_map(again, 1), b.picture(1)) == 0,
              "%s does not read back from its text: %s", name, error.c_str());
    }
    // what does not fit is refused, the reason naming the height it needs; that height is enough, one less is not (a
    // rampart lower than the kind allows is refused for its size; one of two storeys whose seed chooses its towers' roofs
    // fits from the least height the kind allows, under slate it needs more)
    {
        std::string reason;
        CHECK(!check_building(make("rampart", 16, 13, 1, 1), 80, 80, reason) && reason.find("14 to 64 high") != std::string::npos, "a rampart 16 x 13: %s", reason.c_str());
        for (int h = 14; h <= 16; ++h) CHECK(check_building(make("rampart", 12, h, 1, 1), 80, 80, reason), "a rampart 12 x %d of two storeys is refused: %s", h, reason.c_str());
    }
    struct Ask {
        Building b;
        const char* says;
    };
    const Ask asks[] = {
        {make("hall", 6, 5, 1, 1, -1, -1, 3), "needs"},
        {make("hall", 9, 6, 1, 1, -1, -1, 1), "needs"},
        {make("module", 5, 4, 1, 1), "needs"},
        {make("rampart", 12, 14, 1, 1, -1, 1), "court would be"},
    };
    for (const Ask& a : asks) {
        std::string reason;
        const bool ok = check_building(a.b, 80, 80, reason);
        const std::size_t at = reason.find("needs ");
        CHECK(!ok && reason.find(a.says) != std::string::npos && at != std::string::npos, "a %s %d x %d that does not fit is %s (%s)", a.b.kind.c_str(), a.b.w, a.b.h,
              ok ? "passed" : "refused, but not as it should be", reason.c_str());
        if (ok || at == std::string::npos) continue;
        const int need = std::atoi(reason.c_str() + at + 6);
        Building enough = a.b, less = a.b;
        enough.h = need, less.h = need - 1;
        std::string e1, e2;
        CHECK(need > a.b.h && check_building(enough, 80, 80, e1) && !check_building(less, 80, 80, e2), "a %s %d x %d: the refusal names %d tiles (%s)", a.b.kind.c_str(), a.b.w, a.b.h,
              need, e1.c_str());
        // at every size alike
        for (const int T : {16, 24}) {
            std::string r2;
            CHECK(!check_building(a.b, 80, 80, r2, T) && r2 == reason, "a %s %d x %d at %d: %s (at 32: %s)", a.b.kind.c_str(), a.b.w, a.b.h, T, r2.c_str(), reason.c_str());
        }
    }
}
