// tilegen: connectable pixel-art tile sets.
//
//   tilegen top [--out DIR]       the top-down grounds at 32 px with rich
//                                 matching: a scene in two worlds, the same
//                                 scene as a classic set, the tiles it is
//                                 made of, and swatches to judge repetition
//   tilegen side [--out DIR]      the side view at 32 px: a scene in three
//                                 layers of tiles (background wall, terrain,
//                                 platforms) over several backdrops, in two
//                                 worlds; the layers by themselves; the
//                                 tiles; close-ups; swatches
//   tilegen more [--out DIR]      more top-down grounds: cracked earth, lava
//                                 in motion, roofs of thatch, rugs; a village
//                                 and badlands as scenes, close-ups, swatches
//   tilegen hero [--out DIR]      the hero materials in full colour (32 px)
//   tilegen lab [--out DIR]       the automata lab: every candidate rule at
//                                 tile scale, on labelled sheets
//   tilegen legacy [--out DIR]    the first look prototype (16 px): scenes,
//                                 material swatches and raw corner sets
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "spritegen/gif.hpp"
#include "spritegen/png.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

struct Options {
    std::string command;
    std::string out = "tiles_out";
    uint64_t seed = 1;
    int codes = 0;  // 0: as the staging has it
};

void usage(FILE* f) {
    std::fprintf(f,
                 "usage: tilegen <command> [--out DIR] [--seed N] [--codes N]\n"
                 "commands:\n"
                 "  top      the top-down grounds at 32 px with rich matching: scenes, tiles, swatches;\n"
                 "           the scene in motion; the scene with raised ground\n"
                 "  side     the side view at 32 px: a scene in three layers of tiles, close-ups, swatches\n"
                 "  more     more top-down grounds: cracked earth, lava, thatch, rugs; a village and badlands\n"
                 "  hero     the hero materials in full colour (32 px)\n"
                 "  lab      the automata lab: every candidate rule on labelled sheets\n"
                 "  legacy   the first look prototype (16 px): scenes, swatches, corner sets\n"
                 "options:\n"
                 "  --codes N   top, side, more: values a corner code can take (1 to 16; 1 gives classic sets)\n");
}

[[noreturn]] void die(const std::string& msg) {
    std::fprintf(stderr, "tilegen: %s\n", msg.c_str());
    usage(stderr);
    std::exit(2);
}

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) die("missing value for " + a);
            return argv[++i];
        };
        if (a == "--out") o.out = value();
        else if (a == "--seed") o.seed = std::strtoull(value().c_str(), nullptr, 10);
        else if (a == "--codes") {
            o.codes = std::atoi(value().c_str());
            if (o.codes < 1 || o.codes > 16) die("--codes takes 1 to 16");
        }
        else if (a == "--help" || a == "-h") {
            usage(stdout);
            std::exit(0);
        } else if (!a.empty() && a[0] == '-') die("unknown option " + a);
        else if (o.command.empty()) o.command = a;
        else die("unexpected argument " + a);
    }
    if (o.command.empty()) die("no command");
    return o;
}

void save(const std::string& path, const Image& img) {
    if (!write_png(path, img)) die("cannot write " + path + " (does the directory exist?)");
}

long differing_pixels(const Image& a, const Image& b) {
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

// Writes frames as an animated PNG (exact colours) and as a GIF. A GIF holds
// 255 colours: of more it keeps the commonest, and every other pixel gets
// the nearest of them. Returns how many colours the GIF had to do without.
int save_animation(const std::string& base, const std::vector<Image>& frames, int centiseconds) {
    std::vector<ApngFrame> apng;
    for (const Image& f : frames) apng.push_back({&f, static_cast<uint16_t>(centiseconds), 100});
    if (!write_file(base + ".png", encode_apng(apng))) die("cannot write " + base + ".png");
    const std::vector<uint16_t> delays(frames.size(), static_cast<uint16_t>(centiseconds));
    std::vector<uint8_t> gif = encode_gif(frames, delays);
    int dropped = 0;
    if (gif.empty()) {
        std::map<uint32_t, long> uses;
        for (const Image& f : frames)
            for (int y = 0; y < f.height; ++y)
                for (int x = 0; x < f.width; ++x) ++uses[f.get(x, y)];
        std::vector<std::pair<long, uint32_t>> order;
        for (const auto& [colour, n] : uses) order.push_back({-n, colour});
        std::sort(order.begin(), order.end());
        std::vector<uint32_t> keep;
        for (std::size_t k = 0; k < order.size() && k < 255; ++k) keep.push_back(order[k].second);
        dropped = static_cast<int>(order.size() - keep.size());
        PaletteMap palette;
        if (!palette.set(keep)) die("cannot build a palette for " + base + ".gif");
        std::vector<std::vector<uint8_t>> indices;
        for (const Image& f : frames) indices.push_back(palette.indices(f));
        gif = encode_gif(frames[0].width, frames[0].height, palette, indices, delays);
    }
    if (!write_file(base + ".gif", gif)) die("cannot write " + base + ".gif");
    return dropped;
}

void run_lab(const Options& o) {
    for (const LabSheet& sheet : automata_lab(o.seed)) {
        save(o.out + "/" + sheet.name + ".png", sheet.image);
        std::printf("%s.png  %d x %d\n", sheet.name.c_str(), sheet.image.width, sheet.image.height);
    }
    std::vector<Image> lava;
    for (const Image& f : lab_lava_frames(o.seed)) lava.push_back(upscale(f, 4));
    save_animation(o.out + "/lab_lava", lava, 14);
    std::printf("lab_lava.png, lab_lava.gif  %zu frames\n", lava.size());
}

Image crop(const Image& src, int x, int y, int w, int h) {
    Image out;
    out.resize(w, h);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) out.set(i, j, src.get(x + i, y + j));
    return out;
}

