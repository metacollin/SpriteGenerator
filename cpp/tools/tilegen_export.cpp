// tilegen: tile sets and baked maps as files, and the pictures of the README.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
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

// A name as part of the name of a file.
std::string file_name(std::string name) {
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

// A name as it is compared: small letters, and a space for _ and -.
std::string plain(std::string name) {
    for (char& ch : name) ch = (ch == '_' || ch == '-') ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return name;
}

std::string stack_names() {
    std::string s;
    for (const StackInfo& info : stacks()) s += (s.empty() ? "" : ", ") + std::string(info.name);
    return s;
}

std::string ground_names(const std::vector<Ground>& stack) {
    std::string s;
    for (std::size_t k = 0; k < stack.size(); ++k) s += (k ? ", " : "") + std::to_string(k) + " " + name_of(stack[k]);
    return s;
}

// A ground of the stack by its number or its name; -1 if there is none.
int ground_of(const std::string& text, const std::vector<Ground>& stack) {
    if (!text.empty() && std::all_of(text.begin(), text.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) {
        const int n = text.size() > 3 ? 999 : std::atoi(text.c_str());
        return n < static_cast<int>(stack.size()) ? n : -1;
    }
    for (std::size_t k = 0; k < stack.size(); ++k)
        if (plain(name_of(stack[k])) == plain(text)) return static_cast<int>(k);
    return -1;
}

// "grass/water,3/4" as pairs of grounds of the stack; "all" as none (which StaticSet takes for all).
std::vector<std::pair<int, int>> pairs_of(const std::string& text, const std::vector<Ground>& stack) {
    std::vector<std::pair<int, int>> out;
    if (plain(text) == "all") return out;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find(',', pos);
        if (end == std::string::npos) end = text.size();
        const std::string pair = text.substr(pos, end - pos);
        const std::size_t slash = pair.find('/');
        if (slash == std::string::npos) die("--pairs: '" + pair + "' is not a pair of grounds (write them as grass/water)");
        const int a = ground_of(pair.substr(0, slash), stack), b = ground_of(pair.substr(slash + 1), stack);
        if (a < 0 || b < 0) die("--pairs: '" + pair + "': the grounds of this stack are " + ground_names(stack));
        if (a == b) die("--pairs: '" + pair + "' names one ground twice");
        out.push_back({a, b});
        pos = end + 1;
    }
    return out;
}

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

long differing(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long n = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) n += a.rgba[i] != b.rgba[i] || a.rgba[i + 1] != b.rgba[i + 1] || a.rgba[i + 2] != b.rgba[i + 2] || a.rgba[i + 3] != b.rgba[i + 3];
    return n;
}

// ------------------------------------------------------------ static sets ----

// A small map of one pair of grounds, and where it lies on the picture of the samples.
struct SampleMap {
    int low = 0, high = 0;
    int x = 0, y = 0;
    TileMap map;
};

// One small map for every pair of the set: an island of the higher ground
// with a ragged shore. Of up to 64 such islands it is the first that shows
// all sixteen tiles of the pair.
std::vector<SampleMap> sample_maps(const StaticSet& set, const std::vector<Ground>& plain_stack, const Staging& g, uint64_t seed) {
    const int W = 10, H = 5, across = 3, gap = 8;
    std::vector<SampleMap> out;
    for (const SetBlock& b : set.blocks()) {
        if (b.variant != 0) continue;
        const int n = static_cast<int>(out.size());
        SampleMap s;
        s.low = b.low;
        s.high = b.high;
        s.x = (n % across) * (W * g.T + gap);
        s.y = (n / across) * (H * g.T + gap);
        s.map = TileMap(W, H, g, seed + static_cast<uint64_t>(n));
        std::vector<uint8_t> best;
        int best_shown = -1;
        for (int attempt = 0; attempt < 64 && best_shown < 16; ++attempt) {
            FeatureRng r = FeatureRng(seed, salt("set_sample")).fork(static_cast<uint64_t>(n) * 64 + static_cast<uint64_t>(attempt));
            std::vector<uint8_t> high(static_cast<std::size_t>((W + 1) * (H + 1)));
            for (int j = 0; j <= H; ++j)
                for (int i = 0; i <= W; ++i) {
                    const int dx = 2 * i - W, dy = 2 * j - H;         // from the middle, in half tiles
                    bool in = dx * dx * 49 + dy * dy * 196 < 2401;    // an ellipse 7 by 3.5 half tiles
                    if (r.below(7) == 0) in = !in;
                    high[static_cast<std::size_t>(j * (W + 1) + i)] = in;
                }
            unsigned seen = 0;
            for (int j = 0; j < H; ++j)
                for (int i = 0; i < W; ++i) {
                    const auto at = [&](int x, int y) { return static_cast<unsigned>(high[static_cast<std::size_t>(y * (W + 1) + x)]); };
                    seen |= 1u << (at(i + 1, j) + 2 * at(i + 1, j + 1) + 4 * at(i, j + 1) + 8 * at(i, j));
                }
            int shown = 0;
            for (int k = 0; k < 16; ++k) shown += (seen >> k) & 1;
            if (shown > best_shown) best_shown = shown, best = high;
        }
        for (std::size_t k = 0; k < best.size(); ++k) s.map.ground[k] = static_cast<uint8_t>(best[k] ? b.high : b.low);
        fit_codes(s.map, plain_stack, g);
        for (uint8_t& v : s.map.codes.variant) v = static_cast<uint8_t>(v % set.variants());
        out.push_back(std::move(s));
    }
    return out;
}

// The samples as a game puts them together: every tile from its cell of the sheet.
Image samples_from_sheet(const StaticSet& set, const Image& sheet, const std::vector<SampleMap>& maps, int frame, int w, int h) {
    const int T = set.tile_size();
    Image img;
    img.resize(w, h);
    for (const SampleMap& s : maps)
        for (int j = 0; j < s.map.H; ++j)
            for (int i = 0; i < s.map.W; ++i) {
                const int cell = set.cell(tile_id(s.map, i, j), frame);
                if (cell < 0) continue;
                blit(img, crop(sheet, (cell % set.columns()) * T, (cell / set.columns()) * T, T, T), s.x + i * T, s.y + j * T);
            }
    return img;
}

