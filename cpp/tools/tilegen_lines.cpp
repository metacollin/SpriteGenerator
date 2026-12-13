// tilegen: lines across tiles: static sets of a line (`tilegen set --lines`)
// and the pictures to judge them by (`tilegen lines`).
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "spritegen/png.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles.hpp"
#include "tilegen.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace tilegen_tool {

namespace {

std::string kind_names() {
    std::string s;
    for (const LineKind& k : line_kinds()) s += (s.empty() ? "" : ", ") + std::string(k.name);
    return s;
}

std::string design_names(const LineKind& k) {
    std::string s;
    for (const char* d : k.designs) s += (s.empty() ? "" : ", ") + std::string(d);
    return s;
}

// The ground a kind of line is shown on: a stack, and the ground of it.
struct Under {
    const char* stack;
    uint8_t ground;
};
Under under(const std::string& kind) {
    if (kind == "railing") return {"works", 2};  // concrete
    if (kind == "pipe") return {"works", 2};     // concrete
    if (kind == "conduit") return {"station", 1};  // plating
    if (kind == "rails") return {"badlands", 1};  // dirt
    return {"top", 4};                            // grass
}

// A line of every shape but few: a run that turns, branches, crosses itself and ends.
const char* const kScene[] = {
    "...........",
    ".######.#..",
    ".#..#...#..",
    "####.####..",
    ".#..#..#...",
    ".#..####...",
};
const int kSceneW = 11, kSceneH = 6;

LineGrid scene_grid(const LineKind& kind, uint64_t seed) {
    LineGrid g(kSceneW, kSceneH);
    for (int j = 0; j < kSceneH; ++j)
        for (int i = 0; i < kSceneW; ++i) g.on[static_cast<std::size_t>(j) * kSceneW + i] = kScene[j][i] == '#';
    fit_fittings(g, kind, seed);
    return g;
}

// Small maps of a line, for the samples of a set: rings and runs at random, every tile with a neighbour.
struct LineSample {
    int x = 0, y = 0;
    LineGrid grid;
};

std::vector<LineSample> line_samples(LineDrawer& d, uint64_t seed) {
    const int W = 10, H = 6, gap = 8, T = d.tile_size();
    std::vector<LineSample> out;
    for (int n = 0; n < 3; ++n) {
        LineSample s;
        s.x = n * (W * T + gap);
        s.grid = LineGrid(W, H);
        FeatureRng r = FeatureRng(seed, salt("line_sample")).fork(static_cast<uint64_t>(n));
        const auto set = [&](int i, int j) {
            if (i >= 0 && j >= 0 && i < W && j < H) s.grid.on[static_cast<std::size_t>(j) * W + i] = 1;
        };
        // a ring, and runs across it and out of it
        const int x0 = r.below(3), y0 = r.below(2), x1 = x0 + 3 + r.below(4), y1 = y0 + 2 + r.below(3);
        for (int i = x0; i <= x1; ++i) set(i, y0), set(i, y1);
        for (int j = y0; j <= y1; ++j) set(x0, j), set(x1, j);
        for (int k = 0; k < 3; ++k) {
            const bool across = r.chance(0.5);
            const int at = across ? r.below(H) : r.below(W), from = across ? r.below(W / 2) : r.below(H / 2);
            const int len = 2 + r.below(across ? W / 2 + 1 : H / 2 + 1);
            for (int t = from; t < from + len; ++t) across ? set(t, at) : set(at, t);
        }
        // every tile of a line has a neighbour on it
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i)
                if (s.grid.at(i, j) && !s.grid.mask(i, j)) s.grid.on[static_cast<std::size_t>(j) * W + i] = 0;
        fit_fittings(s.grid, d.kind(), seed, static_cast<uint64_t>(n));
        out.push_back(std::move(s));
    }
    // and one tile of every fitting, and of every pattern, so that the samples show them all
    for (int v = 1; v <= d.fittings() && v < 10; ++v) {
        LineGrid& g = out[static_cast<std::size_t>(v % 3)].grid;
        for (std::size_t k = 0; k < g.on.size(); ++k) {
            const int i = static_cast<int>(k % static_cast<std::size_t>(g.W)), j = static_cast<int>(k / static_cast<std::size_t>(g.W));
            if (straight_mask(g.mask(i, j)) && g.variant[k] == 0) {
                g.variant[k] = static_cast<uint8_t>(v);
                break;
            }
        }
    }
    for (int p = 1; p < d.patterns() && p < 10; ++p) {
        LineGrid& g = out[static_cast<std::size_t>(p % 3)].grid;
        for (std::size_t k = g.on.size(); k-- > 0;) {
            const int i = static_cast<int>(k % static_cast<std::size_t>(g.W)), j = static_cast<int>(k / static_cast<std::size_t>(g.W));
            if (straight_mask(g.mask(i, j)) && g.variant[k] == 0) {
                g.pattern[k] = static_cast<uint8_t>(p);
                break;
            }
        }
    }
    return out;
}

