// Tile generator checks for the size of the tiles (16, 24 or 32 pixels):
//  * sizes_staging: the staging and the scale of each size; lengths tuned for
//    32-pixel tiles are the same numbers at 32
//  * sizes_seams: at every size a map put together from its tiles is the map
//    drawn in one piece, in every frame, for every stack drawn at that size
//  * sizes_phases: water and lava are in step from tile to tile at every size
//  * sizes_things: the things of the detail layer shrink with the tiles, are
//    scattered as thickly to a tile, and are not smoothed at 16
//  * sizes_maps: a map says how large its tiles are; it reads back from text,
//    bakes to tiles of that size, and the baked map is the map drawn whole
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

double hashed(uint64_t seed, int i, int j) {
    return FeatureRng(seed, salt("sizes_test")).fork(static_cast<uint64_t>(i + 64) * 4096 + static_cast<uint64_t>(j + 64)).uniform();
}

double rolling(uint64_t seed, double x, double y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const double tx = x - ix, ty = y - iy;
    const double a = hashed(seed, ix, iy), b = hashed(seed, ix + 1, iy), c = hashed(seed, ix, iy + 1), d = hashed(seed, ix + 1, iy + 1);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}

// A map of rolling country over all the grounds of a stack of n.
TileMap country(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const double v = 0.6 * rolling(seed, i / 2.2, j / 2.2) + 0.4 * rolling(seed + 77, i / 1.2 + 9, j / 1.2 + 5);
            m.at(i, j) = static_cast<uint8_t>(std::clamp(static_cast<int>((v - 0.15) / 0.7 * n), 0, n - 1));
        }
    return m;
}

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

struct Stack {
    const char* name;
    std::vector<Ground> (*grounds)();
};

// The stacks that are drawn at every size.
const Stack kStacks[] = {
    {"top", top_grounds},
    {"raised", raised_grounds},
    {"woods", woods_grounds},
    {"badlands", badlands_grounds},
    {"village", village_grounds},
    {"town", town_grounds},
    {"winter", winter_grounds},
    {"works", works_grounds},
    {"station", station_grounds},
};

}  // namespace

TEST_SUITE(sizes_staging) {
    CHECK(tile_sizes() == std::vector<int>({16, 24, 32}), "the sizes are 16, 24 and 32");
    for (int T = 8; T <= 64; ++T) CHECK(is_tile_size(T) == (T == 16 || T == 24 || T == 32), "is %d a size?", T);
    const Staging old;
    const Staging g32 = staging_for(32);
    CHECK(g32.T == old.T && g32.band == old.band && g32.smooth == old.smooth && g32.codes == old.codes && g32.variants == old.variants,
          "32-pixel tiles are staged as they always were");
    for (const int T : tile_sizes()) {
        const Staging g = staging_for(T);
        CHECK(g.T == T && g.band * 4 == T, "%d: a band of a quarter of a tile (%d)", T, g.band);
        CHECK(g.band - g.smooth >= 4, "%d: rules may read %d pixels far", T, g.band - g.smooth);
        CHECK(g.smooth == (T == 16 ? 0 : (T == 24 ? 2 : 3)), "%d: smoothing reach %d", T, g.smooth);
    }
    // lengths tuned for 32-pixel tiles are the same numbers there
    const Scale s32{32}, s24{24}, s16{16};
    for (int v = 0; v <= 300; ++v) {
        CHECK(s32.px(v, 0) == v, "px(%d) at 32", v);
        CHECK(s32.d(v * 0.1) == v * 0.1, "d(%g) at 32", v * 0.1);
        CHECK(s32.sparse(v * 0.1) == v * 0.1, "sparse(%g) at 32", v * 0.1);
    }
    CHECK(s16.px(10) == 5 && s24.px(10) == 8 && s16.px(1) == 1 && s16.px(1, 0) == 1 && s16.px(0, 0) == 0, "px scales and rounds");
    CHECK(s16.pick(1, 2, 3) == 1 && s24.pick(1, 2, 3) == 2 && s32.pick(1, 2, 3) == 3, "pick chooses by size");
    CHECK(s16.small() && !s24.small() && !s32.small(), "16-pixel tiles are small");
    CHECK(s16.sparse(6.0) > s16.d(6.0) && s16.sparse(6.0) < 6.0, "small things shrink less than the tile");
    // layouts know the size of their tiles
    StagedSource source(staging_for(16), 3);
    const StagedLayout L(source, 1, hashed_codes(2, 2, false, staging_for(16), 3));
    CHECK(L.tile() == 16 && L.w() == 2 * 16 + 2 * 4, "a staged layout of 16-pixel tiles: %d, %d wide", L.tile(), L.w());
    CHECK(TorusLayout(24, 24, 1, 24).tile() == 24 && TorusLayout(32, 32, 1).tile() == 32, "torus layouts");
}

