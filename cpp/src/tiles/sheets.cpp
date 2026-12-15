// Tile sheets and baked maps (see sheets.hpp): static sets, maps as text,
// and the baker. What is written to files is in sheets_files.cpp.
#include "spritegen/tiles/sheets.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>

#include "architecture_internal.hpp"
#include "spritegen/tiles/scenes.hpp"

namespace spritegen::tiles {

// ================================================================ stacks ==

namespace {

struct StackEntry {
    const char* name;
    View view;
    std::vector<Ground> (*make)();
};
const StackEntry kStacks[] = {
    {"top", View::top, top_grounds},           {"raised", View::top, raised_grounds}, {"village", View::top, village_grounds},
    {"badlands", View::top, badlands_grounds}, {"woods", View::top, woods_grounds},   {"town", View::top, town_grounds},
    {"winter", View::top, winter_grounds},     {"works", View::top, works_grounds},   {"station", View::top, station_grounds},
    {"side", View::side, side_grounds},        {"wall", View::side, wall_grounds},    {"platform", View::side, platform_grounds},
};

const StackEntry* find_stack(std::string_view name) {
    for (const StackEntry& e : kStacks)
        if (name == e.name) return &e;
    return nullptr;
}

// "0 deep water, 1 water, 2 sand ..."
std::string grounds_note(const std::vector<Ground>& stack) {
    std::string s;
    for (std::size_t k = 0; k < stack.size(); ++k) s += (k ? ", " : "") + std::to_string(k) + " " + name_of(stack[k]);
    return s;
}

// Copies a rectangle of `src` to (dx, dy) of `dst`. Must fit.
void copy_rect(Image& dst, int dx, int dy, const Image& src, int sx, int sy, int w, int h) {
    for (int y = 0; y < h; ++y) std::memcpy(dst.pixel(dx, dy + y), src.pixel(sx, sy + y), static_cast<std::size_t>(w) * 4);
}

Image cut(const Image& src, int x, int y, int w, int h) {
    Image out;
    out.resize(w, h);
    copy_rect(out, 0, 0, src, x, y, w, h);
    return out;
}

// True if the picture shows nothing: every pixel is fully transparent.
bool blank(const Image& img) {
    for (int y = 0; y < img.height; ++y) {
        const uint8_t* row = img.pixel(0, y);
        for (int x = 0; x < img.width; ++x)
            if (row[x * 4 + 3] != 0) return false;
    }
    return true;
}

// What is wrong with a line of a map of W x H tiles, if anything is.
std::string line_problem(const MapLines& line, int W, int H) {
    const LineKind* kind = find_line_kind(line.kind);
    if (!kind) {
        std::string known;
        for (const LineKind& k : line_kinds()) known += (known.empty() ? "" : ", ") + std::string(k.name);
        return "no kind of line called '" + line.kind + "' (there are: " + known + ")";
    }
    if (line.design < 0 || line.design >= static_cast<int>(kind->designs.size())) {
        std::string known;
        for (const char* d : kind->designs) known += (known.empty() ? "" : ", ") + std::string(d);
        return "a " + line.kind + " has no design " + std::to_string(line.design) + " (there are: " + known + ")";
    }
    const std::size_t tiles = static_cast<std::size_t>(W) * static_cast<std::size_t>(H);
    if (line.on.size() != tiles)
        return "the line '" + line.kind + "' has " + std::to_string(line.on.size()) + " tiles; a map of " + std::to_string(W) + " x " + std::to_string(H) + " tiles has " +
               std::to_string(tiles);
    const auto on = [&](int i, int j) { return i >= 0 && j >= 0 && i < W && j < H && line.on[static_cast<std::size_t>(j) * W + i] != 0; };
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) {
            if (line.on[static_cast<std::size_t>(j) * W + i] > 1) return "the line '" + line.kind + "' has a tile that is neither on it (1) nor off it (0)";
            if (on(i, j) && !on(i - 1, j) && !on(i + 1, j) && !on(i, j - 1) && !on(i, j + 1))
                return "the line '" + line.kind + "' has a tile at " + std::to_string(i) + ", " + std::to_string(j) +
                       " with no neighbour on the line (a line runs from tile to tile: it needs two at least)";
        }
    return {};
}

// What is wrong with a line of poles on a map, if anything is: off the map, or a pole on a building or an object.
std::string poles_problem(const PoleLine& line, const MapSpec& spec) {
    std::string why;
    if (!check_poles(line, spec.W, spec.H, why)) return why;
    for (const auto& [i, j] : pole_sites(line, spec.tile)) {
        const auto on = [&](const Building& b, const std::vector<Box>& ground) {
            for (const Box& r : ground)
                if (i >= r.x0 && i < r.x1 && j >= r.y0 && j < r.y1)
                    return "the pole at " + std::to_string(i) + ", " + std::to_string(j) + " stands on the " + b.kind + " at " + std::to_string(b.x) + ", " +
                           std::to_string(b.y);
            return std::string();
        };
        for (const Building& b : spec.buildings) {
            const std::string w = on(b, building_ground(b, spec.seed, spec.tile));
            if (!w.empty()) return w;
        }
        for (const Building& b : spec.objects) {
            const std::string w = on(b, object_ground(b));
            if (!w.empty()) return w;
        }
    }
    return {};
}

// Do two lists of tiles share one?
bool share(const std::vector<Box>& a, const std::vector<Box>& b) {
    for (const Box& p : a)
        for (const Box& q : b)
            if (p.x0 < q.x1 && q.x0 < p.x1 && p.y0 < q.y1 && q.y0 < p.y1) return true;
    return false;
}

}  // namespace

const std::vector<StackInfo>& stacks() {
    static const std::vector<std::string> notes = [] {
        std::vector<std::string> out;
        for (const StackEntry& e : kStacks) out.push_back(grounds_note(e.make()));
        return out;
    }();
    static const std::vector<StackInfo> all = [] {
        std::vector<StackInfo> out;
        std::size_t k = 0;
        for (const StackEntry& e : kStacks) out.push_back({e.name, e.view, notes[k++].c_str()});
        return out;
    }();
    return all;
}

std::vector<Ground> stack_of(std::string_view name) {
    const StackEntry* e = find_stack(name);
    return e ? e->make() : std::vector<Ground>{};
}

int frames_of(const std::vector<Ground>& stack, const TileId& id) {
    int loop = 1;
    for (const uint8_t t : id.ground) loop = std::max(loop, stack[t].material->frames);
    return loop;
}

// =========================================================== static sets ==

StaticSet::StaticSet(Tiler& tiler, std::vector<Ground> stack, const SetOptions& o) : tiler_(&tiler), stack_(std::move(stack)) {
    const Staging& g = tiler.staging();
    T_ = g.T;
    codes_ = g.codes;
    variants_ = std::clamp(o.variants, 1, g.variants);
    span_ = std::max(1, o.span);
    per_frame_ = codes_ * codes_ * codes_ * codes_;
    const int n = static_cast<int>(stack_.size());
    std::vector<std::pair<int, int>> pairs;
    if (o.pairs.empty()) {
        for (int a = 0; a < n; ++a)
            for (int b = a + 1; b < n; ++b) pairs.push_back({a, b});
    } else {
        for (std::pair<int, int> p : o.pairs) {
            if (p.first > p.second) std::swap(p.first, p.second);
            if (p.first < 0 || p.second >= n || p.first == p.second) continue;
            if (std::find(pairs.begin(), pairs.end(), p) == pairs.end()) pairs.push_back(p);
        }
    }
    for (int v = 0; v < variants_; ++v)
        for (const auto& [low, high] : pairs) {
            SetBlock block;
            block.low = low;
            block.high = high;
            block.variant = v;
            block.unit = units_;
            block.frames = std::max(stack_[static_cast<std::size_t>(low)].material->frames, stack_[static_cast<std::size_t>(high)].material->frames);
            units_ += block.frames * per_frame_;
            blocks_.push_back(block);
        }
}

int StaticSet::frames() const {
    int loop = 1;
    for (const SetBlock& block : blocks_) loop = std::max(loop, block.frames);
    return loop;
}

int StaticSet::cell(const TileId& id, int frame) const {
    // the grounds at its corners: one, or two
    int low = id.ground[0], high = id.ground[0];
    for (const uint8_t t : id.ground) low = std::min<int>(low, t), high = std::max<int>(high, t);
    for (const uint8_t t : id.ground)
        if (t != low && t != high) return -1;
    for (const uint8_t code : id.code)
        if (code >= codes_) return -1;
    // A tile of one ground is in the first block that has this ground.
    const int variant = id.variant % variants_;
    const SetBlock* block = nullptr;
    for (const SetBlock& b : blocks_) {
        if (b.variant != variant) continue;
        if (low == high ? (b.low == low || b.high == low) : (b.low == low && b.high == high)) {
            block = &b;
            break;
        }
    }
    if (!block) return -1;
    // corners are counted 0 NW, 1 NE, 2 SW, 3 SE
    const int up = block->high;
    const int number = (id.ground[1] == up) + 2 * (id.ground[3] == up) + 4 * (id.ground[2] == up) + 8 * (id.ground[0] == up);
    const int combination = ((id.code[0] * codes_ + id.code[1]) * codes_ + id.code[2]) * codes_ + id.code[3];
    const int f = ((frame % block->frames) + block->frames) % block->frames;
    const int unit = block->unit + f * per_frame_ + combination;
    return (unit / span_) * columns() + 16 * (unit % span_) + number;
}

