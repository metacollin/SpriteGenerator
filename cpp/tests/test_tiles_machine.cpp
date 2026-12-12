// Tile generator checks for the surfaces of the machine age:
//  * machine_floors: concrete, tread plate and gratings lie on the lattice of tiles moved by half a tile; the joints
//    of concrete are sawn there, weeds grow where they cross, cracks come with the years; tread plate has its bars
//    in a herringbone; a grating is bars over a pit, with cables under it and the shadow of the bars in the holes
//  * machine_sheets: corrugated sheets have their ridges four pixels apart and end at the eaves of a wall nine pixels
//    high; copper is new, then brown, then green, and brass never turns green; riveted iron is plates that lap over
//    each other, with rows of rivets
//  * machine_scifi: plating is calm and the housing of a machine busy; the front of plating is a wall with a trim at
//    its top; the lights of a deck are circuits of Wireworld, frame by frame, and come round in eight frames
//  * machine_terrain: the stacks of the works and of the station fit together from tiles, at every age and in every
//    frame; the works have a canal across them with a bridge and a quay, and halls on the concrete with their doors on
//    the apron; in the station the decks cross it, every pit has a walk round it, and modules stand on the plating
//    with their doors on a deck
#include <algorithm>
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

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

int wrapped(int v, int n) { return ((v % n) + n) % n; }
int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

// A material drawn on a torus of n x n pixels.
Canvas drawn(const char* name, int n, uint64_t seed, uint64_t design = 0, int weather = 0, bool front = false, int frame = 0) {
    TorusLayout L(n, n, seed);
    Where where;
    where.design = design;
    where.weather = weather;
    where.front = front;
    where.frame = frame;
    return find_material(name)->draw(L, where);
}

// Where a pixel of a torus lies in its cell of the lattice of tiles moved by half a tile.
int cell(int v) { return wrapped(v + 16, 32); }

TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int grounds) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("machine_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(r.fork(static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2)).below(grounds));
    return m;
}

}  // namespace