std::string samples_json(const std::string& set_file, const std::vector<SampleMap>& maps, const std::vector<std::pair<int, std::string>>& frames) {
    static const char kDigit[] = "0123456789abcdef";
    std::string s = "{\n  \"tilegen\": 1,\n  \"kind\": \"sample\",\n  \"set\": \"" + set_file + "\",\n";
    s += "  \"note\": \"Small maps drawn whole by the generator. Put together from the set's sheet by the lookup of the set, they come out the same, pixel for pixel.\",\n";
    s += "  \"frames\": [";
    for (std::size_t k = 0; k < frames.size(); ++k)
        s += std::string(k ? ", " : "") + "{\"frame\": " + std::to_string(frames[k].first) + ", \"image\": \"" + frames[k].second + "\"}";
    s += "],\n  \"maps\": [\n";
    for (std::size_t k = 0; k < maps.size(); ++k) {
        const SampleMap& m = maps[k];
        const auto rows = [&](const std::vector<uint8_t>& values, int per_row) {
            std::string out = "[";
            for (std::size_t at = 0; at < values.size(); ++at) {
                if (at % static_cast<std::size_t>(per_row) == 0) out += at ? "\", \"" : "\"";
                out += kDigit[values[at] & 15];
            }
            return out + "\"]";
        };
        s += "    {\"low\": " + std::to_string(m.low) + ", \"high\": " + std::to_string(m.high) + ", \"x\": " + std::to_string(m.x) + ", \"y\": " + std::to_string(m.y) +
             ", \"width\": " + std::to_string(m.map.W) + ", \"height\": " + std::to_string(m.map.H) + ",\n";
        s += "     \"grounds\": " + rows(m.map.ground, m.map.W + 1) + ",\n";
        s += "     \"codes\": " + rows(m.map.codes.code, m.map.W + 1) + ",\n";
        s += "     \"variants\": " + rows(m.map.codes.variant, m.map.W) + "}" + (k + 1 < maps.size() ? ",\n" : "\n");
    }
    s += "  ]\n}\n";
    return s;
}

}  // namespace

void run_set(const Options& o) {
    if (!o.lines.empty()) {
        if (!o.stack.empty()) die("set: a set is of a stack (--stack) or of a line (--lines), not both");
        run_line_set(o);
        return;
    }
    if (o.stack.empty()) die("set: say which stack with --stack (there are: " + stack_names() + "), or which line with --lines");
    const std::vector<Ground> plain_stack = stack_of(o.stack);
    if (plain_stack.empty()) die("no stack called " + o.stack + " (there are: " + stack_names() + ")");
    const int weather = std::max(0, o.weather);
    const std::vector<Ground> stack = weathered(plain_stack, weather);
    Staging g = staging_for(o.tile > 0 ? o.tile : 32);
    g.codes = o.codes > 0 ? o.codes : 1;
    const std::string biome = o.biome.empty() ? "temperate" : o.biome;
    const int T = g.T;
    const Tint tint = tool_tint(o, biome);
    Tiler tiler(stack, g, tint, o.seed);

    SetOptions so;
    so.pairs = pairs_of(o.pairs, stack);
    so.variants = o.variants;
    so.span = o.span > 0 ? o.span : g.codes * g.codes;
    StaticSet set(tiler, stack, so);
    // A sheet of 4096 pixels a side is what every graphics card takes: more units to a row while that helps.
    while (o.span == 0 && set.rows() * T > 4096 && 2 * set.columns() * T <= 4096) {
        so.span *= 2;
        set = StaticSet(tiler, stack, so);
    }
    const long tiles = 16L * set.units();
    const long width = static_cast<long>(set.columns()) * T, height = static_cast<long>(set.rows()) * T;
    if (set.units() == 0) fail("the set has no pairs of grounds");
    if (tiles > 16384 || width > 16384 || height > 16384)
        fail("this set would have " + std::to_string(tiles) + " tiles on a sheet of " + std::to_string(width) + " x " + std::to_string(height) +
             " pixels; I stop at 16384 tiles. Name fewer pairs (--pairs), or take fewer codes or variants. " +
             "Or bake the map (tilegen bake): that makes only the tiles a map needs.");

    std::string base = "set_" + o.stack;
    if (!o.biome.empty()) base += "_" + file_name(o.biome);
    if (g.codes > 1) base += "_c" + std::to_string(g.codes);
    if (g.T != 32) base += "_t" + std::to_string(g.T);
    base += style_suffix(o);
    if (o.freedom_given) {
        std::string f = write_freedom(o.freedom);
        std::replace(f.begin(), f.end(), ' ', '-');
        base += "_freedom" + f;
    }
    if (!o.name.empty()) base = o.name;
    const std::string dir = o.out + "/";

    const Image sheet = set.sheet();
    SetInfo info;
    info.image = base + ".png";
    info.stack = o.stack;
    info.biome = biome;
    info.seed = o.seed;
    info.style = tint.style;
    info.weather = weather;
    save(dir + base + ".png", sheet);
    save_text(dir + base + ".json", set_json(set, info));
    std::size_t pairs = 0;
    for (const SetBlock& b : set.blocks()) pairs += b.variant == 0;
    const auto s_if = [](long n) { return n == 1 ? "" : "s"; };
    std::printf("%s.png  %d x %d: %ld tiles in %d unit%s of 16 (%zu pair%s of grounds, %d variant%s, %d code%s; the loop has %d frame%s); %d unit%s to a row\n", base.c_str(),
                sheet.width, sheet.height, tiles, set.units(), s_if(set.units()), pairs, s_if(static_cast<long>(pairs)), set.variants(), s_if(set.variants()), set.codes(),
                s_if(set.codes()), set.frames(), s_if(set.frames()), set.span(), s_if(set.span()));
    std::printf("%s.json  the grounds, the blocks and the formula; the style: %s\n", base.c_str(), style_name(style_of(tint)).c_str());
    const std::string tsx = set_tsx(set, sheet, info);
    if (!tsx.empty()) {
        save_text(dir + base + ".tsx", tsx);
        std::printf("%s.tsx  for Tiled: the terrain set \"grounds\" and the animations\n", base.c_str());
    }

    // Small maps of every pair, drawn whole, and what the sheet gives for them.
    const std::vector<SampleMap> maps = sample_maps(set, plain_stack, g, o.seed);
    int w = 0, h = 0;
    for (const SampleMap& s : maps) {
        w = std::max(w, s.x + s.map.W * T);
        h = std::max(h, s.y + s.map.H * T);
    }
    std::vector<std::pair<int, std::string>> frames;
    long differ = 0;
    for (const int frame : {0, 3}) {
        if (frame > 0 && set.frames() < 2) break;
        Image whole;
        whole.resize(w, h);
        for (const SampleMap& s : maps) blit(whole, tiler.render(s.map, frame), s.x, s.y);
        const std::string file = base + "_sample" + (frame ? "_f" + std::to_string(frame) : "") + ".png";
        save(dir + file, whole);
        frames.push_back({frame, file});
        differ += differing(whole, samples_from_sheet(set, sheet, maps, frame, w, h));
    }
    save_text(dir + base + "_sample.json", samples_json(base + ".json", maps, frames));
    std::printf("%s_sample.png, %s_sample.json  %zu small map%s drawn whole; put together from the sheet: %ld pixels differ\n", base.c_str(), base.c_str(), maps.size(),
                s_if(static_cast<long>(maps.size())), differ);
    if (width > 4096 || height > 4096) std::printf("note: the sheet is larger than 4096 pixels a side, which old graphics cards do not take as one texture\n");
}

