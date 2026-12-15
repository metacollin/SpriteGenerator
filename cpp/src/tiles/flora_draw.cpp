// Tile generator: plants as records (see flora.hpp): an individual as it is
// drawn.
//
// The skeleton is shown through the view: a point across x, toward the
// viewer y and up z (in tiles) lies x T pixels east of the foot and
// (a y - z) T rows below it, where a is what depth counts for: a half in the
// view of what stands, nothing from the side. What lies nearer the viewer
// (the larger y + a z) is drawn over what lies farther.
//
// Limbs are painted as tapering strokes along the skeleton: in tone bands
// across their width, light on the side that faces the light from the north-
// west above and dark on the other, with the streaks of the bark running
// along them, and joints as rings. A stem widens into roots at its foot.
// What lies behind the stem is a tone darker, and a limb throws a line of
// shade on the limb it crosses. A body with a cross-section, a pad, the parts
// of the other kinds and what a foot adds are solids (flora_solids.cpp), put
// at the painter's own depth pixel by pixel, so that they and the painted
// limbs hide each other rightly. Then the parts: tiers around their stems,
// and all masses of leaves laid and lit together; a limb shows before a mass
// where it is nearer than the front of that body of leaves. Leaves, tiers,
// caps, plates and shelves shade what lies under them. Marks lie on what they
// mark, in their own colour (flora_marks.cpp). Top-down, every part casts its
// shadow on the ground by the view's light: 0.4 of its height to the east,
// 0.2 to the south. What floats by design is held to what carries it by its
// gap (a tether that is not drawn), so that it counts as one piece with it.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "flora_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles::detail {

namespace {

int rounded(double v) { return static_cast<int>(v < 0 ? v - 0.5 : v + 0.5); }

const double kEast = 0.4, kSouth = 0.2;  // where the shadow of a point falls, for its height (see Projection)
// How far the leaves of a mass reach beyond its body, in tiles, across and up and down: on tiles of every size
// (see fit_clumps).
const double kLeavesAcross = 0.11, kLeavesUp = 0.07;

// The tone of a pixel of a limb, the i-th of w across it from its lit side.
int band(int i, int w) {
    if (w == 1) return 5;
    if (w == 2) return i == 0 ? 6 : 4;
    if (w == 3) return i == 0 ? 6 : (i == 1 ? 5 : 3);
    const double t = (i + 0.5) / w;
    return t < 0.2 ? 6 : (t < 0.45 ? 5 : (t < 0.7 ? 4 : (t < 0.88 ? 3 : 2)));
}

struct Painter {
    const Scale& S;
    Sprite& s;
    Layer& L;
    const Lens& lens;
    bool shadow;
    int thinnest = 99;
    std::vector<SolidHit>* hits = nullptr;        // (what a painted pixel puts in front of is no longer a solid's)
    const std::vector<int16_t>* whose = nullptr;  // whose each limb's pixels are

    // One pixel of limb `id` (1 and up), `near` the viewer; z pixels over the ground that shows at row `ground`.
    // True if it is drawn.
    bool dot(int x, int y, int id, double near, Ink ink, double z, double ground) {
        if (shadow) {
            const int sx = static_cast<int>(std::floor(x + 0.5 + kEast * z)), sy = static_cast<int>(std::floor(ground - 0.5 + kSouth * z));
            if (L.core.inside(sx, sy)) L.core.at(sx, sy) = 1;
        }
        if (!L.inside(x, y) || near < L.near[L.idx(x, y)]) return false;
        L.near[L.idx(x, y)] = static_cast<float>(near);
        L.limb[L.idx(x, y)] = static_cast<int16_t>(id);
        s.put(x, y, ink);
        if (hits) (*hits)[L.idx(x, y)].owner = -1;
        if (whose && id >= 1 && id <= static_cast<int>(whose->size())) L.who[L.idx(x, y)] = (*whose)[static_cast<std::size_t>(id - 1)];
        return true;
    }

    // A limb: a stroke along its nodes, as wide as it is thick there. From the share `inside_from` of its nodes on
    // it stands inside a close stack of tiers: what shows of it between the boughs is the dark `inside` of them.
    // A mark on it (`mark`, in the ramp `mark_ramp`) lies where its layout says, across it and along it. What glows
    // (`glow` 1, 2 at dusk) is brightest in its middle, not on its side to the light.
    int stroke(const Limb& l, int id, uint8_t ramp, const Grid* bark, double inside_from, Ink inside, const Grid* mark = nullptr, uint8_t mark_ramp = 0, int glow = 0) {
        int stamps = 0, along = 0;
        const int n = static_cast<int>(l.path.size());
        // its joints: rings at even steps of its length (no closer than three pixels)
        std::vector<double> rings;
        if (l.rings > 0 && l.length > 0) {
            const double step_px = l.length * lens.T / (l.rings + 1);
            const int stride = std::max(1, static_cast<int>(std::ceil(3.0 / std::max(0.01, step_px))));
            for (int q = stride; q <= l.rings; q += stride) rings.push_back(l.length * q / (l.rings + 1));
        }
        double run = 0;
        std::size_t next_ring = 0;
        bool any = false;
        int last_x = 0, last_y = 0;  // the middle pixel of the last stamp
        // One stamp: a run of w pixels across the limb, around `mid`, in the row (of a steep piece) or the column c.
        const auto stamp = [&](bool steep, int c, double mid, int w, bool ring, bool far, bool in, double near, double z, double ground) {
            const int first = static_cast<int>(std::ceil(mid - w * 0.5 - 0.5));  // (a half goes left, as the foot does)
            for (int i = 0; i < w; ++i) {
                int tone = band(i, w);
                if (glow) {
                    const double t = std::abs((i + 0.5) / w - 0.5) * 2;  // (0 in its middle, 1 at its edges)
                    tone = (t < 0.4 ? 7 : (t < 0.8 ? 6 : 5)) + (glow == 2 ? 1 : 0);
                }
                if (bark && w >= 2 && along >= 2 && i > 0 && tone > 2 && bark->get(i + 1, along)) --tone;
                if (ring) tone = std::max(1, tone - 2);
                if (far) tone = std::max(1, tone - 1);
                Ink ink = in ? inside : Ink{ramp, static_cast<uint8_t>(tone), w == 1 ? static_cast<uint8_t>(kCrisp) : static_cast<uint8_t>(kBody)};
                const bool marked = mark && !in && mark->get(std::min(mark->w - 1, i + 1), std::min(mark->h - 1, along));
                if (marked) ink = Ink{mark_ramp, static_cast<uint8_t>(mark_ramp == ramp ? std::max(1, tone - 2) : tone), ink.kind};
                bool drawn;
                if (steep) drawn = dot(first + i, c, id, near, ink, z, ground);
                else drawn = dot(c, first + i, id, near, ink, z + (mid - (first + i + 0.5)), ground);
                if (drawn && marked) L.marked.at(steep ? first + i : c, steep ? c : first + i) = 1;
            }
            ++stamps, ++along;
        };
        // where it starts: the pixel at its first node, so that it hangs together with what it grows from (stems
        // from one foot that lean far apart, an arm that leaves its stem level)
        if (n >= 2) {
            const LimbNode& A = l.path.front();
            const int w = std::max(1, rounded(2 * A.r * lens.T));
            thinnest = std::min(thinnest, w);
            const double row = lens.row(A.p);
            const int y = static_cast<int>(std::floor(A.p.z <= 0 ? row - 0.5 : row));
            stamp(true, y, lens.col(A.p), std::min(w, 2), false, A.p.y < -0.08, 0.0 >= inside_from, lens.near(A.p), A.p.z * lens.T, lens.ground(A.p));
            any = true, last_x = static_cast<int>(std::floor(lens.col(A.p))), last_y = y;
        }
        for (int k = 1; k < n; ++k) {
            const LimbNode &A = l.path[static_cast<std::size_t>(k) - 1], &B = l.path[static_cast<std::size_t>(k)];
            const double x0 = lens.col(A.p), y0 = lens.row(A.p), x1 = lens.col(B.p), y1 = lens.row(B.p);
            const double seg = std::sqrt((B.p.x - A.p.x) * (B.p.x - A.p.x) + (B.p.y - A.p.y) * (B.p.y - A.p.y) + (B.p.z - A.p.z) * (B.p.z - A.p.z));
            const bool steep = std::abs(y1 - y0) >= std::abs(x1 - x0);
            const double from = steep ? std::min(y0, y1) : std::min(x0, x1), to = steep ? std::max(y0, y1) : std::max(x0, x1);
            // every row (column) whose middle the piece passes
            for (int c = static_cast<int>(std::ceil(from - 0.5)); c + 0.5 < to; ++c) {
                const double f = steep ? (c + 0.5 - y0) / (y1 - y0) : (c + 0.5 - x0) / (x1 - x0);
                const P3 p{A.p.x + (B.p.x - A.p.x) * f, A.p.y + (B.p.y - A.p.y) * f, A.p.z + (B.p.z - A.p.z) * f};
                const double rad = A.r + (B.r - A.r) * f;
                const int w = std::max(1, rounded(2 * rad * lens.T));
                thinnest = std::min(thinnest, w);
                bool ring = false;
                while (next_ring < rings.size() && run + seg * f >= rings[next_ring]) ring = true, ++next_ring;
                const double near = lens.near(p), z = p.z * lens.T, ground = lens.ground(p);
                const bool far = p.y < -0.08;  // behind the stem: a tone darker
                const bool in = (k - 1 + f) / (n - 1) >= inside_from;
                const double mid = steep ? lens.col(p) : lens.row(p);
                const int mx = steep ? static_cast<int>(std::floor(mid)) : c, my = steep ? c : static_cast<int>(std::floor(mid));
                // two stamps that do not touch (where a winding limb turns from steep to level): the same on the
                // pixels between them, so that a thin limb is one line
                if (any && (std::abs(mx - last_x) > 1 || std::abs(my - last_y) > 1)) {
                    const int steps = std::max(std::abs(mx - last_x), std::abs(my - last_y));
                    for (int q = 1; q < steps; ++q) {
                        const int gx = last_x + rounded((mx - last_x) * static_cast<double>(q) / steps), gy = last_y + rounded((my - last_y) * static_cast<double>(q) / steps);
                        stamp(steep, steep ? gy : gx, (steep ? gx : gy) + 0.5, w, false, far, in, near, z + (my - gy), ground);
                    }
                }
                stamp(steep, c, mid, w, ring, far, in, near, z, ground);
                any = true, last_x = mx, last_y = my;
            }
            run += seg;
        }
        // where it ends: the pixel at its last node, joined to its last stamp, so that what grows from its tip hangs
        // together with it
        if (n >= 2 && any) {
            const LimbNode& B = l.path.back();
            const int w = std::max(1, rounded(2 * B.r * lens.T));
            const int ex = static_cast<int>(std::floor(lens.col(B.p))), ey = static_cast<int>(std::floor(lens.row(B.p)));
            const bool in = 1.0 >= inside_from;
            const int steps = std::max(std::abs(ex - last_x), std::abs(ey - last_y));
            for (int q = 1; q <= steps && steps <= 3; ++q) {
                const int gx = last_x + rounded((ex - last_x) * static_cast<double>(q) / steps), gy = last_y + rounded((ey - last_y) * static_cast<double>(q) / steps);
                stamp(true, gy, gx + 0.5, std::min(w, 2), false, B.p.y < -0.08, in, lens.near(B.p), B.p.z * lens.T + (ey - gy), lens.ground(B.p));
            }
        }
        // (a limb so short, or running so straight toward the viewer, that it passes the middle of no pixel: one
        // pixel at its middle, so that no limb is lost)
        if (!stamps && n >= 2) {
            const LimbNode& A = l.path[static_cast<std::size_t>(n / 2)];
            thinnest = std::min(thinnest, 1);
            stamp(true, static_cast<int>(std::floor(lens.row(A.p))), lens.col(A.p), 1, false, A.p.y < -0.08, false, lens.near(A.p), A.p.z * lens.T, lens.ground(A.p));
        }
        return stamps;
    }

