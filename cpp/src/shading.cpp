#include "spritegen/shading.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/detmath.hpp"
#include "spritegen/features.hpp"
#include "spritegen/model.hpp"
#include "spritegen/noise.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/rng.hpp"

namespace spritegen {

namespace {

constexpr double kInf = 1e20;

void edt_1d(const double* f, int n, double* d, int* v, double* z) {
    int k = 0;
    v[0] = 0;
    z[0] = -kInf;
    z[1] = kInf;
    for (int q = 1; q < n; ++q) {
        double s;
        for (;;) {
            const int p = v[k];
            s = ((f[q] + static_cast<double>(q) * q) - (f[p] + static_cast<double>(p) * p)) / (2.0 * q - 2.0 * p);
            if (s > z[k] || k == 0) break;
            --k;
        }
        if (s <= z[k]) {  // k == 0 and still dominated: replace
            v[0] = q;
            z[0] = -kInf;
            z[1] = kInf;
            continue;
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = kInf;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < q) ++k;
        const double dq = q - v[k];
        d[q] = dq * dq + f[v[k]];
    }
}

// 4x4 ordered-dither thresholds
constexpr int kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

struct LightDir {
    double lx, ly, lz;  // towards the light
    double hx, hy, hz;  // half vector with the view direction (0, 0, 1)
    uint8_t lit_dirs;   // outline directions facing the light (bit k: 0 down, 1 right, 2 up, 3 left)
};

LightDir make_light(const Features& f) {
    double x = f.light == spritegen::Light::Top ? 0.0 : -1.0, y = -1.0, z = 1.2;
    const double n = std::sqrt(x * x + y * y + z * z);
    LightDir l{x / n, y / n, z / n, 0, 0, 0, 0};
    double hx = l.lx, hy = l.ly, hz = l.lz + 1.0;
    const double hn = std::sqrt(hx * hx + hy * hy + hz * hz);
    l.hx = hx / hn;
    l.hy = hy / hn;
    l.hz = hz / hn;
    l.lit_dirs = f.light == spritegen::Light::Top ? (1u << 2) : ((1u << 2) | (1u << 3));
    return l;
}

enum RampId : uint8_t { kBody = 0, kBelly = 1, kAccent = 2, kHole = 3 };

const std::vector<uint32_t>& ramp_of(const Ramps& r, uint8_t id) {
    switch (id) {
        case kBelly: return r.belly;
        case kAccent: return r.accent;
        case kHole: return r.hole;
        default: return r.body;
    }
}

}  // namespace

void edt_squared(const std::vector<uint8_t>& inside, int w, int h, std::vector<double>& out) {
    out.assign(static_cast<std::size_t>(w) * h, 0.0);
    const int n = std::max(w, h);
    std::vector<double> f(n), d(n), z(n + 1);
    std::vector<int> v(n);
    std::vector<double> tmp(static_cast<std::size_t>(w) * h);
    for (int y = 0; y < h; ++y) {  // rows
        for (int x = 0; x < w; ++x) f[x] = inside[static_cast<std::size_t>(y) * w + x] ? kInf : 0.0;
        edt_1d(f.data(), w, d.data(), v.data(), z.data());
        for (int x = 0; x < w; ++x) tmp[static_cast<std::size_t>(y) * w + x] = d[x];
    }
    for (int x = 0; x < w; ++x) {  // columns
        for (int y = 0; y < h; ++y) f[y] = tmp[static_cast<std::size_t>(y) * w + x];
        edt_1d(f.data(), h, d.data(), v.data(), z.data());
        for (int y = 0; y < h; ++y) out[static_cast<std::size_t>(y) * w + x] = d[y];
    }
}

void apply_selective_outline(SpriteModel& m, const Features& f) {
    if (m.ramps.body.empty()) build_ramps(m, f, m.ramps);
    m.outline_lit_dirs = make_light(f).lit_dirs;
    for (Part& p : m.parts) {
        if (p.kind == PartKind::Hole) {
            p.outline_lit = p.outline_shadow = m.ramps.outline_shadow;  // dark rim
        } else {
            p.outline_lit = m.ramps.outline_lit;
            p.outline_shadow = m.ramps.outline_shadow;
        }
    }
}

void apply_enhanced_style(SpriteModel& m, const Features& f) {
    build_ramps(m, f, m.ramps);
    const Ramps& R = m.ramps;
    const LightDir L = make_light(f);
    const int W = m.width;

    // markings
    Markings mk = f.markings;
    FeatureRng mrng(m.seed, salt("markings"));
    if (mk == Markings::Auto) {
        const double u = mrng.uniform();
        mk = u < 0.40 ? Markings::None : u < 0.65 ? Markings::Belly : u < 0.85 ? Markings::Spots : Markings::Stripes;
    }
    OpenSimplexNoise spot_noise;
    spot_noise.octaves = 1;
    spot_noise.period = 4.5f;
    spot_noise.set_seed(static_cast<int32_t>(mrng.next() & 0x7FFFFFFF));
    const double stripe_len = mrng.range(4.0, 6.0);
    const Part* main = m.main_body >= 0 ? &m.parts[m.main_body] : nullptr;

    // contact shadow where two body parts meet (independent of draw order,
    // so it stays mirror symmetric)
    const auto other_body_near = [&](int i, int x, int y) {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int j = m.label_at(x + dx, y + dy);
                if (j >= 0 && j != i && m.parts[j].kind == PartKind::Body) return true;
            }
        return false;
    };
    // classic lightness, averaged with the mirror cell (the classic colours
    // are not exactly symmetric) and fixed-point so sums are order independent
    OkLabCache cache;
    std::vector<int64_t> lgrid(static_cast<std::size_t>(W) * m.height, 0);
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < W; ++x)
            if (m.label_at(x, y) >= 0) {
                const double a = cache.get(m.rgba_at(x, y)).L;
                const int mx = W - 1 - x;
                const double b = m.label_at(mx, y) >= 0 ? cache.get(m.rgba_at(mx, y)).L : a;
                lgrid[static_cast<std::size_t>(y) * W + x] = std::llround((a + b) * 0.5 * 1e6);
            }
    const auto classic_l = [&](int x, int y) -> int64_t { return lgrid[static_cast<std::size_t>(y) * W + x]; };

    std::vector<uint8_t> inside;
    std::vector<double> dist, hgt;
    for (int pi = 0; pi < static_cast<int>(m.parts.size()); ++pi) {
        Part& p = m.parts[pi];
        if (p.cells.empty() || (p.kind != PartKind::Body && p.kind != PartKind::Hole)) continue;
        const bool hole = p.kind == PartKind::Hole;
        // padded local grid around the part
        const int ox = p.box.x0 - 2, oy = p.box.y0 - 2;
        const int gw = p.box.w() + 4, gh = p.box.h() + 4;
        inside.assign(static_cast<std::size_t>(gw) * gh, 0);
        for (const ModelCell& c : p.cells) inside[static_cast<std::size_t>(c.y - oy) * gw + (c.x - ox)] = 1;
        edt_squared(inside, gw, gh, dist);
        double maxd = 0;
        for (std::size_t k = 0; k < dist.size(); ++k)
            if (inside[k]) maxd = std::max(maxd, std::sqrt(dist[k]));
        const double Rr = std::min(5.0, maxd);
        hgt.assign(dist.size(), 0.0);
        for (std::size_t k = 0; k < dist.size(); ++k) {
            if (!inside[k]) continue;
            const double delta = std::clamp(std::sqrt(dist[k]) - 0.5, 0.0, Rr);
            const double hh = std::sqrt(std::max(0.0, Rr * Rr - (Rr - delta) * (Rr - delta)));
            hgt[k] = hole ? -hh : hh;
        }
        const bool dither = f.dither && p.cells.size() >= 30;
        // the classic colours' lightness, relative to the part's mean, keeps
        // the original noise patterns as surface detail
        int64_t lsum = 0;
        for (const ModelCell& c : p.cells) lsum += classic_l(c.x, c.y);
        const double lmean = static_cast<double>(lsum) / 1e6 / static_cast<double>(p.cells.size());
        for (ModelCell& c : p.cells) {
            const int lx = c.x - ox, ly = c.y - oy;
            const auto hat = [&](int x, int y) { return hgt[static_cast<std::size_t>(y) * gw + x]; };
            const double gx = (hat(lx + 1, ly) - hat(lx - 1, ly)) * 0.5;
            const double gy = (hat(lx, ly + 1) - hat(lx, ly - 1)) * 0.5;
            const double nn = std::sqrt(gx * gx + gy * gy + 1.0);
            const double nx = -gx / nn, ny = -gy / nn, nz = 1.0 / nn;
            const double ndl = nx * L.lx + ny * L.ly + nz * L.lz;
            const double diffuse = std::max(0.0, (ndl + 0.3) / 1.3);
            double spec = std::max(0.0, nx * L.hx + ny * L.hy + nz * L.hz);
            spec *= spec;  // ^2
            spec *= spec;  // ^4
            spec *= spec;  // ^8
            spec *= spec;  // ^16
            const double tex = m.classic.field1_at(m.classic.col_x[c.x], c.y);
            const double contact = other_body_near(pi, c.x, c.y) ? 0.12 : 0.0;
            const double detail = static_cast<double>(classic_l(c.x, c.y)) / 1e6 - lmean;
            const double s = std::clamp(0.10 + 0.72 * diffuse + (spec > 0.6 ? 0.30 : 0.0) + 0.55 * detail +
                                            0.12 * tex - contact,
                                        0.0, 1.0);

            uint8_t ramp = hole ? kHole : kBody;
            if (!hole && mk != Markings::None) {
                if (mk == Markings::Belly && &p == main) {
                    const double cx = (W - 1) * 0.5, cy = p.box.y0 + 0.65 * p.box.h();
                    const double rx = 0.35 * p.box.w(), ry = 0.25 * p.box.h();
                    const double ex = (c.x - cx) / rx, ey = (c.y - cy) / ry;
                    if (ex * ex + ey * ey <= 1.0) ramp = kBelly;
                } else if (mk == Markings::Spots) {
                    if (spot_noise.get_noise_2d(static_cast<float>(m.classic.col_x[c.x]), static_cast<float>(c.y)) >
                        0.40f)
                        ramp = kAccent;
                } else if (mk == Markings::Stripes) {
                    const double nv =
                        spot_noise.get_noise_2d(static_cast<float>(m.classic.col_x[c.x]), static_cast<float>(c.y));
                    if (detmath::sin_turns(c.y / stripe_len + 0.25 * nv) > 0.6) ramp = kAccent;
                }
            }
            const std::vector<uint32_t>& rmp = ramp_of(R, ramp);
            const int N = static_cast<int>(rmp.size());
            const double v = s * (N - 1);
            int idx = static_cast<int>(std::floor(v));
            const double frac = v - idx;
            double threshold = 0.5;
            if (dither && std::fabs(frac - 0.5) < 0.2)
                threshold = (kBayer[c.y & 3][m.classic.col_x[c.x] & 3] + 0.5) / 16.0;  // mirrored pattern
            idx += frac > threshold;
            idx = std::clamp(idx, 0, N - 1);
            if (hole && (c.flags & ModelCell::kClassicPupil)) idx = 0;  // keep the old dark centre
            c.rgba = rmp[idx];
            c.shade = static_cast<float>(s);
            c.ramp = ramp;
        }
    }
    apply_selective_outline(m, f);
    if (!f.selective_outline()) {
        for (Part& p : m.parts) p.outline_lit = p.outline_shadow = 0xFF000000u;
        m.outline_lit_dirs = 0;
    }
}

}  // namespace spritegen