TEST_SUITE(machine_floors) {
    const int n = 128;
    // ---- concrete
    long weeds_old = 0;
    for (const uint64_t seed : {3ULL, 4ULL}) {
        const Canvas c = drawn("concrete", n, seed);
        long joints = 0, astray = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const bool joint = cell(x) == 0 || cell(y) == 0;
                const bool dark = c.get(x, y).ramp == 3;
                joints += joint && dark;
                astray += dark != joint;
            }
        CHECK(joints == 2L * n * (n / 32) - (n / 32) * (n / 32) && astray == 0, "concrete seed %d: %ld pixels of joint, %ld astray of the joints in the middle of the tiles",
              static_cast<int>(seed), joints, astray);
        // with the years: cracks off the joints, more when old; weeds where the joints cross, when old
        long cracks[3] = {0, 0, 0}, weeds[3] = {0, 0, 0}, off_crossing = 0;
        for (int level = 0; level <= 2; ++level) {
            const Canvas k = drawn("concrete", n, seed, 0, level);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const Ink i = k.get(x, y);
                    cracks[level] += i.ramp == 3 && cell(x) != 0 && cell(y) != 0;
                    if (i.ramp != 4) continue;
                    ++weeds[level];
                    const int dx = std::min(cell(x), 32 - cell(x)), dy = std::min(cell(y), 32 - cell(y));
                    off_crossing += dx > 2 || dy > 2;
                }
        }
        CHECK(cracks[0] == 0 && cracks[1] > 0 && cracks[2] > cracks[1], "concrete seed %d: %ld, %ld and %ld pixels of cracks when new, worn and old", static_cast<int>(seed),
              cracks[0], cracks[1], cracks[2]);
        CHECK(weeds[0] == 0 && weeds[1] == 0 && off_crossing == 0, "concrete seed %d: weeds when new or worn (%ld, %ld), or %ld pixels of them away from a crossing of joints",
              static_cast<int>(seed), weeds[0], weeds[1], off_crossing);
        weeds_old += weeds[2];
        // from the front: a cast wall, the joints of its formwork every sixteen rows, a tie in each half of a panel
        const Canvas f = drawn("concrete", n, seed, 0, 0, true);
        long wrong = 0, ties = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const bool joint = cell(x) == 0 || y % 16 == 0;
                wrong += joint != (f.get(x, y).ramp == 3);
                ties += !joint && y % 16 == 8 && (cell(x) == 8 || cell(x) == 24) && f.get(x, y).tone == 2;
            }
        CHECK(wrong == 0 && ties == 2L * (n / 32) * (n / 16), "concrete seed %d from the front: %ld pixels of the formwork amiss, %ld ties", static_cast<int>(seed), wrong, ties);
    }
    CHECK(weeds_old > 0, "no weeds on old concrete");

    // ---- tread plate: in every lattice cell of six pixels a bar of three, every other one turned; the seams of the plates
    for (const uint64_t seed : {3ULL, 4ULL}) {
        const Canvas c = drawn("tread", n, seed);
        long seams = 0, cells = 0, bad = 0, rust = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                seams += (cell(x) == 0 || cell(y) == 0) != (c.get(x, y).ramp == 3);
                rust += c.get(x, y).ramp == 2;
            }
        for (int cy = 0; cy < n / 32; ++cy)
            for (int cx = 0; cx < n / 32; ++cx)
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i) {
                        if ((i == 0 || i == 3) && (j == 0 || j == 3)) continue;  // (the bolts sit there)
                        // the lattice cell (i, j) of the plate whose cell starts at (32 cx - 16, 32 cy - 16): pixels 2 + 6 i to 7 + 6 i
                        const int x0 = 32 * cx - 16 + 2 + 6 * i, y0 = 32 * cy - 16 + 2 + 6 * j;
                        const bool down = ((i + j) & 1) == 0;
                        int bars = 0, placed = 0;
                        for (int v = 0; v < 6; ++v)
                            for (int u = 0; u < 6; ++u) {
                                const Ink k = c.get(wrapped(x0 + u, n), wrapped(y0 + v, n));
                                if (k.kind != 2) continue;
                                ++bars;
                                const int bu = down ? u : 4 - u;
                                placed += bu >= 1 && bu <= 3 && v == bu;
                            }
                        ++cells;
                        bad += !(bars == 3 && placed == 3);
                    }
        CHECK(seams == 0 && bad == 0 && rust == 0, "tread seed %d: %ld seam pixels amiss, %ld of %ld cells without their bar, %ld pixels of rust when new", static_cast<int>(seed),
              seams, bad, cells, rust);
        const Canvas old = drawn("tread", n, seed, 0, 2);
        long old_rust = 0;
        for (const Ink& k : old.px) old_rust += k.ramp == 2;
        CHECK(old_rust > 0 && old_rust * 10 < n * n, "tread seed %d: %ld pixels of rust on old plate", static_cast<int>(seed), old_rust);
    }

    // ---- grating: the frame, bearing bars every three pixels, cross bars every eight; holes onto the pit, the shadow of
    // the bars in them, and cables under the floor
    for (const uint64_t seed : {3ULL, 4ULL}) {
        const Canvas c = drawn("grating", n, seed);
        long wrong = 0, holes = 0, cables = 0, shade = 0, unshaded = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int lx = cell(x), ly = cell(y);
                const bool frame = lx <= 1 || ly <= 1 || lx == 31 || ly == 31;
                const bool bar = frame || lx % 3 == 1 || ly % 8 == 4;
                const Ink k = c.get(x, y);
                wrong += bar != (k.kind == 1) || (bar && k.ramp != 0) || (!bar && k.ramp != 1 && k.ramp != 2);
                if (bar) continue;
                ++holes;
                cables += k.ramp == 2;
                const bool behind = c.get(wrapped(x - 1, n), y).kind == 1 || c.get(x, wrapped(y - 1, n)).kind == 1;
                if (behind) shade += k.ramp == 1 && k.tone == 2;
                else unshaded += k.ramp == 1 && k.tone == 2;
            }
        CHECK(wrong == 0, "grating seed %d: %ld pixels are not what the lattice says", static_cast<int>(seed), wrong);
        CHECK(cables * 20 > holes && cables * 2 < holes && shade > holes / 3 && unshaded == 0, "grating seed %d: of %ld holes %ld show cables, %ld lie in shadow (%ld astray)",
              static_cast<int>(seed), holes, cables, shade, unshaded);
    }
}

