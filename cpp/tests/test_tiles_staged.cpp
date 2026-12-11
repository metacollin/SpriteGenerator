// Tile generator checks for staged layouts:
//  * staged_fields: what a tile knows of the world is what the world holds there
//  * staged_stones: the stones of a tile are those of the map; the limits on the seeds leave no trace
//  * staged_spots: anchors are spread evenly and stay where their tiles can see them
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

int mod(int a, int n) { return ((a % n) + n) % n; }

struct Case {
    int W, H;
    bool wrap;
    int codes;
    uint64_t seed;
};

const Case kCases[] = {{4, 3, false, 3, 1}, {3, 3, true, 3, 2}, {3, 2, false, 1, 3}, {2, 2, true, 2, 4}, {1, 1, true, 3, 5}};

Staging staging_for(const Case& c) {
    Staging g;
    g.codes = c.codes;
    return g;
}

// InMap pixel (x, y) of tile (i, j)'s own layout lies in the layout of the map.
struct InMap {
    const Staging& g;
    const CodeMap& m;
    int i, j;
    bool inside(int x, int y, int w, int h) const {
        if (m.wrap) return true;
        const int mx = i * g.T + x, my = j * g.T + y;
        return mx >= 0 && my >= 0 && mx < w && my < h;
    }
    int x(int tx, int w) const { return m.wrap ? mod(i * g.T - g.band + tx, w) : i * g.T + tx; }
    int y(int ty, int h) const { return m.wrap ? mod(j * g.T - g.band + ty, h) : j * g.T + ty; }
};

template <class Get>
long field_mismatches(const Case& c, Get get) {
    const Staging g = staging_for(c);
    StagedSource source(g, c.seed);
    const CodeMap m = hashed_codes(c.W, c.H, c.wrap, g, c.seed);
    StagedLayout whole(source, 7, m);
    const Grid big = get(whole);
    long bad = 0;
    for (int j = 0; j < c.H; ++j)
        for (int i = 0; i < c.W; ++i) {
            StagedLayout one(source, 7, tile_codes(m, i, j));
            const Grid small = get(one);
            const InMap at{g, m, i, j};
            for (int y = 0; y < small.h; ++y)
                for (int x = 0; x < small.w; ++x) bad += small.get(x, y) != big.get(at.x(x, big.w), at.y(y, big.h));
        }
    return bad;
}

}  // namespace

