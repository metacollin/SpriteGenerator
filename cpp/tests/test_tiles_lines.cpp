// Tile generator checks for lines across tiles (see lines.hpp):
//  * lines_shapes: for every kind and design at 16, 24 and 32 pixels, mask 0 draws nothing and every other mask
//    draws something; the 16 shapes differ; an end draws a proper end at its node (a post, a cap, a buffer stop);
//    every fitting differs from the plain tile and from the others; what moves moves in every frame and comes
//    round in eight; a style, the weather and a frost change what is drawn
//  * lines_reach: the rule that keeps seams, piece by piece: a node draws inside its tile, its anti-aliasing
//    reaching no further than the tile; a run inside the two tiles of its edge; their shadows fall inside those
//    tiles; for every kind, design, size, two styles, three worlds, two weathers and every frame, and every
//    fitting and pattern of a straight tile
//  * lines_seams: maps of lines at random, put together from their tiles, are the lines drawn whole, pixel for
//    pixel (so every tile meets its neighbours across every edge), in every frame, at every size, for every kind and
//    design, in the classic style and two others, in four worlds and every weather, in the view of what stands and in
//    the first view; the cells of a static set are the tiles of the drawer, and its small maps from the sheet are the
//    maps drawn whole
//  * lines_fittings: the automaton puts fittings on straight tiles only, symmetric along each straight run,
//    on a few of them; the same seed gives the same fittings, another salt other ones
#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/rng.hpp"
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

long shown(const Image& img) {
    long n = 0;
    for (std::size_t i = 3; i < img.rgba.size(); i += 4) n += img.rgba[i] != 0;
    return n;
}

LineLook look_of(const LineKind& kind, int design, int T, int64_t style = 0, int biome = 0, int weather = 0) {
    LineLook look;
    look.kind = kind.name;
    look.design = design;
    look.tint = Tint{biome, 7, style};
    look.weather = weather;
    look.tile = T;
    look.seed = 7;
    return look;
}

// A line at random on a map of W x H tiles: runs and rings, every tile with a neighbour on it; its fittings by the automaton.
LineGrid random_line(int W, int H, uint64_t seed, const LineKind& kind) {
    LineGrid g(W, H);
    FeatureRng r(seed, salt("random_line"));
    const auto set = [&](int i, int j) {
        if (i >= 0 && j >= 0 && i < W && j < H) g.on[static_cast<std::size_t>(j) * W + i] = 1;
    };
    for (int k = 0; k < 6; ++k) {
        const bool across = r.chance(0.5);
        const int at = across ? r.below(H) : r.below(W), from = across ? r.below(W) : r.below(H);
        const int len = 2 + r.below(5);
        for (int t = from; t < from + len; ++t) across ? set(t, at) : set(at, t);
    }
    // a few tiles by themselves, so that every shape comes up, and a crossing
    for (int k = 0; k < W * H / 6; ++k) set(r.below(W), r.below(H));
    const int cx = 1 + r.below(W - 2), cy = 1 + r.below(H - 2);
    set(cx, cy), set(cx - 1, cy), set(cx + 1, cy), set(cx, cy - 1), set(cx, cy + 1);
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i)
            if (g.at(i, j) && !g.mask(i, j)) g.on[static_cast<std::size_t>(j) * W + i] = 0;
    fit_fittings(g, kind, seed);
    return g;
}

}  // namespace