    // The foot of a stem that stands at `p`, w pixels wide: it widens into roots, with the ground showing between
    // them; its middle stands a row lower than its sides.
    void foot(const P3& p, int w, int id, uint8_t ramp, FeatureRng r) {
        if (w < 2) return;
        const int toe_left = 1 + r.below(2);
        const int toe_right = 1 + r.below(2);
        const int fx = static_cast<int>(std::floor(lens.col(p))), fy = static_cast<int>(std::floor(lens.ground(p) - 0.5));
        const double near = lens.near(p) + 0.01;
        for (int k = -1; k <= 1; ++k) {
            const int flare = w < 3 ? (k <= 0 ? 1 : 0) : (k <= 0 ? (S.small() ? 1 : 2) : (S.small() ? 0 : 1));
            if (flare == 0 && k != 0) continue;
            const int toes = w >= 3 && k == 0;
            const int x0 = fx - w / 2 - flare - (toes ? toe_left - 1 : 0);
            const int x1 = x0 + w - 1 + 2 * flare + (toes ? toe_left - 1 + toe_right - 1 : 0);
            for (int x = x0; x <= x1; ++x) {
                const int from_mid = std::abs(2 * x - (x0 + x1));
                if (k == -1 && from_mid > w - 1) continue;                                      // only the middle root reaches this far down
                if (k == 0 && w >= 4 && (x == x0 + 2 || x == x1 - 2) && from_mid > 1) continue;  // the ground between the roots
                const double t = (x - x0 + 0.5) / (x1 - x0 + 1);
                int tone = t < 0.2 ? 6 : (t < 0.45 ? 5 : (t < 0.7 ? 4 : (t < 0.88 ? 3 : 2)));
                if (k <= 0) tone = std::max(2, tone - 1);
                dot(x, fy - k, id, near, Ink{ramp, static_cast<uint8_t>(tone), kBody}, std::max(0, k), lens.ground(p));
            }
        }
    }
};

// A limb throws a line of shade on the limb it crosses: on the pixels of the farther one right below and to the
// right of the nearer.
void shade_crossings(Sprite& s, const Layer& L, const std::vector<Limb>& limbs) {
    std::vector<uint8_t> dark(L.near.size(), 0);
    const auto kin = [&](int a, int b) { return limbs[static_cast<std::size_t>(a)].parent == b || limbs[static_cast<std::size_t>(b)].parent == a; };
    for (int y = 1; y < L.h; ++y)
        for (int x = 1; x < L.w; ++x) {
            const int me = L.limb[L.idx(x, y)];
            if (me <= 0 || L.tier.get(x, y)) continue;
            static const int kFrom[3][2] = {{-1, 0}, {0, -1}, {-1, -1}};
            for (const auto& d : kFrom) {
                const int other = L.limb[L.idx(x + d[0], y + d[1])];
                if (other <= 0 || other == me || kin(me - 1, other - 1) || L.near[L.idx(x + d[0], y + d[1])] <= L.near[L.idx(x, y)] + 0.04f) continue;
                dark[L.idx(x, y)] = 1;
            }
        }
    for (int y = 0; y < L.h; ++y)
        for (int x = 0; x < L.w; ++x) {
            if (!dark[L.idx(x, y)]) continue;
            const Ink here = s.get(x, y);
            s.put(x, y, Ink{here.ramp, static_cast<uint8_t>(std::max(1, here.tone - 2)), here.kind});
        }
}

// The rows of the screen that a body shows each way around its middle, which reaches dy rows toward the viewer
// and dz rows up, by the shape of its outline (the exponent n of a superellipse).
double body_rows(double dy, double dz, double n) {
    if (dy <= 0) return dz;
    if (n <= 1.05) return std::max(dy, dz);
    if (n == 2.0) return std::sqrt(dy * dy + dz * dz);
    const double q = n / (n - 1.0);
    return detmath::pow(detmath::pow(dy, q) + detmath::pow(dz, q), 1.0 / q);
}

// Blades of grass before a foot: in the columns x0 to x1, from the ground that the thing stands on at `row`.
void blades_at(const Scale& S, Sprite& s, FeatureRng r, int x0, int x1, int row, int count) {
    Sprite low(s.w(), s.h());
    for (int y = std::max(0, row - 2); y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x)
            if (s.solid(x, y)) low.put(x, y, s.get(x, y));
    const Sprite before = low;
    blades_before(S, low, r, x0, x1, count);
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x)
            if (!(low.get(x, y) == before.get(x, y))) s.put(x, y, low.get(x, y));
}

double profile(TierProfile p, int i, int n) {
    const double share = (i + 1.0) / n, m = n > 1 ? static_cast<double>(i) / (n - 1) : 0.0;
    switch (p) {
        case TierProfile::cone: return 0.20 + 0.80 * share;
        case TierProfile::column: return i == 0 && n > 1 ? 0.82 : 1.0;
        case TierProfile::lens: return 0.35 + 0.65 * detmath::sin_turns((i + 0.5) / n / 2);
        case TierProfile::funnel: return 1.0 - 0.70 * m;
        default: return 0.38 + 0.62 * std::abs(2 * m - 1);
    }
}

LimbNode at_share(const Limb& l, double t) {
    const double at = std::clamp(t, 0.0, 1.0) * static_cast<double>(l.path.size() - 1);
    const std::size_t k = std::min(l.path.size() - 2, static_cast<std::size_t>(at));
    const double f = at - static_cast<double>(k);
    const LimbNode &a = l.path[k], &b = l.path[k + 1];
    return LimbNode{P3{a.p.x + (b.p.x - a.p.x) * f, a.p.y + (b.p.y - a.p.y) * f, a.p.z + (b.p.z - a.p.z) * f}, a.r + (b.r - a.r) * f};
}

// The pieces that the ink of a sprite falls into (what touches, at a corner too, is one piece): the size of each,
// numbered from 1 (the first entry is not used); `label`: the piece of every pixel, 0 where there is no ink. Where
// `held` is given, its pixels hold what they touch together, as ink does (the gap over which something floats by
// design), but are not counted in the sizes.
std::vector<int> pieces(const Sprite& s, std::vector<int>& label, const Grid* held = nullptr) {
    const int W = s.w(), H = s.h();
    label.assign(static_cast<std::size_t>(W) * H, 0);
    const auto in = [&](int x, int y) { return s.solid(x, y) || (held && held->inside(x, y) && held->get(x, y)); };
    std::vector<int> size{0}, stack;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            if (!s.solid(x, y) || label[static_cast<std::size_t>(y) * W + x]) continue;
            const int id = static_cast<int>(size.size());
            size.push_back(0);
            stack.push_back(y * W + x);
            label[static_cast<std::size_t>(y) * W + x] = id;
            while (!stack.empty()) {
                const int at = stack.back();
                stack.pop_back();
                if (s.solid(at % W, at / W)) ++size[static_cast<std::size_t>(id)];
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = at % W + dx, ny = at / W + dy;
                        if (!in(nx, ny) || label[static_cast<std::size_t>(ny) * W + nx]) continue;
                        label[static_cast<std::size_t>(ny) * W + nx] = id;
                        stack.push_back(ny * W + nx);
                    }
            }
        }
    return size;
}

// A line of pixels from (x0, y0) to (x1, y1) into a grid.
void line_in(Grid& g, double x0, double y0, double x1, double y1) {
    const int n = std::max(1, static_cast<int>(std::ceil(std::max(std::abs(x1 - x0), std::abs(y1 - y0)) * 2)));
    for (int k = 0; k <= n; ++k) {
        const int x = static_cast<int>(std::floor(x0 + (x1 - x0) * k / n)), y = static_cast<int>(std::floor(y0 + (y1 - y0) * k / n));
        if (g.inside(x, y)) g.at(x, y) = 1;
    }
}

// A place where the plant stands on the ground: the columns of its foot and the row.
struct Contact {
    int x0, x1, row, count;
};

struct Drawn {
    Sprite s;
    std::vector<Contact> contacts;
    int radius = 0;
    Grid tether;  // the gaps over which something floats by design
};

// Is a part of this kind one of the solids?
bool solid_kind(PlantPartKind k) { return k != PlantPartKind::mass && k != PlantPartKind::tiers; }

