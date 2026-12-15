// Tile generator: the kit of parts of which the plants of the detail layer
// are made (see flora.hpp): masses of leaf clumps, tiers of boughs, wild arms,
// and the blots of their shadows. flora_draw.cpp puts them on a skeleton.
//
// A mass of leaves is not shaded as a ball. It is built from leaf clumps,
// each in one flat tone, that lie over each other like scales: the higher on
// the mass, the further on top. Where the clumps are is laid out by Eden
// growth on a coarse grid, so that no two masses have the same outline. A
// clump shows a light rim where it faces the light over a lower one, and
// casts a shadow in two steps on the clump below and to the right of it. The
// mass as a whole is light where it faces the light and dark where it turns
// away, in bands, clump by clump. Its outline is a superellipse: round, or
// toward a square or a diamond; it may be cut flat below or above, and open
// in its middle. All the masses of a plant are laid and lit together, the
// nearer over the farther.
//
// Tiers are boughs around a stem, each tier lying over the one below. The
// lower edge of a tier is jagged, where its boughs end, and sags in the
// middle, where they come toward the viewer; it throws a shadow on the tier
// below. Or they are flat plates of leaf. Wild arms are grown by
// diffusion-limited aggregation: particles that wander down from the sky and
// stick where they touch the tree, so that the limbs reach for where the
// particles come from; a limb is as thick as what it carries.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "details_internal.hpp"
#include "flora_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles::detail {

namespace {

int rounded(double v) { return static_cast<int>(v < 0 ? v - 0.5 : v + 0.5); }

// How light a clump of foliage is, in seven steps: a ramp and a tone on it.
// The dark steps are of the ramp for shade, the light ones of the ramp for
// the sun, so that the hue turns with the light. A mass in bloom, or with
// snow on a clump, has the steps of one ramp.
const int kLevelCount = 7;
uint8_t flower_ramp(PlantRole role) {
    switch (role) {
        case PlantRole::white: return kWhite;
        case PlantRole::yellow: return kYellow;
        case PlantRole::pink: return kPink;
        case PlantRole::violet: return kViolet;
        default: return kRed;
    }
}
Level level_of(const Clump& c) {
    static const Level kLeafLevels[kLevelCount] = {{kLeafDeep, 3}, {kLeafDeep, 4}, {kLeaf, 4}, {kLeaf, 5}, {kLeafLit, 5}, {kLeafLit, 7}, {kLeafLit, 8}};
    static const Level kNeedleLevels[kLevelCount] = {{kNeedle, 2}, {kNeedle, 3}, {kNeedle, 4}, {kNeedle, 5}, {kNeedleLit, 5}, {kNeedleLit, 6}, {kNeedleLit, 7}};
    static const Level kSnowLevels[kLevelCount] = {{kSnowShade, 5}, {kSnowShade, 5}, {kSnowShade, 6}, {kSnowShade, 7}, {kSnow, 6}, {kSnow, 7}, {kSnow, 8}};
    const int level = std::clamp(c.level, 0, kLevelCount - 1);
    if (c.snow) return kSnowLevels[level];
    const PlantRole role = static_cast<PlantRole>(c.role);
    if (role == PlantRole::needle) return kNeedleLevels[level];
    if (role == PlantRole::leaf) return kLeafLevels[level];
    // (the light tones of the white ramp lie close together: a mass in white bloom takes its steps lower on it,
    // so that its clumps still show their tones)
    static const uint8_t kWhiteTones[kLevelCount] = {1, 2, 3, 4, 5, 6, 8};
    if (role == PlantRole::white) return Level{kWhite, kWhiteTones[level]};
    if (role == PlantRole::yellow || role == PlantRole::pink || role == PlantRole::violet || role == PlantRole::red) return Level{flower_ramp(role), static_cast<uint8_t>(2 + level)};
    // (any other colour: one ramp, its steps; what glows, a step brighter at dusk)
    return Level{role_ramps(role).plain, static_cast<uint8_t>(std::min(8, 2 + level + (c.lit ? 1 : 0)))};
}

const double kFlat = 1.2;  // a clump is this much wider than high

bool covers(const Clump& c, int x, int y) {
    const double dx = x + 0.5 - c.x, dy = (y + 0.5 - c.y) * kFlat;
    const double d2 = dx * dx + dy * dy;
    const double far = c.r + 0.9, near = c.r - 0.9;
    if (d2 > far * far) return false;
    if (near > 0 && d2 <= near * near) return true;
    const double edge = c.r + 0.9 * detmath::cos_turns(c.lobes * detmath::atan2_turns(dy, dx) + c.turn);
    return d2 <= edge * edge;
}


}  // namespace

// Blots of shadow on the ground where nothing of the thing is drawn, in two
// steps: the core where a pixel lies inside a blot (by half a pixel), a
// fringe as far again as `fringe` pixels beyond it.
void cast_blots(Sprite& s, const std::vector<Blot>& blots, double fringe) {
    // (blot by blot, each over the pixels it can reach: a plant may cast thousands)
    Grid step(s.w(), s.h());
    for (const Blot& b : blots) {
        if (b.rx <= 0 || b.ry <= 0) continue;
        const double far = b.rx + fringe, down = far * b.ry / b.rx;
        const int x0 = std::max(0, static_cast<int>(std::floor(b.x - far)) - 1), x1 = std::min(s.w() - 1, static_cast<int>(std::ceil(b.x + far)) + 1);
        const int y0 = std::max(0, static_cast<int>(std::floor(b.y - down)) - 1), y1 = std::min(s.h() - 1, static_cast<int>(std::ceil(b.y + down)) + 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                if (step.at(x, y) == 2) continue;
                const double dx = x + 0.5 - b.x, dy = (y + 0.5 - b.y) * b.rx / b.ry;  // (across, in pixels across)
                const double d2 = dx * dx + dy * dy;
                if (d2 <= (b.rx - 0.5) * (b.rx - 0.5)) step.at(x, y) = 2;
                else if (d2 <= far * far) step.at(x, y) = 1;
            }
    }
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x)
            if (step.at(x, y) && !s.solid(x, y)) s.shadow(x, y, step.at(x, y));
}

