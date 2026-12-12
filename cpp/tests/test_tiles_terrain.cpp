// Tile generator checks for terrain tiles with rich matching:
//  * terrain_seams: a map put together from its tiles is the map drawn in one piece
//  * terrain_tiles: tiles are made from their ids alone; classic sets are small; borders keep to their corridors
//  * terrain_fit: a map can make its borders lean into their turns
//  * terrain_pieces: where cobbles end, the stones are whole
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

// Values that change slowly from corner to corner, in 0 to 1.
double hashed(uint64_t seed, int i, int j) {
    return FeatureRng(seed, salt("terrain_test")).fork(static_cast<uint64_t>(i + 64) * 4096 + static_cast<uint64_t>(j + 64)).uniform();
}

double rolling(uint64_t seed, double x, double y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const double tx = x - ix, ty = y - iy;
    const double a = hashed(seed, ix, iy), b = hashed(seed, ix + 1, iy), c = hashed(seed, ix, iy + 1), d = hashed(seed, ix + 1, iy + 1);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}

// A map of rolling country over the grounds `from` to `to` of the stack.
TileMap country(int W, int H, const Staging& g, uint64_t seed, int from, int to) {
    TileMap m(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const double v = 0.6 * rolling(seed, i / 2.5, j / 2.5) + 0.4 * rolling(seed + 77, i / 1.3 + 9, j / 1.3 + 5);
            const int t = from + static_cast<int>((v - 0.2) / 0.6 * (to - from + 1));
            m.at(i, j) = static_cast<uint8_t>(std::clamp(t, from, to));
        }
    return m;
}

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

}  // namespace

TEST_SUITE(terrain_seams) {
    struct Case {
        int W, H, codes;
        uint64_t seed;
        bool fit;
        int biome;
    };
    // all seven grounds, with four codes (fitted and as hashed), two, and one
    const Case cases[] = {{4, 3, 4, 11, true, 0}, {3, 3, 4, 12, false, 1}, {3, 2, 2, 13, true, 0}, {4, 4, 1, 14, true, 1}};
    for (const Case& c : cases) {
        Staging g;
        g.codes = c.codes;
        const std::vector<Ground> stack = top_grounds();
        TileMap m = country(c.W, c.H, g, c.seed, 0, 6);
        if (c.fit) fit_codes(m, stack, g);
        std::set<int> used(m.ground.begin(), m.ground.end());
        CHECK(used.size() >= 4, "case %d codes: only %zu grounds in the map", c.codes, used.size());
        Tiler tiler(stack, g, Tint{c.biome, c.seed}, c.seed);
        const Image whole = tiler.render(m);
        const Image tiles = tiler.assemble(m);
        CHECK(whole.width == c.W * g.T && whole.height == c.H * g.T, "the map is %d x %d pixels", whole.width, whole.height);
        CHECK(differing_pixels(whole, tiles) == 0, "%d codes, seed %d: %ld pixels differ between the map and its tiles", c.codes,
              static_cast<int>(c.seed), differing_pixels(whole, tiles));
        long clear = 0;
        for (std::size_t i = 3; i < whole.rgba.size(); i += 4) clear += whole.rgba[i] != 255;
        CHECK(clear == 0, "%ld pixels of the map are not opaque", clear);
        // a tile made on its own is the tile of the map
        Tiler alone(stack, g, Tint{c.biome, c.seed}, c.seed);
        const Image& one = alone.tile(tile_id(m, c.W - 1, c.H - 1));
        long diff = 0;
        for (int y = 0; y < g.T; ++y)
            for (int x = 0; x < g.T; ++x) diff += one.get(x, y) != whole.get((c.W - 1) * g.T + x, (c.H - 1) * g.T + y);
        CHECK(diff == 0, "%d codes: a tile made on its own differs from the map in %ld pixels", c.codes, diff);
    }
}

