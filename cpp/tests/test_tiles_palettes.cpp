// Tile generator checks for the palettes (biomes):
//  * palettes_list: the biomes have names of their own and are found by them; the two worlds come first; a number
//    beyond the list counts as the nearest in it
//  * palettes_inks: in every biome every material has the ramps of its world, each from dark to light; any two
//    biomes can be told apart; what a biome leaves alone is its world's bit for bit; the seed still shifts the hues
//  * palettes_terrain: in every biome the tiles fit together, the ground under every pixel is that of its world, and
//    the picture is drawn like its world's: solid where that is solid, edged where that has an edge
// (The things of a biome and its habits: details_biomes, in test_tiles_details.cpp.)
#include <algorithm>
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

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

// how far apart two colours are (in OKLab)
double apart(uint32_t a, uint32_t b) { return delta_e(rgba_to_oklab(a), rgba_to_oklab(b)); }

// The colour that a ground is seen by: the middle tone of its main ramp.
struct Key {
    const char* material;
    int ramp;
};
const Key kKeys[] = {{"grass", 0}, {"water", 0}, {"sand", 0}, {"dirt", 0}, {"cobble", 1}, {"soil", 0}, {"rock", 1}, {"brick", 1}, {"planks", 1}, {"thatch", 0}};

uint32_t key_colour(const Key& k, const Tint& t) { return find_material(k.material)->inks(t).ramps[static_cast<std::size_t>(k.ramp)][kMidTone]; }

// the largest difference between two tints over the key colours
double most_apart(const Tint& a, const Tint& b) {
    double most = 0;
    for (const Key& k : kKeys) most = std::max(most, apart(key_colour(k, a), key_colour(k, b)));
    return most;
}

// A map with the grounds 0 to n - 1 in blocks of two by two corners, picked by a hash.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("palettes_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(r.fork(static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2)).below(n));
    return m;
}

}  // namespace

TEST_SUITE(palettes_list) {
    const std::vector<Biome>& all = builtin_biomes();
    CHECK(all.size() >= 9, "%zu biomes", all.size());
    CHECK(all.size() >= 2 && all[0].world == 0 && all[1].world == 1, "the two worlds do not come first");
    CHECK(find_biome("temperate") == 0 && find_biome("pine coast") == 1, "the two worlds are not found by their names");
    std::set<std::string> names;
    for (std::size_t b = 0; b < all.size(); ++b) {
        const Biome& k = all[b];
        CHECK(k.name && k.name[0] && k.note && k.note[0], "biome %zu has no name or no note", b);
        CHECK(names.insert(k.name).second, "two biomes are called %s", k.name);
        CHECK(k.world == 0 || k.world == 1, "%s is painted over world %d", k.name, k.world);
        CHECK(find_biome(k.name) == static_cast<int>(b), "%s is found as number %d, and is number %zu", k.name, find_biome(k.name), b);
        CHECK(&biome_of(Tint{static_cast<int>(b), 1}) == &all[b], "the biome of tint %zu is not biome %zu", b, b);
        CHECK(alpha(k.sky_high) == 255 && alpha(k.sky_low) == 255 && k.sky_high != k.sky_low, "%s: its sky is %08x above and %08x below", k.name, k.sky_high, k.sky_low);
        // for the names of files and for a command line: small letters and single spaces
        bool plain = true;
        for (const char* c = k.name; *c; ++c) plain = plain && ((*c >= 'a' && *c <= 'z') || (*c == ' ' && c != k.name && c[1] && c[1] != ' '));
        CHECK(plain, "the name \"%s\" has more in it than small letters and single spaces", k.name);
    }
    for (const char* name : {"autumn", "frost", "savanna", "swamp", "ashlands", "twilight", "lagoon"}) CHECK(find_biome(name) >= 2, "there is no biome called %s", name);
    CHECK(find_biome("") == -1 && find_biome("Temperate") == -1 && find_biome("no such place") == -1, "a biome is found by a name that is none");
    // a number beyond the list counts as the nearest in it
    CHECK(&biome_of(Tint{-1, 1}) == &all.front() && &biome_of(Tint{-1000000, 1}) == &all.front(), "a biome below 0 is not the first");
    CHECK(&biome_of(Tint{static_cast<int>(all.size()), 1}) == &all.back() && &biome_of(Tint{1000000, 1}) == &all.back(), "a biome beyond the list is not the last");
    CHECK(&biome_of(Tint{}) == &all.front(), "a tint as it comes is not of the first world");
    // the list is the same every time
    CHECK(&builtin_biomes() == &all && builtin_biomes().size() == all.size(), "the list of biomes is made anew");
}

