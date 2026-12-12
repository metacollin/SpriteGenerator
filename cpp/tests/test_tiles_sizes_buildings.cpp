// Tile generator checks for buildings drawn for tiles of 16 and 24 pixels (sizes_buildings). For every kind, with
// several seeds and choices, at either size:
//  * the picture is the rectangle with building_reach(T) pixels around it, drawn the same way twice; nothing is
//    drawn to the left of the rectangle, or further below it or to its right than its step and its shadow reach
//  * the openings are in pixels of that size: the door first, standing on the foot of the front in its middle, all
//    of them inside the rectangle and apart, the front its own mirror image, each where it is at 32, scaled
//  * a building covers about (T / 32)^2 of what it covers at 32, and every design is drawn differently
//  * it stands on the same tiles at every size; the boxes the detail layer keeps out of are in pixels of the size
//  * a town wall is refused and passed alike at every size, and the height its refusal names is enough
//  * smoke comes round in eight frames and stays above the roof; old roofs grow moss, frost lays snow, dusk lights
//    the windows
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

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
                out.push_back(make("house", 3 + k % 5, 4 + storeys + k % 4, 100 + static_cast<uint64_t>(k), storeys, wall, roof, shape));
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
            // no further than the step and the shadow
            const int eaves = b.kind == "rampart" ? S.px(2) : 0;
            long stray = 0;
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x)
                    if (x < M - eaves || y >= M + H + S.px(10) || x >= M + W + S.px(16)) stray += alpha(img.get(x, y)) != 0;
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
            CHECK(door.y1 == oy + H && door.x0 + door.x1 == 2 * ox + W && door.x1 - door.x0 >= T / 2 && door.y1 - door.y0 >= T, "%d: %s: the door is at %d..%d, %d..%d", T,
                  name.c_str(), door.x0 - ox, door.x1 - ox, door.y0 - oy, door.y1 - oy);
            const bool house = b.kind == "house", front = b.kind != "rampart";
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
}