TEST_SUITE(sizes_seams) {
    for (const int T : {16, 24}) {
        const Staging g = staging_for(T);
        int k = 0;
        for (const Stack& st : kStacks) {
            const std::vector<Ground> stack = st.grounds();
            for (int weather = 0; weather <= 2; weather += 2) {
                const uint64_t seed = 31 + static_cast<uint64_t>(T * 10 + k++);
                TileMap m = country(8, 6, g, seed, static_cast<int>(stack.size()));
                fit_codes(m, stack, g);
                std::set<int> used(m.ground.begin(), m.ground.end());
                CHECK(used.size() + 2 >= stack.size(), "%s at %d: only %zu of %zu grounds in the map", st.name, T, used.size(), stack.size());
                Tiler tiler(weathered(stack, weather), g, Tint{static_cast<int>(seed % 9), seed}, seed);
                for (int f = 0; f < std::min(tiler.frames(), 3); ++f) {
                    const int frame = f * 3;
                    const Image whole = tiler.render(m, frame), tiles = tiler.assemble(m, frame);
                    CHECK(whole.width == 8 * T && whole.height == 6 * T, "%s at %d: the map is %d x %d pixels", st.name, T, whole.width, whole.height);
                    const long diff = differing_pixels(whole, tiles);
                    CHECK(diff == 0, "%s at %d, weather %d, frame %d: %ld pixels differ between the map and its tiles", st.name, T, weather, frame, diff);
                }
            }
        }
    }
}

TEST_SUITE(sizes_phases) {
    for (const int T : tile_sizes()) {
        long wrong = 0;
        for (int f = 0; f < kWaterFrames; ++f)
            for (int y = -T; y < T; ++y)
                for (int x = -T; x < T; ++x) {
                    const int p = water_phase(x, y, f, T);
                    wrong += water_phase(x + T, y, f, T) != p || water_phase(x, y + T / 2, f, T) != p;
                    wrong += water_phase(x, y, f + 1, T) != (p + 1) % kWaterFrames;
                    const int q = lava_phase(x, y, f, T);
                    wrong += lava_phase(x + T, y, f, T) != q || lava_phase(x, y + T, f, T) != q;
                }
        CHECK(wrong == 0, "%d: water and lava out of step from tile to tile in %ld places", T, wrong);
    }
    // 32-pixel tiles as before
    long changed = 0;
    for (int y = -40; y < 40; ++y)
        for (int x = -40; x < 40; ++x) changed += water_phase(x, y, 3) != water_phase(x, y, 3, 32) || lava_phase(x, y, 5) != lava_phase(x, y, 5, 32);
    CHECK(changed == 0, "the phases of 32-pixel tiles moved in %ld places", changed);
}