TEST_SUITE(lines_shapes) {
    CHECK(line_kinds().size() == 6, "there are %zu kinds of line", line_kinds().size());
    for (const char* name : {"fence", "railing", "wall", "pipe", "conduit", "rails"}) CHECK(find_line_kind(name) != nullptr, "no kind of line called %s", name);
    CHECK(find_line_kind("hedge") == nullptr && find_line_design(*find_line_kind("fence"), "pickets") == 1 && find_line_design(*find_line_kind("fence"), "wire") < 0,
          "kinds and designs are found by name");
    for (const LineKind& kind : line_kinds())
        for (int design = 0; design < static_cast<int>(kind.designs.size()); ++design)
            for (const int T : tile_sizes()) {
                LineDrawer d(look_of(kind, design, T));
                const std::string what = std::string(kind.name) + "/" + kind.designs[static_cast<std::size_t>(design)] + " at " + std::to_string(T);
                CHECK(d.tile_size() == T && d.frames() == kind.frames && d.fittings() == static_cast<int>(kind.fittings.size()), "%s: its numbers", what.c_str());
                CHECK(shown(d.tile(LineTile{0, 0})) == 0, "%s: mask 0 draws something", what.c_str());
                std::set<uint64_t> looks;
                for (int m = 1; m < 16; ++m) {
                    const Image& t = d.tile(LineTile{static_cast<uint8_t>(m), 0});
                    CHECK(t.width == T && t.height == T && shown(t) > T, "%s: mask %d draws %ld pixels", what.c_str(), m, shown(t));
                    looks.insert(image_hash(t));
                }
                CHECK(looks.size() == 15, "%s: of the 15 shapes with a line, %zu differ", what.c_str(), looks.size());
                // an end is a proper end: its node draws something of its own (a post, a cap, a buffer stop)
                for (const uint8_t m : {kLineN, kLineE, kLineS, kLineW}) {
                    const LineDrawer::Piece p = d.piece(0, LineTile{m, 0});
                    long ink = 0;
                    for (const uint8_t v : p.ink) ink += v;
                    CHECK(ink >= T / 2, "%s: the end of mask %d draws %ld pixels at its node", what.c_str(), m, ink);
                }
                // fittings: each differs from the plain tile and from the others
                for (const uint8_t m : {static_cast<uint8_t>(kLineN | kLineS), static_cast<uint8_t>(kLineE | kLineW)}) {
                    std::set<uint64_t> fitted = {image_hash(d.tile(LineTile{m, 0}))};
                    for (int v = 1; v <= d.fittings(); ++v) fitted.insert(image_hash(d.tile(LineTile{m, static_cast<uint8_t>(v)})));
                    CHECK(static_cast<int>(fitted.size()) == d.fittings() + 1, "%s: mask %d with its %d fittings gives %zu tiles", what.c_str(), m, d.fittings(), fitted.size());
                    // a fitting on a tile that is not straight counts as none
                    CHECK(d.tile(LineTile{kLineN | kLineE, 1}).rgba == d.tile(LineTile{kLineN | kLineE, 0}).rgba, "%s: a corner takes a fitting", what.c_str());
                }
                // what moves moves in every frame, and comes round
                if (d.frames() > 1) {
                    std::set<uint64_t> frames;
                    for (int f = 0; f < d.frames(); ++f) frames.insert(image_hash(d.tile(LineTile{kLineE | kLineW, 0}, f)));
                    CHECK(static_cast<int>(frames.size()) == d.frames() && d.tile(LineTile{5, 0}, d.frames()).rgba == d.tile(LineTile{5, 0}, 0).rgba,
                          "%s: %zu different frames of %d; the loop comes round", what.c_str(), frames.size(), d.frames());
                }
                // the world: a style, the weather and a frost each change it
                LineDrawer styled(look_of(kind, design, T, 3)), old(look_of(kind, design, T, 0, 0, 2)), frost(look_of(kind, design, T, 0, find_biome("frost")));
                const LineTile cross{15, 0};
                CHECK(styled.tile(cross).rgba != d.tile(cross).rgba, "%s: style 3 draws the classic tile", what.c_str());
                CHECK(old.tile(cross).rgba != d.tile(cross).rgba || old.tile(LineTile{10, 0}).rgba != d.tile(LineTile{10, 0}).rgba, "%s: weather 2 changes nothing",
                      what.c_str());
                CHECK(frost.tile(cross).rgba != d.tile(cross).rgba, "%s: frost changes nothing", what.c_str());
            }
}