namespace {

// The clumps of a mass are spread, or drawn together, until it is as wide and
// as tall as its body says, with its leaves `over_x` and `over_y` pixels
// beyond the outline. Clumps do not shrink as the tiles do, and the growth
// leaves out cells of the rim here and there: as they grew, a mass would be a
// clump wider on small tiles than on large ones, or shorter, and a record
// would not mean the same on both.
void fit_clumps(std::vector<Clump>& clumps, const CrownPlan& p) {
    if (clumps.empty() || p.over_x <= 0) return;
    // the box of its outline, in shares of its half-axes: of what is left of it by its cuts and its gap
    double u0 = 1, u1 = -1, v0 = 1, v1 = -1;
    const double e = 2.0 / p.shape;
    for (int k = 0; k < 180; ++k) {
        const double c = detmath::cos_turns(k / 180.0), s = detmath::sin_turns(k / 180.0);
        const double ua = p.shape == 2.0 ? (c < 0 ? -c : c) : detmath::pow(c < 0 ? -c : c, e), va = p.shape == 2.0 ? (s < 0 ? -s : s) : detmath::pow(s < 0 ? -s : s, e);
        const double u = c < 0 ? -ua : ua;
        const double v = std::clamp(s < 0 ? -va : va, -p.flat_above, p.flat_from);
        if (p.hollow > 0 && p.gap > 0) {
            double turn = detmath::atan2_turns(v, u) - p.gap_at;
            turn -= std::floor(turn + 0.5);
            if ((turn < 0 ? -turn : turn) < p.gap * 0.5) continue;
        }
        u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
    }
    if (u1 <= u0 || v1 <= v0) return;
    // along one axis: the factor by which the middles of the clumps lie apart, found by halving (what a clump
    // covers does not grow with it), then the shift that puts the mass where its body is
    const auto fit = [&](double Clump::*at, double reach, double lo, double hi) {
        const auto span = [&](double by, double& first, double& last) {
            first = 1e30, last = -1e30;
            for (const Clump& c : clumps) {
                const double x = by * (c.*at), rad = c.r * reach;
                first = std::min(first, x - rad), last = std::max(last, x + rad);
            }
        };
        double less = 0.7, more = 1.6, first = 0, last = 0;
        for (int step = 0; step < 16; ++step) {
            const double by = (less + more) * 0.5;
            span(by, first, last);
            (last - first > hi - lo ? more : less) = by;
        }
        const double by = (less + more) * 0.5;
        span(by, first, last);
        const double shift = (lo + hi) * 0.5 - (first + last) * 0.5;
        for (Clump& c : clumps) c.*at = by * (c.*at) + shift;
    };
    const double shown = p.ry * p.squeeze;
    fit(&Clump::x, 1.0, p.cx + u0 * p.rx - p.over_x, p.cx + u1 * p.rx + p.over_x);
    fit(&Clump::y, 1.0 / kFlat, p.cy + v0 * shown - p.over_y, p.cy + v1 * shown + p.over_y);
}

}  // namespace

