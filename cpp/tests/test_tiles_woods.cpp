// Tile generator checks for the woods and the cave:
//  * woods_materials: the floor of a forest is dark, with moss in patches and little lying on it; a hedge is leaves
//    in a few flat tones, and its front the same leaves in shade; the rock at the back of a cave is the rock, darker
//  * woods_terrain: the stack of the woods fits together from tiles; a hedge stands on a front of its own leaves,
//    darker toward the ground, and casts a shadow; the sample maps use the grounds of the stack
//  * woods_maze: a hedge maze has a gate and a court, every walk of it can be reached, and its hedges are thin
//  * cave_scene: the cave lies under the hill and a shaft leads down to it; the rock at its back shows wherever one
//    looks into it and nowhere else
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "spritegen/palette.hpp"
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

double lightness(uint32_t colour) { return rgba_to_oklab(colour).L; }
double lightness(const Image& img, int x, int y) { return lightness(img.get(x, y)); }

double mean_lightness(const Image& img) {
    double sum = 0;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) sum += lightness(img, x, y);
    return sum / (static_cast<double>(img.width) * img.height);
}

// A map with the given grounds in blocks of two by two corners, picked by a hash.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int grounds) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("woods_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(r.fork(static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2)).below(grounds));
    return m;
}

// every colour of a material
std::set<uint32_t> colours_of(const char* material, const Tint& tint) {
    std::set<uint32_t> out;
    const Inks inks = find_material(material)->inks(tint);
    for (const Ramp& r : inks.ramps) out.insert(r.begin(), r.end());
    return out;
}

// The corners that can be walked to from `from` without crossing ground `wall`, going from a corner to the next
// one beside, above or below it. (Between two corners of other ground there is no wall: see terrain.hpp.)
std::vector<uint8_t> walk(const TileMap& m, const std::vector<int>& from, int wall) {
    const int W = m.W + 1, H = m.H + 1;
    std::vector<uint8_t> seen(static_cast<std::size_t>(W) * H, 0);
    std::vector<int> open;
    for (const int c : from)
        if (m.ground[static_cast<std::size_t>(c)] != wall && !seen[static_cast<std::size_t>(c)]) seen[static_cast<std::size_t>(c)] = 1, open.push_back(c);
    while (!open.empty()) {
        const int c = open.back();
        open.pop_back();
        const int i = c % W, j = c / W;
        const int next[4][2] = {{i + 1, j}, {i - 1, j}, {i, j + 1}, {i, j - 1}};
        for (const auto& n : next) {
            if (n[0] < 0 || n[1] < 0 || n[0] >= W || n[1] >= H) continue;
            const int d = n[1] * W + n[0];
            if (seen[static_cast<std::size_t>(d)] || m.ground[static_cast<std::size_t>(d)] == wall) continue;
            seen[static_cast<std::size_t>(d)] = 1;
            open.push_back(d);
        }
    }
    return seen;
}

int ground_named(const std::vector<Ground>& stack, std::string_view name) {
    for (std::size_t k = 0; k < stack.size(); ++k)
        if (name == name_of(stack[k])) return static_cast<int>(k);
    return -1;
}

}  // namespace

