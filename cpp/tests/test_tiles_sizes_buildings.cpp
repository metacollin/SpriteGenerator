// Tile generator checks for buildings drawn for tiles of 16 and 24 pixels (sizes_buildings). For every kind, with
// several seeds and choices, at either size:
//  * the picture is the rectangle with building_reach(T) pixels around it, drawn the same way twice; nothing is
//    drawn to the left of the rectangle; a house draws nothing at the edge of its picture (its shadow falls within
//    the reach), the other kinds nothing further below or to the right than their step and their shadow reach
//  * the openings are in pixels of that size: the door first, all of them inside the rectangle and apart, each where
//    it is at 32, scaled; the door of a hall or a module in the middle of the foot of its front, which is its own
//    mirror image (a house's fronts are checked in test_tiles_houses.cpp)
//  * a building covers about (T / 32)^2 of what it covers at 32, and every design is drawn differently
//  * it stands on the same tiles at every size; the boxes the detail layer keeps out of are in pixels of the size:
//    a house's cover every pixel it draws (its smoke aside), inside its rectangle and its reach
//  * a town wall is refused and passed alike at every size, and the height its refusal names is enough
//  * smoke comes round in eight frames and stays above the roof; old roofs grow moss, frost lays snow, dusk lights
//    the windows
//  * nothing is smoothed at 16: a building has only the alphas of its inks (its shadow those of the shadows of
//    objects); at 24 and 32 its outline takes others
//  * a map of tiles of 16 or 24 draws its buildings for that size: baked, it is its ground with the buildings drawn
//    for the size over it; the JSON gives the doors in its pixels; things keep clear of the buildings; drawn whole,
//    it is the map baked
// and that every building is seen in one projection, at 16, 24 and 32 (buildings_perspective): a point z above the
// ground at a depth gy is drawn z rows above gy, so that what lies flat keeps its shape and what runs straight back
// runs straight up the screen
//  * a main roof whose gable faces the front runs straight back up the screen: its top edge rises from either eave to
//    the ridge in the middle of the block, never falling toward it; its slope to the west is lit, the one to the east
//    in shade; the seed gives a house one only where it has room, and a map that asks for one where it has none is
//    refused, the reason naming the height it needs
//  * a pyramid of slate covers all the top of its tower, its point above the middle of the top
//  * the crown of a hall's round stack is seen whole from above: a circle, not a sliver
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../src/tiles/buildings_internal.hpp"
#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

long solid_pixels(const Image& img) {
    long n = 0;
    for (std::size_t i = 3; i < img.rgba.size(); i += 4) n += img.rgba[i] == 255;
    return n;
}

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

// The designs looked at: houses of every wall, roof and shape, of one or two storeys, and some left to their seeds;
// town walls of every wall and top; halls and modules of every choice that changes their plan.
std::vector<Building> designs() {
    std::vector<Building> out;
    for (int wall = 0; wall < 4; ++wall)
        for (int roof = 0; roof < 4; ++roof)
            for (int shape = 0; shape < 3; ++shape) {
                const int k = wall * 12 + roof * 3 + shape, storeys = k % 2;
                Building b = make("house", 3 + k % 5, 4 + storeys + k % 4, 100 + static_cast<uint64_t>(k), storeys, wall, roof, shape);
                std::string why;
                while (!check_building(b, 80, 80, why) && b.h < 10) ++b.h;  // (a gable that faces the front needs room for its roof)
                out.push_back(b);
            }
    for (uint64_t seed = 1; seed <= 6; ++seed) out.push_back(make("house", 4 + static_cast<int>(seed % 5), 5 + static_cast<int>(seed % 4), seed));
    int k = 0;
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int wall = 0; wall < 2; ++wall)
            for (int roof = 0; roof < 2; ++roof, ++k) out.push_back(make("rampart", 12 + k % 5, 15 + storeys + k % 3, 200 + static_cast<uint64_t>(k), storeys, wall, roof));
    k = 0;
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int wall = 0; wall < 2; ++wall)
            for (int roof = 0; roof < 3; ++roof)
                for (int shape = 0; shape < 2; ++shape, ++k) {
                    Building b = make("hall", 5 + k % 7, 6 + storeys + k % 3, 300 + static_cast<uint64_t>(k), storeys, wall, roof, shape);
                    b.smoke = k % 2;
                    out.push_back(b);
                }
    k = 0;
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int wall = 0; wall < 2; ++wall)
            for (int shape = 0; shape < 2; ++shape, ++k) out.push_back(make("module", 3 + k % 6, 4 + storeys + k % 3, 400 + static_cast<uint64_t>(k), storeys, wall, -1, shape));
    return out;
}

