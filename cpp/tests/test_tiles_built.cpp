// Tile generator checks for the built grounds of the town, and for winter:
//  * built_floors: a mosaic is laid in panels of two-pixel stones, every panel the same under each turn and mirror of
//    the square, and the panels of a floor do not all show one figure; glazed tiles lie on a lattice of sixteen
//    pixels, and the figure on every tile has the symmetries of the square; with the years stones and tiles go, moss
//    comes, and what was laid stays where it was
//  * built_roofs: the courses of every roof end at the eaves of a wall nine pixels high, and every other course lies
//    half a shingle to the side; on two roofs the coloured shingles hold the sums of the two that lie on them, modulo 2
//    (rule 90) and modulo 4
//  * built_walls: dressed stone seen from the front lies in courses, and a rampart leaves the gaps between its merlons
//    without colour; in the terrain the walk shows through them
//  * built_terrain: the stacks of the town and of winter fit together from tiles, at every age; the town has one gate
//    in a closed rampart and one way over its moat; the pond of the winter map has its open water in the ice
//  * winter_grounds: snow lies in two whites, with few mounds that throw their shadow down and to the right; ice is
//    two blues with patches of rime and some cracks; what stands in the snow has snow on it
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

// A material drawn on a torus of n x n pixels, in a design, at an age.
Canvas drawn(const char* name, int n, uint64_t seed, uint64_t design = 0, int weather = 0, bool front = false) {
    TorusLayout L(n, n, seed);
    Where where;
    where.design = design;
    where.weather = weather;
    where.front = front;
    return find_material(name)->draw(L, where);
}

// A map with the given grounds in blocks of two by two corners, picked by a hash.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int grounds) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("built_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(r.fork(static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2)).below(grounds));
    return m;
}

int ground_named(const std::vector<Ground>& stack, std::string_view name) {
    for (std::size_t k = 0; k < stack.size(); ++k)
        if (name == name_of(stack[k])) return static_cast<int>(k);
    return -1;
}

// The corners that can be walked to from the edge of the map, from a corner to the next one beside, above or below
// it, over none of the grounds in `walls`.
std::vector<uint8_t> from_the_edge(const TileMap& m, const std::vector<int>& walls) {
    const int W = m.W + 1, H = m.H + 1;
    const auto blocked = [&](int c) { return std::find(walls.begin(), walls.end(), m.ground[static_cast<std::size_t>(c)]) != walls.end(); };
    std::vector<uint8_t> seen(static_cast<std::size_t>(W) * H, 0);
    std::vector<int> open;
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) {
            const int c = j * W + i;
            if ((i == 0 || j == 0 || i == W - 1 || j == H - 1) && !blocked(c)) seen[static_cast<std::size_t>(c)] = 1, open.push_back(c);
        }
    while (!open.empty()) {
        const int c = open.back();
        open.pop_back();
        const int i = c % W, j = c / W;
        const int next[4][2] = {{i + 1, j}, {i - 1, j}, {i, j + 1}, {i, j - 1}};
        for (const auto& n : next) {
            if (n[0] < 0 || n[1] < 0 || n[0] >= W || n[1] >= H) continue;
            const int d = n[1] * W + n[0];
            if (seen[static_cast<std::size_t>(d)] || blocked(d)) continue;
            seen[static_cast<std::size_t>(d)] = 1;
            open.push_back(d);
        }
    }
    return seen;
}

// every colour of the given ramps of a material
std::set<uint32_t> colours_of(const Inks& inks, std::initializer_list<int> ramps) {
    std::set<uint32_t> out;
    for (const int r : ramps) out.insert(inks.ramps[static_cast<std::size_t>(r)].begin(), inks.ramps[static_cast<std::size_t>(r)].end());
    return out;
}

}  // namespace