Drawn draw(const Scale& S, const PlantRecord& rec, const Skeleton& grown, FeatureRng r, View view, bool snowy, const Style& style, PlantMeasures* measures, bool dusk) {
    // (its wild limbs are grown here, for this size of tile: what they bear is added to this copy of the skeleton)
    Skeleton sk = grown;
    const bool top = view == View::top;
    const double T = S.T;
    Lens lens;
    lens.T = T;
    lens.a = top ? 0.5 : 0.0;
    const bool shrub = rec.habit == PlantHabit::shrub;
    // ---- the picture: room for the plant, and for its shadow to the east and the south of it
    const int mx = 5, my = 4;
    const int east = top ? static_cast<int>(std::ceil(kEast * sk.top * T)) + 3 : 0;
    const int south = top ? static_cast<int>(std::ceil(kSouth * sk.top * T + lens.a * (sk.right - sk.left) * 0.5 * T)) + 3 : 0;
    const int fx = mx + static_cast<int>(std::ceil(-sk.left * T)) + 2;
    const int fy = my + static_cast<int>(std::ceil((sk.top - lens.a * sk.back) * T)) + 2;
    const int W = fx + static_cast<int>(std::ceil(sk.right * T)) + mx + 3 + east;
    const int H = fy + static_cast<int>(std::ceil(lens.a * sk.front * T)) + 8 + south;
    lens.fx = fx + 0.5;
    lens.fy = fy + 1.0;
    Drawn out{Sprite(W, H), {}, 0, Grid(W, H)};
    Sprite& s = out.s;
    Layer L(W, H);
    Painter paint{S, s, L, lens, top};
    std::vector<SolidHit> hits(static_cast<std::size_t>(W) * H);
    std::vector<SolidItem> items;
    paint.hits = &hits;
    SolidPainter solids(lens, L, hits, items, top);
    const uint8_t bark = bark_ramp(rec.bark);
    PlantMeasures m;
    m.part_px.assign(rec.bears.size(), 0);

    // ---- wild arms on the stems: grown on a grid of two pixels to the cell, so that they are as fine on small tiles as
    // on large ones (an individual has other limbs at another tile size, in a field of the same size)
    struct WildGrown {
        Grid g;
        int gw = 0, gh = 0, twig = 0, width = 0, wx = 0, wy = 0;
    };
    std::vector<WildGrown> wilds(sk.wilds.size());
    for (std::size_t q = 0; q < sk.wilds.size(); ++q) {
        const WildTop wt = sk.wilds[q];
        const P3 from = wt.at;
        const int gw = 2 * std::max(1, rounded(wt.half * T) / 2) + 1, gh = std::max(3, rounded(wt.tall * T) / 2);
        const int half_px = rounded(wt.half * T);
        const int twig = half_px >= S.px(16) ? S.pick(3, 4, 4) : S.pick(2, 3, 3);
        // A wild top fills its field: it has three tips at least (or it is a post with a hook), and spans about
        // four fifths of the field across and nearly all of it up, on tiles of every size: what grew otherwise is
        // grown again from the next fork, and after a while the nearest to it stays. (So an individual is as large
        // on small tiles as on large ones, though its limbs are other limbs there.)
        const auto within = [](int cells, double lo, double hi, int& first, int& last) {
            first = static_cast<int>(std::ceil(lo * cells)), last = static_cast<int>(std::floor(hi * cells));
            if (first > last) first = last = rounded((lo + hi) * 0.5 * cells);
        };
        int w0 = 0, w1 = 0, h0 = 0, h1 = 0;
        within(gw, 0.72, 0.88, w0, w1);
        within(gh, 0.80, 0.95, h0, h1);
        const auto amiss = [&](const Grid& grown_now) {
            const WildSpan span = wild_span(grown_now, twig);
            return (span.tips < 3 ? 100 : 0) + std::abs(span.wide - std::clamp(span.wide, w0, w1)) + std::abs(span.tall - std::clamp(span.tall, h0, h1));
        };
        Grid g = grow_wild(r.fork(300 + q), gw, gh);
        int least = amiss(g);
        for (uint64_t again = 1; again <= 24 && least > 0; ++again) {
            const Grid other = grow_wild(r.fork(300 + q).fork(again), gw, gh);
            const int its = amiss(other);
            if (its < least) g = other, least = its;
        }
        WildGrown& wg = wilds[q];
        wg.gw = gw, wg.gh = gh, wg.twig = twig;
        wg.width = std::max(1, rounded(2 * wt.r * T));
        wg.wx = static_cast<int>(std::floor(lens.col(from))), wg.wy = static_cast<int>(std::floor(lens.row(from))) + 1;
        // What the plant bears at tips and along arms sits on these limbs: at the tip of every twig, and along it.
        // (Other limbs on other tiles: so many parts here, so many there.)
        const std::vector<std::vector<int>> twigs = wild_twigs(g, twig);
        const auto spot = [&](int at) {  // the middle of a cell of the growth, as a point of the plant
            const int px = wg.wx + (at % gw - gw / 2) * 2, py = wg.wy - (gh - 1 - at / gw) * 2;
            return P3{(px + 0.5 - lens.fx) / T, from.y, lens.a * from.y - (py + 0.5 - lens.fy) / T};
        };
        for (std::size_t pi = 0; pi < rec.bears.size(); ++pi) {
            const PlantPart& part = rec.bears[pi];
            if (part.where != PlantPartWhere::tips && part.where != PlantPartWhere::along_arms && part.where != PlantPartWhere::under) continue;
            const bool along = part.where == PlantPartWhere::along_arms, under = part.where == PlantPartWhere::under;
            const double k = sk.scale;
            std::size_t twig_no = 0;
            for (const std::vector<int>& cells : twigs) {
                ++twig_no;
                if (cells.empty()) continue;
                const int each = along || solid_kind(part.kind) ? std::max(1, part.count) : 1;
                for (int i = 0; i < each; ++i) {
                    if (static_cast<int>(sk.masses.size() + sk.tiers.size() + sk.bodies.size()) >= kPlantParts) break;
                    // (along a twig: from where it leaves the limb out to its tip)
                    const std::size_t c = along ? std::min(cells.size() - 1, static_cast<std::size_t>((each - i - 0.5) / each * static_cast<double>(cells.size()))) : 0;
                    const P3 on = spot(cells[c]);
                    const double f = along ? detmath::pow(part.shrink, static_cast<double>(i)) : 1.0;
                    if (solid_kind(part.kind)) {
                        // a part of the other kinds on a twig: on its tip (several round it), along it, or hanging under its tip
                        PartBody b;
                        b.part = static_cast<int>(pi), b.limb = wt.limb, b.index = i, b.count = each;
                        const double size = (along ? f : 1.0) * (1.0 + 0.06 * (static_cast<int>((twig_no * 7 + static_cast<std::size_t>(i) * 3) % 5) - 2) / 2.0);
                        b.wide = std::max(1.0 / 32, part.wide * k * size);
                        b.tall = std::max(1.0 / 32, (part.tall > 0 ? part.tall : part_tall(part.kind, part.form) * part.wide) * k * size);
                        b.deep = part.deep * k * size;
                        P3 axis{0, 0, 1};
                        const bool hangs = under || part.kind == PlantPartKind::bell || part.hangs;
                        if (hangs) axis = P3{0, 0, -1};
                        else if (part.kind == PlantPartKind::spike || part.kind == PlantPartKind::shelf) {
                            // out along the twig, from a cell further down it to its tip
                            const P3 back = spot(cells[std::min(cells.size() - 1, c + 2)]);
                            const double dx = on.x - back.x, dz = on.z - back.z, l2 = std::sqrt(dx * dx + dz * dz);
                            axis = l2 > 1e-9 ? P3{dx / l2, 0, dz / l2} : P3{0, 0, 1};
                            if (part.kind == PlantPartKind::shelf) axis = P3{axis.x >= 0 ? 1.0 : -1.0, 0, 0};
                        }
                        const double ring = !along && each > 1 ? 0.5 * b.wide : 0.0;
                        const double az = static_cast<double>(i) / each + 0.13 * static_cast<double>(twig_no);
                        b.from = P3{on.x + ring * detmath::cos_turns(az), on.y + ring * detmath::sin_turns(az), on.z};
                        b.at = P3{b.from.x + axis.x * part.lift * k, b.from.y + axis.y * part.lift * k, b.from.z + axis.z * part.lift * k};
                        b.axis = axis, b.turn = az;
                        sk.bodies.push_back(b);
                        continue;
                    }
                    if (under && part.kind == PlantPartKind::mass) {
                        // a mass that hangs under the tip of a twig
                        MassBody mb;
                        mb.part = static_cast<int>(pi), mb.limb = wt.limb, mb.from = on, mb.from_r = 1.0 / 32;
                        mb.wx = std::max(0.09, part.wide * 0.5 * k);
                        mb.wz = std::max(0.075, part.tall * 0.5 * k);
                        mb.wy = std::max(0.09, (part.deep > 0 ? part.deep : part.wide) * 0.5 * k);
                        mb.at = P3{on.x, on.y, std::max(mb.wz, on.z - 0.95 * mb.wz - part.lift * k)};
                        sk.masses.push_back(mb);
                        continue;
                    }
                    if (under) {
                        // tiers that hang under the tip of a twig: one stack below it
                        const double one = (part.tall > 0 ? part.tall : 0.9 * part.wide) * k;
                        TierStack t;
                        t.part = static_cast<int>(pi), t.limb = wt.limb, t.count = 1, t.half = part.wide * 0.5 * k, t.lone = true, t.index = 0;
                        t.tip = P3{on.x, on.y, std::max(0.0, on.z - part.lift * k)};
                        t.end = P3{on.x, on.y, std::max(0.0, on.z - part.lift * k - one)};
                        sk.tiers.push_back(t);
                        continue;
                    }
                    if (part.kind == PlantPartKind::mass) {
                        MassBody mb;
                        mb.part = static_cast<int>(pi), mb.limb = wt.limb, mb.from = on, mb.from_r = 1.0 / 32;
                        mb.wx = std::max(0.09, part.wide * 0.5 * k * f);
                        mb.wz = std::max(0.075, part.tall * 0.5 * k * f);
                        mb.wy = std::max(0.09, (part.deep > 0 ? part.deep : part.wide) * 0.5 * k * f);
                        mb.at = P3{on.x, on.y, on.z + (along ? 0.35 : 0.7) * mb.wz};
                        sk.masses.push_back(mb);
                    } else if (along) {
                        const double one = (part.tall > 0 ? part.tall : 0.4 * part.wide) * k;
                        TierStack t;
                        t.part = static_cast<int>(pi), t.limb = wt.limb, t.count = each, t.half = part.wide * 0.5 * k, t.lone = true, t.index = each - 1 - i;
                        t.tip = P3{on.x, on.y, on.z + 0.5 * one};
                        t.end = P3{on.x, on.y, std::max(0.0, on.z - 0.5 * one)};
                        sk.tiers.push_back(t);
                    } else {
                        // a stack around an upright spike on the tip
                        Limb l;
                        l.parent = wt.limb, l.stem = sk.limbs[static_cast<std::size_t>(wt.limb)].stem, l.level = 1, l.spike = true;
                        const double len = std::max(0.1, (part.tall > 0 ? part.tall : 0.9 * part.wide) * k);
                        const int n = std::clamp(static_cast<int>(std::ceil(len * 20)), 2, 120);
                        for (int e = 0; e <= n; ++e) l.path.push_back(LimbNode{P3{on.x, on.y, on.z + len * e / n}, 1.0 / 32});
                        l.length = len;
                        sk.limbs.push_back(std::move(l));
                        TierStack t;
                        t.part = static_cast<int>(pi), t.limb = static_cast<int>(sk.limbs.size()) - 1, t.count = std::max(1, k >= 1 ? part.count_hi : part.count), t.half = part.wide * 0.5 * k;
                        sk.tiers.push_back(t);
                    }
                }
            }
        }
        wg.g = std::move(g);
    }

    // ---- limbs: the far ones are behind the near ones, pixel by pixel
    // (a stem that bears close tiers of boughs stands inside them from the middle of the lowest on)
    std::vector<double> inside_from(sk.limbs.size(), 2.0);
    std::vector<Ink> inside(sk.limbs.size(), Ink{kNone, 0, kAir});
    for (const TierStack& st : sk.tiers) {
        const PlantPart& part = rec.bears[static_cast<std::size_t>(st.part)];
        if (st.lone || part.plates || part.spaced > 0) continue;
        inside_from[static_cast<std::size_t>(st.limb)] = st.t0 + (1.0 - st.t0) * 0.5 / st.count;
        inside[static_cast<std::size_t>(st.limb)] = tier_inside(part.role);
    }
    // whose the pixels of each limb are: the stems and the pads the body's, the stilts the foot's, the rest the arms'
    std::vector<int16_t> whose(sk.limbs.size(), kWhoArm);
    for (std::size_t q = 0; q < sk.limbs.size(); ++q)
        whose[q] = sk.limbs[q].level == 0 || sk.limbs[q].pad ? static_cast<int16_t>(kWhoBody) : (sk.limbs[q].stilt ? static_cast<int16_t>(kWhoFoot) : static_cast<int16_t>(kWhoArm));
    paint.whose = &whose;
    // A body that is built: a stem with a cross-section, a top or a run that a stroke cannot show, an arm with a
    // cross-section, where it is three pixels thick at least; a pad always. (A thinner one is painted: on small
    // tiles it is drawn simpler.)
    const bool stem_solid = rec.section.kind != Section::round || rec.top != StemTop::point || rec.run == StemRun::beads || rec.run == StemRun::drums;
    const bool arm_solid = rec.arm_section.kind != Section::round;
    const bool body_marked = rec.mark.kind != MarkKind::none && rec.mark.kind != MarkKind::thorns;
    const int glow_body = rec.bark == PlantRole::glow ? (dusk ? 2 : 1) : 0;
    std::vector<int> built;  // the limbs that are built, and their solids
    std::vector<int> built_item;
    for (std::size_t q = 0; q < sk.limbs.size(); ++q) {
        const Limb& l = sk.limbs[q];
        if (l.hidden) {
            // a plant without a stem stands where its stem would: its arms rise from there, what it bears sits there
            const int cx = static_cast<int>(std::floor(lens.col(l.path.back().p))), row = static_cast<int>(std::floor(lens.ground(l.path.back().p) - 0.5));
            if (l.path.back().p.z <= 0.01) out.contacts.push_back(Contact{cx - S.px(2), cx + S.px(2), row, 2});
            continue;
        }
        FeatureRng rl = r.fork(100 + q);
        Grid streak;
        const int widest = std::max(1, rounded(2 * l.path.front().r * T));
        int thickest = widest;
        for (const LimbNode& n : l.path) thickest = std::max(thickest, rounded(2 * n.r * T));
        const bool is_body = !l.spike && !l.stilt && !l.stalk;
        const bool solid = l.pad || (is_body && thickest >= 3 && (l.level == 0 ? stem_solid : arm_solid));
        if (solid) {
            SolidItem it;
            it.role = rec.bark, it.mark = rec.mark, it.whose = whose[q], it.limb = static_cast<int>(q);
            const BodySection& sec = l.level == 0 || l.pad ? rec.section : rec.arm_section;
            it.faceted = sec.kind == Section::square || sec.kind == Section::flat || sec.kind == Section::ribbed;
            it.streaks = rec.bark_streaks && !l.pad;
            it.rings = l.rings;
            it.length = l.length * T;
            it.around = 6.3 * 0.5 * thickest;
            it.inside_set = sec.inside_set, it.inside = sec.inside;
            it.seed = rl.fork(5).next();
            const int id = solids.item(it);
            if (l.pad) solids.pad(id, l.path.front().p, l.path.back().p, 0.5 * thickest / T, l.pad_thick, l.pad_face);
            else solids.body(id, l.path, l.level == 0 ? rec.section : rec.arm_section, 0.0, l.level == 0 ? rec.top : (sec.kind == Section::hollow ? StemTop::open : StemTop::flat), true);
            ++m.limbs;
            built.push_back(static_cast<int>(q));
            built_item.push_back(id);
            paint.thinnest = std::min(paint.thinnest, std::max(1, rounded(2 * l.path.back().r * T)));
        } else {
            if (rec.bark_streaks && widest >= 2) {
                StreakParams sp;
                sp.start = 0.30;
                sp.keep = 0.86;
                sp.wander = 0.10;
                sp.split = 0.03;
                sp.birth = 0.03;
                int most = widest;
                for (const LimbNode& n : l.path) most = std::max(most, rounded(2 * n.r * T));
                streak = streaks(most + 6, static_cast<int>(l.length * T * 1.5) + 8, sp, rl.fork(1), false);
            }
            Grid mark;
            if (body_marked && is_body) mark = mark_layout(rec.mark, thickest + 4, static_cast<int>(l.length * T * 1.5) + 8, S, rl.fork(6));
            const int stamps = paint.stroke(l, static_cast<int>(q) + 1, bark, streak.w ? &streak : nullptr, inside_from[q], inside[q], mark.w ? &mark : nullptr, bark_ramp(rec.mark.role), glow_body);
            ++m.limbs;
            m.limbs_drawn += stamps > 0;
        }
        if (l.roots) {
            paint.foot(l.path.front().p, widest, static_cast<int>(q) + 1, bark, rl.fork(3));
            const int cx = static_cast<int>(std::floor(lens.col(l.path.front().p))), row = static_cast<int>(std::floor(lens.ground(l.path.front().p) - 0.5));
            out.contacts.push_back(Contact{cx - widest / 2 - S.px(3), cx + widest / 2 + S.px(3), row, 3 + widest / 2});
        }
        if (l.roots_end) {
            const int w_end = std::max(1, rounded(2 * l.path.back().r * T));
            paint.foot(l.path.back().p, w_end, static_cast<int>(q) + 1, bark, rl.fork(4));
            const int cx = static_cast<int>(std::floor(lens.col(l.path.back().p))), row = static_cast<int>(std::floor(lens.ground(l.path.back().p) - 0.5));
            out.contacts.push_back(Contact{cx - w_end / 2 - S.px(3), cx + w_end / 2 + S.px(3), row, 3 + w_end / 2});
        }
    }
    // ... and painted
    for (std::size_t q = 0; q < sk.wilds.size(); ++q) {
        const WildTop& wt = sk.wilds[q];
        const WildGrown& wg = wilds[q];
        const P3 from = wt.at;
        Grid mine(W, H);
        Sprite limbs(W, H);
        draw_wild(S, limbs, mine, wg.g, wg.wx, wg.wy, 2, std::max(2, wg.width + 1), wg.twig, bark);
        const double ground = lens.ground(from);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (mine.at(x, y)) paint.dot(x, y, wt.limb + 1, from.y + lens.a * (ground - y) / T, limbs.get(x, y), ground - y - 0.5, ground);
        paint.thinnest = std::min(paint.thinnest, 1);
    }
    // ---- what the foot adds: fins, a bulb, a mound, built in the colour of the foot
    for (std::size_t q = 0; q < sk.feet.size(); ++q) {
        SolidItem it;
        it.role = rec.foot_role_set ? rec.foot_role : rec.bark, it.mark = rec.mark, it.whose = kWhoFoot;
        it.faceted = rec.foot == FootKind::fins;
        it.length = sk.feet[q].size * T, it.around = 3.2 * sk.feet[q].size * T;
        it.seed = r.fork(700 + q).next();
        solids.foot(solids.item(it), sk.feet[q], rec.foot);
        const FootBody& f = sk.feet[q];
        const double reach = rec.foot == FootKind::fins ? f.r + 0.8 * f.size : 0.5 * f.size;
        const int cx = static_cast<int>(std::floor(lens.col(f.at))), row = static_cast<int>(std::floor(lens.ground(f.at) - 0.5));
        if (f.at.z <= 0.01) out.contacts.push_back(Contact{cx - rounded(reach * T), cx + rounded(reach * T), row, 3 + rounded(reach * T) / 2});
    }
    // ---- the parts of the other kinds: each a solid
    std::vector<int> body_item(sk.bodies.size(), -1);
    for (std::size_t q = 0; q < sk.bodies.size(); ++q) {
        const PartBody& b = sk.bodies[q];
        const PlantPart& part = rec.bears[static_cast<std::size_t>(b.part)];
        SolidItem it;
        it.role = part.role, it.mark = part.mark, it.whose = static_cast<int16_t>(kWhoPart + b.part);
        it.faceted = part.kind == PlantPartKind::spike;
        it.caster = part.kind == PlantPartKind::cap || part.kind == PlantPartKind::plate || part.kind == PlantPartKind::shelf;
        it.length = b.tall * T, it.around = 3.2 * std::max(b.wide, b.deep) * T;
        it.seed = r.fork(800 + q).next();
        const int id = solids.item(it);
        body_item[q] = id;
        solids.part(id, b, part, r.fork(850 + q), S.T / 32.0);
        // what floats is held to what carries it by its gap
        if (part.lift > 0) line_in(L.tether, lens.col(b.from), lens.row(b.from), lens.col(b.at), lens.row(b.at));
        // what stands on the ground stands there
        double across = 0, along = 0;
        part_reach(part.kind, part.form, b.wide, b.tall, b.deep, across, along);
        const double low = std::min(b.at.z, b.at.z + b.axis.z * along);
        if (low <= 0.02 && sk.lift <= 0) {
            const int cx = static_cast<int>(std::floor(lens.col(b.at))), row = static_cast<int>(std::floor(lens.ground(b.at) - 0.5));
            out.contacts.push_back(Contact{cx - rounded(across * T), cx + rounded(across * T), row, 2 + rounded(across * T) / 2});
        }
    }
    // a plant that floats is held to the ground under it by its gap; so is a mass that floats from what carries it
    if (sk.lift > 0) line_in(L.tether, lens.fx - 0.5, lens.fy - 0.5, lens.fx - 0.5, lens.row(P3{0, 0, sk.lift}));
    for (const MassBody& mb : sk.masses)
        if (rec.bears[static_cast<std::size_t>(mb.part)].lift > 0) line_in(L.tether, lens.col(mb.from), lens.row(mb.from), lens.col(mb.at), lens.row(mb.at));
    // ---- the solids shaded, from what shows of them
    shade_solids(S, s, L, hits, items, style, dusk, lens.a);
    // (a limb that is built is drawn: its surface is laid, as a painted one's strokes are)
    m.limbs_drawn += static_cast<int>(built.size());
    shade_crossings(s, L, sk.limbs);

    // ---- tiers: each stack around its stem, the farther stacks first
    std::vector<Blot> blots;
    {
        std::vector<std::size_t> order(sk.tiers.size());
        for (std::size_t q = 0; q < order.size(); ++q) order[q] = q;
        const auto near_of = [&](std::size_t q) { return lens.near(sk.tiers[q].lone ? sk.tiers[q].tip : sk.limbs[static_cast<std::size_t>(sk.tiers[q].limb)].path.back().p); };
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return near_of(a) < near_of(b); });
        int first = 0;
        for (const std::size_t q : order) {
            const TierStack& st = sk.tiers[q];
            const PlantPart& part = rec.bears[static_cast<std::size_t>(st.part)];
            const Limb& stem = sk.limbs[static_cast<std::size_t>(st.limb)];
            std::vector<TierShape> shapes;
            const int n = st.lone ? 1 : st.count;
            for (int i = 0; i < n; ++i) {
                // tier i (the first is the top one) has its step of the stem: from `hi` of its length down to `lo`
                // (a tier alone has its own place)
                const double hi = 1.0 - (1.0 - st.t0) * i / n, lo = 1.0 - (1.0 - st.t0) * (i + 1) / n;
                const P3 tip = st.lone ? st.tip : at_share(stem, hi).p, end = st.lone ? st.end : at_share(stem, lo).p;
                TierShape ts;
                ts.wide = std::max(S.d(2.5), st.half * T * profile(part.profile, st.lone ? st.index : i, st.lone ? st.count : n));
                ts.plate = part.plates;
                // (where a stem leans far or winds, its steps show short, or run back up the screen: a tier is half
                // as tall as its step is high at least)
                const double step = std::max(lens.row(end) - lens.row(tip), 0.5 * (tip.z - end.z) * T);
                if (part.plates) {
                    // a disc at the middle of its step, as thick as the step leaves it
                    const P3 mid = st.lone ? P3{(tip.x + end.x) * 0.5, (tip.y + end.y) * 0.5, (tip.z + end.z) * 0.5} : at_share(stem, (hi + lo) * 0.5).p;
                    ts.ax = lens.col(mid) - 0.5;
                    // (from the side a plate is a lens: thick in its middle, thin at its rim)
                    ts.rows = top ? lens.a * ts.wide : std::max(1.0, step * (1.0 - part.spaced) * 0.36);
                    const int thick = top ? std::clamp(rounded(step * (1.0 - part.spaced) * 0.3), 1, S.px(5)) : 1;
                    ts.y0 = rounded(lens.row(mid) - ts.rows - thick * 0.5);
                    ts.y1 = ts.y0 + rounded(2 * ts.rows) + thick;
                } else {
                    ts.ax = lens.col(tip) - 0.5;
                    // close, a tier reaches up under the one above; spaced, the stem shows between them
                    // (the top one stands a little over the end of the stem)
                    ts.y0 = rounded(lens.row(tip) - (i == 0 ? S.d(2.0) : (part.spaced > 0 ? 0.0 : 0.30 * step)));
                    ts.y1 = rounded(lens.row(tip) + step * (1.0 - part.spaced));
                }
                shapes.push_back(ts);
                // its shadow: every level circle of it casts a disc
                if (top) {
                    const double ground = lens.ground(tip);
                    for (int y = ts.y0; y <= ts.y1; ++y) {
                        const double z = ground - y - 0.5;
                        const double rad = part.plates ? ts.wide : ts.wide * (y - ts.y0 + 1.0) / (ts.y1 - ts.y0 + 1.0);
                        if (z >= 0) blots.push_back(Blot{ts.ax + 0.5 + kEast * z, ground + kSouth * z, rad, rad * 0.5});
                    }
                }
            }
            // (drawn in a window of its own, as large as the stack: a plant may have hundreds of them)
            int wx0 = W, wx1 = -1, wy0 = H, wy1 = -1;
            for (const TierShape& ts : shapes) {
                wx0 = std::min(wx0, static_cast<int>(std::floor(ts.ax - ts.wide)) - 4), wx1 = std::max(wx1, static_cast<int>(std::ceil(ts.ax + ts.wide)) + 4);
                wy0 = std::min(wy0, ts.y0 - 4), wy1 = std::max(wy1, std::max(ts.y0 + 1, ts.y1) + 8);
            }
            for (TierShape& ts : shapes) ts.ax -= wx0, ts.y0 -= wy0, ts.y1 -= wy0;
            Sprite drawn(wx1 - wx0 + 1, wy1 - wy0 + 1);
            Grid body(drawn.w(), drawn.h());
            draw_tiers(S, drawn, body, r.fork(400 + q), shapes, 0, part.role, top ? 0.15 : 0.30, style, snowy, dusk);
            const double near = lens.near(st.lone ? st.tip : at_share(stem, (1.0 + st.t0) * 0.5).p) + 0.02;
            std::vector<uint8_t> seen(static_cast<std::size_t>(n) + 2, 0);
            for (int by = 0; by < drawn.h(); ++by)
                for (int bx = 0; bx < drawn.w(); ++bx) {
                    const int x = bx + wx0, y = by + wy0;
                    // (a limb that stands before the whole stack stays before it)
                    if (!body.at(bx, by) || !L.inside(x, y) || L.near[L.idx(x, y)] > near + st.half) continue;
                    s.put(x, y, drawn.get(bx, by));
                    L.near[L.idx(x, y)] = static_cast<float>(near + st.half * 0.5);
                    L.limb[L.idx(x, y)] = 0;
                    L.tier.at(x, y) = static_cast<uint8_t>(std::min(255, first + body.at(bx, by)));
                    L.who[L.idx(x, y)] = static_cast<int16_t>(kWhoPart + st.part);
                    hits[L.idx(x, y)].owner = -1;
                    seen[body.at(bx, by)] = 1;
                }
            m.tiers += n;
            for (const uint8_t v : seen) m.tiers_drawn += v;
            first += n;
        }
    }

    // ---- masses of leaves: all laid and lit together, the nearer over the farther
    Crown crown;
    crown.w = W, crown.h = H;
    crown.own.assign(static_cast<std::size_t>(W) * H, -1);
    std::vector<CrownPlan> plans(sk.masses.size());
    std::vector<double> rows(sk.masses.size(), 1.0);
    Grid hidden(W, H);  // where a limb or a tier stands before the leaves
    // What counts as one mass of the plant: a mass; but the masses along one drooping arm are one hanging strand.
    std::vector<int> strand(sk.masses.size(), 0);
    int strands = 0;
    {
        std::vector<int> of_limb(sk.limbs.size(), -1);
        for (std::size_t q = 0; q < sk.masses.size(); ++q) {
            const MassBody& mb = sk.masses[q];
            const PlantPart& part = rec.bears[static_cast<std::size_t>(mb.part)];
            const bool hangs = part.where == PlantPartWhere::along_arms && rec.attitude == Attitude::droop && rec.arms != Arms::fork && rec.arms != Arms::wild && mb.limb >= 0 &&
                               sk.limbs[static_cast<std::size_t>(mb.limb)].level >= 1;
            if (hangs && of_limb[static_cast<std::size_t>(mb.limb)] >= 0) strand[q] = of_limb[static_cast<std::size_t>(mb.limb)];
            else {
                strand[q] = strands++;
                if (hangs) of_limb[static_cast<std::size_t>(mb.limb)] = strand[q];
            }
        }
    }
    if (!sk.masses.empty()) {
        std::vector<std::size_t> order(sk.masses.size());
        for (std::size_t q = 0; q < order.size(); ++q) order[q] = q;
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return lens.near(sk.masses[a].at) < lens.near(sk.masses[b].at); });
        std::vector<Clump> clumps;
        int boughs = 0;
        for (std::size_t rank = 0; rank < order.size(); ++rank) {
            const std::size_t q = order[rank];
            const MassBody& mb = sk.masses[q];
            const PlantPart& part = rec.bears[static_cast<std::size_t>(mb.part)];
            CrownPlan& p = plans[q];
            p.cx = lens.col(mb.at);
            p.cy = lens.row(mb.at);
            p.rx = std::max(2.5, mb.wx * T);
            const double dy = lens.a * mb.wy * T, dz = mb.wz * T;
            const double shown = std::max(2.0, body_rows(dy, dz, part.shape));
            rows[q] = shown;
            // (its clumps are laid out and lit as on a body seen level, and then lie as many rows as the view shows)
            p.squeeze = top ? std::sqrt(1.25) / std::sqrt(2.0) : 1.0;
            p.ry = shown / p.squeeze;
            p.shape = part.shape;
            // cut flat: the view shows the front of the cut below, and the back of the cut above
            const auto cut = [&](double c) { return c >= 1 ? 2.0 : (c * dz + dy * std::sqrt(std::max(0.0, 1.0 - c * c))) / shown; };
            p.flat_from = cut(part.flat_below);
            p.flat_above = cut(part.flat_above);
            p.hollow = part.hollow;
            p.gap = part.hollow > 0 ? part.gap : 0.0;
            p.gap_at = part.open == MassOpen::below ? 0.25 : (part.open == MassOpen::above ? -0.25 : (part.open == MassOpen::left ? 0.5 : 0.0));
            p.over_x = kLeavesAcross * T;
            p.over_y = kLeavesUp * T;
            const bool low = shrub || mb.grounded;
            // (clumps shrink less than the tiles do: a small mass is of fewer, larger ones)
            const double cell = low || p.rx < S.px(10) ? 3.6 : (p.rx >= S.px(20) ? 5.2 : (p.rx >= S.px(15) ? 4.7 : 4.2));
            p.cell = std::min(S.sparse(cell) * style.clump, std::max(2.0, p.rx * 0.9));
            p.fill = low ? 0.90 : (part.shape != 2 || part.hollow > 0 || part.flat_below < 1 || part.flat_above < 1 ? 0.93 : 0.82);
            if (low) {
                // the light falls on a bush from above more than from the side: light on top, dark along its foot
                p.boughs = 2.6;
                p.light_u = -0.30;
                p.light_v = -0.80;
                p.bias = -1;
            } else p.bias = sk.dark ? -1 : 0;
            std::vector<Clump> mine = grow_crown(r.fork(500 + q), p);
            int most = 0;
            for (Clump& c : mine) {
                most = std::max(most, c.bough);
                c.bough += boughs;
                c.z += 3.0 * static_cast<double>(rank);
                c.mass = static_cast<int>(q);
                c.role = static_cast<uint8_t>(part.role);
                if (part.role == PlantRole::glow) {
                    // lit from inside: its clumps the brighter the nearer its middle, whatever the light; brighter at dusk
                    const double du = (c.x - p.cx) / p.rx, dv = (c.y - p.cy) / shown, d = std::sqrt(du * du + dv * dv);
                    c.level = d < 0.35 ? 5 : (d < 0.6 ? 4 : (d < 0.85 ? 3 : 2));
                    c.lit = dusk;
                }
                // snow lies on the clumps of its top
                c.snow = snowy && c.level >= 3 && (c.y - p.cy) / shown < -0.15;
                clumps.push_back(c);
            }
            boughs += most + 1;
        }
        crown = lay_crown(W, H, std::move(clumps));
        const auto mass_at = [&](int x, int y) { return crown.at(x, y) < 0 ? -1 : crown.clumps[static_cast<std::size_t>(crown.at(x, y))].mass; };
        // No leaves under the ground: nothing of a mass shows below the ground under its front. And the middle of a
        // hollow mass is open, and so is its gap: its clumps do not hang into them.
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int q = mass_at(x, y);
                if (q < 0) continue;
                const MassBody& mb = sk.masses[static_cast<std::size_t>(q)];
                if (y + 0.5 > lens.ground(P3{mb.at.x, mb.at.y + mb.wy, 0})) {
                    crown.own[static_cast<std::size_t>(y) * W + x] = -1;
                    continue;
                }
                const PlantPart& part = rec.bears[static_cast<std::size_t>(mb.part)];
                if (part.hollow <= 0) continue;
                const CrownPlan& p = plans[static_cast<std::size_t>(q)];
                const double su = (x + 0.5 - p.cx) / p.rx, sv = (y + 0.5 - p.cy) / rows[static_cast<std::size_t>(q)];
                const double u = std::abs(su), v = std::abs(sv);
                const double open = 0.8 * part.hollow;
                if (detmath::pow(u, part.shape) + detmath::pow(v, part.shape) < detmath::pow(open, part.shape)) crown.own[static_cast<std::size_t>(y) * W + x] = -1;
                double turn = detmath::atan2_turns(sv, su) - p.gap_at;
                turn -= std::floor(turn + 0.5);
                if (std::abs(turn) < p.gap * 0.5) crown.own[static_cast<std::size_t>(y) * W + x] = -1;
            }
        // A limb reaches into the mass it bears as far as its first leaves: a body of leaves is not full, and must
        // not hang in the air over the end of its limb. (Into a hollow mass that is open below the stem comes
        // through the gap, and reaches on through the open middle to the leaves over it; a closed ring sits on its
        // stem.)
        for (std::size_t q = 0; q < sk.masses.size(); ++q) {
            const MassBody& mb = sk.masses[q];
            if (mb.limb < 0) continue;
            const PlantPart& part = rec.bears[static_cast<std::size_t>(mb.part)];
            if (part.lift > 0) continue;  // (what floats is held by its gap, not by a limb)
            const double beyond = part.hollow > 0 && part.gap > 0 && part.open == MassOpen::below ? 2.0 : 1.0;
            const double far = std::sqrt((lens.col(mb.at) - lens.col(mb.from)) * (lens.col(mb.at) - lens.col(mb.from)) + (lens.row(mb.at) - lens.row(mb.from)) * (lens.row(mb.at) - lens.row(mb.from)));
            const int steps = static_cast<int>(std::ceil(far * 2));
            const auto along = [&](double t) { return P3{mb.from.x + (mb.at.x - mb.from.x) * t, mb.from.y + (mb.at.y - mb.from.y) * t, mb.from.z + (mb.at.z - mb.from.z) * t}; };
            int found = -1;
            const int last = static_cast<int>(steps * beyond);
            for (int i = 0; i <= last && found < 0; ++i) {
                const P3 p = along(steps ? static_cast<double>(i) / steps : 0.0);
                if (mass_at(static_cast<int>(std::floor(lens.col(p))), static_cast<int>(std::floor(lens.row(p)))) == static_cast<int>(q)) found = i;
            }
            if (found <= 0) continue;
            Limb reach;
            reach.path.push_back(LimbNode{mb.from, mb.from_r});
            reach.path.push_back(LimbNode{along(std::min(beyond, (found + 4.0) / steps)), mb.from_r});
            paint.stroke(reach, mb.limb + 1, bark, nullptr, 2.0, Ink{kNone, 0, kAir});
        }
        // A limb shows before the leaves where it is nearer than the front of the body of leaves there.
        std::vector<uint8_t> shows(static_cast<std::size_t>(strands), 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int at = crown.at(x, y);
                if (at < 0) continue;
                const int q = crown.clumps[static_cast<std::size_t>(at)].mass;
                const MassBody& mb = sk.masses[static_cast<std::size_t>(q)];
                const CrownPlan& p = plans[static_cast<std::size_t>(q)];
                const double u = (x + 0.5 - p.cx) / p.rx, v = (y + 0.5 - p.cy) / rows[static_cast<std::size_t>(q)];
                const double bulge = std::sqrt(mb.wy * mb.wy + lens.a * lens.a * mb.wz * mb.wz) * std::sqrt(std::max(0.0, 1.0 - u * u - v * v));
                if (L.near[L.idx(x, y)] > lens.near(mb.at) + bulge + 0.03) hidden.at(x, y) = 1;
                else shows[static_cast<std::size_t>(strand[static_cast<std::size_t>(q)])] = 1;
            }
        draw_crown(s, crown, r.fork(4), style, &hidden, dusk);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (crown.leaf(x, y) && !hidden.get(x, y)) {
                    L.who[L.idx(x, y)] = static_cast<int16_t>(kWhoPart + sk.masses[static_cast<std::size_t>(crown.clumps[static_cast<std::size_t>(crown.at(x, y))].mass)].part);
                    hits[L.idx(x, y)].owner = -1;
                }
        m.masses = strands;
        for (const uint8_t v : shows) m.masses_drawn += v;
        // their shadows: every clump casts a disc from where it lies on the body
        if (top)
            for (const Clump& c : crown.clumps) {
                const MassBody& mb = sk.masses[static_cast<std::size_t>(c.mass)];
                const CrownPlan& p = plans[static_cast<std::size_t>(c.mass)];
                const double v = std::clamp((c.y - p.cy) / rows[static_cast<std::size_t>(c.mass)], -1.0, 1.0);
                const double span = std::sqrt(lens.a * lens.a * mb.wy * mb.wy + mb.wz * mb.wz);
                const P3 on{0, mb.at.y + v * lens.a * mb.wy * mb.wy / span, std::max(0.0, mb.at.z - v * mb.wz * mb.wz / span)};
                blots.push_back(Blot{c.x + kEast * on.z * T, lens.ground(on) + kSouth * on.z * T, c.r, c.r * 0.5});
            }
    }
    const auto leaf = [&](int x, int y) { return crown.leaf(x, y) && !hidden.get(x, y); };

    // ---- marks on masses and tiers: laid over what shows of each, in their own colour
    for (std::size_t pi = 0; pi < rec.bears.size(); ++pi) {
        const PlantPart& part = rec.bears[pi];
        if (solid_kind(part.kind) || part.mark.kind == MarkKind::none || part.mark.kind == MarkKind::thorns) continue;
        const int16_t mine = static_cast<int16_t>(kWhoPart + static_cast<int>(pi));
        int x0 = W, x1 = -1, y0 = H, y1 = -1;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (L.who[L.idx(x, y)] == mine && (leaf(x, y) || L.tier.get(x, y))) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        if (x1 < 0) continue;
        const Grid layout = mark_layout(part.mark, x1 - x0 + 1, y1 - y0 + 1, S, r.fork(900 + pi));
        const uint8_t ramp = role_ramps(part.mark.role).plain;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                if (L.who[L.idx(x, y)] != mine || !(leaf(x, y) || L.tier.get(x, y)) || !layout.get(x - x0, y - y0)) continue;
                const Ink here = s.get(x, y);
                s.put(x, y, Ink{ramp, static_cast<uint8_t>(ramp == here.ramp ? std::max(1, here.tone - 2) : here.tone), here.kind});
                L.marked.at(x, y) = 1;
            }
    }

    // ---- limbs (and solids) under leaves and under tiers stand in their shadow: two tones darker right below, one
    // below that (what glows is shaded by nothing)
    const auto shaded = [&](int x, int y, const Ink& here) {
        const SolidHit& h = hits[L.idx(x, y)];
        if (h.owner >= 0) {
            const SolidItem& it = items[static_cast<std::size_t>(h.owner)];
            return (h.inner && it.inside_set ? it.inside : it.role) != PlantRole::glow;
        }
        return here.ramp == bark && !glow_body;
    };
    for (int x = 0; x < W; ++x)
        for (int y = 0; y + 1 < H; ++y) {
            const bool mass = leaf(x, y), tier = !mass && L.tier.get(x, y);
            if ((!mass && !tier) || leaf(x, y + 1) || L.tier.get(x, y + 1)) continue;
            for (int d = 1; d <= S.px(mass ? 5 : 3) && y + d < H; ++d) {
                if (leaf(x, y + d) || L.tier.get(x, y + d)) break;
                const Ink here = s.get(x, y + d);
                if (!shaded(x, y + d, here)) continue;
                s.put(x, y + d, Ink{here.ramp, static_cast<uint8_t>(std::max(1, here.tone - (d <= S.px(2) ? 2 : 1))), here.kind});
            }
        }
    // ... and what lies under a cap, a plate or a shelf (the leaves and tiers too)
    if (!items.empty())
        for (int x = 0; x < W; ++x)
            for (int y = 0; y + 1 < H; ++y) {
                const int o = hits[L.idx(x, y)].owner;
                if (o < 0 || !items[static_cast<std::size_t>(o)].caster || hits[L.idx(x, y + 1)].owner == o) continue;
                for (int d = 1; d <= S.px(4) && y + d < H; ++d) {
                    if (hits[L.idx(x, y + d)].owner == o) break;
                    const Ink here = s.get(x, y + d);
                    if (!s.solid(x, y + d) || !(shaded(x, y + d, here) || leaf(x, y + d) || L.tier.get(x, y + d))) continue;
                    s.put(x, y + d, Ink{here.ramp, static_cast<uint8_t>(std::max(1, here.tone - (d <= S.px(2) ? 2 : 1))), here.kind});
                }
            }

    // ---- a mass that stands on the ground: its lowest leaves are dark where they meet it
    for (std::size_t q = 0; q < sk.masses.size(); ++q) {
        if (!sk.masses[q].grounded) continue;
        int x0 = W, x1 = -1, low = -1;
        for (int x = 0; x < W; ++x) {
            int y = H - 1;
            while (y >= 0 && !(leaf(x, y) && crown.clumps[static_cast<std::size_t>(crown.at(x, y))].mass == static_cast<int>(q))) --y;
            if (y < 0) continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x), low = std::max(low, y);
            const Ink here = s.get(x, y);
            if (here.kind == kTop) s.put(x, y, Ink{here.ramp, static_cast<uint8_t>(std::max(2, std::min<int>(here.tone, 4) - 1)), here.kind});
        }
        if (x1 >= 0) out.contacts.push_back(Contact{x0 + 1, x1 - 1, low, 3 + (x1 - x0) / 4});
    }

    // ---- fruit: each a pixel or two with a light one up and to the left. In its masses; on its tiers, if it has no
    // masses; at the ends of its limbs, if it bears nothing
    if (sk.fruit) {
        FeatureRng rf = r.fork(5);
        struct At {
            int x, y;
        };
        std::vector<At> at;
        const int want = std::max(1, S.px(rec.fruit));
        const uint8_t ramp = role_ramps(rec.fruit_role).plain;
        const auto body = [&](int x, int y) { return leaf(x, y) || (L.inside(x, y) && L.tier.get(x, y) != 0); };
        const auto apart = [&](int x, int y) {
            for (const At& o : at)
                if (std::abs(x - o.x) < S.px(6) && std::abs(y - o.y) < S.px(5)) return false;
            return true;
        };
        if (!sk.masses.empty()) {
            for (int tries = 0; tries < 80 + 8 * want && static_cast<int>(at.size()) < want; ++tries) {
                FeatureRng rt = rf.fork(static_cast<uint64_t>(tries));
                const int q = rt.below(static_cast<int>(sk.masses.size()));
                const CrownPlan& p = plans[static_cast<std::size_t>(q)];
                const double ux = rt.range(-0.85, 0.85);
                const double uy = rt.range(-0.55, 0.8);
                const int x = rounded(p.cx + ux * p.rx), y = rounded(p.cy + uy * rows[static_cast<std::size_t>(q)]);
                if (leaf(x - 1, y - 1) && leaf(x + 2, y + 2) && leaf(x - 1, y + 2) && leaf(x + 2, y - 1) && apart(x, y)) at.push_back({x, y});
            }
        } else {
            // where it may hang: on a tier, with leaf all around it; or at the end of a limb, above its foot
            std::vector<At> where;
            const bool tiers = !sk.tiers.empty();
            for (int y = 1; y + 2 < H; ++y)
                for (int x = 1; x + 2 < W; ++x) {
                    if (tiers) {
                        if (body(x - 1, y - 1) && body(x + 2, y + 2) && body(x - 1, y + 2) && body(x + 2, y - 1) && body(x, y)) where.push_back({x, y});
                        continue;
                    }
                    if (L.limb[L.idx(x, y)] <= 0 || !s.solid(x, y) || y > fy - S.px(4)) continue;
                    int beside = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) beside += (dx || dy) && s.solid(x + dx, y + dy);
                    if (beside <= 1) where.push_back({x, y});
                }
            for (int tries = 0; tries < 80 + 8 * want && static_cast<int>(at.size()) < want && !where.empty(); ++tries) {
                FeatureRng rt = rf.fork(static_cast<uint64_t>(tries));
                const At o = where[static_cast<std::size_t>(rt.below(static_cast<int>(where.size())))];
                if (apart(o.x, o.y)) at.push_back(o);
            }
        }
        const auto fruit_px = [&](int x, int y, uint8_t tone) {
            s.put(x, y, Ink{ramp, tone, kCrisp});
            if (L.inside(x, y)) L.who[L.idx(x, y)] = kWhoFruit;
        };
        for (const At& o : at) {
            fruit_px(o.x, o.y, 6);
            if (S.small() || shrub) {
                fruit_px(o.x, o.y + 1, 3);  // a pixel, and its dark side
                continue;
            }
            fruit_px(o.x + 1, o.y, 5);
            fruit_px(o.x, o.y + 1, 4);
            fruit_px(o.x + 1, o.y + 1, 3);
        }
        m.fruit = static_cast<int>(at.size());
    }

    // ---- thorns: short spikes on the outlines of what bears them (the body: its stems, arms and foot; a part)
    if (rec.mark.kind == MarkKind::thorns) {
        thorns(S, s, L, kWhoBody, rec.mark, r.fork(950));
        thorns(S, s, L, kWhoArm, rec.mark, r.fork(951));
        thorns(S, s, L, kWhoFoot, rec.mark, r.fork(952));
    }
    for (std::size_t pi = 0; pi < rec.bears.size(); ++pi)
        if (rec.bears[pi].mark.kind == MarkKind::thorns) thorns(S, s, L, static_cast<int16_t>(kWhoPart + static_cast<int>(pi)), rec.bears[pi].mark, r.fork(960 + pi));

    // ---- specks: what does not hang together with the plant is not of it
    {
        std::vector<int> label;
        const std::vector<int> size = pieces(s, label, &L.tether);
        const int most = static_cast<int>(std::max_element(size.begin(), size.end()) - size.begin());
        // (a piece with something of a limb in it is no speck: it is joined to the plant below; nor is one with
        // something of a solid in it)
        std::vector<uint8_t> limbed(size.size(), 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (label[static_cast<std::size_t>(y) * W + x] && ((L.limb[L.idx(x, y)] > 0 && !leaf(x, y) && !L.tier.get(x, y)) || hits[L.idx(x, y)].owner >= 0))
                    limbed[static_cast<std::size_t>(label[static_cast<std::size_t>(y) * W + x])] = 1;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int id = label[static_cast<std::size_t>(y) * W + x];
                if (id && id != most && size[static_cast<std::size_t>(id)] <= S.px(10) && !limbed[static_cast<std::size_t>(id)]) s.put(x, y, Ink{kNone, 0, kAir});
            }
    }

    // ---- one piece: what still stands apart from the plant (a mass that the ground cut off from its limb, a tier
    // beside a thin arm) is joined to it by a twig, the shortest way
    for (int guard = 0; guard < 64; ++guard) {
        std::vector<int> label;
        const std::vector<int> size = pieces(s, label, &L.tether);
        if (size.size() <= 2) break;
        const int most = static_cast<int>(std::max_element(size.begin(), size.end()) - size.begin());
        // breadth first from the largest piece over the empty pixels, to the first pixel of another piece
        std::vector<int> from(label.size(), -1), queue;
        for (int i = 0; i < W * H; ++i)
            if (label[static_cast<std::size_t>(i)] == most) from[static_cast<std::size_t>(i)] = i, queue.push_back(i);
        int found = -1;
        for (std::size_t q = 0; q < queue.size() && found < 0; ++q) {
            const int at = queue[q];
            for (int d = 0; d < 8 && found < 0; ++d) {
                static const int kStep[8][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
                const int nx = at % W + kStep[d][0], ny = at / W + kStep[d][1];
                if (nx < 0 || ny < 0 || nx >= W || ny >= H || from[static_cast<std::size_t>(ny) * W + nx] >= 0) continue;
                from[static_cast<std::size_t>(ny) * W + nx] = at;
                if (label[static_cast<std::size_t>(ny) * W + nx]) found = ny * W + nx;
                else queue.push_back(ny * W + nx);
            }
        }
        if (found < 0) break;
        for (int at = from[static_cast<std::size_t>(found)]; label[static_cast<std::size_t>(at)] != most; at = from[static_cast<std::size_t>(at)]) {
            s.put(at % W, at / W, Ink{bark, 4, kCrisp});
            L.limb[static_cast<std::size_t>(at)] = 1;
            L.who[static_cast<std::size_t>(at)] = kWhoArm;
        }
    }
    {
        std::vector<int> label;
        m.pieces = static_cast<int>(pieces(s, label, &L.tether).size()) - 1;
    }

    // ---- what shows of it in the end: the pixels of every stem, of every mass and of every tier
    {
        std::vector<int> of_limb(sk.limbs.size(), 0), of_mass(static_cast<std::size_t>(strands), 0), of_tier(256, 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (!s.solid(x, y)) continue;
                if (leaf(x, y)) ++of_mass[static_cast<std::size_t>(strand[static_cast<std::size_t>(crown.clumps[static_cast<std::size_t>(crown.at(x, y))].mass)])], ++m.leaf;
                else if (L.tier.get(x, y)) ++of_tier[L.tier.get(x, y)], ++m.leaf;
                else if (L.limb[L.idx(x, y)] > 0) ++of_limb[static_cast<std::size_t>(L.limb[L.idx(x, y)] - 1)], ++m.bark;
            }
        // (so many pixels on tiles of 16: as much of it on larger ones)
        const int area = std::max(1, S.T * S.T / 256), across = std::max(1, S.T / 16);
        for (std::size_t q = 0; q < sk.limbs.size(); ++q) {
            const Limb& l = sk.limbs[q];
            if (l.hidden) continue;
            if (l.level == 0) ++m.stems, m.stems_clear += of_limb[q] >= 2 * across;
            if (l.level == 1 && !l.spike && !l.stilt && !l.stalk) ++m.arms, m.arms_clear += of_limb[q] >= 2 * across;
        }
        for (const int n : of_mass) m.masses_clear += n >= 5 * area;
        for (const int n : of_tier) m.tiers_clear += n >= 3 * area;
        // whose its pixels are, and those in the colour of a mark; the parts of the other kinds that show
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (!s.solid(x, y)) continue;
                const int who = L.who[L.idx(x, y)];
                if (who == kWhoBody) ++m.body_px;
                else if (who == kWhoArm) ++m.arm_px;
                else if (who == kWhoFoot) ++m.foot_px;
                else if (who >= kWhoPart && who - kWhoPart < static_cast<int>(m.part_px.size())) ++m.part_px[static_cast<std::size_t>(who - kWhoPart)];
                m.mark_px += L.marked.at(x, y) != 0;
            }
        m.bodies = static_cast<int>(sk.bodies.size());
        std::vector<uint8_t> seen(items.size(), 0);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int o = hits[L.idx(x, y)].owner;
                if (o >= 0 && s.solid(x, y) && L.who[L.idx(x, y)] == items[static_cast<std::size_t>(o)].whose) seen[static_cast<std::size_t>(o)] = 1;
            }
        for (const int id : body_item) m.bodies_drawn += id >= 0 && seen[static_cast<std::size_t>(id)];
    }

    // ---- its shadow on the ground, where nothing of it is drawn: the limbs' pixel by pixel, a core and a fringe
    // along its far side; the blots of the leaves and the tiers
    if (top) {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (s.solid(x, y)) continue;
                if (L.core.at(x, y)) s.shadow(x, y, 2);
                else if (L.core.open(x - 1, y) || L.core.open(x, y - 1)) s.shadow(x, y, 1);
            }
        cast_blots(s, blots, shrub && S.small() ? 1.0 : S.d(1.2));
    }

    // ---- where it stands, and the room its foot takes
    int lowest = 0;
    for (int y = H - 1; y >= 0 && !lowest; --y)
        for (int x = 0; x < W; ++x)
            if (s.solid(x, y)) {
                lowest = y;
                break;
            }
    s.foot_x = fx;
    s.foot_y = std::max(fy, lowest - 1);
    const double half = std::max(-sk.left, sk.right) * T;
    const int girth = std::max(1, rounded(sk.girth * T));
    // (the room is in whole pixels, rounded down: crowns close over a wood, as they always did)
    int radius;
    if (!top) radius = shrub ? std::max(2, static_cast<int>(half * 2 / 3)) : S.px(6);
    else if (shrub) radius = std::max(2, static_cast<int>(half * 0.75));
    else if (sk.masses.empty() && sk.tiers.empty() && sk.bodies.empty() && sk.feet.empty()) radius = girth + S.px(4);
    else if (sk.masses.empty()) radius = std::min(S.px(24), static_cast<int>(half * 0.75));
    else radius = std::min(S.px(24), std::max(girth + S.px(3), static_cast<int>(half * 0.55)));
    if (sk.span > 0) radius = std::max(radius, rounded(sk.span * 0.5 * T) + girth);
    out.radius = std::max(1, radius);
    m.thinnest = paint.thinnest == 99 ? 0 : paint.thinnest;
    m.height = sk.top;
    // it stands: what stands on the ground of it is drawn there, and its foot is on its lowest row (a root may reach
    // a row lower)
    for (const Contact& c : out.contacts)
        for (int x = c.x0; x <= c.x1; ++x) m.stands = m.stands || s.solid(x, c.row);
    m.stands = m.stands && lowest - s.foot_y >= 0 && lowest - s.foot_y <= 1;
    // (a plant that floats stands on nothing, by design: it is held over the ground under it by its gap)
    if (sk.lift > 0) m.stands = true;
    m.floats = sk.lift > 0;
    for (const PlantPart& part : rec.bears) m.floats = m.floats || part.lift > 0;
    out.tether = L.tether;
    if (measures) *measures = m;
    return out;
}

