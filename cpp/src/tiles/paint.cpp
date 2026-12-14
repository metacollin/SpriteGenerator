// Tile generator: full-colour painting (see paint.hpp).
#include "spritegen/tiles/paint.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/palette.hpp"
#include "spritegen/tiles/core.hpp"

namespace spritegen::tiles {

Ramp make_ramp(double L, double C, double hue_deg, double contrast, double drift) {
    if (contrast < 0) {
        Ramp over = make_ramp(L, C, hue_deg, -contrast, drift);
        std::reverse(over.begin(), over.end());
        return over;
    }
    // lightness steps, chroma factors and hue shifts (degrees: toward blue-violet
    // in the shadows, toward yellow in the lights) of the nine tones
    static const double dL[kTones] = {-0.36, -0.27, -0.19, -0.12, -0.06, 0.0, 0.055, 0.11, 0.165};
    static const double kC[kTones] = {0.72, 0.88, 0.98, 1.04, 1.03, 1.0, 0.93, 0.80, 0.58};
    static const double sh[kTones] = {40, 28, 18, 10, 4, 0, -7, -15, -24};
    // a light or dark base squeezes the steps on its side, so that the tones stay apart
    const double top = 0.975, bottom = 0.10;
    const double up = std::min(1.0, (top - L) / (dL[kTones - 1] * contrast));
    const double down = std::min(1.0, (bottom - L) / (dL[0] * contrast));
    Ramp out{};
    for (int t = 0; t < kTones; ++t) {
        const double hue = sh[t] >= 0 ? hue_toward(hue_deg, 285, sh[t] * drift) : hue_toward(hue_deg, 95, -sh[t] * drift);
        const double l = L + dL[t] * contrast * (dL[t] > 0 ? up : down);
        out[static_cast<std::size_t>(t)] = lch(l, C * kC[t], hue);
    }
    return out;
}

void Canvas::keep_under(std::size_t i) {
    if (under.size() != px.size()) under.assign(px.size(), Ink{});
    under[i] = px[i];
}

Image resolve(const Canvas& c, const Inks& inks) {
    Image img;
    img.resize(c.w, c.h);
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) img.set(x, y, inks.colour(c.px[static_cast<std::size_t>(y) * c.w + x]));
    return img;
}

namespace {

uint32_t from_lab(const OkLab& lab, uint32_t alpha_of) {
    return (lch_to_rgba(to_lch(lab)) & 0x00FFFFFFu) | (alpha_of & 0xFF000000u);
}

}  // namespace

uint32_t mix(uint32_t a, uint32_t b, double t) {
    if (t <= 0) return a;
    const OkLab x = rgba_to_oklab(a), y = rgba_to_oklab(b);
    return from_lab(OkLab{x.L + (y.L - x.L) * t, x.a + (y.a - x.a) * t, x.b + (y.b - x.b) * t}, a);
}

