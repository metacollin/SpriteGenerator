// Tile generator checks for the side view at 16 and 24 pixels (see
// test_tiles_sizes.cpp for the other grounds):
//  * the terrain, the wall behind it and the platforms, put together from
//    their tiles, are the maps drawn in one piece: on rolling country and on
//    the sample scenes, in both worlds and weathered
//  * what a material shows to the air keeps to the reach of the band of that
//    size: nothing further changes when a piece of the ground is taken away
//  * the side things shrink with the tiles, kind by kind
//  * the things scattered on the sample scenes stand on floors, hang from
//    ceilings and trail over edges, with free air before them
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

double hashed(uint64_t seed, int i, int j) {
    return FeatureRng(seed, salt("sizes_side_test")).fork(static_cast<uint64_t>(i + 64) * 4096 + static_cast<uint64_t>(j + 64)).uniform();
}

double rolling(uint64_t seed, double x, double y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const double tx = x - ix, ty = y - iy;
    const double a = hashed(seed, ix, iy), b = hashed(seed, ix + 1, iy), c = hashed(seed, ix, iy + 1), d = hashed(seed, ix + 1, iy + 1);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}

// A map of rolling country over all the grounds of a stack of n: in side
// view the lower grounds lie at the top, so it has air over hills, ledges
// and hollows (and the sky along the top), and the higher grounds in bands
// and pockets below; and a block of the highest ground (a ruin of brick, in
// the terrain) on a slope.
TileMap country(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const double v = 0.45 * rolling(seed, i / 2.2, j / 2.2) + 0.25 * rolling(seed + 77, i / 1.2 + 9, j / 1.2 + 5) + 0.3 * j / H;
            m.at(i, j) = static_cast<uint8_t>(j == 0 ? 0 : std::clamp(static_cast<int>((v - 0.12) / 0.75 * n), 0, n - 1));
        }
    for (int j = H / 2 - 2; j <= H / 2; ++j)
        for (int i = W - 3; i <= W - 2; ++i) m.at(i, j) = static_cast<uint8_t>(n - 1);
    return m;
}

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

struct Layer {
    const char* name;
    std::vector<Ground> (*grounds)();
};
const Layer kLayers[] = {{"wall", wall_grounds}, {"terrain", side_grounds}, {"platforms", platform_grounds}};

// The staging of the side view at T: six codes, as the tools use it.
Staging side_staging(int T) {
    Staging g = staging_for(T);
    g.codes = 6;
    return g;
}

bool listed(const char* list, std::string_view name) {
    const std::string_view all(list);
    std::size_t at = 0;
    while (at < all.size()) {
        std::size_t end = all.find(' ', at);
        if (end == std::string_view::npos) end = all.size();
        if (all.substr(at, end - at) == name) return true;
        at = end + 1;
    }
    return false;
}

}  // namespace