// The hero materials in full colour. Each is drawn as one piece of material
// without repeats (what rich matching aims for) and as one 32-pixel tile
// repeated, at three strengths of anti-aliasing. Two sheets put them next to
// the first prototype and next to each other.
void run_hero(const Options& o) {
    Tint tint;
    tint.seed = o.seed;
    struct Hero {
        const char* name;
        int legacy;  // the same material in the first prototype
        Inks (*inks)(const Tint&);
        Canvas (*draw)(Layout&, const Where&);
    };
    const Hero heroes[] = {{"grass", kGrass, grass_inks, draw_grass},
                           {"cobble", kCobble, cobble_inks, draw_cobble},
                           {"water", kWater, water_inks, draw_water},
                           {"brick", kBrick, brick_inks, draw_brick}};
    Ctx old;
    old.T = 32;
    old.S = 2;
    old.band = 4;
    old.seed = o.seed;
    const Palette old_pal = make_palette(old);
    std::vector<SheetItem> compare, smooth;
    for (const Hero& hero : heroes) {
        const Inks inks = hero.inks(tint);
        const Image before = swatch(old, old_pal, hero.legacy, 3, -1, 0);
        compare.push_back({before, {std::string(hero.name) + ": first prototype", std::to_string(count_colors(before)) + " colours, 3 x 3 tiles"}, 0});
        for (Smooth mode : {Smooth::none, Smooth::selective, Smooth::full}) {
            const char* tag = mode == Smooth::none ? "crisp" : (mode == Smooth::selective ? "sel" : "full");
            SmoothOptions so;
            so.mode = mode;
            TorusLayout wide(96, 96, o.seed);
            const Canvas cw = hero.draw(wide, {});
            Image iw = resolve(cw, inks);
            antialias(iw, cw, so);
            save(o.out + "/hero_" + hero.name + "_wide_" + tag + ".png", iw);
            TorusLayout one(32, 32, o.seed);
            const Canvas ct = hero.draw(one, {});
            Image it = resolve(ct, inks);
            antialias(it, ct, so);
            save(o.out + "/hero_" + hero.name + "_tile_" + tag + ".png", repeat(it, 3, 3));
            const std::string colours = std::to_string(count_colors(iw)) + " colours";
            if (mode == Smooth::selective) {
                compare.push_back({iw, {std::string(hero.name) + ": now", colours + ", one piece"}, 0});
                std::printf("%-7s %s in 96 x 96\n", hero.name, colours.c_str());
            }
            const char* label = mode == Smooth::none ? "no anti-aliasing" : (mode == Smooth::selective ? "selective" : "full");
            smooth.push_back({crop(iw, 8, 8, 40, 30), {std::string(hero.name) + ": " + label, colours}, 0});
        }
    }
    SheetOptions so;
    so.columns = 4;
    so.zoom = 3;
    save(o.out + "/hero_compare.png", make_sheet("Hero materials at 32 px: the first prototype and now", compare, so));
    so.columns = 3;
    so.zoom = 8;
    save(o.out + "/hero_antialias.png", make_sheet("Anti-aliasing at three strengths (8 x zoom)", smooth, so));
}