TEST_SUITE(woods_materials) {
    const int S = 96;
    for (int biome = 0; biome < static_cast<int>(builtin_biomes().size()); ++biome)
        for (const uint64_t seed : {5ULL, 6ULL}) {
            const Tint tint{biome, seed};
            const char* const name = builtin_biomes()[static_cast<std::size_t>(biome)].name;

            // ---- the floor of a forest
            {
                TorusLayout L(S, S, seed), Lg(S, S, seed), Ld(S, S, seed);
                const Canvas c = draw_forest(L);
                // Ramps: 0 the litter gone to earth, 1 moss. The moss lies in patches (the Coral rule grows them):
                // a tenth of the floor or so, and not in specks. Little lies on the floor: leaves, twigs, ferns.
                Grid moss(S, S);
                long green = 0, crisp = 0;
                for (std::size_t i = 0; i < c.px.size(); ++i) {
                    moss.v[i] = c.base_at(i).ramp == 1;
                    green += moss.v[i];
                    crisp += c.px[i].kind == kCrisp;
                }
                const Labels pieces = label_pieces(moss, true);
                std::vector<int> size(static_cast<std::size_t>(S) * S + 2, 0);
                for (const uint16_t l : pieces.v)
                    if (Labels::region(l)) ++size[l];
                const int patches = static_cast<int>(std::count_if(size.begin(), size.end(), [](int v) { return v > 0; }));
                const int largest = *std::max_element(size.begin(), size.end());
                const long all = static_cast<long>(S) * S;
                CHECK(green * 20 >= all && green * 10 <= all * 3, "%s seed %d, forest: %ld of %ld pixels are moss", name, static_cast<int>(seed), green, all);
                CHECK(patches >= 5 && patches <= 60 && largest >= 60, "%s seed %d, forest: %d patches of moss, the largest of %d pixels", name, static_cast<int>(seed), patches, largest);
                // (leaves, twigs, ferns, grit: some, and not much, on a floor that is calm)
                CHECK(crisp * 50 >= all && crisp * 100 <= all * 8, "%s seed %d, forest: %ld of %ld pixels are things that lie on it", name, static_cast<int>(seed), crisp, all);
                // it lies in the shade of the trees: darker than the lawn and than a path
                const double floor = mean_lightness(render(c, forest_inks(tint)));
                const double lawn = mean_lightness(render(draw_grass(Lg), grass_inks(tint))), path = mean_lightness(render(draw_dirt(Ld), dirt_inks(tint)));
                CHECK(floor < lawn - 0.1 && floor < path - 0.05, "%s, forest: lightness %.3f; the lawn %.3f, a path %.3f", name, floor, lawn, path);
            }

            // ---- a hedge: from above, and from the front
            {
                TorusLayout L(S, S, seed), L2(S, S, seed);
                Where from_front;
                from_front.front = true;
                const Canvas top = draw_hedge(L), front = draw_hedge(L2, from_front);
                const Inks inks = hedge_inks(tint);
                CHECK(inks.ramps.size() == 3, "the hedge has %zu ramps", inks.ramps.size());
                long leaves = 0, other_cover = 0, lit = 0;
                std::set<int> top_inks, front_inks;
                for (std::size_t i = 0; i < top.px.size(); ++i) {
                    leaves += top.px[i].kind == kCrisp;
                    other_cover += (top.px[i].kind == kCrisp) != (front.px[i].kind == kCrisp);
                    lit += front.px[i].ramp != 2;  // (ramp 2: the leaves in shade)
                    top_inks.insert(top.px[i].ramp * 16 + top.px[i].tone);
                    front_inks.insert(front.px[i].ramp * 16 + front.px[i].tone);
                }
                const long all = static_cast<long>(S) * S;
                // Leaves all over it, in flat tones: a dozen inks from above, half as many from the front.
                CHECK(leaves * 100 >= all * 95, "%s, hedge: %ld of %ld pixels are leaves", name, leaves, all);
                CHECK(top_inks.size() >= 8 && top_inks.size() <= 14 && front_inks.size() >= 3 && front_inks.size() * 2 <= top_inks.size() + 2,
                      "%s seed %d, hedge: %zu inks from above, %zu from the front", name, static_cast<int>(seed), top_inks.size(), front_inks.size());
                // From the front it is the same leaves, in shade: nearly all of it darker. (Along the outline of a
                // clump the leaves seen from above are as dark, or a little darker.)
                CHECK(other_cover == 0 && lit == 0, "%s, hedge: from the front, %ld pixels are leaves where there are none from above, and %ld are not in shade", name, other_cover,
                      lit);
                const Image above = render(top, inks), before = render(front, inks);
                long darker = 0, lighter = 0;
                for (int y = 0; y < S; ++y)
                    for (int x = 0; x < S; ++x) {
                        darker += lightness(before, x, y) < lightness(above, x, y) - 1e-9;
                        lighter += lightness(before, x, y) > lightness(above, x, y) + 1e-9;
                    }
                CHECK(lighter * 100 <= all * 3 && darker * 100 >= all * 85 && mean_lightness(before) < mean_lightness(above) - 0.05,
                      "%s, hedge: from the front %ld of %ld pixels are darker and %ld lighter; lightness %.3f from above, %.3f from the front", name, darker, all, lighter,
                      mean_lightness(above), mean_lightness(before));
            }

            // ---- the rock at the back of a cave: the rock, stone for stone, in the dark
            {
                TorusLayout L(S, S, seed), L2(S, S, seed);
                const Canvas rock = draw_rock(L), cavern = draw_cavern(L2);
                CHECK(rock.px == cavern.px, "%s: the rock at the back of a cave is laid out otherwise than the rock", name);
                const Inks light = rock_inks(tint), dark = cavern_inks(tint);
                CHECK(light.ramps.size() == dark.ramps.size(), "%s: the rock has %zu ramps, the cavern %zu", name, light.ramps.size(), dark.ramps.size());
                // (calmer: from its darkest tone to its lightest a ramp spans at most three fifths of what the rock's does)
                int not_darker = 0, not_calmer = 0;
                for (std::size_t k = 0; k < light.ramps.size() && k < dark.ramps.size(); ++k) {
                    not_darker += !(lightness(dark.ramps[k][kMidTone]) < lightness(light.ramps[k][kMidTone]));
                    const double span = lightness(dark.ramps[k][kTones - 1]) - lightness(dark.ramps[k][0]), of_rock = lightness(light.ramps[k][kTones - 1]) - lightness(light.ramps[k][0]);
                    not_calmer += !(span * 5 <= of_rock * 3);
                }
                const double back = mean_lightness(render(cavern, dark)), fore = mean_lightness(render(rock, light));
                CHECK(not_darker == 0 && not_calmer == 0 && back < fore - 0.08, "%s, cavern: %d ramps are not darker than the rock's and %d not calmer; lightness %.3f, the rock %.3f",
                      name, not_darker, not_calmer, back, fore);
            }
        }
}