void dress_in_grass(const Scale& S, Drawn& d, FeatureRng r) {
    for (std::size_t q = 0; q < d.contacts.size(); ++q) {
        const Contact& c = d.contacts[q];
        blades_at(S, d.s, r.fork(q), c.x0, c.x1, c.row, c.count);
    }
}

bool stands_on(const PlantRecord& rec, const char* ground) {
    const std::string list = " " + rec.on + " ";
    return list.find(" " + std::string(ground) + " ") != std::string::npos;
}

FeatureRng individual_rng(const PlantRecord& rec, uint64_t seed, int individual) {
    return FeatureRng(seed, salt("flora")).fork(salt(rec.name)).fork(static_cast<uint64_t>(individual));
}

}  // namespace

PlantReach plant_reach(const PlantRecord& rec) {
    PlantReach out;
    const auto take = [&](const Skeleton& sk) {
        out.wide = std::max(out.wide, sk.right - sk.left + kReachMargin);
        out.tall = std::max(out.tall, sk.top + 0.5 * (sk.front - sk.back) + kReachMargin);
        out.parts = std::max(out.parts, static_cast<int>(sk.masses.size() + sk.tiers.size() + sk.bodies.size()));
        out.limbs = std::max(out.limbs, static_cast<int>(sk.limbs.size()));
    };
    take(grow_plant(rec, FeatureRng(0, salt("flora fault")), kIndividuals - 1, 1.0));
    for (int i = 0; i < kIndividuals; ++i) take(grow_plant(rec, individual_rng(rec, 0, i).fork(1), i));
    return out;
}