// The top-down grounds at 32 px with rich matching.
void run_top(const Options& o) {
    const std::vector<Ground> stack = top_grounds();
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    // The scene in two worlds, put together from tiles and drawn in one piece.
    std::vector<SheetItem> compare;
    for (int world = 0; world < 2; ++world) {
        const uint64_t seed = o.seed + static_cast<uint64_t>(world);
        const Tint tint{world, seed};
        Tiler tiler(stack, rich, tint, seed);
        const TileMap m = top_map(seed, rich);
        const Image scene = tiler.assemble(m);
        std::printf("top seed %llu, %d codes: %zu tiles for %d places, %d colours, assembled vs whole: %ld pixels differ\n",
                    static_cast<unsigned long long>(seed), rich.codes, tiler.tiles_made(), m.W * m.H, count_colors(scene),
                    differing_pixels(scene, tiler.render(m)));
        save(o.out + "/top" + tag(seed) + ".png", scene);
        if (world > 0) continue;
        // The scene in motion: every frame put together from tiles. And the pond, larger.
        {
            std::vector<Image> frames{scene};
            long diff = 0;
            for (int f = 1; f < tiler.frames(); ++f) {
                frames.push_back(tiler.assemble(m, f));
                diff += differing_pixels(frames.back(), tiler.render(m, f));
            }
            const int dropped = save_animation(o.out + "/top_anim" + tag(seed), frames, 12);
            std::printf("top seed %llu in motion: %d frames, %zu tiles, assembled vs whole: %ld pixels differ; the GIF does without %d rare colours\n",
                        static_cast<unsigned long long>(seed), tiler.frames(), tiler.tiles_made(), diff, dropped);
            int x0 = m.W, y0 = m.H, x1 = 0, y1 = 0;  // the corners that are water
            for (int j = 0; j <= m.H; ++j)
                for (int i = 0; i <= m.W; ++i)
                    if (stack[m.get(i, j)].water) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
            if (x0 <= x1) {
                const int T = rich.T;
                const int left = std::max(0, x0 * T - T), top = std::max(0, y0 * T - T);
                const int right = std::min(m.W * T, x1 * T + T), bottom = std::min(m.H * T, y1 * T + T);
                std::vector<Image> pond;
                for (const Image& f : frames) pond.push_back(upscale(crop(f, left, top, right - left, bottom - top), 3));
                save_animation(o.out + "/top_pond" + tag(seed), pond, 12);
            }
        }
        // the tiles it is made of, sorted by the grounds at their corners
        std::vector<TileId> order;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) order.push_back(tile_id(m, i, j));
        const auto rank = [](const TileId& id) {
            uint64_t r = 0;
            for (int c = 0; c < 4; ++c) r = (r << 8) | id.ground[c];
            for (int c = 0; c < 4; ++c) r = (r << 4) | id.code[c];
            return (r << 4) | id.variant;
        };
        std::sort(order.begin(), order.end(), [&](const TileId& a, const TileId& b) { return rank(a) < rank(b); });
        order.erase(std::unique(order.begin(), order.end()), order.end());
        const int T = rich.T, columns = 24, rows = (static_cast<int>(order.size()) + columns - 1) / columns;
        Image atlas;
        atlas.resize(columns * (T + 1) + 1, rows * (T + 1) + 1);
        fill_rect(atlas, 0, 0, atlas.width, atlas.height, 0xFF2A2320u);
        for (std::size_t k = 0; k < order.size(); ++k)
            blit(atlas, tiler.tile(order[k]), 1 + static_cast<int>(k % columns) * (T + 1), 1 + static_cast<int>(k / columns) * (T + 1));
        save(o.out + "/top_tiles" + tag(seed) + ".png", atlas);
        // the same scene as a classic set
        Tiler plain(stack, classic, tint, seed);
        const TileMap pm = top_map(seed, classic);
        const Image plain_scene = plain.assemble(pm);
        std::printf("top seed %llu, 1 code: %zu tiles, assembled vs whole: %ld pixels differ\n", static_cast<unsigned long long>(seed),
                    plain.tiles_made(), differing_pixels(plain_scene, plain.render(pm)));
        save(o.out + "/top_classic" + tag(seed) + ".png", plain_scene);
        compare.push_back({plain_scene, {"classic: 1 code, " + std::to_string(plain.tiles_made()) + " tiles", "any two tiles of the set fit together"}, 0});
        compare.push_back({scene, {"rich: " + std::to_string(rich.codes) + " codes, " + std::to_string(tiler.tiles_made()) + " tiles",
                                   "stones, tufts and borders run on across the tile grid"}, 0});
    }
    SheetOptions so;
    so.columns = 1;
    so.zoom = 2;
    save(o.out + "/top_compare.png", make_sheet("The same map from a classic set and with rich matching (32 px tiles)", compare, so));
    // Every ground over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    const int N = 8;
    for (std::size_t k = 0; k < stack.size(); ++k)
        for (const Staging* g : {&classic, &rich}) {
            Tiler tiler(stack, *g, Tint{0, o.seed}, o.seed);
            TileMap m(N, N, *g, o.seed);
            for (uint8_t& t : m.ground) t = static_cast<uint8_t>(k);
            const Image img = tiler.assemble(m);
            const std::string name = name_of(stack[k]);
            std::string file = name;
            std::replace(file.begin(), file.end(), ' ', '_');
            if (g == &rich) save(o.out + "/swatch_" + file + ".png", img);
            swatches.push_back({img, {name + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/top_swatches.png", make_sheet("Every ground over 8 x 8 tiles: classic and rich", swatches, so));

    // Raised ground: the scene without it and with it, and close-ups.
    {
        const std::vector<Ground> raised = raised_grounds();
        const Tint tint{0, o.seed};
        const int T = rich.T;
        Tiler level(stack, rich, tint, o.seed), high(raised, rich, tint, o.seed);
        const TileMap lm = raised_map(o.seed, rich, false), hm = raised_map(o.seed, rich, true);
        const Image without = level.assemble(lm), with = high.assemble(hm);
        std::printf("top seed %llu with raised ground: %zu tiles, assembled vs whole: %ld pixels differ\n", static_cast<unsigned long long>(o.seed),
                    high.tiles_made(), differing_pixels(with, high.render(hm)));
        save(o.out + "/top_raised" + tag(o.seed) + ".png", with);
        std::vector<SheetItem> both;
        both.push_back({without, {"without: all ground on one level", "higher ground has a rim and a shadow of a pixel or two"}, 0});
        both.push_back({with, {"with: a plateau and a mound on banks of earth, a terrace of stones, a deck",
                               "faces along the south side; shadows fall down and to the right"}, 0});
        so.columns = 1;
        so.zoom = 2;
        save(o.out + "/top_raised_compare.png", make_sheet("Raised ground: the same map without and with it (32 px tiles)", both, so));
        // close-ups: the first tile of each kind, with what is around it
        struct Spot {
            const char* title;
            const char* note;
            int upper, lower;  // the grounds at the tile's upper and lower corners; -1: any but the upper one
            int from_row;
            bool side;         // the grounds at its left and right corners instead
        };
        const Spot spots[] = {{"the bank of the plateau", "a cut through earth", 7, 4, 0, false},
                              {"the mound", "blades hang over its bank", 7, 4, 5, false},
                              {"the side of the mound", "no face east or west: a rim and the shadow", 7, 4, 5, true},
                              {"the terrace", "the fronts of its last stones", 5, -1, 0, false},
                              {"the deck", "a board in shadow under its edge", 6, -1, 0, false}};
        std::vector<SheetItem> close;
        for (const Spot& spot : spots) {
            bool found = false;
            for (int j = spot.from_row; j < hm.H && !found; ++j)
                for (int i = 2; i + 2 < hm.W && !found; ++i) {
                    const int a = hm.get(i, j), b = spot.side ? hm.get(i, j + 1) : hm.get(i + 1, j);
                    const int c = spot.side ? hm.get(i + 1, j) : hm.get(i, j + 1), d = hm.get(i + 1, j + 1);
                    if (a != spot.upper || b != spot.upper) continue;
                    if (spot.lower >= 0 ? (c != spot.lower || d != spot.lower) : (c == spot.upper || d == spot.upper)) continue;
                    const int w = 128, h = 80;
                    const int x = std::clamp(i * T + T / 2 - w / 2, 0, with.width - w), y = std::clamp(j * T + T / 2 - h / 2, 0, with.height - h);
                    close.push_back({crop(with, x, y, w, h), {spot.title, spot.note}, 0});
                    found = true;
                }
        }
        so.columns = 3;
        so.zoom = 4;
        save(o.out + "/top_raised_closeups.png", make_sheet("Raised ground, four times enlarged", close, so));
    }
}

// More top-down grounds: cracked earth, lava, thatch and rugs.
void run_more(const Options& o) {
    Staging rich;
    if (o.codes > 0) rich.codes = o.codes;
    Staging classic = rich;
    classic.codes = 1;
    const int T = rich.T;
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    // Two scenes, each in two worlds and in motion. Close-ups: the first
    // tile with the given grounds at its corners (-1: any), and what is
    // around it.
    struct Spot {
        const char* title;
        const char* note;
        int corner[4];
    };
    struct Sample {
        const char* name;
        std::vector<Ground> stack;
        TileMap (*map)(uint64_t, const Staging&);
        std::vector<Spot> spots;
    };
    const Sample samples[] = {
        {"village", village_grounds(), village_map,
         {{"a hut", "thatch on a wall of boards, under the eaves", {7, 7, 2, 2}},
          {"the corner of a rug", "its band is mitred; a fringe at either end", {4, 4, 4, 5}},
          {"the second rug", "another design, from the same yarns", {4, 4, 6, 4}}}},
        {"badlands", badlands_grounds(), badlands_map,
         {{"the bank of the lava", "a line of crust; the earth beside it is scorched", {0, 0, 2, 2}},
          {"the mesa", "lighter dirt, standing on a cut through the earth", {4, 4, 1, 1}},
          {"cracked earth", "plates from a growth race; the cracks gape in places", {2, 2, 2, 2}}}},
    };
    std::vector<SheetItem> close;
    for (const Sample& sample : samples)
        for (int world = 0; world < 2; ++world) {
            const uint64_t seed = o.seed + static_cast<uint64_t>(world);
            Tiler tiler(sample.stack, rich, Tint{world, seed}, seed);
            const TileMap m = sample.map(seed, rich);
            std::vector<Image> frames;
            long diff = 0;
            for (int f = 0; f < tiler.frames(); ++f) {
                frames.push_back(tiler.assemble(m, f));
                diff += differing_pixels(frames.back(), tiler.render(m, f));
            }
            std::printf("%s seed %llu, %d codes: %d frames, %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", sample.name,
                        static_cast<unsigned long long>(seed), rich.codes, tiler.frames(), tiler.tiles_made(), count_colors(frames[0]), diff);
            save(o.out + "/" + sample.name + tag(seed) + ".png", frames[0]);
            if (world > 0) continue;
            const int dropped = save_animation(o.out + "/" + sample.name + "_anim" + tag(seed), frames, 12);
            std::printf("%s seed %llu in motion: the GIF does without %d rare colours\n", sample.name, static_cast<unsigned long long>(seed), dropped);
            for (const Spot& spot : sample.spots) {
                bool found = false;
                for (int j = 1; j + 1 < m.H && !found; ++j)
                    for (int i = 2; i + 2 < m.W && !found; ++i) {
                        bool fits = true;
                        for (int c = 0; c < 4; ++c) fits = fits && (spot.corner[c] < 0 || m.get(i + (c & 1), j + (c >> 1)) == spot.corner[c]);
                        if (!fits) continue;
                        const int w = 128, h = 80;
                        const int x = std::clamp(i * T + T / 2 - w / 2, 0, frames[0].width - w), y = std::clamp(j * T + T / 2 - h / 2, 0, frames[0].height - h);
                        close.push_back({crop(frames[0], x, y, w, h), {spot.title, spot.note}, 0});
                        found = true;
                    }
            }
            // the lava, larger
            if (std::string(sample.name) == "badlands") {
                int x0 = m.W, y0 = m.H, x1 = 0, y1 = 0;
                for (int j = 0; j <= m.H; ++j)
                    for (int i = 0; i <= m.W; ++i)
                        if (sample.stack[m.get(i, j)].molten) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
                if (x0 <= x1) {
                    const int left = std::max(0, x0 * T - T), top = std::max(0, y0 * T - T);
                    const int right = std::min(m.W * T, x1 * T + T), bottom = std::min(m.H * T, y1 * T + T);
                    std::vector<Image> lake;
                    for (const Image& f : frames) lake.push_back(upscale(crop(f, left, top, right - left, bottom - top), 2));
                    save_animation(o.out + "/badlands_lava" + tag(seed), lake, 12);
                }
            }
        }
    SheetOptions so;
    so.columns = 3;
    so.zoom = 4;
    save(o.out + "/more_closeups.png", make_sheet("New grounds, four times enlarged", close, so));

    // Every design of the rug on a floor of boards, in both worlds.
    std::vector<SheetItem> rugs;
    for (int world = 0; world < 2; ++world)
        for (int design = 0; design < kCarpetDesigns; ++design) {
            std::vector<Ground> stack(2);
            stack[0].material = find_material("planks");
            stack[1].material = find_material("carpet");
            stack[1].design = design;
            stack[1].straight = true;
            stack[1].rim_dark = -1;
            stack[1].shadow = 1;
            stack[1].fringe = 2;
            const uint64_t seed = o.seed + static_cast<uint64_t>(world);
            Tiler tiler(stack, rich, Tint{world, seed}, seed);
            TileMap m(4, 3, rich, seed);
            for (int j = 1; j <= 2; ++j)
                for (int i = 1; i <= 3; ++i) m.at(i, j) = 1;
            rugs.push_back({tiler.assemble(m), {"design " + std::to_string(design) + (world ? ", the other world" : ""), carpet_design(design)}, 0});
        }
    so.columns = 3;
    so.zoom = 3;
    save(o.out + "/more_rugs.png", make_sheet("Rugs: one-dimensional automata draw the border and the field", rugs, so));

    // Every new ground over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    for (const char* name : {"cracked", "lava", "thatch", "carpet"})
        for (const Staging* g : {&classic, &rich}) {
            std::vector<Ground> stack(1);
            stack[0].material = find_material(name);
            Tiler tiler(stack, *g, Tint{0, o.seed}, o.seed);
            const TileMap m(8, 8, *g, o.seed);
            const Image img = tiler.assemble(m);
            if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
            swatches.push_back({img, {std::string(name) + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/more_swatches.png", make_sheet("The new grounds over 8 x 8 tiles: classic and rich", swatches, so));
}

// A backdrop to put tiles over: bands of colour from `top` down to `bottom`.
Image backdrop(int w, int h, uint32_t top, uint32_t bottom, int bands) {
    Image img;
    img.resize(w, h);
    for (int y = 0; y < h; ++y) {
        const int band = y * bands / h;
        uint32_t colour = 0xFF000000u;
        for (int k = 0; k < 3; ++k) {
            const int a = static_cast<int>((top >> (8 * k)) & 255), b = static_cast<int>((bottom >> (8 * k)) & 255);
            colour |= static_cast<uint32_t>(a + (b - a) * band / std::max(1, bands - 1)) << (8 * k);
        }
        for (int x = 0; x < w; ++x) img.set(x, y, colour);
    }
    return img;
}

// Squares in two greys: what shows through is transparent.
Image chequers(int w, int h, int size) {
    Image img;
    img.resize(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) img.set(x, y, ((x / size + y / size) & 1) ? 0xFF4A4440u : 0xFF3A3430u);
    return img;
}

// The side view at 32 px: three layers of tiles, each a set of its own, put
// over a backdrop with their alpha.
void run_side(const Options& o) {
    Staging rich;
    rich.codes = o.codes > 0 ? o.codes : 6;  // level ground keeps to a third of the codes: six leave it two to choose from
    Staging classic = rich;
    classic.codes = 1;
    const std::vector<Ground> stacks[3] = {wall_grounds(), side_grounds(), platform_grounds()};
    const char* const names[3] = {"wall", "terrain", "platform"};
    const auto tag = [](uint64_t seed) { return "_s" + std::to_string(seed); };
    struct World {
        SideMaps maps;
        std::unique_ptr<Tiler> tiler[3];
        Image layer[3];
        std::size_t tiles = 0;
        long differ = 0;
        const TileMap& map(int k) const { return k == 0 ? maps.wall : (k == 1 ? maps.terrain : maps.platform); }
        Image over_backdrop(Image img) const {
            for (const Image& l : layer) over(img, l);
            return img;
        }
    };
    const auto build = [&](const Staging& g, const Tint& tint, uint64_t seed) {
        World world;
        world.maps = side_maps(seed, g);
        for (int k = 0; k < 3; ++k) {
            world.tiler[k] = std::make_unique<Tiler>(stacks[k], g, tint, seed);
            world.layer[k] = world.tiler[k]->assemble(world.map(k));
            world.differ += differing_pixels(world.layer[k], world.tiler[k]->render(world.map(k)));
            world.tiles += world.tiler[k]->tiles_made();
        }
        return world;
    };
    const int T = rich.T;
    const SideMaps shape = side_maps(o.seed, rich);
    const int w = shape.terrain.W * T, h = shape.terrain.H * T;
    const Image day = backdrop(w, h, 0xFFE4B884u, 0xFFF0DEBCu, 7), dusk = backdrop(w, h, 0xFFA06E68u, 0xFFA0BEECu, 7);
    const Image cave = backdrop(w, h, 0xFF2E1E1Eu, 0xFF3C2C34u, 4);
    std::vector<SheetItem> compare;
    for (int k = 0; k < 2; ++k) {
        const uint64_t seed = o.seed + static_cast<uint64_t>(k);
        const Tint tint{k, seed};
        const World world = build(rich, tint, seed);
        const Image scene = world.over_backdrop(k == 0 ? day : dusk);
        std::printf("side seed %llu, %d codes: %zu tiles in three layers, %d colours, assembled vs whole: %ld pixels differ\n",
                    static_cast<unsigned long long>(seed), rich.codes, world.tiles, count_colors(scene), world.differ);
        save(o.out + "/side" + tag(seed) + ".png", scene);
        if (k > 0) continue;
        // the same tiles over another backdrop, and the layers by themselves
        save(o.out + "/side_cave" + tag(seed) + ".png", world.over_backdrop(cave));
        for (int l = 0; l < 3; ++l) save(o.out + "/side_" + names[l] + tag(seed) + ".png", world.layer[l]);
        // the tiles of the terrain, sorted by the grounds at their corners
        const TileMap& m = world.maps.terrain;
        std::vector<TileId> order;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) order.push_back(tile_id(m, i, j));
        const auto rank = [](const TileId& id) {
            uint64_t r = 0;
            for (int c = 0; c < 4; ++c) r = (r << 8) | id.ground[c];
            for (int c = 0; c < 4; ++c) r = (r << 4) | id.code[c];
            return (r << 4) | id.variant;
        };
        std::sort(order.begin(), order.end(), [&](const TileId& a, const TileId& b) { return rank(a) < rank(b); });
        order.erase(std::unique(order.begin(), order.end()), order.end());
        const int columns = 24, rows = (static_cast<int>(order.size()) + columns - 1) / columns;
        Image atlas = chequers(columns * (T + 1) + 1, rows * (T + 1) + 1, 4), tiles;
        tiles.resize(atlas.width, atlas.height);
        for (std::size_t n = 0; n < order.size(); ++n)
            blit(tiles, world.tiler[1]->tile(order[n]), 1 + static_cast<int>(n % columns) * (T + 1), 1 + static_cast<int>(n / columns) * (T + 1));
        over(atlas, tiles);
        save(o.out + "/side_tiles" + tag(seed) + ".png", atlas);
        // close-ups: the first place in the map where a ground of one layer
        // has another above or below it (for the wall: where the terrain
        // leaves it open to view)
        struct Spot {
            const char* what;
            int layer, ground, dj, other;  // `ground` at a corner, `other` at the corner dj rows from it
            bool wide;                     // and the same at the corner to its right
        };
        const Spot spots[] = {{"turf on soil", 1, 1, -1, 0, true},    {"rock in the open", 1, 3, -1, 0, true}, {"brick with its cornice", 1, 4, -1, 0, true},
                              {"an underside", 1, 1, 1, 0, false},    {"bedrock under deep soil", 1, 3, -1, 2, true},
                              {"a platform", 2, 1, -1, 0, true},      {"the wall in the background", 0, 1, 1, 1, false}};
        std::vector<SheetItem> closeups;
        const int cw = 104, ch = 72;
        for (const Spot& spot : spots) {
            const TileMap& sm = world.map(spot.layer);
            int found_i = -1, found_j = -1;
            for (int j = 1; j < sm.H && found_i < 0; ++j)
                for (int i = 2; i + 1 < sm.W && found_i < 0; ++i) {
                    if (sm.get(i, j) != spot.ground || sm.get(i, j + spot.dj) != spot.other) continue;
                    if (spot.wide && sm.get(i + 1, j) != spot.ground) continue;
                    if (spot.layer == 0 && (world.maps.terrain.get(i, j) != 0 || world.maps.terrain.get(i, j + spot.dj) != 0)) continue;
                    found_i = i, found_j = j;
                }
            if (found_i < 0) continue;
            const int x = std::clamp(found_i * T + T / 2 - cw / 2, 0, w - cw), y = std::clamp(found_j * T - ch / 2, 0, h - ch);
            closeups.push_back({crop(scene, x, y, cw, ch), {spot.what}, 0});
        }
        SheetOptions so;
        so.columns = 4;
        so.zoom = 4;
        save(o.out + "/side_closeups.png", make_sheet("Side view, close up (4 x zoom)", closeups, so));
        // the same scene as classic sets
        const World plain = build(classic, tint, seed);
        const Image plain_scene = plain.over_backdrop(day);
        std::printf("side seed %llu, 1 code: %zu tiles, assembled vs whole: %ld pixels differ\n", static_cast<unsigned long long>(seed), plain.tiles,
                    plain.differ);
        save(o.out + "/side_classic" + tag(seed) + ".png", plain_scene);
        compare.push_back({plain_scene, {"classic: 1 code, " + std::to_string(plain.tiles) + " tiles", "any two tiles of a set fit together"}, 0});
        compare.push_back({scene, {"rich: " + std::to_string(rich.codes) + " codes, " + std::to_string(world.tiles) + " tiles",
                                   "boulders, turf and the lie of the land run on across the tile grid"}, 0});
    }
    SheetOptions so;
    so.columns = 1;
    so.zoom = 2;
    save(o.out + "/side_compare.png", make_sheet("The same map from classic sets and with rich matching (32 px tiles)", compare, so));
    // Every solid ground over 8 x 8 tiles, classic and rich.
    std::vector<SheetItem> swatches;
    const int N = 8;
    for (int layer = 1; layer >= 0; --layer)
        for (std::size_t k = 1; k < stacks[layer].size(); ++k)
            for (const Staging* g : {&classic, &rich}) {
                Tiler tiler(stacks[layer], *g, Tint{0, o.seed}, o.seed);
                TileMap m(N, N, *g, o.seed);
                for (uint8_t& t : m.ground) t = static_cast<uint8_t>(k);
                const Image img = tiler.assemble(m);
                const std::string name = stacks[layer][k].material->name;
                if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
                swatches.push_back({img, {name + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
            }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/side_swatches.png", make_sheet("Every solid ground of the side view over 8 x 8 tiles: classic and rich", swatches, so));
}

// The first look prototype, kept as the baseline that later rounds are compared with.
void run_legacy(const Options& o) {
    static const int kShow[] = {kGrass, kDirt, kSand, kWater, kCobble, kPlanks, kSoil, kDeep, kRock, kBrick, kWood, kBgWall};
    const std::string& out = o.out;
    for (int seed = 1; seed <= 2; ++seed)
        for (int T : {16, 32}) {
            Ctx c;
            c.T = T;
            c.S = T / 16;
            c.band = 2 * c.S;
            c.seed = static_cast<uint64_t>(seed);
            c.biome = seed - 1;
            const Palette pal = make_palette(c);
            // every material as a 4 x 4-tile swatch with mixed variants
            double worst = 0;
            for (int m : kShow) {
                save(out + "/sw_" + mat_name(m) + "_s" + std::to_string(seed) + "_T" + std::to_string(T) + ".png",
                     swatch(c, pal, m, 4, -1, 0));
                for (int v = 0; v < kVariants; ++v) worst = std::max(worst, orphan_share(kFillFn[m](c, v, 0)));
            }
            std::printf("fills seed %d T %d: largest share of isolated pixels in a tile %.1f%%\n", seed, T, 100 * worst);
        }
    // raw corner sets (seed 1)
    {
        TileSet ts;
        ts.pal = make_palette(ts.c);
        ts.stack = top_stack();
        save(out + "/set_grass_dirt.png", corner_sheet(ts, 2, 3, 0));
        save(out + "/set_sand_water.png", corner_sheet(ts, 0, 1, 0));
        save(out + "/set_cobble_grass.png", corner_sheet(ts, 3, 4, 0));
        TileSet sd;
        sd.c.side = true;
        sd.pal = make_palette(sd.c);
        sd.stack = side_stack();
        save(out + "/set_soil_air.png", corner_sheet(sd, 0, 1, sd.pal.sky));
        save(out + "/set_brick_air.png", corner_sheet(sd, 0, 4, sd.pal.sky));
        TileSet pl;
        pl.c.side = true;
        pl.pal = make_palette(pl.c);
        pl.stack = plat_stack();
        save(out + "/set_platform.png", corner_sheet(pl, 0, 1, pl.pal.sky));
    }
    for (int seed = 1; seed <= 2; ++seed) {
        // top-down scene, assembled from tiles
        {
            TileSet ts;
            ts.c.seed = static_cast<uint64_t>(seed);
            ts.c.biome = seed - 1;
            ts.pal = make_palette(ts.c);
            ts.stack = top_stack();
            const Scene sc = top_scene(ts.c.seed);
            for (int frame = 0; frame < 2; ++frame) {
                const Image a = assemble(ts, sc, frame);
                const Image b = render_whole(ts, sc, frame);
                std::printf("top seed %d frame %d: %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", seed, frame,
                            ts.tiles.size(), count_colors(a), differing_pixels(a, b));
                save(out + "/top_s" + std::to_string(seed) + "_f" + std::to_string(frame) + ".png", a);
            }
        }
        // side-view scene: sky, background wall, terrain, platforms
        {
            Ctx c;
            c.seed = static_cast<uint64_t>(seed);
            c.biome = seed - 1;
            c.side = true;
            const Palette pal = make_palette(c);
            TileSet main, bg, plat;
            for (TileSet* t : {&main, &bg, &plat}) {
                t->c = c;
                t->pal = pal;
            }
            main.stack = side_stack();
            bg.stack = bg_stack();
            plat.stack = plat_stack();
            const SideScene sc = side_scene(c.seed);
            Image img;
            img.resize(sc.main.W * c.T, sc.main.H * c.T);
            for (int y = 0; y < img.height; ++y)
                for (int x = 0; x < img.width; ++x) img.set(x, y, pal.sky);
            long diff = 0;
            const Scene* maps[3] = {&sc.bg, &sc.main, &sc.plat};
            TileSet* sets[3] = {&bg, &main, &plat};
            for (int k = 0; k < 3; ++k) {
                const Image a = assemble(*sets[k], *maps[k], 0);
                diff += differing_pixels(a, render_whole(*sets[k], *maps[k], 0));
                over(img, a);
            }
            std::printf("side seed %d: %zu + %zu + %zu tiles, %d colours, assembled vs whole: %ld pixels differ\n", seed,
                        main.tiles.size(), bg.tiles.size(), plat.tiles.size(), count_colors(img), diff);
            save(out + "/side_s" + std::to_string(seed) + ".png", img);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    const Options o = parse(argc, argv);
    if (o.command == "top") run_top(o);
    else if (o.command == "side") run_side(o);
    else if (o.command == "more") run_more(o);
    else if (o.command == "lab") run_lab(o);
    else if (o.command == "hero") run_hero(o);
    else if (o.command == "legacy") run_legacy(o);
    else die("unknown command " + o.command);
    return 0;
}
