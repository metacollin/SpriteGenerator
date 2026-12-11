// Tile generator checks for depth and motion:
//  * depth_water: the wave goes around in a loop of frames; every frame of a map is put together from tiles; only water moves
//  * depth_raised: raised ground shows a face along its south side and nothing else changes far from it; its tiles fit
//  * depth_shadows: shadows fall down and to the right, the outer step broken on rough ground
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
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

double lightness(const Image& img, int x, int y) { return rgba_to_oklab(img.get(x, y)).L; }

// A map with the given grounds in blocks of two by two corners, picked by a hash.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, const std::vector<int>& grounds) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("depth_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) {
            const uint64_t block = static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2);
            m.at(i, j) = static_cast<uint8_t>(grounds[static_cast<std::size_t>(r.fork(block).below(static_cast<int>(grounds.size())))]);
        }
    return m;
}

// The upper rows of corners on one ground, the rest on another.
TileMap shelf(int W, int H, const Staging& g, uint64_t seed, int upper, int lower, int rows) {
    TileMap m(W, H, g, seed);
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(j < rows ? upper : lower);
    return m;
}

// every colour of the inks of a material
std::set<uint32_t> colours_of(const char* material, const Tint& tint) {
    std::set<uint32_t> out;
    for (const Ramp& ramp : find_material(material)->inks(tint).ramps) out.insert(ramp.begin(), ramp.end());
    return out;
}

}  // namespace