TEST_SUITE(palettes_inks) {
    const std::vector<Biome>& all = builtin_biomes();
    const int count = static_cast<int>(all.size());
    const uint64_t seed = 1;

    for (int b = 0; b < count; ++b) {
        const char* const name = all[static_cast<std::size_t>(b)].name;
        const Tint tint{b, seed}, world{all[static_cast<std::size_t>(b)].world, seed};
        int ramps = 0, changed = 0;
        for (const Material& m : materials()) {
            const Inks mine = m.inks(tint), base = m.inks(world);
            // ---- the ramps of its world, one for one: a picture drawn in ink means the same in every biome
            CHECK(mine.ramps.size() == base.ramps.size(), "%s, %s: %zu ramps, and %zu in its world", name, m.name, mine.ramps.size(), base.ramps.size());
            if (mine.ramps.size() != base.ramps.size()) continue;
            CHECK(mine.ramps == m.inks(tint).ramps, "%s, %s: the inks differ the second time", name, m.name);
            for (std::size_t r = 0; r < mine.ramps.size(); ++r) {
                // what has no colour in its world has none here (the air, the space under a platform)
                bool clear = true, solid = true, base_clear = true;
                for (int t = 0; t < kTones; ++t) {
                    clear = clear && alpha(mine.ramps[r][static_cast<std::size_t>(t)]) == 0;
                    solid = solid && alpha(mine.ramps[r][static_cast<std::size_t>(t)]) == 255;
                    base_clear = base_clear && alpha(base.ramps[r][static_cast<std::size_t>(t)]) == 0;
                }
                CHECK(clear == base_clear && (clear || solid), "%s, %s ramp %zu: clear %d, solid %d; clear in its world: %d", name, m.name, r, clear, solid, base_clear);
                if (clear) continue;
                ++ramps;
                changed += mine.ramps[r] != base.ramps[r];
                // ---- from dark to light, every tone apart from the next: shadows stay shadows
                double least = 1.0;
                for (int t = 1; t < kTones; ++t)
                    least = std::min(least, rgba_to_oklab(mine.ramps[r][static_cast<std::size_t>(t)]).L - rgba_to_oklab(mine.ramps[r][static_cast<std::size_t>(t - 1)]).L);
                CHECK(least > 0.004, "%s, %s ramp %zu: two tones in a row are %.4f apart in lightness", name, m.name, r, least);
                // ... and a ramp spans enough of it to model a surface
                const double span = rgba_to_oklab(mine.ramps[r][kTones - 1]).L - rgba_to_oklab(mine.ramps[r][0]).L;
                CHECK(span > 0.12, "%s, %s ramp %zu: from its darkest tone to its lightest it is %.3f", name, m.name, r, span);
            }
        }
        if (b < 2) {
            CHECK(changed == 0, "%s is a world, and %d of its ramps are not its own", name, changed);
            continue;
        }
        // ---- a biome is its world repainted: most of what there is has another colour
        CHECK(changed * 4 >= ramps, "%s: only %d of %d ramps differ from its world's", name, changed, ramps);
        CHECK(most_apart(tint, world) > 0.08, "%s: the ground that differs most from its world's is %.3f from it", name, most_apart(tint, world));

        // ---- what it leaves alone is its world's, bit for bit: the wool of the rugs, the glow of the lava
        CHECK(carpet_inks(tint).ramps == carpet_inks(world).ramps, "%s: the rugs are not those of its world", name);
        const Inks lava = lava_inks(tint), lava_world = lava_inks(world);
        CHECK(lava.ramps.size() == 3 && lava.ramps[1] == lava_world.ramps[1] && lava.ramps[2] == lava_world.ramps[2], "%s: the lava does not glow as in its world", name);

        // ---- in the classic style the seed still shifts the hues a little, and no more than that (what the
        // style of a seed does is checked in test_tiles_style.cpp)
        const Tint classic{b, seed, 0};
        const double shift = apart(key_colour(kKeys[0], classic), key_colour(kKeys[0], Tint{b, seed + 1, 0}));
        double most = shift;
        for (uint64_t s = 2; s <= 9; ++s) most = std::max(most, apart(key_colour(kKeys[0], classic), key_colour(kKeys[0], Tint{b, seed + s, 0})));
        CHECK(most > 0.0 && most < 0.06, "%s: over nine seeds the grass moves by %.4f at most", name, most);
    }

    // ---- any two biomes can be told apart by the ground: some ground differs clearly
    double closest = 1.0;
    int ca = 0, cb = 0;
    for (int a = 0; a < count; ++a)
        for (int b = a + 1; b < count; ++b) {
            const double d = most_apart(Tint{a, seed}, Tint{b, seed});
            if (d < closest) closest = d, ca = a, cb = b;
        }
    CHECK(closest > 0.08, "%s and %s are %.3f apart at most", all[static_cast<std::size_t>(ca)].name, all[static_cast<std::size_t>(cb)].name, closest);

    // ---- a number beyond the list gives the inks of the nearest biome
    for (const Material& m : materials()) {
        CHECK(m.inks(Tint{-3, seed}).ramps == m.inks(Tint{0, seed}).ramps, "%s: the inks of biome -3 are not those of the first", m.name);
        CHECK(m.inks(Tint{count + 5, seed}).ramps == m.inks(Tint{count - 1, seed}).ramps, "%s: the inks of a biome beyond the list are not those of the last", m.name);
    }

    // ---- what the biomes are known by
    struct Mark {
        const char* biome;
        const char* material;
        int ramp;
        double light_min, light_max;    // of the middle tone
        double chroma_min, chroma_max;
        double hue_min, hue_max;        // degrees; any hue if both are 0
    };
    const Mark marks[] = {
        {"autumn", "grass", 0, 0.60, 0.72, 0.09, 0.14, 80, 110},      // gold
        {"autumn", "water", 0, 0.50, 0.62, 0.07, 0.11, 230, 260},     // still blue
        {"frost", "grass", 0, 0.72, 0.84, 0.01, 0.05, 0, 0},          // rime: pale, nearly without colour
        {"frost", "sand", 0, 0.84, 0.93, 0.00, 0.035, 0, 0},          // snow
        {"frost", "water", 0, 0.38, 0.52, 0.04, 0.09, 215, 255},      // dark
        {"savanna", "grass", 0, 0.68, 0.80, 0.07, 0.12, 85, 110},     // straw
        {"savanna", "dirt", 0, 0.55, 0.66, 0.085, 0.13, 30, 55},      // red earth
        {"savanna", "water", 0, 0.60, 0.72, 0.08, 0.13, 180, 210},    // turquoise
        {"swamp", "grass", 0, 0.48, 0.60, 0.08, 0.13, 110, 135},      // sour green
        {"swamp", "water", 0, 0.40, 0.54, 0.03, 0.08, 140, 180},      // tea
        {"swamp", "dirt", 0, 0.34, 0.46, 0.03, 0.065, 0, 0},          // peat
        {"ashlands", "grass", 0, 0.50, 0.62, 0.00, 0.035, 0, 0},      // ash
        {"ashlands", "sand", 0, 0.38, 0.50, 0.00, 0.03, 0, 0},        // black sand
        {"ashlands", "cobble", 1, 0.36, 0.48, 0.00, 0.03, 0, 0},      // basalt
        {"twilight", "grass", 0, 0.40, 0.52, 0.05, 0.10, 190, 230},   // blue-green dusk
        {"twilight", "water", 0, 0.36, 0.48, 0.08, 0.14, 265, 300},   // indigo
        {"lagoon", "water", 0, 0.64, 0.75, 0.09, 0.14, 190, 220},     // clear turquoise
        {"lagoon", "sand", 0, 0.86, 0.94, 0.02, 0.06, 80, 100},       // coral sand
        {"frost", "ice", 0, 0.78, 0.83, 0.03, 0.06, 225, 245},        // blue, where its world has it green
        {"swamp", "ice", 0, 0.68, 0.76, 0.02, 0.045, 150, 185},       // the ice of a peat pool
        {"ashlands", "snow", 0, 0.78, 0.87, 0.00, 0.01, 0, 0},        // grey with ash
        {"twilight", "snow", 0, 0.83, 0.90, 0.02, 0.045, 245, 280},   // blue at dusk
        {"twilight", "ice", 0, 0.68, 0.76, 0.04, 0.07, 250, 280},     // violet
    };
    for (const Mark& k : marks) {
        const int b = find_biome(k.biome);
        if (b < 0) continue;  // (palettes_list says so)
        // (in the classic style, which these were tuned with; in every style, more loosely: style_choice)
        const OkLch c = to_lch(rgba_to_oklab(find_material(k.material)->inks(Tint{b, seed, 0}).ramps[static_cast<std::size_t>(k.ramp)][kMidTone]));
        const double hue = c.h * 360.0;
        const bool hue_ok = (k.hue_min == 0 && k.hue_max == 0) || (hue >= k.hue_min && hue <= k.hue_max);
        CHECK(c.L >= k.light_min && c.L <= k.light_max && c.C >= k.chroma_min && c.C <= k.chroma_max && hue_ok, "%s, %s: lightness %.3f, chroma %.3f, hue %.0f", k.biome,
              k.material, c.L, c.C, hue);
    }
}