TEST_SUITE(sizes_side) {
    // ---- Seams: every layer of the side view, on country and on the two sample scenes, put together from tiles.
    for (const int T : {16, 24}) {
        const Staging g = side_staging(T);
        int k = 0;
        for (const Layer& layer : kLayers) {
            const std::vector<Ground> stack = layer.grounds();
            for (int world = 0; world < 2; ++world) {
                const uint64_t seed = 41 + static_cast<uint64_t>(T * 10 + k++);
                const int weather = 2 * world;
                TileMap m = country(9, 7, g, seed, static_cast<int>(stack.size()));
                fit_codes(m, stack, g);
                const std::set<int> used(m.ground.begin(), m.ground.end());
                CHECK(used.size() == stack.size(), "%s at %d: only %zu of %zu grounds in the map", layer.name, T, used.size(), stack.size());
                Tiler tiler(weathered(stack, weather), g, Tint{world, seed}, seed);
                Image first;
                for (int frame = 0; frame < tiler.frames(); ++frame) {
                    const Image whole = tiler.render(m, frame), tiles = tiler.assemble(m, frame);
                    CHECK(whole.width == 9 * T && whole.height == 7 * T, "%s at %d: the map is %d x %d pixels", layer.name, T, whole.width, whole.height);
                    const long diff = differing_pixels(whole, tiles);
                    CHECK(diff == 0, "%s at %d, world %d, frame %d: %ld pixels differ between the map and its tiles", layer.name, T, world, frame, diff);
                    if (frame == 0) first = whole;
                }
                // a tile made on its own is the tile of the map
                Tiler alone(weathered(stack, weather), g, Tint{world, seed}, seed);
                const Image& whole = first;
                const Image& one = alone.tile(tile_id(m, 4, 3));
                long diff = 0;
                for (int y = 0; y < T; ++y)
                    for (int x = 0; x < T; ++x) diff += one.get(x, y) != whole.get(4 * T + x, 3 * T + y);
                CHECK(one.width == T && one.height == T && diff == 0, "%s at %d: a tile made on its own differs from the map in %ld pixels", layer.name, T, diff);
            }
        }
        // (a seed of the scenes for each size: they are large)
        const uint64_t seed = T == 16 ? 1 : 2;
        for (int cave = 0; cave < 2; ++cave) {
            const SideMaps maps = cave ? cave_maps(seed, g) : side_maps(seed, g);
            const TileMap* all[3] = {&maps.wall, &maps.terrain, &maps.platform};
            for (int l = 0; l < 3; ++l) {
                const int world = (cave + l) % 2;
                Tiler tiler(weathered(kLayers[l].grounds(), 1 + cave), g, Tint{world, seed}, seed);
                const long diff = differing_pixels(tiler.render(*all[l]), tiler.assemble(*all[l]));
                CHECK(diff == 0, "%s seed %d at %d: the %s differ in %ld pixels between the map and its tiles", cave ? "cave" : "hill", static_cast<int>(seed), T,
                      kLayers[l].name, diff);
            }
        }
    }

    // ---- Reach: a slab of each material in the air, on a torus; then the same with a piece taken away. Further
    // from the piece than the band less the smoothing nothing of the ground may change, and nothing at all further
    // than the band (see side_faces for 32-pixel tiles).
    for (const int T : {16, 24}) {
        const Staging g = staging_for(T);
        const int base = g.band - g.smooth, crisp = g.band;
        const int N = 5 * T;
        const auto slab = [&](int x, int y) {
            return y >= N * 7 / 24 + (x / 12) % 3 && y < N * 17 / 24 - (x / 20) % 2 && (x < N * 5 / 8 || x >= N * 3 / 4 || y >= N * 5 / 12);
        };
        struct Piece {
            int x, y, w, h;
        };
        std::vector<Piece> pieces = {{N / 5, N * 7 / 24 - 2, 7, 7}, {N * 5 / 12, N * 2 / 3, 9, 9}, {N * 3 / 5, N / 2 - 4, 6, 10}, {N * 5 / 6, N / 2, 5, 5}, {0, N / 3, 4, N / 3}};
        FeatureRng r(73 + static_cast<uint64_t>(T), salt("sizes_side_faces"));
        for (int i = 0; i < 3; ++i) pieces.push_back({r.below(N), N / 5 + r.below(N / 2), 1 + r.below(T / 2), 1 + r.below(T / 2)});
        Grid cover(N, N), air(N, N);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                cover.at(x, y) = slab(x, y);
                air.at(x, y) = !slab(x, y);
            }
        for (const char* name : {"soil", "deep", "rock", "brick", "wall", "cavern", "platform"}) {
            const Material* mat = find_material(name);
            const bool built = std::string_view(name) == "brick" || std::string_view(name) == "wall";  // (only what is built weathers)
            for (int weather = 0; weather <= (built ? 2 : 0); weather += 2) {
                TorusLayout L(N, N, 71, T);
                Where before;
                before.cover = &cover;
                before.air = &air;
                before.weather = weather;
                const Canvas a = mat->draw(L, before);
                long changed_near = 0;
                for (const Piece& piece : pieces) {
                    const auto gap = [&](int v, int from, int len) {
                        int least = N;
                        for (int turn = -N; turn <= N; turn += N) least = std::min(least, std::max(std::max(from - (v + turn), v + turn - (from + len - 1)), 0));
                        return least;
                    };
                    Grid cover2 = cover, air2 = air;
                    for (int y = 0; y < N; ++y)
                        for (int x = 0; x < N; ++x)
                            if (gap(x, piece.x, piece.w) == 0 && gap(y, piece.y, piece.h) == 0) {
                                cover2.at(x, y) = 0;
                                air2.at(x, y) = 1;
                            }
                    TorusLayout L2(N, N, 71, T);
                    Where after = before;
                    after.cover = &cover2;
                    after.air = &air2;
                    const Canvas b = mat->draw(L2, after);
                    long ground = 0, standing = 0;
                    for (int y = 0; y < N; ++y)
                        for (int x = 0; x < N; ++x) {
                            const int d = std::max(gap(x, piece.x, piece.w), gap(y, piece.y, piece.h));
                            const std::size_t i = static_cast<std::size_t>(y) * N + x;
                            ground += d > base && !(a.base_at(i) == b.base_at(i));
                            standing += d > crisp && !(a.px[i] == b.px[i]);
                            changed_near += d > 0 && d <= base && !(a.px[i] == b.px[i]);
                        }
                    CHECK(ground == 0, "%s at %d: taking away %d x %d at %d, %d changes the ground in %ld pixels further than %d from it", name, T, piece.w, piece.h,
                          piece.x, piece.y, ground, base);
                    CHECK(standing == 0, "%s at %d: taking away %d x %d at %d, %d changes %ld pixels further than %d from it", name, T, piece.w, piece.h, piece.x,
                          piece.y, standing, crisp);
                }
                if (std::string_view(name) != "deep") CHECK(changed_near > 0, "%s at %d shows nothing to the air", name, T);
            }
        }
    }

    // ---- The things: as many at every size, each kind covering about (T / 32)^2 of what it covers at 32.
    {
        struct Measure {
            double area = 0;  // mean of the pictures' opaque pixels
            int count = 0;
        };
        const auto measure = [](const DetailSet& set, const std::string& kind) {
            Measure m;
            for (const Detail& d : set.details()) {
                if (d.kind != kind) continue;
                int on = 0;
                for (std::size_t i = 3; i < d.image.rgba.size(); i += 4) on += d.image.rgba[i] == 255;
                m.area += on;
                ++m.count;
            }
            if (m.count) m.area /= m.count;
            return m;
        };
        for (int world = 0; world < 2; ++world) {
            const DetailSet big(View::side, Tint{world, 7}, 7, 32);
            for (const int T : {16, 24}) {
                const DetailSet set(View::side, Tint{world, 7}, 7, T);
                CHECK(set.tile() == T && set.details().size() == big.details().size(), "%d: %zu side things, %zu at 32", T, set.details().size(), big.details().size());
                const double want = (T / 32.0) * (T / 32.0);
                for (const std::string& kind : big.kinds()) {
                    const Measure small = measure(set, kind), large = measure(big, kind);
                    CHECK(small.count == large.count && small.count > 0, "%d: %d of %s, %d at 32", T, small.count, kind.c_str(), large.count);
                    const double ratio = small.area / std::max(1.0, large.area);
                    CHECK(ratio > want * 0.45 && ratio < want * 1.9, "%d, world %d: a %s covers %.2f of what it covers at 32 (about %.2f wanted)", T, world, kind.c_str(), ratio,
                          want);
                }
                // what stands has its foot near the bottom of its picture, what hangs or trails near the top
                long misplaced = 0, roomless = 0;
                for (const Detail& d : set.details()) {
                    misplaced += d.hold == Hold::stands ? d.image.height - 1 - d.foot_y > 4 : d.foot_y > 5;
                    roomless += d.radius < 1 || d.radius > 24;
                }
                CHECK(misplaced == 0 && roomless == 0, "%d: %ld things have their foot at the wrong end, %ld take no room or too much", T, misplaced, roomless);
            }
        }
    }

    // ---- The things on the sample scenes at 16 and 24: on the map, on their ground, rooted where they are held,
    // with free air before them; dripstone in the cave. (The hill and the cave under four seeds, in the two worlds;
    // and the cave in the ashlands, where the trees are dead ones: the two worlds have few of those.)
    {
        struct Rule {
            const char* kind;
            const char* on;  // the materials it grows from
            bool sky;        // it grows under the open sky alone
        };
        const std::vector<Rule> rules = {{"tuft", "soil", false},         {"flowers", "soil", false},  {"toadstools", "soil deep rock", false},
                                         {"stone", "soil deep", false},   {"vine", "soil deep", false}, {"roots", "soil deep", false},
                                         {"hanging moss", "rock brick", false}, {"creeper", "soil", false}, {"stalactite", "rock", false},
                                         {"stalagmite", "rock", false},  {"tree", "soil", true},       {"pine", "soil", true},
                                         {"bare tree", "soil deep", true}, {"bush", "soil", false}};
        const std::vector<Ground> stack = side_grounds();
        struct Scene {
            uint64_t seed;
            int cave;
            int biome;
        };
        std::vector<Scene> scenes;
        for (uint64_t seed = 1; seed <= 4; ++seed)
            for (int cave = 0; cave < 2; ++cave) scenes.push_back({seed, cave, static_cast<int>(seed % 2)});
        scenes.push_back({1, 1, find_biome("ashlands")});
        CHECK(scenes.back().biome >= 0, "there are no ashlands");
        for (const int T : {16, 24}) {
            const Staging g = side_staging(T);
            const int sky = 192 * T / 32;  // how far up a tree looks for open sky
            std::set<std::string> seen;
            for (const Scene& scene : scenes) {
                const uint64_t seed = scene.seed;
                const int cave = scene.cave;
                const Tint tint{std::max(0, scene.biome), seed};
                const SideMaps maps = cave ? cave_maps(seed, g) : side_maps(seed, g);
                Tiler tiler(stack, g, tint, seed);
                const Grid grounds = tiler.grounds(maps.terrain);
                const DetailSet set(View::side, tint, seed, T);
                const std::vector<Placed> placed = set.scatter(grounds, stack, seed);
                const auto at = [&](int x, int y) -> const Ground* { return grounds.inside(x, y) ? &stack[grounds.v[static_cast<std::size_t>(y) * grounds.w + x]] : nullptr; };
                const auto air = [&](int x, int y) { return at(x, y) && at(x, y)->air; };
                const auto solid = [&](int x, int y) { return at(x, y) && !at(x, y)->air; };
                const auto material = [&](int x, int y) -> std::string_view { return solid(x, y) ? at(x, y)->material->name : ""; };
                long outside = 0, footing = 0, off_ground = 0, undressed = 0, blocked = 0, roofed = 0, stalactites = 0;
                for (const Placed& p : placed) {
                    if (p.detail < 0 || p.detail >= static_cast<int>(set.details().size()) || !grounds.inside(p.x, p.y)) {
                        ++outside;
                        continue;
                    }
                    const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
                    seen.insert(d.kind);
                    stalactites += d.kind == "stalactite";
                    const Rule* rule = nullptr;
                    for (const Rule& r : rules)
                        if (d.kind == r.kind) rule = &r;
                    if (!rule) {
                        ++off_ground;
                        continue;
                    }
                    const int below = d.image.height - 2 - d.foot_y;  // rows of what is drawn below the foot
                    if (d.hold == Hold::stands) {
                        footing += !(solid(p.x, p.y) && air(p.x, p.y - 1));
                        off_ground += !listed(rule->on, material(p.x, p.y));
                        undressed += !(d.suits & (material(p.x, p.y) == "soil" ? kOnGrass : kOnBare));
                        for (int k = 4; k <= d.foot_y - 1; ++k) blocked += !air(p.x, p.y - k);
                        bool roof = false;
                        for (int k = 4; rule->sky && k <= sky && p.y - k >= 0; ++k) roof = roof || !air(p.x, p.y - k);
                        roofed += roof;
                    } else if (d.hold == Hold::hangs) {
                        footing += !(solid(p.x, p.y) && air(p.x, p.y + 1));
                        off_ground += !listed(rule->on, material(p.x, p.y));
                        for (int k = 5; k <= below; ++k) blocked += !air(p.x, p.y + k);
                    } else {
                        const bool left = solid(p.x - 1, p.y) && air(p.x - 1, p.y - 1), right = solid(p.x + 1, p.y) && air(p.x + 1, p.y - 1);
                        footing += !(air(p.x, p.y) && (left || right));
                        off_ground += !((left && listed(rule->on, material(p.x - 1, p.y))) || (right && listed(rule->on, material(p.x + 1, p.y))));
                        for (int k = 0; k <= below; ++k) blocked += !air(p.x, p.y + k);
                    }
                }
                const char* what = cave ? "cave" : "hill";
                CHECK(placed.size() >= 10, "%s seed %d at %d: %zu things", what, static_cast<int>(seed), T, placed.size());
                CHECK(outside == 0, "%s seed %d at %d: %ld things are put outside the map", what, static_cast<int>(seed), T, outside);
                CHECK(footing == 0, "%s seed %d at %d: %ld things neither stand on a floor, hang from a ceiling nor trail over an edge", what, static_cast<int>(seed), T,
                      footing);
                CHECK(off_ground == 0, "%s seed %d at %d: %ld things grow from ground that is not theirs", what, static_cast<int>(seed), T, off_ground);
                CHECK(undressed == 0, "%s seed %d at %d: %ld things are not drawn for the ground they stand on", what, static_cast<int>(seed), T, undressed);
                CHECK(blocked == 0, "%s seed %d at %d: the ground is in the way of things at %ld pixels", what, static_cast<int>(seed), T, blocked);
                CHECK(roofed == 0, "%s seed %d at %d: %ld trees stand under a roof", what, static_cast<int>(seed), T, roofed);
                if (cave) CHECK(stalactites >= 2, "cave seed %d at %d: %ld stalactites", static_cast<int>(seed), T, stalactites);
            }
            for (const Rule& r : rules) CHECK(seen.count(r.kind) == 1, "at %d: no %s on any of the sample scenes", T, r.kind);
        }
    }
}
