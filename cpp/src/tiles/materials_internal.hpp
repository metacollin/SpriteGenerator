// Tile generator: helpers shared by the material files (private).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/paint.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

// What a ramp is the colour of. The two worlds give every ramp its colour
// one by one; a palette painted over one of them says what becomes of each
// stuff: the grass turns, the water darkens, the stone stays as it is.
enum class Stuff {
    grass,   // green that turns with the seasons: lawn, turf, tufts, vines
    moss,    // green that stays: moss, lichen, lily pads
    water,
    white,   // foam and glints, white petals, shells
    earth,   // soil, dirt, clay
    sand,
    stone,   // cobbles, rock, pebbles, mortar, iron
    wood,    // boards, beams, roots
    straw,   // thatch, dry grass
    brick,
    bloom,   // petals and the hearts of flowers, the caps of toadstools
    litter,  // fallen leaves
    dye,     // the wool of the rugs
    glow,    // lava
    gloom,   // the wall in the background
    leaf,    // the foliage of trees, bushes and hedges: it turns with the seasons, and falls
    snow,    // snow that lies, and rime
    ice,
    metal,   // steel, iron, sheet metal, the plating of a hull
    rust,    // rust, copper, brass, verdigris
    count
};

// Which of the two worlds the palette of `t` is painted over: 0 or 1.
int world_of(const Tint& t);

// The ramp of a thing made of `stuff`, around the colour that it has in the
// world that the palette of `t` is painted over (see make_ramp).
Ramp ramp_of(const Tint& t, Stuff stuff, double L, double C, double hue_deg, double contrast = 1.0, double drift = 1.0);

// How much there is of a kind of thing in a biome, against the two worlds
// (see details.hpp).
struct Plenty {
    const char* kind;
    double times = 1;  // 1 as much, 0 none, 3 three times as much
    // Things lie in drifts: where a field that wanders over the map is high.
    // So much lower may the field be here (of 1024) and the kind still be
    // there: its drifts are wider, and with 1024 it is everywhere.
    int wider = 0;
};
Plenty plenty_of(const Tint& t, std::string_view kind);

// A shift of hue that belongs to a world: the same for every material that
// asks under the same name.
inline double hue_jitter(const Tint& t, const char* name, double degrees) {
    return FeatureRng(t.seed, salt(name)).range(-degrees, degrees);
}

// ----------------------------------------------------------------- style --
//
// What the drawing reads of a style (see style.hpp). With the classic style
// every rule below is the rule as it was, to the bit.

// The style a material is drawn in.
inline const Style& style_in(const Where& w) { return w.style ? *w.style : classic_style(); }

// Where a ramp of a mass of tone lies (sunlit grass, damp earth: a lightness,
// a chroma, a hue), `value`, that lies at `base` in the main ramp of its
// ground: as far from it as the style of the tint says (see
// Style::tone_spread).
inline double spread(const Tint& t, double base, double value) {
    const double k = style_of(t).tone_spread;
    return k == 1.0 ? value : base + (value - base) * k;
}

// Is a spot kept, of which a classic rule keeps `keep` of every `of` (a power
// of two) by bits of its id, `(low & (of - 1)) < keep`, when the style wants
// `times` as many of the kind? `fine` holds 8 more random bits, independent
// of `low`, for the shares in between. With times 1 it is the classic rule.
inline bool kept(uint64_t low, int keep, int of, double times, uint64_t fine) {
    const int64_t at = static_cast<int64_t>(low & static_cast<uint64_t>(of - 1));
    if (times == 1.0) return at < keep;
    return at * 256 + static_cast<int64_t>(fine & 255) < static_cast<int64_t>(keep * 256.0 * times + 0.5);
}

// The density of a field of blobs (a majority rule) that gathers a kind of
// small thing in drifts, for a style that wants `times` as many of it: the
// drifts spread as the density rises toward one half.
inline double drifts(double density, double times) {
    if (times == 1.0) return density;
    return std::clamp(density + 0.035 * std::clamp(detmath::log2(times), -1.5, 1.5), 0.36, 0.52);
}