// The clumps of a mass. Eden growth from its middle over a coarse grid
// decides which cells of the ellipse carry a clump; a growth race from a few
// seeds shares the cells out among boughs. Every bough is a mass of its own:
// light where it faces the light and dark where it turns from it, and it lies
// over the boughs further down the crown. So a crown is a bunch of lit tops
// with shade between them, not one ball.
std::vector<Clump> grow_crown(FeatureRng r, const CrownPlan& p) {
    const double cell_x = p.cell, cell_y = p.cell / kFlat;
    int gw = static_cast<int>(2 * p.rx / cell_x) + 3, gh = static_cast<int>(2 * p.ry / cell_y) + 3;
    // (a small mass has a cell in its middle, and so a row and a column of cells through it: with a seam there it
    // would be a cell narrower or lower than its body, by the chance of its size)
    if (gw <= 6) gw |= 1;
    if (gh <= 6) gh |= 1;
    Grid allowed(gw, gh), seed(gw, gh);
    const auto u_of = [&](int i) { return (i + 0.5 - gw * 0.5) * cell_x / p.rx; };
    const auto v_of = [&](int j) { return (j + 0.5 - gh * 0.5) * cell_y / p.ry; };
    // its outline: a superellipse (round, or toward a square or a diamond), cut flat below or above, open in its middle
    const auto power = [&](double v) { return p.shape == 2.0 ? v * v : (v > 0 ? detmath::pow(v, p.shape) : 0.0); };
    // (a hollow one is open to one side: no cell of it lies in the gap, nor so near it that its clump would reach
    // into it)
    const double ring = 0.5 * (1.0 + p.hollow) * std::sqrt(p.rx * p.ry);
    const double pad = 0.3 * p.cell / (6.2832 * std::max(1.0, ring));
    const auto in_gap = [&](double u, double v) {
        if (p.hollow <= 0 || p.gap <= 0) return false;
        double turn = detmath::atan2_turns(v, u) - p.gap_at;
        turn -= std::floor(turn + 0.5);
        return (turn < 0 ? -turn : turn) < p.gap * 0.5 + pad;
    };
    const auto inside = [&](double u, double v) {
        const double d = power(u < 0 ? -u : u) + power(v < 0 ? -v : v);
        return d <= 1.0 && v <= p.flat_from && v >= -p.flat_above && (p.hollow <= 0 || d >= power(p.hollow)) && !in_gap(u, v);
    };
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) allowed.at(i, j) = inside(u_of(i), v_of(j)) ? 1 : 0;
    // the growth starts in its middle; where the middle is not of it (a hollow mass, a mass cut off above its middle), in
    // the cell of it nearest the middle, the upper one first
    int si = gw / 2, sj = std::min(gh / 2, gh - 1);
    if (!allowed.at(si, gh / 2)) {
        int best = -1;
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i) {
                const int d = (i - gw / 2) * (i - gw / 2) * 4 + (j - gh / 2) * (j - gh / 2) * 4 + (j > gh / 2 ? 1 : 0);
                if (allowed.at(i, j) && (best < 0 || d < best)) best = d, si = i, sj = j;
            }
        if (best < 0) allowed.at(gw / 2, gh / 2) = 1, si = gw / 2, sj = gh / 2;
    }
    seed.at(si, sj) = 1;
    const int cells = count_on(allowed);
    // (a hollow mass is whole: a growth around its ring would stop where the ring is one cell thin; and so is a
    // mass of a few cells, which would lose half its width with one of them)
    const Grid grown = p.hollow > 0 || cells <= 6 ? allowed : eden(seed, std::max(1, static_cast<int>(cells * p.fill)) - 1, r.fork(1), false, &allowed);

    // the boughs
    Labels lab(gw, gh);
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) lab.at(i, j) = grown.get(i, j) ? 0 : Labels::kWall;
    SeedParams sp;
    sp.min_dist = p.boughs * 0.9;
    sp.max_dist = p.boughs * 1.15;
    sp.clear = 0;
    sp.stretch_x = 1.15;
    const int count = scatter_seeds(lab, sp, 1, r.fork(2), false) - 1;
    RaceParams rp;
    rp.jitter = 500;
    rp.joints = false;
    lab = growth_race(lab, rp, r.fork(3), false);
    struct Bough {
        double x = 0, y = 0, rx = 0, ry = 0, z = 0, light = 0;
        int cells = 0;
    };
    std::vector<Bough> boughs(static_cast<std::size_t>(count) + 1);
    const auto bough_of = [&](int i, int j) {
        const uint16_t l = lab.get(i, j);
        return Labels::region(l) && l <= count ? static_cast<int>(l) : 0;
    };
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) {
            if (!grown.get(i, j)) continue;
            Bough& b = boughs[static_cast<std::size_t>(bough_of(i, j))];
            b.x += p.cx + u_of(i) * p.rx;
            b.y += p.cy + v_of(j) * p.ry;
            ++b.cells;
        }
    for (Bough& b : boughs) {
        if (!b.cells) continue;
        b.x = b.x / b.cells;
        b.y = b.y / b.cells;
    }
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) {
            if (!grown.get(i, j)) continue;
            Bough& b = boughs[static_cast<std::size_t>(bough_of(i, j))];
            const double dx = p.cx + u_of(i) * p.rx - b.x, dy = p.cy + v_of(j) * p.ry - b.y;
            b.rx = std::max(b.rx, dx < 0 ? -dx : dx);
            b.ry = std::max(b.ry, dy < 0 ? -dy : dy);
        }
    for (Bough& b : boughs) {
        if (!b.cells) continue;
        b.rx += cell_x * 0.75;
        b.ry += cell_y * 0.75;
        const double u = (b.x - p.cx) / p.rx, v = (b.y - p.cy) / p.ry;
        // which lies on top: the higher on the crown, whose top lies up and a little to the left of its middle
        b.z = 1.0 - (u + 0.10) * (u + 0.10) - (v + 0.25) * (v + 0.25);
        const double up = 1.0 - u * u - v * v;
        b.light = p.light_u * u + p.light_v * v + 0.45 * (up > 0 ? std::sqrt(up) : 0.0);
    }

    std::vector<Clump> out;
    // how a clump lies on its bough, and how it faces the light
    const auto place = [&](Clump& c, double lift, int mood) {
        const Bough& b = boughs[static_cast<std::size_t>(c.bough)];
        double u = (c.x - b.x) / b.rx, v = (c.y - b.y) / b.ry;
        const double far = u * u + v * v;
        if (far > 1.0) {
            const double back = 1.0 / std::sqrt(far);
            u = u * back;
            v = v * back;
        }
        c.z = b.z + 0.30 * (1.0 - (u + 0.10) * (u + 0.10) - (v + 0.25) * (v + 0.25)) + lift;
        const double up = 1.0 - u * u - v * v;
        const double own = p.light_u * u + p.light_v * v + 0.45 * (up > 0 ? std::sqrt(up) : 0.0);
        const double light = 0.50 * b.light + 0.62 * own;
        int level = light > 0.70 ? 5 : (light > 0.42 ? 4 : (light > 0.12 ? 3 : (light > -0.20 ? 2 : 1)));
        if (mood == 0) ++level;  // a clump here and there is out of step
        else if (mood == 1) --level;
        c.level = std::clamp(level + p.bias, 0, kLevelCount - 2);
    };
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) {
            if (!grown.get(i, j)) continue;
            FeatureRng rc = r.fork(100 + static_cast<uint64_t>(j) * 64 + static_cast<uint64_t>(i));
            const double jx = rc.range(-1.0, 1.0);
            const double jy = rc.range(-1.0, 1.0);
            const double size = rc.uniform();
            const double lift = rc.range(-0.04, 0.04);
            const int mood = rc.below(12);
            Clump c;
            c.bough = bough_of(i, j);
            c.x = p.cx + u_of(i) * p.rx + jx * cell_x * 0.26;
            c.y = p.cy + v_of(j) * p.ry + jy * cell_y * 0.26;
            c.r = p.cell * (size < 0.2 ? 1.12 : (size < 0.75 ? 0.94 : 0.80));
            c.lobes = 5 + rc.below(3);
            c.turn = rc.uniform();
            place(c, lift, mood);
            out.push_back(c);
            // On the rim of the crown small tufts stick out from under the
            // clumps, a pixel or two: its outline is one of leaves.
            const bool rim = !grown.open(i - 1, j) || !grown.open(i + 1, j) || !grown.open(i, j - 1) || !grown.open(i, j + 1);
            if (!rim) continue;
            const int tufts = 1 + rc.below(2);
            for (int n = 0; n < tufts; ++n) {
                FeatureRng rt = rc.fork(10 + static_cast<uint64_t>(n));
                // outward: away from the cells of the crown beside this one
                double ox = (grown.open(i - 1, j) ? 1.0 : 0.0) - (grown.open(i + 1, j) ? 1.0 : 0.0);
                double oy = (grown.open(i, j - 1) ? 1.0 : 0.0) - (grown.open(i, j + 1) ? 1.0 : 0.0);
                if (ox == 0 && oy == 0) ox = u_of(i) < 0 ? -1.0 : 1.0;
                const double side = rt.range(-0.7, 0.7);
                const double out_by = rt.range(0.42, 0.66);
                const double small = rt.range(0.50, 0.66);
                const double norm = std::sqrt(ox * ox + oy * oy);
                Clump t;
                t.bough = c.bough;
                t.x = c.x + (ox / norm * out_by - oy / norm * side) * cell_x;
                t.y = c.y + (oy / norm * out_by + ox / norm * side) * cell_y;
                if (p.flat_from < 1.0 && t.y > c.y) t.y = c.y;  // (nothing sticks out under a bush)
                t.r = p.cell * small;
                t.lobes = 4 + rt.below(2);
                t.turn = rt.uniform();
                place(t, 0.0, 9);
                t.z = c.z - 0.12;
                t.level = std::max(0, std::min(t.level, c.level));
                out.push_back(t);
            }
        }
    // in the view: the middles of the clumps nearer the middle of the crown, as many rows as the view shows
    if (p.squeeze != 1.0)
        for (Clump& c : out) c.y = p.cy + (c.y - p.cy) * p.squeeze;
    fit_clumps(out, p);
    return out;
}