void antialias(Image& img, const Canvas& c, const SmoothOptions& o) {
    if (o.mode == Smooth::none) return;
    const int w = c.w, h = c.h;
    const std::size_t n = static_cast<std::size_t>(w) * h;
    std::vector<OkLab> lab(n);
    {
        OkLabCache cache;
        for (std::size_t i = 0; i < n; ++i) lab[i] = cache.get(img.get(static_cast<int>(i % static_cast<std::size_t>(w)), static_cast<int>(i / static_cast<std::size_t>(w))));
    }
    // Pixels without colour (alpha 0) are open air: the edge of what stands
    // against it is smoothed with partial alpha.
    std::vector<uint8_t> clear(n);
    for (std::size_t i = 0; i < n; ++i) clear[i] = img.rgba[4 * i + 3] == 0;
    // is there an edge worth smoothing between two neighbouring pixels?
    const auto edge = [&](int x0, int y0, int x1, int y1) {
        if (!c.has(x0, y0) || !c.has(x1, y1)) return false;
        const std::size_t i = c.idx(x0, y0), j = c.idx(x1, y1);
        if (o.mode == Smooth::selective && (c.px[i].kind == c.px[j].kind || c.px[i].kind == kCrisp || c.px[j].kind == kCrisp))
            return false;
        if (clear[i] || clear[j]) return clear[i] != clear[j];
        return delta_e(lab[i], lab[j]) >= o.min_contrast;
    };
    // What a pixel takes from its neighbours: weights and weighted colours.
    // They are summed as integers (weights in 1/4096, colours in 2^-24), so
    // that the result does not depend on the order of the contributions.
    struct Take {
        int64_t w = 0, L = 0, a = 0, b = 0;
    };
    const double kWeightUnit = 4096.0, kColourUnit = 16777216.0;
    std::vector<Take> take(n);
    const auto give = [&](int x, int y, int from_x, int from_y, double weight) {
        if (weight < 0.1) return;  // too faint to be worth a colour of its own
        // the figure keeps its colour: in-between pixels go on the lower kind
        if (c.px[c.idx(x, y)].kind > c.px[c.idx(from_x, from_y)].kind) return;
        if (clear[c.idx(from_x, from_y)]) return;  // air has no colour to give
        Take& t = take[c.idx(x, y)];
        const OkLab& s = lab[c.idx(from_x, from_y)];
        const int64_t wq = std::llround(weight * kWeightUnit);
        t.w += wq;
        t.L += wq * std::llround(s.L * kColourUnit);
        t.a += wq * std::llround(s.a * kColourUnit);
        t.b += wq * std::llround(s.b * kColourUnit);
    };
    // Share of a pixel, d pixels from the end of a run, that the straight line
    // through the step cuts off. The line falls from half a pixel at the end
    // to nothing at the middle of the run (half-length m).
    const auto cut = [&](int d, double m) {
        if (d >= 2 || d >= m) return 0.0;  // at most two in-between pixels
        const double t1 = std::min<double>(d + 1, m);
        const double area = (t1 - t1 * t1 / (2 * m)) - (d - d * d / (2 * m));
        return 0.5 * area * o.strength;
    };
    // Runs along one axis. (ax, ay) is the direction of the run and (bx, by)
    // the direction across the edge: the edge lies between p and p + b.
    for (int pass = 0; pass < 2; ++pass) {
        const int ax = pass == 0 ? 1 : 0, ay = 1 - ax, bx = ay, by = ax;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!edge(x, y, x + bx, y + by)) continue;
                // distance to both ends of the run, as far as it is measured
                int dist[2] = {0, 0};
                for (int side = 0; side < 2; ++side) {
                    const int s = side == 0 ? -1 : 1;
                    while (dist[side] < o.max_run &&
                           edge(x + s * (dist[side] + 1) * ax, y + s * (dist[side] + 1) * ay, x + s * (dist[side] + 1) * ax + bx,
                                y + s * (dist[side] + 1) * ay + by))
                        ++dist[side];
                }
                const int length = dist[0] + dist[1] + 1;
                if (length < o.min_run) continue;  // diagonals, single pixels and tight curves stay crisp
                const double m = length * 0.5;
                for (int side = 0; side < 2; ++side) {
                    if (dist[side] >= o.max_run) continue;  // the end is out of sight
                    const int s = side == 0 ? -1 : 1;
                    // the pixel pair just beyond the end of the run
                    const int ex = x + s * (dist[side] + 1) * ax, ey = y + s * (dist[side] + 1) * ay;
                    const int lx = ex - s * ax, ly = ey - s * ay;  // last pair of the run
                    const bool near_turn = edge(lx, ly, ex, ey);                      // the edge turns toward the near side (p)
                    const bool far_turn = edge(lx + bx, ly + by, ex + bx, ey + by);   // ... toward the far side (p + b)
                    if (near_turn == far_turn) continue;                              // a junction, or the run just fades
                    const double weight = cut(dist[side], m);
                    // Thin features keep their full colour: a pixel that has an edge on
                    // its other side too (a line one pixel thick) takes nothing, so the
                    // in-between pixels of a line fall outside it.
                    if (near_turn) {
                        if (!edge(x, y, x - bx, y - by)) give(x, y, x + bx, y + by, weight);  // the far colour reaches into the near row
                        else if (dist[side] == 0) give(ex, ey, lx, ly, weight * 0.5);        // a line's end: a faint pixel beyond it
                    } else {
                        if (!edge(x + bx, y + by, x + 2 * bx, y + 2 * by)) give(x + bx, y + by, x, y, weight);
                        else if (dist[side] == 0) give(ex + bx, ey + by, lx + bx, ly + by, weight * 0.5);
                    }
                }
            }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const Take& t = take[i];
        if (t.w <= 0) continue;
        // a pixel keeps at least 40% of its own colour
        const double cap = 0.6, weight = static_cast<double>(t.w) / kWeightUnit;
        const double scale = weight > cap ? cap / weight : 1.0;
        const double keep = 1.0 - weight * scale, unit = scale / (kWeightUnit * kColourUnit);
        const int x = static_cast<int>(i % static_cast<std::size_t>(w)), y = static_cast<int>(i / static_cast<std::size_t>(w));
        if (clear[i]) {
            // open air: the colour of what it takes, as far as it takes it
            const double each = 1.0 / (static_cast<double>(t.w) * kColourUnit);
            const OkLab taken{static_cast<double>(t.L) * each, static_cast<double>(t.a) * each, static_cast<double>(t.b) * each};
            const uint32_t alpha = static_cast<uint32_t>(std::llround(255.0 * weight * scale));
            img.set(x, y, from_lab(taken, alpha << 24));
            continue;
        }
        const OkLab out{lab[i].L * keep + static_cast<double>(t.L) * unit, lab[i].a * keep + static_cast<double>(t.a) * unit,
                        lab[i].b * keep + static_cast<double>(t.b) * unit};
        img.set(x, y, from_lab(out, img.get(x, y)));
    }
}

Image render(const Canvas& c, const Inks& inks, const SmoothOptions& o) {
    Canvas base = c;
    base.under.clear();
    bool crisp = false;
    for (std::size_t i = 0; i < c.px.size(); ++i)
        if (c.px[i].kind == kCrisp && !c.under.empty()) {
            base.px[i] = c.under[i];
            crisp = true;
        }
    Image img = resolve(base, inks);
    antialias(img, base, o);
    if (crisp)
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * c.w + x;
                if (c.px[i].kind == kCrisp && !c.under.empty()) img.set(x, y, inks.colour(c.px[i]));
            }
    return img;
}

}  // namespace spritegen::tiles