TEST_SUITE(woods_terrain) {
    Staging rich, classic;
    classic.codes = 1;
    const Tint tint{0, 3};
    const std::vector<Ground> stack = woods_grounds();

    // ---- the stack: 0 water, 1 dirt, 2 forest, 3 grass, 4 cobbles, 5 a hedge that stands up on a front of leaves
    {
        const char* const names[] = {"water", "dirt", "forest", "grass", "cobble", "hedge"};
        CHECK(stack.size() == 6, "the woods have %zu grounds", stack.size());
        for (std::size_t k = 0; k < stack.size() && k < 6; ++k) CHECK(std::string_view(name_of(stack[k])) == names[k], "ground %zu of the woods is %s", k, name_of(stack[k]));
        if (stack.size() == 6) {
            CHECK(stack[5].raised >= 6 && stack[5].face == Face::hedge && stack[5].cut == find_material("hedge") && stack[5].straight,
                  "the hedge: raised %d, face %d, straight %d", stack[5].raised, static_cast<int>(stack[5].face), stack[5].straight);
            CHECK(stack[2].raised == 0 && !stack[2].straight && stack[0].water, "the forest is raised or straight, or the water is none");
        }
    }

    // ---- every frame of a map is the same picture put together from tiles
    for (const Staging* g : {&rich, &classic}) {
        Tiler tiler(stack, *g, tint, 3);
        CHECK(tiler.frames() == kWaterFrames, "the woods: %d frames", tiler.frames());
        TileMap m = patchwork(7, 6, *g, 21, static_cast<int>(stack.size()));
        fit_codes(m, stack, *g);
        const std::set<int> used(m.ground.begin(), m.ground.end());
        CHECK(used.size() == stack.size(), "the patchwork shows %zu of %zu grounds", used.size(), stack.size());
        for (const int frame : {0, 5}) {
            const long diff = differing_pixels(tiler.assemble(m, frame), tiler.render(m, frame));
            CHECK(diff == 0, "the woods, %d codes, frame %d: %ld pixels differ between tiles and the whole map", g->codes, frame, diff);
        }
    }

    // ---- the sample maps: between them they use every ground, and the seed shapes them
    {
        const TileMap woods = woods_map(1, rich), maze = maze_map(1, rich);
        std::set<int> in_woods(woods.ground.begin(), woods.ground.end()), in_maze(maze.ground.begin(), maze.ground.end());
        CHECK(in_woods == std::set<int>({0, 1, 2, 3}), "the woods show %zu grounds", in_woods.size());
        CHECK(in_maze == std::set<int>({0, 1, 3, 4, 5}), "the maze shows %zu grounds", in_maze.size());
        CHECK(!(woods_map(2, rich).ground == woods.ground) && !(maze_map(2, rich).ground == maze.ground), "a sample map does not depend on the seed");
        // most of the woods is forest, with a glade in it
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            const TileMap m = woods_map(seed, rich);
            const long forest = std::count(m.ground.begin(), m.ground.end(), 2), lawn = std::count(m.ground.begin(), m.ground.end(), 3);
            const long all = static_cast<long>(m.ground.size());
            CHECK(forest * 2 >= all && lawn * 5 >= all, "woods seed %d: %ld of %ld corners are forest, %ld lawn", static_cast<int>(seed), forest, all, lawn);
        }
    }

    // ---- A hedge on a path: 1 dirt, 5 hedge. It stands nine pixels high on a front of its own leaves.
    {
        std::vector<Ground> low = stack;
        low[5].raised = 0;
        Tiler high(stack, rich, tint, 3), flat(low, rich, tint, 3);
        TileMap m(5, 4, rich, 5);
        for (int j = 0; j <= m.H; ++j)
            for (int i = 0; i <= m.W; ++i) m.at(i, j) = static_cast<uint8_t>(i >= 1 && i <= 3 && j >= 1 && j <= 2 ? 5 : 1);
        fit_codes(m, stack, rich);
        const int x0 = 16, x1 = 111, y1 = 79;  // the hedge: these columns, down to this row
        const Image with = high.assemble(m), without = flat.assemble(m);
        CHECK(differing_pixels(with, high.render(m)) == 0, "a hedge: tiles and the whole map differ");
        const Grid grounds = high.grounds(m);
        long outside = 0;
        for (int y = 0; y < grounds.h; ++y)
            for (int x = 0; x < grounds.w; ++x) outside += (grounds.get(x, y) == 5) != (x >= x0 && x <= x1 && y >= 16 && y <= y1);
        CHECK(outside == 0, "the hedge lies otherwise than expected in %ld pixels", outside);
        // The front takes the hedge's last five rows and four rows below its border: nine in all. The top two of
        // them end in leaves (the front begins a row or two further down in places). All of it is leaves.
        const int top = y1 - 4, foot = y1 + 4;
        const std::set<uint32_t> leaves = colours_of("hedge", tint);
        long face = 0, of_leaves = 0, changed = 0, changed_first = 0, changed_second = 0, changed_above = 0, lighter = 0, far = 0, shade_right = 0, shade_below = 0;
        for (int y = 0; y < with.height; ++y)
            for (int x = 0; x < with.width; ++x) {
                const bool differs = with.get(x, y) != without.get(x, y);
                if (x >= x0 && x <= x1 && y >= top && y <= foot) {
                    ++face;
                    of_leaves += leaves.count(with.get(x, y)) != 0;
                    changed += differs && y >= top + 2;
                    changed_first += differs && y == top;
                    changed_second += differs && y == top + 1;
                    continue;
                }
                if (y < top && x <= x1) changed_above += differs;
                if (differs) {
                    // beside the hedge and below its front there is only shadow
                    lighter += lightness(with, x, y) > lightness(without, x, y) + 1e-9;
                    far += x > x1 + 4 || y > foot + 4;
                    shade_right += x > x1;
                    shade_below += y > foot;
                }
            }
        CHECK(face == 96 * 9 && of_leaves == face, "the front of the hedge: %ld of %ld pixels are leaves", of_leaves, face);
        CHECK(changed * 100 >= 96 * 7 * 98, "the front of the hedge: only %ld of %d pixels of its lower seven rows are other than those of the hedge seen from above", changed,
              96 * 7);
        // (its upper edge is one of leaves: the front begins in the first of its rows in about a quarter of the
        // columns, in the second in about half)
        CHECK(changed_first * 10 >= 96 && changed_first * 5 <= 96 * 2 && changed_second * 3 >= 96 && changed_second * 3 <= 96 * 2 && changed_first < changed_second,
              "the front of the hedge: of the 96 pixels of its first row %ld are of the front, of its second %ld", changed_first, changed_second);
        CHECK(changed_above == 0, "the front changes %ld pixels of the hedge above it", changed_above);
        CHECK(lighter == 0 && far == 0 && shade_right >= 100 && shade_below >= 150, "the shadow of the hedge: %ld pixels are lighter, %ld lie far from it; %ld to the right, %ld below",
              lighter, far, shade_right, shade_below);
        // In shade, and darker toward the ground: the top of the hedge, the upper rows of the front, the lower
        // rows, the row it stands on.
        const auto row = [&](int y) {
            double sum = 0;
            for (int x = x0 + 4; x <= x1 - 4; ++x) sum += lightness(with, x, y);
            return sum / (x1 - x0 - 7);
        };
        const double crown = (row(top - 4) + row(top - 3) + row(top - 2) + row(top - 1)) / 4, upper = (row(top + 2) + row(top + 3) + row(top + 4)) / 3;
        const double lower = (row(foot - 3) + row(foot - 2) + row(foot - 1)) / 3, last = row(foot);
        CHECK(crown > upper + 0.05 && upper > lower + 0.03 && lower > last + 0.03, "the front of the hedge: lightness %.3f on top, then %.3f, %.3f, and %.3f at its foot", crown,
              upper, lower, last);
    }
}

