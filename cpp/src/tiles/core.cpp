#include "spritegen/tiles/core.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/palette.hpp"

namespace spritegen::tiles {

std::vector<uint8_t> ca_torus(std::vector<uint8_t> a, int W, int H, int steps,
                              const std::vector<uint8_t>* fixed) {
    std::vector<uint8_t> b(a.size());
    for (int s = 0; s < steps; ++s) {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (dx || dy) n += a[static_cast<std::size_t>(wrapi(y + dy, H)) * W + wrapi(x + dx, W)];
                const std::size_t i = static_cast<std::size_t>(y) * W + x;
                b[i] = a[i] ? n >= 4 : n > 5;
                if (fixed && (*fixed)[i]) b[i] = a[i];
            }
        a.swap(b);
    }
    return a;
}

// Organic patches for a fill. Variant 0 is the plain torus; other variants
// keep its border band and regrow the interior.
std::vector<uint8_t> ca_patches(const Ctx& c, const FeatureRng& base, int variant, double p, int steps) {
    const int T = c.T;
    const std::size_t n = static_cast<std::size_t>(T) * T;
    FeatureRng r0 = base.fork(0);
    std::vector<uint8_t> init(n);
    for (std::size_t i = 0; i < n; ++i) init[i] = r0.chance(p);
    std::vector<uint8_t> fin = ca_torus(init, T, T, steps);
    if (variant == 0) return fin;
    FeatureRng rv = base.fork(100 + static_cast<uint64_t>(variant));
    std::vector<uint8_t> fixed(n), st(n);
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * T + x;
            fixed[i] = in_band(c, x, y);
            const bool fresh = rv.chance(p);
            st[i] = fixed[i] ? fin[i] : fresh;
        }
    return ca_torus(st, T, T, steps, &fixed);
}

void stamp(Fill& f, const Motif& m, int x, int y, bool flip) {
    for (int j = 0; j < m.h; ++j)
        for (int i = 0; i < m.w; ++i) {
            const char ch = m.rows[j][flip ? m.w - 1 - i : i];
            if (ch != '.') f.at(x + i, y + j) = static_cast<uint8_t>(ch - '0');
        }
}

Cells voronoi(const Ctx& c, FeatureRng r, double min_dist, double stretch_x) {
    const int T = c.T;
    Cells v;
    v.T = T;
    for (int tries = 0; tries < 4000; ++tries) {
        const double x = r.range(0.0, T);
        const double y = r.range(0.0, T);
        bool ok = true;
        for (const auto& s : v.site) {
            double dx = std::fabs(x - s[0]), dy = std::fabs(y - s[1]);
            dx = std::min(dx, T - dx) / stretch_x;
            dy = std::min(dy, T - dy);
            ok = ok && dx * dx + dy * dy >= min_dist * min_dist;
        }
        if (ok) v.site.push_back({x, y});
    }
    v.n = static_cast<int>(v.site.size());
    v.id.assign(static_cast<std::size_t>(T) * T, 0);
    v.interior.assign(v.n, 1);
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            double best = 1e30;
            int bi = 0;
            for (int k = 0; k < v.n; ++k) {
                double dx = std::fabs(x + 0.5 - v.site[k][0]), dy = std::fabs(y + 0.5 - v.site[k][1]);
                dx = std::min(dx, T - dx) / stretch_x;
                dy = std::min(dy, T - dy);
                const double d = dx * dx + dy * dy;
                if (d < best) {
                    best = d;
                    bi = k;
                }
            }
            v.id[static_cast<std::size_t>(y) * T + x] = bi;
            // a cell is interior only if it stays clear of the band (one more pixel for its grout)
            if (std::min(std::min(x, T - 1 - x), std::min(y, T - 1 - y)) < c.band + 1) v.interior[bi] = 0;
        }
    return v;
}

uint32_t lch(double L, double C, double hdeg) {
    return lch_to_rgba(OkLch{std::clamp(L, 0.0, 1.0), std::max(0.0, C), hdeg / 360.0});
}

// moves a hue toward a target along the shorter arc, by at most `deg`
double hue_toward(double h, double target, double deg) {
    const double d = std::fmod(target - h + 540.0, 360.0) - 180.0;
    if (std::fabs(d) <= deg) return target;
    return h + (d > 0 ? deg : -deg);
}