TEST_SUITE(terrain_tiles) {
    const std::vector<Ground> stack = top_grounds();
    {
        // the same picture every time, and another one for another seed
        Staging g;
        const TileMap m = country(3, 2, g, 21, 1, 4);
        Tiler a(stack, g, Tint{0, 21}, 21), b(stack, g, Tint{0, 21}, 21), c(stack, g, Tint{0, 22}, 22);
        const uint64_t ha = image_hash(a.render(m)), hb = image_hash(b.assemble(m)), hc = image_hash(c.render(m));
        CHECK(ha == hb, "two tilers of one seed draw different maps");
        CHECK(ha != hc, "two seeds draw the same map");
    }
    {
        // With one code the tiles of two grounds are a classic set: 16 ways to
        // put the grounds at the corners, times the variants.
        Staging g;
        g.codes = 1;
        const TileMap m = country(12, 12, g, 23, 1, 2);
        Tiler tiler(stack, g, Tint{0, 23}, 23);
        tiler.assemble(m);
        CHECK(tiler.tiles_made() <= static_cast<std::size_t>(16 * g.variants), "a classic set of two grounds has %zu tiles", tiler.tiles_made());
        CHECK(tiler.tiles_made() >= 16, "only %zu tiles in a map of 144", tiler.tiles_made());
    }
    {
        // Around a corner lies its ground. Along an edge between two grounds
        // the border crosses once, clear of the two corners. (Water, deep
        // and shallow, and sand: no blades, no pieces.)
        Staging g;
        const int T = g.T, b = g.band;
        TileMap m = country(6, 5, g, 24, 0, 2);
        fit_codes(m, stack, g);
        Tiler tiler(stack, g, Tint{0, 24}, 24);
        const Grid gr = tiler.grounds(m);
        CHECK(gr.w == m.W * T && gr.h == m.H * T, "grounds: %d x %d", gr.w, gr.h);
        long wrong = 0, crossings_off = 0, edges = 0;
        for (int j = 0; j <= m.H; ++j)
            for (int i = 0; i <= m.W; ++i) {
                for (int y = j * T - b; y < j * T + b; ++y)
                    for (int x = i * T - b; x < i * T + b; ++x)
                        if (x >= 0 && y >= 0 && x < gr.w && y < gr.h) wrong += gr.get(x, y) != m.get(i, j);
                // the edge to the right, along the row of pixels just below it
                if (i < m.W && j < m.H && m.get(i, j) != m.get(i + 1, j)) {
                    ++edges;
                    int changes = 0, at = -1;
                    for (int x = i * T + 1; x < (i + 1) * T; ++x)
                        if (gr.get(x, j * T) != gr.get(x - 1, j * T)) ++changes, at = x - i * T;
                    crossings_off += changes != 1 || at < b || at > T - b;
                }
                // the edge downwards, along the column of pixels just right of it
                if (i < m.W && j < m.H && m.get(i, j) != m.get(i, j + 1)) {
                    ++edges;
                    int changes = 0, at = -1;
                    for (int y = j * T + 1; y < (j + 1) * T; ++y)
                        if (gr.get(i * T, y) != gr.get(i * T, y - 1)) ++changes, at = y - j * T;
                    crossings_off += changes != 1 || at < b || at > T - b;
                }
            }
        CHECK(wrong == 0, "%ld pixels around corners are not on the corner's ground", wrong);
        CHECK(edges >= 10, "only %ld edges between two grounds", edges);
        CHECK(crossings_off == 0, "%ld of %ld borders do not cross their edge once, clear of its corners", crossings_off, edges);
    }
    {
        // a map of one ground is all that ground
        Staging g;
        TileMap m(3, 3, g, 25);
        for (uint8_t& t : m.ground) t = 4;
        Tiler tiler(stack, g, Tint{0, 25}, 25);
        const Grid gr = tiler.grounds(m);
        long other = 0;
        for (const uint8_t t : gr.v) other += t != 4;
        CHECK(other == 0, "%ld pixels of a map of grass are not grass", other);
    }
}