TEST_SUITE(woods_maze) {
    const Staging g;
    const std::vector<Ground> stack = woods_grounds();
    const int hedge = ground_named(stack, "hedge"), dirt = ground_named(stack, "dirt"), cobble = ground_named(stack, "cobble"), water = ground_named(stack, "water");
    CHECK(hedge >= 0 && dirt >= 0 && cobble >= 0 && water >= 0, "the woods lack a ground of the maze");
    std::set<uint64_t> mazes;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        const TileMap m = maze_map(seed, g);
        const int W = m.W + 1, H = m.H + 1, s = static_cast<int>(seed);
        uint64_t print = 1469598103934665603ULL;  // (FNV-1a of its grounds)
        for (const uint8_t t : m.ground) print = (print ^ t) * 1099511628211ULL;
        mazes.insert(print);
        // from the rim of the map (the lawn around the maze, and the path that leads up to its gate) ...
        std::vector<int> rim;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i)
                if (i == 0 || j == 0 || i == W - 1 || j == H - 1) rim.push_back(j * W + i);
        const std::vector<uint8_t> reached = walk(m, rim, hedge);
        // ... every walk can be reached, and the court with its basin
        long walks = 0, shut_in = 0, court = 0, court_reached = 0, basin = 0, hedges = 0, dead_ends = 0;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                const int c = j * W + i, t = m.get(i, j);
                hedges += t == hedge;
                basin += t == water;
                if (t == cobble) ++court, court_reached += reached[static_cast<std::size_t>(c)];
                if (t != dirt) continue;
                ++walks;
                shut_in += !reached[static_cast<std::size_t>(c)];
                int ways = 0;
                const int next[4][2] = {{i + 1, j}, {i - 1, j}, {i, j + 1}, {i, j - 1}};
                for (const auto& n : next) ways += n[0] >= 0 && n[1] >= 0 && n[0] < W && n[1] < H && m.get(n[0], n[1]) != hedge;
                dead_ends += ways == 1;
            }
        CHECK(court == 8 && basin == 1 && court_reached == court, "maze seed %d: a court of %ld corners (%ld can be reached) around %ld of water", s, court, court_reached, basin);
        CHECK(walks >= 60 && shut_in == 0, "maze seed %d: %ld of %ld corners of its walks are shut in", s, shut_in, walks);
        // a third of the plot is hedge, and there are ways that lead nowhere
        const long all = static_cast<long>(W) * H;
        CHECK(hedges * 4 >= all && hedges * 5 <= all * 2, "maze seed %d: %ld of %ld corners are hedge", s, hedges, all);
        CHECK(dead_ends >= 3, "maze seed %d: %ld dead ends", s, dead_ends);
        // The hedge around the plot is whole but for one gate, in its south side: a walk of earth.
        int i0 = W, i1 = -1, j0 = H, j1 = -1;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i)
                if (m.get(i, j) == hedge) i0 = std::min(i0, i), i1 = std::max(i1, i), j0 = std::min(j0, j), j1 = std::max(j1, j);
        int gates = 0, south = 0;
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i) {
                if ((i != i0 && i != i1 && j != j0 && j != j1) || m.get(i, j) == hedge) continue;
                ++gates;
                south += j == j1 && i > i0 && i < i1 && m.get(i, j) == dirt;
            }
        CHECK(i1 - i0 >= 12 && j1 - j0 >= 8 && i0 >= 1 && j0 >= 1 && i1 <= W - 2 && j1 <= H - 2, "maze seed %d: the plot lies from %d, %d to %d, %d", s, i0, j0, i1, j1);
        CHECK(gates == 1 && south == 1, "maze seed %d: the hedge around the plot has %d gaps, %d of them a gate in its south side", s, gates, south);
        // hedges and walks are thin: no block of three by three corners is all hedge, or all walk
        long thick = 0, wide = 0;
        for (int j = 0; j + 2 < H; ++j)
            for (int i = 0; i + 2 < W; ++i) {
                bool all_hedge = true, all_walk = true;
                for (int b = 0; b < 3; ++b)
                    for (int a = 0; a < 3; ++a) all_hedge = all_hedge && m.get(i + a, j + b) == hedge, all_walk = all_walk && m.get(i + a, j + b) == dirt;
                thick += all_hedge, wide += all_walk;
            }
        CHECK(thick == 0 && wide == 0, "maze seed %d: %ld blocks of hedge and %ld of walk, three corners each way", s, thick, wide);
        CHECK(maze_map(seed, g).ground == m.ground, "maze seed %d: the maze is another the second time", s);
    }
    CHECK(mazes.size() == 12, "12 seeds make %zu mazes", mazes.size());
}