// ------------------------------------------------------------- baked maps ----

namespace {

// A picture of a side view over the sky of its biome.
Image sky_under(const Baked& b, const Image& picture) {
    const Biome& biome = biome_of(b.tint);
    Image sky = backdrop(b.W * b.T, b.H * b.T, biome.sky_high, biome.sky_low, 7);
    over(sky, picture);
    return sky;
}

// Writes all files of a baked map; returns what it wrote, for the report.
std::vector<std::string> write_baked(const Baked& b, const std::string& dir, const std::string& base) {
    std::vector<std::string> files;
    const auto text = [&](const std::string& file, const std::string& content) {
        save_text(dir + file, content);
        files.push_back(file);
    };
    const auto picture = [&](const std::string& file, const Image& img) {
        save(dir + file, img);
        files.push_back(file);
    };
    text(base + ".json", baked_json(b, base));
    for (std::size_t l = 0; l < b.layers.size(); ++l) {
        picture(base + "_" + b.layers[l].name + ".png", b.layers[l].sheet);
        text(base + "_" + b.layers[l].name + ".tsx", baked_tsx(b, l, base));
    }
    if (b.things_after >= 0) {
        picture(base + "_things.png", b.things);
        picture(base + "_things_layer.png", b.things_layer());
    }
    text(base + ".tmx", baked_tmx(b, base));
    picture(base + "_map.png", b.picture(0));
    return files;
}

}  // namespace

void run_bake(const Options& o) {
    if (o.scene.empty() == o.map.empty()) die("bake: give a sample map with --scene NAME, or a map of your own with --map FILE");
    MapSpec spec;
    std::string base;
    if (!o.scene.empty()) {
        if (!sample_map(o.scene, o.seed, spec)) {
            std::string known;
            for (const std::string& name : sample_names()) known += (known.empty() ? "" : ", ") + name;
            die("no scene called " + o.scene + " (there are: " + known + ")");
        }
        base = o.scene;
    } else {
        std::string error;
        if (!read_map(read_text(o.map), spec, error, &o.records)) fail(o.map + ": " + error);
        if (o.seed_given) set_map_seed(spec, o.seed);
        const std::size_t slash = o.map.find_last_of("/\\");
        base = slash == std::string::npos ? o.map : o.map.substr(slash + 1);
        if (base.find('.') != std::string::npos && base.find('.') > 0) base = base.substr(0, base.find_last_of('.'));
    }
    if (!o.architecture.empty()) {
        // the map in another architecture (see architecture.hpp): a sample is laid out for it
        std::string why;
        if (!(o.scene.empty() ? set_architecture(spec, o.architecture, &o.records, why) : sample_map_in(o.scene, o.seed, o.architecture, &o.records, spec, why)))
            fail("--architecture: " + why);
        base += "_" + file_name(o.architecture);
    }
    if (!o.biome.empty()) {
        spec.biome = o.biome;
        base += "_" + file_name(o.biome);
    }
    if (!o.mix.empty()) {
        spec.mix = o.mix;
        spec.style = -1;
    }
    if (o.weather >= 0) spec.weather = o.weather;
    if (o.codes > 0) spec.codes = o.codes;
    if (o.details >= 0) spec.details = o.details;
    if (o.tile > 0) spec.tile = o.tile;
    if (spec.tile != 32) base += "_t" + std::to_string(spec.tile);
    if (o.style >= 0) {
        spec.style = o.style;
        spec.mix = StyleMix{};
    }
    base += style_suffix(o);
    if (o.freedom_given) {
        spec.freedom = o.freedom;
        std::string f = write_freedom(o.freedom);
        std::replace(f.begin(), f.end(), ' ', '-');
        base += "_freedom" + f;
    }
    if (!o.craft.empty()) {
        // (the craft of its things: see craft.hpp; `plain` leaves a scene as it is)
        std::string why;
        if (!use_craft(spec, o.scene, o.craft, &o.records, why)) fail(why);
        if (!spec.craft.empty()) base += "_" + file_name(spec.craft);
    }
    if (!o.name.empty()) base = o.name;
    std::string error;
    // (what the options name of the files' records goes with the map)
    if (!carry_records(spec, o.records, error)) fail(error);
    if (!check_map(spec, error)) fail(error);

    const Baked b = bake(spec);
    const std::string dir = o.out + "/";
    std::vector<std::string> files = write_baked(b, dir, base);
    const Tint tint = tint_of(spec);
    std::printf("%s: %d x %d tiles of %d pixels, %s, biome %s, seed %llu, style %s, %sweather %d, %d codes; ", base.c_str(), b.W, b.H, b.T,
                b.view == View::top ? "top-down" : "side view", b.biome.c_str(), static_cast<unsigned long long>(b.seed),
                tint.style < -1 ? style_name(style_of(tint)).c_str() : (std::to_string(style_number(tint)) + " (" + style_name(style_of(tint)) + ")").c_str(),
                b.freedom.none() ? "" : ("freedom " + write_freedom(b.freedom) + " (" + biome_of(tint).name + "), ").c_str(), b.weather, b.codes);
    if (b.frames > 1) std::printf("a loop of %d frames\n", b.frames);
    else std::printf("nothing moves\n");
    if (b.architecture != "classic") std::printf("  architecture %s\n", architecture_record(b.architecture_number).name.c_str());
    for (const BakedLayer& layer : b.layers) {
        std::size_t cells = 0, moving = 0;
        for (const BakedTile& tile : layer.tiles) {
            cells += tile.cells.size();
            moving += tile.cells.size() > 1;
        }
        std::printf("  layer %s: %zu different tiles (%zu of them move) in %zu cells on %s_%s.png, %d x %d", layer.name.c_str(), layer.tiles.size(), moving, cells, base.c_str(),
                    layer.name.c_str(), layer.sheet.width, layer.sheet.height);
        const long empty = std::count(layer.index.begin(), layer.index.end(), -1);
        if (empty > 0) std::printf("; %ld of %zu places are empty", empty, layer.index.size());
        std::printf("\n");
    }
    if (b.things_after >= 0)
        std::printf("  things: %zu placed, %zu different ones on %s_things.png, %d x %d; drawn after layer %s\n", b.placed.size(), b.thing.size(), base.c_str(), b.things.width,
                    b.things.height, b.layers[static_cast<std::size_t>(b.things_after)].name.c_str());
    else std::printf("  things: none\n");
    if (b.view == View::side) {
        save(dir + base + "_sky.png", sky_under(b, b.picture(0)));
        files.push_back(base + "_sky.png");
    }
    if (b.frames > 1) {
        // the loop as an animated PNG: every frame as a game draws it
        std::vector<Image> frames;
        for (int f = 0; f < b.frames; ++f) frames.push_back(b.picture(f));
        std::vector<ApngFrame> apng;
        for (const Image& f : frames) apng.push_back({&f, static_cast<uint16_t>(kFrameMs), 1000});
        if (!write_file(dir + base + "_anim.png", encode_apng(apng))) fail("cannot write " + dir + base + "_anim.png");
        files.push_back(base + "_anim.png");
    }
    if (!o.scene.empty()) {
        save_text(dir + base + ".txt", write_map(spec));
        files.push_back(base + ".txt");
    }
    std::string list;
    for (const std::string& f : files) list += (list.empty() ? "" : ", ") + f;
    std::printf("  files: %s\n", list.c_str());
}

