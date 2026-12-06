#include "spritegen/palette.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/detmath.hpp"
#include "spritegen/features.hpp"
#include "spritegen/model.hpp"
#include "spritegen/rng.hpp"

namespace spritegen {

using detmath::cbrt;

OkLab linear_srgb_to_oklab(double r, double g, double b) {
    const double l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b;
    const double m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b;
    const double s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b;
    const double l_ = cbrt(l), m_ = cbrt(m), s_ = cbrt(s);
    return OkLab{0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
                 1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
                 0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_};
}

void oklab_to_linear_srgb(const OkLab& c, double& r, double& g, double& b) {
    const double l_ = c.L + 0.3963377774 * c.a + 0.2158037573 * c.b;
    const double m_ = c.L - 0.1055613458 * c.a - 0.0638541728 * c.b;
    const double s_ = c.L - 0.0894841775 * c.a - 1.2914855480 * c.b;
    const double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    r = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    b = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
}

namespace {

const double* srgb8_to_linear_table() {
    static const std::vector<double> table = [] {
        std::vector<double> t(256);
        for (int i = 0; i < 256; ++i) t[i] = detmath::srgb_to_linear(i / 255.0);
        return t;
    }();
    return table.data();
}

}  // namespace

OkLab rgba_to_oklab(uint32_t rgba) {
    const double* lin = srgb8_to_linear_table();
    return linear_srgb_to_oklab(lin[rgba & 0xFF], lin[(rgba >> 8) & 0xFF], lin[(rgba >> 16) & 0xFF]);
}

OkLab OkLabCache::get(uint32_t rgba) {
    rgba &= 0x00FFFFFFu;
    for (const auto& e : entries_)
        if (e.first == rgba) return e.second;
    const OkLab v = rgba_to_oklab(rgba);
    entries_.emplace_back(rgba, v);
    return v;
}

OkLch to_lch(const OkLab& c) {
    double h = detmath::atan2_turns(c.b, c.a);
    if (h < 0) h += 1;
    return OkLch{c.L, std::sqrt(c.a * c.a + c.b * c.b), h};
}

OkLab to_lab(const OkLch& c) {
    return OkLab{c.L, c.C * detmath::cos_turns(c.h), c.C * detmath::sin_turns(c.h)};
}

bool lch_in_gamut(const OkLch& c) {
    double r, g, b;
    oklab_to_linear_srgb(to_lab(c), r, g, b);
    constexpr double e = 1e-5;
    return r >= -e && g >= -e && b >= -e && r <= 1 + e && g <= 1 + e && b <= 1 + e;
}

uint32_t lch_to_rgba(OkLch c) {
    if (c.L <= 0) return 0xFF000000u;
    if (c.L >= 1) return 0xFFFFFFFFu;
    if (!lch_in_gamut(c)) {
        double lo = 0, hi = c.C;
        for (int i = 0; i < 14; ++i) {
            const double mid = (lo + hi) * 0.5;
            OkLch t = c;
            t.C = mid;
            (lch_in_gamut(t) ? lo : hi) = mid;
        }
        c.C = lo;
    }
    double r, g, b;
    oklab_to_linear_srgb(to_lab(c), r, g, b);
    auto to8 = [](double v) {
        v = detmath::linear_to_srgb(std::clamp(v, 0.0, 1.0));
        return static_cast<uint32_t>(std::floor(v * 255.0 + 0.5));
    };
    return to8(r) | (to8(g) << 8) | (to8(b) << 16) | 0xFF000000u;
}

double delta_e(const OkLab& x, const OkLab& y) {
    const double dL = x.L - y.L, da = x.a - y.a, db = x.b - y.b;
    return std::sqrt(dL * dL + da * da + db * db);
}

namespace {

// signed shortest angle from a to b, in turns (-1/2, 1/2]
double angle_to(double a, double b) {
    double d = b - a;
    d -= std::floor(d + 0.5);
    return d;
}

double wrap(double h) { return h - std::floor(h); }

// rotate h toward target by at most `max` turns
double rotate_toward(double h, double target, double max) {
    const double d = angle_to(h, target);
    const double step = std::min(std::fabs(d), max);
    return wrap(h + (d < 0 ? -step : step));
}

constexpr double kCool = 280.0 / 360.0;  // shadows drift toward blue-violet
constexpr double kWarm = 95.0 / 360.0;   // highlights drift toward warm yellow

std::vector<uint32_t> make_ramp(int n, double l0, double l1, double c0, double h0, double cool, double warm,
                                double chroma_floor) {
    std::vector<uint32_t> out;
    for (int i = 0; i < n; ++i) {
        const double t = n > 1 ? static_cast<double>(i) / (n - 1) : 0.5;
        OkLch c;
        c.L = l0 + (l1 - l0) * detmath::pow(t, 0.95);
        c.C = c0 * (chroma_floor + (1 - chroma_floor) * detmath::sin_turns(t * 0.5));
        if (t > 0.85) c.C *= 1 - 2 * (t - 0.85);
        c.h = h0;
        if (t < 0.5) c.h = rotate_toward(h0, kCool, cool * (1 - 2 * t));
        if (t > 0.5) c.h = rotate_toward(h0, kWarm, warm * (2 * t - 1));
        out.push_back(lch_to_rgba(c));
    }
    return out;
}

}  // namespace

void build_ramps(const SpriteModel& m, const Features& f, Ramps& out) {
    FeatureRng rng(m.seed, salt("palette"));

    // base hue: chroma-weighted circular mean of the classic body colours
    double sa = 0, sb = 0, sc = 0;
    std::size_t n = 0;
    OkLabCache cache;
    for (const Part& p : m.parts) {
        if (p.kind != PartKind::Body) continue;
        for (const ModelCell& c : p.cells) {
            const OkLab lab = cache.get(c.rgba);
            sa += lab.a;
            sb += lab.b;
            sc += std::sqrt(lab.a * lab.a + lab.b * lab.b);
            ++n;
        }
    }
    const double cmean = n ? sc / n : 0;
    OkLch base;
    if (n && cmean >= 0.02) {
        base.h = wrap(detmath::atan2_turns(sb, sa));
        base.C = std::clamp(1.4 * cmean, 0.07, 0.21);
    } else {
        base.h = rng.uniform();
        base.C = 0.08;
    }
    base.L = 0.6;
    out.base = base;

    // accent: the most colourful entry of the classic hole palette, pushed away
    // from the body hue if it is too close
    double best_c = -1, acc_h = 0;
    for (const Color& c : m.classic.eye_scheme) {
        const auto clamp8 = [](float v) {
            return static_cast<uint32_t>(std::clamp(static_cast<double>(v), 0.0, 1.0) * 255.0 + 0.5);
        };
        const uint32_t rgba = clamp8(c.r) | (clamp8(c.g) << 8) | (clamp8(c.b) << 16) | 0xFF000000u;
        const OkLch lch = to_lch(rgba_to_oklab(rgba));
        if (lch.C > best_c) {
            best_c = lch.C;
            acc_h = lch.h;
        }
    }
    const double pick = rng.uniform();
    const double sign = rng.chance(0.5) ? 1.0 : -1.0;
    if (best_c < 0 || std::fabs(angle_to(base.h, acc_h)) < 40.0 / 360.0) {
        const double off = pick < 0.45 ? 0.5 : (pick < 0.75 ? sign * 150.0 / 360.0 : sign * 120.0 / 360.0);
        acc_h = wrap(base.h + off);
    }
    OkLch accent{0.6, std::clamp(1.2 * base.C, 0.10, 0.22), acc_h};
    out.accent_base = accent;

    const int nb = std::clamp(f.ramp, 3, 16);
    out.body = make_ramp(nb, 0.18, 0.93, base.C, base.h, 50.0 / 360.0, 35.0 / 360.0, 0.55);
    out.belly = make_ramp(nb, 0.26, 0.96, base.C * 0.55, base.h, 40.0 / 360.0, 30.0 / 360.0, 0.55);
    out.accent = make_ramp(5, 0.30, 0.90, accent.C, accent.h, 25.0 / 360.0, 20.0 / 360.0, 0.6);
    out.hole = make_ramp(4, 0.10, 0.42, accent.C * 0.6, accent.h, 20.0 / 360.0, 0.0, 0.7);
    // horn, beak, claws: a pale, barely coloured ivory (no random draws)
    out.keratin = make_ramp(5, 0.35, 0.92, 0.03, 75.0 / 360.0, 15.0 / 360.0, 10.0 / 360.0, 0.6);

    out.outline_shadow = lch_to_rgba(OkLch{0.11, base.C * 0.8, rotate_toward(base.h, kCool, 15.0 / 360.0)});
    out.outline_lit = out.body[1];
    out.sclera = lch_to_rgba(OkLch{0.94, 0.015, base.h});
    out.pupil = lch_to_rgba(OkLch{0.12, 0.02, kCool});
    out.glint = 0xFFFFFFFFu;
}

}  // namespace spritegen
