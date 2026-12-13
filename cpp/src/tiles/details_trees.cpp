// Tile generator: the tall things of the detail layer (see details.hpp):
// trees and bushes, for both views.
//
// A crown is not shaded as a ball. It is built from leaf clumps, each in one
// flat tone, that lie over each other like scales: the higher on the crown,
// the further on top. Where the clumps are is laid out by Eden growth on a
// coarse grid, so that no two crowns have the same outline. A clump shows a
// light rim where it faces the light over a lower one, and casts a shadow in
// two steps on the clump below and to the right of it. The crown as a whole
// is light where it faces the light and dark where it turns away, in bands,
// clump by clump.
//
// A pine is a stack of tiers of boughs, each with a jagged lower edge that
// throws a shadow on the tier below. A bare tree is grown by diffusion-limited
// aggregation: particles that wander down from the sky and stick where they
// touch the tree, so that the limbs reach for where the particles come from;
// a limb is as thick as what it carries.
//
// Top-down they stand in the view of what stands (see details_internal.hpp).
// A crown is a body of leaves round in its north-south section: as wide as
// it was, and as many rows tall as the view shows such a body that was
// designed as tall as the crown (in the first view, where a run back counted
// as a height does: a body round in that section shows rows in the
// proportion of the view's depth and height together, in the view of what
// stands 0.79 of what it was designed to show).
// So a crown shows less tall than it did; a tree stands as tall as it did,
// its top where it was, and more of its trunk shows. The lower edges of the
// tiers of a pine, the front halves of level circles, sag half as far. The
// clumps of a crown stay as many rows and columns as they were. Shadows are
// cast by the view's light: every clump of a crown from where it lies on its
// front, a pine as the cone it is, a trunk and the limbs of a bare tree from
// their heights.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "details_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles::detail {

namespace {

int rounded(double v) { return static_cast<int>(v < 0 ? v - 0.5 : v + 0.5); }

// ------------------------------------------------------------- the view --

// The rows of the screen that a body round in its north-south section shows
// in a view, for every row it was designed to show (in the first view, where
// a run back counted as a height does: its depth counts as a run back on the
// ground does, its height in full).
double section_rows(const Projection& V) { return std::hypot(V.rows_back(1.0), V.rows_up(1.0)) / std::hypot(1.0, 1.0); }
// ... of a crown designed `ry` rows tall each way.
int crown_rows(const Projection& V, int ry) { return rounded(ry * section_rows(V)); }

// A blot of shadow on the screen: its middle, and its reach across and down.
struct Blot {
    double x, y, rx, ry;
};
// The shadow on the ground of a level disc of radius r, z pixels up over the
// ground that shows on the screen at (x, gy), cast by the view's light.
Blot disc_shadow(const Projection& V, double x, double gy, double z, double r) {
    const V3 at = V.shadow(V3{x, V.ground(x, gy).y, z});
    return Blot{at.x, V.row(at), r, V.rows_back(r)};
}
// Blots of shadow on the ground where nothing of the thing is drawn, in two
// steps: the core where a pixel lies inside a blot (by half a pixel), a
// fringe as far again as `fringe` pixels beyond it.
void cast_blots(Sprite& s, const std::vector<Blot>& blots, double fringe) {
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (s.solid(x, y)) continue;
            int step = 0;
            for (const Blot& b : blots) {
                if (b.rx <= 0 || b.ry <= 0) continue;
                const double dx = x + 0.5 - b.x, dy = (y + 0.5 - b.y) * b.rx / b.ry;  // (across, in pixels across)
                const double d2 = dx * dx + dy * dy;
                if (d2 <= (b.rx - 0.5) * (b.rx - 0.5)) step = 2;
                else if (d2 <= (b.rx + fringe) * (b.rx + fringe)) step = std::max(step, 1);
                if (step == 2) break;
            }
            if (step) s.shadow(x, y, step);
        }
}
// The shadow of a trunk of radius r (a column of level discs) from the ground at (x, gy) up to z.
void trunk_blots(const Projection& V, std::vector<Blot>& out, double x, double gy, double z, double r) {
    for (double h = 0; h <= z; h += 1.0) out.push_back(disc_shadow(V, x, gy, h, r));
}

// ---------------------------------------------------------------- crown --

// How light a clump of foliage is, in seven steps: a ramp and a tone on it.
// The dark steps are of the ramp for shade, the light ones of the ramp for
// the sun, so that the hue turns with the light.
struct Level {
    uint8_t ramp, tone;
};
const Level kLevels[] = {{kLeafDeep, 3}, {kLeafDeep, 4}, {kLeaf, 4}, {kLeaf, 5}, {kLeafLit, 5}, {kLeafLit, 7}, {kLeafLit, 8}};
const int kLevelCount = static_cast<int>(sizeof kLevels / sizeof kLevels[0]);

struct Clump {
    double x = 0, y = 0;  // its middle
    double r = 4;         // half its width; it is flatter than wide
    double z = 0;         // of two that overlap, the higher lies on top
    int level = 3;
    int lobes = 6;        // scallops around its rim
    double turn = 0;      // where the first of them lies, in turns
    int bough = 0;        // the bough it is of
};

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

// What a crown is asked to be.
struct CrownPlan {
    double cx = 0, cy = 0;  // its middle
    double rx = 16, ry = 13;
    double cell = 4.6;      // clumps lie about this far apart
    double fill = 0.82;     // of the ellipse that the growth takes
    double flat_from = 2.0; // rows below cy / ry from which the crown is cut off (a bush stands on the ground): above 1, not at all
    double boughs = 2.8;    // boughs lie about this many clumps apart
    double light_u = -0.50, light_v = -0.62;  // where the light comes from: the left, and above
    int bias = 0;           // all its clumps so many levels lighter
    // How many rows of the screen a row of the crown as it is designed shows in the view (see section_rows): its clumps
    // are laid out and lit as designed, and their middles then lie so much nearer cy; each keeps its size.
    double squeeze = 1.0;
};

