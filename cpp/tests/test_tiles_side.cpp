// Tile generator checks for the side view:
//  * side_seams: the maps of the three layers, put together from tiles, are the maps drawn in one piece, alpha included
//  * side_alpha: the air is clear, the ground opaque, only its outline lies in between; layers are mixed by their alpha
//  * side_faces: what a material shows to the air depends on the air nearby alone
//  * side_fit: level ground comes out level, and no two corners side by side alike
//  * side_nooks: where a floor meets a wall it is darker than in the open
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

// A map with the grounds 0 to n - 1 in blocks of two by two corners: air at
// the top left, and from block to block the next ground or the one after it.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("side_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const int bi = (i + 1) / 2, bj = j / 2;
            const int skip = bi + bj == 0 ? 0 : static_cast<int>(r.fork(static_cast<uint64_t>(bi) * 64 + static_cast<uint64_t>(bj)).below(2));
            m.at(i, j) = static_cast<uint8_t>((bi + 2 * bj + skip) % n);
        }
    return m;
}

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

int alpha(const Image& img, int x, int y) { return static_cast<int>(img.get(x, y) >> 24); }

}  // namespace

TEST_SUITE(side_seams) {
    struct Case {
        int layer;  // 0 wall, 1 terrain, 2 platform
        int W, H, codes;
        uint64_t seed;
        bool fit;
        int biome;
    };
    const Case cases[] = {{1, 5, 4, 6, 51, true, 0}, {1, 4, 3, 4, 52, false, 1}, {1, 4, 4, 1, 53, true, 0}, {1, 3, 3, 2, 54, true, 1},
                          {0, 4, 3, 6, 55, true, 0}, {2, 5, 3, 6, 56, true, 1},  {2, 4, 3, 1, 57, true, 0}};
    for (const Case& c : cases) {
        Staging g;
        g.codes = c.codes;
        const std::vector<Ground> stack = c.layer == 0 ? wall_grounds() : (c.layer == 1 ? side_grounds() : platform_grounds());
        TileMap m = patchwork(c.W, c.H, g, c.seed, static_cast<int>(stack.size()));
        if (c.fit) fit_codes(m, stack, g);
        const std::set<int> used(m.ground.begin(), m.ground.end());
        CHECK(used.count(0) == 1 && used.size() >= std::min<std::size_t>(stack.size(), 4), "seed %d: %zu grounds in the map", static_cast<int>(c.seed),
              used.size());
        Tiler tiler(stack, g, Tint{c.biome, c.seed}, c.seed);
        const Image whole = tiler.render(m);
        const Image tiles = tiler.assemble(m);
        CHECK(whole.width == c.W * g.T && whole.height == c.H * g.T, "the map is %d x %d pixels", whole.width, whole.height);
        CHECK(differing_pixels(whole, tiles) == 0, "layer %d, %d codes, seed %d: %ld pixels differ between the map and its tiles", c.layer, c.codes,
              static_cast<int>(c.seed), differing_pixels(whole, tiles));
        // a tile made on its own is the tile of the map
        Tiler alone(stack, g, Tint{c.biome, c.seed}, c.seed);
        const Image& one = alone.tile(tile_id(m, c.W / 2, c.H / 2));
        long diff = 0;
        for (int y = 0; y < g.T; ++y)
            for (int x = 0; x < g.T; ++x) diff += one.get(x, y) != whole.get((c.W / 2) * g.T + x, (c.H / 2) * g.T + y);
        CHECK(diff == 0, "layer %d, %d codes: a tile made on its own differs from the map in %ld pixels", c.layer, c.codes, diff);
        // Another world has other colours and the same outlines, all but:
        // which steps are smoothed depends a little on the colours.
        if (c.layer == 1 && c.codes == 6) {
            Tiler other(stack, g, Tint{1 - c.biome, c.seed}, c.seed);
            const Image there = other.render(m);
            long outline = 0, colour = 0;
            for (int y = 0; y < whole.height; ++y)
                for (int x = 0; x < whole.width; ++x) {
                    outline += alpha(whole, x, y) != alpha(there, x, y);
                    colour += whole.get(x, y) != there.get(x, y);
                }
            CHECK(outline * 1000 < whole.width * whole.height && colour > whole.width * whole.height / 4, "two worlds: %ld pixels differ in alpha, %ld in colour",
                  outline, colour);
        }
    }
    // The sample scenes: three maps of one size each. The ruin has the brick
    // wall behind it and every ground of the terrain; the cave has the rock at
    // its back, and no brick.
    {
        Staging g;
        const SideMaps scenes[2] = {side_maps(3, g), cave_maps(3, g)};
        const std::set<int> expect[2][3] = {{{0, 1}, {0, 1, 2, 3, 4}, {0, 1}}, {{0, 2}, {0, 1, 2, 3}, {0, 1}}};
        CHECK(wall_grounds().size() == 3 && side_grounds().size() == 5 && platform_grounds().size() == 2, "the stacks of the side view have other sizes");
        for (int n = 0; n < 2; ++n) {
            const SideMaps& maps = scenes[n];
            const TileMap* all[3] = {&maps.wall, &maps.terrain, &maps.platform};
            for (int k = 0; k < 3; ++k) {
                const TileMap& m = *all[k];
                CHECK(m.W == maps.terrain.W && m.H == maps.terrain.H && m.ground.size() == static_cast<std::size_t>(m.W + 1) * (m.H + 1), "scene %d, layer %d has the wrong size", n,
                      k);
                const std::set<int> used(m.ground.begin(), m.ground.end());
                CHECK(used == expect[n][k], "scene %d, layer %d uses %zu grounds, the highest %d", n, k, used.size(), *used.rbegin());
            }
        }
    }
}