TEST_SUITE(machine_sheets) {
    const int n = 64;
    // ---- corrugated sheets: the ridges, the eaves, the designs
    const Material* tin = find_material("tin");
    CHECK(tin && tin->designs == 3 && tin->design, "sheet metal comes in %d designs", tin ? tin->designs : 0);
    for (int design = 0; design < (tin ? tin->designs : 0); ++design)
        for (const bool front : {false, true}) {
            const Canvas c = drawn("tin", n, 5, static_cast<uint64_t>(design), 0, front);
            double sum[4] = {0, 0, 0, 0};
            long count[4] = {0, 0, 0, 0}, sheet = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const int lx = cell(x), ly = wrapped(y - 11, 32);
                    if (lx == 0 || (!front && (ly == 0 || ly == 31 || ly == 6 || ly == 22))) continue;
                    sum[lx % 4] += c.get(x, y).tone;
                    ++count[lx % 4];
                    sheet += c.get(x, y).ramp == 1 + design;
                }
            double m[4];
            for (int k = 0; k < 4; ++k) m[k] = sum[k] / std::max(1L, count[k]);
            CHECK(m[1] > m[0] && m[0] > m[2] && m[2] > m[3] && m[1] - m[3] >= 3.0, "tin %d%s: the ridges in tones %.2f %.2f %.2f %.2f", design, front ? " from the front" : "", m[0], m[1],
                  m[2], m[3]);
            CHECK(sheet * 10 >= (count[0] + count[1] + count[2] + count[3]) * 9, "tin %d%s: the sheets are not of their design's ramp", design, front ? " from the front" : "");
            if (front) continue;
            // the lower end of a sheet lies at row 10 of a tile, lit; under it, the next sheet in its shadow
            double row10 = 0, row11 = 0;
            for (int y = 10; y < n; y += 32)
                for (int x = 0; x < n; ++x) row10 += c.get(x, y).tone, row11 += c.get(x, y + 1).tone;
            CHECK(row10 > row11 + 2.0 * n * (n / 32), "tin %d: the eaves are not the lower end of a sheet (%.1f, %.1f)", design, row10, row11);
        }

    // ---- copper turns brown, then green; brass darkens
    for (const uint64_t seed : {3ULL, 4ULL}) {
        long share[2][3][7] = {};
        for (int design = 0; design < 2; ++design)
            for (int level = 0; level <= 2; ++level) {
                const Canvas c = drawn("copper", n, seed, static_cast<uint64_t>(design), level);
                for (const Ink& k : c.px) ++share[design][level][std::min<int>(k.ramp, 6)];
            }
        const long all = static_cast<long>(n) * n;
        const auto green = [&](int d, int level) { return share[d][level][2] + share[d][level][3]; };
        CHECK(share[0][0][0] == all, "copper seed %d: new copper is not all bright (%ld of %ld)", static_cast<int>(seed), share[0][0][0], all);
        CHECK(share[0][1][1] * 10 > all * 6 && green(0, 1) * 100 > all && green(0, 1) * 4 < all, "copper seed %d, worn: %ld brown, %ld green of %ld", static_cast<int>(seed),
              share[0][1][1], green(0, 1), all);
        CHECK(green(0, 2) * 10 > all * 4 && green(0, 2) > green(0, 1), "copper seed %d, old: %ld green of %ld", static_cast<int>(seed), green(0, 2), all);
        CHECK(share[1][0][5] == all && share[1][2][6] == all && green(1, 1) + green(1, 2) == 0, "copper seed %d: brass is not yellow when new and darkened when old, or turns green",
              static_cast<int>(seed));
        // the standing seams, every eight pixels, lit, and their shadow beside them
        const Canvas c = drawn("copper", n, seed);
        long seams = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (wrapped(x + 16, 8) == 0) seams += c.get(x, y).tone >= 7 && c.get(wrapped(x + 1, n), y).tone <= 3;
        CHECK(seams == static_cast<long>(n) * (n / 8), "copper seed %d: %ld pixels of standing seam", static_cast<int>(seed), seams);
    }

    // ---- riveted iron: the edge of every cell is the shadow of a lapping plate; rows of rivets, each with its shadow
    for (const uint64_t seed : {3ULL, 4ULL})
        for (int design = 0; design < 2; ++design) {
            const Canvas c = drawn("iron", n, seed, static_cast<uint64_t>(design));
            long edges = 0, rivets = 0, shadows = 0, paint = 0, rust = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const Ink k = c.get(x, y);
                    if (cell(x) == 31 || cell(y) == 31) edges += k.ramp == 3;
                    paint += k.ramp == 4;
                    rust += k.ramp == 2;
                    if (k.kind != 2) continue;
                    ++rivets;
                    shadows += c.get(wrapped(x + 1, n), wrapped(y + 1, n)).tone == 3;
                }
            const long cells = (n / 32) * (n / 32), all = static_cast<long>(n) * n;
            CHECK(edges == 2L * n * (n / 32) - cells, "iron %d seed %d: %ld pixels of the cells' edges in the dark", design, static_cast<int>(seed), edges);
            CHECK(rivets >= 20 * cells && shadows * 10 >= rivets * 9, "iron %d seed %d: %ld rivets, %ld with their shadow", design, static_cast<int>(seed), rivets, shadows);
            CHECK(rust == 0 && (design == 1) == (paint * 2 > all), "iron %d seed %d: %ld pixels of rust, %ld of paint", design, static_cast<int>(seed), rust, paint);
            const Canvas old = drawn("iron", n, seed, static_cast<uint64_t>(design), 2);
            long old_rust = 0;
            for (const Ink& k : old.px) old_rust += k.ramp == 2;
            CHECK(old_rust * 100 > all && old_rust * 3 < all, "iron %d seed %d: %ld pixels of rust when old", design, static_cast<int>(seed), old_rust);
        }
}