// The clumps of a crown. Eden growth from its middle over a coarse grid
// decides which cells of the ellipse carry a clump; a growth race from a few
// seeds shares the cells out among boughs. Every bough is a mass of its own:
// light where it faces the light and dark where it turns from it, and it lies
// over the boughs further down the crown. So a crown is a bunch of lit tops
// with shade between them, not one ball.
std::vector<Clump> grow_crown(FeatureRng r, const CrownPlan& p) {
    const double cell_x = p.cell, cell_y = p.cell / kFlat;
    const int gw = static_cast<int>(2 * p.rx / cell_x) + 3, gh = static_cast<int>(2 * p.ry / cell_y) + 3;
    Grid allowed(gw, gh), seed(gw, gh);
    const auto u_of = [&](int i) { return (i + 0.5 - gw * 0.5) * cell_x / p.rx; };
    const auto v_of = [&](int j) { return (j + 0.5 - gh * 0.5) * cell_y / p.ry; };
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) allowed.at(i, j) = u_of(i) * u_of(i) + v_of(j) * v_of(j) <= 1.0 && v_of(j) <= p.flat_from ? 1 : 0;
    seed.at(gw / 2, std::min(gh / 2, gh - 1)) = 1;
    allowed.at(gw / 2, gh / 2) = 1;
    const int cells = count_on(allowed);
    const Grid grown = eden(seed, std::max(1, static_cast<int>(cells * p.fill)) - 1, r.fork(1), false, &allowed);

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
    return out;
}