TEST_SUITE(depth_water) {
    // The wave: a step per frame, around in kWaterFrames. It runs four pixels
    // to the right per frame and repeats every 32 pixels across and 16 down.
    long wrong = 0;
    for (int y = -20; y <= 20; y += 3)
        for (int x = -40; x <= 40; x += 3)
            for (int f = 0; f < kWaterFrames; ++f) {
                const int p = water_phase(x, y, f);
                wrong += p < 0 || p >= kWaterFrames;
                wrong += water_phase(x, y, f + kWaterFrames) != p || water_phase(x, y, f - kWaterFrames) != p;
                wrong += water_phase(x + 32, y, f) != p || water_phase(x, y + 16, f) != p;
                wrong += water_phase(x + 4, y, f + 1) != p;
                wrong += water_phase(x, y, f + 1) != (p + 1) % kWaterFrames;
            }
    CHECK(wrong == 0, "the wave is out of step in %ld places", wrong);

    // The material: every frame is a picture of its own, in the same inks.
    const Material* water = find_material("water");
    CHECK(water && water->frames == kWaterFrames && water->period_x == 32 && water->period_y == 16, "water: frames and periods");
    for (const Material& mat : materials()) CHECK(mat.frames >= 1 && mat.frames <= 64, "%s has %d frames", mat.name, mat.frames);
    {
        const Inks inks = water->inks(Tint{0, 5});
        std::vector<Canvas> frames;
        for (int f = 0; f < water->frames; ++f) {
            TorusLayout L(64, 64, 5);
            Where where;
            where.frame = f;
            frames.push_back(water->draw(L, where));
            long bad = 0;
            for (const Ink& ink : frames.back().px) bad += ink.ramp >= inks.ramps.size() || ink.tone >= kTones;
            CHECK(bad == 0, "water, frame %d: %ld pixels use an ink that does not exist", f, bad);
        }
        for (int f = 0; f < water->frames; ++f)
            for (int o = 0; o < f; ++o) CHECK(!(frames[static_cast<std::size_t>(f)].px == frames[static_cast<std::size_t>(o)].px), "water: frames %d and %d are the same picture", o, f);
    }

    // A pond: deep in the middle, a ring of shallow water, a bit of sand, grass around it.
    const std::vector<Ground> stack = top_grounds();
    CHECK(stack.size() == 7 && stack[0].water && stack[1].water && stack[0].material == stack[1].material && stack[0].tone < stack[1].tone,
          "the two lowest grounds of the top-down stack are deep and shallow water");
    Staging g;
    TileMap m(5, 4, g, 51);
    for (int j = 0; j <= m.H; ++j)
        for (int i = 0; i <= m.W; ++i) {
            const bool rim = i == 0 || j == 0 || i == m.W || j == m.H;
            const bool middle = j == 2 && (i == 2 || i == 3);
            m.at(i, j) = static_cast<uint8_t>(rim ? 4 : (middle ? 0 : 1));
        }
    m.at(1, 1) = 2;
    fit_codes(m, stack, g);
    Tiler tiler(stack, g, Tint{0, 51}, 51);
    CHECK(tiler.frames() == kWaterFrames, "the top-down tiles have %d frames", tiler.frames());
    const Grid grounds = tiler.grounds(m);
    std::vector<Image> frames;
    for (int f = 0; f < tiler.frames(); ++f) {
        frames.push_back(tiler.render(m, f));
        const Image tiles = tiler.assemble(m, f);
        CHECK(differing_pixels(frames.back(), tiles) == 0, "frame %d: %ld pixels differ between the map and its tiles", f, differing_pixels(frames.back(), tiles));
    }
    for (int f = 0; f < tiler.frames(); ++f) {
        const Image& now = frames[static_cast<std::size_t>(f)];
        const Image& before = frames[static_cast<std::size_t>((f + tiler.frames() - 1) % tiler.frames())];
        long moved = 0, on_land = 0;
        for (int y = 0; y < now.height; ++y)
            for (int x = 0; x < now.width; ++x) {
                if (now.get(x, y) == before.get(x, y)) continue;
                ++moved;
                on_land += !stack[grounds.get(x, y)].water;
            }
        CHECK(moved > 50, "frame %d: only %ld pixels differ from the frame before", f, moved);
        CHECK(on_land == 0, "frame %d: %ld pixels of land differ from the frame before", f, on_land);
    }
    // frame numbers count around the loop
    CHECK(differing_pixels(tiler.render(m, tiler.frames()), frames[0]) == 0, "the frame after the last is not the first");
    CHECK(differing_pixels(tiler.render(m, -1), frames.back()) == 0, "the frame before the first is not the last");
    CHECK(differing_pixels(tiler.assemble(m, 2 * tiler.frames() + 3), frames[3]) == 0, "frame numbers do not count around the loop");

    // A tile without water at a corner is one picture for all frames; a tile with water is one per frame.
    {
        TileId land;
        for (uint8_t& t : land.ground) t = 4;
        TileId wet;
        for (uint8_t& t : wet.ground) t = 1;
        TileId shore = land;
        shore.ground[3] = 1;
        Tiler fresh(stack, g, Tint{0, 52}, 52);
        const Image* a = &fresh.tile(land, 0);
        const std::size_t one = fresh.tiles_made();
        const Image* b = &fresh.tile(land, 5);
        CHECK(a == b && fresh.tiles_made() == one, "a tile of land is made again for another frame");
        const Image w0 = fresh.tile(wet, 0), w4 = fresh.tile(wet, 4);
        CHECK(differing_pixels(w0, w4) > 0 && fresh.tiles_made() == one + 2, "a tile of water is the same in two frames");
        CHECK(differing_pixels(fresh.tile(shore, 1), fresh.tile(shore, 5)) > 0, "a tile of the shore is the same in two frames");
        CHECK(&fresh.tile(wet, 4) == &fresh.tile(wet, 4 + fresh.frames()), "frame numbers of tiles do not count around the loop");
    }
    // Deep water is the same water, darker: nowhere lighter, and the ripples are where they were.
    {
        TileMap deep(2, 2, g, 53), shallow(2, 2, g, 53);
        for (uint8_t& t : deep.ground) t = 0;
        for (uint8_t& t : shallow.ground) t = 1;
        const Image a = tiler.render(deep, 0), b = tiler.render(shallow, 0);
        long lighter = 0, darker = 0;
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x) {
                const double d = lightness(a, x, y) - lightness(b, x, y);
                lighter += d > 1e-9;
                darker += d < -1e-9;
            }
        CHECK(lighter == 0, "deep water is lighter than shallow in %ld pixels", lighter);
        CHECK(darker > a.width * a.height / 2, "deep water is darker than shallow in only %ld pixels", darker);
    }
    // Sand is wet beside the water: darker at its edge and in a band behind
    // it, whose far side is broken; further off it is as dry as ever.
    {
        TileMap pool(5, 4, g, 55);
        for (int j = 0; j <= pool.H; ++j)
            for (int i = 0; i <= pool.W; ++i) pool.at(i, j) = static_cast<uint8_t>(i >= 2 && i <= 3 && j >= 1 && j <= 2 ? 1 : 2);
        fit_codes(pool, stack, g);
        TileMap dry = pool;
        for (uint8_t& t : dry.ground) t = 2;
        const Image a = tiler.render(pool, 0), b = tiler.render(dry, 0);
        const Grid lies = tiler.grounds(pool);
        long edge = 0, edge_darker = 0, band = 0, band_darker = 0, fringe = 0, fringe_darker = 0, lighter = 0, far_changed = 0;
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x) {
                if (lies.get(x, y) != 2) continue;
                int near = 999;  // the nearest water, squared
                for (int dy = -9; dy <= 9; ++dy)
                    for (int dx = -9; dx <= 9; ++dx)
                        if (dx * dx + dy * dy < near && stack[lies.open(x + dx, y + dy, 2)].water) near = dx * dx + dy * dy;
                const double d = lightness(a, x, y) - lightness(b, x, y);
                lighter += d > 1e-9;
                if (near <= 2) ++edge, edge_darker += d < -1e-9;
                else if (near <= 5) ++band, band_darker += d < -1e-9;
                else if (near <= 10) ++fringe, fringe_darker += d < -1e-9;
                else if (near > 81) far_changed += a.get(x, y) != b.get(x, y);
            }
        CHECK(edge > 100 && edge_darker * 100 >= edge * 95, "sand at the water's edge is darker in only %ld of %ld pixels", edge_darker, edge);
        CHECK(band_darker * 100 >= band * 95, "sand behind the water's edge is darker in only %ld of %ld pixels", band_darker, band);
        CHECK(fringe_darker * 100 >= fringe * 50 && fringe_darker * 100 <= fringe * 95, "the far side of the wet band: %ld of %ld pixels are darker", fringe_darker, fringe);
        CHECK(lighter == 0, "sand is lighter beside the water in %ld pixels", lighter);
        CHECK(far_changed == 0, "sand far from the water differs in %ld pixels", far_changed);
    }
    // a stack without water has one frame
    CHECK(Tiler(side_grounds(), g, Tint{0, 54}, 54).frames() == 1, "the side view has more than one frame");
}