std::string samples_json(const std::string& set_file, const std::vector<LineSample>& maps, const std::vector<std::pair<int, std::string>>& frames) {
    std::string s = "{\n  \"tilegen\": 1,\n  \"kind\": \"sample\",\n  \"set\": \"" + set_file + "\",\n";
    s += "  \"note\": \"Small maps of the line drawn whole by the generator. Put together from the set's sheet by the lookup of the set (the mask of a tile is "
         "its neighbours on the line), they come out the same, pixel for pixel.\",\n";
    s += "  \"frames\": [";
    for (std::size_t k = 0; k < frames.size(); ++k)
        s += std::string(k ? ", " : "") + "{\"frame\": " + std::to_string(frames[k].first) + ", \"image\": \"" + frames[k].second + "\"}";
    s += "],\n  \"maps\": [\n";
    for (std::size_t k = 0; k < maps.size(); ++k) {
        const LineGrid& g = maps[k].grid;
        std::string on = "[", variants = "[", patterns = "[";
        for (int j = 0; j < g.H; ++j) {
            on += std::string(j ? ", " : "") + "\"";
            variants += std::string(j ? ", " : "") + "\"";
            patterns += std::string(j ? ", " : "") + "\"";
            for (int i = 0; i < g.W; ++i) {
                const std::size_t at = static_cast<std::size_t>(j) * g.W + i;
                on += g.at(i, j) ? '#' : '.';
                variants += static_cast<char>('0' + g.variant[at]);
                patterns += static_cast<char>('0' + (at < g.pattern.size() ? g.pattern[at] : 0));
            }
            on += "\"";
            variants += "\"";
            patterns += "\"";
        }
        s += "    {\"x\": " + std::to_string(maps[k].x) + ", \"y\": " + std::to_string(maps[k].y) + ", \"width\": " + std::to_string(g.W) +
             ", \"height\": " + std::to_string(g.H) + ",\n     \"lines\": " + on + "],\n     \"variants\": " + variants + "],\n     \"patterns\": " + patterns + "]}" +
             (k + 1 < maps.size() ? ",\n" : "\n");
    }
    s += "  ]\n}\n";
    return s;
}

long differing(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long n = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) n += a.rgba[i] != b.rgba[i] || a.rgba[i + 1] != b.rgba[i + 1] || a.rgba[i + 2] != b.rgba[i + 2] || a.rgba[i + 3] != b.rgba[i + 3];
    return n;
}

}  // namespace

Image line_scene(const std::string& kind, int design, const Tint& tint, int weather, int tile, uint64_t seed, int frame, bool first_view) {
    const Under u = under(kind);
    MapSpec spec;
    spec.W = kSceneW;
    spec.H = kSceneH;
    spec.tile = tile;
    spec.seed = seed;
    spec.biome = biomes()[static_cast<std::size_t>(std::max(0, tint.biome))].name;
    spec.style = tint.style;
    spec.weather = weather;
    spec.details = 0;
    spec.layers = {{u.stack, std::vector<uint8_t>(static_cast<std::size_t>((kSceneW + 1) * (kSceneH + 1)), u.ground)}};
    Image img = render_map(spec, frame);
    LineLook look;
    look.kind = kind;
    look.design = design;
    look.tint = tint_of(spec);
    look.weather = weather;
    look.tile = tile;
    look.seed = seed;
    look.first_view = first_view;
    const LineDrawer d(look);
    over(img, d.draw(scene_grid(d.kind(), seed), frame));
    return img;
}

