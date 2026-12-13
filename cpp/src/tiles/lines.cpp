// Tile generator: lines across tiles (see lines.hpp). The kinds live in
// lines_standing.cpp and lines_flat.cpp; this file lists them, draws their
// pieces into tiles and maps, and lays out their fittings.
#include "spritegen/tiles/lines.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "lines_internal.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/scenes.hpp"
#include "spritegen/tiles/staged.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace line_detail {

void Pen::finish(bool fringe) {
    std::sort(core_.begin(), core_.end());
    core_.erase(std::unique(core_.begin(), core_.end()), core_.end());
    const auto mark = [&](int x, int y, uint8_t step) {
        const int bx = ox_ + x, by = oy_ + y;
        if (bx < 0 || by < 0 || bx >= b_->shade.w || by >= b_->shade.h) return;
        uint8_t& s = b_->shade.at(bx, by);
        s = std::max(s, step);
    };
    for (const P& p : core_) mark(p.x, p.y, 2);
    if (fringe)
        for (const P& p : core_)
            for (const P& q : {P{p.x + 1, p.y}, P{p.x, p.y + 1}})
                if (!std::binary_search(core_.begin(), core_.end(), q)) mark(q.x, q.y, 1);
    core_.clear();
}

Ramp wood_ramp(const Tint& t, int weather, double light) {
    const double j = hue_jitter(t, "planks_hue", 5.0);
    // new wood is the oak of the planks; it greys as it weathers
    static const double kL[3] = {0.560, 0.580, 0.600}, kC[3] = {0.080, 0.050, 0.022}, kH[3] = {62, 70, 80};
    static const double kL1[3] = {0.500, 0.520, 0.545}, kC1[3] = {0.070, 0.044, 0.020}, kH1[3] = {44, 52, 62};
    const int w = std::clamp(weather, 0, 2);
    return world_of(t) == 0 ? ramp_of(t, Stuff::wood, kL[w] + light, kC[w], kH[w] + j, 0.95) : ramp_of(t, Stuff::wood, kL1[w] + light, kC1[w], kH1[w] + j, 0.95);
}

Ramp snow_ramp(const Tint& t) { return snow_inks(t).ramps[0]; }

namespace {

const std::vector<const KindDef*>& defs() {
    static const std::vector<const KindDef*> all = {&fence_kind(), &railing_kind(), &wall_kind(), &pipe_kind(), &conduit_kind(), &rails_kind()};
    return all;
}

const KindDef* def_of(std::string_view name) {
    for (const KindDef* d : defs())
        if (name == d->info.name) return d;
    return nullptr;
}

// What a tile knows, or a map holds: a piece to draw.
struct PieceRef {
    int type;  // 0: the run south of tile (i, j); 1: the run east of it; 2: its node
    int i, j;
    LineTile t;  // of a node
};

}  // namespace

}  // namespace line_detail

using namespace line_detail;

// ================================================================= kinds ==

const std::vector<LineKind>& line_kinds() {
    static const std::vector<LineKind> all = [] {
        std::vector<LineKind> out;
        for (const KindDef* d : defs()) out.push_back(d->info);
        return out;
    }();
    return all;
}

const LineKind* find_line_kind(std::string_view name) {
    for (const LineKind& k : line_kinds())
        if (name == k.name) return &k;
    return nullptr;
}

int find_line_design(const LineKind& kind, std::string_view design) {
    for (std::size_t d = 0; d < kind.designs.size(); ++d)
        if (design == kind.designs[d]) return static_cast<int>(d);
    return -1;
}

// ================================================================ a grid ==

uint8_t LineGrid::mask(int i, int j) const {
    if (!at(i, j)) return 0;
    const std::size_t k = static_cast<std::size_t>(j) * W + i;
    return static_cast<uint8_t>((at(i, j - 1) ? kLineN : 0) | (at(i + 1, j) ? kLineE : 0) | (at(i, j + 1) ? kLineS : 0) | (at(i - 1, j) ? kLineW : 0) |
                                (k < into.size() ? into[k] : 0));
}

LineTile LineGrid::tile(int i, int j) const {
    LineTile t;
    t.mask = mask(i, j);
    if (t.mask && straight_mask(t.mask)) {
        const std::size_t k = static_cast<std::size_t>(j) * W + i;
        t.variant = variant[k];
        if (t.variant == 0 && k < pattern.size()) t.pattern = pattern[k];
    }
    return t;
}