SetCell StaticSet::at(int cell) const {
    SetCell out;
    if (cell < 0 || cell >= rows() * columns()) return out;
    const int row = cell / columns(), column = cell % columns();
    const int unit = row * span_ + column / 16, number = column % 16;
    if (unit >= units_) return out;
    // the block: the last one that begins at or before this unit
    std::size_t k = 0;
    while (k + 1 < blocks_.size() && blocks_[k + 1].unit <= unit) ++k;
    const SetBlock& block = blocks_[k];
    out.block = static_cast<int>(k);
    out.frame = (unit - block.unit) / per_frame_;
    int combination = (unit - block.unit) % per_frame_;
    for (int c = 3; c >= 0; --c) {
        out.id.code[c] = static_cast<uint8_t>(combination % codes_);
        combination /= codes_;
    }
    static const int kBit[4] = {8, 1, 4, 2};  // of the corners NW, NE, SW, SE
    for (int c = 0; c < 4; ++c) out.id.ground[c] = static_cast<uint8_t>((number & kBit[c]) ? block.high : block.low);
    out.id.variant = static_cast<uint8_t>(block.variant);
    return out;
}

Image StaticSet::sheet() const {
    Image img;
    img.resize(columns() * T_, rows() * T_);
    for (int cell = 0; cell < rows() * columns(); ++cell) {
        const SetCell c = at(cell);
        if (c.block < 0) continue;
        blit(img, tiler_->tile(c.id, c.frame), (cell % columns()) * T_, (cell / columns()) * T_);
    }
    return img;
}

// ============================================================= line sets ==

LineSet::LineSet(LineDrawer& drawer) : drawer_(&drawer) { per_frame_ = (16 + 2 * drawer.fittings() + 2 * (drawer.patterns() - 1) + 15) / 16 * 16; }

int LineSet::tile_size() const { return drawer_->tile_size(); }

int LineSet::frames() const { return drawer_->frames(); }

int LineSet::cell(LineTile t, int frame) const {
    if (t.mask > 15) return -1;
    int index = t.mask;
    const int K = drawer_->fittings();
    if (t.variant > 0) {
        if (!straight_mask(t.mask) || t.variant > K || t.pattern > 0) return -1;
        index = 16 + 2 * (t.variant - 1) + (t.mask == (kLineE | kLineW) ? 1 : 0);
    } else if (t.pattern > 0) {
        if (!straight_mask(t.mask) || t.pattern >= drawer_->patterns()) return -1;
        index = 16 + 2 * K + 2 * (t.pattern - 1) + (t.mask == (kLineE | kLineW) ? 1 : 0);
    }
    const int F = frames();
    return ((frame % F) + F) % F * per_frame_ + index;
}

LineSet::Cell LineSet::at(int cell) const {
    Cell c;
    if (cell < 0 || cell >= rows() * columns()) return c;
    const int index = cell % per_frame_;
    c.frame = cell / per_frame_;
    if (index < 16) {
        c.mask = index;
        return c;
    }
    const int K = drawer_->fittings(), k = (index - 16) / 2 + 1;
    if (k > K + drawer_->patterns() - 1) return c;
    c.mask = (index - 16) % 2 ? (kLineE | kLineW) : (kLineN | kLineS);
    if (k <= K) c.variant = k;
    else c.pattern = k - K;
    return c;
}

Image LineSet::sheet() const {
    const int T = tile_size();
    Image img;
    img.resize(columns() * T, rows() * T);
    for (int cell = 0; cell < rows() * columns(); ++cell) {
        const Cell c = at(cell);
        if (c.mask <= 0) continue;
        blit(img, drawer_->tile(LineTile{static_cast<uint8_t>(c.mask), static_cast<uint8_t>(c.variant), static_cast<uint8_t>(c.pattern)}, c.frame), (cell % columns()) * T,
             (cell / columns()) * T);
    }
    return img;
}

// ========================================================== maps as text ==

const BiomeRecord* map_biome_record(const MapSpec& spec) {
    const int builtin = find_biome(spec.biome);
    if (builtin >= 0) return &builtin_records().biomes[static_cast<std::size_t>(builtin)];
    if (const BiomeRecord* r = spec.records.biome(spec.biome)) return r;
    uint64_t seed = 0;
    if (generated_seed(spec.biome, spec.seed, seed)) return &generated_biome(seed);
    return nullptr;
}

Tint tint_of(const MapSpec& spec) {
    Tint t{std::max(0, find_biome(spec.biome)), spec.seed, spec.style};
    const BiomeRecord* record = map_biome_record(spec);
    if (find_biome(spec.biome) < 0 && record) t.biome = std::max(0, register_biome(*record));
    if (!spec.mix.empty()) {
        int64_t style = -1;
        std::string why;
        if (mix_style(spec.mix, &spec.records, style, why)) t.style = style;
    }
    bool loosened = false;
    if (spec.mix.empty() && spec.freedom.style > 0) {
        // the loose style of the seed whose style the map has (the classic style stays classic)
        const uint64_t number = style_number(Tint{0, spec.seed, spec.style});
        if (number != 0) t.style = register_style(loose_style(number, spec.freedom.style));
        loosened = number != 0;
    }
    // the loose biome, repaired for the style the map is drawn in; with a loose style alone, the biome as it is,
    // unless that style makes it break a rule
    if ((spec.freedom.biome > 0 || loosened) && record) t.biome = std::max(0, loose_biome_number(*record, spec.seed, spec.freedom.biome, t.style));
    return t;
}

Staging staging_of(const MapSpec& spec) {
    Staging g = staging_for(is_tile_size(spec.tile) ? spec.tile : 32);
    // In side view level ground keeps to a third of the codes: six leave it two to choose from.
    g.codes = spec.codes > 0 ? spec.codes : (spec.view == View::side ? 6 : 4);
    return g;
}

int main_layer(const MapSpec& spec) {
    if (spec.view == View::top) return spec.layers.empty() ? -1 : 0;
    for (std::size_t l = 0; l < spec.layers.size(); ++l)
        if (spec.layers[l].stack == "side") return static_cast<int>(l);
    return -1;
}

TileMap tile_map(const MapSpec& spec, std::size_t layer) {
    const Staging g = staging_of(spec);
    TileMap m(spec.W, spec.H, g, spec.seed);
    m.ground = spec.layers[layer].ground;
    fit_codes(m, stack_of(spec.layers[layer].stack), g);
    return m;
}

namespace {

// "no biome called 'x' (there are: ...)", the built-in ones and those of the map.
std::string no_biome(const std::string& name, const Records& records) {
    std::string known;
    for (const Biome& b : builtin_biomes()) known += (known.empty() ? "" : ", ") + std::string(b.name);
    for (const BiomeRecord& b : records.biomes) known += ", " + b.name;
    return "no biome called '" + name + "' (there are: " + known + "; and generated-N, the biome that seed N makes, or generated, that of the map's seed)";
}

}  // namespace

bool carry_records(MapSpec& spec, const Records& known, std::string& error) {
    Records more;
    if (find_biome(spec.biome) < 0)
        if (const BiomeRecord* r = known.biome(spec.biome)) more.biomes.push_back(*r);
    // ... and the plants of its own that the biome grows (see flora.hpp)
    for (const BiomeRecord& b : more.biomes)
        for (const PlantRecord& p : b.plants)
            if (!more.plant(p.name)) more.plants.push_back(p);
    // the archetypes of its mix, and those its own axes name
    std::vector<std::string> named;
    for (const MixPart& p : spec.mix.parts) named.push_back(p.archetype);
    for (const AxisRecord& x : spec.records.axes) named.insert(named.end(), {x.first, x.second});
    for (const std::string& name : named)
        if (!builtin_records().archetype(name) && !spec.records.archetype(name) && !more.archetype(name))
            if (const ArchetypeRecord* r = known.archetype(name)) more.archetypes.push_back(*r);
    carry_things(spec, known, more);  // (the things its objects name, and its craft: see craft.hpp)
    return merge_records(spec.records, more, error);
}