Crown lay_crown(int w, int h, std::vector<Clump> clumps) {
    Crown k;
    k.w = w, k.h = h;
    k.clumps = std::move(clumps);
    k.own.assign(static_cast<std::size_t>(w) * h, -1);
    for (std::size_t n = 0; n < k.clumps.size(); ++n) {
        const Clump& c = k.clumps[n];
        const int reach = static_cast<int>(c.r) + 2;
        for (int y = std::max(0, static_cast<int>(c.y) - reach); y <= std::min(h - 1, static_cast<int>(c.y) + reach); ++y)
            for (int x = std::max(0, static_cast<int>(c.x) - reach); x <= std::min(w - 1, static_cast<int>(c.x) + reach); ++x) {
                if (!covers(c, x, y)) continue;
                int& top = k.own[static_cast<std::size_t>(y) * w + x];
                if (top < 0 || k.clumps[static_cast<std::size_t>(top)].z < c.z) top = static_cast<int>(n);
            }
    }
    // no pixel of a clump stands alone among others
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int me = k.at(x, y);
            if (me < 0 || k.at(x - 1, y) == me || k.at(x + 1, y) == me || k.at(x, y - 1) == me || k.at(x, y + 1) == me) continue;
            const int other = k.at(x - 1, y) >= 0 ? k.at(x - 1, y) : (k.at(x, y - 1) >= 0 ? k.at(x, y - 1) : (k.at(x + 1, y) >= 0 ? k.at(x + 1, y) : k.at(x, y + 1)));
            k.own[static_cast<std::size_t>(y) * w + x] = other;
        }
    return k;
}

// Draws a crown into a sprite. A clump is one flat tone. Between the clumps
// of one bough there is only a thin line of shade; a bough throws a shadow in
// two steps, two tones darker and then one, on the bough below and to the
// right of it, and its rim is a tone lighter where it faces the light over a
// lower one. The rim of the whole crown is dark where it turns from the light.
void draw_crown(Sprite& s, const Crown& k, FeatureRng r, const Style& style, const Grid* before, bool dusk) {
    (void)dusk;  // (what glows is marked so on its clumps)
    const auto clump_at = [&](int x, int y) -> const Clump* { return k.at(x, y) < 0 ? nullptr : &k.clumps[static_cast<std::size_t>(k.at(x, y))]; };
    for (int y = 0; y < k.h; ++y)
        for (int x = 0; x < k.w; ++x) {
            const int me = k.at(x, y);
            if (me < 0) continue;
            const Clump& c = k.clumps[static_cast<std::size_t>(me)];
            // a higher clump there: 2 of another bough, 1 of this one
            const auto higher = [&](int dx, int dy) {
                const Clump* o = clump_at(x + dx, y + dy);
                return !o || o == &c || o->z <= c.z ? 0 : (o->bough != c.bough ? 2 : (o->level >= c.level + 2 ? 1 : 0));
            };
            const auto lower = [&](int dx, int dy) {
                const Clump* o = clump_at(x + dx, y + dy);
                return o && o != &c && o->z < c.z && o->bough != c.bough;
            };
            const int near = std::max({higher(-1, -1), higher(0, -1), higher(-1, 0)});
            const int next = std::max({higher(-2, -2), higher(-1, -2), higher(-2, -1), higher(0, -2), higher(-2, 0)});
            const Level level = level_of(c);
            int tone = level.tone;
            if (near == 2) tone -= c.level >= 2 ? 2 : 1;
            else if (near == 1 || next == 2) tone -= 1;
            else if (lower(0, -1) || lower(-1, 0)) tone += 1;
            // the outline of the crown: a tone darker all around, two where it turns from the light
            // (a style's contour: fainter or stronger)
            if (!k.leaf(x + 1, y) || !k.leaf(x, y + 1)) tone = std::min<int>(tone, level.tone) + restep(c.level >= 2 ? -2 : -1, style);
            else if (!k.leaf(x - 1, y) || !k.leaf(x, y - 1)) tone = std::min<int>(tone, level.tone) + restep(-1, style);
            if (before && before->get(x, y)) continue;  // (it is there, behind what stands before it)
            s.put(x, y, Ink{level.ramp, static_cast<uint8_t>(std::clamp(tone, 2, 8)), kTop});
        }
    // Leaf marks: within a stretch of one tone, a leaf here and there in the
    // next tone: a darker one in the light, a lighter one in the shade. Few,
    // and never two together: the masses carry the crown.
    const int step_x = 5, step_y = 4;
    for (int cy = 0; cy * step_y < k.h; ++cy)
        for (int cx = 0; cx * step_x < k.w; ++cx) {
            FeatureRng rc = r.fork(static_cast<uint64_t>(cy) * 256 + static_cast<uint64_t>(cx));
            if (!rc.chance(0.72)) continue;
            const int ox = rc.below(step_x);
            const int oy = rc.below(step_y);
            const int shape = rc.below(4);  // a pixel, two side by side, two slanted
            const bool flip = rc.chance(0.5);
            const int x = cx * step_x + ox, y = cy * step_y + oy;
            if (k.at(x, y) < 0) continue;
            const Clump& c = k.clumps[static_cast<std::size_t>(k.at(x, y))];
            const Ink here = s.get(x, y);
            if (here.kind != kTop) continue;  // (something stands before the leaves here)
            const int x2 = shape == 0 ? x : x + 1, y2 = shape >= 2 ? y + 1 : y;
            // only on a plain stretch
            bool plain = true;
            for (int dy = -1; dy <= y2 - y + 1; ++dy)
                for (int dx = -1; dx <= x2 - x + 1; ++dx) {
                    const Ink o = s.get(x + dx, y + dy);
                    plain = plain && k.leaf(x + dx, y + dy) && o.ramp == here.ramp && o.tone == here.tone && o.kind == here.kind;
                }
            if (!plain) continue;
            // Near another tone of the crown the leaf is of that tone, as if
            // it had come loose from there: so the masses meet in leaves.
            const bool lighter = c.level <= 2 || (c.level == 3 && flip);
            Ink mark{here.ramp, static_cast<uint8_t>(std::clamp(here.tone + (lighter ? 1 : -1), 2, 8)), kTop};
            int best = 99;
            for (int dy = -4; dy <= 4; ++dy)
                for (int dx = -4; dx <= 4; ++dx) {
                    const int d = dx * dx + dy * dy;
                    if (d >= best || d > 16 || !k.leaf(x + dx, y + dy)) continue;
                    const Ink o = s.get(x + dx, y + dy);
                    if (o.kind != kTop || (o.ramp == here.ramp && o.tone == here.tone)) continue;
                    best = d;
                    mark = Ink{o.ramp, o.tone, kTop};
                }
            s.put(x, y, mark);
            if (shape != 0) s.put(x2, y2, mark);
        }
}