TEST_SUITE(built_floors) {
    // ---- the mosaic
    const Material* mosaic = find_material("mosaic");
    CHECK(mosaic && mosaic->designs == 4 && mosaic->design, "the mosaic comes in %d designs", mosaic ? mosaic->designs : 0);
    for (int design = 0; design < (mosaic ? mosaic->designs : 0); ++design)
        for (const uint64_t seed : {3ULL, 4ULL}) {
            const int n = 128;
            const Canvas c = drawn("mosaic", n, seed, static_cast<uint64_t>(design));
            // A stone is two pixels each way: one ramp over the four of them. The stones lie in panels sixteen
            // stones a side with a corner of the map in the middle, and a panel is the same under every turn and
            // mirror of the square.
            long split = 0, unlike = 0, bare = 0;
            std::set<uint64_t> figures;  // (by a hash of their stones)
            for (int ty = 0; ty < n / 2; ++ty)
                for (int tx = 0; tx < n / 2; ++tx) {
                    const uint8_t ramp = c.get(2 * tx, 2 * ty).ramp;
                    split += c.get(2 * tx + 1, 2 * ty).ramp != ramp || c.get(2 * tx, 2 * ty + 1).ramp != ramp || c.get(2 * tx + 1, 2 * ty + 1).ramp != ramp;
                    bare += ramp == 0 || ramp == 6;  // (the bed, moss)
                    const int cx = wrapped(tx + 8, 16), cy = wrapped(ty + 8, 16);
                    const auto at = [&](int sx, int sy) { return c.get(wrapped(2 * (tx - cx + sx), n), wrapped(2 * (ty - cy + sy), n)).ramp; };
                    unlike += at(15 - cx, cy) != ramp || at(cx, 15 - cy) != ramp || at(cy, cx) != ramp;
                    if (cx == 0 && cy == 0) {
                        std::vector<uint8_t> figure;
                        for (int sy = 2; sy < 14; ++sy)
                            for (int sx = 2; sx < 14; ++sx) figure.push_back(at(sx, sy));
                        figures.insert(sgtest::fnv64(figure.data(), figure.size()));
                    }
                }
            CHECK(split == 0, "mosaic %d seed %d: %ld stones are not of one colour", design, static_cast<int>(seed), split);
            CHECK(unlike == 0, "mosaic %d seed %d: %ld stones differ from their mirror images in their panel", design, static_cast<int>(seed), unlike);
            CHECK(bare == 0, "mosaic %d seed %d: %ld stones are missing from a new floor", design, static_cast<int>(seed), bare);
            CHECK(figures.size() >= 2, "mosaic %d seed %d: the 16 panels show %zu figures", design, static_cast<int>(seed), figures.size());
            // With the years stones go, in patches, and moss takes the bed; the stones that stay lie where they lay.
            long gone[3] = {0, 0, 0}, green[3] = {0, 0, 0}, moved = 0;
            for (int level = 1; level <= 2; ++level) {
                const Canvas old = drawn("mosaic", n, seed, static_cast<uint64_t>(design), level);
                for (std::size_t i = 0; i < old.px.size(); ++i) {
                    const Ink was = c.px[i], now = old.px[i];
                    gone[level] += now.ramp == 0;
                    green[level] += now.ramp == 6;
                    moved += now.ramp != 0 && now.ramp != 6 && now.ramp != was.ramp;
                }
            }
            const long all = static_cast<long>(n) * n;
            CHECK(gone[1] > 0 && gone[2] > gone[1] && gone[2] * 3 < all, "mosaic %d seed %d: %ld and %ld pixels of bare bed when worn and old", design, static_cast<int>(seed),
                  gone[1], gone[2]);
            CHECK(green[2] > 0, "mosaic %d seed %d: no moss on an old floor", design, static_cast<int>(seed));
            CHECK(moved == 0, "mosaic %d seed %d: %ld pixels of stone have another colour when old", design, static_cast<int>(seed), moved);
        }

    // ---- glazed tiles
    const Material* glazed = find_material("glazed");
    CHECK(glazed && glazed->designs == 6 && glazed->design, "the glazed tiles come in %d designs", glazed ? glazed->designs : 0);
    for (int design = 0; design < (glazed ? glazed->designs : 0); ++design)
        for (const uint64_t seed : {3ULL, 4ULL}) {
            const int n = 96;
            const Canvas c = drawn("glazed", n, seed, static_cast<uint64_t>(design));
            // the joints: every sixteenth row and column, counted from the origin of the world; inside them the tile,
            // all of it glazed or fired clay but for a corner that has broken off now and then
            long joints = 0, faces = 0, unlike = 0, chipped = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const int lx = x % 16, ly = y % 16;
                    const uint8_t ramp = c.get(x, y).ramp;
                    const bool corner = (lx == 0 || lx == 14) && (ly == 0 || ly == 14);
                    if (lx == 15 || ly == 15) {
                        joints += ramp != 0;
                        continue;
                    }
                    if (corner) {
                        chipped += ramp == 0;
                        continue;
                    }
                    faces += ramp == 0 || ramp == 6;
                    // the figure has the symmetries of the square (the corners aside: they may have broken off)
                    const auto at = [&](int i, int j) { return c.get(x - lx + i, y - ly + j).ramp; };
                    unlike += at(14 - lx, ly) != ramp || at(lx, 14 - ly) != ramp || at(ly, lx) != ramp;
                }
            CHECK(joints == 0, "glazed %d seed %d: %ld pixels of the joints are not joint", design, static_cast<int>(seed), joints);
            CHECK(faces == 0, "glazed %d seed %d: %ld pixels inside the tiles are joint or moss", design, static_cast<int>(seed), faces);
            CHECK(unlike == 0, "glazed %d seed %d: %ld pixels differ from their mirror images in their tile", design, static_cast<int>(seed), unlike);
            // (one tile in twelve, about, and on a new floor no tile has lost more than a corner)
            CHECK(chipped * 3 < 36, "glazed %d seed %d: %ld corners have broken off of 36 new tiles", design, static_cast<int>(seed), chipped);
            // With the years tiles crack, break off at the corners, are replaced by plain ones; moss grows out of the
            // joints. The lattice stays.
            const Canvas old = drawn("glazed", n, seed, static_cast<uint64_t>(design), 2);
            long green = 0, moved = 0, changed = 0;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const int lx = x % 16, ly = y % 16;
                    const uint8_t ramp = old.get(x, y).ramp;
                    green += ramp == 6;
                    changed += !(old.get(x, y) == c.get(x, y));
                    // a joint is a joint still, under the moss; a tile is a tile, but for a corner that broke off
                    if (lx == 15 || ly == 15) moved += ramp != 0 && ramp != 6;
                    else if (!((lx == 0 || lx == 14) && (ly == 0 || ly == 14))) moved += ramp == 0;
                }
            CHECK(green > 0 && green * 5 < n * n, "glazed %d seed %d: %ld pixels of moss on an old floor", design, static_cast<int>(seed), green);
            CHECK(moved == 0, "glazed %d seed %d: %ld pixels of joint and tile have changed places when old", design, static_cast<int>(seed), moved);
            CHECK(changed * 10 > n * n, "glazed %d seed %d: only %ld pixels show the years", design, static_cast<int>(seed), changed);
        }
}

