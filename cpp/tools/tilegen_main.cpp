// tilegen: connectable pixel-art tile sets.
//
//   tilegen legacy [--out DIR]    the first look prototype (16 px): scenes,
//                                 material swatches and raw corner sets
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "spritegen/png.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

struct Options {
    std::string command;
    std::string out = "tiles_out";
    uint64_t seed = 1;
};

void usage(FILE* f) {
    std::fprintf(f,
                 "usage: tilegen <command> [--out DIR] [--seed N]\n"
                 "commands:\n"
                 "  legacy   the first look prototype (16 px): scenes, swatches, corner sets\n");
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
    if (o.command == "legacy") run_legacy(o);
    else die("unknown command " + o.command);
    return 0;
}