TEST_SUITE(side_alpha) {
    Staging g;
    g.codes = 6;
    const uint64_t seed = 61;
    const std::vector<Ground> stack = side_grounds();
    TileMap m = patchwork(6, 5, g, seed, static_cast<int>(stack.size()));
    fit_codes(m, stack, g);
    Tiler tiler(stack, g, Tint{0, seed}, seed);
    const Image img = tiler.render(m);
    const Grid gr = tiler.grounds(m);
    const int w = img.width, h = img.height;
    long air = 0, land = 0, land_clear = 0, tinted = 0, partial = 0, lonely = 0, standing = 0, far = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int a = alpha(img, x, y);
            if (gr.get(x, y) != 0) {
                ++land;
                land_clear += a != 255;
                continue;
            }
            ++air;
            tinted += a == 0 && img.get(x, y) != 0;
            // how far the nearest pixel of ground is, up to 9 pixels (in steps of the king)
            int reach = 9;
            for (int dy = -8; dy <= 8; ++dy)
                for (int dx = -8; dx <= 8; ++dx) {
                    const int px = x + dx, py = y + dy;
                    if (px < 0 || py < 0 || px >= w || py >= h) continue;
                    if (gr.get(px, py) != 0) reach = std::min(reach, std::max(std::abs(dx), std::abs(dy)));
                }
            // at the map's edge the ground beyond it is not known here
            const bool inside = x >= 8 && y >= 8 && x < w - 8 && y < h - 8;
            if (a != 0 && a != 255) {
                ++partial;
                bool beside = false;  // something opaque next to it
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int px = x + dx, py = y + dy;
                        beside = beside || (px >= 0 && py >= 0 && px < w && py < h && alpha(img, px, py) == 255);
                    }
                lonely += !beside;
            }
            if (a == 255) ++standing;  // a blade of grass, a flower, a root
            if (inside && a != 0 && reach > 8) ++far;
        }
    CHECK(air > w * h / 10 && land > w * h / 3, "the map has %ld pixels of air and %ld of ground", air, land);
    CHECK(land_clear == 0, "%ld pixels of ground are not opaque", land_clear);
    CHECK(tinted == 0, "%ld clear pixels have a colour", tinted);
    CHECK(partial > 20 && partial < air / 10, "%ld of %ld pixels of air are partly transparent", partial, air);
    CHECK(lonely == 0, "%ld partly transparent pixels lie next to nothing opaque", lonely);
    CHECK(standing > 20 && standing < air / 5, "%ld opaque pixels stand in the air", standing);
    CHECK(far == 0, "%ld pixels more than 8 from the ground are not clear", far);
    // a platform is a beam with nothing under it
    {
        const std::vector<Ground> plat = platform_grounds();
        TileMap pm(4, 2, g, seed);
        for (int i = 1; i <= 3; ++i) pm.at(i, 1) = 1;
        Tiler pt(plat, g, Tint{0, seed}, seed);
        const Image pi = pt.render(pm);
        const Grid pg = pt.grounds(pm);
        long beam = 0, open = 0, off = 0, rows = 0;
        for (int y = 0; y < pi.height; ++y) {
            bool any = false;
            for (int x = 0; x < pi.width; ++x) {
                const int a = alpha(pi, x, y);
                any = any || a != 0;
                if (pg.get(x, y) == 1) (a == 255 ? beam : open)++;
                else off += a == 255 && y < g.T / 2;  // nothing above the walkway
            }
            rows += any;
        }
        CHECK(beam > 300 && open > beam, "a platform: %ld opaque pixels, %ld open ones", beam, open);
        CHECK(off == 0 && rows >= 8 && rows <= 12, "a platform is %ld rows high, with %ld pixels above its top", rows, off);
    }
    // layers are mixed by their alpha
    {
        const auto one = [](uint32_t px) {
            Image img;
            img.resize(1, 1);
            img.set(0, 0, px);
            return img;
        };
        const uint32_t red = 0xFF0000FFu, blue = 0xFFFF0000u;
        Image dst = one(red);
        over(dst, one(0x00123456u));
        CHECK(dst.get(0, 0) == red, "a clear pixel changes what lies under it");
        over(dst, one(blue));
        CHECK(dst.get(0, 0) == blue, "an opaque pixel does not replace what lies under it");
        dst = one(red);
        over(dst, one((blue & 0x00FFFFFFu) | 0x80000000u));
        const uint32_t mixed = dst.get(0, 0);
        CHECK((mixed >> 24) == 255 && std::abs(static_cast<int>(mixed & 255) - 127) <= 1 && ((mixed >> 8) & 255) == 0 &&
                  std::abs(static_cast<int>((mixed >> 16) & 255) - 128) <= 1,
              "half blue over red gives %08x", mixed);
        dst = one(0);
        over(dst, one(0x80FF0000u));
        CHECK(dst.get(0, 0) == 0x80FF0000u, "a pixel over nothing is not itself");
        dst = one(0x800000FFu);
        over(dst, one(0x80FF0000u));
        CHECK(std::abs(static_cast<int>(dst.get(0, 0) >> 24) - 192) <= 1 && ((dst.get(0, 0) >> 16) & 255) > (dst.get(0, 0) & 255),
              "half blue over half red gives %08x", dst.get(0, 0));
    }
}