TEST_SUITE(terrain_fit) {
    const std::vector<Ground> stack = top_grounds();
    Staging g;
    const int T = g.T, N = 8;
    // Shallow water above a line that runs at a slant across the map, deep water below.
    // Fitted, the coast keeps closer to the straight line than as hashed.
    const auto coast = [&](uint64_t seed, bool fit, long* changed) {
        TileMap m(N, N, g, seed);
        for (int j = 0; j <= N; ++j)
            for (int i = 0; i <= N; ++i) m.at(i, j) = i + j <= N - 1 ? 1 : 0;
        const std::vector<uint8_t> before = m.codes.code;
        if (fit) fit_codes(m, stack, g);
        if (changed) {
            *changed = 0;
            for (std::size_t k = 0; k < before.size(); ++k) *changed += before[k] != m.codes.code[k];
        }
        for (const uint8_t code : m.codes.code) CHECK(code < g.codes, "code %d out of range", code);
        Tiler tiler(stack, g, Tint{0, seed}, seed);
        const Grid gr = tiler.grounds(m);
        long off = 0;  // pixels on the wrong side of the line through the middles of the edges
        for (int y = 0; y < gr.h; ++y)
            for (int x = 0; x < gr.w; ++x) off += (gr.get(x, y) == 1) != (2 * (x + y) + 2 < (2 * N - 1) * T);
        return off;
    };
    long hashed_off = 0, fitted_off = 0, changed = 0, changed_total = 0;
    for (uint64_t seed = 31; seed < 34; ++seed) {
        hashed_off += coast(seed, false, nullptr);
        fitted_off += coast(seed, true, &changed);
        changed_total += changed;
    }
    CHECK(changed_total > 0, "fitting changed no code along a slanted coast");
    CHECK(fitted_off * 10 < hashed_off * 7, "a fitted coast strays over %ld pixels, a hashed one over %ld", fitted_off, hashed_off);
    {
        // nothing to fit: no borders, straight borders only, or one code
        TileMap flat(4, 4, g, 35);
        for (uint8_t& t : flat.ground) t = 4;
        std::vector<uint8_t> before = flat.codes.code;
        fit_codes(flat, stack, g);
        CHECK(before == flat.codes.code, "fitting changed the codes of a map of one ground");
        TileMap built(4, 4, g, 36);
        for (int j = 0; j <= 4; ++j)
            for (int i = 0; i <= 4; ++i) built.at(i, j) = i + j <= 3 ? 6 : 4;  // planks on grass
        before = built.codes.code;
        fit_codes(built, stack, g);
        CHECK(before == built.codes.code, "fitting changed the codes along a straight border");
        Staging one;
        one.codes = 1;
        TileMap classic(4, 4, one, 37);
        for (int j = 0; j <= 4; ++j)
            for (int i = 0; i <= 4; ++i) classic.at(i, j) = i + j <= 3 ? 1 : 0;
        fit_codes(classic, stack, one);
        for (const uint8_t code : classic.codes.code) CHECK(code == 0, "a classic map has code %d", code);
    }
}

TEST_SUITE(terrain_pieces) {
    // Cobbles on grass: every stone shows whole or not at all. (The tiler lays
    // a ground out with the staged layout of its seed and the ground's name,
    // in the style of its tint: here the classic one, whose stones are of the
    // size the counts below were made for. Stones in other styles: style_maps.)
    const std::vector<Ground> stack = top_grounds();
    Staging g;
    const uint64_t seed = 41;
    TileMap m(5, 4, g, seed);
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) m.at(i, j) = hashed(seed, i / 2, j / 2) < 0.5 ? 4 : 5;
    const Tint tint{0, seed, 0};
    Tiler tiler(stack, g, tint, seed);
    const Grid gr = tiler.grounds(m);
    StagedSource source(g, seed);
    StagedLayout layout(source, salt("cobble"), m.codes);
    Where where;
    where.style = &style_of(tint);
    const Stones st = cobble_pieces(layout, where);
    CHECK(st.labels.w == gr.w + 2 * g.band && st.labels.h == gr.h + 2 * g.band, "the layout covers the map and its margin");
    std::vector<int> shown(st.id.size(), 0), hidden(st.id.size(), 0);
    long cobble = 0;
    for (int y = 0; y < gr.h; ++y)
        for (int x = 0; x < gr.w; ++x) {
            const uint16_t stone = st.labels.get(x + g.band, y + g.band);
            if (!Labels::region(stone)) continue;
            (gr.get(x, y) == 5 ? shown : hidden)[stone]++;
            cobble += gr.get(x, y) == 5;
        }
    long cut = 0, stones = 0;
    for (std::size_t k = 1; k < shown.size(); ++k) {
        stones += shown[k] > 0;
        cut += shown[k] > 0 && hidden[k] > 0;
    }
    CHECK(cobble > gr.w * gr.h / 8 && cobble < gr.w * gr.h * 7 / 8, "%ld pixels of cobbles in the map", cobble);
    CHECK(stones > 30, "only %ld stones show", stones);
    CHECK(cut == 0, "%ld of %ld stones are cut by the border", cut, stones);
}