TEST_SUITE(palettes_terrain) {
    const std::vector<Biome>& all = builtin_biomes();
    const uint64_t seed = 5;
    struct Case {
        const char* name;
        std::vector<Ground> stack;
        int W, H, codes;
        const char* biomes;  // the biomes it is tried in, as a list of names; null: all
    };
    const Case cases[] = {{"top", weathered(top_grounds(), 1), 5, 3, 0, nullptr},
                          {"village", weathered(village_grounds(), 1), 4, 3, 0, "frost ashlands"},
                          {"side", weathered(side_grounds(), 1), 5, 3, 6, "frost ashlands twilight"}};
    const auto listed = [](const char* list, std::string_view name) {
        const std::string_view all_names(list);
        const std::size_t at = all_names.find(name);
        return at != std::string_view::npos && (at == 0 || all_names[at - 1] == ' ') && (at + name.size() == all_names.size() || all_names[at + name.size()] == ' ');
    };
    for (const Case& c : cases) {
        Staging g;
        if (c.codes > 0) g.codes = c.codes;
        const TileMap m = patchwork(c.W, c.H, g, seed, static_cast<int>(c.stack.size()));
        // the two worlds, to compare with
        std::vector<Image> world_picture;
        std::vector<Grid> world_grounds;
        std::vector<std::size_t> world_tiles;
        for (int w = 0; w < 2; ++w) {
            Tiler tiler(c.stack, g, Tint{w, seed}, seed);
            world_picture.push_back(tiler.assemble(m));
            world_grounds.push_back(tiler.grounds(m));
            world_tiles.push_back(tiler.tiles_made());
        }
        CHECK(world_grounds[0] == world_grounds[1], "%s: the two worlds have their grounds at different places", c.name);
        int tried = 0;
        for (std::size_t b = 2; b < all.size(); ++b) {
            const char* const name = all[b].name;
            if (c.biomes && !listed(c.biomes, name)) continue;
            ++tried;
            const std::size_t w = static_cast<std::size_t>(all[b].world);
            Tiler tiler(c.stack, g, Tint{static_cast<int>(b), seed}, seed);
            const Image picture = tiler.assemble(m);
            // ---- the tiles fit together
            const long seams = differing_pixels(picture, tiler.render(m));
            CHECK(seams == 0, "%s, %s: %ld pixels differ between the map assembled from tiles and rendered whole", name, c.name, seams);
            // ---- the ground under every pixel is that of its world, and as many tiles are made
            CHECK(tiler.grounds(m) == world_grounds[w], "%s, %s: the grounds are not where they are in its world", name, c.name);
            CHECK(tiler.tiles_made() == world_tiles[w], "%s, %s: %zu tiles, and %zu in its world", name, c.name, tiler.tiles_made(), world_tiles[w]);
            // ---- it is another picture, of the same things: what is open air in one is open air in the other
            const long differ = differing_pixels(picture, world_picture[w]);
            const long pixels = static_cast<long>(picture.width) * picture.height;
            CHECK(differ * 5 >= pixels, "%s, %s: only %ld of %ld pixels differ from its world's picture", name, c.name, differ, pixels);
            // (along a silhouette, smoothing may put an in-between pixel into the air in one of the two alone)
            long solid = 0, air = 0;
            for (std::size_t i = 3; i < picture.rgba.size(); i += 4) {
                solid += (picture.rgba[i] == 255) != (world_picture[w].rgba[i] == 255);
                air += (picture.rgba[i] == 0) != (world_picture[w].rgba[i] == 0);
            }
            CHECK(solid == 0 && air * 1000 <= pixels, "%s, %s: of %ld pixels, %ld are solid and %ld are open air in one of the two pictures alone", name, c.name, pixels,
                  solid, air);
            // ---- pixel for pixel it is drawn like its world: where the world's picture has an edge between two
            // pixels (they differ), most of the time this one has an edge too, and where the world's is flat, so is
            // this one (smoothing, which goes by contrast, may put an in-between pixel here or there)
            long edges = 0, kept = 0, flats = 0, broken = 0;
            for (int y = 0; y < picture.height; ++y)
                for (int x = 0; x + 1 < picture.width; ++x) {
                    const bool edge_world = world_picture[w].get(x, y) != world_picture[w].get(x + 1, y), edge = picture.get(x, y) != picture.get(x + 1, y);
                    edges += edge_world, kept += edge_world && edge;
                    flats += !edge_world, broken += !edge_world && edge;
                }
            CHECK(kept * 100 >= edges * 90 && broken * 100 <= flats * 3, "%s, %s: %ld of %ld edges of its world's picture are edges here; %ld of %ld flat places are not flat here", name,
                  c.name, kept, edges, broken, flats);
        }
        CHECK(tried >= 2, "%s: tried in %d biomes", c.name, tried);
    }

    // ---- the water moves in every biome, and its loop has the frames of its world
    {
        const Staging g;
        const std::vector<Ground> stack = top_grounds();
        TileMap m(3, 2, g, seed);
        for (uint8_t& c : m.ground) c = 1;  // water
        m.at(1, 1) = 2;                     // an island of sand
        for (const char* name : {"frost", "twilight"}) {
            const int b = find_biome(name);
            if (b < 0) continue;
            Tiler tiler(stack, g, Tint{b, seed}, seed), world(stack, g, Tint{all[static_cast<std::size_t>(b)].world, seed}, seed);
            CHECK(tiler.frames() == world.frames() && tiler.frames() > 1, "%s: the water has %d frames, and %d in its world", name, tiler.frames(), world.frames());
            long moved = 0, seams = 0;
            for (int f = 0; f < tiler.frames(); ++f) {
                seams += differing_pixels(tiler.assemble(m, f), tiler.render(m, f));
                if (f > 0) moved += differing_pixels(tiler.assemble(m, f), tiler.assemble(m, 0)) > 0;
            }
            CHECK(seams == 0 && moved == tiler.frames() - 1, "%s: over its frames %ld pixels differ between tiles and whole, and %ld frames differ from the first", name, seams,
                  moved);
        }
    }
}