// ---------------------------------------------------------------- tiers --

// Tiers of boughs around a stem, each lying over the one below. The lower
// edge of a tier is jagged, where its boughs end, and sags in the middle,
// where they come toward the viewer; it throws a shadow on the tier below.
// Every bough is of one tone: those on the left are in the light, those on
// the right in shade, and a dark line runs up between two of them from where
// they part. A plate is a level disc of leaf with a rim: its boughs run from
// back to front. In the snow, snow lies on every tier: white on the boughs
// in the light, blue on those in shade; the ends of the boughs hang out from
// under it, and so does what lies in the shadow of the tier above.
void draw_tiers(const Scale& S, Sprite& s, Grid& body, FeatureRng r, const std::vector<TierShape>& tiers, int first, PlantRole role, double sag, const Style& style, bool snowy, bool dusk) {
    const int W = s.w(), H = s.h(), count = static_cast<int>(tiers.size());
    Grid mine(W, H);   // 1 + the tier that shows at a pixel
    Grid part(W, H);   // of a bough: 1 its end, 2 the gap beside it, 3 the rim of a plate, 0 the rest
    Grid shade(W, H);  // how a bough faces the light: 0 (in the sun) to 4
    for (int t = count - 1; t >= 0; --t) {
        const TierShape& ts = tiers[static_cast<std::size_t>(t)];
        FeatureRng rt = r.fork(10 + static_cast<uint64_t>(t));
        const int y0 = ts.y0, y1 = std::max(ts.y0 + 1, ts.y1);
        const double wide = std::max(S.d(2.5), ts.wide);
        const int slip = rt.below(3) - 1;
        const int tooth = t == 0 ? S.pick(2, 3, 3) : S.pick(2, 3, 3) + rt.below(2);
        const int phase = rt.below(tooth);
        const uint64_t moods = rt.next();
        const double ax = ts.ax + (ts.plate ? 0.0 : slip * 0.5);  // the tip of the tier, from which its boughs fan out
        const double ay = y0 - S.d(2.0);
        // how far the lower edge sags in the middle: the front half of the level circle where the boughs end
        const double drop = (y1 - y0) * sag;
        // a plate: its disc shows so many rows each way around its middle row, and its rim below
        const int rim = ts.plate ? std::max(1, y1 - y0 - rounded(2 * ts.rows)) : 0;
        const double yc = y0 + ts.rows;
        for (int x = static_cast<int>(std::floor(ax - wide)) - 1; x <= static_cast<int>(std::ceil(ax + wide)) + 1; ++x) {
            const double u = (x + 0.5 - ax) / wide;
            if (u < -1.0 || u > 1.0) continue;
            const int place = (x + phase + 64 * tooth) % tooth;
            int low, high, xe = x;
            if (ts.plate) {
                const double half = ts.rows * std::sqrt(1.0 - u * u);
                high = rounded(yc - half);
                low = rounded(yc + half) + rim - 1 + (place == 0 && !S.small() ? -1 : 0);
                if (low < high) low = high;
            } else {
                // the lower edge: an arc that sags in the middle, with a tooth for every bough
                const int jag = place == tooth / 2 ? 0 : (place == 0 ? -2 : -1);
                low = y1 - rounded(drop * u * u) + jag;
                // the upper edge: the tier narrows to a point at its top
                const double au = u < 0 ? -u : u;
                high = y0 + rounded((y1 - y0) * 0.62 * au);
            }
            for (int y = high; y <= low; ++y) {
                if (!mine.inside(x, y)) continue;
                if (!ts.plate) {
                    // Which bough this is: the one that ends where the line from
                    // the tip through this pixel meets the lower edge.
                    const double dx = (x + 0.5 - ax) / wide, dy = y + 0.5 - ay;
                    const double bend = drop * dx * dx;
                    const double reach = bend > 1e-9 ? (std::sqrt(dy * dy + 4.0 * bend * (y1 + 0.5 - ay)) - dy) / (2.0 * bend) : (y1 + 0.5 - ay) / dy;
                    xe = static_cast<int>(ax + reach * (x + 0.5 - ax) + 64.0 * tooth) - 64 * tooth;
                }
                const int bough = (xe + phase + 64 * tooth) / tooth;
                const int at = (xe + phase + 64 * tooth) % tooth;
                // the bough as a whole faces the light or does not: by where it ends
                const double ub = ((bough * tooth - phase - 64 * tooth) + tooth * 0.5 - ax) / wide;
                int dark = ub < -0.52 ? 0 : (ub < -0.12 ? 1 : (ub < 0.30 ? 2 : (ub < 0.66 ? 3 : 4)));
                // (the face of a plate lies open to the sky: it is light across most of its width, and that of the top
                // plate, which nothing shades, a step lighter)
                if (ts.plate) dark = ub < -0.30 ? 1 : (ub < 0.40 ? 2 : (ub < 0.74 ? 3 : 4));
                if (ts.plate && t == 0) --dark;
                if ((moods >> (bough & 31) & 7) == 0 && dark < 4) ++dark;  // one here and there hangs in the shade of its neighbour
                mine.at(x, y) = static_cast<uint8_t>(1 + t);
                if (ts.plate) part.at(x, y) = static_cast<uint8_t>(y > low - rim && low - high >= rim ? 3 : (at == 0 && y > low - rim - S.px(2) ? 2 : 0));
                else part.at(x, y) = static_cast<uint8_t>(y == low && place == tooth / 2 ? 1 : (at == 0 && y > low - S.px(5) ? 2 : 0));
                shade.at(x, y) = static_cast<uint8_t>(dark);
            }
        }
    }
    static const Level kNeedleBough[5] = {{kNeedleLit, 6}, {kNeedleLit, 5}, {kNeedle, 5}, {kNeedle, 4}, {kNeedle, 3}};
    static const Level kLeafBough[5] = {{kLeafLit, 7}, {kLeafLit, 5}, {kLeaf, 5}, {kLeaf, 4}, {kLeafDeep, 4}};
    static const Level kWhiteBough[5] = {{kWhite, 7}, {kWhite, 5}, {kWhite, 4}, {kWhite, 3}, {kWhite, 2}};  // (its light tones lie close together)
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int me = mine.at(x, y);
            if (!me) continue;
            body.at(x, y) = static_cast<uint8_t>(std::min(255, first + me));
            const auto over = [&](int dx, int dy) { return mine.open(x + dx, y + dy) != 0 && mine.open(x + dx, y + dy) < me; };  // a tier above this one
            const int facing = shade.at(x, y);
            const bool flower = role == PlantRole::yellow || role == PlantRole::pink || role == PlantRole::violet || role == PlantRole::red;
            // (any other colour: one ramp; what glows is lit from inside, its boughs bright all round, brighter at dusk)
            const Level other = role == PlantRole::glow ? Level{role_ramps(role).plain, static_cast<uint8_t>(std::min(8, 7 - facing / 2 + (dusk ? 1 : 0)))}
                                                        : Level{role_ramps(role).plain, static_cast<uint8_t>(7 - facing)};
            const Level level = role == PlantRole::needle ? kNeedleBough[facing]
                                : (role == PlantRole::leaf ? kLeafBough[facing]
                                                           : (role == PlantRole::white ? kWhiteBough[facing] : (flower ? Level{flower_ramp(role), static_cast<uint8_t>(7 - facing)} : other)));
            int tone = level.tone;
            if (over(0, -1) || over(-1, -1)) tone -= 2;       // in the shadow of the tier above
            else if (!S.small() && (over(0, -2) || over(-1, -2) || over(-2, -2))) tone -= 1;
            else if (part.at(x, y) == 2) tone -= 1;            // the gap between two boughs
            else if (part.at(x, y) == 3) tone -= 1;            // the rim of a plate
            else if (part.at(x, y) == 1 && facing <= 2) tone += 1;  // the end of a bough in the light
            else if ((mine.open(x, y - 1) == 0 || mine.open(x - 1, y) == 0) && facing <= 3) tone += restep(1, style);  // the rim that faces the light
            if (mine.open(x + 1, y) == 0 && facing >= 3) tone += restep(-1, style);  // the rim that turns from it
            s.put(x, y, Ink{level.ramp, static_cast<uint8_t>(std::clamp(tone, 1, 8)), kTop});
            if (!snowy || over(0, -1) || over(-1, -1) || part.at(x, y) == 3 || mine.open(x, y + 1) != me || mine.open(x, y + 2) != me) continue;
            const bool dim = part.at(x, y) == 2 || over(0, -2) || over(-1, -2) || over(-2, -2);  // between two boughs, or near the shadow
            if (facing <= 1) s.put(x, y, dim ? Ink{kSnow, 6, kTop} : Ink{kSnow, 8, kTop});
            else if (facing == 2) s.put(x, y, dim ? Ink{kSnowShade, 7, kTop} : Ink{kSnow, 6, kTop});
            else s.put(x, y, dim ? Ink{kSnowShade, 5, kTop} : Ink{kSnowShade, 6, kTop});
        }
}