bool check_map(const MapSpec& spec, std::string& error) {
    const auto fail = [&](const std::string& why) {
        error = why;
        return false;
    };
    if (spec.W < 1 || spec.H < 1) return fail("a map has at least one tile each way");
    if (spec.W > 1024 || spec.H > 1024) return fail("a map has at most 1024 tiles each way");
    if (!is_tile_size(spec.tile)) return fail("tiles are 16, 24 or 32 pixels");
    {
        // the records it carries: as they would read from text
        Records again;
        std::string why;
        if (!spec.records.empty() && !read_records(write_records(spec.records), again, why)) return fail("the map's records: " + why);
    }
    if (!map_biome_record(spec)) return fail(no_biome(spec.biome, spec.records));
    {
        // its architecture, and those of its buildings (see architecture.hpp)
        const std::string why = map_architecture_problem(spec);
        if (!why.empty()) return fail(why);
    }
    if (spec.style < -1) return fail("a style is classic (0), a number above 0, or the seed's (-1)");
    if (!(spec.freedom.biome >= 0 && spec.freedom.biome <= 1 && spec.freedom.style >= 0 && spec.freedom.style <= 1)) return fail("freedom goes from 0 to 1");
    if (!spec.mix.empty()) {
        StyleMix again;
        Knobs knobs{};
        std::string why;
        if (!read_mix(write_mix(spec.mix), again, why) || !mix_knobs(spec.mix, &spec.records, knobs, why)) return fail("the style: " + why);
    }
    if (spec.weather < 0 || spec.weather > 2) return fail("weather goes from 0 to 2");
    if (spec.codes < 0 || spec.codes > 16) return fail("codes go from 1 to 16");
    if (!(spec.details >= 0 && spec.details <= 4)) return fail("details go from 0 to 4");
    if (spec.layers.empty()) return fail("a map has at least one layer");
    if (spec.view == View::top && spec.layers.size() > 1) return fail("a top-down map has one layer");
    const std::size_t corners = static_cast<std::size_t>(spec.W + 1) * static_cast<std::size_t>(spec.H + 1);
    for (const MapLayer& layer : spec.layers) {
        const StackEntry* e = find_stack(layer.stack);
        if (!e) {
            std::string known;
            for (const StackEntry& s : kStacks) known += (known.empty() ? "" : ", ") + std::string(s.name);
            return fail("no stack called '" + layer.stack + "' (there are: " + known + ")");
        }
        if (e->view != spec.view) return fail("stack '" + layer.stack + "' is for the " + (e->view == View::top ? "top-down view" : "side view"));
        if (layer.ground.size() != corners)
            return fail("layer '" + layer.stack + "' has " + std::to_string(layer.ground.size()) + " corners; a map of " + std::to_string(spec.W) + " x " +
                        std::to_string(spec.H) + " tiles has " + std::to_string(corners));
        const std::size_t n = e->make().size();
        for (const uint8_t t : layer.ground)
            if (t >= n) return fail("layer '" + layer.stack + "' has ground " + std::to_string(t) + "; its stack has grounds 0 to " + std::to_string(n - 1));
    }
    if (!spec.buildings.empty() && spec.view != View::top) return fail("buildings stand on top-down maps only");
    for (std::size_t k = 0; k < spec.buildings.size(); ++k) {
        const Building& b = spec.buildings[k];
        std::string why;
        if (!check_building(b, spec.W, spec.H, why, spec.tile)) return fail(why);
        for (std::size_t o = 0; o < k; ++o) {
            const Building& c = spec.buildings[o];
            bool overlap = false;
            for (const Box& p : building_ground(b, spec.seed, spec.tile))
                for (const Box& q : building_ground(c, spec.seed, spec.tile)) overlap = overlap || (p.x0 < q.x1 && q.x0 < p.x1 && p.y0 < q.y1 && q.y0 < p.y1);
            if (overlap)
                return fail("the buildings at " + std::to_string(c.x) + ", " + std::to_string(c.y) + " and at " + std::to_string(b.x) + ", " + std::to_string(b.y) +
                            " overlap");
        }
    }
    if (!spec.objects.empty() && spec.view != View::top) return fail("objects stand on top-down maps only");
    {
        std::string why;
        if (!check_map_craft(spec, why)) return fail(why);
    }
    std::vector<Building> placed;  // (as they are placed: a thing stands on the ground its record says)
    for (std::size_t k = 0; k < spec.objects.size(); ++k) {
        // (a thing of a record, or of the map's craft, is the object that is checked: see craft.hpp)
        Building b;
        std::string why;
        if (!map_object(spec, spec.objects[k], b, why)) return fail(why);
        if (!check_object(b, spec.W, spec.H, why)) return fail(why);
        const std::vector<Box> mine = object_ground(b);
        const std::string name = "the " + b.kind + " at " + std::to_string(b.x) + ", " + std::to_string(b.y);
        for (const Building& c : spec.buildings)
            if (share(mine, building_ground(c, spec.seed, spec.tile)))
                return fail(name + " stands on a tile of the " + c.kind + " at " + std::to_string(c.x) + ", " + std::to_string(c.y));
        for (std::size_t o = 0; o < k; ++o)
            if (share(mine, object_ground(placed[o])))
                return fail(name + " stands on a tile of the " + placed[o].kind + " at " + std::to_string(placed[o].x) + ", " + std::to_string(placed[o].y));
        placed.push_back(b);
    }
    if ((!spec.lines.empty() || !spec.poles.empty()) && spec.view != View::top) return fail("lines and poles stand on top-down maps only");
    for (const MapLines& line : spec.lines) {
        const std::string why = line_problem(line, spec.W, spec.H);
        if (!why.empty()) return fail(why);
    }
    for (const PoleLine& line : spec.poles) {
        const std::string why = poles_problem(line, spec);
        if (!why.empty()) return fail(why);
    }
    return true;
}

