// Tile generator: shared basics. A wrap-around tile of tone indices, the
// tools that draw on it, palettes and the material fills.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "spritegen/rng.hpp"

namespace spritegen::tiles {

inline int wrapi(int a, int n) {
    a %= n;
    return a < 0 ? a + n : a;
}

struct Ctx {
    int T = 16;      // tile size in pixels
    int S = 1;       // T / 16: element sizes scale with it
    int band = 2;    // border band: identical in every variant of a tile
    int fband = 1;   // fills: detail elements keep this far from the tile border
    uint64_t seed = 1;
    int biome = 0;
    bool side = false;  // side view (platformer) instead of top-down
};

inline bool in_band(const Ctx& c, int x, int y) {
    return std::min(std::min(x, c.T - 1 - x), std::min(y, c.T - 1 - y)) < c.band;
}

// A T x T wrap-around tile of shade indices (0 darkest .. 4 lightest, 5+ extras).
struct Fill {
    int T = 0;
    std::vector<uint8_t> s;
    Fill() = default;
    Fill(int t, uint8_t v) : T(t), s(static_cast<std::size_t>(t) * t, v) {}
    uint8_t& at(int x, int y) { return s[static_cast<std::size_t>(wrapi(y, T)) * T + wrapi(x, T)]; }
    uint8_t get(int x, int y) const { return s[static_cast<std::size_t>(wrapi(y, T)) * T + wrapi(x, T)]; }
};

// ====================================================== torus tools ==

// The original generator's automaton on a wrap-around grid: a cell lives on
// with 4 or more neighbours and is born with 6 or more. Cells marked in
// `fixed` never change.
std::vector<uint8_t> ca_torus(std::vector<uint8_t> a, int W, int H, int steps,
                              const std::vector<uint8_t>* fixed = nullptr);

// Organic patches for a fill. Variant 0 is the plain torus; other variants
// keep its border band and regrow the interior.
std::vector<uint8_t> ca_patches(const Ctx& c, const FeatureRng& base, int variant, double p, int steps);

struct Motif {
    int w, h;
    const char* rows[6];  // '.' = leave; '0'..'9' = shade index
};

void stamp(Fill& f, const Motif& m, int x, int y, bool flip);

// Scatters `count` elements of size w x h inside the tile's interior (clear
// of the border band, so variants never disagree on the band) with a minimum
// spacing between all elements placed so far. draw(x, y, rng) paints one.
typedef std::vector<std::array<int, 2>> Spots;

template <class Draw>
void scatter(const Ctx& c, const FeatureRng& base, int count, int w, int h, double min_dist, Spots& placed, Draw draw) {
    const int T = c.T;
    const int nx = T - 2 * c.fband - w + 1, ny = T - 2 * c.fband - h + 1;
    if (nx < 1 || ny < 1) return;
    FeatureRng r = base.fork(1);
    for (int k = 0, tries = 0; k < count && tries < count * 40 + 40; ++tries) {
        const int x = c.fband + r.below(nx);
        const int y = c.fband + r.below(ny);
        const int cx = x + w / 2, cy = y + h / 2;
        bool ok = true;
        for (const auto& p : placed) {
            const int dx = cx - p[0], dy = cy - p[1];
            ok = ok && dx * dx + dy * dy >= min_dist * min_dist;
        }
        if (!ok) continue;
        placed.push_back({cx, cy});
        ++k;
        FeatureRng er = base.fork(5000 + static_cast<uint64_t>(tries));
        draw(x, y, er);
    }
}

// Voronoi cells on the torus (nearest site, wrap-around distance).
struct Cells {
    int T = 0, n = 0;
    std::vector<int> id;                       // per pixel
    std::vector<std::array<double, 2>> site;   // per cell
    std::vector<uint8_t> interior;             // per cell: no pixel in the band
    int at(int x, int y) const { return id[static_cast<std::size_t>(wrapi(y, T)) * T + wrapi(x, T)]; }
};

Cells voronoi(const Ctx& c, FeatureRng r, double min_dist, double stretch_x = 1.0);

// ========================================================== palette ==

uint32_t lch(double L, double C, double hdeg);

// moves a hue toward a target along the shorter arc, by at most `deg`
double hue_toward(double h, double target, double deg);

// Five shades, dark to light: 0 darkest (rims, deep shadow), 1 dark detail,
// 2 base-dark (tone patches), 3 base, 4 highlight. Shadows drift toward
// blue-violet and highlights toward yellow; saturation peaks in the middle.
std::vector<uint32_t> ramp5(double L, double C, double h, double contrast = 1.0);

enum Mat : int {
    kGrass, kDirt, kSand, kWater, kCobble, kPlanks,          // top-down
    kAir, kSoil, kDeep, kRock, kBrick, kWood, kBgWall,       // side view
    kMatCount
};

struct Palette {
    std::vector<uint32_t> ramp[kMatCount];
    std::vector<uint32_t> cap;  // grass on top of soil (side view)
    uint32_t sky = 0xFFE8C8A0u;
};

Palette make_palette(const Ctx& c);

// short lower-case name of a material ("grass", "bgwall", ...)
const char* mat_name(int mat);

// ============================================================ fills ==

constexpr int kVariants = 6;

FeatureRng variant_rng(const FeatureRng& base, int variant, uint64_t key);

// which variant a map position uses: calm tiles are the most common
int pick_variant(uint64_t h);

// fill of a material: (context, variant, animation frame)
typedef Fill (*FillFn)(const Ctx&, int, int);
extern const FillFn kFillFn[kMatCount];

}  // namespace spritegen::tiles