// ------------------------------------------------------------ wild arms --

// Limbs grown by diffusion-limited aggregation on a coarse grid: particles
// that drift down from the sky stick where they touch the tree, so that it
// grows toward them and forks. Limbs that would only run along the ground
// are not wanted: the particles may settle in a funnel that opens upward.
Grid grow_wild(FeatureRng r, int gw, int gh) {
    Grid g(gw, gh), funnel(gw, gh, 1);
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            const int out = std::abs(x - gw / 2), up = gh - 1 - y;
            funnel.at(x, y) = out <= 1 + up * 3 / 2 ? 1 : 0;
        }
    for (int k = 1; k <= std::min(3, gh); ++k) g.at(gw / 2, gh - k) = 1;
    // dla() lets a particle stick wherever it touches: the funnel is kept by leaving out the cells outside it
    Grid grown = dla(g, gw * gh / 2, r, false, 0, 260);
    for (std::size_t i = 0; i < grown.v.size(); ++i) grown.v[i] = grown.v[i] && funnel.v[i];
    return grown;
}

namespace {

// The cells of a wild growth that stay, from the root outward, and on which
// cell each hangs: on the neighbour through which the trunk is nearest
// (straight before slanted). Short twigs are shed: of the cells that hang on
// one, the one with the longest way to a tip stays; another only if its way
// is `twig` cells long.
std::vector<int> wild_kept(const Grid& g, int twig, std::vector<int>& parent) {
    const int gw = g.w, gh = g.h;
    std::vector<int> order;
    parent.assign(static_cast<std::size_t>(gw) * gh, -1);
    const int root = (gh - 1) * gw + gw / 2;
    parent[static_cast<std::size_t>(root)] = root;
    order.push_back(root);
    for (std::size_t q = 0; q < order.size(); ++q) {
        const int at = order[q], cx = at % gw, cy = at / gw;
        static const int kStep[8][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
        for (const auto& d : kStep) {
            const int nx = cx + d[0], ny = cy + d[1];
            if (!g.inside(nx, ny) || !g.get(nx, ny) || parent[static_cast<std::size_t>(ny) * gw + nx] >= 0) continue;
            parent[static_cast<std::size_t>(ny) * gw + nx] = at;
            order.push_back(ny * gw + nx);
        }
    }
    std::vector<int> reach(parent.size(), 0), longest(parent.size(), -1), kept{root};
    std::vector<uint8_t> keep(parent.size(), 0);
    for (std::size_t q = order.size(); q-- > 1;) {
        const int at = order[q], to = parent[static_cast<std::size_t>(at)];
        if (reach[static_cast<std::size_t>(at)] + 1 <= reach[static_cast<std::size_t>(to)]) continue;
        reach[static_cast<std::size_t>(to)] = reach[static_cast<std::size_t>(at)] + 1;
        longest[static_cast<std::size_t>(to)] = at;
    }
    keep[static_cast<std::size_t>(root)] = 1;
    for (std::size_t q = 1; q < order.size(); ++q) {
        const int at = order[q], to = parent[static_cast<std::size_t>(at)];
        if (!keep[static_cast<std::size_t>(to)] || (longest[static_cast<std::size_t>(to)] != at && reach[static_cast<std::size_t>(at)] + 1 < twig)) continue;
        keep[static_cast<std::size_t>(at)] = 1;
        kept.push_back(at);
    }
    return kept;
}

}  // namespace

WildSpan wild_span(const Grid& g, int twig) {
    std::vector<int> parent;
    const std::vector<int> order = wild_kept(g, twig, parent);
    std::vector<uint8_t> carries(parent.size(), 0);
    for (std::size_t q = 1; q < order.size(); ++q) carries[static_cast<std::size_t>(parent[static_cast<std::size_t>(order[q])])] = 1;
    WildSpan span;
    int x0 = g.w, x1 = -1, y0 = g.h;
    for (std::size_t q = 0; q < order.size(); ++q) {
        const int x = order[q] % g.w, y = order[q] / g.w;
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y);
        span.tips += q > 0 && !carries[static_cast<std::size_t>(order[q])];
    }
    span.wide = x1 - x0 + 1;
    span.tall = g.h - y0;
    return span;
}