// A crown as it is drawn: which clump shows at every pixel.
struct Crown {
    int w = 0, h = 0;
    std::vector<Clump> clumps;
    std::vector<int> own;  // per pixel: the clump that shows there, or -1
    int at(int x, int y) const { return x < 0 || y < 0 || x >= w || y >= h ? -1 : own[static_cast<std::size_t>(y) * w + x]; }
    bool leaf(int x, int y) const { return at(x, y) >= 0; }
};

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
void draw_crown(Sprite& s, const Crown& k, FeatureRng r, const Style& style) {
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
            Level level = kLevels[c.level];
            int tone = level.tone;
            if (near == 2) tone -= c.level >= 2 ? 2 : 1;
            else if (near == 1 || next == 2) tone -= 1;
            else if (lower(0, -1) || lower(-1, 0)) tone += 1;
            // the outline of the crown: a tone darker all around, two where it turns from the light
            // (a style's contour: fainter or stronger)
            if (!k.leaf(x + 1, y) || !k.leaf(x, y + 1)) tone = std::min<int>(tone, level.tone) + restep(c.level >= 2 ? -2 : -1, style);
            else if (!k.leaf(x - 1, y) || !k.leaf(x, y - 1)) tone = std::min<int>(tone, level.tone) + restep(-1, style);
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

// The shadow of a crown on the ground, cast by the view's light: every clump
// a ball of leaves where it lies on the front of the crown, a body round in
// its north-south section with its middle (p.cx, p.cy) on the screen, over
// the ground at row fy, p.rx across and p.ry p.squeeze rows tall each way. A clump
// casts its shadow from the point of the crown that its middle shows, as a
// level disc of its radius: so the outline of the shadow is that of the
// crown, laid on the ground where the light lays it.
void crown_blots(const Projection& V, std::vector<Blot>& out, const Crown& k, const CrownPlan& p, int fy) {
    const V3 middle{p.cx, V.ground(p.cx, fy).y, V.height_of_rows(fy - p.cy)};
    const double rc = V.row(middle), dc = V.depth(middle);
    const V3 ray = V.ray();
    const double n = ray.y * ray.y + ray.z * ray.z;
    const double rho = p.ry * p.squeeze / std::sqrt(n);  // its radius in that section, in pixels
    for (const Clump& c : k.clumps) {
        // the point of the section through the clump's column that the ray of its middle meets first (beyond the
        // outline of the section, the nearest the outline comes to the ray)
        const double u = (c.x - p.cx) / p.rx, r = rho * std::sqrt(std::max(0.0, 1.0 - u * u));
        const double along = std::sqrt(std::max(0.0, n * r * r - (c.y - rc) * (c.y - rc)));
        const V3 at = V.point(c.x, c.y, dc + along);
        const V3 lands = V.shadow(at);
        out.push_back(Blot{lands.x, V.row(lands), c.r, V.rows_back(c.r)});
    }
}

// ---------------------------------------------------------------- trunk --

// A trunk seen from the front: `height` rows up from its foot at (fx, fy),
// `width` pixels wide above its roots. Light on its left, shade on its
// right; furrows in the bark run up it (streaks: a line carries on, steps
// aside now and then, ends, begins). It widens into roots at its foot, with
// the ground showing between them.
void draw_trunk(const Scale& S, Sprite& s, FeatureRng r, int fx, int fy, int height, int width, uint8_t ramp, int lean) {
    StreakParams sp;
    sp.start = 0.30;
    sp.keep = 0.86;
    sp.wander = 0.10;
    sp.split = 0.03;
    sp.birth = 0.03;
    const Grid bark = streaks(width + 6, height + 3, sp, r.fork(1), false);
    FeatureRng rr = r.fork(2);
    const int toe_left = 1 + rr.below(2);
    const int toe_right = 1 + rr.below(2);
    for (int k = -1; k <= height; ++k) {
        // the foot is round: its middle stands a row lower than its sides
        const int flare = k <= 0 ? (S.small() ? 1 : 2) : (k == 1 && !S.small() ? 1 : 0);
        const int x0 = fx - width / 2 - flare - (k == 0 ? toe_left - 1 : 0) + rounded(lean * static_cast<double>(std::max(k, 0)) / std::max(1, height));
        const int x1 = x0 + width - 1 + 2 * flare + (k == 0 ? toe_left - 1 + toe_right - 1 : 0);
        for (int x = x0; x <= x1; ++x) {
            const int from_mid = std::abs(2 * x - (x0 + x1));
            if (k == -1 && from_mid > width - 1) continue;          // only the middle root reaches this far down
            if (k == 0 && width >= 4 && (x == x0 + 2 || x == x1 - 2) && from_mid > 1) continue;  // the ground between the roots
            const double t = (x - x0 + 0.5) / (x1 - x0 + 1);
            int tone = t < 0.2 ? 6 : (t < 0.45 ? 5 : (t < 0.7 ? 4 : (t < 0.88 ? 3 : 2)));
            if (k >= 2 && bark.open(x - x0 + 1, height - k) && tone > 2 && x > x0) --tone;
            if (k <= 0) tone = std::max(2, tone - 1);
            s.put(x, fy - k, Ink{ramp, static_cast<uint8_t>(tone), kBody});
        }
    }
}

// The trunk under a crown stands in its shadow: two tones darker in the rows
// right below the leaves, one tone in the rows below those.
void shade_trunk(const Scale& S, Sprite& s, const Crown& k, uint8_t ramp) {
    for (int x = 0; x < s.w(); ++x) {
        int edge = -1;  // the lowest row of leaves in this column
        for (int y = k.h - 1; y >= 0 && edge < 0; --y)
            if (k.leaf(x, y)) edge = y;
        if (edge < 0) continue;
        for (int d = 1; d <= S.px(5); ++d) {
            const Ink here = s.get(x, edge + d);
            if (here.ramp != ramp || k.leaf(x, edge + d)) continue;
            s.put(x, edge + d, Ink{ramp, static_cast<uint8_t>(std::max(1, here.tone - (d <= S.px(2) ? 2 : 1))), here.kind});
        }
    }
}

// ----------------------------------------------------------------- tree --

// A broadleaved tree as it shows from above and from the front: its crown
// over the upper part of its trunk, in a style (the size of its clumps of
// leaves, its contour), in a view: the crown designed rx across and ry rows
// tall each way shows as many rows as the view gives it, its top where it
// was; the trunk reaches as far into it. With `shadow`, its shadow on the
// ground, cast by the view's light.
Sprite tree(const Scale& S, FeatureRng r, int rx, int ry, int stem, int width, bool in_grass, int fruit, bool dark, const Style& style, const Projection& V, bool shadow) {
    const int cry = crown_rows(V, ry);
    const int mx = 5, my = 4;
    const int fx = mx + rx, fy = my + 2 * ry + stem - 2;
    // room for the shadow, which the light casts to the east and the south of what casts it
    const double up = V.height_of_rows(fy - my);
    const int east = shadow ? static_cast<int>(std::ceil(V.shadow(V3{0, 0, up}).x)) + 2 : 0;
    const int south = shadow ? static_cast<int>(std::ceil(V.row(V.shadow(V3{0, V.ground(0, fy).y, up})) - fy + V.rows_back(rx))) + 3 : 0;
    const int W = 2 * rx + 2 * mx + rx / 3 + 2 + std::max(0, east - rx / 3), H = 2 * ry + stem + my + 8 + std::max(0, south - 8);
    Sprite s(W, H);
    FeatureRng rr = r.fork(1);
    const int lean = rr.below(3) - 1;
    draw_trunk(S, s, r.fork(2), fx, fy, stem + 2 * (ry - cry) + cry / 2, width, kBark, lean);
    CrownPlan p;
    p.cx = fx + lean;
    p.cy = my + cry;
    p.rx = rx;
    p.ry = ry;
    p.squeeze = section_rows(V);
    // (clumps shrink less than the tiles do: a small crown is of fewer, larger ones)
    p.cell = S.sparse(rx >= S.px(20) ? 5.2 : (rx >= S.px(15) ? 4.7 : 4.2)) * style.clump;
    p.bias = dark ? -1 : 0;
    const Crown crown = lay_crown(W, H, grow_crown(r.fork(3), p));
    draw_crown(s, crown, r.fork(4), style);
    shade_trunk(S, s, crown, kBark);
    // fruit: a few, each a pixel or two with a light one up and to the left
    if (fruit) {
        FeatureRng rf = r.fork(5);
        struct At {
            int x, y;
        };
        std::vector<At> at;
        for (int tries = 0; tries < 60 && static_cast<int>(at.size()) < fruit; ++tries) {
            FeatureRng rt = rf.fork(static_cast<uint64_t>(tries));
            const int x = mx + 2 + rt.below(2 * rx - 4);
            const int y = my + cry / 2 + rt.below(cry + cry / 2 - 2);
            bool free = crown.leaf(x - 1, y - 1) && crown.leaf(x + 2, y + 2) && crown.leaf(x - 1, y + 2) && crown.leaf(x + 2, y - 1);
            for (const At& q : at) free = free && (std::abs(x - q.x) >= S.px(6) || std::abs(y - q.y) >= S.px(5));
            if (!free) continue;
            at.push_back({x, y});
            s.put(x, y, Ink{kFruit, 6, kCrisp});
            if (S.small()) {
                s.put(x, y + 1, Ink{kFruit, 3, kCrisp});  // a pixel, and its dark side
                continue;
            }
            s.put(x + 1, y, Ink{kFruit, 5, kCrisp});
            s.put(x, y + 1, Ink{kFruit, 4, kCrisp});
            s.put(x + 1, y + 1, Ink{kFruit, 3, kCrisp});
        }
    }
    if (shadow) {
        // the trunk's, from its foot up to the middle of the crown, and the crown's
        std::vector<Blot> blots;
        trunk_blots(V, blots, fx + 0.5, fy + 0.5, V.height_of_rows(fy - p.cy), width / 2.0);
        crown_blots(V, blots, crown, p, fy);
        cast_blots(s, blots, S.d(1.2));
    }
    if (in_grass) blades_before(S, s, r.fork(6), fx - width / 2 - S.px(3), fx + width / 2 + S.px(3), 3 + width / 2);
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ----------------------------------------------------------------- bush --

// A bush: a low crown that stands on the ground, as many rows tall as the
// view gives it (it shows less tall than it was designed, standing where it
// was). The light falls on it from above more than from the side, so that it
// is light on top and dark along its foot. With `shadow`, its shadow on the
// ground, cast by the view's light.
Sprite bush(const Scale& S, FeatureRng r, int rx, int ry, bool in_grass, int berries, const Style& style, const Projection& V, bool shadow) {
    const int cry = crown_rows(V, ry);
    const int mx = 4, my = 4;
    // (room for the shadow below and to the right of it)
    const int south = shadow ? static_cast<int>(std::ceil(V.row(V.shadow(V3{0, V.ground(0, 2.0 * cry).y, V.height_of_rows(2.0 * cry)})) - 2.0 * cry + V.rows_back(rx))) + 2 : 0;
    const int east = shadow ? static_cast<int>(std::ceil(V.shadow(V3{0, 0, V.height_of_rows(2.0 * cry)}).x)) : 0;
    const int W = 2 * rx + 2 * mx + 4 + std::max(0, east - 3), H = 2 * cry + my + 7 + std::max(0, south - 5);
    Sprite s(W, H);
    CrownPlan p;
    p.cx = mx + rx;
    p.cy = my + cry;
    p.rx = rx;
    p.ry = ry;
    p.squeeze = section_rows(V);
    p.cell = S.sparse(3.6) * style.clump;
    p.fill = 0.90;
    p.flat_from = 0.50;
    p.boughs = 2.6;
    p.light_u = -0.30;
    p.light_v = -0.80;
    p.bias = -1;
    const Crown crown = lay_crown(W, H, grow_crown(r.fork(1), p));
    draw_crown(s, crown, r.fork(2), style);
    // the lowest leaves, where they meet the ground: dark
    int foot = 0;
    for (int x = 0; x < W; ++x) {
        int y = H - 1;
        while (y >= 0 && !crown.leaf(x, y)) --y;
        if (y < 0) continue;
        foot = std::max(foot, y);
        const Ink here = s.get(x, y);
        s.put(x, y, Ink{here.ramp, static_cast<uint8_t>(std::max(2, std::min<int>(here.tone, 4) - 1)), here.kind});
    }
    if (berries) {
        FeatureRng rf = r.fork(3);
        int put = 0;
        for (int tries = 0; tries < 50 && put < berries; ++tries) {
            FeatureRng rt = rf.fork(static_cast<uint64_t>(tries));
            const int x = mx + 2 + rt.below(std::max(1, 2 * rx - 4));
            const int y = my + 2 + rt.below(std::max(1, cry + cry / 3));
            if (!crown.leaf(x - 1, y - 1) || !crown.leaf(x + 1, y + 1) || s.get(x, y).kind == kCrisp || s.get(x - 1, y).kind == kCrisp || s.get(x + 1, y).kind == kCrisp ||
                s.get(x, y - 1).kind == kCrisp || s.get(x, y + 1).kind == kCrisp)
                continue;
            s.put(x, y, Ink{kFruit, 6, kCrisp});
            s.put(x, y + 1, Ink{kFruit, 3, kCrisp});
            ++put;
        }
    }
    // its shadow: cast by the view's light from its clumps, where they lie on it over the ground at its foot
    if (shadow) {
        std::vector<Blot> blots;
        crown_blots(V, blots, crown, p, foot);
        cast_blots(s, blots, S.small() ? 1.0 : S.d(1.2));
    }
    if (in_grass) blades_before(S, s, r.fork(4), mx + 1, mx + 2 * rx - 1, 3 + rx / 2);
    s.foot_x = mx + rx;
    s.foot_y = foot - 1;
    return s;
}

// ----------------------------------------------------------------- pine --

// A pine: tiers of boughs, each wider than the one above it and lying over
// the one below. The lower edge of a tier is jagged, where its boughs end,
// and sags in the middle, where they come toward the viewer; it throws a
// shadow on the tier below. Every bough is of one tone: those on the left
// are in the light, those on the right in shade, and a dark line runs up
// between two of them from where they part. In the snow, snow lies on every
// tier: white on the boughs in the light, blue on those in shade; the ends
// of the boughs hang out from under it, and so does what lies in the shadow
// of the tier above.
Sprite pine(const Scale& S, FeatureRng r, int half, int height, int tiers, int stem, bool in_grass, const Style& style, const Projection& V, bool shadow,
            bool snowy = false) {
    const int mx = 5, my = 3;
    const int fy0 = my + height + stem - 2;  // the foot
    // (room for the shadow below and to the right of it)
    const double up = V.height_of_rows(fy0 - my);
    const int east = shadow ? static_cast<int>(std::ceil(V.shadow(V3{0, 0, up}).x)) + 2 : 0;
    const int south = shadow ? static_cast<int>(std::ceil(V.row(V.shadow(V3{0, V.ground(0, fy0).y, up})) - fy0 + V.rows_back(half))) + 3 : 0;
    const int W = 2 * half + 2 * mx + half / 3 + 2 + std::max(0, east - half / 3), H = height + stem + my + 8 + std::max(0, south - 8);
    Sprite s(W, H);
    const int fx = mx + half, fy = fy0;
    draw_trunk(S, s, r.fork(1), fx, fy, stem + S.px(4), std::max(S.px(3), half / 4), kBarkPine, 0);
    Grid body(W, H);   // 1 + the tier that shows at a pixel
    Grid part(W, H);   // of a bough: 1 its end, 2 the gap beside it, 0 the rest
    Grid shade(W, H);  // how a bough faces the light: 0 (in the sun) to 4
    const int top = my, bottom = fy - stem;
    for (int t = tiers - 1; t >= 0; --t) {
        FeatureRng rt = r.fork(10 + static_cast<uint64_t>(t));
        // tier t: from y0 down to y1 in its middle; the lowest is the widest
        const double share = (t + 1.0) / tiers;
        const int y0 = top + rounded((bottom - top) * (t == 0 ? 0.0 : (t - 0.30) / tiers));
        const int y1 = top + rounded((bottom - top) * share);
        const double wide = std::max(S.d(2.5), half * (0.20 + 0.80 * share));
        const int slip = rt.below(3) - 1;
        const int tooth = t == 0 ? S.pick(2, 3, 3) : S.pick(2, 3, 3) + rt.below(2);
        const int phase = rt.below(tooth);
        const uint64_t moods = rt.next();
        const double ax = fx + slip * 0.5;       // the tip of the tier, from which its boughs fan out
        const double ay = y0 - S.d(2.0);
        // how far the lower edge sags in the middle: the front half of the level circle where the boughs end, as deep as
        // it was designed (0.3 of the tier, as many pixels of the ground), shown by the view
        const double drop = V.rows_back((y1 - y0) * 0.30);
        for (int x = fx - half - 1; x <= fx + half + 1; ++x) {
            const double u = (x + 0.5 - ax) / wide;
            if (u < -1.0 || u > 1.0) continue;
            // the lower edge: an arc that sags in the middle, with a tooth for every bough
            const int place = (x + phase + 64 * tooth) % tooth;
            const int jag = place == tooth / 2 ? 0 : (place == 0 ? -2 : -1);
            const int low = y1 - rounded(drop * u * u) + jag;
            // the upper edge: the tier narrows to a point at its top
            const double au = u < 0 ? -u : u;
            const int high = y0 + rounded((y1 - y0) * 0.62 * au);
            for (int y = high; y <= low; ++y) {
                if (!body.inside(x, y)) continue;
                // Which bough this is: the one that ends where the line from
                // the tip through this pixel meets the lower edge.
                const double dx = (x + 0.5 - ax) / wide, dy = y + 0.5 - ay;
                const double bend = drop * dx * dx;
                const double reach = bend > 1e-9 ? (std::sqrt(dy * dy + 4.0 * bend * (y1 + 0.5 - ay)) - dy) / (2.0 * bend) : (y1 + 0.5 - ay) / dy;
                const int xe = static_cast<int>(ax + reach * (x + 0.5 - ax) + 64.0 * tooth) - 64 * tooth;
                const int bough = (xe + phase + 64 * tooth) / tooth;
                const int at = (xe + phase + 64 * tooth) % tooth;
                // the bough as a whole faces the light or does not: by where it ends
                const double ub = ((bough * tooth - phase - 64 * tooth) + tooth * 0.5 - ax) / wide;
                int dark = ub < -0.52 ? 0 : (ub < -0.12 ? 1 : (ub < 0.30 ? 2 : (ub < 0.66 ? 3 : 4)));
                if ((moods >> (bough & 31) & 7) == 0 && dark < 4) ++dark;  // one here and there hangs in the shade of its neighbour
                body.at(x, y) = static_cast<uint8_t>(1 + t);
                part.at(x, y) = static_cast<uint8_t>(y == low && place == tooth / 2 ? 1 : (at == 0 && y > low - S.px(5) ? 2 : 0));
                shade.at(x, y) = static_cast<uint8_t>(dark);
            }
        }
    }
    static const Level kBough[5] = {{kNeedleLit, 6}, {kNeedleLit, 5}, {kNeedle, 5}, {kNeedle, 4}, {kNeedle, 3}};
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int me = body.at(x, y);
            if (!me) continue;
            const auto over = [&](int dx, int dy) { return body.open(x + dx, y + dy) != 0 && body.open(x + dx, y + dy) < me; };  // a tier above this one
            const Level level = kBough[shade.at(x, y)];
            int tone = level.tone;
            if (over(0, -1) || over(-1, -1)) tone -= 2;       // in the shadow of the tier above
            else if (!S.small() && (over(0, -2) || over(-1, -2) || over(-2, -2))) tone -= 1;
            else if (part.at(x, y) == 2) tone -= 1;            // the gap between two boughs
            else if (part.at(x, y) == 1 && shade.at(x, y) <= 2) tone += 1;  // the end of a bough in the light
            else if ((body.open(x, y - 1) == 0 || body.open(x - 1, y) == 0) && shade.at(x, y) <= 3) tone += restep(1, style);  // the rim that faces the light
            if (body.open(x + 1, y) == 0 && shade.at(x, y) >= 3) tone += restep(-1, style);  // the rim that turns from it
            s.put(x, y, Ink{level.ramp, static_cast<uint8_t>(std::clamp(tone, 1, 8)), kTop});
            if (!snowy || over(0, -1) || over(-1, -1) || body.open(x, y + 1) != me || body.open(x, y + 2) != me) continue;
            const int dark = shade.at(x, y);
            const bool dim = part.at(x, y) == 2 || over(0, -2) || over(-1, -2) || over(-2, -2);  // between two boughs, or near the shadow
            if (dark <= 1) s.put(x, y, dim ? Ink{kSnow, 6, kTop} : Ink{kSnow, 8, kTop});
            else if (dark == 2) s.put(x, y, dim ? Ink{kSnowShade, 7, kTop} : Ink{kSnow, 6, kTop});
            else s.put(x, y, dim ? Ink{kSnowShade, 5, kTop} : Ink{kSnowShade, 6, kTop});
        }
    // the trunk stands in the shadow of the lowest tier
    for (int x = 0; x < W; ++x) {
        int edge = -1;
        for (int y = H - 1; y >= 0 && edge < 0; --y)
            if (body.at(x, y)) edge = y;
        for (int d = 1; edge >= 0 && d <= S.px(3); ++d) {
            const Ink here = s.get(x, edge + d);
            if (here.ramp == kBarkPine && !body.open(x, edge + d)) s.put(x, edge + d, Ink{kBarkPine, static_cast<uint8_t>(std::max(1, here.tone - (d <= S.px(2) ? 2 : 1))), here.kind});
        }
    }
    // its shadow on the ground, cast by the view's light: that of a cone from the foot of its lowest tier up to its tip
    // (each level circle of it casts a disc), and of its trunk below
    if (shadow) {
        std::vector<Blot> blots;
        const double base = V.height_of_rows(fy - bottom), tip = V.height_of_rows(fy - top);
        trunk_blots(V, blots, fx + 0.5, fy + 0.5, base, std::max(S.px(3), half / 4) / 2.0);
        for (double z = base; z <= tip; z += 1.0) blots.push_back(disc_shadow(V, fx + 0.5, fy + 0.5, z, half * (tip - z) / std::max(1.0, tip - base)));
        cast_blots(s, blots, S.d(1.2));
    }
    if (in_grass) blades_before(S, s, r.fork(3), fx - S.px(4), fx + S.px(4), 4);
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

// ------------------------------------------------------------ bare tree --

// A tree without leaves. Its limbs are grown by diffusion-limited
// aggregation on a coarse grid: particles that drift down from the sky stick
// where they touch the tree, so that it grows toward them and forks. A limb
// is as thick as the weight of what it carries, and lit along its left.
Sprite bare_tree(const Scale& S, FeatureRng r, int half, int height, int stem, int width, bool in_grass, const Projection& V, bool shadow) {
    const int cell = 2;
    const int gw = 2 * (half / cell) + 1, gh = height / cell;
    const int mx = 5, my = 3;
    // (room for the shadow below and to the right of it)
    const double up = V.height_of_rows(gh * cell + stem);
    const int east = shadow ? static_cast<int>(std::ceil(V.shadow(V3{0, 0, up}).x)) + 2 : 0;
    const int south = shadow ? static_cast<int>(std::ceil(V.row(V.shadow(V3{0, V.ground(0, 0).y, up})) - V.row(V3{0, V.ground(0, 0).y, 0}))) + 3 : 0;
    const int W = gw * cell + 2 * mx + 4 + std::max(0, east - half), H = gh * cell + stem + my + 7 + std::max(0, south - 7);
    Sprite s(W, H);
    const int fx = mx + (gw / 2) * cell + 1, fy = my + gh * cell + stem - 2;
    // grown from the top of the trunk: the lowest cells in the middle. Limbs
    // that would only run along the ground are not wanted: the particles may
    // settle in a funnel that opens upward.
    Grid g(gw, gh), funnel(gw, gh, 1);
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            const int out = std::abs(x - gw / 2), up = gh - 1 - y;
            funnel.at(x, y) = out <= 1 + up * 3 / 2 ? 1 : 0;
        }
    for (int k = 1; k <= 3; ++k) g.at(gw / 2, gh - k) = 1;
    {
        // dla() lets a particle stick wherever it touches: the funnel is kept by trying again without the cells outside it
        Grid grown = dla(g, gw * gh / 2, r.fork(1), false, 0, 260);
        for (std::size_t i = 0; i < grown.v.size(); ++i) grown.v[i] = grown.v[i] && funnel.v[i];
        g = grown;
    }
    // every cell hangs on the neighbour through which the trunk is nearest
    // (straight before slanted); what a cell carries is all that hangs on it
    std::vector<int> parent(static_cast<std::size_t>(gw) * gh, -1), order;
    std::vector<int> load(static_cast<std::size_t>(gw) * gh, 0);
    const int root = (gh - 1) * gw + gw / 2;
    parent[static_cast<std::size_t>(root)] = root;
    order.push_back(root);
    for (std::size_t q = 0; q < order.size(); ++q) {
        const int at = order[q], x = at % gw, y = at / gw;
        static const int kStep[8][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
        for (const auto& d : kStep) {
            const int nx = x + d[0], ny = y + d[1];
            if (!g.inside(nx, ny) || !g.at(nx, ny) || parent[static_cast<std::size_t>(ny) * gw + nx] >= 0) continue;
            parent[static_cast<std::size_t>(ny) * gw + nx] = at;
            order.push_back(ny * gw + nx);
        }
    }
    // Short twigs are shed. Of the cells that hang on one, the one with the
    // longest way to a tip stays; another only if its way is long enough.
    {
        const int twig = half >= S.px(16) ? S.pick(3, 4, 4) : S.pick(2, 3, 3);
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
        order = kept;
    }
    for (std::size_t q = order.size(); q-- > 0;) {
        const int at = order[q];
        ++load[static_cast<std::size_t>(at)];
        if (at != root) load[static_cast<std::size_t>(parent[static_cast<std::size_t>(at)])] += load[static_cast<std::size_t>(at)];
    }
    draw_trunk(S, s, r.fork(2), fx, fy, stem + 1, width, kBarkPale, 0);
    // Limbs. A limb runs from every second cell to the one two before it, in
    // a straight line: so it may run slanted, and a stair of cells is a
    // slope. It is as thick as its load asks; the thinnest are crisp lines.
    std::vector<int> depth(static_cast<std::size_t>(gw) * gh, 0), kids(static_cast<std::size_t>(gw) * gh, 0);
    for (std::size_t q = 1; q < order.size(); ++q) {
        const int at = order[q], to = parent[static_cast<std::size_t>(at)];
        depth[static_cast<std::size_t>(at)] = depth[static_cast<std::size_t>(to)] + 1;
        ++kids[static_cast<std::size_t>(to)];
    }
    const auto px_of = [&](int at) { return mx + (at % gw) * cell + 1; };
    const auto py_of = [&](int at) { return my + (at / gw) * cell + 1; };
    const int total = load[static_cast<std::size_t>(root)];
    const auto thick_of = [&](int carried) { return carried * 3 >= total ? width - 1 : (carried * 7 >= total ? std::max(2, width - 2) : (carried * 20 >= total && carried >= 4 ? 2 : 1)); };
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
                const int x = x0 + rounded((x1 - x0) * static_cast<double>(k) / std::max(1, steps));
                const int y = y0 + rounded((y1 - y0) * static_cast<double>(k) / std::max(1, steps));
                for (int i = 0; i < thick; ++i) {
                    const double t = (i + 0.5) / thick;
                    const int tone = thick == 1 ? (carried <= 2 ? 4 : 5) : (t < 0.3 ? 6 : (t < 0.55 ? 5 : (t < 0.8 ? 4 : 3)));
                    const Ink ink{kBarkPale, static_cast<uint8_t>(tone), thick == 1 ? static_cast<uint8_t>(kCrisp) : static_cast<uint8_t>(kBody)};
                    if (level) s.put(x, y - thick / 2 + i, ink);
                    else s.put(x - thick / 2 + i, y, ink);
                }
            }
        }
    // the shadow of the trunk and the limbs, cast by the view's light: every pixel of them from its height over the
    // ground at the foot (the limbs spread across the screen, not toward the viewer), a core and a fringe along its far
    // side
    if (shadow) {
        Grid core(W, H);
        for (int y = 0; y < fy; ++y)
            for (int x = 0; x < W; ++x) {
                if (!s.solid(x, y)) continue;
                const V3 lands = V.shadow(V3{x + 0.5, V.ground(x + 0.5, fy + 0.5).y, V.height_of_rows(fy - y)});
                const int sx = static_cast<int>(std::floor(lands.x)), sy = static_cast<int>(std::floor(V.row(lands)));
                if (core.inside(sx, sy)) core.at(sx, sy) = 1;
            }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (s.solid(x, y)) continue;
                if (core.at(x, y)) s.shadow(x, y, 2);
                else if (core.open(x - 1, y) || core.open(x, y - 1)) s.shadow(x, y, 1);
            }
    }
    if (in_grass) blades_before(S, s, r.fork(3), fx - width / 2 - S.px(3), fx + width / 2 + S.px(3), 3 + width / 2);
    s.foot_x = fx;
    s.foot_y = fy;
    return s;
}

}  // namespace