// A field of the masses of tone of a ground (grass, earth, the floor of a
// forest): in the classic style a majority vote of ten steps; in another an
// annealing rule, run longer for larger and calmer masses (up to 40 steps)
// and shorter for smaller and busier ones (down to six).
inline Grid masses(Layout& L, uint64_t key, double density, const Style& st) {
    if (st.masses == 0) return L.blobs(key, life_rule("B5678/S45678"), density, 10);
    const double steps = st.masses > 0 ? 12 + 28 * st.masses : 12 + 6 * st.masses;
    return L.blobs(key, life_rule("B4678/S35678"), density, static_cast<int>(steps + 0.5));
}

// Reads a grid of a layout: around the torus, or 0 beyond the edge of an open one.
struct Read {
    bool wrap;
    uint8_t operator()(const Grid& g, int x, int y) const { return wrap ? g.get(x, y) : g.open(x, y); }
};

// Does the material show at (x, y)?
struct Cover {
    const Grid* grid;
    bool wrap;
    bool operator()(int x, int y) const { return !grid || (wrap ? grid->get(x, y) : grid->open(x, y)) != 0; }
};

// What a side-view material sees around a pixel: itself, open air, or
// something else.
struct Side {
    const Grid* cover;
    const Grid* air;
    bool wrap;
    bool mine(int x, int y) const { return !cover || (wrap ? cover->get(x, y) : cover->open(x, y)) != 0; }
    bool open(int x, int y) const { return air && (wrap ? air->get(x, y) : air->open(x, y)) != 0; }
    // How far the air is from (x, y), straight on in direction (dx, dy) and
    // through the material alone: 1 if the next pixel is air, 0 if there is
    // none within `cap` pixels.
    int to_air(int x, int y, int dx, int dy, int cap) const {
        for (int d = 1; d <= cap; ++d) {
            if (open(x + d * dx, y + d * dy)) return d;
            if (!mine(x + d * dx, y + d * dy)) return 0;
        }
        return 0;
    }
};

// one tone lighter or darker, on the same ramp
inline Ink toned(Ink ink, int delta) {
    ink.tone = Canvas::moved(ink.tone, delta);
    return ink;
}

inline int floor_div(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }

// The cell of the lattice of tiles moved by half a tile (cells centred on the
// corners of the map) that pixel (x, y) of a layout lies in, and where in it:
// (0, 0) is its top-left pixel. Its edges lie in the middle of tiles, where
// a straight border runs: a built floor that ends there is made of whole
// plates. The cell's own random value is that of its box (see
// Layout::box_id), which the corner in its middle decides.
struct CornerCell {
    int cx, cy;  // which cell
    int lx, ly;  // where in it: 0 to T - 1, for tiles of T pixels
};
inline CornerCell corner_cell(const Layout& L, int x, int y) {
    const int T = L.tile();
    const int wx = x + L.ox() + T / 2, wy = y + L.oy() + T / 2;
    const int cx = floor_div(wx, T), cy = floor_div(wy, T);
    return {cx, cy, wx - cx * T, wy - cy * T};
}
inline uint64_t corner_cell_id(Layout& L, uint64_t key, int x, int y) {
    const CornerCell c = corner_cell(L, x, y);
    return L.box_id(key, x - c.lx, y - c.ly, L.tile(), L.tile());
}

// --------------------------------------------------------------- weather --
//
// What the years do to a built surface. Where the damp stays, moss takes the
// joints, in cushions that swell out over what lies beside them: thin at
// their ends, fat in the middle. A worn surface (level 1) is damp on a
// quarter of it. An old one (level 2) is damp on half, and where the worn
// one had its moss, the moss has grown thick.
struct Weather {
    int level = 0;
    Grid damp;     // where moss may grow
    Grid swell;    // in a clump of moss: how deep the place lies inside the clump, 1 to 3
    Grid thick;    // old surfaces: where the moss has grown together
    Grid stain;    // away from the damp: where the surface is a tone darker
    Grid chance;   // a byte per pixel, for nibbled edges
    Grid speckle;  // a byte per pixel, for flecks
};