TEST_SUITE(cave_scene) {
    Staging g;
    g.codes = 6;
    const std::vector<Ground> terrain = side_grounds(), wall = wall_grounds(), platform = platform_grounds();
    const int cavern = ground_named(wall, "cavern"), rock = ground_named(terrain, "rock");
    CHECK(wall.size() == 3 && cavern == 2 && wall[0].air && rock == 3, "the background has %zu grounds, the cavern is ground %d", wall.size(), cavern);
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        const int s = static_cast<int>(seed);
        const SideMaps maps = cave_maps(seed, g);
        const int W = maps.terrain.W + 1, H = maps.terrain.H + 1, T = g.T;
        CHECK(maps.wall.W == maps.terrain.W && maps.wall.H == maps.terrain.H && maps.platform.W == maps.terrain.W && maps.platform.H == maps.terrain.H,
              "cave seed %d: the layers have different sizes", s);

        // ---- The sky, at the corners: the air that can be reached from the top of the map. A column of it that
        // reaches below the eighth row of corners is the shaft; the cavern is the air below that row.
        std::vector<int> sky_from;
        for (int i = 0; i < W; ++i) sky_from.push_back(i);
        // (walk() goes around one ground: the air is to be walked, so every solid ground is made one first)
        TileMap solid = maps.terrain;
        for (uint8_t& t : solid.ground) t = t != 0;
        const std::vector<uint8_t> open = walk(solid, sky_from, 1);
        long cave = 0, cave_open = 0, in_rock = 0, shaft_columns = 0;
        for (int j = 7; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                if (maps.terrain.get(i, j) != 0) continue;
                ++cave;
                cave_open += open[static_cast<std::size_t>(j) * W + i];
                // the cavern is in the rock: the nearest ground beside, above or below it
                bool by_rock = false;
                for (int d = 1; d < H && !by_rock; ++d) {
                    const int next[4][2] = {{i + d, j}, {i - d, j}, {i, j + d}, {i, j - d}};
                    bool any = false;
                    for (const auto& n : next) {
                        if (n[0] < 0 || n[1] < 0 || n[0] >= W || n[1] >= H || maps.terrain.get(n[0], n[1]) == 0) continue;
                        any = true;
                        by_rock = by_rock || maps.terrain.get(n[0], n[1]) == rock;
                    }
                    if (any) break;
                }
                in_rock += by_rock;
            }
        for (int i = 0; i < W; ++i) {
            int depth = 0;
            while (depth < H && maps.terrain.get(i, depth) == 0) ++depth;
            shaft_columns += depth > 7;
        }
        CHECK(cave >= 40 && cave_open == cave, "cave seed %d: %ld corners of air under the hill, %ld of them open to the sky", s, cave, cave_open);
        // (by the shaft the earth reaches down to its roof)
        CHECK(in_rock * 4 >= cave * 3 && in_rock < cave, "cave seed %d: %ld of %ld corners of the cave lie in the rock", s, in_rock, cave);
        CHECK(shaft_columns >= 1 && shaft_columns <= 3, "cave seed %d: the air reaches down into the cave in %ld columns", s, shaft_columns);

        // ---- the rock at the back: behind every corner of the cave and every corner around it
        long bare = 0, behind = 0, lone = 0;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                const bool back = maps.wall.get(i, j) == cavern;
                behind += back;
                bool near_air = false, near_cave = false;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di) {
                        const int a = i + di, b = j + dj;
                        if (a < 0 || b < 0 || a >= W || b >= H || maps.terrain.get(a, b) != 0) continue;
                        near_air = true;
                        near_cave = near_cave || b >= 7;
                    }
                bare += near_cave && !back;
                lone += back && !near_air;
            }
        CHECK(behind >= cave && bare == 0, "cave seed %d: %ld corners of the cave or beside it have no rock behind them", s, bare);
        CHECK(lone == 0, "cave seed %d: %ld corners of the rock at the back have no air before or beside them", s, lone);
        // It begins on one level, down in the shaft: in the highest row of corners that have it the two corners of
        // the shaft have it (it does not begin higher behind the ground beside the shaft than in the shaft).
        int highest = -1;
        long highest_open = 0;
        for (int j = 0; j < H && highest < 0; ++j)
            for (int i = 0; i < W; ++i)
                if (maps.wall.get(i, j) == cavern) highest = j;
        for (int i = 0; i < W && highest >= 0; ++i) highest_open += maps.wall.get(i, highest) == cavern && maps.terrain.get(i, highest) == 0;
        CHECK(highest >= 4 && highest < 7 && highest_open == 2, "cave seed %d: the rock at the back begins in row %d, behind %ld corners of air", s, highest, highest_open);

        // ---- in the picture: where one looks into the cave there is rock behind it, and the rock at the back
        // shows nowhere but between two sides of the ground (never against the sky over the hill)
        Tiler ground(terrain, g, Tint{0, seed}, seed), back(wall, g, Tint{0, seed}, seed);
        const Grid front = ground.grounds(maps.terrain), rear = back.grounds(maps.wall);
        long holes = 0, loose = 0, shown = 0;
        for (int y = 0; y < front.h; ++y) {
            int first = front.w, last = -1;
            for (int x = 0; x < front.w; ++x)
                if (front.get(x, y) != 0) first = std::min(first, x), last = x;
            for (int x = 0; x < front.w; ++x) {
                if (front.get(x, y) != 0) continue;
                const bool rock_behind = rear.get(x, y) == cavern;
                holes += y >= 7 * T && !rock_behind;
                shown += rock_behind;
                loose += rock_behind && !(x > first && x < last);
            }
        }
        CHECK(shown >= 20000 && holes == 0, "cave seed %d: the sky shows through the cave in %ld pixels (the rock at its back shows in %ld)", s, holes, shown);
        CHECK(loose == 0, "cave seed %d: the rock at the back shows in %ld pixels that have open sky beside them", s, loose);

        // ---- a platform hangs in the cave: in the air, with rock behind it
        long beams = 0, misplaced = 0;
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                if (maps.platform.get(i, j) == 0) continue;
                ++beams;
                misplaced += maps.terrain.get(i, j) != 0 || maps.wall.get(i, j) != cavern;
            }
        CHECK(beams >= 2 && misplaced == 0, "cave seed %d: %ld corners of platform, %ld of them not in the cave", s, beams, misplaced);
        CHECK(!(cave_maps(seed + 1, g).terrain.ground == maps.terrain.ground), "cave seed %d: the next seed digs the same cave", s);
    }
}
