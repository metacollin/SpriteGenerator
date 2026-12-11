// tilegen: connectable pixel-art tile sets.
//
//   tilegen top [--out DIR]       the top-down grounds at 32 px with rich
//                                 matching: a scene in two worlds, the same
//                                 scene as a classic set, the tiles it is
//                                 made of, and swatches to judge repetition
//   tilegen hero [--out DIR]      the hero materials in full colour (32 px)
//   tilegen lab [--out DIR]       the automata lab: every candidate rule at
//                                 tile scale, on labelled sheets
//   tilegen legacy [--out DIR]    the first look prototype (16 px): scenes,
//                                 material swatches and raw corner sets
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
                 "  top      the top-down grounds at 32 px with rich matching: scenes, tiles, swatches\n"
                 "  hero     the hero materials in full colour (32 px)\n"
                 "  lab      the automata lab: every candidate rule on labelled sheets\n"
                 "  legacy   the first look prototype (16 px): scenes, swatches, corner sets\n"
                 "options:\n"
                 "  --codes N   top: values a corner code can take (1 to 16; 1 gives classic sets)\n");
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

// Writes frames as an animated PNG (exact colours) and, when they have few
// enough colours, as a GIF.
void save_animation(const std::string& base, const std::vector<Image>& frames, int centiseconds) {
    std::vector<ApngFrame> apng;
    for (const Image& f : frames) apng.push_back({&f, static_cast<uint16_t>(centiseconds), 100});
    if (!write_file(base + ".png", encode_apng(apng))) die("cannot write " + base + ".png");
    const std::vector<uint8_t> gif = encode_gif(frames, std::vector<uint16_t>(frames.size(), static_cast<uint16_t>(centiseconds)));
    if (!gif.empty() && !write_file(base + ".gif", gif)) die("cannot write " + base + ".gif");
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
            const std::string name = stack[k].material->name;
            if (g == &rich) save(o.out + "/swatch_" + name + ".png", img);
            swatches.push_back({img, {name + (g == &rich ? ": rich" : ": classic"), std::to_string(tiler.tiles_made()) + " tiles, " + std::to_string(count_colors(img)) + " colours"}, 0});
        }
    so.columns = 4;
    so.zoom = 1;
    save(o.out + "/top_swatches.png", make_sheet("Every ground over 8 x 8 tiles: classic and rich", swatches, so));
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
    else if (o.command == "lab") run_lab(o);
    else if (o.command == "hero") run_hero(o);
    else if (o.command == "legacy") run_legacy(o);
    else die("unknown command " + o.command);
    return 0;
}