void make_trees_top(std::vector<Made>& out, const Inks& inks, const Tint& tint, FeatureRng base, const Scale& S, const Projection& V) {
    const uint8_t bare = dress_bit(kBare), grassy = dress_bit(kInGrass);
    const Style& style = style_of(tint);
    const auto px = [&](int v) { return S.px(v); };
    // trees: two small ones, four of middle size, two large; two of them of a darker kind, and one that bears fruit
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(2100 + static_cast<uint64_t>(i));
        const int size = i < 2 ? 0 : (i < 6 ? 1 : 2);
        const int rx = px(size == 0 ? 12 : (size == 1 ? 17 : 22)) + r.below(px(4));
        const int ry = rx * (76 + r.below(12)) / 100;
        const int stem = px(size == 0 ? 7 : (size == 1 ? 9 : 11)) + r.below(px(4));
        const int width = px(size == 0 ? 4 : (size == 1 ? 5 : 7));
        const int fruit = i == 3 ? px(6) : 0;
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, tree(S, r.fork(1), rx, ry, stem, width, in_grass != 0, fruit, i % 4 == 2, style, V, true), inks, tint, "tree", kTree, in_grass ? grassy : bare,
                std::min(px(24), rx * 11 / 20), false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(2200 + static_cast<uint64_t>(i));
        const int size = i < 2 ? 0 : (i < 6 ? 1 : 2);
        const int half = px(size == 0 ? 9 : (size == 1 ? 12 : 15)) + r.below(px(3));
        const int height = half * (300 + r.below(60)) / 100;
        const int tiers = size == 0 ? 3 : (size == 1 ? 4 : 5);
        const int stem = px(4) + r.below(px(3));
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, pine(S, r.fork(1), half, height, tiers, stem, in_grass != 0, style, V, true), inks, tint, "pine", kPine, in_grass ? grassy : bare, std::min(px(24), half * 3 / 4), false);
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(2300 + static_cast<uint64_t>(i));
        const bool big = i >= 3;
        const int half = px(big ? 18 : 12) + r.below(px(4));
        const int height = px(big ? 34 : 24) + r.below(px(6));
        const int stem = px(big ? 10 : 7) + r.below(px(3));
        const int width = px(big ? 6 : 4);
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, bare_tree(S, r.fork(1), half, height, stem, width, in_grass != 0, V, true), inks, tint, "bare tree", kBareTree, in_grass ? grassy : (bare | dress_bit(kInSnow)),
                width + px(4), false);
    }
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(2400 + static_cast<uint64_t>(i));
        const int rx = px(7) + r.below(px(6));
        const int ry = rx * 3 / 4 + r.below(2);
        const int berries = i % 4 == 1 ? S.px(3) + rx / 4 : 0;
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, bush(S, r.fork(1), rx, ry, in_grass != 0, berries, style, V, true), inks, tint, "bush", kBush, in_grass ? grassy : bare, rx * 3 / 4, false);
    }
}

