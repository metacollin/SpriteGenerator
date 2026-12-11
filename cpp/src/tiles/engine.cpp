#include "spritegen/tiles/engine.hpp"

#include <cmath>

namespace spritegen::tiles {

bool canon_cover(const Ctx& c, const LayerDef& L, int bits, int x, int y) {
    const int cx = std::clamp(x, 0, c.T - 1), cy = std::clamp(y, 0, c.T - 1);
    if (!((bits >> corner_of(c, cx, cy)) & 1)) return false;
    if (L.thin > 0) {
        const double d = cy < c.T / 2 ? y + 0.5 : c.T - 0.5 - y;
        return std::fabs(d) < L.thin;
    }
    return true;
}

std::vector<uint8_t> layer_mask(const Ctx& c, int bits, const LayerDef& L, FeatureRng rng) {
    const int T = c.T;
    std::vector<uint8_t> m(static_cast<std::size_t>(T) * T);
    const auto canon = [&](int x, int y) { return static_cast<uint8_t>(canon_cover(c, L, bits, x, y)); };
    if (bits == 0 || bits == 15 || !L.organic || L.thin > 0) {
        for (int y = 0; y < T; ++y)
            for (int x = 0; x < T; ++x) m[static_cast<std::size_t>(y) * T + x] = canon(x, y);
        return m;
    }
    // wobble: smooth value noise on a coarse lattice (not periodic: it fades out at the band)
    const int cell = L.edge_cell * c.S, G = T / cell + 2;
    std::vector<double> lat(static_cast<std::size_t>(G) * G);
    for (double& v : lat) v = rng.range(-1.0, 1.0);
    const auto noise = [&](int x, int y) {
        const double fx = (x + 0.5) / cell, fy = (y + 0.5) / cell;
        const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        double tx = fx - ix, ty = fy - iy;
        tx = tx * tx * (3 - 2 * tx);
        ty = ty * ty * (3 - 2 * ty);
        const double a = lat[iy * G + ix], b = lat[iy * G + ix + 1], d = lat[(iy + 1) * G + ix], e = lat[(iy + 1) * G + ix + 1];
        return (a + (b - a) * tx) * (1 - ty) + (d + (e - d) * tx) * ty;
    };
    const double cv[4] = {double(bits & 1), double((bits >> 1) & 1), double((bits >> 2) & 1), double((bits >> 3) & 1)};
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * T + x;
            if (in_band(c, x, y)) {
                m[i] = canon(x, y);
                continue;
            }
            double u = (x + 0.5) / T, v = (y + 0.5) / T;
            u = u * u * (3 - 2 * u);
            v = v * v * (3 - 2 * v);
            const double sfield = cv[0] * (1 - u) * (1 - v) + cv[1] * u * (1 - v) + cv[2] * (1 - u) * v + cv[3] * u * v;
            const int d = std::min(std::min(x, T - 1 - x), std::min(y, T - 1 - y));
            const double win = std::clamp((d - c.band + 1) / (2.0 * c.S), 0.0, 1.0);
            m[i] = sfield + L.edge_amp * win * noise(x, y) >= 0.5;
        }
    // clean pixel clusters: no single-pixel spikes or pits (the band never changes)
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<uint8_t> b = m;
        for (int y = c.band; y < T - c.band; ++y)
            for (int x = c.band; x < T - c.band; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (dx || dy) n += m[static_cast<std::size_t>(y + dy) * T + x + dx];
                const int n4 = m[static_cast<std::size_t>(y - 1) * T + x] + m[static_cast<std::size_t>(y + 1) * T + x] +
                               m[static_cast<std::size_t>(y) * T + x - 1] + m[static_cast<std::size_t>(y) * T + x + 1];
                const std::size_t i = static_cast<std::size_t>(y) * T + x;
                if (m[i] && (n <= 2 || n4 <= 1)) b[i] = 0;
                if (!m[i] && (n >= 6 || n4 >= 3)) b[i] = 1;
            }
        m.swap(b);
    }
    return m;
}

const Fill& TileSet::fill(int mat, int variant, int frame) {
    const uint32_t k = static_cast<uint32_t>(mat) | (variant << 8) | (frame << 16);
    auto it = fills.find(k);
    if (it == fills.end()) it = fills.emplace(k, kFillFn[mat](c, variant, frame)).first;
    return it->second;
}

const TileData& TileSet::tile(const TileKey& key) {
    auto it = tiles.find(key.id());
    if (it != tiles.end()) return it->second;
    const int T = c.T;
    TileData t;
    // only layers present at a corner appear: the lowest is the ground,
    // each higher one covers the corners at or above it
    int lowest = std::min(std::min(key.c[0], key.c[1]), std::min(key.c[2], key.c[3]));
    if (stack[lowest].thin > 0) lowest = 0;  // a beam never fills the tile: the ground is what lies under it
    t.layer.assign(static_cast<std::size_t>(T) * T, static_cast<uint8_t>(lowest));
    const int n = static_cast<int>(stack.size());
    for (int k = lowest + 1; k < n; ++k) {
        if (key.c[0] != k && key.c[1] != k && key.c[2] != k && key.c[3] != k) continue;
        int bits = 0;
        for (int i = 0; i < 4; ++i)
            if (key.c[i] >= k) bits |= 1 << i;
        const FeatureRng rng(c.seed, salt("mask") + 1000003ULL * static_cast<uint64_t>(k) + 7919ULL * static_cast<uint64_t>(bits) +
                                         104729ULL * key.variant);
        const std::vector<uint8_t> m = layer_mask(c, bits, stack[k], rng);
        for (std::size_t i = 0; i < m.size(); ++i)
            if (m[i]) t.layer[i] = static_cast<uint8_t>(k);
    }
    t.shade.resize(t.layer.size());
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * T + x;
            t.shade[i] = fill(stack[t.layer[i]].mat, key.variant, key.frame).get(x, y);
        }
    t.final_shade = t.shade;
    t.deco.assign(t.layer.size(), 0);
    t.img.resize(T, T);
    // the layer at any pixel, also up to a band outside the tile (canonical there)
    const auto layer_at = [&](int xx, int yy) -> int {
        if (xx >= 0 && yy >= 0 && xx < T && yy < T) return t.layer[static_cast<std::size_t>(yy) * T + xx];
        int l = lowest;
        for (int k = lowest + 1; k < n; ++k) {
            if (key.c[0] != k && key.c[1] != k && key.c[2] != k && key.c[3] != k) continue;
            int bits = 0;
            for (int i = 0; i < 4; ++i)
                if (key.c[i] >= k) bits |= 1 << i;
            if (canon_cover(c, stack[k], bits, xx, yy)) l = k;
        }
        return l;
    };
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * T + x;
            const auto at = [&](int dx, int dy) -> int { return layer_at(x + dx, y + dy); };
            t.final_shade[i] = rim(t.layer[i], t.shade[i], c.seed + 31ULL * x + 977ULL * y + key.id(), at);
        }
    if (c.side) grass_cap(key, t, layer_at);
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * T + x;
            t.img.set(x, y, t.deco[i] ? pal.cap[t.deco[i] - 1] : pal.ramp[stack[t.layer[i]].mat][t.final_shade[i]]);
        }
    return tiles.emplace(key.id(), std::move(t)).first->second;
}

}  // namespace spritegen::tiles