namespace {

std::string_view trimmed(std::string_view s) {
    const char* const kSpace = " \t\r";
    const std::size_t a = s.find_first_not_of(kSpace);
    if (a == std::string_view::npos) return {};
    return s.substr(a, s.find_last_not_of(kSpace) - a + 1);
}

// A whole number without a sign; false if the text is anything else.
bool read_number(std::string_view text, uint64_t& out) {
    if (text.empty() || text.size() > 19) return false;
    out = 0;
    for (const char ch : text) {
        if (ch < '0' || ch > '9') return false;
        out = out * 10 + static_cast<uint64_t>(ch - '0');
    }
    return true;
}

// The shortest way to write a number that reads back as the same number.
std::string shortest(double v) {
    char buf[40];
    for (const int digits : {3, 6, 9, 12, 17}) {
        std::snprintf(buf, sizeof buf, "%.*g", digits, v);
        if (std::strtod(buf, nullptr) == v) break;
    }
    return buf;
}

// "house 1 0 5 6 wall stone roof thatch": the kind, the rectangle, choices.
bool read_building(std::string_view text, Building& b, std::string& error) {
    std::vector<std::string_view> words;
    for (std::size_t pos = 0; pos < text.size();) {
        const std::size_t a = text.find_first_not_of(" \t", pos);
        if (a == std::string_view::npos) break;
        const std::size_t e = text.find_first_of(" \t", a);
        words.push_back(text.substr(a, e == std::string_view::npos ? std::string_view::npos : e - a));
        pos = e == std::string_view::npos ? text.size() : e;
    }
    if (words.size() < 5) {
        error = "a building is written `building KIND X Y W H`, then its choices if any, such as `wall stone`";
        return false;
    }
    b = Building{};
    b.kind = std::string(words[0]);
    if (!find_building_kind(b.kind)) {
        std::string known;
        for (const BuildingKind& k : building_kinds()) known += (known.empty() ? "" : ", ") + std::string(k.name);
        error = "no kind of building called '" + b.kind + "' (there are: " + known + ")";
        return false;
    }
    int* place[4] = {&b.x, &b.y, &b.w, &b.h};
    for (int k = 0; k < 4; ++k) {
        uint64_t v = 0;
        if (!read_number(words[static_cast<std::size_t>(k) + 1], v) || v > 4096) {
            error = "a building's place and size are whole numbers: `building " + b.kind + " X Y W H`";
            return false;
        }
        *place[k] = static_cast<int>(v);
    }
    if (words.size() % 2 == 0) {
        error = "the choices of a building come in pairs, a name and a value: `" + std::string(words.back()) + "` has no value";
        return false;
    }
    for (std::size_t k = 5; k + 1 < words.size(); k += 2) {
        const std::string_view key = words[k], value = words[k + 1];
        if (key == "seed") {
            uint64_t v = 0;
            if (!read_number(value, v) || v == 0) {
                error = "a building's seed is a whole number above 0";
                return false;
            }
            b.seed = v;
            continue;
        }
        int* choice = building_choice(b, key);
        const BuildingChoice* c = nullptr;
        for (const BuildingChoice& e : building_choices(b.kind))
            if (key == e.key) c = &e;
        if (!choice || !c) {
            std::string known = "seed";
            for (const BuildingChoice& e : building_choices(b.kind)) known += ", " + std::string(e.key);
            error = "'" + std::string(key) + "' is not a choice of a " + b.kind + " (" + known + ")";
            return false;
        }
        *choice = -1;
        for (std::size_t v = 0; v < c->values.size(); ++v)
            if (value == c->values[v]) *choice = static_cast<int>(v);
        if (*choice < 0) {
            std::string known;
            for (const char* v : c->values) known += (known.empty() ? "" : ", ") + std::string(v);
            error = "'" + std::string(value) + "' is not a " + std::string(key) + " (there are: " + known + ")";
            return false;
        }
    }
    return true;
}

// "crate 4 7 1 1 stack 2": the kind, its top left tile, its size if it is not the kind's own, its choices.
// "a crate", "an engine", "goods": an object of a kind, as a message names it.
std::string a_kind(const std::string& kind) {
    if (kind == "goods") return kind;
    return (std::string("aeiou").find(kind.empty() ? 'x' : kind[0]) != std::string::npos ? "an " : "a ") + kind;
}

bool read_object(std::string_view text, Building& b, std::string& error) {
    std::vector<std::string_view> words;
    for (std::size_t pos = 0; pos < text.size();) {
        const std::size_t a = text.find_first_not_of(" \t", pos);
        if (a == std::string_view::npos) break;
        const std::size_t e = text.find_first_of(" \t", a);
        words.push_back(text.substr(a, e == std::string_view::npos ? std::string_view::npos : e - a));
        pos = e == std::string_view::npos ? text.size() : e;
    }
    if (words.size() < 3) {
        error = "an object is written `object KIND X Y`, then its width and height if they are not the kind's own, then its choices if any, such as `stack 2`";
        return false;
    }
    b = Building{};
    b.kind = std::string(words[0]);
    const ObjectKind* kind = find_object_kind(b.kind);
    // (a thing of a record, or of the map's craft: see craft.hpp; whether there is one is seen when the map is whole)
    if (!kind && read_thing_object(text, b, error)) return error.empty();
    if (!kind) {
        std::string known;
        for (const ObjectKind& k : object_kinds()) known += (known.empty() ? "" : ", ") + std::string(k.name);
        error = "no kind of object called '" + b.kind + "' (there are: " + known + ")";
        return false;
    }
    uint64_t v = 0;
    std::size_t next = 3;
    int* place[4] = {&b.x, &b.y, &b.w, &b.h};
    for (std::size_t k = 0; k < 2; ++k) {
        if (!read_number(words[k + 1], v) || v > 4096) {
            error = "an object's place is two whole numbers: `object " + b.kind + " X Y`";
            return false;
        }
        *place[k] = static_cast<int>(v);
    }
    b.w = kind->w;
    b.h = kind->h;
    // a size: two numbers after the place
    if (words.size() >= 4 && read_number(words[3], v)) {
        uint64_t h = 0;
        if (words.size() < 5 || !read_number(words[4], h) || v > 4096 || h > 4096) {
            error = "an object's size is two whole numbers after its place: `object " + b.kind + " X Y W H`";
            return false;
        }
        b.w = static_cast<int>(v);
        b.h = static_cast<int>(h);
        next = 5;
    }
    if ((words.size() - next) % 2 != 0) {
        error = "the choices of an object come in pairs, a name and a value: `" + std::string(words.back()) + "` has no value";
        return false;
    }
    for (std::size_t k = next; k + 1 < words.size(); k += 2) {
        const std::string_view key = words[k], value = words[k + 1];
        if (key == "seed") {
            if (!read_number(value, v) || v == 0) {
                error = "an object's seed is a whole number above 0";
                return false;
            }
            b.seed = v;
            continue;
        }
        int* choice = object_choice(b, key);
        const BuildingChoice* c = nullptr;
        for (const BuildingChoice& e : object_choices(b.kind))
            if (key == e.key) c = &e;
        if (!choice || !c) {
            std::string known = "seed";
            for (const BuildingChoice& e : object_choices(b.kind)) known += ", " + std::string(e.key);
            error = "'" + std::string(key) + "' is not a choice of " + a_kind(b.kind) + " (" + known + ")";
            return false;
        }
        *choice = -1;
        for (std::size_t n = 0; n < c->values.size(); ++n)
            if (value == c->values[n]) *choice = static_cast<int>(n);
        if (*choice < 0) {
            std::string known;
            for (const char* n : c->values) known += (known.empty() ? "" : ", ") + std::string(n);
            error = "'" + std::string(value) + "' is not a " + std::string(key) + " of " + a_kind(b.kind) + " (there are: " + known + ")";
            return false;
        }
    }
    return true;
}

std::string write_object(const Building& b) {
    std::string out = "object " + b.kind + " " + std::to_string(b.x) + " " + std::to_string(b.y);
    const ObjectKind* kind = find_object_kind(b.kind);
    if (!kind) return write_thing_object(b);  // (a thing of a record, or of the map's craft)
    if (!kind || b.w != kind->w || b.h != kind->h) out += " " + std::to_string(b.w) + " " + std::to_string(b.h);
    for (const BuildingChoice& c : object_choices(b.kind)) {
        const int v = object_choice(b, c.key);
        if (v >= 0 && v < static_cast<int>(c.values.size())) out += std::string(" ") + c.key + " " + c.values[static_cast<std::size_t>(v)];
    }
    if (b.seed) out += " seed " + std::to_string(b.seed);
    return out + "\n";
}

std::string write_building(const Building& b) {
    std::string out = "building " + b.kind + " " + std::to_string(b.x) + " " + std::to_string(b.y) + " " + std::to_string(b.w) + " " + std::to_string(b.h);
    for (const BuildingChoice& c : building_choices(b.kind)) {
        const int v = building_choice(b, c.key);
        if (v >= 0 && v < static_cast<int>(c.values.size())) out += std::string(" ") + c.key + " " + c.values[static_cast<std::size_t>(v)];
    }
    if (b.seed) out += " seed " + std::to_string(b.seed);
    return out + "\n";
}

}  // namespace