// In the snow: the pines again, with snow on their boughs. A tree without
// leaves stands in the snow as it stands on bare ground.
void make_trees_snow(std::vector<Made>& out, const Inks& inks, const Tint& tint, FeatureRng base, const Scale& S, const Projection& V) {
    const auto px = [&](int v) { return S.px(v); };
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(2200 + static_cast<uint64_t>(i));
        const int size = i < 2 ? 0 : (i < 6 ? 1 : 2);
        const int half = px(size == 0 ? 9 : (size == 1 ? 12 : 15)) + r.below(px(3));
        const int height = half * (300 + r.below(60)) / 100;
        const int tiers = size == 0 ? 3 : (size == 1 ? 4 : 5);
        const int stem = px(4) + r.below(px(3));
        add(S, out, pine(S, r.fork(1), half, height, tiers, stem, false, style_of(tint), V, true, true), inks, tint, "pine", kPine, dress_bit(kInSnow), std::min(px(24), half * 3 / 4), false);
    }
}

// Side view: the same trees, seen from the side and not from above: longer
// in the stem, and without the shadow on the ground, which does not show
// from there. They need little level ground: a crown may hang out over a
// slope or a drop. (They are drawn as they were designed: the side view sees
// no depth, and its crowns are as tall as they were designed, as a view in
// which a run back counts as a height does shows them.)
void make_trees_side(std::vector<Made>& out, const Inks& inks, const Tint& tint, FeatureRng base, const Scale& S) {
    const uint8_t bare = dress_bit(kBare), grassy = dress_bit(kInGrass);
    const Style& style = style_of(tint);
    const auto px = [&](int v) { return S.px(v); };
    const Projection V{1.0, 1.0, 0.0};  // (as designed: see above)
    const auto standing = [](Sprite s) {
        s.shade = Grid(s.w(), s.h());
        return s;
    };
    for (int i = 0; i < 8; ++i) {
        FeatureRng r = base.fork(2100 + static_cast<uint64_t>(i));
        const int size = i < 2 ? 0 : (i < 6 ? 1 : 2);
        const int rx = px(size == 0 ? 11 : (size == 1 ? 15 : 19)) + r.below(px(4));
        const int ry = rx * (74 + r.below(14)) / 100;
        const int stem = px(size == 0 ? 11 : (size == 1 ? 15 : 20)) + r.below(px(6));
        const int width = px(size == 0 ? 4 : (size == 1 ? 5 : 7));
        add(S, out, standing(tree(S, r.fork(1), rx, ry, stem, width, true, i == 3 ? px(6) : 0, i % 4 == 2, style, V, false)), inks, tint, "tree", kSideTree, grassy, px(6), false);
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(2200 + static_cast<uint64_t>(i));
        const int size = i < 2 ? 0 : (i < 4 ? 1 : 2);
        const int half = px(size == 0 ? 9 : (size == 1 ? 12 : 15)) + r.below(px(3));
        const int height = half * (310 + r.below(70)) / 100;
        const int tiers = size == 0 ? 3 : (size == 1 ? 4 : 5);
        const int stem = px(6) + r.below(px(4));
        add(S, out, standing(pine(S, r.fork(1), half, height, tiers, stem, true, style, V, false)), inks, tint, "pine", kSidePine, grassy, px(6), false);
    }
    for (int i = 0; i < 5; ++i) {
        FeatureRng r = base.fork(2300 + static_cast<uint64_t>(i));
        const bool big = i >= 3;
        const int half = px(big ? 17 : 11) + r.below(px(4));
        const int height = px(big ? 36 : 24) + r.below(px(8));
        const int stem = px(big ? 13 : 9) + r.below(px(4));
        const int width = px(big ? 6 : 4);
        for (int in_grass = 0; in_grass < 2; ++in_grass)
            add(S, out, standing(bare_tree(S, r.fork(1), half, height, stem, width, in_grass != 0, V, false)), inks, tint, "bare tree", kSideBareTree, in_grass ? grassy : bare, px(5), false);
    }
    for (int i = 0; i < 6; ++i) {
        FeatureRng r = base.fork(2400 + static_cast<uint64_t>(i));
        const int rx = px(7) + r.below(px(6));
        const int ry = rx * 3 / 4 + r.below(2);
        add(S, out, standing(bush(S, r.fork(1), rx, ry, true, i % 3 == 1 ? 3 + rx / 4 : 0, style, V, false)), inks, tint, "bush", kSideBush, grassy, rx * 2 / 3, false);
    }
}

}  // namespace spritegen::tiles::detail