TEST_SUITE(side_faces) {
    // A slab of the material in the air, on a torus; then the same with a
    // piece of it taken away. Away from that piece nothing may change: the
    // ground beyond five pixels, what stands on it beyond eight. That is what
    // lets a tile be drawn from what it knows of its neighbours.
    const int N = 96, kBase = 5, kCrispReach = 8;
    const auto slab = [&](int x, int y) { return y >= 28 + (x / 12) % 3 && y < 68 - (x / 20) % 2 && (x < 60 || x >= 72 || y >= 40); };
    struct Piece {
        int x, y, w, h;
    };
    // from the top, the underside, a wall, the inside, across the seam of the torus; and more at random
    std::vector<Piece> pieces = {{20, 26, 7, 7}, {40, 62, 9, 9}, {57, 44, 6, 10}, {80, 45, 5, 5}, {0, 30, 4, 30}};
    FeatureRng r(72, salt("side_faces"));
    for (int k = 0; k < 7; ++k) {
        Piece p;
        p.x = r.below(N);
        p.y = 20 + r.below(52);
        p.w = 1 + r.below(12);
        p.h = 1 + r.below(12);
        pieces.push_back(p);
    }
    Grid cover(N, N), air(N, N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            cover.at(x, y) = slab(x, y);
            air.at(x, y) = !slab(x, y);
        }
    for (const char* name : {"soil", "deep", "rock", "brick", "wall", "platform"}) {
        const Material* mat = find_material(name);
        TorusLayout L(N, N, 71);
        Where before;
        before.cover = &cover;
        before.air = &air;
        const Canvas a = mat->draw(L, before);
        long changed_near = 0;
        for (const Piece& piece : pieces) {
            // how far the piece is from a pixel, around the torus: 0 inside it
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
            TorusLayout L2(N, N, 71);
            Where after;
            after.cover = &cover2;
            after.air = &air2;
            const Canvas b = mat->draw(L2, after);
            long ground = 0, standing = 0;
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    const int d = std::max(gap(x, piece.x, piece.w), gap(y, piece.y, piece.h));
                    const std::size_t i = static_cast<std::size_t>(y) * N + x;
                    const bool same_ground = a.base_at(i) == b.base_at(i), same = a.px[i] == b.px[i];
                    ground += d > kBase && !same_ground;
                    standing += d > kCrispReach && !same;
                    changed_near += d > 0 && d <= kBase && !same;
                }
            CHECK(ground == 0, "%s: taking away %d x %d at %d, %d changes the ground in %ld pixels further than %d from it", name, piece.w, piece.h, piece.x,
                  piece.y, ground, kBase);
            CHECK(standing == 0, "%s: taking away %d x %d at %d, %d changes %ld pixels further than %d from it", name, piece.w, piece.h, piece.x, piece.y,
                  standing, kCrispReach);
        }
        // and it does dress what faces the air
        if (std::string(name) != "deep") CHECK(changed_near > 0, "%s shows nothing to the air", name);
    }
}