std::string name_of(const Building& b) {
    return b.kind + " " + std::to_string(b.w) + "x" + std::to_string(b.h) + " (storeys " + std::to_string(b.storeys) + ", wall " + std::to_string(b.wall) + ", roof " +
           std::to_string(b.roof) + ", shape " + std::to_string(b.shape) + ")";
}

}  // namespace

TEST_SUITE(sizes_buildings) {
    const Tint tint{0, 5};
    const std::vector<Building> all = designs();
    CHECK(building_reach() == kBuildingReach && building_reach(32) == kBuildingReach && building_reach(16) == 32 && building_reach(24) == 48, "the reach of a building");
    // (every design at 16, every other one at 24; what each covers at 32 for every other one)
    std::set<uint64_t> looks[2];
    std::size_t drawn[2] = {0, 0};
    for (std::size_t d = 0; d < all.size(); ++d) {
        const Building& b = all[d];
        const std::string name = name_of(b);
        const long solid32 = d % 2 == 0 ? solid_pixels(draw_building(b, tint, 9, 0, 0)) : 0;
        for (const int T : {16, 24}) {
            if (T == 24 && d % 2 == 1) continue;
            ++drawn[T == 16 ? 0 : 1];
            const Scale S{T};
            const int M = building_reach(T);
            std::string why;
            CHECK(check_building(b, 80, 80, why, T), "%d: %s is refused: %s", T, name.c_str(), why.c_str());
            const Image img = draw_building(b, tint, 9, 0, 0, T);
            const int W = T * b.w, H = T * b.h;
            CHECK(img.width == W + 2 * M && img.height == H + 2 * M, "%d: %s: the picture is %d x %d", T, name.c_str(), img.width, img.height);
            if (img.width != W + 2 * M || img.height != H + 2 * M) continue;
            if (d % 8 == 0) CHECK(differing_pixels(img, draw_building(b, tint, 9, 0, 0, T)) == 0, "%d: %s is not drawn the same way twice", T, name.c_str());
            looks[T == 16 ? 0 : 1].insert(image_hash(img));
            // nothing to the left of the rectangle (but the eaves of a tower's roof, as at 32); below it and to its right
            // no further than the step and the shadow (a house's shadow falls as an object's, within the reach)
            const int eaves = b.kind == "rampart" ? S.px(2) : 0;
            const bool is_house = b.kind == "house";
            long stray = 0;
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) {
                    const bool edge = x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1;
                    if (x < M - eaves || (is_house ? edge : (y >= M + H + S.px(10) || x >= M + W + S.px(16)))) stray += alpha(img.get(x, y)) != 0;
                }
            CHECK(stray == 0, "%d: %s: %ld pixels drawn to the left of it, or far below or right of it", T, name.c_str(), stray);
            // about (T / 32)^2 of what it covers at 32
            if (solid32) {
                const double ratio = static_cast<double>(solid_pixels(img)) / static_cast<double>(solid32), want = (T / 32.0) * (T / 32.0);
                CHECK(ratio > 0.45 * want && ratio < 1.9 * want, "%d: %s covers %.3f of what it covers at 32 (about %.3f wanted)", T, name.c_str(), ratio, want);
            }

            // the openings, in pixels of tiles of T
            const std::vector<BuildingOpening> open = building_openings(b, 9, T), open32 = building_openings(b, 9);
            CHECK(!open.empty() && open[0].door && open.size() == open32.size(), "%d: %s: %zu openings, %zu at 32", T, name.c_str(), open.size(), open32.size());
            if (open.empty() || open.size() != open32.size()) continue;
            const int ox = T * b.x, oy = T * b.y;
            const BuildingOpening& door = open[0];
            const bool house = b.kind == "house", front = b.kind != "rampart" && !house;
            CHECK((house ? door.y1 <= oy + H && door.y0 >= oy : door.y1 == oy + H && door.x0 + door.x1 == 2 * ox + W) && door.x1 - door.x0 >= T / 2 && door.y1 - door.y0 >= T,
                  "%d: %s: the door is at %d..%d, %d..%d", T, name.c_str(), door.x0 - ox, door.x1 - ox, door.y0 - oy, door.y1 - oy);
            int doors = 0, outside = 0, overlaps = 0, unmatched = 0, moved = 0;
            for (std::size_t k = 0; k < open.size(); ++k) {
                const BuildingOpening &o = open[k], &q = open32[k];
                doors += o.door;
                const int inset = house ? S.px(4) : 0;
                outside += o.x0 < ox + inset || o.x1 > ox + W - inset || o.y0 < oy || o.y1 > oy + H || o.x0 >= o.x1 || o.y0 >= o.y1;
                if (house || b.kind == "module")
                    for (std::size_t j = k + 1; j < open.size(); ++j) overlaps += o.x0 < open[j].x1 && open[j].x0 < o.x1 && o.y0 < open[j].y1 && open[j].y0 < o.y1;
                bool mirrored = !front;
                for (const BuildingOpening& p : open) mirrored = mirrored || (p.door == o.door && p.y0 == o.y0 && p.y1 == o.y1 && p.x0 == 2 * ox + W - o.x1 && p.x1 == 2 * ox + W - o.x0);
                unmatched += !mirrored;
                // where it is at 32, scaled: its middle within a pixel, its size within two
                const auto off = [&](int a32, int a) { return std::abs(a * 32 - a32 * T); };
                moved += q.door != o.door || off(q.x0 + q.x1 - 2 * 32 * b.x, o.x0 + o.x1 - 2 * ox) > 2 * 32 || off(q.y0 + q.y1 - 2 * 32 * b.y, o.y0 + o.y1 - 2 * oy) > 2 * 32 ||
                         off(q.x1 - q.x0, o.x1 - o.x0) > 2 * 32 || off(q.y1 - q.y0, o.y1 - o.y0) > 2 * 32;
            }
            CHECK(doors == 1 && outside == 0 && overlaps == 0 && unmatched == 0 && moved == 0,
                  "%d: %s: %d doors, %d openings outside, %d overlap, %d not mirrored, %d not where they are at 32", T, name.c_str(), doors, outside, overlaps, unmatched, moved);

            // the ground is the same in tiles; the boxes kept out are in pixels of T, as at 32 in proportion
            const std::vector<Box> ground = building_ground(b, 9, T), ground32 = building_ground(b, 9);
            bool same = ground.size() == ground32.size();
            for (std::size_t k = 0; same && k < ground.size(); ++k)
                same = ground[k].x0 == ground32[k].x0 && ground[k].y0 == ground32[k].y0 && ground[k].x1 == ground32[k].x1 && ground[k].y1 == ground32[k].y1;
            CHECK(same, "%d: %s stands on other tiles than at 32", T, name.c_str());
            const std::vector<Box> keep = building_keep_out({b}, 9, T), keep32 = building_keep_out({b}, 9);
            if (house) {
                // a house: boxes inside its rectangle and its reach that cover every pixel it draws, its smoke aside
                Building cold = b;
                cold.smoke = 0;
                const Image still = draw_building(cold, Tint{0, settled(b, 9).seed}, 9, 0, 0, T);
                std::vector<uint8_t> covered(static_cast<std::size_t>(still.width) * static_cast<std::size_t>(still.height), 0);
                long beyond = 0, bare = 0;
                for (const Box& r : keep) {
                    beyond += r.x0 < ox - M || r.y0 < oy - M || r.x1 > ox + W + M || r.y1 > oy + H + M;
                    for (int y = std::max(r.y0, oy - M); y < std::min(r.y1, oy + H + M); ++y)
                        for (int x = std::max(r.x0, ox - M); x < std::min(r.x1, ox + W + M); ++x)
                            covered[static_cast<std::size_t>(y - oy + M) * static_cast<std::size_t>(still.width) + static_cast<std::size_t>(x - ox + M)] = 1;
                }
                for (int y = 0; y < still.height; ++y)
                    for (int x = 0; x < still.width; ++x)
                        bare += alpha(still.get(x, y)) != 0 && !covered[static_cast<std::size_t>(y) * static_cast<std::size_t>(still.width) + static_cast<std::size_t>(x)];
                CHECK(!keep.empty() && beyond == 0 && bare == 0, "%d: %s: %ld boxes kept free of things lie beyond its reach, %ld pixels it draws are not in one", T,
                      name.c_str(), beyond, bare);
                continue;
            }
            int wrong = keep.size() != ground.size() || keep32.size() != ground.size();
            for (std::size_t k = 0; !wrong && k < keep.size(); ++k) {
                const Box &r = keep[k], &r32 = keep32[k], &g = ground[k];
                wrong += r.x0 != g.x0 * T || r.y0 != g.y0 * T - S.px(16) || r.x1 != g.x1 * T + S.px(10) || r.y1 != g.y1 * T + S.px(10);
                wrong += std::abs(r.x0 * 32 - r32.x0 * T) > 32 || std::abs(r.y0 * 32 - r32.y0 * T) > 32 || std::abs(r.x1 * 32 - r32.x1 * T) > 32 ||
                         std::abs(r.y1 * 32 - r32.y1 * T) > 32;
            }
            CHECK(wrong == 0, "%d: %s: the boxes kept free of things do not scale", T, name.c_str());
        }
    }
    CHECK(looks[0].size() == drawn[0] && looks[1].size() == drawn[1], "%zu and %zu designs draw %zu different pictures at 16, %zu at 24", drawn[0], drawn[1],
          looks[0].size(), looks[1].size());

    // A town wall needs room for its court; it is refused or passed alike at every size, with the same reason, and
    // the height that the reason names is enough at every size.
    for (int storeys = 0; storeys < 2; ++storeys)
        for (int h = 12; h <= 20; ++h) {
            const Building wall = make("rampart", 16, h, 5, storeys);
            std::string why32;
            const bool ok32 = check_building(wall, 70, 70, why32);
            for (const int T : {16, 24}) {
                std::string why;
                const bool ok = check_building(wall, 70, 70, why, T);
                CHECK(ok == ok32 && why == why32, "a rampart of %d storeys, %d high, at %d: %s (at 32: %s)", storeys + 1, h, T, ok ? "passed" : why.c_str(),
                      ok32 ? "passed" : why32.c_str());
                const std::size_t at = why.find("needs ");
                if (ok || why.find("court") == std::string::npos || at == std::string::npos) continue;
                const int need = std::atoi(why.c_str() + at + 6);
                Building enough = wall, less = wall;
                enough.h = need;
                less.h = need - 1;
                std::string e1, e2;
                CHECK(need > h && check_building(enough, 70, 70, e1, T) && !check_building(less, 70, 70, e2, T), "a rampart of %d storeys at %d: the refusal names %d tiles (%s)",
                      storeys + 1, T, need, e1.c_str());
            }
        }

    // Smoke comes round in eight frames at every size, and stays above the roof; a cold chimney is still; a
    // module's lights run.
    for (const int T : {16, 24}) {
        const int M = building_reach(T);
        const Scale S{T};
        for (const char* kind : {"house", "hall"}) {
            Building smoking = make(kind, std::string(kind) == "house" ? 5 : 7, std::string(kind) == "house" ? 6 : 7, 31);
            smoking.smoke = 1;
            Building cold = smoking;
            cold.smoke = 0;
            std::set<uint64_t> frames;
            const Image first = draw_building(smoking, tint, 1, 0, 0, T), still = draw_building(cold, tint, 1, 0, 0, T);
            CHECK(differing_pixels(draw_building(smoking, tint, 1, 0, 3 + kSmokeFrames, T), draw_building(smoking, tint, 1, 0, 3, T)) == 0,
                  "%d: %s: the smoke does not come round in %d frames", T, kind, kSmokeFrames);
            CHECK(differing_pixels(draw_building(cold, tint, 1, 0, 5, T), still) == 0, "%d: %s: a cold chimney moves", T, kind);
            for (int f = 0; f < kSmokeFrames; ++f) {
                const Image img = f ? draw_building(smoking, tint, 1, 0, f, T) : first;
                frames.insert(image_hash(img));
                long low = 0;
                for (int y = M + S.px(16); y < img.height; ++y)
                    for (int x = 0; x < img.width; ++x) low += img.get(x, y) != first.get(x, y);
                CHECK(low == 0, "%d: %s: frame %d: %ld pixels below the top of the roof change with the smoke", T, kind, f, low);
            }
            CHECK(frames.size() == static_cast<std::size_t>(kSmokeFrames), "%d: %s: the smoke has %zu different frames of %d", T, kind, frames.size(), kSmokeFrames);
        }
        const Building module = make("module", 6, 6, 5);
        CHECK(image_hash(draw_building(module, tint, 1, 0, 0, T)) != image_hash(draw_building(module, tint, 1, 0, 3, T)), "%d: a module's lights do not run", T);
    }

    // The weather at every size: an old roof has moss and gaps, frost lays snow on the roofs, at dusk windows are lit.
    const int frost = find_biome("frost"), dusk = find_biome("twilight");
    for (const int T : {16, 24}) {
        const int M = building_reach(T);
        const double area = (T / 32.0) * (T / 32.0);
        for (uint64_t seed = 1; seed <= 2; ++seed) {
            const Building b = make("house", 5, 6, seed, 0, -1, static_cast<int>(seed % 2), 0);
            const Image fresh = draw_building(b, tint, 1, 0, 0, T), old = draw_building(b, tint, 1, 2, 0, T), worn = draw_building(b, tint, 1, 1, 0, T);
            const long changed_old = differing_pixels(fresh, old), changed_worn = differing_pixels(fresh, worn);
            const long roof = T * 5 * (T * 6 - 2 * T);
            CHECK(changed_worn > roof / 200 && changed_old > 2 * changed_worn && changed_old < roof / 3, "%d, seed %d: weather changes %ld pixels when worn, %ld when old, of %ld of roof",
                  T, static_cast<int>(seed), changed_worn, changed_old, roof);
        }
        const Building b = make("house", 6, 6, 12, 1, 0, 1, 0);
        const Image snowy = draw_building(b, Tint{frost, 5}, 1, 0, 0, T), plain = draw_building(b, tint, 1, 0, 0, T), lit = draw_building(b, Tint{dusk, 5}, 1, 0, 0, T);
        const Scale S{T};
        const int roof_rows = T * 6 - S.px(64) - S.px(54);  // above a front of two storeys
        long white_snow = 0, white_plain = 0, warm = 0;
        for (const auto& [img, count] : {std::pair<const Image*, long*>{&snowy, &white_snow}, {&plain, &white_plain}})
            for (int y = M; y < M + roof_rows; ++y)
                for (int x = M; x < M + T * 6; ++x) {
                    const uint32_t p = img->get(x, y);
                    *count += alpha(p) == 255 && (p & 255) > 200 && ((p >> 8) & 255) > 200 && ((p >> 16) & 255) > 200;
                }
        for (int y = 0; y < lit.height; ++y)
            for (int x = 0; x < lit.width; ++x) {
                const uint32_t p = lit.get(x, y);
                warm += alpha(p) == 255 && (p & 255) > 190 && ((p >> 8) & 255) > 140 && ((p >> 16) & 255) < 140;
            }
        CHECK(white_snow > (T * 6) * roof_rows / 2 && white_plain < 100 * area, "%d: %ld white pixels on a roof in frost, %ld in the temperate world", T, white_snow, white_plain);
        CHECK(warm > 100 * area, "%d: at dusk only %ld pixels of lit windows", T, warm);
    }

    // Nothing is smoothed at 16, as the tiles there are not: a building alone has only the alphas of its inks (opaque;
    // its shadow, the smoke and the soot); at 24 and 32 its outline takes alphas in between.
    {
        const int sizes[3] = {16, 24, 32};
        long between[3] = {0, 0, 0};
        for (int t = 0; t < 3; ++t)
            for (std::size_t d = 0; d < all.size(); d += 2) {
                const Image img = draw_building(all[d], tint, 9, 1, 3, sizes[t]);
                for (std::size_t i = 3; i < img.rgba.size(); i += 4) {
                    const int a = img.rgba[i];
                    between[t] += a != 0 && a != 46 && a != 60 && a != 92 && a != 120 && a != 130 && a != 140 && a != 200 && a != 215 && a != 255;
                }
            }
        CHECK(between[0] == 0 && between[1] > 0 && between[2] > 0, "pixels of buildings with alphas between those of their inks: %ld at 16, %ld at 24, %ld at 32",
              between[0], between[1], between[2]);
    }

    // A map of tiles of 16 or 24 draws its buildings for that size. A street: grass, cobbles, three houses on it.
    for (const int T : {16, 24}) {
        MapSpec spec;
        spec.tile = T;
        spec.W = 18;
        spec.H = 10;
        spec.seed = 4;
        spec.weather = 1;
        spec.details = 0;
        spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>(19 * 11), 2)}};
        for (int j = 7; j <= 8; ++j)
            for (int i = 0; i <= 18; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * 19 + i)] = 3;
        const int boxes[3][4] = {{1, 2, 5, 5}, {7, 1, 5, 6}, {13, 2, 4, 5}};
        for (const auto& box : boxes) {
            Building b;
            b.x = box[0], b.y = box[1], b.w = box[2], b.h = box[3];
            spec.buildings.push_back(b);
        }
        spec.buildings[1].smoke = 1;
        std::string why;
        CHECK(check_map(spec, why), "%d: the street is refused: %s", T, why.c_str());
        const Baked baked = bake(spec);
        CHECK(baked.T == T && baked.layers.size() == 2 && baked.layers[1].whole, "%d: the street bakes into %zu layers of tiles of %d", T, baked.layers.size(), baked.T);
        if (baked.layers.size() != 2) continue;
        // baked: the ground with the buildings drawn for the size over it, in every frame
        const Tint street{0, spec.seed};
        Tiler tiler(weathered(stack_of("town"), spec.weather), staging_of(spec), street, spec.seed);
        const TileMap m = tile_map(spec, 0);
        for (const int f : {0, 3}) {
            Image expect = tiler.assemble(m, f);
            over(expect, draw_buildings(spec.buildings, spec.W, spec.H, street, spec.seed, spec.weather, f, T));
            CHECK(differing_pixels(baked.picture(f), expect) == 0, "%d: frame %d: %ld pixels of the baked street are not the ground with the houses drawn for %d over it",
                  T, f, differing_pixels(baked.picture(f), expect), T);
        }
        // the JSON gives the doors in pixels of the size
        const BuildingOpening door = building_openings(spec.buildings[0], spec.seed, T)[0];
        const std::string json = baked_json(baked, "map");
        CHECK(json.find("{\"door\": true, \"box\": [" + std::to_string(door.x0) + ", " + std::to_string(door.y0) + ", " + std::to_string(door.x1) + ", " +
                        std::to_string(door.y1) + "]}") != std::string::npos,
              "%d: the JSON does not give the door of the first house in pixels of %d", T, T);
        // with the detail layer, no thing comes near a pixel of the houses (their smoke aside); drawn whole, the map is
        // the map baked
        MapSpec dressed = spec;
        dressed.details = 2;
        for (Building& h : dressed.buildings) h.smoke = 0;
        const Baked d = bake(dressed);
        const Image houses = draw_buildings(dressed.buildings, spec.W, spec.H, street, spec.seed, spec.weather, 0, T);
        int on_house = 0;
        for (const BakedPlaced& p : d.placed) {
            const BakedThing& t = d.thing[static_cast<std::size_t>(p.thing)];
            const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y;
            bool hit = false;
            for (int y = std::max(0, y0); y < std::min(houses.height, y0 + t.h) && !hit; ++y)
                for (int x = std::max(0, x0); x < std::min(houses.width, x0 + t.w) && !hit; ++x) hit = alpha(houses.get(x, y)) != 0;
            on_house += hit;
        }
        CHECK(!d.placed.empty() && on_house == 0, "%d: %zu things placed, %d of them on a house or its shadow", T, d.placed.size(), on_house);
        for (const int f : {0, 4})
            CHECK(differing_pixels(render_map(dressed, f), d.picture(f)) == 0, "%d: frame %d: the street drawn whole is not the street baked (%ld pixels differ)", T, f,
                  differing_pixels(render_map(dressed, f), d.picture(f)));
    }
}