// `wide` holds the damp places of an old surface: half of it, in broad
// patches. The rest comes from the layout's products `key` to `key + 4`.
inline Weather weather_of(Layout& L, int level, const Grid& wide, uint64_t key) {
    Weather W;
    W.level = level;
    const int w = L.w(), h = L.h();
    const Read read{L.wrap()};
    const LifeRule anneal = life_rule("B4678/S35678");
    const Grid core = L.blobs(key, anneal, 0.5, 30);
    W.stain = L.blobs(key + 1, anneal, 0.5, 30);
    W.damp = Grid(w, h);
    W.thick = Grid(w, h);
    for (std::size_t i = 0; i < W.damp.v.size(); ++i) {
        W.damp.v[i] = wide.v[i] && (level >= 2 || core.v[i]);
        W.thick.v[i] = level >= 2 && wide.v[i] && core.v[i] && W.stain.v[i];
        W.stain.v[i] = W.stain.v[i] && !W.damp.v[i];
    }
    // Moss grows in clumps of the damp. How far it comes out of its joint is
    // how deep the place lies inside its clump.
    W.swell = L.blobs(key + 2, life_rule("B5678/S45678"), 0.5, 4);
    for (std::size_t i = 0; i < W.swell.v.size(); ++i) W.swell.v[i] = W.swell.v[i] && W.damp.v[i];
    for (int step = 1; step <= 2; ++step) {
        const Grid before = W.swell;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (read(before, x, y) == step && read(before, x - 1, y) >= step && read(before, x + 1, y) >= step &&
                    read(before, x, y - 1) >= step && read(before, x, y + 1) >= step)
                    W.swell.v[static_cast<std::size_t>(y) * w + x] = static_cast<uint8_t>(step + 1);
    }
    W.chance = L.noise(key + 3);
    W.speckle = L.noise(key + 4);
    return W;
}

// How far the moss comes out of its joint at cell i, in pixels: 0 if it
// stays in the joint, -1 if there is none.
inline int moss_reach(const Weather& W, std::size_t i) {
    if (W.swell.v[i] == 0) return W.thick.v[i] ? 0 : -1;
    const int far = W.swell.v[i] - 1;
    return W.thick.v[i] ? far + 1 : std::min(far, W.level >= 2 ? 2 : 1);
}

// Is cell i, `deep` pixels from its joint (0: in it), under moss that
// comes `far` out of the joint? The outermost pixels are nibbled, so that
// the edge of the moss is not a ruled line.
inline bool moss_at(const Weather& W, std::size_t i, int deep, int far) {
    return far >= 0 && (deep < far || (deep == far && (deep == 0 || W.chance.v[i] >= 56)));
}

// The tone of a pixel of moss: lit where the moss rises on the side of the
// light, dark where it falls away from it, flecked in between. A thin
// stretch lies at the bottom of its joint, in the dark (`under`: right
// below or beside what stands over the joint); and thick moss dips where a
// joint runs under it.
inline uint8_t moss_tone(bool lit, bool dark, bool joint, bool under, bool thick, int fleck) {
    if (lit && dark) return joint ? (under ? 3 : 4) : 5;
    if (lit) return 7;
    if (dark) return 3;
    if (joint && thick) return 4;
    return fleck < 40 ? 6 : (fleck > 208 ? 4 : 5);
}

// The green of the moss on built things.
inline Ramp moss_ramp(const Tint& t) {
    const double j = hue_jitter(t, "grass_hue", 6.0);
    return world_of(t) == 0 ? ramp_of(t, Stuff::moss, 0.570, 0.125, 124 + j, 1.0, 0.5) : ramp_of(t, Stuff::moss, 0.540, 0.095, 146 + j, 1.0, 0.5);
}

}  // namespace spritegen::tiles