bool read_map(std::string_view text, MapSpec& spec, std::string& error, const Records* known) {
    spec = MapSpec{};
    int line_no = 0;
    // the map's own records, read by their reader
    RecordReader records(known);
    int biome_line = 0, style_line = 0;  // where the biome and the style are named
    int craft_line = 0;                  // where the craft is named
    int architecture_line = 0;           // where the architecture is named, and what each building's line names (see architecture.hpp)
    std::vector<std::string> building_named;
    const auto fail_at = [&](int line, const std::string& why) {
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    };
    const auto fail = [&](const std::string& why) { return fail_at(line_no, why); };
    struct Seen {
        int line = 0;       // where the layer is named
        int rows = 0;
        std::size_t grounds = 0;  // of its stack
    };
    std::vector<Seen> seen;  // per layer
    std::vector<int> building_line;  // where each building is named
    std::vector<int> object_line;    // where each object is named
    std::vector<int> poles_line;     // where each line of poles is named
    std::vector<Seen> lines_seen;    // per line: where it is named, and its rows so far
    std::size_t width = 0;   // corners in a row; 0: not known yet
    for (std::size_t pos = 0; pos <= text.size();) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = trimmed(text.substr(pos, end - pos));
        pos = end + 1;
        ++line_no;
        if (line.empty()) continue;
        // a record of the map's own: from `define` to its `end`
        const std::string_view first = line.substr(0, line.find_first_of(" \t"));
        if (records.open()) {
            static const char* const kMapKeys[] = {"view", "tile", "biome", "seed", "style", "freedom", "weather", "codes", "details", "layer", "lines", "building", "object", "poles", "craft", "architecture"};
            for (const char* k : kMapKeys)
                if (first == k) return fail(records.open_record() + " has no end: a record ends with a line that says `end`");
        }
        if (records.open() || first == "define") {
            if (!records.line(line_no, line, error)) return false;
            continue;
        }
        // a row of a line: # where the line is (so not a comment while the line still has rows to come)
        if (!lines_seen.empty() && lines_seen.back().rows < seen[0].rows - 1 && line.find_first_not_of(".#") == std::string_view::npos) {
            MapLines& lines = spec.lines.back();
            if (line.size() + 1 != width)
                return fail("this row of the line has " + std::to_string(line.size()) + " tiles, the map is " + std::to_string(width - 1) + " tiles wide");
            for (const char ch : line) lines.on.push_back(ch == '#' ? 1 : 0);
            ++lines_seen.back().rows;
            continue;
        }
        if (line[0] == '#') continue;
        const std::size_t space = line.find_first_of(" \t");
        if (space == std::string_view::npos) {
            if (!lines_seen.empty()) {
                if (line.find_first_not_of(".#") == std::string_view::npos)
                    return fail("the line '" + spec.lines.back().kind + "' has a row too many: the map is " + std::to_string(seen[0].rows - 1) + " tiles high");
                return fail("rows of ground come before the lines: '" + std::string(line) + "' is not a row of a line (# where it is, a dot where it is not)");
            }
            // a row of corners
            if (spec.layers.empty()) return fail("the rows of a map come after a line that says `layer` and a stack");
            if (width == 0) width = line.size();
            else if (line.size() != width)
                return fail("this row has " + std::to_string(line.size()) + " corners, the rows before it have " + std::to_string(width));
            for (const char ch : line) {
                if (ch != '.' && (ch < '0' || ch > '9')) return fail(std::string("'") + ch + "' is not a ground: grounds are numbers, and a dot for 0");
                const std::size_t t = ch == '.' ? 0 : static_cast<std::size_t>(ch - '0');
                if (t >= seen.back().grounds)
                    return fail("ground " + std::to_string(t) + ": the stack '" + spec.layers.back().stack + "' has grounds 0 to " +
                                std::to_string(seen.back().grounds - 1));
                spec.layers.back().ground.push_back(static_cast<uint8_t>(t));
            }
            ++seen.back().rows;
            continue;
        }
        const std::string_view key = line.substr(0, space), value = trimmed(line.substr(space + 1));
        uint64_t number = 0;
        if (key == "view") {
            if (value == "top") spec.view = View::top;
            else if (value == "side") spec.view = View::side;
            else return fail("the view is top or side");
        } else if (key == "biome") {
            // (a biome of the map's own may be defined further on)
            spec.biome = std::string(value);
            biome_line = line_no;
        } else if (key == "seed") {
            if (!read_number(value, number)) return fail("the seed is a whole number");
            spec.seed = number;
        } else if (key == "style") {
            // (0 is the classic style too, as in a Tint)
            spec.mix = StyleMix{};
            style_line = line_no;
            if (value == "classic") spec.style = 0;
            else if (read_number(value, number) && number <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) spec.style = static_cast<int64_t>(number);
            else if (value.substr(0, value.find_first_of(" \t")) == "mix") {
                std::string why;
                if (!read_mix(value, spec.mix, why)) return fail(why);
                spec.style = -1;
            } else
                return fail("the style is classic, a whole number above 0 (the style of that seed), or a mix of archetypes: style mix lush:0.6 tidy:0.4");
        } else if (key == "freedom") {
            std::string why;
            if (!read_freedom(value, spec.freedom, why)) return fail(why);
        } else if (key == "tile") {
            if (!read_number(value, number) || !is_tile_size(static_cast<int>(number))) return fail("tiles are 16, 24 or 32 pixels");
            spec.tile = static_cast<int>(number);
        } else if (key == "weather") {
            if (!read_number(value, number) || number > 2) return fail("weather goes from 0 to 2");
            spec.weather = static_cast<int>(number);
        } else if (key == "codes") {
            if (!read_number(value, number) || number < 1 || number > 16) return fail("codes go from 1 to 16");
            spec.codes = static_cast<int>(number);
        } else if (key == "details") {
            const std::string v(value);
            char* stop = nullptr;
            spec.details = std::strtod(v.c_str(), &stop);
            if (v.empty() || *stop != '\0' || !(spec.details >= 0 && spec.details <= 4)) return fail("details go from 0 to 4");
        } else if (key == "craft") {
            // (the craft of its things: see craft.hpp; one of the map's own may be defined further on)
            spec.craft = std::string(value);
            craft_line = line_no;
        } else if (key == "architecture") {
            // (an architecture of the map's own may be defined further on)
            spec.architecture = std::string(value);
            architecture_line = line_no;
        } else if (key == "building") {
            Building b;
            std::string why;
            // (the architecture it names, last on its line, is read apart)
            building_named.emplace_back();
            if (!building_line_architecture(value, building_named.back(), why) || !read_building(building_line_architecture(value), b, why)) return fail(why);
            spec.buildings.push_back(b);
            building_line.push_back(line_no);
        } else if (key == "object") {
            Building b;
            std::string why;
            if (!read_object(value, b, why)) return fail(why);
            spec.objects.push_back(b);
            object_line.push_back(line_no);
        } else if (key == "poles") {
            // the points of a path, a column and a row each
            PoleLine poles;
            std::vector<uint64_t> numbers;
            for (std::size_t at = 0; at < value.size();) {
                const std::size_t a = value.find_first_not_of(" \t", at);
                if (a == std::string_view::npos) break;
                const std::size_t e = std::min(value.find_first_of(" \t", a), value.size());
                if (!read_number(value.substr(a, e - a), number) || number > 4096) return fail("a line of poles is written `poles X0 Y0 X1 Y1 ...`: the tiles of its points");
                numbers.push_back(number);
                at = e;
            }
            if (numbers.size() < 4 || numbers.size() % 2) return fail("a line of poles is written `poles X0 Y0 X1 Y1 ...`: two points at least, a column and a row each");
            for (std::size_t k = 0; k < numbers.size(); k += 2) poles.points.push_back({static_cast<int>(numbers[k]), static_cast<int>(numbers[k + 1])});
            spec.poles.push_back(poles);
            poles_line.push_back(line_no);
        } else if (key == "lines") {
            // a kind of line, and its design if it is not the first
            const std::size_t gap = value.find_first_of(" \t");
            MapLines lines;
            lines.kind = std::string(value.substr(0, gap));
            const LineKind* kind = find_line_kind(lines.kind);
            if (!kind) {
                std::string known;
                for (const LineKind& k : line_kinds()) known += (known.empty() ? "" : ", ") + std::string(k.name);
                return fail("no kind of line called '" + lines.kind + "' (there are: " + known + ")");
            }
            if (gap != std::string_view::npos) {
                const std::string_view design = trimmed(value.substr(gap));
                lines.design = find_line_design(*kind, design);
                if (lines.design < 0) {
                    std::string known;
                    for (const char* d : kind->designs) known += (known.empty() ? "" : ", ") + std::string(d);
                    return fail("a " + lines.kind + " has no design '" + std::string(design) + "' (there are: " + known + ")");
                }
            }
            if (spec.layers.empty() || width == 0 || seen[0].rows < 2) return fail("a line comes after the layer of ground, and its rows of corners");
            if (spec.view != View::top) return fail("lines stand on top-down maps only");
            spec.lines.push_back(lines);
            lines_seen.push_back({line_no, 0, 0});
        } else if (key == "layer") {
            if (!lines_seen.empty()) return fail("the layers of ground come before the lines");
            const StackEntry* e = find_stack(value);
            if (!e) {
                std::string known;
                for (const StackEntry& s : kStacks) known += (known.empty() ? "" : ", ") + std::string(s.name);
                return fail("no stack called '" + std::string(value) + "' (there are: " + known + ")");
            }
            spec.layers.push_back({std::string(value), {}});
            seen.push_back({line_no, 0, e->make().size()});
        } else {
            return fail("'" + std::string(key) + "' is not something a map says (view, tile, biome, architecture, seed, style, freedom, weather, codes, details, layer, lines, building, object, poles, craft, define)");
        }
    }
    // the map's records, and those of files that it names
    if (!records.finish(error)) return false;
    spec.records = records.records();
    if (known) {
        std::string why;
        if (!carry_records(spec, *known, why)) return fail_at(biome_line ? biome_line : style_line, why);
    }
    if (!map_biome_record(spec)) return fail_at(biome_line, no_biome(spec.biome, spec.records));
    {
        // the architectures that the map and its buildings name: their numbers, and their records carried
        std::string why;
        int at = -1;
        if (!name_map_architectures(spec, known, building_named, at, why)) return fail_at(at < 0 ? architecture_line : building_line[static_cast<std::size_t>(at)], why);
    }
    if (!spec.mix.empty()) {
        Knobs knobs{};
        std::string why;
        if (!mix_knobs(spec.mix, &spec.records, knobs, why)) return fail_at(style_line, why);
    }
    if (spec.layers.empty()) {
        error = "the map has no layer: a line that says `layer` and a stack, and the rows of corners after it";
        return false;
    }
    for (std::size_t l = 0; l < seen.size(); ++l) {
        const std::string name = "layer '" + spec.layers[l].stack + "'";
        if (spec.view == View::top && l > 0) return fail_at(seen[l].line, "a top-down map has one layer");
        if (find_stack(spec.layers[l].stack)->view != spec.view)
            return fail_at(seen[l].line, "the stack '" + spec.layers[l].stack + "' is for the " + (spec.view == View::top ? "side view" : "top-down view") +
                                             ", and the map's view is " + (spec.view == View::top ? "top" : "side"));
        if (seen[l].rows < 2)
            return fail_at(seen[l].line, name + " has " + std::to_string(seen[l].rows) + " rows of corners; a map of one tile has two");
        if (seen[l].rows != seen[0].rows)
            return fail_at(seen[l].line, name + " has " + std::to_string(seen[l].rows) + " rows, layer '" + spec.layers[0].stack + "' has " +
                                             std::to_string(seen[0].rows));
    }
    if (width < 2) return fail_at(seen[0].line, "a row has at least two corners");
    spec.W = static_cast<int>(width) - 1;
    spec.H = seen[0].rows - 1;
    for (std::size_t k = 0; k < spec.buildings.size(); ++k) {
        std::string why;
        if (spec.view != View::top) return fail_at(building_line[k], "buildings stand on top-down maps only");
        if (!check_building(spec.buildings[k], spec.W, spec.H, why, spec.tile)) return fail_at(building_line[k], why);
    }
    {
        std::string why;
        if (!check_map_craft(spec, why)) return fail_at(craft_line, why);
    }
    for (std::size_t k = 0; k < spec.objects.size(); ++k) {
        std::string why;
        if (spec.view != View::top) return fail_at(object_line[k], "objects stand on top-down maps only");
        // (a thing of a record, or of the map's craft, is the object that is checked, and has the ground its record says)
        Building placed;
        if (!map_object(spec, spec.objects[k], placed, why)) return fail_at(object_line[k], why);
        spec.objects[k].w = placed.w, spec.objects[k].h = placed.h;
        if (!check_object(placed, spec.W, spec.H, why)) return fail_at(object_line[k], why);
    }
    for (std::size_t k = 0; k < spec.lines.size(); ++k) {
        if (lines_seen[k].rows != spec.H)
            return fail_at(lines_seen[k].line, "the line '" + spec.lines[k].kind + "' has " + std::to_string(lines_seen[k].rows) + " rows of tiles; the map is " +
                                                   std::to_string(spec.H) + " tiles high");
        const std::string why = line_problem(spec.lines[k], spec.W, spec.H);
        if (!why.empty()) return fail_at(lines_seen[k].line, why);
    }
    for (std::size_t k = 0; k < spec.poles.size(); ++k) {
        if (spec.view != View::top) return fail_at(poles_line[k], "poles stand on top-down maps only");
        const std::string why = poles_problem(spec.poles[k], spec);
        if (!why.empty()) return fail_at(poles_line[k], why);
    }
    return check_map(spec, error);
}