TEST_SUITE(sizes_things) {
    // How large the things are, kind by kind, at each size; and how many to a tile.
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
    // (in the classic style: the counts below are those it was tuned with; the styles are checked at every size in test_tiles_style.cpp)
    const DetailSet big(View::top, Tint{0, 5, 0}, 5, 32);
    CHECK(big.tile() == 32 && DetailSet(View::top, Tint{0, 5, 0}, 5).tile() == 32, "detail sets are for 32-pixel tiles unless told");
    for (const int T : {16, 24}) {
        const DetailSet set(View::top, Tint{0, 5, 0}, 5, T);
        CHECK(set.tile() == T, "the set knows its size");
        CHECK(set.details().size() == big.details().size(), "%d: %zu things, %zu at 32", T, set.details().size(), big.details().size());
        const double want = (T / 32.0) * (T / 32.0);
        for (const char* kind : {"boulder", "stone", "tall grass", "flowers", "tree", "pine", "bare tree", "bush", "reeds", "puddle"}) {
            const Measure small = measure(set, kind), large = measure(big, kind);
            CHECK(small.count == large.count && small.count > 0, "%d: %d of %s, %d at 32", T, small.count, kind, large.count);
            const double ratio = small.area / std::max(1.0, large.area);
            CHECK(ratio > want * 0.45 && ratio < want * 1.9, "%d: a %s covers %.2f of what it covers at 32 (about %.2f wanted)", T, kind, ratio, want);
        }
        // as many to a tile: the same country at both sizes
        const Staging g = staging_for(T), g32 = staging_for(32);
        const std::vector<Ground> stack = woods_grounds();
        TileMap m = country(10, 8, g, 77, static_cast<int>(stack.size())), m32 = country(10, 8, g32, 77, static_cast<int>(stack.size()));
        Tiler tiler(stack, g, Tint{0, 77, 0}, 77), tiler32(stack, g32, Tint{0, 77, 0}, 77);
        const std::vector<Placed> placed = set.scatter(tiler.grounds(m), stack, 77), placed32 = big.scatter(tiler32.grounds(m32), stack, 77);
        CHECK(placed.size() * 10 >= placed32.size() * 7 && placed.size() * 7 <= placed32.size() * 10, "%d: %zu things on the map, %zu at 32", T, placed.size(),
              placed32.size());
        int outside = 0;
        for (const Placed& p : placed) outside += p.x < 0 || p.y < 0 || p.x >= 10 * T || p.y >= 8 * T;
        CHECK(outside == 0, "%d: %d things stand off the map", T, outside);
    }
    // Nothing is smoothed at 16, as the tiles there are not: a thing has no alphas but clear, opaque and those of its
    // shadow; at 24 and 32 its outline takes alphas in between.
    for (const View view : {View::top, View::side}) {
        const int sizes[3] = {16, 24, 32};
        long between[3] = {0, 0, 0};
        for (int t = 0; t < 3; ++t) {
            const DetailSet set(view, Tint{0, 5}, 5, sizes[t]);
            for (const Detail& d : set.details())
                for (std::size_t i = 3; i < d.image.rgba.size(); i += 4) {
                    const int a = d.image.rgba[i];
                    between[t] += a != 0 && a != 46 && a != 92 && a != 255;
                }
        }
        CHECK(between[0] == 0 && between[1] > 0 && between[2] > 0, "%s: pixels of things with alphas in between: %ld at 16, %ld at 24, %ld at 32",
              view == View::top ? "top-down" : "side view", between[0], between[1], between[2]);
    }
}

TEST_SUITE(sizes_maps) {
    // a map without the line is of 32-pixel tiles, and is written without it
    MapSpec coast;
    CHECK(sample_map("coast", 3, coast) && coast.tile == 32, "the sample maps are of 32-pixel tiles");
    CHECK(write_map(coast).find("\ntile ") == std::string::npos, "a map of 32-pixel tiles is written as before");
    std::string why;
    for (const int T : {16, 24}) {
        MapSpec spec = coast;
        spec.tile = T;
        const std::string text = write_map(spec);
        CHECK(text.find("\ntile " + std::to_string(T) + "\n") != std::string::npos, "%d: the map says so", T);
        MapSpec back;
        CHECK(read_map(text, back, why) && back.tile == T && write_map(back) == text, "%d: the map reads back: %s", T, why.c_str());
        CHECK(check_map(spec, why), "%d: a good map: %s", T, why.c_str());
        CHECK(staging_of(spec).T == T && staging_of(spec).band == T / 4, "%d: its staging", T);
        // baked, and put together again from its sheet and its table, it is the map drawn whole
        spec.W = 10;
        spec.H = 7;
        MapSpec small;
        CHECK(sample_map("village", 5, small), "the village");
        small.tile = T;
        const Baked b = bake(small);
        CHECK(b.T == T, "%d: the baked map has tiles of %d", T, b.T);
        for (const int f : {0, 3}) {
            const Image whole = render_map(small, f), put = b.picture(f);
            CHECK(whole.width == small.W * T && whole.height == small.H * T, "%d: the picture is %d x %d", T, whole.width, whole.height);
            CHECK(differing_pixels(whole, put) == 0, "%d, frame %d: the baked map differs from the map in %ld pixels", T, f, differing_pixels(whole, put));
        }
    }
    // other sizes are refused, as a line and as a setting
    MapSpec bad;
    CHECK(!read_map("view top\ntile 20\nlayer top\n44\n44\n", bad, why) && why.find("16, 24 or 32") != std::string::npos, "tile 20 is refused: %s", why.c_str());
    MapSpec odd = coast;
    odd.tile = 48;
    CHECK(!check_map(odd, why) && why.find("16, 24 or 32") != std::string::npos, "a setting of 48 is refused: %s", why.c_str());
}