Sprite draw_individual(const Scale& S, const PlantRecord& rec, const Skeleton& sk, FeatureRng r, View view, Dress dress, const Style& style, int* radius, PlantMeasures* measures, bool dusk) {
    Drawn d = draw(S, rec, sk, r, view, dress == kInSnow, style, measures, dusk);
    if (dress == kInGrass) dress_in_grass(S, d, r.fork(6));
    if (radius) *radius = d.radius;
    return d.s;
}

KindRule flora_rule(const PlantRecord& rec, View view) {
    const bool shrub = rec.habit == PlantHabit::shrub;
    bool tiers = false, masses = false;
    for (const PlantPart& p : rec.bears) (p.kind == PlantPartKind::tiers ? tiers : masses) = true;  // (any other kind counts with the masses)
    KindRule rule{};
    rule.name = rec.name.c_str();
    // its field of drifts is its own, by its name: the order of a flora does not move the others (the four known
    // kinds keep the fields they always had)
    static const char* const kKnown[4] = {"tree", "pine", "bare tree", "bush"};
    rule.drift = 16 + static_cast<int>(salt(rec.name) % 4096);
    for (int k = 0; k < 4; ++k)
        if (rec.name == kKnown[k]) rule.drift = 9 + k;
    // (plants are of one order, whatever their habit: where two want the same room neither habit wins, so that a full
    // stand is shared by the shares of its species, its shrubs among its trees)
    rule.order = 13;
    rule.hangs = 0;
    rule.family = shrub ? 3 : (tiers ? 2 : (masses ? 1 : 4));
    if (view == View::top) {
        rule.on = rec.on.c_str();
        rule.thick = rec.thick.c_str();
        rule.inside_min = shrub ? 6 : 8;
        rule.inside_max = 0;
        rule.per_mille = rec.plenty_top;
        rule.drift_low = rec.drifts_top;
    } else {
        // from the side it grows from the turf; from bare earth too, if it stands on bare ground top-down
        rule.on = stands_on(rec, "cracked") || stands_on(rec, "dirt") || stands_on(rec, "sand") ? "soil deep" : "soil";
        rule.thick = "";
        rule.inside_min = rule.inside_max = 0;
        rule.per_mille = rec.plenty_side;
        rule.drift_low = rec.drifts_side;
        rule.sky = !shrub;
    }
    return rule;
}