std::string write_map(const MapSpec& spec) {
    std::string out = "# A map for `tilegen bake`: " + std::to_string(spec.W) + " x " + std::to_string(spec.H) +
                      " tiles. Each character is a corner of the tiles: the\n# number of its ground in the layer's stack (a dot is 0).\n";
    out += std::string("view ") + (spec.view == View::top ? "top" : "side") + "\n";
    if (spec.tile != 32) out += "tile " + std::to_string(spec.tile) + "\n";
    out += "biome " + spec.biome + "\n";
    if (spec.architecture != "classic") out += "architecture " + spec.architecture + "\n";
    out += "seed " + std::to_string(spec.seed) + "\n";
    if (!spec.mix.empty()) out += "style " + write_mix(spec.mix) + "\n";
    else if (spec.style == 0) out += "style classic\n";
    else if (spec.style > 0) out += "style " + std::to_string(spec.style) + "\n";
    if (!spec.freedom.none()) out += "freedom " + write_freedom(spec.freedom) + "\n";
    out += "weather " + std::to_string(spec.weather) + "\n";
    if (spec.codes > 0) out += "codes " + std::to_string(spec.codes) + "\n";
    out += "details " + shortest(spec.details) + "\n";
    if (!spec.craft.empty()) out += "craft " + spec.craft + "\n";
    // (with the architectures of its buildings: see architecture.hpp)
    const Records carried = map_records(spec);
    const int architecture = map_architecture(spec);
    if (!carried.empty()) out += "\n# biomes, archetypes and axes of this map (see tilegen archetypes --print)\n" + write_records(carried);
    if (!spec.buildings.empty()) {
        out += "\n# buildings: kind, top left tile, width and height in tiles, and choices (see buildings.hpp)\n";
        for (const Building& b : spec.buildings) out += with_architecture(write_building(b), b, architecture);
    }
    if (!spec.objects.empty()) {
        out += "\n# objects: kind, top left tile, width and height in tiles if not the kind's own, and choices (see objects.hpp)\n";
        for (const Building& b : spec.objects) out += write_object(b);
    }
    if (!spec.poles.empty()) {
        out += "\n# poles with wires along a path: the column and row of each point (see lines.hpp)\n";
        for (const PoleLine& line : spec.poles) {
            out += "poles";
            for (const auto& [i, j] : line.points) out += " " + std::to_string(i) + " " + std::to_string(j);
            out += "\n";
        }
    }
    for (const MapLayer& layer : spec.layers) {
        const std::vector<Ground> stack = stack_of(layer.stack);
        out += "\n# " + grounds_note(stack) + "\nlayer " + layer.stack + "\n";
        for (int j = 0; j <= spec.H; ++j) {
            for (int i = 0; i <= spec.W; ++i) {
                const uint8_t t = layer.ground[static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W + 1) + static_cast<std::size_t>(i)];
                out += t < stack.size() && stack[t].air ? '.' : static_cast<char>('0' + t);
            }
            out += '\n';
        }
    }
    for (const MapLines& lines : spec.lines) {
        const LineKind* kind = find_line_kind(lines.kind);
        out += "\n# a line, its kind and design; a character per tile: # where it is, a dot where it is not\nlines " + lines.kind;
        if (kind && lines.design >= 0 && lines.design < static_cast<int>(kind->designs.size())) out += std::string(" ") + kind->designs[static_cast<std::size_t>(lines.design)];
        out += "\n";
        for (int j = 0; j < spec.H; ++j) {
            for (int i = 0; i < spec.W; ++i) out += lines.on[static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(i)] ? '#' : '.';
            out += '\n';
        }
    }
    return out;
}

const std::vector<std::string>& sample_names() {
    static const std::vector<std::string> names = {"coast", "raised", "village", "badlands", "woods", "maze", "town", "walled", "winter", "works", "station", "mine", "side", "cave"};
    return names;
}

bool sample_map(std::string_view name, uint64_t seed, MapSpec& spec) {
    spec = MapSpec{};
    spec.seed = seed;
    spec.weather = 1;
    const auto layer = [&](const char* stack, const TileMap& m) {
        spec.W = m.W;
        spec.H = m.H;
        spec.layers.push_back({stack, m.ground});
    };
    if (name == "side" || name == "cave") {
        spec.view = View::side;
        const SideMaps maps = name == "side" ? side_maps(seed, staging_of(spec)) : cave_maps(seed, staging_of(spec));
        layer("wall", maps.wall);
        layer("side", maps.terrain);
        layer("platform", maps.platform);
        return true;
    }
    const Staging g = staging_of(spec);
    if (name == "coast") layer("top", top_map(seed, g));
    else if (name == "raised") layer("raised", raised_map(seed, g));
    else if (name == "village") {
        layer("village", village_map(seed, g));
        spec.lines = village_lines(seed, g);
    }
    else if (name == "badlands") layer("badlands", badlands_map(seed, g));
    else if (name == "woods") layer("woods", woods_map(seed, g));
    else if (name == "maze") layer("woods", maze_map(seed, g));
    else if (name == "town") {
        layer("town", town_map(seed, g));
        spec.buildings = town_buildings(seed, g);
        spec.objects = town_objects(seed, g);
        spec.lines = town_lines(seed, g);
    }
    else if (name == "winter") layer("winter", winter_map(seed, g));
    else if (name == "works") {
        layer("works", works_map(seed, g));
        spec.buildings = works_buildings(seed, g);
        spec.objects = works_objects(seed, g);
        spec.lines = works_lines(seed, g);
        spec.poles = works_poles(seed, g);
    } else if (name == "station") {
        layer("station", station_map(seed, g));
        spec.buildings = station_buildings(seed, g);
        spec.objects = station_objects(seed, g);
        spec.lines = station_lines(seed, g);
    } else if (name == "mine") {
        layer("badlands", mine_map(seed, g));
        spec.lines = mine_lines(seed, g);
        spec.poles = mine_poles(seed, g);
    } else if (name == "walled") {
        layer("town", walled_map(seed, g));
        spec.buildings = walled_buildings(seed, g);
    }
    else return false;
    return true;
}

// ================================================================ baking ==

namespace {

// The detail layer of a map: scattered over the grounds of its main layer,
// and clear of its buildings, their shadows and their steps, of every pixel
// that its objects draw (with their shadows and steam, in any frame), of the
// tiles of its lines, and of the feet of its poles.
std::vector<Placed> things_of(const MapSpec& spec, const DetailSet& set, Tiler& tiler, const TileMap& m, const std::vector<Ground>& stack) {
    ScatterOptions so;
    so.density = spec.details;
    std::vector<Placed> placed = set.scatter(tiler.grounds(m), stack, spec.seed, so);
    std::vector<Box> keep_out = building_keep_out(spec.buildings, spec.seed, spec.tile);
    // the objects: every pixel they draw, in any frame, with their shadows
    const std::vector<uint8_t> objects = object_keep_out(map_objects(spec), spec.W, spec.H, tint_of(spec), spec.seed, spec.weather, spec.tile, map_inlets(spec));
    const int wide = spec.W * spec.tile, high = spec.H * spec.tile;
    for (const MapLines& lines : spec.lines)
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i)
                if (lines.on[static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(i)])
                    keep_out.push_back({i * spec.tile, j * spec.tile, (i + 1) * spec.tile, (j + 1) * spec.tile});
    for (const Box& b : pole_keep_out(spec.poles, spec.tile)) keep_out.push_back(b);
    const std::vector<Detail>& all = set.details();
    placed.erase(std::remove_if(placed.begin(), placed.end(),
                                [&](const Placed& p) {
                                    const Detail& d = all[static_cast<std::size_t>(p.detail)];
                                    const int x0 = p.x - d.foot_x, y0 = p.y - d.foot_y, x1 = x0 + d.image.width, y1 = y0 + d.image.height;
                                    for (const Box& r : keep_out)
                                        if (x0 < r.x1 && r.x0 < x1 && y0 < r.y1 && r.y0 < y1) return true;
                                    if (!spec.objects.empty())
                                        for (int y = std::max(0, y0); y < std::min(high, y1); ++y)
                                            for (int x = std::max(0, x0); x < std::min(wide, x1); ++x)
                                                if (objects[static_cast<std::size_t>(y) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(x)]) return true;
                                    return false;
                                }),
                 placed.end());
    return placed;
}

// Does anything lie in layers over the ground of a map (lines, what stands, poles)? Then its things are drawn after them all.
bool stands_over(const MapSpec& spec) { return !spec.buildings.empty() || !spec.objects.empty() || !spec.lines.empty() || !spec.poles.empty(); }

// A line of a map as the baker draws it: its look, and its grid with the fittings that the automaton chooses.
LineLook look_of(const MapSpec& spec, std::size_t k) {
    LineLook look;
    look.kind = spec.lines[k].kind;
    look.design = spec.lines[k].design;
    look.tint = tint_of(spec);
    look.weather = spec.weather;
    look.tile = spec.tile;
    look.seed = spec.seed;
    return look;
}

}  // namespace