TEST_SUITE(built_roofs) {
    const Material* roof = find_material("shingles");
    CHECK(roof && roof->designs == 6 && roof->design, "the shingles come in %d designs", roof ? roof->designs : 0);
    if (!roof) return;
    const int n = 64;
    for (int design = 0; design < roof->designs; ++design)
        for (const uint64_t seed : {3ULL, 4ULL}) {
            const Canvas c = drawn("shingles", n, seed, static_cast<uint64_t>(design));
            const std::string name = roof->design(design);
            const bool pantiles = name == "pantiles";
            // The eaves of a roof on a wall nine pixels high lie at row 10 of a tile (the wall covers the next): the
            // lower end of a course, in the light; the row under it is the top of the next course, in its shadow.
            const auto mean_tone = [&](int row) {
                double sum = 0;
                for (int y = row; y < n; y += 32)
                    for (int x = 0; x < n; ++x) sum += c.get(x, y).tone;
                return sum / (n * (n / 32));
            };
            CHECK(mean_tone(10) > mean_tone(11) + 1.0, "roof %d (%s) seed %d: the eaves are not the lower end of a course (tones %.2f and %.2f)", design, name.c_str(),
                  static_cast<int>(seed), mean_tone(10), mean_tone(11));
            // Every other course lies half a shingle to the side: the gaps between the shingles of a course (dark
            // in the middle of the course) are eight pixels apart, and those of the next course halfway between.
            if (!pantiles) {
                const int h = name.find("shakes") != std::string::npos ? 8 : 4;
                std::set<int> phases[2];
                for (int y = 0; y < n; ++y) {
                    const int row = (y + 5) / h, ly = (y + 5) % h;
                    if (ly != h / 2) continue;
                    for (int x = 0; x < n; ++x)
                        if (c.get(x, y).tone <= 2) phases[row & 1].insert(x % 8);
                }
                CHECK(phases[0].size() == 1 && phases[1].size() == 1 && *phases[0].begin() != *phases[1].begin() &&
                          wrapped(*phases[0].begin() - *phases[1].begin(), 8) == 4,
                      "roof %d (%s) seed %d: the gaps of the courses are at %zu and %zu places", design, name.c_str(), static_cast<int>(seed), phases[0].size(), phases[1].size());
            }
        }
    // The coloured shingles: on the ring of four shingles to a tile, each holds the sum of the two that lie on it
    // (itself above, and the one half a shingle to the side: to the right on an odd course, to the left on an even
    // one), modulo 2 for the red slates and modulo 4 for the glazed clay. A pennant starts from one shingle at the
    // top of every tile.
    struct Coloured {
        int design, mod;
        std::vector<int> holds;  // the ramps of the shingles that hold 1, 2, 3
    };
    const Coloured kinds[] = {{2, 2, {8}}, {4, 4, {13, 14, 9}}};
    for (const Coloured& k : kinds)
        for (const uint64_t seed : {3ULL, 4ULL}) {
            const Canvas c = drawn("shingles", n, seed, static_cast<uint64_t>(k.design));
            // what the shingle in course `row`, column `col` holds: by the ramp of a pixel in its middle
            const auto holds = [&](int col, int row) {
                const int shift = (row & 1) ? 4 : 0;
                const uint8_t ramp = c.get(wrapped(col * 8 + shift + 2, n), wrapped(row * 4 - 5 + 1, n)).ramp;
                for (std::size_t v = 0; v < k.holds.size(); ++v)
                    if (ramp == k.holds[v]) return static_cast<int>(v) + 1;
                return 0;
            };
            long wrong = 0, coloured = 0, starts = 0;
            for (int row = 0; row < 16; ++row)
                for (int col = 0; col < 8; ++col) {
                    const int v = holds(col, row);
                    coloured += v != 0;
                    if (row % 8 == 0) {
                        starts += v != 0;
                        wrong += v != ((col % 4) == 1 ? 1 : 0);
                        continue;
                    }
                    const int other = (row & 1) ? col + 1 : col - 1;
                    wrong += v != (holds(col, row - 1) + holds(wrapped(other, 8), row - 1)) % k.mod;
                }
            CHECK(wrong == 0 && starts == 4 && coloured > 8, "roof %d seed %d: %ld shingles do not hold the sum (%ld coloured, %ld starts)", k.design, static_cast<int>(seed), wrong,
                  coloured, starts);
        }
    // With the years shingles go, and moss grows from under the courses; the courses stay.
    for (int design = 0; design < roof->designs; ++design) {
        const Canvas young = drawn("shingles", n, 5, static_cast<uint64_t>(design)), old = drawn("shingles", n, 5, static_cast<uint64_t>(design), 2);
        long green = 0, changed = 0;
        for (std::size_t i = 0; i < old.px.size(); ++i) {
            green += old.px[i].ramp == 15;
            changed += !(old.px[i] == young.px[i]);
        }
        CHECK(green > 0 && green * 4 < n * n && changed * 8 > n * n, "roof %d: %ld pixels of moss, %ld changed, when old", design, green, changed);
    }
}