TEST_SUITE(machine_scifi) {
    const int n = 96;
    // ---- plating is calm, the housing of a machine busy
    const Material* hull = find_material("hull");
    CHECK(hull && hull->designs == 2 && hull->design, "the hull comes in %d designs", hull ? hull->designs : 0);
    for (const uint64_t seed : {3ULL, 4ULL}) {
        long lit[2] = {0, 0}, dark[2] = {0, 0}, busy[2] = {0, 0}, seams[2] = {0, 0}, edges[2] = {0, 0};
        for (int design = 0; design < 2; ++design) {
            const Canvas c = drawn("hull", n, seed, static_cast<uint64_t>(design));
            for (const Ink& k : c.px) {
                lit[design] += k.ramp == 2 || k.ramp == 3;  // hazard stripes and lights
                dark[design] += k.ramp == 1;
                busy[design] += k.kind == 1 && (k.tone == 2 || k.tone == 3 || k.tone == 6);  // vents, grilles, recesses, bolts
                seams[design] += k.kind == 0;
                edges[design] += k.kind == 1 && k.tone == 7;
            }
        }
        const long all = static_cast<long>(n) * n;
        CHECK(lit[0] == 0 && lit[1] > 0, "hull seed %d: %ld and %ld pixels of stripes and lights on plating and on housing", static_cast<int>(seed), lit[0], lit[1]);
        CHECK(dark[0] * 3 < all && dark[1] * 2 > all, "hull seed %d: %ld and %ld pixels of the darker panels on plating and on housing", static_cast<int>(seed), dark[0], dark[1]);
        CHECK(busy[0] * 3 < busy[1] * 2 && busy[0] * 20 < all, "hull seed %d: %ld and %ld pixels of vents, grilles and the like on plating and on housing", static_cast<int>(seed), busy[0],
              busy[1]);
        for (int design = 0; design < 2; ++design)
            CHECK(seams[design] * 20 > all && seams[design] * 4 < all && edges[design] * 2 > seams[design], "hull %d seed %d: %ld pixels of seams, %ld of lit edges", design,
                  static_cast<int>(seed), seams[design], edges[design]);
        // from the front: a trim along row 11, a kick plate from row 18
        const Canvas f = drawn("hull", n, seed, 0, 0, true);
        long trim = 0, kick = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                if (y % 32 == 11) trim += f.get(x, y).tone == 7;
                if (y % 32 >= 18) kick += f.get(x, y).tone <= 3;
            }
        CHECK(trim == static_cast<long>(n) * (n / 32) && kick == static_cast<long>(n) * (n / 32) * 14, "hull seed %d from the front: %ld pixels of trim, %ld of kick plate",
              static_cast<int>(seed), trim, kick);
    }

    // ---- the deck: its lights are Wireworld. Read the circuit out of each frame (head: the bright light, tail: the
    // dim one, conductor: the dark glass), run it a generation, and it is the circuit of the next frame.
    for (const uint64_t seed : {3ULL, 4ULL, 5ULL}) {
        std::vector<Canvas> frames;
        for (int f = 0; f <= kDeckFrames; ++f) frames.push_back(drawn("deck", n, seed, 0, 0, false, f));
        const auto circuit = [&](const Canvas& c) {
            Grid g(n, n);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const Ink k = c.get(x, y);
                    if (k.kind != 2) continue;
                    if (k.ramp == 1 && k.tone == 8) g.at(x, y) = kWireHead;
                    else if (k.ramp == 1 && k.tone == 5) g.at(x, y) = kWireTail;
                    else if (k.ramp == 2) g.at(x, y) = kWireConductor;
                }
            return g;
        };
        long heads0 = 0;
        for (const uint8_t v : circuit(frames[0]).v) heads0 += v == kWireHead;
        CHECK(heads0 > 0, "deck seed %d: no lights", static_cast<int>(seed));
        int follows = 0, same_heads = 0, moves = 0;
        for (int f = 0; f < kDeckFrames; ++f) {
            const Grid now = circuit(frames[static_cast<std::size_t>(f)]), next = circuit(frames[static_cast<std::size_t>(f + 1)]);
            follows += wireworld(now, 1, true).v == next.v;
            long heads = 0;
            for (const uint8_t v : now.v) heads += v == kWireHead;
            same_heads += heads == heads0;
            moves += !(frames[static_cast<std::size_t>(f)].px == frames[static_cast<std::size_t>(f + 1)].px);
        }
        CHECK(follows == kDeckFrames && same_heads == kDeckFrames && moves == kDeckFrames, "deck seed %d: %d of 8 frames follow by Wireworld, %d keep their electrons, %d move",
              static_cast<int>(seed), follows, same_heads, moves);
        CHECK(frames[0].px == frames[static_cast<std::size_t>(kDeckFrames)].px, "deck seed %d does not come round in %d frames", static_cast<int>(seed), kDeckFrames);
    }
    CHECK(find_material("deck") && find_material("deck")->frames == kDeckFrames && find_material("hull")->frames == 1, "the deck does not move in %d frames, or the hull moves",
          kDeckFrames);
}