std::vector<uint32_t> ramp5(double L, double C, double h, double contrast) {
    static const double dL[5] = {-0.29, -0.14, -0.05, 0.0, 0.10};
    static const double kC[5] = {0.75, 0.95, 1.0, 1.0, 0.85};
    static const double sh[5] = {34, 14, 5, 0, -14};
    std::vector<uint32_t> out(5);
    for (int i = 0; i < 5; ++i) {
        const double hue = sh[i] >= 0 ? hue_toward(h, 285, sh[i]) : hue_toward(h, 95, -sh[i]);
        out[i] = lch(L + dL[i] * contrast, C * kC[i], hue);
    }
    return out;
}

Palette make_palette(const Ctx& c) {
    FeatureRng r(c.seed, salt("tile_palette"));
    const double j1 = r.range(-1.0, 1.0);
    const double j2 = r.range(-1.0, 1.0);
    const double j3 = r.range(-1.0, 1.0);
    Palette p;
    if (c.biome == 0) {  // temperate
        p.ramp[kGrass] = ramp5(0.66, 0.150, 136 + 8 * j1);
        p.ramp[kDirt] = ramp5(0.56, 0.075, 55 + 6 * j2);
        p.ramp[kSand] = ramp5(0.84, 0.075, 88 + 5 * j2);
        p.ramp[kWater] = ramp5(0.62, 0.115, 240 + 8 * j3, 0.9);
        p.ramp[kCobble] = ramp5(0.66, 0.020, 255 + 20 * j3);
        p.ramp[kPlanks] = ramp5(0.64, 0.095, 70 + 5 * j1);
    } else {  // pine coast: blue-green grass, dark earth, teal water, warm stone
        p.ramp[kGrass] = ramp5(0.61, 0.115, 153 + 6 * j1);
        p.ramp[kDirt] = ramp5(0.50, 0.060, 42 + 6 * j2);
        p.ramp[kSand] = ramp5(0.80, 0.065, 78 + 5 * j2);
        p.ramp[kWater] = ramp5(0.56, 0.100, 218 + 8 * j3, 0.9);
        p.ramp[kCobble] = ramp5(0.63, 0.028, 62 + 15 * j3);
        p.ramp[kPlanks] = ramp5(0.55, 0.085, 46 + 5 * j1);
    }
    // flowers and shells: extras 5, 6
    p.ramp[kGrass].push_back(lch(0.95, 0.03, 95));               // 5 white petals
    p.ramp[kGrass].push_back(lch(0.82, 0.16, 85));               // 6 flower centre
    p.ramp[kGrass].push_back(lch(0.72, 0.15, 350 + 40 * j2));    // 7 pink / red petals
    p.ramp[kSand].push_back(lch(0.96, 0.02, 90));
    p.ramp[kWater].push_back(lch(0.95, 0.03, 200));  // foam / glint
    // side view
    p.ramp[kAir].assign(8, 0u);
    if (c.biome == 0) {
        p.ramp[kSoil] = ramp5(0.53, 0.078, 52 + 6 * j2);
        p.ramp[kDeep] = ramp5(0.44, 0.060, 44 + 6 * j2, 0.7);
        p.ramp[kRock] = ramp5(0.60, 0.030, 275 + 15 * j3);
        p.ramp[kBrick] = ramp5(0.56, 0.120, 33 + 5 * j1);
        p.ramp[kWood] = ramp5(0.63, 0.095, 68 + 5 * j1);
        p.ramp[kBgWall] = ramp5(0.38, 0.035, 285, 0.55);
        p.sky = lch(0.84, 0.050, 225);
    } else {
        p.ramp[kSoil] = ramp5(0.48, 0.060, 40 + 6 * j2);
        p.ramp[kDeep] = ramp5(0.40, 0.050, 34 + 6 * j2, 0.7);
        p.ramp[kRock] = ramp5(0.57, 0.035, 62 + 15 * j3);
        p.ramp[kBrick] = ramp5(0.50, 0.100, 25 + 5 * j1);
        p.ramp[kWood] = ramp5(0.55, 0.085, 46 + 5 * j1);
        p.ramp[kBgWall] = ramp5(0.34, 0.030, 250, 0.55);
        p.sky = lch(0.80, 0.045, 205);
    }
    p.cap = p.ramp[kGrass];
    return p;
}

const char* mat_name(int mat) {
    static const char* kNames[kMatCount] = {"grass", "dirt", "sand", "water", "cobble", "planks", "air",
                                            "soil",  "deep", "rock", "brick", "wood",   "bgwall"};
    return mat >= 0 && mat < kMatCount ? kNames[mat] : "?";
}

}  // namespace spritegen::tiles