TEST_SUITE(staged_fields) {
    const LifeRule vote = life_rule("B5678/S45678");
    TuringParams stripes;
    stripes.r1 = 1.6;
    stripes.r2 = 3.6;
    stripes.stretch_x = 2.4;
    for (const Case& c : kCases) {
        // a tile's layout covers the tile and one band around it
        const Staging g = staging_for(c);
        StagedSource source(g, c.seed);
        const CodeMap m = hashed_codes(c.W, c.H, c.wrap, g, c.seed);
        StagedLayout one(source, 7, tile_codes(m, 0, 0)), whole(source, 7, m);
        CHECK(one.w() == g.T + 2 * g.band && one.h() == g.T + 2 * g.band && !one.wrap() && one.ox() == -g.band, "size of a tile's layout");
        CHECK(whole.w() == c.W * g.T + (c.wrap ? 0 : 2 * g.band) && whole.wrap() == c.wrap && whole.oy() == (c.wrap ? 0 : -g.band),
              "size of a map's layout");
        for (const uint8_t code : m.code) CHECK(code < c.codes, "code %d out of range", code);

        CHECK(field_mismatches(c, [&](Layout& l) { return l.blobs(1, vote, 0.5, 10); }) == 0, "blobs: tiles differ from the map (%dx%d)", c.W, c.H);
        CHECK(field_mismatches(c, [&](Layout& l) { return l.pattern(2, stripes); }) == 0, "pattern: tiles differ from the map (%dx%d)", c.W, c.H);
        CHECK(field_mismatches(c, [&](Layout& l) { return l.noise(3); }) == 0, "noise: tiles differ from the map (%dx%d)", c.W, c.H);
    }
    {
        // the same content whatever is asked for first, and for every source with the same seed
        const Staging g;
        const CodeMap m = hashed_codes(3, 3, false, g, 9);
        StagedSource a(g, 9), b(g, 9), other(g, 10);
        StagedLayout la(a, 1, m), lb(b, 1, m), lo(other, 1, m);
        for (int j = 2; j >= 0; --j)
            for (int i = 2; i >= 0; --i) StagedLayout(b, 1, tile_codes(m, i, j)).blobs(1, vote, 0.5, 10);
        const Grid ga = la.blobs(1, vote, 0.5, 10);
        CHECK(ga == lb.blobs(1, vote, 0.5, 10), "blobs depend on the order of the requests");
        CHECK(!(ga == lo.blobs(1, vote, 0.5, 10)), "another seed gives the same blobs");
        CHECK(!(ga == StagedLayout(a, 2, m).blobs(1, vote, 0.5, 10)), "another material gives the same blobs");
        CHECK(!(ga == la.blobs(2, vote, 0.5, 10)), "another key gives the same blobs");
        // blobs are blobs: about half the cells are on, and few cells stand alone
        int on = 0, lone = 0;
        for (int y = 1; y + 1 < ga.h; ++y)
            for (int x = 1; x + 1 < ga.w; ++x) {
                on += ga.get(x, y);
                int same = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) same += ga.get(x + dx, y + dy) == ga.get(x, y);
                lone += same <= 2;
            }
        const double share = static_cast<double>(on) / ((ga.w - 2) * (ga.h - 2));
        CHECK(share > 0.3 && share < 0.7, "share of cells that are on: %.2f", share);
        CHECK(lone * 200 < ga.w * ga.h, "%d cells stand alone", lone);
    }
    {
        // the classic case: with one code every corner, and so every frame, is the same
        Staging g;
        g.codes = 1;
        StagedSource source(g, 4);
        const CodeMap m = hashed_codes(3, 3, true, g, 4);
        const Grid f = StagedLayout(source, 1, m).blobs(1, vote, 0.5, 10);
        long bad = 0;
        for (int y = 0; y < f.h; ++y)
            for (int x = 0; x < f.w; ++x) {
                const int tx = mod(x, g.T), ty = mod(y, g.T);
                const bool frame = std::min(std::min(tx, g.T - 1 - tx), std::min(ty, g.T - 1 - ty)) < g.band;
                if (frame) bad += f.get(x, y) != f.get(tx, ty);
            }
        CHECK(bad == 0, "one code: %ld frame cells differ between tiles", bad);
    }
    {
        // boxes belong to the nearest corner: the tiles around it agree, and it is the corner's code that counts
        const Staging g;
        StagedSource source(g, 6);
        const CodeMap m = hashed_codes(4, 4, true, g, 6);
        StagedLayout whole(source, 1, m);
        long bad = 0;
        std::set<uint64_t> ids;
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i) {
                StagedLayout one(source, 1, tile_codes(m, i, j));
                // a board that crosses the tile's left border, and one inside the tile
                const int bx[2] = {-10, 4}, by[2] = {8, 16}, bw[2] = {24, 12};
                for (int k = 0; k < 2; ++k) {
                    const uint64_t in_tile = one.box_id(5, bx[k] + g.band, by[k] + g.band, bw[k], 7);
                    const uint64_t in_map = whole.box_id(5, i * g.T + bx[k], j * g.T + by[k], bw[k], 7);
                    bad += in_tile != in_map;
                    ids.insert(in_map);
                }
            }
        CHECK(bad == 0, "box ids: %ld differ between a tile and the map", bad);
        CHECK(ids.size() >= 4 && ids.size() <= static_cast<std::size_t>(2 * g.codes), "box ids: %zu different ones for %d codes and 2 boxes", ids.size(), g.codes);
    }
}

namespace {

// The stones of a tile's layout against those of the map's. Which stone a
// cell belongs to: the same in both, everywhere. Joints: the same up to the
// last column and row of the tile's layout, where a joint cannot be told.
// A stone that shows in the tile, or within reach of its smoothing, has the
// same id in both; every stone has the same home.
long stone_mismatches(const Stones& small, const Stones& big, const InMap& at, const Staging& g) {
    long bad = 0;
    std::map<uint16_t, uint16_t> to_big, to_small;
    // a map that wraps after one tile shows a stone several times over in the layout of its tile
    const bool once = !at.m.wrap || (at.m.W > 1 && at.m.H > 1);
    std::set<uint16_t> shown;
    const int lo = g.band - g.smooth, hi = g.band + g.T + g.smooth;
    for (int y = 0; y + 1 < small.labels.h; ++y)
        for (int x = 0; x + 1 < small.labels.w; ++x) {
            const uint16_t a = small.labels.v[static_cast<std::size_t>(y) * small.labels.w + x];
            const uint16_t b = big.labels.get(at.x(x, big.labels.w), at.y(y, big.labels.h));
            if (Labels::region(a) != Labels::region(b) || (a == 0) != (b == 0)) {
                ++bad;
                continue;
            }
            if (!Labels::region(a)) continue;
            const auto fa = to_big.emplace(a, b), fb = to_small.emplace(b, a);
            bad += fa.first->second != b || (once && fb.first->second != a);
            if (x >= lo && x < hi && y >= lo && y < hi) shown.insert(a);
        }
    for (const auto& [a, b] : to_big) {
        if (shown.count(a)) bad += small.id[a] != big.id[b];
        bad += at.x(small.home_x[a], big.labels.w) != big.home_x[b] || at.y(small.home_y[a], big.labels.h) != big.home_y[b];
    }
    return bad;
}

}  // namespace