LineGrid line_grid(const MapSpec& spec, std::size_t k) {
    LineGrid g(spec.W, spec.H);
    if (spec.lines[k].on.size() == g.on.size()) g.on = spec.lines[k].on;  // (a line of another size than the map has no tiles)
    if (!spec.objects.empty()) {
        // an end of a pipe or a conduit beside an object that takes such a line runs on into it: straight on, else east,
        // south, west, north
        const std::string& line = spec.lines[k].kind;
        // (the objects as they are placed: a thing of a record, or of the map's craft, takes the lines its record says)
        const std::vector<Building> placed = map_objects(spec);
        const auto takes = [&](int i, int j) {
            for (const Building& b : placed)
                if (object_takes(b, line) && i >= b.x && i < b.x + b.w && j >= b.y && j < b.y + b.h) return true;
            return false;
        };
        static const int kDx[4] = {0, 1, 0, -1}, kDy[4] = {-1, 0, 1, 0};  // the sides N, E, S, W: the bits 1, 2, 4, 8 of a mask
        for (int j = 0; j < g.H; ++j)
            for (int i = 0; i < g.W; ++i) {
                if (!g.at(i, j)) continue;
                int neighbours = 0, from = 0;
                for (int s = 0; s < 4; ++s)
                    if (g.at(i + kDx[s], j + kDy[s])) ++neighbours, from = s;
                if (neighbours != 1) continue;
                for (const int s : {(from + 2) % 4, 1, 2, 3, 0})
                    if (s != from && takes(i + kDx[s], j + kDy[s])) {
                        g.into[static_cast<std::size_t>(j) * g.W + i] = static_cast<uint8_t>(1u << s);
                        break;
                    }
            }
    }
    const LineKind* kind = find_line_kind(spec.lines[k].kind);
    if (kind) fit_fittings(g, *kind, spec.seed, k);
    return g;
}

std::vector<ObjectInlet> map_inlets(const MapSpec& spec) {
    std::vector<ObjectInlet> out;
    if (spec.objects.empty()) return out;
    for (std::size_t k = 0; k < spec.lines.size(); ++k) {
        const LineSection sec = line_section(spec.lines[k].kind, spec.tile);
        if (sec.half <= 0) continue;
        const LineGrid g = line_grid(spec, k);
        for (int j = 0; j < g.H; ++j)
            for (int i = 0; i < g.W; ++i) {
                const uint8_t into = g.into[static_cast<std::size_t>(j) * static_cast<std::size_t>(g.W) + static_cast<std::size_t>(i)];
                if (into) out.push_back({i, j, into, spec.lines[k].kind, spec.lines[k].design});
            }
    }
    return out;
}

Image render_map(const MapSpec& spec, int frame) {
    const Staging g = staging_of(spec);
    const Tint tint = tint_of(spec);
    const int main = spec.details > 0 ? main_layer(spec) : -1;
    Image img;
    img.resize(spec.W * g.T, spec.H * g.T);
    std::vector<Placed> placed;
    std::unique_ptr<DetailSet> set;
    for (std::size_t l = 0; l < spec.layers.size(); ++l) {
        const std::vector<Ground> stack = weathered(stack_of(spec.layers[l].stack), spec.weather);
        const TileMap m = tile_map(spec, l);
        Tiler tiler(stack, g, tint, spec.seed);
        over(img, tiler.render(m, frame));
        if (static_cast<int>(l) != main) continue;
        set = std::make_unique<DetailSet>(spec.view, tint, spec.seed, g.T);
        placed = things_of(spec, *set, tiler, m, stack);
        if (!stands_over(spec)) set->draw(img, placed);
    }
    for (std::size_t k = 0; k < spec.lines.size(); ++k) {
        const LineDrawer drawer(look_of(spec, k));
        over(img, drawer.draw(line_grid(spec, k), frame));
    }
    if (!spec.buildings.empty() || !spec.objects.empty())
        over(img, draw_standing(spec.buildings, map_objects(spec), spec.W, spec.H, tint, spec.seed, spec.weather, frame, spec.tile, map_inlets(spec)));
    if (!spec.poles.empty()) over(img, draw_poles(spec.poles, spec.W, spec.H, tint, spec.seed, spec.weather, spec.tile));
    if (set && stands_over(spec)) set->draw(img, placed);
    return img;
}

namespace {

// What is drawn whole (what stands, the poles) in every frame of its
// loop, cut into the tiles of a layer: places that look alike in every
// frame share a tile, and a place where nothing moves has one frame. Frame
// 0 of every tile first, in the order they were met; then the other frames
// of those that move. `loop` grows to the longest loop of a tile.
BakedLayer cut_whole(const std::vector<Image>& pics, int W, int H, int T, const char* name, int& loop) {
    const int frames = static_cast<int>(pics.size());
    BakedLayer layer;
    layer.name = name;
    layer.whole = true;
    std::map<std::vector<uint64_t>, int> number;
    std::vector<std::vector<Image>> looks;  // per tile: its frames
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) {
            std::vector<Image> look;
            bool shows = false, moves = false;
            for (int f = 0; f < frames; ++f) {
                look.push_back(cut(pics[static_cast<std::size_t>(f)], i * T, j * T, T, T));
                shows = shows || !blank(look.back());
                moves = moves || look.back().rgba != look.front().rgba;
            }
            if (!shows) {
                layer.index.push_back(-1);
                continue;
            }
            if (!moves) look.resize(1);
            std::vector<uint64_t> key;
            for (const Image& img : look) key.push_back(image_hash(img));
            const auto found = number.find(key);
            if (found != number.end()) {
                layer.index.push_back(found->second);
                continue;
            }
            const int k = static_cast<int>(looks.size());
            number.emplace(key, k);
            looks.push_back(std::move(look));
            layer.index.push_back(k);
        }
    int cells = static_cast<int>(looks.size());
    for (std::size_t k = 0; k < looks.size(); ++k) {
        BakedTile tile;
        tile.cells.push_back(static_cast<int>(k));
        for (std::size_t f = 1; f < looks[k].size(); ++f) tile.cells.push_back(cells++);
        loop = std::max(loop, static_cast<int>(tile.cells.size()));
        layer.tiles.push_back(tile);
    }
    layer.columns = 8;
    while (layer.columns < 64 && layer.columns * layer.columns < cells) ++layer.columns;
    layer.sheet.resize(layer.columns * T, std::max(1, (cells + layer.columns - 1) / layer.columns) * T);
    for (std::size_t k = 0; k < looks.size(); ++k)
        for (std::size_t f = 0; f < looks[k].size(); ++f) {
            const int c = layer.tiles[k].cells[f];
            blit(layer.sheet, looks[k][f], (c % layer.columns) * T, (c / layer.columns) * T);
        }
    return layer;
}

}  // namespace