TEST_SUITE(lines_reach) {
    // The rule that keeps seams (see lines.hpp), piece by piece: what a node draws lies in its tile, at least as far
    // from its edges as the anti-aliasing reaches; what a run draws lies in its two tiles, as far from the others; the
    // shadows of both fall in their tiles. The pieces are drawn on 5 x 5 tiles, theirs in the middle.
    long pieces = 0;
    int broken = 0;
    for (const LineKind& kind : line_kinds())
        for (int design = 0; design < static_cast<int>(kind.designs.size()); ++design)
            for (const int T : tile_sizes())
                for (const int64_t style : {int64_t{0}, int64_t{3}})
                    for (const char* biome : {"temperate", "frost", "twilight"})
                        for (const int weather : {0, 2}) {
                            const LineDrawer d(look_of(kind, design, T, style, find_biome(biome), weather));
                            const int R = d.reach();
                            for (int f = 0; f < d.frames(); ++f) {
                                std::vector<std::pair<int, LineTile>> jobs = {{1, {}}, {2, {}}};
                                for (int m = 1; m < 16; ++m) jobs.push_back({0, LineTile{static_cast<uint8_t>(m), 0}});
                                for (int v = 1; v <= d.fittings(); ++v) jobs.push_back({0, LineTile{5, static_cast<uint8_t>(v)}}), jobs.push_back({0, LineTile{10, static_cast<uint8_t>(v)}});
                                for (int q = 1; q < d.patterns(); ++q)
                                    jobs.push_back({0, LineTile{5, 0, static_cast<uint8_t>(q)}}), jobs.push_back({0, LineTile{10, 0, static_cast<uint8_t>(q)}});
                                for (const auto& [run, tile] : jobs) {
                                    const LineDrawer::Piece p = d.piece(run, tile, f);
                                    const int x0 = 2 * T, y0 = 2 * T, x1 = 3 * T + (run == 1 ? T : 0), y1 = 3 * T + (run == 2 ? T : 0);
                                    long ink = 0, ink_out = 0, shade_out = 0;
                                    for (int y = 0; y < p.h; ++y)
                                        for (int x = 0; x < p.w; ++x) {
                                            const std::size_t k = static_cast<std::size_t>(y) * p.w + x;
                                            ink += p.ink[k];
                                            if (p.ink[k] && (x < x0 + R || x >= x1 - R || y < y0 + R || y >= y1 - R)) ++ink_out;
                                            if (p.shade[k] && (x < x0 || x >= x1 || y < y0 || y >= y1)) ++shade_out;
                                        }
                                    ++pieces;
                                    if (ink > 0 && ink_out == 0 && shade_out == 0) continue;
                                    const std::string piece = run == 1 ? "the run east" : (run == 2 ? "the run south" : "the node of mask " + std::to_string(tile.mask) +
                                                                                                                    (tile.variant ? " with fitting " + std::to_string(tile.variant) : "") +
                                                                                                                    (tile.pattern ? " in pattern " + std::to_string(tile.pattern) : ""));
                                    if (++broken <= 12)
                                        CHECK(false, "%s/%s at %d, style %d, %s, weather %d, frame %d: %s draws %ld pixels, %ld beyond its reach, %ld of shadow beyond its tiles",
                                              kind.name, kind.designs[static_cast<std::size_t>(design)], T, static_cast<int>(style), biome, weather, f, piece.c_str(), ink, ink_out,
                                              shade_out);
                                }
                            }
                        }
    CHECK(broken == 0 && pieces > 10000, "%d of %ld pieces break the rule", broken, pieces);
}