TEST_SUITE(side_fit) {
    // Soil under the air, the corners of row 1 and below on soil: its top
    // runs along the middle of the top row of tiles. Fitted, it keeps closer
    // to that line than as hashed, and the codes at the two ends of every
    // upright edge it crosses give no lean.
    const std::vector<Ground> stack = side_grounds();
    Staging g;
    g.codes = 6;
    const int T = g.T, W = 12;
    long hashed_off = 0, fitted_off = 0, leaning = 0, alike = 0, pairs = 0;
    for (uint64_t seed = 81; seed < 85; ++seed)
        for (int fit = 0; fit < 2; ++fit) {
            TileMap m(W, 2, g, seed);
            for (int j = 1; j <= 2; ++j)
                for (int i = 0; i <= W; ++i) m.at(i, j) = 1;
            if (fit) fit_codes(m, stack, g);
            Tiler tiler(stack, g, Tint{0, seed}, seed);
            const Grid gr = tiler.grounds(m);
            long off = 0;
            for (int x = 0; x < gr.w; ++x) {
                int top = 0;
                while (top < gr.h && gr.get(x, top) == 0) ++top;
                off += std::abs(top - T / 2);
            }
            (fit ? fitted_off : hashed_off) += off;
            if (!fit) continue;
            for (int i = 0; i <= W; ++i) {
                leaning += (m.codes.code_at(i, 0) % 3) != (m.codes.code_at(i, 1) % 3);
                if (i < W)
                    for (int j = 0; j < 2; ++j) {
                        ++pairs;
                        alike += m.codes.code_at(i, j) == m.codes.code_at(i + 1, j);
                    }
            }
        }
    CHECK(leaning == 0, "%ld edges under level ground still lean", leaning);
    CHECK(fitted_off * 10 < hashed_off * 8, "level ground strays %ld pixels when fitted, %ld as hashed", fitted_off, hashed_off);
    CHECK(alike * 5 < pairs, "%ld of %ld pairs of corners side by side have the same code", alike, pairs);
}

TEST_SUITE(side_nooks) {
    // A floor of brick, and the same floor with a wall standing on its left
    // end. In the corner between the two the floor sees little open air: its
    // first pixels beside the wall are darker than in the open, none is
    // lighter, and further along the floor nothing has changed.
    Staging g;
    const std::vector<Ground> stack = side_grounds();
    const uint8_t brick = 4;
    const int T = g.T;
    TileMap open(6, 4, g, 81), nook(6, 4, g, 81);
    for (int j = 0; j <= 4; ++j)
        for (int i = 0; i <= 6; ++i) {
            open.at(i, j) = j >= 3 ? brick : 0;
            nook.at(i, j) = j >= 3 || i <= 1 ? brick : 0;
        }
    Tiler tiler(stack, g, Tint{0, 81}, 81);
    const Image a = tiler.render(open), b = tiler.render(nook);
    const int top = 2 * T + T / 2, wall = T + T / 2;  // the first row of the floor, the first column right of the wall
    CHECK((a.get(wall, top - 1) >> 24) == 0 && (a.get(wall, top) >> 24) == 255, "the floor does not begin in row %d", top);
    CHECK((b.get(wall, top - 1) >> 24) == 0 && (b.get(wall - 1, top - 1) >> 24) == 255, "the wall does not end in column %d", wall - 1);
    long darker = 0, lighter = 0, far = 0;
    for (int y = top; y < top + 2; ++y)
        for (int x = wall; x < wall + 4; ++x) {
            const double d = rgba_to_oklab(b.get(x, y)).L - rgba_to_oklab(a.get(x, y)).L;
            darker += d < -1e-9;
            lighter += d > 1e-9;
        }
    for (int y = 0; y < a.height; ++y)
        for (int x = wall + T / 2; x < a.width; ++x) far += a.get(x, y) != b.get(x, y);
    CHECK(darker >= 4, "only %ld of 8 pixels of the floor beside the wall are darker than in the open", darker);
    CHECK(lighter == 0, "%ld pixels of the floor beside the wall are lighter than in the open", lighter);
    CHECK(far == 0, "the wall changes %ld pixels of the floor far from it", far);
}