Baked bake(const MapSpec& spec) {
    Baked b;
    b.view = spec.view;
    b.W = spec.W;
    b.H = spec.H;
    b.biome = spec.biome;
    b.seed = spec.seed;
    b.style = spec.style;
    b.mix = spec.mix;
    b.freedom = spec.freedom;
    b.architecture = spec.architecture;
    b.architecture_number = std::max(0, map_architecture(spec));
    b.weather = spec.weather;
    const Staging g = staging_of(spec);
    b.T = g.T;
    b.codes = g.codes;
    const int T = g.T;
    const Tint tint = tint_of(spec);
    b.tint = tint;
    const int main = spec.details > 0 ? main_layer(spec) : -1;
    for (std::size_t l = 0; l < spec.layers.size(); ++l) {
        const std::vector<Ground> stack = weathered(stack_of(spec.layers[l].stack), spec.weather);
        const TileMap m = tile_map(spec, l);
        Tiler tiler(stack, g, tint, spec.seed);
        BakedLayer layer;
        layer.name = spec.layers[l].stack;
        int same = 0;
        for (std::size_t k = 0; k < l; ++k) same += spec.layers[k].stack == spec.layers[l].stack;
        if (same > 0) layer.name += std::to_string(same + 1);
        for (const Ground& ground : stack) layer.grounds.push_back(name_of(ground));
        // The tiles the map needs, each once, sorted by the grounds at their corners. A tile that shows
        // nothing in any frame (air, in a side view) is not baked: its places hold -1.
        std::vector<TileId> ids;
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) ids.push_back(tile_id(m, i, j));
        const auto rank = [](const TileId& id) {
            uint64_t r = 0;
            for (int c = 0; c < 4; ++c) r = (r << 8) | id.ground[c];
            for (int c = 0; c < 4; ++c) r = (r << 4) | id.code[c];
            return (r << 4) | id.variant;
        };
        std::sort(ids.begin(), ids.end(), [&](const TileId& a, const TileId& c) { return rank(a) < rank(c); });
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        // Frame 0 of every tile first, in that order; then the other frames of those that move.
        std::map<uint64_t, int> number;
        for (const TileId& id : ids) {
            bool shows = false;
            for (int f = 0; f < frames_of(stack, id) && !shows; ++f) shows = !blank(tiler.tile(id, f));
            const int k = static_cast<int>(layer.tiles.size());
            number[id.key()] = shows ? k : -1;
            if (shows) layer.tiles.push_back({id, {k}});
        }
        int cells = static_cast<int>(layer.tiles.size());
        for (BakedTile& tile : layer.tiles) {
            for (int f = 1; f < frames_of(stack, tile.id); ++f) tile.cells.push_back(cells++);
            b.frames = std::max(b.frames, static_cast<int>(tile.cells.size()));  // the loop of the map: the longest of its tiles
        }
        layer.columns = 8;
        while (layer.columns < 64 && layer.columns * layer.columns < cells) ++layer.columns;
        layer.sheet.resize(layer.columns * T, std::max(1, (cells + layer.columns - 1) / layer.columns) * T);  // one row at least: a picture to write
        for (const BakedTile& tile : layer.tiles)
            for (std::size_t f = 0; f < tile.cells.size(); ++f)
                blit(layer.sheet, tiler.tile(tile.id, static_cast<int>(f)), (tile.cells[f] % layer.columns) * T, (tile.cells[f] / layer.columns) * T);
        for (int j = 0; j < m.H; ++j)
            for (int i = 0; i < m.W; ++i) layer.index.push_back(number[tile_id(m, i, j).key()]);
        b.layers.push_back(std::move(layer));
        if (static_cast<int>(l) != main) continue;

        // The detail layer, scattered over the grounds of this layer.
        const DetailSet set(spec.view, tint, spec.seed, g.T);
        const std::vector<Placed> placed = things_of(spec, set, tiler, m, stack);
        if (placed.empty()) continue;
        b.things_after = static_cast<int>(l);
        // The things used, in the order of the set, on shelves: left to right, a new shelf when one is full.
        const std::vector<Detail>& details = set.details();
        std::vector<int> thing_of(details.size(), -1);
        for (const Placed& p : placed) thing_of[static_cast<std::size_t>(p.detail)] = 0;
        const int kShelf = 256;
        int x = 0, y = 0, shelf = 0, width = 0;
        for (std::size_t d = 0; d < details.size(); ++d) {
            if (thing_of[d] < 0) continue;
            const Detail& detail = details[d];
            if (x > 0 && x + detail.image.width > kShelf) {
                x = 0;
                y += shelf + 1;
                shelf = 0;
            }
            thing_of[d] = static_cast<int>(b.thing.size());
            b.thing.push_back({detail.kind, x, y, detail.image.width, detail.image.height, detail.foot_x, detail.foot_y, detail.flat});
            x += detail.image.width + 1;
            shelf = std::max(shelf, detail.image.height);
            width = std::max(width, x - 1);
        }
        b.things.resize(width, y + shelf);
        for (std::size_t d = 0; d < details.size(); ++d)
            if (thing_of[d] >= 0) blit(b.things, details[d].image, b.thing[static_cast<std::size_t>(thing_of[d])].x, b.thing[static_cast<std::size_t>(thing_of[d])].y);
        for (const Placed& p : placed) b.placed.push_back({thing_of[static_cast<std::size_t>(p.detail)], p.x, p.y});
    }
    // The lines, each a layer of its own tiles: every tile it needs once, in
    // the order of their shapes, fittings and patterns; then the other frames
    // of a line that moves.
    for (std::size_t k = 0; k < spec.lines.size(); ++k) {
        LineDrawer drawer(look_of(spec, k));
        const LineGrid grid = line_grid(spec, k);
        BakedLayer layer;
        layer.is_line = true;
        layer.kind = drawer.kind().name;
        layer.design = drawer.kind().designs[static_cast<std::size_t>(drawer.look().design)];
        layer.name = layer.kind;
        int same = 0;
        for (std::size_t q = 0; q < k; ++q) same += spec.lines[q].kind == spec.lines[k].kind;
        if (same > 0) layer.name += std::to_string(same + 1);
        std::vector<LineTile> found;
        for (int j = 0; j < grid.H; ++j)
            for (int i = 0; i < grid.W; ++i)
                if (grid.mask(i, j)) found.push_back(grid.tile(i, j));
        const auto key = [](const LineTile& t) { return (t.mask * 256 + t.variant) * 256 + t.pattern; };
        std::sort(found.begin(), found.end(), [&](const LineTile& a, const LineTile& c) { return key(a) < key(c); });
        found.erase(std::unique(found.begin(), found.end()), found.end());
        std::map<int, int> number;
        for (const LineTile& t : found) {
            number[key(t)] = static_cast<int>(layer.tiles.size());
            layer.tiles.push_back({TileId{}, {static_cast<int>(layer.tiles.size())}});
            layer.line.push_back(t);
        }
        int cells = static_cast<int>(layer.tiles.size());
        for (BakedTile& tile : layer.tiles) {
            for (int f = 1; f < drawer.frames(); ++f) tile.cells.push_back(cells++);
            b.frames = std::max(b.frames, static_cast<int>(tile.cells.size()));
        }
        layer.columns = 8;
        while (layer.columns < 64 && layer.columns * layer.columns < cells) ++layer.columns;
        layer.sheet.resize(layer.columns * T, std::max(1, (cells + layer.columns - 1) / layer.columns) * T);
        for (std::size_t t = 0; t < layer.tiles.size(); ++t)
            for (std::size_t f = 0; f < layer.tiles[t].cells.size(); ++f) {
                const int c = layer.tiles[t].cells[f];
                blit(layer.sheet, drawer.tile(layer.line[t], static_cast<int>(f)), (c % layer.columns) * T, (c / layer.columns) * T);
            }
        for (int j = 0; j < grid.H; ++j)
            for (int i = 0; i < grid.W; ++i) {
                const LineTile t = grid.tile(i, j);
                layer.index.push_back(t.mask ? number[key(t)] : -1);
            }
        b.layers.push_back(std::move(layer));
    }
    for (const Building& building : spec.buildings) b.buildings.push_back(settled(building, spec.seed));
    const std::vector<Building> objects = map_objects(spec);  // (the things of records among them placed: see craft.hpp)
    for (const Building& object : objects) b.objects.push_back(settled_object(object, spec.seed));
    if (!spec.buildings.empty() || !spec.objects.empty()) {
        // What stands, the buildings and the objects, drawn whole in every
        // frame of their loop and cut into tiles. Places that look alike in
        // every frame share a tile; a place where nothing moves has one frame.
        const int frames = standing_frames(spec.buildings, objects, tint, spec.seed);
        const std::vector<ObjectInlet> inlets = map_inlets(spec);
        std::vector<Image> pics;
        for (int f = 0; f < frames; ++f) pics.push_back(draw_standing(spec.buildings, objects, spec.W, spec.H, tint, spec.seed, spec.weather, f, spec.tile, inlets));
        b.layers.push_back(cut_whole(pics, spec.W, spec.H, T, "standing", b.frames));
    }
    if (!spec.poles.empty()) {
        // The poles and their wires, drawn whole and cut into tiles as the buildings are.
        b.poles = spec.poles;
        b.layers.push_back(cut_whole({draw_poles(spec.poles, spec.W, spec.H, tint, spec.seed, spec.weather, spec.tile)}, spec.W, spec.H, T, "poles", b.frames));
        b.layers.back().poles = true;
    }
    // the things are drawn after all the layers, clear of the lines, of what stands and of the poles
    if (b.things_after >= 0 && stands_over(spec)) b.things_after = static_cast<int>(b.layers.size()) - 1;
    return b;
}

int Baked::cell(std::size_t layer, int i, int j, int frame) const {
    const BakedLayer& of = layers[layer];
    const int k = of.index[static_cast<std::size_t>(j) * static_cast<std::size_t>(W) + static_cast<std::size_t>(i)];
    if (k < 0) return -1;
    const BakedTile& tile = of.tiles[static_cast<std::size_t>(k)];
    const int loop = static_cast<int>(tile.cells.size());
    return tile.cells[static_cast<std::size_t>(((frame % loop) + loop) % loop)];
}

Image Baked::picture(int frame) const {
    Image img;
    img.resize(W * T, H * T);
    std::vector<Image> cuts;
    for (const BakedThing& t : thing) cuts.push_back(cut(things, t.x, t.y, t.w, t.h));
    for (std::size_t l = 0; l < layers.size(); ++l) {
        const BakedLayer& of = layers[l];
        Image layer;
        layer.resize(W * T, H * T);
        for (int j = 0; j < H; ++j)
            for (int i = 0; i < W; ++i) {
                const int c = cell(l, i, j, frame);
                if (c >= 0) copy_rect(layer, i * T, j * T, of.sheet, (c % of.columns) * T, (c / of.columns) * T, T, T);
            }
        over(img, layer);
        if (static_cast<int>(l) != things_after) continue;
        for (const BakedPlaced& p : placed) {
            const BakedThing& t = thing[static_cast<std::size_t>(p.thing)];
            over_at(img, cuts[static_cast<std::size_t>(p.thing)], p.x - t.foot_x, p.y - t.foot_y);
        }
    }
    return img;
}

Image Baked::things_layer() const {
    Image img;
    img.resize(W * T, H * T);
    for (const BakedPlaced& p : placed) {
        const BakedThing& t = thing[static_cast<std::size_t>(p.thing)];
        over_at(img, cut(things, t.x, t.y, t.w, t.h), p.x - t.foot_x, p.y - t.foot_y);
    }
    return img;
}

}  // namespace spritegen::tiles