// ---------------------------------------------------------------- gallery ----

namespace {

// The small map of the README: a pond with a sandy shore, a path of dirt and
// a corner of cobbles on grass.
const char* const kPond =
    "# A pond with a sandy shore, a path and a corner of cobbles, on grass.\n"
    "view top\n"
    "biome temperate\n"
    "seed 3\n"
    "weather 1\n"
    "layer top\n"
    "44444444444\n"
    "44422224444\n"
    "44221122444\n"
    "42211112244\n"
    "42211112234\n"
    "44222222334\n"
    "44443333355\n"
    "44443344555\n";

// A sample map in a biome. The pictures of the README show the classic style,
// so that what they show of other things stays put; styles.png shows the
// styles.
MapSpec sample(const char* name, uint64_t seed, const char* biome, int64_t style = 0) {
    MapSpec spec;
    if (!sample_map(name, seed, spec)) fail(std::string("no sample map called ") + name);
    spec.biome = biome;
    spec.style = style;
    return spec;
}

}  // namespace

void run_gallery(const Options& o) {
    const std::string dir = o.out + "/";
    const uint64_t seed = o.seed;
    const auto report = [&](const char* file, const Image& img, const char* what) {
        save(dir + file, img);
        std::printf("%-22s %4d x %-4d %s\n", file, img.width, img.height, what);
    };
    // Pictures for a page that is some 830 pixels wide: all at their own size, small text.
    SheetOptions page;
    page.zoom = 1;
    page.gap = 8;
    page.text_scale = 1;
    // Whole scenes.
    const Baked coast = bake(sample("coast", seed, "temperate"));
    report("coast.png", coast.picture(0), "the coast, baked: tiles and things");
    report("village_autumn.png", bake(sample("village", seed, "autumn")).picture(0), "the village in autumn");
    report("badlands_ashlands.png", bake(sample("badlands", seed, "ashlands")).picture(0), "the badlands in the ashlands");
    {
        const Baked side = bake(sample("side", seed, "twilight"));
        report("side_twilight.png", sky_under(side, side.picture(0)), "the side view at twilight, over its sky");
    }
    // Things with height: woods, a hedge maze, a cave.
    report("woods.png", bake(sample("woods", seed, "temperate")).picture(0), "woods: the floor of a forest with trees thick on it, a glade");
    report("maze_autumn.png", bake(sample("maze", seed, "autumn")).picture(0), "a hedge maze in autumn");
    {
        const Baked cave = bake(sample("cave", seed, "temperate"));
        report("cave.png", sky_under(cave, cave.picture(0)), "a cave in side view, over its sky");
    }
    // Built grounds, and winter: a walled town, a frozen pond.
    report("town.png", render_map(sample("town", seed, "temperate")), "a town at the scale of its houses: houses designed whole from their footprints, cobbled streets, a square, a canal");
    report("town_dusk.png", render_map(sample("town", seed, "twilight")), "the town at dusk: lit windows, in dormers too");
    report("walled.png", render_map(sample("walled", seed, "temperate")), "a walled town: a rampart with towers and a gatehouse, a moat, houses in the court");
    // Houses of every plan, each on its patch of grass by a street: a block, an ell, a tee, a you, a tower, with more parts;
    // some on the first seed that gives them a detail wanted (dormers, a gutter), so that the sheet shows them.
    {
        const struct {
            int w, h, plan, adds, shape;
            const char* want;
        } kShow[] = {{6, 7, 0, 2, 0, "dormer"}, {7, 8, 1, 2, -1, ""}, {7, 8, 2, 1, -1, ""}, {8, 8, 3, 1, 0, "dormer"}, {7, 7, 4, 1, -1, "gutter"}, {7, 8, 1, 3, -1, ""}};
        static const char* const kPlan[5] = {"a block", "an ell", "a tee", "a you", "a tower"};
        std::vector<SheetItem> items;
        int k = 0;
        for (const auto& show : kShow) {
            MapSpec spec;
            spec.W = show.w + 2;
            spec.H = show.h + 3;
            spec.seed = seed;
            spec.biome = "temperate";
            spec.style = 0;
            spec.weather = 1;
            spec.details = 0;
            spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>((spec.W + 1) * (spec.H + 1)), 2)}};
            for (int j = show.h + 1; j <= spec.H; ++j)
                for (int i = 0; i <= spec.W; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * (spec.W + 1) + i)] = 3;
            Building house;
            house.x = 1, house.y = 1, house.w = show.w, house.h = show.h;
            house.plan = show.plan, house.adds = show.adds, house.shape = show.shape, house.smoke = k % 2;
            for (uint64_t tries = 0; tries < 200; ++tries) {
                house.seed = seed * 911 + static_cast<uint64_t>(k) + 1 + tries * 1000;
                if (std::string(show.want).empty()) break;
                bool has = false;
                for (const HouseDetail& d : house_details(house, seed)) has = has || d.name == show.want;
                if (has) break;
            }
            spec.buildings = {house};
            std::string parts;
            for (const std::string& p : building_parts(house, seed)) parts += (parts.empty() ? "" : ", ") + p;
            items.push_back({render_map(spec), {kPlan[show.plan], parts}, 0});
            ++k;
        }
        page.columns = 3;
        report("houses.png", make_sheet("Houses: volumes on a plan grown from a seed, fronts set with depth, roofs with caps, lead, dormers and gutters", items, page),
               "houses of every plan: wings, a tower, a wing behind, annexes, porches, turrets; sills, heads, hoods, dormers, gutters");
    }
    // The same piece of the walled town at the three sizes of tile, each at its own size.
    {
        std::vector<Image> shots;
        for (const int T : tile_sizes()) {
            MapSpec spec = sample("walled", seed, "temperate");
            spec.tile = T;
            shots.push_back(crop(render_map(spec), 4 * T, 7 * T, 16 * T, 12 * T));
        }
        const int gap = 12;
        Image all;
        all.resize(shots[0].width + shots[1].width + shots[2].width + 2 * gap, shots[2].height);
        int x = 0;
        for (const Image& shot : shots) {
            blit(all, shot, x, all.height - shot.height);
            x += shot.width + gap;
        }
        report("sizes.png", all, "a piece of the walled town at 16, 24 and 32 pixels to a tile, each at its own size");
    }
    // Architectures as records: one street in every built-in architecture, a piece of the town in twelve that seeds
    // make, and two records of one's own as text (see tilegen_architecture.cpp).
    architecture_gallery(o);
    report("winter.png", bake(sample("winter", seed, "pine coast")).picture(0), "winter on the pine coast: a frozen pond, snow, pines under snow");
    // The machine age: works, and a station in motion.
    report("works.png", render_map(sample("works", seed, "temperate")),
           "works: halls of brick and iron with stacks; in the yard a boiler, a tank, an engine and machines fed by copper pipes; a canal with a quay");
    {
        // the foot of the lower row of modules, its deck, and the yard below it: a rack, a coil, the deck from north to
        // south, a machine of the station, and their conduits
        const MapSpec station = sample("station", seed, "temperate");
        std::vector<Image> frames;
        for (int f = 0; f < kSmokeFrames; ++f) frames.push_back(crop(render_map(station, f), 2 * 32, 15 * 32, 16 * 32, 10 * 32));
        std::vector<ApngFrame> apng;
        for (const Image& f : frames) apng.push_back({&f, static_cast<uint16_t>(kFrameMs), 1000});
        if (!write_file(dir + "station.png", encode_apng(apng))) fail("cannot write " + dir + "station.png");
        std::printf("%-22s %4d x %-4d %s\n", "station.png", frames[0].width, frames[0].height, "a piece of the station and its yard, in motion (animated PNG)");
    }
    // The water in motion: a piece of the coast, all frames of the loop.
    {
        std::vector<Image> frames;
        for (int f = 0; f < coast.frames; ++f) frames.push_back(crop(coast.picture(f), 0, 4 * 32, 9 * 32, 6 * 32));
        std::vector<ApngFrame> apng;
        for (const Image& f : frames) apng.push_back({&f, static_cast<uint16_t>(kFrameMs), 1000});
        if (!write_file(dir + "coast_water.png", encode_apng(apng))) fail("cannot write " + dir + "coast_water.png");
        std::printf("%-22s %4d x %-4d %s\n", "coast_water.png", frames[0].width, frames[0].height, "a piece of the coast in motion (animated PNG)");
    }
    // Lines: every kind, a small map of each on its ground at 32 pixels, and poles with wires at 24.
    {
        std::vector<SheetItem> items;
        const struct {
            const char* kind;
            int design;
            const char* caption;
        } kLines[] = {{"fence", 0, "fence: rails"},   {"fence", 1, "fence: pickets"}, {"railing", 0, "railing: iron"},
                      {"wall", 0, "wall: dry stone"}, {"pipe", 1, "pipe: copper"},    {"conduit", 0, "conduit: cyan"},
                      {"rails", 0, "rails: a mine"},  {"rails", 1, "rails: ballast"}};
        for (const auto& l : kLines)
            items.push_back({crop(line_scene(l.kind, l.design, Tint{0, seed, 0}, 1, 32, seed), 0, 16, 8 * 32, 5 * 32), {l.caption}, 0});
        MapSpec poles;
        poles.W = 10;
        poles.H = 9;
        poles.tile = 24;
        poles.seed = seed;
        poles.style = 0;
        poles.details = 0;
        poles.layers = {{"top", std::vector<uint8_t>(static_cast<std::size_t>(11 * 10), 4)}};
        poles.poles = {PoleLine{{{1, 7}, {5, 8}, {9, 8}}}};
        items.push_back({crop(render_map(poles), 0, 0, 10 * 24, 9 * 24), {"poles with wires (24 px)"}, 0});
        page.columns = 3;
        report("lines.png", make_sheet("Lines across tiles", items, page), "every kind of line on its ground, and poles with wires");
    }
    // Objects: every kind in a row on the concrete of a yard, at 32 pixels by day and at dusk with the lamps lit, at 16
    // by day, and at 24 in frost and in autumn in another style; then the plant of a works (a boiler, a tank, an engine
    // and generated machines) in the same worlds; each drawn at its own size.
    {
        const auto object = [](const char* kind, int x, int y, int w, int h, std::initializer_list<std::pair<const char*, const char*>> choices, uint64_t seed = 0) {
            Building b;
            b.kind = kind;
            b.x = x, b.y = y, b.w = w, b.h = h;
            b.seed = seed;
            for (const auto& [key, value] : choices)
                for (const BuildingChoice& c : object_choices(kind))
                    if (std::string(c.key) == key)
                        for (std::size_t v = 0; v < c.values.size(); ++v)
                            if (std::string(c.values[v]) == value) *object_choice(b, key) = static_cast<int>(v);
            return b;
        };
        MapSpec everyday;
        everyday.W = 25;
        everyday.H = 5;
        everyday.seed = seed;
        everyday.style = 0;
        everyday.weather = 1;
        everyday.details = 0;
        everyday.layers = {{"works", std::vector<uint8_t>(static_cast<std::size_t>(26 * 6), 2)}};
        everyday.objects = {object("crate", 1, 3, 1, 1, {{"make", "boards"}, {"stack", "1"}}),
                            object("crate", 3, 3, 1, 1, {{"make", "iron"}, {"stack", "2"}}),
                            object("crate", 5, 3, 1, 1, {{"make", "boards"}, {"stack", "3"}}),
                            object("barrel", 7, 3, 1, 1, {{"make", "staves"}, {"count", "2"}}),
                            object("barrel", 9, 3, 1, 1, {{"make", "drum"}, {"count", "1"}, {"paint", "red"}}),
                            object("lamp", 11, 3, 1, 1, {{"make", "lantern"}}),
                            object("lamp", 13, 3, 1, 1, {{"make", "electric"}}),
                            object("sign", 15, 3, 1, 1, {{"shows", "arrow"}, {"points", "east"}, {"paint", "green"}}),
                            object("sign", 17, 3, 2, 1, {{"shows", "bars"}, {"paint", "blue"}}),
                            object("goods", 20, 3, 3, 1, {{"high", "3"}})};
        // the plant: a boiler, a tank, an engine, and machines of five seeds and sizes, a pipe coming up into the boiler
        MapSpec plant = everyday;
        plant.W = 30;
        plant.H = 7;
        plant.layers = {{"works", std::vector<uint8_t>(static_cast<std::size_t>(31 * 8), 2)}};
        plant.objects = {object("boiler", 1, 5, 4, 1, {{"make", "riveted"}, {"stack", "iron"}, {"fire", "west"}, {"size", "large"}}, seed * 101 + 1),
                         object("tank", 6, 4, 3, 2, {{"high", "4"}, {"roof", "cone"}, {"paint", "green"}}, seed * 101 + 2),
                         object("engine", 10, 5, 3, 1, {{"bed", "stone"}, {"wheel", "east"}, {"paint", "red"}}, seed * 101 + 3),
                         object("machine", 14, 5, 2, 1, {{"body", "box"}}, seed * 101 + 4),
                         object("machine", 17, 5, 3, 1, {{"body", "upright"}}, seed * 101 + 5),
                         object("machine", 21, 4, 3, 2, {{"body", "lying"}}, seed * 101 + 6),
                         object("machine", 25, 5, 1, 1, {}, seed * 101 + 7),
                         object("machine", 27, 5, 2, 1, {}, seed * 101 + 8)};
        MapLines pipe;
        pipe.kind = "pipe";
        pipe.design = 1;
        pipe.on.assign(static_cast<std::size_t>(plant.W * plant.H), 0);
        for (int i = 1; i <= 11; ++i) pipe.on[static_cast<std::size_t>(6 * plant.W + i)] = 1;  // along the front, up into the engine's middle
        pipe.on[static_cast<std::size_t>(6 * plant.W + 11)] = 0;
        plant.lines = {pipe};
        // the station: consoles, racks, an antenna of each make, coils and machines of the station, a conduit along their
        // fronts with a branch up into each that takes one
        MapSpec station = everyday;
        station.W = 31;
        station.H = 8;
        station.layers = {{"station", std::vector<uint8_t>(static_cast<std::size_t>(32 * 9), 1)}};
        station.objects = {object("console", 1, 5, 2, 1, {{"screens", "row"}, {"shows", "grid"}, {"light", "cyan"}, {"size", "small"}}, seed * 103 + 1),
                           object("console", 4, 5, 3, 1, {{"screens", "wide"}, {"shows", "text"}, {"light", "amber"}, {"make", "dark"}, {"size", "large"}}, seed * 103 + 2),
                           object("rack", 8, 5, 4, 1, {{"rule", "30"}, {"light", "lime"}}, seed * 103 + 3),
                           object("antenna", 13, 5, 2, 1, {{"make", "mast"}, {"paint", "bands"}}, seed * 103 + 4),
                           object("coil", 16, 5, 2, 1, {{"arcs", "cyan"}}, seed * 103 + 5),
                           object("machine", 20, 5, 2, 1, {{"make", "station"}, {"body", "box"}, {"paint", "blue"}}, seed * 103 + 6),
                           object("machine", 23, 5, 3, 1, {{"make", "station"}, {"body", "lying"}, {"paint", "green"}}, seed * 103 + 7),
                           object("antenna", 27, 5, 1, 1, {{"make", "array"}, {"light", "amber"}}, seed * 103 + 8),
                           object("rack", 29, 5, 1, 1, {{"rule", "110"}, {"light", "cyan"}, {"make", "dark"}}, seed * 103 + 9)};
        MapLines conduit;
        conduit.kind = "conduit";
        conduit.on.assign(static_cast<std::size_t>(station.W * station.H), 0);
        for (int i = 1; i <= 29; ++i) conduit.on[static_cast<std::size_t>(7 * station.W + i)] = 1;  // a main along the yard
        for (const int i : {1, 5, 9, 16, 20, 24, 29}) conduit.on[static_cast<std::size_t>(6 * station.W + i)] = 1;  // a branch up into each that takes one
        station.lines = {conduit};
        std::vector<SheetItem> items;
        const auto panel = [&](MapSpec& spec, int T, const char* biome, int style, const std::string& caption) {
            spec.tile = T;
            spec.biome = biome;
            spec.style = style;
            std::string error;
            if (!check_map(spec, error)) fail("objects.png: " + error);
            items.push_back({render_map(spec), {caption}, 0});
        };
        panel(everyday, 32, "temperate", 0, "by day, 32 pixels to a tile");
        panel(everyday, 32, "twilight", 0, "at dusk, 32 pixels: the lamps lit");
        panel(plant, 32, "temperate", 0, "a boiler, a tank, an engine and generated machines, by day, 32 pixels");
        panel(plant, 32, "twilight", 0, "at dusk: the door of the fire glows; the boiler lets off steam and the engine turns in a loop of eight frames");
        panel(station, 32, "temperate", 0, "a station: consoles, racks, antennas, a coil and machines, fed by a conduit, by day, 32 pixels");
        panel(station, 32, "twilight", 0, "at dusk: screens, keys, lights and cores glow; lights run, the beacon blinks, arcs leap in a loop");
        panel(everyday, 16, "temperate", 0, "by day, 16 pixels");
        panel(plant, 16, "temperate", 0, "the plant at 16 pixels");
        panel(station, 16, "temperate", 0, "the station at 16 pixels");
        panel(plant, 24, "frost", 0, "the plant in frost, 24 pixels");
        page.columns = 1;
        report("objects.png", make_sheet("Objects: everyday ones, the plant of works, the plant of a station", items, page),
               "every kind of object, at 32 pixels by day and at dusk, at 16, in frost");
    }
    // Every biome: the same piece of the coast.
    {
        std::vector<SheetItem> items;
        for (const Biome& biome : builtin_biomes()) {
            const Baked b = std::string(biome.name) == "temperate" ? coast : bake(sample("coast", seed, biome.name));
            items.push_back({crop(b.picture(0), 6 * 32, 4 * 32, 8 * 32, 5 * 32), {biome.name}, 0});
        }
        page.columns = 3;
        report("biomes.png", make_sheet("One map in the nine biomes", items, page), "a piece of the coast in every biome");
    }
    // One map in the classic style and in the styles of eight seeds: its layout stays, its look changes.
    {
        std::vector<SheetItem> items;
        for (int64_t style = 0; style <= 8; ++style) {
            const MapSpec spec = sample("village", seed, "temperate", style);
            const std::string name = style == 0 ? "classic" : "style " + std::to_string(style) + ": " + style_name(style_of(tint_of(spec)));
            items.push_back({crop(render_map(spec), 3 * 32, 3 * 32, 8 * 32, 6 * 32), {name}, 0});
        }
        page.columns = 3;
        report("styles.png", make_sheet("One map in the classic style and in the styles of eight seeds", items, page), "a piece of the village in nine styles");
    }
    // Classic and rich matching: the same map and tiles of the same grounds.
    {
        MapSpec spec = sample("coast", seed, "temperate");
        spec.details = 0;
        spec.codes = 1;
        const Image classic = bake(spec).picture(0);
        spec.codes = 0;
        const Image rich = bake(spec).picture(0);
        std::vector<SheetItem> items;
        items.push_back({crop(classic, 0, 2 * 32, 11 * 32, 8 * 32), {"classic: 16 tiles for two grounds;", "every border crosses the edge of a tile in its middle"}, 0});
        items.push_back({crop(rich, 0, 2 * 32, 11 * 32, 8 * 32), {"rich: every corner has a code (one of four here);", "the codes say where a border crosses the edges"}, 0});
        page.columns = 2;
        report("matching.png", make_sheet("One map, classic and with rich matching", items, page), "classic and rich matching side by side");
    }
    // A classic set: four pairs of the top-down grounds.
    {
        const std::vector<Ground> stack = top_grounds();
        Staging g;
        g.codes = 1;
        Tiler tiler(stack, g, Tint{0, seed, 0}, seed);
        SetOptions so;
        so.pairs = {{2, 4}, {3, 4}, {4, 5}, {5, 6}};  // sand, dirt, grass, cobble, planks
        const StaticSet set(tiler, stack, so);
        report("classic_set.png", set.sheet(), "a classic set: sand/grass, dirt/grass, grass/cobble, cobble/planks");
    }
    // A baked map and what it is made of: the map and its things on the left, the sheet of its tiles on the right.
    {
        MapSpec spec;
        std::string error;
        if (!read_map(kPond, spec, error)) fail("the pond: " + error);
        if (o.seed_given) spec.seed = seed;
        spec.style = 0;
        const Baked b = bake(spec);
        const Image map = b.picture(0);
        const Image& sheet = b.layers[0].sheet;
        std::size_t cells = 0, moving = 0;
        for (const BakedTile& tile : b.layers[0].tiles) {
            cells += tile.cells.size();
            moving += tile.cells.size() > 1;
        }
        const int gap = page.gap, line = 9, title = 18 + gap;
        const int left = std::max(map.width, b.things.width), top = gap + title;
        Image board;
        board.resize(gap + left + gap + sheet.width + gap, top + std::max(map.height + 4 + line + gap + b.things.height + 4 + 2 * line, sheet.height + 4 + 2 * line) + gap);
        fill_rect(board, 0, 0, board.width, board.height, page.background);
        draw_text(board, gap, gap, "A baked map, the sheet of its tiles and the sheet of its things", page.text, 2);
        blit(board, map, gap, top);
        int y = top + map.height + 4;
        draw_text(board, gap, y, "the map: " + std::to_string(b.W) + " x " + std::to_string(b.H) + " tiles", page.text, 1);
        y += line + gap;
        over_at(board, b.things, gap, y);
        y += b.things.height + 4;
        draw_text(board, gap, y, "its things: " + std::to_string(b.thing.size()) + " different ones,", page.text, 1);
        draw_text(board, gap, y + line, "put at " + std::to_string(b.placed.size()) + " places", page.dim_text, 1);
        const int x = gap + left + gap;
        over_at(board, sheet, x, top);  // the cells left over stay dark
        draw_text(board, x, top + sheet.height + 4, "its tiles: " + std::to_string(b.layers[0].tiles.size()) + " different ones, each once;", page.text, 1);
        draw_text(board, x, top + sheet.height + 4 + line,
                  "then the other frames of the " + std::to_string(moving) + " that move (" + std::to_string(cells) + " cells in all)", page.dim_text, 1);
        report("baked.png", board, "a baked map and what it is made of");
        save_text(dir + "pond.txt", kPond);
        std::printf("%-22s             %s\n", "pond.txt", "the map of baked.png as text");
    }
    // Biomes and an archetype of one's own: the sample records, each biome on a piece of the village and of the town, and
    // a mix with the archetype; the records as text, and the built-in ones.
    {
        Records records;
        std::string why;
        if (!read_records(sample_text(), records, why)) fail("the sample records: " + why);
        const auto piece = [&](const char* map, const std::string& biome, const StyleMix& mix, int x, int y, int w, int h) {
            MapSpec spec = sample(map, seed, "temperate");
            spec.biome = biome;
            if (!mix.empty()) spec.mix = mix, spec.style = -1;
            if (!carry_records(spec, records, why) || !check_map(spec, why)) fail(std::string("custom.png: ") + why);
            return crop(render_map(spec), x * 32, y * 32, w * 32, h * 32);
        };
        std::vector<SheetItem> items;
        for (const BiomeRecord& b : records.biomes) {
            items.push_back({piece("village", b.name, {}, 2, 2, 12, 9), {b.name}, 0});
            items.push_back({piece("town", b.name, {}, 17, 6, 12, 9), {b.note}, 0});
        }
        StyleMix mix;
        for (const ArchetypeRecord& a : records.archetypes) mix.parts.push_back({a.name, 1.0});
        mix.parts.push_back({"tidy", 0.6});
        items.push_back({piece("village", "temperate", mix, 2, 2, 12, 9), {write_mix(mix)}, 0});
        items.push_back({piece("town", "temperate", mix, 17, 6, 12, 9), {"temperate, in a style mixed by hand"}, 0});
        page.columns = 2;
        report("custom.png", make_sheet("Biomes and an archetype of one's own, at 32 pixels", items, page),
               "the sample biomes on a piece of the village and of the town, and a mix with the sample archetype");
        save_text(dir + "archetypes_sample.txt", sample_text());
        std::printf("%-22s             %s\n", "archetypes_sample.txt", "the records of custom.png: biomes and an archetype of one's own");
        save_text(dir + "archetypes.txt", builtin_text());
        std::printf("%-22s             %s\n", "archetypes.txt", "the built-in biomes, archetypes and axes, as tilegen archetypes --print writes them");
    }
    // Biomes from a seed: twelve generated biomes on a piece of the village; and the loose mode: the village at
    // freedom 0, 0.5 and 1 for four seeds. (Drawn on several threads: the same pictures whatever their number.)
    {
        struct Piece {
            MapSpec spec;
            std::vector<std::string> caption;
        };
        std::vector<Piece> generated, loose;
        for (uint64_t k = 1; k <= 12; ++k) {
            Piece p{sample("village", seed, "temperate"), {}};
            p.spec.biome = generated_name(k);
            p.caption = {p.spec.biome + ": " + generated_scheme(k)};
            const std::string& note = generated_biome(k).note;
            // (the note in two lines, broken after the comma nearest its middle)
            std::size_t cut = note.find(", ", note.size() / 2 - std::min<std::size_t>(note.size() / 2, 8));
            if (cut == std::string::npos) cut = note.size();
            p.caption.push_back(note.substr(0, std::min(cut + 1, note.size())));
            if (cut + 2 < note.size()) p.caption.push_back(note.substr(cut + 2));
            generated.push_back(p);
        }
        for (uint64_t k = 1; k <= 4; ++k)
            for (const double f : {0.0, 0.5, 1.0}) {
                MapSpec spec;
                if (!sample_map("village", k, spec)) fail("no sample map called village");
                spec.freedom = Freedom{f, f};
                const Tint tint = tint_of(spec);
                std::string first = "seed " + std::to_string(k) + ", freedom " + write_freedom(spec.freedom);
                const std::string biome = f == 0 ? "temperate, as it is" : (f == 1 ? generated_name(k) + " over temperate" : "temperate toward " + generated_name(k));
                loose.push_back({spec, {first, "style: " + style_name(style_of(tint)), biome}});
            }
        std::vector<Image> pictures(generated.size() + loose.size());
        parallel_for(static_cast<int>(pictures.size()), o.threads, [&](int k) {
            const MapSpec& spec = static_cast<std::size_t>(k) < generated.size() ? generated[static_cast<std::size_t>(k)].spec : loose[static_cast<std::size_t>(k) - generated.size()].spec;
            pictures[static_cast<std::size_t>(k)] = crop(render_map(spec), 3 * 32, 3 * 32, 8 * 32, 6 * 32);
        });
        std::vector<SheetItem> items;
        for (std::size_t k = 0; k < generated.size(); ++k) items.push_back({pictures[k], generated[k].caption, 0});
        page.columns = 3;
        report("generated.png", make_sheet("Biomes from a seed: twelve generated biomes on a piece of the village, at 32 pixels", items, page),
               "the generated biomes of the seeds 1 to 12 on a piece of the village, with their notes");
        items.clear();
        for (std::size_t k = 0; k < loose.size(); ++k) items.push_back({pictures[generated.size() + k], loose[k].caption, 0});
        report("loose.png", make_sheet("The loose mode: the village at freedom 0, 0.5 and 1, for four seeds", items, page),
               "a piece of the village at freedom 0, 0.5 and 1, for the seeds 1 to 4");
    }
    // Plants as records (see flora.hpp): the built-in species; plants from the seeds 1 to 40; the kit of parts; the
    // woods in the biome of the sample records, which grows species of its own; themes of leanings, and the woods of
    // a theme beside the woods of plants without one; and the sample records as text.
    {
        Records records;
        std::string why;
        if (!read_records(flora_sample_text(), records, why)) fail("the sample of plants: " + why);
        const Tint classic{0, seed, 0};
        report("flora.png", flora_page(builtin_plants(), classic, seed, 2, "Plants as records: the built-in species, a small, a middle and a large individual of each, at 32 pixels and at 16 shown twice as large"),
               "the built-in species of plants: three individuals of each, at 32 and at 16 pixels");
        report("flora_generated.png", flora_generated_sheet(1, 40, classic, seed, 2, o.threads, "Plants from a seed: generated-1 to generated-40, at 32 pixels and at 16 shown twice as large"),
               "the generated plants of the seeds 1 to 40, with their notes");
        report("flora_parts.png", flora_parts_sheet(classic, seed, o.threads), "the kit of plants: every kind of part at every place, every body, foot, mark and colour");
        report("strange_woods.png", flora_place(records, "strange", "woods", seed, 32, 0, 0, 22, 14), "the woods in the sample biome 'strange', which grows species of its own");
        report("flora_themes.png", flora_themes_sheet(classic, seed, o.threads), "four themes: the species of eight seeds drawn with four sets of leanings far apart");
        report("theme_woods.png", flora_theme_woods(seed, o.threads), "the woods in a generated biome: six species of one theme beside six without leanings");
        save_text(dir + "flora_sample.txt", flora_sample_text());
        std::printf("%-22s             %s\n", "flora_sample.txt", "the records of strange_woods.png: three plants of one's own and a biome that grows them");
    }
    // Things as records, and crafts: see tilegen_craft.cpp.
    craft_gallery(o);
}

}  // namespace tilegen_tool