TEST_SUITE(staged_stones) {
    SeedParams sp;
    sp.min_dist = 8.0;
    sp.max_dist = 11.5;
    RaceParams rp;
    rp.jitter = 500;
    for (const Case& c : kCases) {
        const Staging g = staging_for(c);
        StagedSource source(g, c.seed);
        const CodeMap m = hashed_codes(c.W, c.H, c.wrap, g, c.seed);
        StagedLayout whole(source, 3, m);
        const Stones big = whole.stones(1, sp, rp);
        long bad = 0;
        for (int j = 0; j < c.H; ++j)
            for (int i = 0; i < c.W; ++i) {
                StagedLayout one(source, 3, tile_codes(m, i, j));
                bad += stone_mismatches(one.stones(1, sp, rp), big, InMap{g, m, i, j}, g);
            }
        CHECK(bad == 0, "stones: %ld mismatches between the tiles and the map (%dx%d)", bad, c.W, c.H);

        // every cell is a stone or a joint; a home is a pixel of the layout
        std::map<uint16_t, int> size;
        int joints = 0, free_cells = 0;
        for (uint16_t v : big.labels.v) {
            if (v == 0) ++free_cells;
            else if (v == Labels::kWall) ++joints;
            else ++size[v];
        }
        CHECK(free_cells == 0, "%d cells are neither stone nor joint", free_cells);
        const double joint_share = static_cast<double>(joints) / static_cast<double>(big.labels.v.size());
        CHECK(joint_share > 0.15 && joint_share < 0.30, "share of joints: %.2f", joint_share);
        long astray = 0;
        for (const auto& [label, n] : size) astray += !big.labels.inside(big.home_x[label], big.home_y[label]);
        CHECK(astray == 0, "%ld stones have their home outside the layout", astray);
    }
    {
        // Stones of a sensible size, on a map large enough to tell and with
        // codes enough that no single block weighs much: three to a row and
        // four rows to a tile.
        Staging g;
        g.codes = 64;
        g.variants = 16;
        StagedSource source(g, 11);
        const CodeMap m = hashed_codes(8, 8, true, g, 11);
        const Stones st = StagedLayout(source, 3, m).stones(1, sp, rp);
        std::map<uint16_t, int> size;
        long joints = 0;
        for (uint16_t v : st.labels.v) {
            if (v == Labels::kWall) ++joints;
            else ++size[v];
        }
        CHECK(size.size() == 12u * 64u, "%zu stones on 64 tiles", size.size());
        int large = 0, small = 0;
        for (const auto& [label, n] : size) {
            large += n > 130;
            small += n < 20;
        }
        const double mean = static_cast<double>(st.labels.v.size() - static_cast<std::size_t>(joints)) / static_cast<double>(size.size());
        CHECK(mean > 55 && mean < 80, "mean size of a stone: %.1f cells", mean);
        CHECK(large == 0, "%d stones of more than 130 cells", large);
        CHECK(small * 100 <= static_cast<int>(size.size()), "%d of %zu stones have fewer than 20 cells", small, size.size());
        // ... of different sizes: the largest tenth is half again as large as the smallest tenth
        std::vector<int> sizes;
        for (const auto& [label, n] : size) sizes.push_back(n);
        std::sort(sizes.begin(), sizes.end());
        CHECK(sizes[sizes.size() * 9 / 10] * 2 >= sizes[sizes.size() / 10] * 3, "sizes from %d to %d cells (tenths)", sizes[sizes.size() / 10],
              sizes[sizes.size() * 9 / 10]);

        // No trace of the limits on the seeds: few stones end where their
        // seed may claim no more ...
        CHECK(st.confined * 2 <= static_cast<int>(size.size()), "%d cells of %zu stones lie at the limit of their seed", st.confined, size.size());
        CHECK(st.confined > 0, "no stone ends at the limit of its seed: the seeds could stray further");
        // ... joints are as common in every column of the tile as in any other
        // (rows differ: the stones lie in rows) ...
        std::vector<long> per_column(static_cast<std::size_t>(g.T), 0);
        for (int y = 0; y < st.labels.h; ++y)
            for (int x = 0; x < st.labels.w; ++x) per_column[static_cast<std::size_t>(mod(x, g.T))] += st.labels.get(x, y) == Labels::kWall;
        const auto [fewest, most] = std::minmax_element(per_column.begin(), per_column.end());
        CHECK(*most * 2 <= *fewest * 3, "joints per column of the tile: %ld to %ld", *fewest, *most);
        // ... and no joint runs straight for long
        int longest = 0;
        for (int pass = 0; pass < 2; ++pass)
            for (int line = 0; line < st.labels.h; ++line)
                for (int k = 0, run = 0; k < 2 * st.labels.w; ++k) {
                    const bool joint = (pass == 0 ? st.labels.get(k, line) : st.labels.get(line, k)) == Labels::kWall;
                    run = joint ? run + 1 : 0;
                    longest = std::max(longest, run);
                }
        CHECK(longest <= 24, "a joint runs straight for %d cells", longest);
    }
    {
        // the same stones whatever is asked for first; other stones for another seed, material or key
        const Staging g;
        const CodeMap m = hashed_codes(3, 3, false, g, 9);
        StagedSource a(g, 9), b(g, 9), other(g, 10);
        for (int j = 2; j >= 0; --j)
            for (int i = 2; i >= 0; --i) StagedLayout(b, 1, tile_codes(m, i, j)).stones(1, sp, rp);
        const Stones sa = StagedLayout(a, 1, m).stones(1, sp, rp), sb = StagedLayout(b, 1, m).stones(1, sp, rp);
        CHECK(sa.labels == sb.labels && sa.id == sb.id, "stones depend on the order of the requests");
        CHECK(!(sa.labels == StagedLayout(other, 1, m).stones(1, sp, rp).labels), "another seed gives the same stones");
        CHECK(!(sa.labels == StagedLayout(a, 2, m).stones(1, sp, rp).labels), "another material gives the same stones");
        CHECK(!(sa.labels == StagedLayout(a, 1, m).stones(2, sp, rp).labels), "another key gives the same stones");
        // without joints every cell belongs to a stone
        RaceParams whole_cells = rp;
        whole_cells.joints = false;
        const Stones sc = StagedLayout(a, 1, m).stones(1, sp, whole_cells);
        long walls = 0;
        for (uint16_t v : sc.labels.v) walls += !Labels::region(v);
        CHECK(walls == 0, "%ld cells without a stone when no joints were asked for", walls);
    }
    {
        // Looks vary more than places. With one code for all corners the seeds
        // lie the same in every tile, yet a stone inside a tile takes its id
        // from the tile, whose variant differs.
        Staging g;
        g.codes = 1;
        StagedSource source(g, 4);
        const CodeMap m = hashed_codes(4, 4, true, g, 4);
        const Stones st = StagedLayout(source, 1, m).stones(1, sp, rp);
        long moved = 0;
        std::set<uint64_t> ids;
        for (int y = 0; y < st.labels.h; ++y)
            for (int x = 0; x < st.labels.w; ++x) {
                const uint16_t here = st.labels.get(x, y), there = st.labels.get(mod(x, g.T), mod(y, g.T));
                moved += Labels::region(here) != Labels::region(there);
                if (Labels::region(here)) ids.insert(st.id[here]);
            }
        CHECK(moved == 0, "one code: %ld cells differ between tiles", moved);
        CHECK(ids.size() > 12 && ids.size() <= 12u * 16u, "one code: %zu different stones on 16 tiles", ids.size());
    }
}