TEST_SUITE(built_walls) {
    // ---- dressed stone from the front: courses four pixels high from row 13 of a tile, the joint under each; a
    // rampart has its battlements in rows 11 to 15, merlons eight pixels wide eight apart, and the gaps between them
    // have no colour in their top two rows: there the walk behind them shows.
    const int n = 64;
    const Inks inks = ashlar_inks(Tint{0, 1});
    for (const uint64_t design : {0ULL, 1ULL}) {
        const Canvas c = drawn("ashlar", n, 7, design, 0, true);
        long clear = 0, wrong_clear = 0, wrong_solid = 0, joints = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int fy = y % 32;
                const bool gap = ((x + 4) % 16) >= 8;
                const bool open = design == 1 && (fy == 11 || fy == 12) && gap;
                const bool none = (inks.colour(c.get(x, y)) >> 24) == 0;
                clear += none;
                wrong_clear += none && !open;
                wrong_solid += !none && open;
                // the joint under a course: a row of the joints' ramp (outside the battlements)
                if (!(design == 1 && fy >= 11 && fy < 16) && wrapped(y - 13, 4) == 3) joints += c.get(x, y).ramp != 0;
            }
        CHECK(wrong_clear == 0 && wrong_solid == 0, "ashlar %d from the front: %ld pixels without colour that should have one, %ld the other way (%ld clear)",
              static_cast<int>(design), wrong_clear, wrong_solid, clear);
        CHECK(joints == 0, "ashlar %d from the front: %ld pixels of the joints between the courses are stone", static_cast<int>(design), joints);
    }

    // ---- In the terrain: a rampart on a street of cobbles. Through the gaps between the merlons of its front the
    // walk shows: with another ground on top, they show that one, and the merlons and the wall under them are the
    // same. Nothing of the map is without colour.
    const Staging g;
    const std::vector<Ground> town = town_grounds();
    const int kCobble = ground_named(town, "cobble"), kRampart = ground_named(town, "rampart");
    CHECK(kCobble >= 0 && kRampart >= 0, "the town has no cobbles or no rampart");
    if (kCobble < 0 || kRampart < 0) return;
    std::vector<Ground> stack = {town[static_cast<std::size_t>(kCobble)], town[static_cast<std::size_t>(kRampart)]};
    std::vector<Ground> other = stack;
    other[1].material = find_material("planks");
    TileMap m(6, 4, g, 11);
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) m.at(i, j) = j <= 1 ? 1 : 0;
    fit_codes(m, stack, g);
    for (const int biome : {0, 1}) {
        Tiler tiler(stack, g, Tint{biome, 11}, 11), changed(other, g, Tint{biome, 11}, 11);
        const Image a = tiler.render(m), b = changed.render(m);
        CHECK(differing_pixels(a, tiler.assemble(m)) == 0, "the rampart in world %d: the map and its tiles differ", biome);
        long clear = 0, gaps = 0, shown = 0, face = 0, kept = 0;
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x) clear += alpha(a.get(x, y)) != 255;
        // the face of the rampart: rows 11 to 19 of the second row of tiles
        for (int x = 2; x < a.width - 2; ++x) {
            const int m8 = (x + 4) % 16;
            for (int y = 32 + 11; y <= 32 + 12; ++y)
                if (m8 >= 9 && m8 <= 14) ++gaps, shown += a.get(x, y) != b.get(x, y);
            for (int y = 32 + 14; y <= 32 + 18; ++y) ++face, kept += a.get(x, y) == b.get(x, y);
        }
        CHECK(clear == 0, "the rampart in world %d: %ld pixels of the map are not opaque", biome, clear);
        CHECK(shown * 10 >= gaps * 9, "the rampart in world %d: in %ld of %ld pixels of the gaps the ground on top does not show", biome, gaps - shown, gaps);
        CHECK(kept == face, "the rampart in world %d: %ld pixels of its face change with the ground on top", biome, face - kept);
    }
}