void fit_fittings(LineGrid& grid, const LineKind& kind, uint64_t seed, uint64_t salt_value) {
    std::fill(grid.variant.begin(), grid.variant.end(), 0);
    grid.pattern.assign(grid.on.size(), 0);
    // the patterns of the middles of straight tiles: from the seed and the place of the tile alone
    if (kind.patterns > 1)
        for (int j = 0; j < grid.H; ++j)
            for (int i = 0; i < grid.W; ++i)
                if (straight_mask(grid.mask(i, j)))
                    grid.pattern[static_cast<std::size_t>(j) * grid.W + i] = static_cast<uint8_t>(
                        mix64(seed ^ mix64(salt("line_patterns") + salt_value * 0x9E3779B97F4A7C15ull) ^
                              mix64(static_cast<uint64_t>(i) * 0x10001ull + static_cast<uint64_t>(j) * 0x1000193ull)) %
                        static_cast<uint64_t>(kind.patterns));
    const int K = static_cast<int>(kind.fittings.size());
    if (K == 0) return;
    for (int dir = 0; dir < 2; ++dir) {
        // dir 0: runs from west to east (tiles of mask 10); dir 1: from north to south (mask 5)
        const uint8_t want = dir == 0 ? (kLineE | kLineW) : (kLineN | kLineS);
        const int di = dir == 0 ? 1 : 0, dj = 1 - di;
        for (int j = 0; j < grid.H; ++j)
            for (int i = 0; i < grid.W; ++i) {
                if (grid.mask(i, j) != want || grid.mask(i - di, j - dj) == want) continue;  // not the first tile of a run
                int n = 0;
                while (grid.mask(i + n * di, j + n * dj) == want) ++n;
                // rule 90 from a start that is its own mirror image: a row of n cells, nothing beyond its ends
                const uint64_t h = mix64(seed ^ mix64(salt("line_fittings") + salt_value * 0x9E3779B97F4A7C15ull) ^
                                         mix64(static_cast<uint64_t>(i) * 0x10001ull + static_cast<uint64_t>(j) * 0x1000193ull + static_cast<uint64_t>(dir)));
                std::vector<uint8_t> row(static_cast<std::size_t>(n), 0);
                for (int k = 0; k < (n + 1) / 2; ++k)
                    if ((h >> (k % 48)) & 1) row[static_cast<std::size_t>(k)] = row[static_cast<std::size_t>(n - 1 - k)] = 1;
                const int steps = 1 + static_cast<int>((h >> 52) % 3);
                for (int s = 0; s < steps; ++s) {
                    std::vector<uint8_t> next(row.size(), 0);
                    for (int k = 0; k < n; ++k) {
                        const int l = k > 0 ? row[static_cast<std::size_t>(k - 1)] : 0, r = k + 1 < n ? row[static_cast<std::size_t>(k + 1)] : 0;
                        next[static_cast<std::size_t>(k)] = static_cast<uint8_t>(l ^ r);
                    }
                    row = next;
                }
                // a live cell that stands alone carries a fitting; which one, the same at both ends of the run
                for (int k = 0; k < n; ++k) {
                    const bool alone = row[static_cast<std::size_t>(k)] && (k == 0 || !row[static_cast<std::size_t>(k - 1)]) &&
                                       (k + 1 == n || !row[static_cast<std::size_t>(k + 1)]);
                    if (!alone) continue;
                    const int from_end = std::min(k, n - 1 - k);
                    const int which = 1 + static_cast<int>(mix64(h ^ static_cast<uint64_t>(from_end + 1)) % static_cast<uint64_t>(K));
                    grid.variant[static_cast<std::size_t>(j + k * dj) * grid.W + static_cast<std::size_t>(i + k * di)] = static_cast<uint8_t>(which);
                }
            }
    }
}

// ============================================================ the drawer ==

struct LineDrawer::Impl {
    LineLook look;
    const KindDef* def = nullptr;
    LineCtx base;
    Inks inks;
    SmoothOptions smooth;
    uint32_t shadow = 0;
    int frames = 1;
    std::map<uint32_t, Image> tiles;