TEST_SUITE(depth_raised) {
    const std::vector<Ground> stack = raised_grounds();
    CHECK(stack.size() == 8 && stack[7].raised > 0 && stack[7].face == Face::cut && stack[7].cut && stack[7].material == stack[4].material,
          "ground 7 of the raised stack is a plateau of grass on a cut");
    CHECK(stack[5].raised > 0 && stack[5].face == Face::front && stack[6].raised > 0 && stack[6].face == Face::board, "terrace and deck");
    for (std::size_t k = 0; k < 5; ++k) CHECK(stack[k].raised == 0, "ground %zu is raised", k);
    std::vector<Ground> level = stack;  // the same stack with nothing raised
    for (Ground& ground : level) ground.raised = 0;

    // Seams: raised ground beside every other, in rich and classic sets.
    struct Case {
        int W, H, codes;
        uint64_t seed;
        std::vector<int> grounds;
    };
    const Case cases[] = {{5, 4, 4, 61, {4, 7, 7, 3}}, {5, 4, 4, 62, {0, 1, 2, 3, 4, 5, 6, 7}}, {4, 4, 1, 63, {4, 5, 6, 7}}, {4, 3, 2, 64, {1, 7, 5, 6, 2}}};
    for (const Case& c : cases) {
        Staging g;
        g.codes = c.codes;
        TileMap m = patchwork(c.W, c.H, g, c.seed, c.grounds);
        fit_codes(m, stack, g);
        Tiler tiler(stack, g, Tint{static_cast<int>(c.seed % 2), c.seed}, c.seed);
        const Image whole = tiler.render(m, 1), tiles = tiler.assemble(m, 1);
        CHECK(differing_pixels(whole, tiles) == 0, "%d codes, seed %d: %ld pixels differ between the map and its tiles", c.codes, static_cast<int>(c.seed),
              differing_pixels(whole, tiles));
        // What raising changes lies near raised ground: its face, its
        // shadow, and the blades along its border.
        Tiler flat(level, g, Tint{static_cast<int>(c.seed % 2), c.seed}, c.seed);
        const Image plain = flat.render(m, 1);
        const Grid grounds = tiler.grounds(m);
        long changed = 0, far = 0;
        for (int y = 0; y < whole.height; ++y)
            for (int x = 0; x < whole.width; ++x) {
                if (whole.get(x, y) == plain.get(x, y)) continue;
                ++changed;
                bool near = false;
                for (int dy = -7; dy <= 7 && !near; ++dy)
                    for (int dx = -7; dx <= 7 && !near; ++dx) {
                        const int qx = x + dx, qy = y + dy;
                        near = qx >= 0 && qy >= 0 && qx < grounds.w && qy < grounds.h && stack[grounds.get(qx, qy)].raised > 0;
                    }
                far += !near;
            }
        CHECK(changed > 100, "seed %d: raising the ground changes only %ld pixels", static_cast<int>(c.seed), changed);
        CHECK(far == 0, "seed %d: raising the ground changes %ld pixels far from it", static_cast<int>(c.seed), far);
    }
    // The sample map: a plateau along the top and a mound; without them it is the top-down scene.
    {
        Staging g;
        const TileMap with = raised_map(3, g), without = raised_map(3, g, false);
        const TileMap scene = top_map(3, g);
        CHECK(with.W == scene.W && with.H == scene.H + 2 && without.W == with.W && without.H == with.H, "the raised map has the wrong size");
        long plateau = 0, other = 0, moved = 0;
        for (int j = 0; j <= with.H; ++j)
            for (int i = 0; i <= with.W; ++i) {
                plateau += with.get(i, j) == 7;
                other += with.get(i, j) != 7 && with.get(i, j) != without.get(i, j);
                other += without.get(i, j) == 7 || (with.get(i, j) == 7 && without.get(i, j) != 4);
                if (j >= 2) moved += without.get(i, j) != scene.get(i, j - 2);
            }
        CHECK(plateau >= 2 * (with.W + 1) && plateau < (with.W + 1) * (with.H + 1) / 2, "%ld corners of the raised map are plateau", plateau);
        CHECK(other == 0, "the raised map differs from the one without in %ld corners that are not plateau on grass", other);
        CHECK(moved == 0, "the raised map is not the top-down scene two rows down in %ld corners", moved);
    }

    Staging g;
    const Tint tint{0, 65};
    const int T = g.T;
    // A plateau above a lawn. Under its border lie the rows of its face, in
    // the colours of the earth it is cut through: five of the plateau's own
    // rows and four below the border, less the blades of grass over its top
    // and before its foot. Nowhere else is there any earth. Below the face
    // lies its shadow.
    {
        const TileMap m = shelf(6, 3, g, 65, 7, 4, 2);
        Tiler tiler(stack, g, tint, 65), flat(level, g, tint, 65);
        const Image img = tiler.render(m), plain = flat.render(m);
        const Grid grounds = tiler.grounds(m);
        // (the colours of the cut that are not those of grass as well: the cut has turf of its own)
        std::set<uint32_t> earth = colours_of(stack[7].cut->name, tint);
        for (const uint32_t green : colours_of("grass", tint)) earth.erase(green);
        CHECK(stack[7].raised == 9, "the plateau stands %d pixels high", stack[7].raised);
        long columns = 0, thin = 0, astray = 0, shaded = 0;
        for (int x = 0; x < img.width; ++x) {
            // the rows where the plateau ends in this column (a winding border can cross a column more than once), and the last of them
            int border = -1;
            std::vector<bool> under(static_cast<std::size_t>(img.height), false);
            for (int y = 0; y + 1 < img.height; ++y) {
                if (grounds.get(x, y) != 7 || grounds.get(x, y + 1) == 7) continue;
                border = y;
                for (int k = std::max(0, y - 4); k <= std::min(img.height - 1, y + 4); ++k) under[static_cast<std::size_t>(k)] = true;
            }
            CHECK(border > T && border < 2 * T, "column %d: the plateau ends in row %d", x, border);
            if (border < 8 || border + 8 >= img.height) continue;
            ++columns;
            int face = 0;
            for (int y = 0; y < img.height; ++y) {
                const bool is_earth = earth.count(img.get(x, y)) != 0;
                if (y >= border - 4 && y <= border + 4) face += is_earth;
                astray += is_earth && !under[static_cast<std::size_t>(y)];
            }
            thin += face < 5;
            // the first pixel below the foot
            shaded += lightness(img, x, border + 5) < lightness(plain, x, border + 5) - 1e-9;
        }
        CHECK(columns == img.width, "only %ld columns were looked at", columns);
        CHECK(thin * 20 <= columns, "the face is thinner than five pixels in %ld of %ld columns", thin, columns);
        CHECK(astray == 0, "%ld pixels of earth lie outside the face", astray);
        CHECK(shaded * 10 >= columns * 7, "only %ld of %ld columns have a shadow below the face", shaded, columns);
    }
    // A deck above a lawn: its border is straight, and under it hangs a board of four rows.
    {
        const TileMap m = shelf(4, 3, g, 66, 6, 4, 2);
        Tiler tiler(stack, g, tint, 66);
        const Image img = tiler.render(m);
        const Ramp board = find_material("planks")->inks(tint).ramps[static_cast<std::size_t>(stack[6].face_ramp)];
        const std::set<uint32_t> dark(board.begin(), board.begin() + 4);
        const int border = T + T / 2;  // the first row below the deck
        long missing = 0, extra = 0;
        for (int x = 0; x < img.width; ++x) {
            for (int y = border; y < border + stack[6].raised; ++y) missing += dark.count(img.get(x, y)) == 0;
            extra += dark.count(img.get(x, border + stack[6].raised)) != 0;
        }
        CHECK(stack[6].raised == 4, "the deck stands %d pixels high", stack[6].raised);
        CHECK(missing == 0, "%ld pixels of the board under the deck are missing", missing);
        CHECK(extra == 0, "the board under the deck is %ld pixels too deep", extra);
    }
    // A terrace above a path: the fronts of its last stones are darker than
    // the stones, under an edge that is not.
    {
        const TileMap m = shelf(5, 3, g, 67, 5, 3, 2);
        Tiler tiler(stack, g, tint, 67), flat(level, g, tint, 67);
        const Image img = tiler.render(m), plain = flat.render(m);
        const Grid grounds = tiler.grounds(m);
        long fronts = 0, dark = 0, light = 0;
        for (int x = 0; x < img.width; ++x) {
            int border = -1;
            for (int y = 0; y < img.height; ++y)
                if (grounds.get(x, y) == 5) border = y;
            for (int y = border - (stack[5].raised - 2); y <= border; ++y) {
                if (grounds.get(x, y) != 5) continue;  // a gap between two stones
                ++fronts;
                const double d = lightness(img, x, y) - lightness(plain, x, y);
                dark += d < -1e-9;
                light += d > 1e-9;
            }
        }
        CHECK(fronts > 3 * img.width, "only %ld pixels of fronts", fronts);
        CHECK(light == 0, "%ld pixels of the fronts are lighter than the stones", light);
        CHECK(dark * 10 >= fronts * 9, "only %ld of %ld pixels of the fronts are darker than the stones", dark, fronts);
    }
    // No ground stands higher than the margin of the tiles allows: a stack that asks for more still fits.
    {
        std::vector<Ground> tall = stack;
        tall[7].raised = 100;
        tall[5].raised = 100;
        TileMap m = patchwork(4, 4, g, 68, {4, 7, 5, 3});
        fit_codes(m, tall, g);
        Tiler tiler(tall, g, tint, 68);
        const Image whole = tiler.render(m), tiles = tiler.assemble(m);
        CHECK(differing_pixels(whole, tiles) == 0, "too tall: %ld pixels differ between the map and its tiles", differing_pixels(whole, tiles));
    }
}