TEST_SUITE(built_terrain) {
    // ---- the stacks
    const std::vector<Ground> town = town_grounds(), winter = winter_grounds();
    {
        const char* const names[] = {"water", "dirt", "grass", "cobble", "mosaic", "glazed", "rampart", "roof"};
        bool same = town.size() == 8;
        for (std::size_t k = 0; same && k < town.size(); ++k) same = std::string_view(name_of(town[k])) == names[k];
        CHECK(same, "the town's grounds are not water, dirt, grass, cobble, mosaic, glazed, rampart, roof");
        const int rampart = ground_named(town, "rampart"), roof = ground_named(town, "roof");
        if (rampart >= 0 && roof >= 0) {
            const Ground& r = town[static_cast<std::size_t>(rampart)];
            const Ground& h = town[static_cast<std::size_t>(roof)];
            CHECK(r.raised == 9 && r.face == Face::masonry && r.design == 1 && r.material == find_material("ashlar") && r.cut == find_material("ashlar") && r.straight,
                  "the rampart is not dressed stone with battlements, nine pixels high, with a face of its own stone");
            CHECK(h.raised == 9 && h.face == Face::wall && h.material == find_material("shingles") && h.cut == find_material("framed") && h.straight,
                  "the roof is not of shingles on a half-timbered wall nine pixels high");
        }
        const char* const cold[] = {"water", "ice", "dirt", "grass", "snow", "cobble"};
        same = winter.size() == 6;
        for (std::size_t k = 0; same && k < winter.size(); ++k) same = std::string_view(name_of(winter[k])) == cold[k];
        CHECK(same, "the winter grounds are not water, ice, dirt, grass, snow, cobble");
        CHECK(winter.size() == 6 && winter[0].water && winter[4].raised == 0, "in winter the water does not move, or the snow stands high");
    }

    // ---- The stacks fit together from tiles: their sample maps and patchwork, in both worlds and at every age.
    struct Case {
        bool is_town;
        int codes, level, biome;
        uint64_t seed;
    };
    const Case cases[] = {{true, 4, 0, 0, 1}, {true, 4, 2, 1, 2}, {true, 1, 1, 0, 3}, {false, 4, 0, 1, 1}, {false, 2, 0, 0, 2}, {false, 1, 0, 1, 3}};
    for (const Case& c : cases) {
        Staging g;
        g.codes = c.codes;
        const std::vector<Ground> stack = weathered(c.is_town ? town : winter, c.level);
        const char* const what = c.is_town ? "town" : "winter";
        const TileMap sample = c.is_town ? town_map(c.seed, g) : winter_map(c.seed, g);
        TileMap patch = patchwork(7, 5, g, c.seed, static_cast<int>(stack.size()));
        fit_codes(patch, stack, g);
        for (const TileMap* m : {&sample, static_cast<const TileMap*>(&patch)}) {
            Tiler tiler(stack, g, Tint{c.biome, c.seed}, c.seed);
            const Image tiles = tiler.assemble(*m), whole = tiler.render(*m);
            long clear = 0;
            for (int y = 0; y < whole.height; ++y)
                for (int x = 0; x < whole.width; ++x) clear += alpha(whole.get(x, y)) != 255;
            CHECK(differing_pixels(tiles, whole) == 0 && clear == 0, "%s %s, %d codes, age %d, seed %d: %ld pixels differ between the map and its tiles, %ld are not opaque", what,
                  m == &sample ? "map" : "patchwork", c.codes, c.level, static_cast<int>(c.seed), differing_pixels(tiles, whole), clear);
        }
    }

    // ---- The town: a rampart with one gate, a moat with one way over it, the houses and floors inside.
    const Staging g;
    std::set<uint64_t> towns;
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL}) {
        TileMap m = town_map(seed, g);
        towns.insert(sgtest::fnv64(m.ground.data(), m.ground.size()));
        const int W = m.W + 1, H = m.H + 1;
        int count[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        for (const uint8_t v : m.ground) ++count[v & 7];
        CHECK(count[0] > 0 && count[4] >= 4 && count[5] >= 4 && count[7] >= 8 && count[6] > 0, "town seed %d: %d water, %d mosaic, %d glazed, %d roof, %d rampart corners",
              static_cast<int>(seed), count[0], count[4], count[5], count[7], count[6]);
        // a gate: a corner in the rampart that has rampart on both sides of it, or above and below it
        int gates = 0, gate = -1;
        for (int j = 1; j + 1 < H; ++j)
            for (int i = 1; i + 1 < W; ++i) {
                if (m.at(i, j) == 6) continue;
                if ((m.at(i - 1, j) == 6 && m.at(i + 1, j) == 6) || (m.at(i, j - 1) == 6 && m.at(i, j + 1) == 6)) ++gates, gate = j * W + i;
            }
        CHECK(gates == 1, "town seed %d: %d gates in the rampart", static_cast<int>(seed), gates);
        // everything inside can be reached from the edge of the map, through the gate and over the moat by the road;
        // shut the gate, or keep off the road, and none of it can
        const auto inside = [&](const std::vector<uint8_t>& reached) {
            int n = 0;
            for (int c = 0; c < W * H; ++c) {
                const uint8_t v = m.ground[static_cast<std::size_t>(c)];
                n += reached[static_cast<std::size_t>(c)] && (v == 3 || v == 4 || v == 5 || v == 7);
            }
            return n;
        };
        const int all_inside = count[3] + count[4] + count[5] + count[7];
        CHECK(inside(from_the_edge(m, {0, 6})) == all_inside, "town seed %d: not all of the town can be walked to from outside", static_cast<int>(seed));
        // the moat is crossed by the road alone: keep off the road, and one does not come near the rampart
        const std::vector<uint8_t> off_road = from_the_edge(m, {0, 1, 6});
        int near_wall = 0;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                if (!off_road[static_cast<std::size_t>(j * W + i)]) continue;
                const int next[4][2] = {{i + 1, j}, {i - 1, j}, {i, j + 1}, {i, j - 1}};
                bool wall = false;
                for (const auto& d : next) wall = wall || (d[0] >= 0 && d[1] >= 0 && d[0] < W && d[1] < H && m.ground[static_cast<std::size_t>(d[1] * W + d[0])] == 6);
                near_wall += wall;
            }
        CHECK(near_wall == 0, "town seed %d: off the road, %d corners beside the rampart can be walked to from outside", static_cast<int>(seed), near_wall);
        if (gate >= 0) {
            TileMap shut = m;
            shut.ground[static_cast<std::size_t>(gate)] = 6;
            CHECK(inside(from_the_edge(shut, {6})) == 0, "town seed %d: with the gate shut the town can still be walked to", static_cast<int>(seed));
        }
    }
    CHECK(towns.size() == 4, "four seeds give %zu towns", towns.size());

    // ---- Winter: the pond is frozen over, with open water in its middle; snow all round; grass, a path from the top of
    // the map to the bottom, a little paving.
    std::set<uint64_t> winters;
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL}) {
        TileMap m = winter_map(seed, g);
        winters.insert(sgtest::fnv64(m.ground.data(), m.ground.size()));
        const int W = m.W + 1, H = m.H + 1;
        int count[6] = {0, 0, 0, 0, 0, 0}, open = 0, path_top = 0, path_bottom = 0;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                const uint8_t v = m.at(i, j);
                ++count[v % 6];
                if (v == 2) path_top += j == 0, path_bottom += j == H - 1;
                if (v != 0) continue;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di) {
                        const int a = i + di, b = j + dj;
                        if (a >= 0 && b >= 0 && a < W && b < H) open += m.at(a, b) != 0 && m.at(a, b) != 1;
                    }
            }
        CHECK(count[0] >= 4 && count[1] >= 4 * count[0] && count[3] >= 8 && count[5] >= 4 && count[4] * 2 > W * H, "winter seed %d: %d water, %d ice, %d grass, %d snow, %d cobbles",
              static_cast<int>(seed), count[0], count[1], count[3], count[4], count[5]);
        CHECK(open == 0, "winter seed %d: the open water touches %d corners that are not ice", static_cast<int>(seed), open);
        CHECK(path_top > 0 && path_bottom > 0, "winter seed %d: the path does not run from the top of the map to the bottom", static_cast<int>(seed));
    }
    CHECK(winters.size() == 4, "four seeds give %zu winters", winters.size());

    // ---- What stands in the snow of the winter map: rocks, dry grass, trees (pines on the pine coast).
    for (const int world : {0, 1}) {
        const uint64_t seed = 2;
        const Tint tint{world, seed};
        const TileMap m = winter_map(seed, g);
        Tiler tiler(winter, g, tint, seed);
        const Grid grounds = tiler.grounds(m);
        const DetailSet set(View::top, tint, seed);
        std::set<std::string> in_snow;
        for (const Placed& p : set.scatter(grounds, winter, seed)) {
            const uint8_t v = grounds.v[static_cast<std::size_t>(p.y) * grounds.w + p.x];
            if (std::string_view(name_of(winter[v])) == "snow") in_snow.insert(set.details()[static_cast<std::size_t>(p.detail)].kind);
        }
        const bool rocks = in_snow.count("boulder") && in_snow.count("stone"), trees = in_snow.count("pine") || in_snow.count("bare tree");
        CHECK(rocks && trees && in_snow.count("dry grass") && (world == 0 || in_snow.count("pine")), "winter in world %d: in the snow stand %zu kinds of things", world,
              in_snow.size());
    }
}