TEST_SUITE(lines_seams) {
    // every kind and design, every size, three styles, four worlds and every weather, both views, every frame: the map put
    // together from its tiles is the map drawn whole
    {
        long maps = 0;
        int broken = 0;
        for (const LineKind& kind : line_kinds())
            for (int design = 0; design < static_cast<int>(kind.designs.size()); ++design)
                for (const int T : tile_sizes())
                    for (const int64_t style : {int64_t{0}, int64_t{3}, int64_t{5}})
                        for (const char* biome : {"temperate", "autumn", "frost", "twilight"})
                            for (int weather = 0; weather < 3; ++weather)
                                for (const bool first : {false, true}) {
                                    LineLook look = look_of(kind, design, T, style, find_biome(biome), weather);
                                    look.first_view = first;
                                    LineDrawer d(look);
                                    const LineGrid g = random_line(9, 7, static_cast<uint64_t>(T * 7 + weather * 3 + design) + static_cast<uint64_t>(style), d.kind());
                                    for (int f = 0; f < d.frames(); ++f) {
                                        ++maps;
                                        const long diff = differing_pixels(d.assemble(g, f), d.draw(g, f));
                                        if (diff != 0 && ++broken <= 8)
                                            CHECK(false, "%s/%s at %d, style %d, %s, weather %d%s, frame %d: %ld pixels of the map from its tiles are not those of the map drawn whole",
                                                  kind.name, kind.designs[static_cast<std::size_t>(design)], T, static_cast<int>(style), biome, weather, first ? ", first view" : "", f,
                                                  diff);
                                    }
                                }
        CHECK(broken == 0 && maps > 2000, "%d of %ld maps of lines put together from their tiles are not the maps drawn whole", broken, maps);
    }
    for (const LineKind& kind : line_kinds())
        for (int design = 0; design < static_cast<int>(kind.designs.size()); ++design)
            for (const int T : tile_sizes())
                for (const int64_t style : {int64_t{0}, int64_t{5}}) {
                    LineDrawer d(look_of(kind, design, T, style, style ? find_biome("frost") : 0, style ? 2 : 1));
                    const std::string what = std::string(kind.name) + "/" + kind.designs[static_cast<std::size_t>(design)] + " at " + std::to_string(T) + ", style " +
                                             std::to_string(style);
                    // maps at random, from their tiles and drawn whole, in every frame; between them, every shape
                    unsigned masks = 0;
                    for (const uint64_t seed : {1ULL, 2ULL, 3ULL}) {
                        const LineGrid g = random_line(9, 7, seed * 31 + static_cast<uint64_t>(T), d.kind());
                        for (int j = 0; j < g.H; ++j)
                            for (int i = 0; i < g.W; ++i) masks |= 1u << g.mask(i, j);
                        for (int f = 0; f < d.frames(); ++f) {
                            const long diff = differing_pixels(d.assemble(g, f), d.draw(g, f));
                            CHECK(diff == 0, "%s, map %d, frame %d: %ld pixels of the map from its tiles are not those of the map drawn whole", what.c_str(),
                                  static_cast<int>(seed), f, diff);
                        }
                    }
                    CHECK(masks == 0xFFFFu, "%s: the maps show the shapes %04x, not all 16", what.c_str(), masks);
                    // a static set: its cells are the drawer's tiles
                    const LineSet set(d);
                    const Image sheet = set.sheet();
                    CHECK(sheet.width == 16 * T && sheet.height == set.rows() * T && set.rows() == d.frames() * set.cells_per_frame() / 16, "%s: the sheet is %d x %d",
                          what.c_str(), sheet.width, sheet.height);
                    int wrong = 0, cells = 0;
                    for (int c = 0; c < set.rows() * set.columns(); ++c) {
                        const LineSet::Cell at = set.at(c);
                        if (at.mask < 0) continue;
                        ++cells;
                        const LineTile t{static_cast<uint8_t>(at.mask), static_cast<uint8_t>(at.variant), static_cast<uint8_t>(at.pattern)};
                        Image cut;
                        cut.resize(T, T);
                        for (int y = 0; y < T; ++y) std::memcpy(cut.pixel(0, y), sheet.pixel((c % 16) * T, (c / 16) * T + y), static_cast<std::size_t>(T) * 4);
                        wrong += set.cell(t, at.frame) != c || cut.rgba != d.tile(t, at.frame).rgba;
                    }
                    CHECK(wrong == 0 && cells == d.frames() * (16 + 2 * d.fittings() + 2 * (d.patterns() - 1)), "%s: %d of %d cells of the set are not the tiles they say",
                          what.c_str(), wrong, cells);
                    CHECK(set.cell(LineTile{3, 1}) == -1 && set.cell(LineTile{5, static_cast<uint8_t>(d.fittings() + 1)}) == -1 &&
                              set.cell(LineTile{10, 0, static_cast<uint8_t>(d.patterns())}) == -1 && set.cell(LineTile{3, 0, 1}) == -1,
                          "%s: the set has cells it should not have", what.c_str());
                }
}

TEST_SUITE(lines_fittings) {
    for (const LineKind& kind : line_kinds()) {
        long straight = 0, fitted = 0;
        for (uint64_t seed = 1; seed <= 40; ++seed) {
            const LineGrid g = random_line(14, 10, seed, kind);
            for (int j = 0; j < g.H; ++j)
                for (int i = 0; i < g.W; ++i) {
                    const uint8_t v = g.variant[static_cast<std::size_t>(j) * g.W + i];
                    const uint8_t m = g.mask(i, j);
                    if (v) CHECK(straight_mask(m) && v <= kind.fittings.size(), "%s, seed %d: a fitting %d on a tile of mask %d", kind.name, static_cast<int>(seed), v, m);
                    if (!straight_mask(m)) continue;
                    ++straight;
                    fitted += v != 0;
                    // symmetric along its run: find the run and the tile's mirror in it
                    const int di = m == (kLineE | kLineW) ? 1 : 0, dj = 1 - di;
                    int a = 0, b = 0;
                    while (g.mask(i - (a + 1) * di, j - (a + 1) * dj) == m) ++a;
                    while (g.mask(i + (b + 1) * di, j + (b + 1) * dj) == m) ++b;
                    const int mi = i + (b - a) * di, mj = j + (b - a) * dj;
                    CHECK(g.variant[static_cast<std::size_t>(mj) * g.W + mi] == v, "%s, seed %d: the run through %d, %d is not symmetric", kind.name, static_cast<int>(seed), i, j);
                }
            LineGrid again = g, other = g;
            fit_fittings(again, kind, seed);
            fit_fittings(other, kind, seed, 1);
            CHECK(again.variant == g.variant, "%s, seed %d: the fittings change when chosen again", kind.name, static_cast<int>(seed));
            if (seed == 1 && straight > 20) CHECK(other.variant != g.variant, "%s: another salt gives the same fittings", kind.name);
        }
        CHECK(fitted > 0 && fitted * 3 < straight, "%s: %ld of %ld straight tiles have a fitting", kind.name, fitted, straight);
    }
}