TEST_SUITE(staged_spots) {
    for (const Case& c : kCases) {
        const Staging g = staging_for(c);
        StagedSource source(g, c.seed);
        const CodeMap m = hashed_codes(c.W, c.H, c.wrap, g, c.seed);
        StagedLayout whole(source, 5, m);
        const int fw = 7, fh = 6;
        const double dist = 6.0;
        const std::vector<Spot> all = whole.spots(1, dist, fw, fh);
        std::set<std::pair<int, int>> in_map;
        for (const Spot& s : all) in_map.insert({s.x, s.y});
        for (std::size_t k = 1; k < all.size(); ++k) CHECK(all[k - 1].id <= all[k].id, "spots are not in order of id");
        long missing = 0, hidden = 0;
        for (int j = 0; j < c.H; ++j)
            for (int i = 0; i < c.W; ++i) {
                StagedLayout one(source, 5, tile_codes(m, i, j));
                const InMap at{g, m, i, j};
                std::set<std::pair<int, int>> mine;
                for (const Spot& s : one.spots(1, dist, fw, fh)) {
                    mine.insert({s.x, s.y});
                    // every anchor a tile knows is an anchor of the map
                    if (at.inside(s.x, s.y, whole.w(), whole.h())) missing += !in_map.count({at.x(s.x, whole.w()), at.y(s.y, whole.h())});
                }
                // an element of the map that shows in the tile (or within reach of its smoothing) is known to the tile
                for (const Spot& s : all) {
                    for (int oy = -1; oy <= 1; ++oy)
                        for (int ox = -1; ox <= 1; ++ox) {
                            if (!c.wrap && (ox || oy)) continue;
                            // the anchor in the tile's own layout
                            const int tx = s.x + ox * whole.w() - (c.wrap ? i * g.T - g.band : i * g.T);
                            const int ty = s.y + oy * whole.h() - (c.wrap ? j * g.T - g.band : j * g.T);
                            const int lo = g.band - g.smooth, hi = g.band + g.T + g.smooth;
                            const bool shows = tx + fw > lo && tx < hi && ty + fh > lo && ty < hi;
                            if (shows) hidden += !mine.count({tx, ty});
                        }
                }
            }
        CHECK(missing == 0, "%ld anchors of tiles are not anchors of the map (%dx%d)", missing, c.W, c.H);
        CHECK(hidden == 0, "%ld elements show in a tile that does not know them (%dx%d)", hidden, c.W, c.H);
    }
    {
        // spacing: anchors lie about as far apart as asked, and never closer than half of that
        Staging g;
        g.codes = 64;
        g.variants = 16;
        StagedSource source(g, 21);
        const CodeMap m = hashed_codes(8, 8, true, g, 21);
        StagedLayout whole(source, 5, m);
        const std::vector<Spot> all = whole.spots(1, 6.0, 3, 3);
        double nearest = 1e9;
        std::vector<double> to_next(all.size(), 1e9);
        for (std::size_t a = 0; a < all.size(); ++a)
            for (std::size_t b = a + 1; b < all.size(); ++b) {
                int dx = std::abs(all[a].x - all[b].x), dy = std::abs(all[a].y - all[b].y);
                dx = std::min(dx, whole.w() - dx);
                dy = std::min(dy, whole.h() - dy);
                const double d = std::sqrt(static_cast<double>(dx * dx + dy * dy));
                nearest = std::min(nearest, d);
                to_next[a] = std::min(to_next[a], d);
                to_next[b] = std::min(to_next[b], d);
            }
        CHECK(nearest >= 3.0, "two anchors only %.1f pixels apart", nearest);
        double sum = 0;
        for (double d : to_next) sum += d;
        const double mean = sum / static_cast<double>(all.size());
        CHECK(mean > 4.5 && mean < 7.5, "mean distance to the nearest anchor: %.1f pixels", mean);
        const double per = static_cast<double>(whole.w() * whole.h()) / static_cast<double>(all.size());
        CHECK(per > 45 && per < 80, "one anchor per %.1f pixels", per);
        // no trace of the blocks: anchors are spread evenly over the positions within a tile
        std::vector<int> quarter(16, 0);
        for (const Spot& s : all) ++quarter[static_cast<std::size_t>(mod(s.y, g.T) / 8 * 4 + mod(s.x, g.T) / 8)];
        const auto [lo, hi] = std::minmax_element(quarter.begin(), quarter.end());
        CHECK(*hi * 2 <= *lo * 3, "anchors per 8-pixel square of the tile: %d to %d", *lo, *hi);
        // closer anchors when less distance is asked for
        const double per_dense = static_cast<double>(whole.w() * whole.h()) / static_cast<double>(whole.spots(1, 4.2, 3, 3).size());
        CHECK(per_dense < per * 0.75, "one anchor per %.1f pixels at 4.2 apart, %.1f at 6", per_dense, per);
        // other anchors for another key; the same for the same
        CHECK(whole.spots(2, 6.0, 3, 3)[0].id != all[0].id, "another key gives the same anchors");
        CHECK(whole.spots(1, 6.0, 3, 3)[0].id == all[0].id, "the same request gives other anchors");
    }
    {
        // an element too large to stay clear of the neighbours of a tile can only sit on a corner
        const Staging g;
        StagedSource source(g, 22);
        const CodeMap m = hashed_codes(2, 2, true, g, 22);
        const std::vector<Spot> big = StagedLayout(source, 5, m).spots(1, 12.0, 28, 28);
        CHECK(!big.empty() && big.size() <= 4 * 4, "%zu anchors for elements of 28 x 28", big.size());
    }
}