TEST_SUITE(depth_shadows) {
    Staging g;
    const Tint tint{0, 71};
    const int T = g.T;
    const std::vector<Ground> stack = top_grounds();
    // Planks to the left of a lawn, and of a floor of cobbles; the same
    // maps without the planks show what the shadow does. The border is
    // straight: the first column right of it is all in shadow, the second
    // too, but for one pair of pixels in four on the rough lawn.
    for (const int lower : {4, 5}) {
        TileMap m(4, 4, g, 71), bare(4, 4, g, 71);
        for (int j = 0; j <= 4; ++j)
            for (int i = 0; i <= 4; ++i) {
                m.at(i, j) = static_cast<uint8_t>(i < 2 ? 6 : lower);
                bare.at(i, j) = static_cast<uint8_t>(lower);
            }
        Tiler tiler(stack, g, tint, 71);
        const Image img = tiler.render(m), plain = tiler.render(bare);
        const int border = T + T / 2;  // the first column right of the planks
        long rows = 0, first = 0, second = 0, third = 0;
        for (int y = 4; y < img.height; ++y) {
            ++rows;
            first += lightness(img, border, y) < lightness(plain, border, y) - 1e-9;
            second += lightness(img, border + 1, y) < lightness(plain, border + 1, y) - 1e-9;
            third += img.get(border + 2, y) != plain.get(border + 2, y);
        }
        CHECK(stack[static_cast<std::size_t>(lower)].straight == (lower == 5), "ground %d: built or not", lower);
        // (what stands on the ground, a flower or a blade, keeps its colour)
        CHECK(first * 10 >= rows * 8, "on ground %d only %ld of %ld pixels beside the planks are in shadow", lower, first, rows);
        if (lower == 5) CHECK(second * 10 >= rows * 8, "on cobbles only %ld of %ld pixels of the second step are in shadow", second, rows);
        else CHECK(second * 10 >= rows * 5 && second * 10 <= rows * 9, "on grass %ld of %ld pixels of the second step are in shadow", second, rows);
        // (a pixel may differ there for another reason: the outlines of the ground are smoothed up to the planks)
        CHECK(third * 10 <= rows, "the shadow of the planks reaches a third pixel in %ld of %ld rows", third, rows);
    }
    // Raised ground: its shadow lies to the right of it and below its face, not to its left or above it.
    {
        const std::vector<Ground> raised = raised_grounds();
        TileMap m(5, 5, g, 72), bare(5, 5, g, 72);
        for (int j = 0; j <= 5; ++j)
            for (int i = 0; i <= 5; ++i) {
                m.at(i, j) = static_cast<uint8_t>(i >= 2 && i <= 3 && j >= 2 && j <= 3 ? 6 : 3);
                bare.at(i, j) = 3;
            }
        Tiler tiler(raised, g, tint, 72);
        const Image img = tiler.render(m), plain = tiler.render(bare);
        const int lo = T + T / 2, hi = 3 * T + T / 2;  // the deck: [lo, hi) each way
        const int face = raised[6].raised;
        long left = 0, above = 0, right = 0, below = 0;
        for (int k = lo + 6; k < hi; ++k) {
            for (int d = 1; d <= 3; ++d) {
                left += img.get(lo - d, k) != plain.get(lo - d, k);
                above += img.get(k, lo - d) != plain.get(k, lo - d);
            }
            right += lightness(img, hi, k) < lightness(plain, hi, k) - 1e-9;
            below += lightness(img, k, hi + face) < lightness(plain, k, hi + face) - 1e-9;
        }
        const long run = hi - lo - 6;
        CHECK((left + above) * 10 <= run, "the deck changes %ld pixels to its left and %ld above it", left, above);
        CHECK(right * 10 >= run * 9, "only %ld of %ld pixels right of the deck are in shadow", right, run);
        CHECK(below * 10 >= run * 9, "only %ld of %ld pixels below the deck's board are in shadow", below, run);
    }
}