TEST_SUITE(winter_grounds) {
    // ---- snow
    const int n = 96;
    for (const uint64_t seed : {5ULL, 6ULL}) {
        const Canvas c = drawn("snow", n, seed);
        // two whites in large masses; mounds, few, each throwing its shadow down and to the right (in two bands); twigs
        long high = 0, low = 0, mound = 0, shadow = 0, astray = 0, twig = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const Ink k = c.get(x, y);
                high += k.ramp == 0 && k.tone == 7 && k.kind == 0;
                low += k.ramp == 1 && k.tone == 7;
                mound += k.ramp == 0 && k.kind == 1;  // (the kind of what stands up from the snow)
                twig += k.ramp == 2;
                if (k.ramp != 1 || k.tone != 5) continue;
                ++shadow;
                const auto up = [&](int dx, int dy) { const Ink u = c.get(wrapped(x + dx, n), wrapped(y + dy, n)); return u.ramp == 0 && u.kind == 1; };
                astray += !(up(-1, 0) || up(0, -1) || up(-1, -1));
            }
        const long all = static_cast<long>(n) * n;
        CHECK(high * 5 > all && low * 5 > all, "snow seed %d: %ld pixels of the higher white and %ld of the lower, of %ld", static_cast<int>(seed), high, low, all);
        CHECK(mound * 100 > all && mound * 8 < all, "snow seed %d: %ld pixels of mounds of %ld", static_cast<int>(seed), mound, all);
        CHECK(shadow > mound / 4 && astray == 0, "snow seed %d: %ld pixels of shadow, %ld of them not below and to the right of a mound", static_cast<int>(seed), shadow, astray);
        CHECK(twig > 0 && twig * 200 < all, "snow seed %d: %ld pixels of twigs", static_cast<int>(seed), twig);
    }

    // ---- ice
    for (const uint64_t seed : {5ULL, 6ULL}) {
        const Canvas c = drawn("ice", n, seed);
        long clear = 0, deep = 0, rime = 0, crack = 0, thin = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const Ink k = c.get(x, y);
                clear += k.ramp == 0;
                deep += k.ramp == 2;
                if (k.ramp != 1) continue;
                if (k.kind == 0) {
                    ++crack;
                    continue;
                }
                ++rime;
                // a patch of rime is solid: no thread a pixel wide
                int around = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const Ink u = c.get(wrapped(x + dx, n), wrapped(y + dy, n));
                        around += u.ramp == 1 && u.kind != 0;
                    }
                thin += around < 4;
            }
        const long all = static_cast<long>(n) * n;
        CHECK(clear * 5 > all && deep * 5 > all, "ice seed %d: %ld pixels of the lighter blue and %ld of the darker, of %ld", static_cast<int>(seed), clear, deep, all);
        // (a few patches: some 3 to 6 in a hundred pixels)
        CHECK(rime * 100 > all && rime * 11 < all && thin == 0, "ice seed %d: %ld pixels of rime, %ld of them in threads", static_cast<int>(seed), rime, thin);
        CHECK(crack > 0 && crack * 30 < all, "ice seed %d: %ld pixels of cracks", static_cast<int>(seed), crack);
    }

    // ---- What stands in the snow has snow on it: boulders, stones and pines in the snow show its colours, the same
    // things elsewhere do not. Dry grass and trees without leaves stand in it as they stand on bare ground.
    for (const int world : {0, 1}) {
        const Tint tint{world, 3};
        const DetailSet set(View::top, tint, 3);
        const std::set<uint32_t> white = colours_of(snow_inks(tint), {0, 1});
        std::set<std::string> kinds;
        for (const Detail& d : set.details()) {
            const bool snowy = (d.suits & kOnSnow) != 0;
            if (snowy) kinds.insert(d.kind);
            long opaque = 0, snow = 0;
            for (int y = 0; y < d.image.height; ++y)
                for (int x = 0; x < d.image.width; ++x) {
                    const uint32_t colour = d.image.get(x, y);
                    if (alpha(colour) != 255) continue;
                    ++opaque;
                    snow += white.count(colour) != 0;
                }
            const bool covered = d.kind == "boulder" || d.kind == "stone" || d.kind == "pine";
            if (snowy && covered) {
                CHECK(d.suits == kOnSnow && snow * 12 > opaque, "world %d: a %s in the snow has %ld pixels of snow of %ld", world, d.kind.c_str(), snow, opaque);
            } else {
                CHECK(snow * 100 < opaque, "world %d: a %s drawn for %d has %ld pixels of snow of %ld", world, d.kind.c_str(), d.suits, snow, opaque);
            }
        }
        const std::set<std::string> want = {"boulder", "stone", "dry grass", "pine", "bare tree"};
        CHECK(kinds == want, "world %d: %zu kinds stand in the snow", world, kinds.size());
    }
}