void run_line_set(const Options& o) {
    const LineKind* kind = find_line_kind(o.lines);
    if (!kind) die("no kind of line called " + o.lines + " (there are: " + kind_names() + ")");
    int design = 0;
    if (!o.design.empty()) {
        design = find_line_design(*kind, o.design);
        if (design < 0) die("a " + o.lines + " has no design " + o.design + " (there are: " + design_names(*kind) + ")");
    }
    if (o.pairs != "all" || o.variants != 1 || o.codes > 1 || o.span > 0) die("set --lines takes --design, --tile, --style, --biome, --weather, --seed and --name");
    const std::string biome = o.biome.empty() ? "temperate" : o.biome;
    LineLook look;
    look.kind = kind->name;
    look.design = design;
    look.tint = Tint{find_biome(biome), o.seed, o.style};
    look.weather = std::max(0, o.weather);
    look.tile = o.tile > 0 ? o.tile : 32;
    look.seed = o.seed;
    LineDrawer drawer(look);
    const LineSet set(drawer);
    const int T = set.tile_size();

    std::string base = std::string("lines_") + kind->name;
    if (design != 0) base += std::string("_") + kind->designs[static_cast<std::size_t>(design)];
    if (!o.biome.empty()) {
        std::string b = o.biome;
        std::replace(b.begin(), b.end(), ' ', '_');
        base += "_" + b;
    }
    if (T != 32) base += "_t" + std::to_string(T);
    if (o.style >= 0) base += o.style == 0 ? "_classic" : "_style" + std::to_string(o.style);
    if (!o.name.empty()) base = o.name;
    const std::string dir = o.out + "/";

    const Image sheet = set.sheet();
    SetInfo info;
    info.image = base + ".png";
    info.stack = kind->name;
    info.biome = biome;
    info.seed = o.seed;
    info.style = o.style;
    info.weather = look.weather;
    save(dir + base + ".png", sheet);
    save_text(dir + base + ".json", line_set_json(set, info));
    save_text(dir + base + ".tsx", line_set_tsx(set, sheet, info));
    std::printf("%s.png  %d x %d: the 16 shapes of a %s (%s), %d fittings and %d patterns of straight tiles, %d cells to a frame, %d frame%s\n", base.c_str(),
                sheet.width, sheet.height, kind->name, kind->designs[static_cast<std::size_t>(design)], drawer.fittings(), drawer.patterns() - 1, set.cells_per_frame(),
                set.frames(), set.frames() == 1 ? "" : "s");
    std::printf("%s.json  every tile with its mask, variant, pattern and cells; the style: %s\n", base.c_str(), style_name(style_of(look.tint)).c_str());
    std::printf("%s.tsx  for Tiled: the edge set \"%s\" to draw the line with, and the animations\n", base.c_str(), kind->name);

    // Small maps of the line, drawn whole, and what the sheet gives for them.
    std::vector<LineSample> maps = line_samples(drawer, o.seed);
    int w = 0, h = 0;
    for (const LineSample& s : maps) {
        w = std::max(w, s.x + s.grid.W * T);
        h = std::max(h, s.y + s.grid.H * T);
    }
    std::vector<std::pair<int, std::string>> frames;
    long differ = 0;
    for (const int frame : {0, 3}) {
        if (frame > 0 && set.frames() < 2) break;
        Image whole, parts;
        whole.resize(w, h);
        parts.resize(w, h);
        for (const LineSample& s : maps) {
            blit(whole, drawer.draw(s.grid, frame), s.x, s.y);
            for (int j = 0; j < s.grid.H; ++j)
                for (int i = 0; i < s.grid.W; ++i) {
                    const int cell = set.cell(s.grid.tile(i, j), frame);
                    if (s.grid.mask(i, j) && cell >= 0) blit(parts, crop(sheet, (cell % set.columns()) * T, (cell / set.columns()) * T, T, T), s.x + i * T, s.y + j * T);
                }
        }
        const std::string file = base + "_sample" + (frame ? "_f" + std::to_string(frame) : "") + ".png";
        save(dir + file, whole);
        frames.push_back({frame, file});
        differ += differing(whole, parts);
    }
    save_text(dir + base + "_sample.json", samples_json(base + ".json", maps, frames));
    std::printf("%s_sample.png, %s_sample.json  %zu small maps of the line drawn whole; put together from the sheet: %ld pixels differ\n", base.c_str(), base.c_str(),
                maps.size(), differ);
}