namespace {

// The topmost opaque row of column x of a building's picture, in rows of its rectangle; `none` if there is none.
int top_of(const Image& img, int M, int x, int none = 1 << 20) {
    for (int y = 0; y < img.height; ++y)
        if (alpha(img.get(M + x, y)) == 255) return y - M;
    return none;
}

double luma(uint32_t c) { return 0.299 * (c & 255) + 0.587 * ((c >> 8) & 255) + 0.114 * ((c >> 16) & 255); }

}  // namespace

TEST_SUITE(buildings_perspective) {
    const Tint tint{0, 5};
    for (const int T : {16, 24, 32}) {
        const Scale S{T};
        const int M = building_reach(T);
        // A main roof whose gable faces the front: its top edge rises from either eave to the ridge in the middle of
        // the block and never falls toward it; its slope to the west lit, the one to the east in shade.
        for (const int w : {3, 5, 7}) {
            Building b = make("house", w, 8, 11 + static_cast<uint64_t>(w), 0, 1, 1, 2);
            b.plan = 0, b.adds = 0, b.smoke = 0;
            const Image img = draw_building(b, tint, 9, 0, 0, T);
            const building_detail::HousePlan P = building_detail::plan_house(settled(b, 9));
            const building_detail::HousePlan::Volume& m = P.volumes[0];
            const int X0 = static_cast<int>(std::lround((m.x0 - building_detail::kHouseOver) * T)), X1 = static_cast<int>(std::lround((m.x1 + building_detail::kHouseOver) * T));
            const int mid = (X0 + X1) / 2;
            // (the chimney on the ridge aside)
            const int c0 = static_cast<int>(std::floor((P.chimneys[0].x - 0.25) * T)), c1 = static_cast<int>(std::ceil((P.chimneys[0].x + 0.25) * T));
            const auto roof_top = [&](int x) { return x >= c0 && x < c1 ? -(1 << 20) : top_of(img, M, x); };
            int falling = 0, apex = X0, gaps = 0;
            for (int x = X0; x < X1; ++x) {
                if (x >= c0 && x < c1) continue;
                if (top_of(img, M, x) < top_of(img, M, apex)) apex = x;
                if (x > X0 && x < mid && roof_top(x - 1) > -(1 << 20) && top_of(img, M, x) > roof_top(x - 1)) ++falling;
                if (x > mid && x < X1 - 1 && roof_top(x + 1) > -(1 << 20) && top_of(img, M, x) > roof_top(x + 1)) ++falling;
                gaps += top_of(img, M, x) >= (1 << 20);
            }
            CHECK(falling == 0 && gaps == 0 && std::abs(apex - mid) <= T / 4 + 3, "%d: a block %d wide with its gable to the front: %d columns where its top falls toward "
                  "the ridge, %d without a top, its highest point on column %d (the middle: %d)", T, w, falling, gaps, apex, mid);
            // its slopes near their backs: the west lit, the east in shade
            double west = 0, east = 0;
            int n = 0;
            for (int x = X0 + S.px(3); x < X0 + std::max(S.px(4), (mid - X0) / 2); ++x)
                for (int k = 2; k < S.px(10); ++k, ++n) {
                    const int xe = X0 + X1 - 1 - x;
                    west += luma(img.get(M + x, M + top_of(img, M, x) + k));
                    east += luma(img.get(M + xe, M + top_of(img, M, xe) + k));
                }
            CHECK(n > 0 && west > east + 10.0 * n, "%d: a block %d wide: the slopes of its gable to the front are not lit and in shade (%.0f, %.0f)", T, w,
                  west / std::max(n, 1), east / std::max(n, 1));
        }
        // A pyramid of slate covers all the top of its tower, its point above the middle; a tower of battlements
        // shows its top as well.
        for (const int roof : {0, 1}) {
            const Building wall = make("rampart", 14, 16, 3, 0, 0, roof);
            const Image img = draw_building(wall, tint, 9, 0, 0, T);
            const int Tw = S.px(72), Ht = S.px(96) + S.px(32), gy0 = S.px(96) + S.px(32) - S.px(24), top = gy0 - Ht, front = gy0 + Tw - Ht;  // the tower behind on the left
            long holes = 0;
            for (int y = top; y < front; ++y)
                for (int x = 0; x < Tw; ++x) holes += alpha(img.get(M + x, M + y)) != 255;
            int high = 1 << 20, at = -1;
            for (int x = -S.px(2); x < Tw + S.px(2); ++x)
                if (top_of(img, M, x) < high) high = top_of(img, M, x), at = x;
            CHECK(holes == 0, "%d: the top of a tower (%s) has %ld holes", T, roof ? "slate" : "battlements", holes);
            if (roof == 1) {
                CHECK(at >= Tw / 2 - 2 && at <= Tw / 2 + 1 && top - high >= Tw / 4 && top - high <= Tw, "%d: the point of a tower's roof is at column %d, %d rows above the top of %d",
                      T, at, top - high, Tw);
                double west = 0, east = 0;
                int n = 0;
                for (int y = top + Tw / 4; y < top + Tw / 2; ++y)
                    for (int x = 1; x < Tw / 4 - 2; ++x, ++n) west += luma(img.get(M + x, M + y)), east += luma(img.get(M + Tw - 1 - x, M + y));
                CHECK(n > 0 && west > east, "%d: the west face of a tower's roof is not lighter than the east (%.0f, %.0f)", T, west / std::max(n, 1), east / std::max(n, 1));
            }
        }
        // The crown of a hall's stack, seen from above: narrow at its back, as wide as the stack across its middle.
        {
            Building hall = make("hall", 7, 7, 5, 0, 0, 0, 0);
            hall.smoke = 0;
            const Image img = draw_building(hall, tint, 9, 0, 0, T);
            int hx = 0, hy = img.height;
            for (int y = 0; y < img.height && hy == img.height; ++y)
                for (int x = 0; x < img.width; ++x)
                    if (alpha(img.get(x, y)) == 255) {
                        hx = x, hy = y;
                        break;
                    }
            const int sw = S.px(18);
            const auto width = [&](int y) {
                int n = 0;
                for (int x = hx - sw; x <= hx + sw; ++x) n += x >= 0 && x < img.width && alpha(img.get(x, y)) == 255;
                return n;
            };
            int widest = 0;
            for (int y = hy; y <= hy + sw + S.px(4); ++y) widest = std::max(widest, width(y));
            CHECK(width(hy) <= sw / 2 + 1 && widest >= sw, "%d: the crown of a stack is %d wide at its back and %d at the most (the stack: %d)", T, width(hy), widest, sw);
        }
    }

    // The seed gives a house its gable to the front only where it has room; a map that asks for one where it has none
    // is refused, the reason naming the height it needs, which is enough, and one less is not.
    int facing = 0, cramped = 0;
    for (uint64_t seed = 1; seed <= 120; ++seed) {
        Building b = make("house", 3 + static_cast<int>(seed * 7 % 10), 4 + static_cast<int>(seed * 3 % 7), 0);
        const Building s = settled(b, seed);
        if (s.shape != 2) continue;
        ++facing;
        std::string why;
        cramped += !check_building(s, 80, 80, why);
    }
    CHECK(facing > 5 && cramped == 0, "%d houses with their gables to the front, %d of them without room for their roofs", facing, cramped);
    Building asked = make("house", 7, 4, 7, -1, -1, -1, 2);
    std::string why;
    const bool refused = !check_building(asked, 80, 80, why);
    const std::size_t at = why.find("needs ");
    CHECK(refused && at != std::string::npos, "a house 7 x 4 with its gable to the front is passed (%s)", why.c_str());
    if (at != std::string::npos) {
        const int need = std::atoi(why.c_str() + at + 6);
        Building enough = asked, less = asked;
        enough.h = need, less.h = need - 1;
        std::string e1, e2;
        CHECK(check_building(enough, 80, 80, e1) && !check_building(less, 80, 80, e2) && need > 4, "a gable to the front needs %d tiles of height, says the reason (%s)", need,
              e1.c_str());
        // left to the seed, the house the map asks for there has the storeys that fit
        for (uint64_t seed = 1; seed <= 10; ++seed) {
            Building b = make("house", 7, need, 0, -1, -1, -1, 2);
            CHECK(check_building(settled(b, seed), 80, 80, e2), "seed %d: a house with its gable to the front has no room: %s", static_cast<int>(seed), e2.c_str());
        }
    }
}