void make_flora(std::vector<Made>& out, const Inks& inks, const Tint& tint, uint64_t seed, const Scale& S, View view, const std::vector<FloraEntry>& flora, int kind) {
    const uint8_t bare = dress_bit(kBare), grassy = dress_bit(kInGrass), snowy = dress_bit(kInSnow);
    const Style& style = style_of(tint);
    const bool top = view == View::top;
    const bool dusk = biome_of(tint).lamps;  // (what glows is brighter at dusk, as the lamps are lit)
    for (std::size_t f = 0; f < flora.size(); ++f) {
        const PlantRecord& rec = flora[f].plant;
        const bool leafy = !rec.bears.empty();
        const bool in_snow = top && stands_on(rec, "snow");
        const bool deep = !top && (stands_on(rec, "cracked") || stands_on(rec, "dirt") || stands_on(rec, "sand"));
        for (int i = 0; i < kIndividuals; ++i) {
            const FeatureRng r = individual_rng(rec, seed, i);
            const Skeleton sk = grow_plant(rec, r.fork(1), i);
            Drawn d = draw(S, rec, sk, r.fork(2), view, false, style, nullptr, dusk);
            // on bare ground (a plant without leaves stands in the snow as it stands on bare ground); in the side view
            // only what grows from bare earth
            if (top || deep) add(S, out, d.s, inks, tint, rec.name.c_str(), kind + static_cast<int>(f), in_snow && !leafy ? bare | snowy : bare, d.radius, false);
            dress_in_grass(S, d, r.fork(2).fork(6));
            add(S, out, d.s, inks, tint, rec.name.c_str(), kind + static_cast<int>(f), grassy, d.radius, false);
        }
    }
    // in the snow: those that stand on it, with snow on their tiers and on the tops of their masses (they come last:
    // the others keep their places in the set)
    for (std::size_t f = 0; f < flora.size(); ++f) {
        const PlantRecord& rec = flora[f].plant;
        if (!top || rec.bears.empty() || !stands_on(rec, "snow")) continue;
        for (int i = 0; i < kIndividuals; ++i) {
            const FeatureRng r = individual_rng(rec, seed, i);
            const Skeleton sk = grow_plant(rec, r.fork(1), i);
            const Drawn d = draw(S, rec, sk, r.fork(2), view, true, style, nullptr, dusk);
            add(S, out, d.s, inks, tint, rec.name.c_str(), kind + static_cast<int>(f), snowy, d.radius, false);
        }
    }
}

}  // namespace spritegen::tiles::detail