void run_lines(const Options& o) {
    const uint64_t seed = o.seed;
    const std::string dir = o.out + "/";
    SheetOptions so;
    so.zoom = 2;
    so.text_scale = 1;
    so.gap = 10;
    // Every kind and design: at the three sizes, in four worlds and two styles.
    struct World {
        const char* biome;
        int64_t style;
        int weather;
    };
    const World worlds[] = {{"temperate", 0, 0}, {"autumn", 0, 1}, {"frost", 5, 1}, {"twilight", 5, 2}};
    for (const LineKind& kind : line_kinds())
        for (std::size_t design = 0; design < kind.designs.size(); ++design) {
            std::vector<SheetItem> items;
            for (const int T : tile_sizes())
                for (const World& w : worlds) {
                    const Tint tint{find_biome(w.biome), seed, w.style};
                    const std::string style = w.style == 0 ? "classic" : "style " + std::to_string(w.style) + ": " + style_name(style_of(tint));
                    items.push_back({line_scene(kind.name, static_cast<int>(design), tint, w.weather, T, seed, 0),
                                     {std::to_string(T) + " px, " + w.biome + ", weather " + std::to_string(w.weather), style},
                                     T == 16 ? 4 : (T == 24 ? 3 : 2)});
                }
            so.columns = 4;
            const std::string name = std::string("lines_") + kind.name + "_" + kind.designs[design];
            save(dir + name + ".png", make_sheet(std::string(kind.name) + ", " + kind.designs[design] + ": " + kind.note, items, so));
            std::printf("%s.png  %zu pictures\n", name.c_str(), items.size());
        }
    // Every kind and design before and after the view of what stands, at 32 pixels: with the ground in full (a part as
    // many rows deep as it is pixels deep), then with tops at a half; and the poles, a line from west to east that turns
    // twice and one from north to south.
    {
        std::vector<SheetItem> items;
        const Tint tint{0, seed, 0};
        for (const LineKind& kind : line_kinds())
            for (std::size_t design = 0; design < kind.designs.size(); ++design)
                for (const bool first : {true, false})
                    items.push_back({line_scene(kind.name, static_cast<int>(design), tint, 1, 32, seed, 0, first),
                                     {std::string(kind.name) + ", " + kind.designs[design], first ? "before: the ground in full" : "after: tops at a half"}, 0});
        const auto poles = [&](int W, int H, const PoleLine& line, const std::string& what) {
            MapSpec spec;
            spec.W = W;
            spec.H = H;
            spec.tile = 32;
            spec.seed = seed;
            spec.style = 0;
            spec.details = 0;
            spec.layers = {{"top", std::vector<uint8_t>(static_cast<std::size_t>((W + 1) * (H + 1)), 4)}};
            const Image ground = render_map(spec);
            for (const bool first : {true, false}) {
                Image img = ground;
                over(img, draw_poles({line}, W, H, tint_of(spec), spec.seed, spec.weather, 32, first));
                items.push_back({img, {"poles, " + what, first ? "before: the ground in full" : "after: tops at a half"}, 0});
            }
        };
        poles(16, 12, PoleLine{{{1, 7}, {6, 8}, {11, 8}, {14, 11}}}, "from west to east");
        poles(8, 14, PoleLine{{{4, 6}, {4, 13}}}, "from north to south");
        so.columns = 4;
        so.zoom = 1;
        save(dir + "lines_views.png", make_sheet("Every line before and after the view of what stands, at 32 pixels: the ground in full, then tops at a half "
                                                 "(where a line runs is where it was; what stands along it keeps its height, its depth across shows half)",
                                                 items, so));
        so.zoom = 2;
        std::printf("lines_views.png  %zu pictures, before and after\n", items.size());
    }
    // The static sets at 32, 24 and 16 pixels: the 16 shapes, then the fittings.
    {
        std::vector<SheetItem> items;
        for (const LineKind& kind : line_kinds())
            for (std::size_t design = 0; design < kind.designs.size(); ++design)
                for (const int T : tile_sizes()) {
                    LineLook look;
                    look.kind = kind.name;
                    look.design = static_cast<int>(design);
                    look.tint = Tint{0, seed, 0};
                    look.tile = T;
                    look.seed = seed;
                    LineDrawer d(look);
                    const LineSet set(d);
                    Image sheet = set.sheet();
                    // over a light grey, frame 0 only
                    Image shown;
                    shown.resize(sheet.width, set.cells_per_frame() / 16 * T);
                    fill_rect(shown, 0, 0, shown.width, shown.height, 0xFF9AA0A0u);
                    over_at(shown, crop(sheet, 0, 0, shown.width, shown.height), 0, 0);
                    items.push_back({shown, {std::string(kind.name) + ", " + kind.designs[design] + ", " + std::to_string(T) + " px"}, T == 16 ? 4 : (T == 24 ? 3 : 2)});
                }
        so.columns = 3;
        save(dir + "lines_sets.png", make_sheet("The static sets of the lines: the 16 shapes (mask 0 to 15), then the fittings of straight tiles", items, so));
        std::printf("lines_sets.png  %zu sets\n", items.size());
    }
    // The conduits in motion, at the three sizes.
    for (const int T : tile_sizes()) {
        std::vector<Image> frames;
        for (int f = 0; f < kLineFrames; ++f) frames.push_back(upscale(line_scene("conduit", 0, Tint{0, seed, 0}, 0, T, seed, f), T == 16 ? 4 : (T == 24 ? 3 : 2)));
        save_animation(dir + "lines_conduit_t" + std::to_string(T), frames, kFrameMs / 10);
    }
    std::printf("lines_conduit_t32.png, ...t24, ...t16 (and .gif)  the conduit in motion, 8 frames\n");
    // Poles with wires at the three sizes: a line that turns twice, over grass (its last span runs to the south-east,
    // so no pole stands in front of another), in two worlds; a line from north to south, whose cross-arms face the
    // viewer and whose wires run up the screen; and one that turns a corner, from north to south and then east.
    {
        std::vector<SheetItem> items;
        const auto poles = [&](int T, const char* biome, int W, int H, const PoleLine& line, const std::string& what) {
            MapSpec spec;
            spec.W = W;
            spec.H = H;
            spec.tile = T;
            spec.seed = seed;
            spec.style = 0;
            spec.biome = biome;
            spec.details = 0;
            spec.layers = {{"top", std::vector<uint8_t>(static_cast<std::size_t>((W + 1) * (H + 1)), 4)}};
            spec.poles = {line};
            std::string error;
            if (!check_map(spec, error)) fail("the poles of the sheet: " + error);
            items.push_back({render_map(spec), {std::to_string(T) + " px, " + biome, what}, T == 16 ? 4 : (T == 24 ? 3 : 2)});
        };
        for (const int T : tile_sizes()) {
            for (const char* biome : {"temperate", "frost"}) poles(T, biome, 16, 12, PoleLine{{{1, 7}, {6, 8}, {11, 8}, {14, 11}}}, "turning twice");
            poles(T, "temperate", 8, 20, PoleLine{{{4, 8}, {4, 19}}}, "north to south");
            poles(T, "temperate", 16, 16, PoleLine{{{2, 8}, {2, 14}, {13, 14}}}, "a corner");
        }
        so.columns = 4;
        save(dir + "lines_poles.png",
             make_sheet("Poles with wires, drawn whole: a cross-arm, insulators, wires in a catenary, shadows on the ground; from north to south the cross-arms face you", items,
                        so));
        std::printf("lines_poles.png  %zu pictures\n", items.size());
    }
    // The sample maps with lines.
    for (const char* scene : {"village", "town", "works", "station", "mine"}) {
        MapSpec spec;
        if (!sample_map(scene, seed, spec)) continue;
        for (const int T : tile_sizes()) {
            spec.tile = T;
            const std::string name = std::string("lines_scene_") + scene + (T == 32 ? "" : "_t" + std::to_string(T));
            save(dir + name + ".png", render_map(spec, 0));
            std::printf("%s.png\n", name.c_str());
        }
    }
}

}  // namespace tilegen_tool
