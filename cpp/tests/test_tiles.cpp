// Tile generator checks:
//  * seams: a map assembled from tiles equals the same map rendered whole
//  * determinism: a tile depends only on its key and the seed
//  * fills: tones stay on the palette, few isolated pixels
#include <algorithm>
#include <cstring>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.rgba.size() != b.rgba.size()) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

TileSet make_set(int seed, bool side, const std::vector<LayerDef>& stack) {
    TileSet ts;
    ts.c.seed = static_cast<uint64_t>(seed);
    ts.c.biome = seed - 1;
    ts.c.side = side;
    ts.pal = make_palette(ts.c);
    ts.stack = stack;
    return ts;
}

// every corner sample draws a layer at random; odd maps copy neighbours so that larger areas occur too
Scene random_map(int layers, uint64_t key, bool runs) {
    Scene sc;
    sc.W = 20;
    sc.H = 12;
    sc.s.assign(static_cast<std::size_t>(sc.W + 1) * (sc.H + 1), 0);
    FeatureRng r(key, salt("random_map"));
    for (int j = 0; j <= sc.H; ++j)
        for (int i = 0; i <= sc.W; ++i) {
            int v = r.below(layers);
            if (runs && (i > 0 || j > 0)) {
                const int pick = r.below(10);
                if (pick < 4 && i > 0) v = sc.get(i - 1, j);
                else if (pick < 8 && j > 0) v = sc.get(i, j - 1);
            }
            sc.at(i, j) = static_cast<uint8_t>(v);
        }
    return sc;
}

}  // namespace

TEST_SUITE(tiles_seams) {
    for (int seed = 1; seed <= 2; ++seed) {
        // the sample scenes
        TileSet top = make_set(seed, false, top_stack());
        const Scene ts = top_scene(top.c.seed);
        for (int frame = 0; frame < 2; ++frame)
            CHECK(differing_pixels(assemble(top, ts, frame), render_whole(top, ts, frame)) == 0, "top scene seed %d frame %d",
                  seed, frame);
        const SideScene ss = side_scene(static_cast<uint64_t>(seed));
        TileSet main = make_set(seed, true, side_stack()), bg = make_set(seed, true, bg_stack()),
                plat = make_set(seed, true, plat_stack());
        CHECK(differing_pixels(assemble(main, ss.main, 0), render_whole(main, ss.main, 0)) == 0, "side terrain seed %d", seed);
        CHECK(differing_pixels(assemble(bg, ss.bg, 0), render_whole(bg, ss.bg, 0)) == 0, "side wall seed %d", seed);
        CHECK(differing_pixels(assemble(plat, ss.plat, 0), render_whole(plat, ss.plat, 0)) == 0, "side platforms seed %d", seed);
        // random maps
        struct Job {
            std::vector<LayerDef> stack;
            bool side;
            int frames;
        };
        const Job jobs[4] = {{top_stack(), false, 2}, {side_stack(), true, 1}, {plat_stack(), true, 1}, {bg_stack(), true, 1}};
        for (int jb = 0; jb < 4; ++jb) {
            TileSet set = make_set(seed, jobs[jb].side, jobs[jb].stack);
            for (int m = 0; m < 6; ++m) {
                const Scene sc = random_map(static_cast<int>(set.stack.size()), static_cast<uint64_t>(seed * 1000 + jb * 100 + m),
                                            m % 2 == 1);
                for (int frame = 0; frame < jobs[jb].frames; ++frame)
                    CHECK(differing_pixels(assemble(set, sc, frame), render_whole(set, sc, frame)) == 0,
                          "random map: seed %d stack %d map %d frame %d", seed, jb, m, frame);
            }
        }
    }
}

TEST_SUITE(tiles_determinism) {
    TileKey key;
    key.c[0] = 3;
    key.c[1] = 2;
    key.c[2] = 0;
    key.c[3] = 1;
    key.variant = 2;
    TileSet a = make_set(1, false, top_stack()), b = make_set(1, false, top_stack()), other = make_set(2, false, top_stack());
    // a tile does not depend on what was generated before it
    TileKey warm;
    warm.c[0] = warm.c[1] = warm.c[2] = warm.c[3] = 4;
    (void)b.tile(warm);
    const uint64_t ha = image_hash(a.tile(key).img), hb = image_hash(b.tile(key).img);
    CHECK(ha == hb, "the same key gave different tiles");
    CHECK(ha != image_hash(other.tile(key).img), "a different seed gave the same tile");
    key.variant = 3;
    CHECK(ha != image_hash(a.tile(key).img), "variants 2 and 3 are identical");
}

TEST_SUITE(tiles_fills) {
    for (int seed = 1; seed <= 2; ++seed)
        for (int T : {16, 32}) {
            Ctx c;
            c.T = T;
            c.S = T / 16;
            c.band = 2 * c.S;
            c.seed = static_cast<uint64_t>(seed);
            c.biome = seed - 1;
            const Palette pal = make_palette(c);
            for (int m = 0; m < kMatCount; ++m) {
                if (m == kAir) continue;
                Fill first;
                for (int v = 0; v < kVariants; ++v) {
                    const Fill f = kFillFn[m](c, v, 0);
                    CHECK(f.T == T, "%s: fill size", mat_name(m));
                    bool on_ramp = true;
                    for (uint8_t s : f.s) on_ramp = on_ramp && s < pal.ramp[m].size();
                    CHECK(on_ramp, "%s variant %d: a tone outside the ramp", mat_name(m), v);
                    CHECK(orphan_share(f) < 0.04, "%s variant %d: %.1f%% isolated pixels", mat_name(m), v, 100 * orphan_share(f));
                    // the outermost pixels are the same in every variant: detail elements keep clear of them
                    if (v == 0) first = f;
                    bool same_frame = true;
                    for (int y = 0; y < T; ++y)
                        for (int x = 0; x < T; ++x)
                            if (std::min(std::min(x, T - 1 - x), std::min(y, T - 1 - y)) < c.fband)
                                same_frame = same_frame && f.get(x, y) == first.get(x, y);
                    CHECK(same_frame, "%s variant %d: outer frame differs from variant 0", mat_name(m), v);
                }
            }
        }
}