    explicit Impl(const LineLook& l) : look(l) {
        def = def_of(look.kind);
        if (!def) def = defs()[0];
        look.kind = def->info.name;
        const int n = static_cast<int>(def->info.designs.size());
        look.design = ((look.design % n) + n) % n;
        look.weather = std::clamp(look.weather, 0, 2);
        look.tile = is_tile_size(look.tile) ? look.tile : 32;
        const Staging g = staging_for(look.tile);
        base.S = Scale{look.tile};
        base.T = look.tile;
        base.R = g.smooth;
        base.weather = look.weather;
        base.design = look.design;
        base.seed = look.seed;
        base.V = look.first_view ? building_detail::hall_view() : building_detail::standing_view(look.tile);
        const std::string_view biome = biome_of(look.tint).name;
        base.snowy = biome == "frost";
        base.dusk = biome == "twilight";
        def->geometry(base);
        inks = def->inks(look.tint, look.design);
        // smoothed as the ground tiles are: as far as their staging allows, not at all at 16
        smooth.max_run = g.smooth - 1;
        smooth.min_run = std::min(smooth.min_run, 2 * smooth.max_run + 1);
        if (g.smooth < 2) smooth.mode = Smooth::none;
        shadow = thing_shadow(look.tint);
        frames = def->info.frames;
    }

    int wrap_frame(int frame) const { return ((frame % frames) + frames) % frames; }

    // Draws the pieces on a board whose pixel (0, 0) is pixel (x0, y0) of the world (tile (i, j) begins at (i T, j T)).
    void draw(Board& b, int x0, int y0, std::vector<PieceRef> pieces, int frame) const {
        std::stable_sort(pieces.begin(), pieces.end(), [](const PieceRef& a, const PieceRef& c) {
            if (a.type != c.type) return a.type < c.type;
            return a.j != c.j ? a.j < c.j : a.i < c.i;
        });
        LineCtx c = base;
        c.frame = wrap_frame(frame);
        const int T = c.T;
        for (const PieceRef& p : pieces) {
            Pen pen(b, c, p.i * T - x0, p.j * T - y0);
            if (p.type == 2) def->node(pen, p.t.mask, straight_mask(p.t.mask) ? p.t.variant : 0, p.t.pattern);
            else def->run(pen, p.type == 0);
            pen.finish();
        }
    }

    // The board as a picture: the ink in colour and smoothed, over its shadow.
    Image picture(const Board& b) const {
        const Image ink = render(b.ink, inks, smooth);
        Image out;
        out.resize(b.ink.w, b.ink.h);
        const uint32_t colour = shadow & 0x00FFFFFFu;
        for (int y = 0; y < b.shade.h; ++y)
            for (int x = 0; x < b.shade.w; ++x) {
                const uint8_t s = b.shade.get(x, y);
                if (s) out.set(x, y, colour | (static_cast<uint32_t>(s == 2 ? 92 : 46) << 24));
            }
        over(out, ink);
        return out;
    }

    // The pieces that a tile knows: its node and the runs across its edges.
    static std::vector<PieceRef> known(LineTile t) {
        std::vector<PieceRef> out;
        out.reserve(5);
        if (t.mask & kLineN) out.push_back({0, 0, -1, {}});
        if (t.mask & kLineS) out.push_back({0, 0, 0, {}});
        if (t.mask & kLineW) out.push_back({1, -1, 0, {}});
        if (t.mask & kLineE) out.push_back({1, 0, 0, {}});
        if (t.mask) out.push_back({2, 0, 0, t});
        return out;
    }

    LineTile normal(LineTile t) const {
        t.mask &= 15;
        const int K = static_cast<int>(def->info.fittings.size()), P = def->info.patterns;
        t.variant = straight_mask(t.mask) && K > 0 ? static_cast<uint8_t>(t.variant % (K + 1)) : 0;
        t.pattern = straight_mask(t.mask) && t.variant == 0 && P > 1 ? static_cast<uint8_t>(t.pattern % P) : 0;
        return t;
    }
};

LineDrawer::LineDrawer(const LineLook& look) : impl_(std::make_unique<Impl>(look)) {}
LineDrawer::~LineDrawer() = default;

const LineKind& LineDrawer::kind() const { return impl_->def->info; }
const LineLook& LineDrawer::look() const { return impl_->look; }
int LineDrawer::tile_size() const { return impl_->base.T; }
int LineDrawer::frames() const { return impl_->frames; }
int LineDrawer::fittings() const { return static_cast<int>(impl_->def->info.fittings.size()); }
int LineDrawer::patterns() const { return impl_->def->info.patterns; }
int LineDrawer::reach() const { return impl_->base.R; }