namespace spritegen::tiles {

std::string plant_drawn_fault(const PlantRecord& rec, uint64_t seed) {
    using namespace detail;
    const Tint classic{0, 0, 0};
    const Style& plain = style_of(classic);
    for (const int tile : {16, 24, 32})
        for (const View view : {View::top, View::side}) {
            const Scale S{tile};
            for (int i = 0; i < kIndividuals; ++i) {
                const FeatureRng r = individual_rng(rec, seed, i);
                const Skeleton sk = grow_plant(rec, r.fork(1), i);
                PlantMeasures m;
                const Drawn d = draw(S, rec, sk, r.fork(2), view, false, plain, &m, false);
                const std::string who = "individual " + std::to_string(i) + " on tiles of " + std::to_string(tile) + (view == View::top ? ", top-down" : ", from the side");
                // (what floats by design hangs together with what carries it by its gap)
                const int count = m.pieces;
                if (count == 0) return who + ": nothing is drawn of it";
                if (count != 1) return who + ": it falls into " + std::to_string(count) + " pieces";
                if (!m.stands) return who + ": it does not stand on its foot";
                if (m.limbs_drawn != m.limbs || (m.limbs > 0 && m.thinnest < 1)) return who + ": a limb is lost";
                int x0 = d.s.w(), x1 = -1, y0 = d.s.h(), y1 = -1;
                for (int y = 0; y < d.s.h(); ++y)
                    for (int x = 0; x < d.s.w(); ++x)
                        if (d.s.solid(x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                if (x1 - x0 + 1 > kPlantWide * tile || y1 - y0 + 1 > kPlantTall * tile) return who + ": it is larger than the largest plant there may be";
            }
        }
    return "";
}

std::string plant_broken(const PlantRecord& rec) {
    using namespace detail;
    const Tint classic{0, 0, 0};
    const Style& plain = style_of(classic);
    for (const int tile : {16, 24, 32})
        for (const View view : {View::top, View::side}) {
            const Scale S{tile};
            for (int i = 0; i < kIndividuals; ++i) {
                const FeatureRng r = individual_rng(rec, 0, i);
                const Skeleton sk = grow_plant(rec, r.fork(1), i);
                const Drawn d = draw(S, rec, sk, r.fork(2), view, false, plain, nullptr, false);
                const std::string who = "individual " + std::to_string(i) + " on tiles of " + std::to_string(tile) + (view == View::top ? ", top-down" : ", from the side");
                int x0 = d.s.w(), x1 = -1, y0 = d.s.h(), y1 = -1;
                for (int y = 0; y < d.s.h(); ++y)
                    for (int x = 0; x < d.s.w(); ++x)
                        if (d.s.solid(x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                if (x1 < 0) return who + ": nothing is drawn of it";
                if (x1 - x0 + 1 > kPlantWide * tile || y1 - y0 + 1 > kPlantTall * tile) return who + ": it is larger than the detail layer places";
            }
        }
    return "";
}

std::string plant_shows_fault(const PlantRecord& rec, uint64_t seed) {
    using namespace detail;
    const Tint classic{0, 0, 0};
    const Style& plain = style_of(classic);
    const Scale small{16}, large{32};
    for (int i = 0; i < kIndividuals; ++i) {
        const FeatureRng r = individual_rng(rec, seed, i);
        const Skeleton sk = grow_plant(rec, r.fork(1), i);
        PlantMeasures m, big;
        draw(small, rec, sk, r.fork(2), View::top, false, plain, &m, false);
        draw(large, rec, sk, r.fork(2), View::top, false, plain, &big, false);
        const std::string who = "individual " + std::to_string(i) + " on tiles of 16, top-down";
        // its skeleton: every stem of a shrub (or it is a heap of leaves); of a tree, something of it
        if (rec.habit == PlantHabit::shrub && m.stems_clear < m.stems) return who + ": " + std::to_string(m.stems - m.stems_clear) + " of its " + std::to_string(m.stems) + (m.stems - m.stems_clear == 1 ? " stems does not show" : " stems do not show");
        if (m.bark < 3) return who + ": nothing of its skeleton shows";
        // its arms, if each bears something of its own: one of them at least shows between the stem and what it bears
        // (leaf that hangs along drooping arms hides them, and is meant to)
        bool on_arms = false;
        for (const PlantPart& part : rec.bears) {
            const bool hangs = part.where == PlantPartWhere::along_arms && rec.attitude == Attitude::droop && rec.arms != Arms::fork;
            on_arms = on_arms || part.where == PlantPartWhere::tips || (part.where == PlantPartWhere::along_arms && !hangs);
        }
        if (on_arms && m.arms > 0 && m.arms_clear == 0) return who + ": none of its " + std::to_string(m.arms) + " arms shows under what they bear";
        // its parts: as many as on tiles of 32 within one, and half of them at least
        if (m.masses_clear < big.masses_clear - 1 || 2 * m.masses_clear < m.masses)
            return who + ": only " + std::to_string(m.masses_clear) + " of its " + std::to_string(m.masses) + " masses show (" + std::to_string(big.masses_clear) + " on tiles of 32)";
        if (m.tiers_clear < big.tiers_clear - 1 || m.tiers_clear < m.tiers - 1)
            return who + ": only " + std::to_string(m.tiers_clear) + " of its " + std::to_string(m.tiers) + " tiers show (" + std::to_string(big.tiers_clear) + " on tiles of 32)";
    }
    return "";
}

PlantPicture draw_plant(const PlantRecord& rec, const Tint& tint, uint64_t seed, int individual, View view, int tile, uint8_t dress) {
    using namespace detail;
    const Scale S{tile};
    const Inks ink = inks(view, tint);
    const FeatureRng r = individual_rng(rec, seed, individual);
    const Skeleton sk = grow_plant(rec, r.fork(1), individual);
    PlantMeasures m;
    int radius = 0;
    const Dress d = dress & kOnSnow ? kInSnow : (dress & kOnGrass ? kInGrass : kBare);
    const Sprite s = draw_individual(S, rec, sk, r.fork(2), view, d, style_of(tint), &radius, &m, biome_of(tint).lamps);
    PlantPicture out;
    std::vector<Made> made;
    add(S, made, s, ink, tint, rec.name.c_str(), 0, dress, radius, false);
    if (!made.empty()) {
        out.image = made[0].detail.image;
        out.foot_x = made[0].detail.foot_x;
        out.foot_y = made[0].detail.foot_y;
    }
    out.radius = radius;
    out.limbs = m.limbs, out.limbs_drawn = m.limbs_drawn, out.thinnest = m.thinnest;
    out.masses = m.masses, out.masses_drawn = m.masses_drawn, out.tiers = m.tiers, out.tiers_drawn = m.tiers_drawn;
    out.stems = m.stems, out.stems_clear = m.stems_clear, out.masses_clear = m.masses_clear, out.tiers_clear = m.tiers_clear;
    out.arms = m.arms, out.arms_clear = m.arms_clear;
    out.bark = m.bark, out.leaf = m.leaf, out.fruit = m.fruit;
    out.bodies = m.bodies, out.bodies_drawn = m.bodies_drawn;
    out.body_px = m.body_px, out.arm_px = m.arm_px, out.foot_px = m.foot_px, out.mark_px = m.mark_px, out.part_px = m.part_px;
    out.floats = m.floats;
    out.height = m.height;
    // what its ink is: its pieces, its reach
    int x0 = s.w(), x1 = -1, y0 = s.h(), y1 = -1, shadow_x = -1;
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            if (s.shade.get(x, y)) shadow_x = std::max(shadow_x, x);
            if (!s.solid(x, y)) continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
    // (its pieces, with what floats by design held to what carries it: the measure of the picture undressed)
    out.pieces = m.pieces;
    if (x1 >= 0) {
        out.wide = (x1 - x0 + 1) / static_cast<double>(tile);
        out.tall = (y1 - y0 + 1) / static_cast<double>(tile);
        out.lowest = out.foot_y + (y1 - s.foot_y);
        out.shadow_reach = std::max(0, shadow_x - x1) / static_cast<double>(tile);
        out.foot_inked = m.stands;
    }
    return out;
}

}  // namespace spritegen::tiles