std::vector<std::vector<int>> wild_twigs(const Grid& g, int twig) {
    std::vector<int> parent;
    const std::vector<int> order = wild_kept(g, twig, parent);
    std::vector<int> kids(parent.size(), 0);
    for (std::size_t q = 1; q < order.size(); ++q) ++kids[static_cast<std::size_t>(parent[static_cast<std::size_t>(order[q])])];
    std::vector<std::vector<int>> out;
    for (std::size_t q = 1; q < order.size(); ++q) {
        if (kids[static_cast<std::size_t>(order[q])]) continue;
        std::vector<int> cells;
        for (int at = order[q]; at != order[0] && kids[static_cast<std::size_t>(at)] <= 1; at = parent[static_cast<std::size_t>(at)]) cells.push_back(at);
        out.push_back(std::move(cells));
    }
    return out;
}

// A limb is as thick as the weight of what it carries, and lit along its
// left.
void draw_wild(const Scale& S, Sprite& s, Grid& mine, const Grid& g, int x, int y, int cell, int width, int twig, uint8_t ramp) {
    (void)S;
    const int gw = g.w, gh = g.h;
    // what a cell carries is all that hangs on it
    std::vector<int> parent;
    const std::vector<int> order = wild_kept(g, twig, parent);
    std::vector<int> load(static_cast<std::size_t>(gw) * gh, 0);
    const int root = (gh - 1) * gw + gw / 2;
    for (std::size_t q = order.size(); q-- > 0;) {
        const int at = order[q];
        ++load[static_cast<std::size_t>(at)];
        if (at != root) load[static_cast<std::size_t>(parent[static_cast<std::size_t>(at)])] += load[static_cast<std::size_t>(at)];
    }
    // Limbs. A limb runs from every second cell to the one two before it, in
    // a straight line: so it may run slanted, and a stair of cells is a
    // slope. It is as thick as its load asks; the thinnest are crisp lines.
    std::vector<int> depth(static_cast<std::size_t>(gw) * gh, 0), kids(static_cast<std::size_t>(gw) * gh, 0);
    for (std::size_t q = 1; q < order.size(); ++q) {
        const int at = order[q], to = parent[static_cast<std::size_t>(at)];
        depth[static_cast<std::size_t>(at)] = depth[static_cast<std::size_t>(to)] + 1;
        ++kids[static_cast<std::size_t>(to)];
    }
    const auto px_of = [&](int at) { return x + (at % gw - gw / 2) * cell; };
    const auto py_of = [&](int at) { return y - (gh - 1 - at / gw) * cell; };
    const int total = load[static_cast<std::size_t>(root)];
    const auto thick_of = [&](int carried) {
        return carried * 3 >= total ? std::max(1, width - 1) : (carried * 7 >= total ? std::max(std::min(2, width), width - 2) : (carried * 20 >= total && carried >= 4 ? std::min(2, std::max(1, width - 1)) : 1));
    };
    for (int pass = 1; pass <= 3; ++pass)  // twigs first, then what carries them
        for (std::size_t q = order.size(); q-- > 1;) {
            const int at = order[q];
            const int deep = depth[static_cast<std::size_t>(at)];
            int to = parent[static_cast<std::size_t>(at)];
            if (deep % 2 == 0) to = parent[static_cast<std::size_t>(to)];
            else if (kids[static_cast<std::size_t>(at)] || kids[static_cast<std::size_t>(to)] > 1) continue;  // (an odd cell is drawn only as the tip of a twig)
            const int carried = load[static_cast<std::size_t>(at)];
            const int thick = thick_of(carried);
            if ((thick == 1 ? 1 : (thick == 2 ? 2 : 3)) != pass) continue;
            const int x0 = px_of(at), y0 = py_of(at), x1 = px_of(to), y1 = py_of(to);
            const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
            const bool level = std::abs(x1 - x0) > std::abs(y1 - y0);  // a limb that runs level is thick downward
            for (int k = 0; k <= steps; ++k) {
                const int lx = x0 + rounded((x1 - x0) * static_cast<double>(k) / std::max(1, steps));
                const int ly = y0 + rounded((y1 - y0) * static_cast<double>(k) / std::max(1, steps));
                for (int i = 0; i < thick; ++i) {
                    const double t = (i + 0.5) / thick;
                    const int tone = thick == 1 ? (carried <= 2 ? 4 : 5) : (t < 0.3 ? 6 : (t < 0.55 ? 5 : (t < 0.8 ? 4 : 3)));
                    const Ink ink{ramp, static_cast<uint8_t>(tone), thick == 1 ? static_cast<uint8_t>(kCrisp) : static_cast<uint8_t>(kBody)};
                    const int qx = level ? lx : lx - thick / 2 + i, qy = level ? ly - thick / 2 + i : ly;
                    if (!s.inside(qx, qy)) continue;
                    s.put(qx, qy, ink);
                    mine.at(qx, qy) = 1;
                }
            }
        }
}