const Image& LineDrawer::tile(LineTile t, int frame) {
    t = impl_->normal(t);
    const int f = impl_->wrap_frame(frame);
    const uint32_t key = static_cast<uint32_t>(t.mask) | (static_cast<uint32_t>(t.variant) << 4) | (static_cast<uint32_t>(t.pattern) << 8) | (static_cast<uint32_t>(f) << 12);
    const auto found = impl_->tiles.find(key);
    if (found != impl_->tiles.end()) return found->second;
    const int T = impl_->base.T;
    Board b(3 * T, 3 * T);
    impl_->draw(b, -T, -T, Impl::known(t), f);
    const Image all = impl_->picture(b);
    Image img;
    img.resize(T, T);
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) img.set(x, y, all.get(T + x, T + y));
    return impl_->tiles.emplace(key, std::move(img)).first->second;
}

Image LineDrawer::draw(const LineGrid& grid, int frame) const {
    const int T = impl_->base.T;
    std::vector<PieceRef> pieces;
    // the tiles that an end runs on into: the run across that edge is drawn whole, as the end's tile draws it, and the
    // tile beyond it (no tile of the line) is left empty, as a line put together from its tiles leaves it
    std::vector<uint8_t> beyond(static_cast<std::size_t>(grid.W) * static_cast<std::size_t>(grid.H), 0);
    for (int j = 0; j < grid.H; ++j)
        for (int i = 0; i < grid.W; ++i) {
            if (!grid.at(i, j)) continue;
            if (grid.at(i, j + 1)) pieces.push_back({0, i, j, {}});
            if (grid.at(i + 1, j)) pieces.push_back({1, i, j, {}});
            const LineTile t = impl_->normal(grid.tile(i, j));
            if (t.mask) pieces.push_back({2, i, j, t});
            const std::size_t k = static_cast<std::size_t>(j) * grid.W + i;
            const uint8_t into = k < grid.into.size() ? grid.into[k] : 0;
            if (!into) continue;
            const int bi = i + ((into & kLineE) ? 1 : (into & kLineW) ? -1 : 0), bj = j + ((into & kLineS) ? 1 : (into & kLineN) ? -1 : 0);
            if (into & kLineS) pieces.push_back({0, i, j, {}});
            if (into & kLineE) pieces.push_back({1, i, j, {}});
            if (into & kLineN) pieces.push_back({0, i, j - 1, {}});
            if (into & kLineW) pieces.push_back({1, i - 1, j, {}});
            if (bi >= 0 && bj >= 0 && bi < grid.W && bj < grid.H) beyond[static_cast<std::size_t>(bj) * grid.W + bi] = 1;
        }
    Board b((grid.W + 2) * T, (grid.H + 2) * T);
    impl_->draw(b, -T, -T, pieces, frame);
    const Image all = impl_->picture(b);
    Image img;
    img.resize(grid.W * T, grid.H * T);
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (!beyond[static_cast<std::size_t>(y / T) * grid.W + static_cast<std::size_t>(x / T)]) img.set(x, y, all.get(T + x, T + y));
    return img;
}

Image LineDrawer::assemble(const LineGrid& grid, int frame) {
    const int T = impl_->base.T;
    Image img;
    img.resize(grid.W * T, grid.H * T);
    for (int j = 0; j < grid.H; ++j)
        for (int i = 0; i < grid.W; ++i) {
            const LineTile t = grid.tile(i, j);
            if (t.mask) blit(img, tile(t, frame), i * T, j * T);
        }
    return img;
}

LineDrawer::Piece LineDrawer::piece(int run, LineTile node, int frame) const {
    // on a board of 5 x 5 tiles, the piece's tile in the middle; the board holds a mark everywhere, so that
    // what the piece takes away (back to no colour) shows as well as what it draws
    const int T = impl_->base.T;
    Board b(5 * T, 5 * T);
    const Ink mark{1, 0, 77};
    std::fill(b.ink.px.begin(), b.ink.px.end(), mark);
    std::vector<PieceRef> one;
    if (run == 1 || run == 2) one.push_back({run == 2 ? 0 : 1, 0, 0, {}});
    else one.push_back({2, 0, 0, impl_->normal(node)});
    impl_->draw(b, -2 * T, -2 * T, one, frame);
    Piece p;
    p.w = 5 * T;
    p.h = 5 * T;
    for (std::size_t k = 0; k < b.ink.px.size(); ++k) {
        p.ink.push_back(!(b.ink.px[k] == mark));
        p.shade.push_back(b.shade.v[k] != 0);
    }
    return p;
}

}  // namespace spritegen::tiles