TEST_SUITE(machine_terrain) {
    const std::vector<Ground> works = works_grounds(), station = station_grounds();
    {
        const char* const names[] = {"water", "dirt", "concrete", "tread", "grating", "iron", "shed", "hall"};
        bool same = works.size() == 8;
        for (std::size_t k = 0; same && k < works.size(); ++k) same = std::string_view(name_of(works[k])) == names[k];
        CHECK(same, "the works' grounds are not water, dirt, concrete, tread, grating, iron, shed, hall");
        CHECK(works.size() == 8 && works[0].straight && works[6].raised == 9 && works[6].cut == find_material("concrete") && works[7].raised == 9 &&
                  works[7].material == find_material("copper") && works[7].cut == find_material("iron"),
              "the canal is not straight, or the shed and the hall do not stand on their walls");
        const char* const deck[] = {"grating", "hull", "deck", "tread", "bulkhead"};
        same = station.size() == 5;
        for (std::size_t k = 0; same && k < station.size(); ++k) same = std::string_view(name_of(station[k])) == deck[k];
        CHECK(same, "the station's grounds are not grating, hull, deck, tread, bulkhead");
        CHECK(station.size() == 5 && station[1].design == 0 && station[4].design == 1 && station[4].raised == 9 && station[4].face == Face::masonry &&
                  station[4].cut == find_material("hull"),
              "the bulkhead is not the housing of a machine on a front of its own plating");
    }

    // ---- they fit together from tiles: the sample maps and patchwork, at every age, in two frames
    struct Case {
        bool is_works;
        int codes, level, biome;
        uint64_t seed;
    };
    const Case cases[] = {{true, 4, 0, 0, 1}, {true, 4, 2, 1, 2}, {true, 1, 1, 0, 3}, {false, 4, 0, 1, 1}, {false, 2, 2, 0, 2}, {false, 1, 1, 1, 3}};
    for (const Case& c : cases) {
        Staging g;
        g.codes = c.codes;
        const std::vector<Ground> stack = weathered(c.is_works ? works : station, c.level);
        const TileMap sample = c.is_works ? works_map(c.seed, g) : station_map(c.seed, g);
        TileMap patch = patchwork(7, 5, g, c.seed, static_cast<int>(stack.size()));
        fit_codes(patch, stack, g);
        Tiler tiler(stack, g, Tint{c.biome, c.seed}, c.seed);
        CHECK(tiler.frames() == 8, "%s: %d frames", c.is_works ? "works" : "station", tiler.frames());
        for (const TileMap* m : {&sample, static_cast<const TileMap*>(&patch)})
            for (const int frame : {0, 3}) {
                const Image tiles = tiler.assemble(*m, frame), whole = tiler.render(*m, frame);
                long clear = 0;
                for (int y = 0; y < whole.height; ++y)
                    for (int x = 0; x < whole.width; ++x) clear += alpha(whole.get(x, y)) != 255;
                CHECK(differing_pixels(tiles, whole) == 0 && clear == 0, "%s %s, %d codes, age %d, seed %d, frame %d: %ld pixels differ between the map and its tiles, %ld not opaque",
                      c.is_works ? "works" : "station", m == &sample ? "map" : "patchwork", c.codes, c.level, static_cast<int>(c.seed), frame, differing_pixels(tiles, whole), clear);
            }
        // the station's decks move; a station without them does not
        if (!c.is_works && c.seed == 1) {
            const Image a = tiler.assemble(sample, 0), b = tiler.assemble(sample, 1);
            CHECK(differing_pixels(a, b) > 0, "the station looks the same in two frames");
        }
    }

    // ---- the maps
    const Staging g;
    std::set<uint64_t> seen_works, seen_stations;
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL}) {
        TileMap m = works_map(seed, g);
        const std::vector<Building> halls = works_buildings(seed, g);
        std::vector<int> layout(m.ground.begin(), m.ground.end());
        for (const Building& b : halls) layout.insert(layout.end(), {b.x, b.y, b.w, b.h});
        seen_works.insert(sgtest::fnv64(layout.data(), layout.size() * sizeof(int)));
        const int W = m.W + 1, H = m.H + 1;
        // the canal: two rows of water from one side of the map to the other, but for the bridge; the quay above it
        int canal = -1;
        for (int j = 0; j + 1 < H && canal < 0; ++j) {
            int water = 0;
            for (int i = 0; i < W; ++i) water += m.at(i, j) == 0 && m.at(i, j + 1) == 0;
            if (water >= W - 3) canal = j;
        }
        int bridge = 0, quay = 0, count[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        for (const uint8_t v : m.ground) ++count[v & 7];
        if (canal >= 1)
            for (int i = 0; i < W; ++i) {
                bridge += m.at(i, canal) == 3 && m.at(i, canal + 1) == 3;
                quay += m.at(i, canal - 1) == 5 || m.at(i, canal - 1) == 3;
            }
        CHECK(canal >= 1 && bridge >= 2 && bridge <= 3 && quay == W, "works seed %d: the canal at row %d, a bridge %d corners wide, a quay of %d of %d", static_cast<int>(seed), canal, bridge,
              quay, W);
        CHECK(count[4] >= 4 && count[6] == 0 && count[7] == 0 && count[1] > 0, "works seed %d: %d grating, %d shed, %d hall, %d dirt corners", static_cast<int>(seed), count[4],
              count[6], count[7], count[1]);
        // the halls: three or more, on concrete, their doors on the apron of tread plate; the map passes
        MapSpec spec;
        spec.W = m.W, spec.H = m.H, spec.seed = seed;
        spec.layers = {{"works", m.ground}};
        spec.buildings = halls;
        std::string why;
        CHECK(check_map(spec, why), "works seed %d: %s", static_cast<int>(seed), why.c_str());
        int on_concrete = 0, under = 0, doors_on_tread = 0;
        for (const Building& b : halls) {
            on_concrete += b.kind == "hall";
            for (int j = b.y + 1; j < b.y + b.h; ++j)
                for (int i = b.x + 1; i < b.x + b.w; ++i) under += m.at(i, j) != 2;
            const BuildingOpening door = building_openings(b, seed)[0];
            doors_on_tread += m.at(((door.x0 + door.x1) / 2 + 16) / 32, b.y + b.h) == 3;
        }
        CHECK(halls.size() >= 3 && on_concrete == static_cast<int>(halls.size()) && under == 0 && doors_on_tread == static_cast<int>(halls.size()),
              "works seed %d: %zu halls, %d corners under them not concrete, %d doors on tread plate", static_cast<int>(seed), halls.size(), under, doors_on_tread);

        TileMap s = station_map(seed, g);
        const std::vector<Building> modules = station_buildings(seed, g);
        std::vector<int> slayout(s.ground.begin(), s.ground.end());
        for (const Building& b : modules) slayout.insert(slayout.end(), {b.x, b.y, b.w, b.h});
        seen_stations.insert(sgtest::fnv64(slayout.data(), slayout.size() * sizeof(int)));
        // the decks cross the map; every corner of a pit has a walk or the pit around it
        int deck_rows = 0, deck_cols = 0, open = 0, bulkheads = 0;
        const int SW = s.W + 1, SH = s.H + 1;  // (the station is not the works' size)
        for (int j = 0; j < SH; ++j) {
            int d = 0;
            for (int i = 0; i < SW; ++i) d += s.at(i, j) == 2;
            deck_rows += d >= SW - 2;
        }
        for (int i = 0; i < SW; ++i) {
            int d = 0;
            for (int j = 0; j < SH; ++j) d += s.at(i, j) == 2;
            deck_cols += d >= SH - 2;
        }
        for (int j = 0; j < SH; ++j)
            for (int i = 0; i < SW; ++i) {
                bulkheads += s.at(i, j) == 4;
                if (s.at(i, j) != 0) continue;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di) {
                        const int a = i + di, b = j + dj;
                        if (a >= 0 && b >= 0 && a < SW && b < SH) open += s.at(a, b) != 0 && s.at(a, b) != 3;
                    }
            }
        CHECK(deck_rows >= 2 && deck_cols >= 1 && open == 0 && bulkheads == 0, "station seed %d: %d rows and %d columns of deck, %d corners beside a pit with no walk, %d of bulkhead",
              static_cast<int>(seed), deck_rows, deck_cols, open, bulkheads);
        // the modules: four or more, on plating, their doors on a deck; the map passes
        MapSpec sspec;
        sspec.W = s.W, sspec.H = s.H, sspec.seed = seed;
        sspec.layers = {{"station", s.ground}};
        sspec.buildings = modules;
        std::string swhy;
        CHECK(check_map(sspec, swhy), "station seed %d: %s", static_cast<int>(seed), swhy.c_str());
        int off_plating = 0, doors_on_deck = 0;
        for (const Building& b : modules) {
            for (int j = b.y + 1; j < b.y + b.h; ++j)
                for (int i = b.x + 1; i < b.x + b.w; ++i) off_plating += s.at(i, j) != 1;
            const BuildingOpening door = building_openings(b, seed)[0];
            doors_on_deck += s.at(((door.x0 + door.x1) / 2 + 16) / 32, b.y + b.h) == 2;
        }
        CHECK(modules.size() >= 4 && off_plating == 0 && doors_on_deck == static_cast<int>(modules.size()), "station seed %d: %zu modules, %d corners under them not plating, %d doors on a deck",
              static_cast<int>(seed), modules.size(), off_plating, doors_on_deck);
    }
    CHECK(seen_works.size() == 4 && seen_stations.size() == 4, "four seeds give %zu works and %zu stations", seen_works.size(), seen_stations.size());
}