uint8_t bark_ramp(PlantRole role) {
    if (role == PlantRole::bark || role == PlantRole::pine_bark || role == PlantRole::pale_bark) return role == PlantRole::pine_bark ? kBarkPine : (role == PlantRole::pale_bark ? kBarkPale : kBark);
    return role_ramps(role).plain;  // (a body of any other colour)
}

RoleRamps role_ramps(PlantRole role) {
    switch (role) {
        case PlantRole::leaf: return {kLeafDeep, kLeaf, kLeafLit};
        case PlantRole::needle: return {kNeedle, kNeedle, kNeedleLit};
        case PlantRole::bark: return {kBark, kBark, kBark};
        case PlantRole::pine_bark: return {kBarkPine, kBarkPine, kBarkPine};
        case PlantRole::pale_bark: return {kBarkPale, kBarkPale, kBarkPale};
        case PlantRole::fruit: return {kFruit, kFruit, kFruit};
        case PlantRole::white: return {kWhite, kWhite, kWhite};
        case PlantRole::yellow: return {kYellow, kYellow, kYellow};
        case PlantRole::pink: return {kPink, kPink, kPink};
        case PlantRole::violet: return {kViolet, kViolet, kViolet};
        case PlantRole::red: return {kRed, kRed, kRed};
        case PlantRole::glow: return {kGlow, kGlow, kGlow};
        case PlantRole::crystal: return {kCrystal, kCrystal, kCrystal};
        case PlantRole::flesh: return {kFlesh, kFlesh, kFlesh};
        default: return {kMoss, kMoss, kMoss};
    }
}

Ink role_ink(PlantRole role, int band, uint8_t kind) {
    const int b = std::clamp(band, 1, 8);
    const RoleRamps r = role_ramps(role);
    if (role == PlantRole::leaf) {
        // the hue turns with the light, as the clumps of a mass do
        if (b <= 3) return Ink{r.shade, static_cast<uint8_t>(b + 1), kind};
        if (b <= 5) return Ink{r.plain, static_cast<uint8_t>(b), kind};
        return Ink{r.sun, static_cast<uint8_t>(b), kind};
    }
    if (role == PlantRole::needle) return Ink{b >= 6 ? r.sun : r.plain, static_cast<uint8_t>(b), kind};
    // (the light tones of the white ramp lie close together: its steps lower on it)
    if (role == PlantRole::white) return Ink{r.plain, static_cast<uint8_t>(b == 8 ? 8 : std::max(1, b - 1)), kind};
    return Ink{r.plain, static_cast<uint8_t>(b), kind};
}

Ink tier_inside(PlantRole role) {
    if (role == PlantRole::needle) return Ink{kNeedle, 2, kTop};
    if (role == PlantRole::leaf) return Ink{kLeafDeep, 3, kTop};
    if (role == PlantRole::white || role == PlantRole::yellow || role == PlantRole::pink || role == PlantRole::violet || role == PlantRole::red) return Ink{flower_ramp(role), 2, kTop};
    return Ink{role_ramps(role).plain, 2, kTop};
}

}  // namespace spritegen::tiles::detail
