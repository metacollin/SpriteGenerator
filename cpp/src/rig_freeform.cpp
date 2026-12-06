// Freeform creatures. The body is grown by a cellular automaton, as the
// original sprites are: a random fill shaped by soft blobs, random walks that
// become limbs, and the original's smoothing rule (death 4, birth 5). The
// skeleton is then read off the grown shape: its thick core becomes a spine
// (front and top views: on the mirror axis, with side lobes) or a tree of
// discs (side view), and every limb a chain of bones along its ridge, with
// the flesh radius taken from the distance to the shape's edge. Limbs that
// reach the ground (seen from above: that spread sideways) walk with IK; the
// others sway as tendrils, and the longest of those strikes.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t { kSpine = 1, kLobe, kLimb, kSocket, kToe };

constexpr int kG = 41;  // the growth grid (odd: the mirror axis is a column)
constexpr int kAx = kG / 2;
constexpr double kDeg = 1.0 / 360.0;

struct Grid {
    std::array<uint8_t, kG * kG> c{};
    bool at(int x, int y) const { return x >= 0 && y >= 0 && x < kG && y < kG && c[y * kG + x]; }
    void set(int x, int y) {
        if (x >= 0 && y >= 0 && x < kG && y < kG) c[y * kG + x] = 1;
    }
    int count() const {
        int n = 0;
        for (uint8_t v : c) n += v;
        return n;
    }
};

struct Lobe {
    double x, y, rx, ry;
};

double wrap_half(double t) { return t - std::floor(t + 0.5); }  // (-1/2, 1/2]

// --- growth ------------------------------------------------------------------------------

// A soft elliptical blob of fill probability.
void blob(std::vector<float>& P, const Lobe& l) {
    for (int y = 0; y < kG; ++y)
        for (int x = 0; x < kG; ++x) {
            const double dx = (x - l.x) / l.rx, dy = (y - l.y) / l.ry;
            const double v = detmath::smoothstep(1.3, 0.7, std::sqrt(dx * dx + dy * dy));
            float& p = P[static_cast<std::size_t>(y) * kG + x];
            p = std::max(p, static_cast<float>(v));
        }
}

// A diamond brush of radius `w` (symmetric shapes: the left half only, the
// automaton runs on the mirrored map).
void brush(Grid& m, int x, int y, int w, bool sym) {
    for (int oy = -w; oy <= w; ++oy)
        for (int ox = -w; ox <= w; ++ox)
            if (std::abs(ox) + std::abs(oy) <= w && (!sym || x + ox <= kAx)) m.set(x + ox, y + oy);
}

// A random walk from (x, y) toward (tx, ty) that draws a limb. Some walks
// fork once, half way.
void walk(Grid& m, FeatureRng& rng, double x, double y, double tx, double ty, int w, double wiggle, bool sym,
          double fork, bool first = true) {
    std::vector<std::array<double, 2>> pts;
    for (int i = 0; i < 200; ++i) {
        const double dx = tx - x, dy = ty - y;
        const double d = std::sqrt(dx * dx + dy * dy);
        if (d < 1.0) break;
        const double jx = rng.range(-wiggle, wiggle);
        const double jy = rng.range(-wiggle, wiggle);
        double sx = dx / d + jx, sy = dy / d + jy;
        const double n = std::sqrt(sx * sx + sy * sy);
        if (n > 0) {
            sx /= n;
            sy /= n;
        }
        x += 0.8 * sx;
        y += 0.8 * sy;
        pts.push_back({x, y});
        brush(m, static_cast<int>(std::floor(x + 0.5)), static_cast<int>(std::floor(y + 0.5)), w, sym);
    }
    if (!first || fork <= 0 || pts.size() < 7) return;
    if (!rng.chance(fork)) return;
    const std::array<double, 2> f = pts[pts.size() / 2];
    const double side = rng.chance(0.5) ? 1.0 : -1.0;
    const double turn = rng.range(0.08, 0.18);
    const double a = detmath::atan2_turns(ty - f[1], tx - f[0]) + side * turn;
    const double L = 0.6 * std::sqrt((tx - f[0]) * (tx - f[0]) + (ty - f[1]) * (ty - f[1])) + 2;
    walk(m, rng, f[0], f[1], f[0] + L * detmath::cos_turns(a), f[1] + L * detmath::sin_turns(a), std::max(1, w - 1),
         wiggle, sym, 0, false);
}

// The original's smoothing: a cell lives on with 4 neighbours, is born with 6.
void automaton(Grid& m, int steps) {
    Grid b;
    for (int s = 0; s < steps; ++s) {
        for (int y = 0; y < kG; ++y)
            for (int x = 0; x < kG; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) n += (dx || dy) && m.at(x + dx, y + dy);
                b.c[static_cast<std::size_t>(y) * kG + x] = m.at(x, y) ? n >= 4 : n > 5;
            }
        m = b;
    }
}

// Keeps the largest 4-connected piece and fills its holes.
void clean(Grid& m) {
    std::array<int, kG * kG> lab;
    lab.fill(-1);
    std::vector<int> sizes;
    std::vector<int> st;
    for (int i = 0; i < kG * kG; ++i) {
        if (!m.c[i] || lab[i] >= 0) continue;
        const int id = static_cast<int>(sizes.size());
        sizes.push_back(0);
        st.push_back(i);
        lab[i] = id;
        while (!st.empty()) {
            const int j = st.back();
            st.pop_back();
            ++sizes[id];
            const int x = j % kG, y = j / kG;
            const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
            for (const auto& q : nb)
                if (m.at(q[0], q[1]) && lab[q[1] * kG + q[0]] < 0) {
                    lab[q[1] * kG + q[0]] = id;
                    st.push_back(q[1] * kG + q[0]);
                }
        }
    }
    if (sizes.empty()) return;
    const int keep = static_cast<int>(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());
    for (int i = 0; i < kG * kG; ++i) m.c[i] = lab[i] == keep;
    // holes: empty cells that do not reach the border
    std::array<uint8_t, kG * kG> out{};
    for (int i = 0; i < kG * kG; ++i) {
        const int x = i % kG, y = i / kG;
        if (m.c[i] || out[i] || (x != 0 && y != 0 && x != kG - 1 && y != kG - 1)) continue;
        st.push_back(i);
        out[i] = 1;
        while (!st.empty()) {
            const int j = st.back();
            st.pop_back();
            const int jx = j % kG, jy = j / kG;
            const int nb[4][2] = {{jx + 1, jy}, {jx - 1, jy}, {jx, jy + 1}, {jx, jy - 1}};
            for (const auto& q : nb) {
                if (q[0] < 0 || q[1] < 0 || q[0] >= kG || q[1] >= kG) continue;
                const int k = q[1] * kG + q[0];
                if (!m.c[k] && !out[k]) {
                    out[k] = 1;
                    st.push_back(k);
                }
            }
        }
    }
    for (int i = 0; i < kG * kG; ++i)
        if (!m.c[i] && !out[i]) m.c[i] = 1;
}

// Grows the shape of a creature seen from `view` (front / top: mirror
// symmetric). `root` is the attempt's stream.
Grid grow(const FeatureRng& root, View view) {
    FeatureRng rv = root.fork(1);
    const bool sym = view != View::Side;
    std::vector<float> P(static_cast<std::size_t>(kG) * kG, 0.0f);
    Grid m;
    std::vector<Lobe> lobes;
    const double wiggle = rv.range(0.4, 1.3);
    static constexpr double kForks[] = {0.0, 0.0, 0.3, 0.6};
    const double fork = kForks[rv.below(4)];
    const int legw = rv.below(4) < 3 ? 1 : 2;
    uint64_t walk_id = 0;
    // every limb draws from its own stream
    const auto limb = [&](double x, double y, double tx, double ty, int w, double wig, double fk) {
        FeatureRng lr = root.fork(100 + walk_id++);
        walk(m, lr, x, y, tx, ty, w, wig, sym, fk);
    };
    if (view == View::Front) {
        const double cy = rv.range(0.25, 0.5) * kG;
        const double rx = rv.range(0.10, 0.24) * kG;
        const double ry = rv.range(0.10, 0.22) * kG;
        lobes.push_back({kAx, cy, rx, ry});
        const double extra = rv.uniform();
        if (extra < 0.3) {  // a second lobe below (abdomen, hips)
            const double oy = rv.range(1.1, 1.7);
            const double sx = rv.range(0.6, 1.2);
            const double sy = rv.range(0.6, 1.0);
            lobes.push_back({kAx, cy + ry * oy, rx * sx, ry * sy});
        } else if (extra < 0.5) {  // a head on a neck
            const double hr = rv.range(0.07, 0.12) * kG;
            const double up = rv.range(1.0, 2.2);
            lobes.push_back({kAx, std::max(hr + 1.0, cy - ry - hr * up), hr, hr});
            for (int y = std::max(0, static_cast<int>(lobes.back().y)); y < static_cast<int>(cy); ++y) {
                P[static_cast<std::size_t>(y) * kG + kAx] = 0.95f;
                P[static_cast<std::size_t>(y) * kG + kAx - 1] = std::max(P[static_cast<std::size_t>(y) * kG + kAx - 1], 0.7f);
            }
        } else if (extra < 0.65) {  // shoulders
            const double sx = rv.range(0.6, 1.0);
            lobes.push_back({kAx - rx * sx, cy - ry * 0.3, rx * 0.6, ry * 0.7});
        }
        for (const Lobe& l : lobes) blob(P, l);
        const Lobe low = *std::max_element(lobes.begin(), lobes.end(),
                                           [](const Lobe& a, const Lobe& b) { return a.y + a.ry < b.y + b.ry; });
        const Lobe high = *std::min_element(lobes.begin(), lobes.end(),
                                            [](const Lobe& a, const Lobe& b) { return a.y - a.ry < b.y - b.ry; });
        static constexpr int kLegs[] = {0, 1, 1, 2, 2, 3, 4};
        const int legs = kLegs[rv.below(7)];
        for (int k = 0; k < legs; ++k) {
            const double fx = rv.range(0.1, 0.8);
            const double fy = rv.range(0.2, 0.7);
            const double spread = rv.range(0.0, 0.35);
            const double x0 = kAx - low.rx * fx, y0 = low.y + low.ry * fy;
            const double tx = std::max(1.0, x0 - spread * kG * (k + 1) / std::max(1, legs));
            limb(x0, y0, tx, kG - 1, legw, wiggle, fork * 0.5);
        }
        static constexpr int kArms[] = {0, 1, 1, 2, 3};
        const int arms = kArms[rv.below(5)] + (legs == 0 ? 1 : 0);
        for (int k = 0; k < arms; ++k) {
            const Lobe& l = lobes[rv.below(static_cast<int>(lobes.size()))];
            const double fy = rv.range(-0.6, 0.4);
            const double a = rv.range(-0.475, 0.125);  // turns from +u; mirrored to the left below
            const double L = rv.range(0.25, 0.5) * kG;
            const int w = rv.below(3) < 2 ? 1 : 2;
            const double x0 = kAx - l.rx * 0.5, y0 = l.y + l.ry * fy;
            limb(x0, y0, x0 - std::fabs(detmath::cos_turns(a)) * L, y0 + detmath::sin_turns(a) * L, w, wiggle, fork);
        }
        if (legs == 0 || rv.chance(0.3)) {
            if (rv.chance(0.6)) {  // a tail or tentacle below the middle
                const double len = rv.range(4.0, 10.0);
                const double y1 = legs == 0 ? kG - 1.0 : std::min(kG - 1.0, low.y + low.ry + len);
                limb(kAx, low.y + low.ry * 0.5, kAx, y1, 1, 0.3, 0.0);
            } else {  // a stalk on top
                const double dx = rv.range(2.0, 8.0);
                const double dy = rv.range(3.0, 9.0);
                limb(kAx, high.y, kAx - dx, std::max(1.0, high.y - high.ry - dy), 1, wiggle, fork);
            }
        }
    } else if (view == View::Top) {
        static constexpr int kSegs[] = {2, 3, 3};
        const int n = kSegs[rv.below(3)];
        double y = rv.range(0.2, 0.3) * kG;
        for (int k = 0; k < n; ++k) {
            const double r = rv.range(0.07, 0.16) * kG;
            const double ry = r * rv.range(0.8, 1.6);
            lobes.push_back({kAx, y + ry, r, ry});
            const double gap = rv.range(0.75, 1.0);
            y += 2 * ry * gap;
        }
        for (const Lobe& l : lobes) blob(P, l);
        const Lobe mid = lobes[n > 2 ? 1 : 0];
        static constexpr int kLegs[] = {2, 3, 3, 4};
        const int legs = kLegs[rv.below(4)];
        for (int k = 0; k < legs; ++k) {
            const double t = legs > 1 ? static_cast<double>(k) / (legs - 1) : 0.5;
            const double fan = rv.range(0.04, 0.07);
            const double L = rv.range(0.25, 0.45) * kG;
            const double y0 = mid.y + mid.ry * (-0.6 + 1.2 * t);
            const double a = 0.5 + (0.5 * (legs - 1) - k) * fan;  // the front legs reach forward (up)
            const double x0 = kAx - mid.rx * 0.6;
            limb(x0, y0, kAx - mid.rx + L * detmath::cos_turns(a), y0 + L * detmath::sin_turns(a), legw, wiggle,
                 fork * 0.5);
        }
        if (rv.chance(0.7)) {  // antennae or mandibles
            const Lobe& hd = lobes[0];
            const double dx = rv.range(2.0, 9.0);
            const double dy = rv.range(4.0, 10.0);
            limb(kAx - hd.rx * 0.4, hd.y - hd.ry * 0.6, kAx - dx, std::max(0.0, hd.y - hd.ry - dy), 1, wiggle, fork);
        }
        if (rv.chance(0.4)) {  // a tail or sting
            const Lobe& tl = lobes.back();
            const double len = rv.range(4.0, 9.0);
            limb(kAx, tl.y, kAx, std::min(kG - 1.0, tl.y + tl.ry + len), 1, 0.3, 0.0);
        }
    } else {
        const double bx = rv.range(0.35, 0.55) * kG;
        const double by = rv.range(0.3, 0.5) * kG;
        const double rx = rv.range(0.18, 0.3) * kG;
        const double ry = rv.range(0.09, 0.16) * kG;
        lobes.push_back({bx, by, rx, ry});
        if (rv.chance(0.5)) {  // a rump
            const double ox = rv.range(0.9, 1.3);
            const double oy = rv.range(-0.3, 0.3);
            const double sy = rv.range(0.8, 1.3);
            lobes.push_back({bx - rx * ox, by + oy * ry, rx * 0.6, ry * sy});
        }
        // a head in front, sometimes raised on a neck
        const double hr = rv.range(0.06, 0.11) * kG;
        const double hx = bx + rx + hr * rv.range(0.2, 1.8);
        const double hy = by - ry * rv.range(0.0, 1.6);
        const double hs = rv.range(1.0, 1.5);
        lobes.push_back({hx, hy, hr * hs, hr});
        for (const Lobe& l : lobes) blob(P, l);
        limb(bx + rx * 0.7, by, hx, hy, 1, 0.3, 0.0);
        static constexpr int kLegs[] = {1, 2, 2, 3, 4};
        const int legs = kLegs[rv.below(5)];
        const double bot = by + ry * 0.6;
        for (int k = 0; k < legs; ++k) {
            const double jit = rv.range(-1.0, 1.0);
            const double dx = rv.range(-4.0, 4.0);
            const double x0 = bx - rx * 0.8 + 1.6 * rx * (k + 0.5) / legs + jit;
            limb(x0, bot, x0 + dx, kG - 1.0, legw, wiggle, fork * 0.5);
        }
        if (rv.chance(0.7)) {  // a tail
            const Lobe& tl = lobes.size() > 2 ? lobes[1] : lobes[0];
            const double len = rv.range(5.0, 12.0);
            const double dy = rv.range(-8.0, 6.0);
            const int w = rv.below(3) < 2 ? 1 : 2;
            const double x0 = tl.x - tl.rx * 0.7;
            limb(x0, tl.y, std::max(0.0, x0 - len), tl.y + dy, w, wiggle, fork);
        }
        if (rv.chance(0.6)) {  // antennae or horns
            const double dx = rv.range(-3.0, 5.0);
            const double dy = rv.range(5.0, 10.0);
            limb(hx, hy - hr * 0.5, hx + dx, std::max(0.0, hy - dy), 1, wiggle, fork);
        }
    }
    // the random fill, shaped by the blobs
    FeatureRng rf = root.fork(2);
    for (int y = 0; y < kG; ++y)
        for (int x = 0; x < (sym ? kAx + 1 : kG); ++x) {
            const double p = 0.05 + 0.88 * P[static_cast<std::size_t>(y) * kG + x];
            if (rf.uniform() < p) m.set(x, y);
        }
    if (sym)
        for (int y = 0; y < kG; ++y)
            for (int x = 0; x < kAx; ++x) m.c[static_cast<std::size_t>(y) * kG + (kG - 1 - x)] = m.c[static_cast<std::size_t>(y) * kG + x];
    automaton(m, 3);
    clean(m);
    return m;
}

// --- the skeleton of a shape ----------------------------------------------------------------

struct Pt {
    double x, y;
};

double dist(Pt a, Pt b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// distance from p to the segment a-b, and the position along it
double seg_dist(Pt p, Pt a, Pt b, double& t) {
    const double vx = b.x - a.x, vy = b.y - a.y;
    const double l2 = vx * vx + vy * vy;
    t = l2 > 0 ? std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy) / l2, 0.0, 1.0) : 0.0;
    const double qx = a.x + t * vx - p.x, qy = a.y + t * vy - p.y;
    return std::sqrt(qx * qx + qy * qy);
}

// Euclidean distance from every cell of the shape to the nearest empty cell
// (outside the grid counts as empty).
std::array<double, kG * kG> distance_map(const Grid& m) {
    std::vector<std::array<int, 2>> empty;
    for (int y = -1; y <= kG; ++y)
        for (int x = -1; x <= kG; ++x) {
            if (m.at(x, y)) continue;
            bool edge = false;  // only empty cells next to the shape can be nearest
            for (int dy = -1; dy <= 1 && !edge; ++dy)
                for (int dx = -1; dx <= 1; ++dx) edge |= m.at(x + dx, y + dy);
            if (edge) empty.push_back({x, y});
        }
    std::array<double, kG * kG> D{};
    for (int y = 0; y < kG; ++y)
        for (int x = 0; x < kG; ++x) {
            if (!m.at(x, y)) continue;
            int best = 1 << 30;
            for (const auto& e : empty) best = std::min(best, (e[0] - x) * (e[0] - x) + (e[1] - y) * (e[1] - y));
            D[static_cast<std::size_t>(y) * kG + x] = std::sqrt(static_cast<double>(best));
        }
    return D;
}

struct Disc {
    Pt c;
    double r;
};

// A limb: its ridge from the body to the tip (smoothed), and the flesh radius
// along it. A fork branches off another chain.
struct Chain {
    std::vector<Pt> pts;
    std::vector<double> rad;
    int parent = -1;  // fork: the chain it branches from
    bool leg = false, weapon = false;
    double length() const {
        double L = 0;
        for (std::size_t i = 1; i < pts.size(); ++i) L += dist(pts[i - 1], pts[i]);
        return L;
    }
};

struct Skeleton {
    bool sym = false;
    // front / top: spine samples on the axis (x = kAx) and side lobes; side:
    // a tree of discs (parent indices, the first is the root)
    std::vector<Disc> spine, lobes, discs;
    std::vector<int> disc_parent;
    std::vector<Chain> chains;
    double ground = 0, top = kG;  // lowest and highest row of the shape
};

double flesh_radius(double d) { return std::max(0.45, d - 0.5); }

// The ridge of a piece of the shape from its attachment cells to its farthest
// cell (breadth-first distance), following the largest distance to the edge.
bool ridge(const std::vector<int>& cells, const std::vector<uint8_t>& attached, const std::array<double, kG * kG>& D,
           std::vector<Pt>& path, std::vector<double>& rad) {
    std::array<int, kG * kG> dist_to;
    dist_to.fill(-1);
    std::array<uint8_t, kG * kG> in{};
    for (int c : cells) in[c] = 1;
    std::vector<int> q;
    for (std::size_t i = 0; i < cells.size(); ++i)
        if (attached[i]) {
            dist_to[cells[i]] = 0;
            q.push_back(cells[i]);
        }
    if (q.empty()) return false;
    for (std::size_t h = 0; h < q.size(); ++h) {
        const int c = q[h], x = c % kG, y = c / kG;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int xx = x + dx, yy = y + dy;
                if ((!dx && !dy) || xx < 0 || yy < 0 || xx >= kG || yy >= kG) continue;
                const int k = yy * kG + xx;
                if (in[k] && dist_to[k] < 0) {
                    dist_to[k] = dist_to[c] + 1;
                    q.push_back(k);
                }
            }
    }
    // the tip: farthest, then lowest, then outermost (left)
    int tip = q[0];
    for (int c : q) {
        const int a = dist_to[c], b = dist_to[tip];
        if (a > b || (a == b && (c / kG > tip / kG || (c / kG == tip / kG && c % kG < tip % kG)))) tip = c;
    }
    if (dist_to[tip] < 2) return false;
    std::vector<int> cellpath{tip};
    int c = tip;
    while (dist_to[c] > 0) {
        int best = -1;
        const int x = c % kG, y = c / kG;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int xx = x + dx, yy = y + dy;
                if ((!dx && !dy) || xx < 0 || yy < 0 || xx >= kG || yy >= kG) continue;
                const int k = yy * kG + xx;
                if (dist_to[k] != dist_to[c] - 1) continue;
                if (best < 0 || D[k] > D[best] || (D[k] == D[best] && k > best)) best = k;
            }
        c = best;
        cellpath.push_back(c);
    }
    std::reverse(cellpath.begin(), cellpath.end());
    path.clear();
    rad.clear();
    for (int k : cellpath) {
        path.push_back({static_cast<double>(k % kG), static_cast<double>(k / kG)});
        rad.push_back(flesh_radius(D[k]));
    }
    // smooth the ridge (the ends stay)
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<Pt> s = path;
        for (std::size_t i = 1; i + 1 < path.size(); ++i)
            s[i] = {0.25 * path[i - 1].x + 0.5 * path[i].x + 0.25 * path[i + 1].x,
                    0.25 * path[i - 1].y + 0.5 * path[i].y + 0.25 * path[i + 1].y};
        path = s;
    }
    return true;
}

// Splits a grid region into 8-connected pieces (cells listed in scan order).
std::vector<std::vector<int>> pieces(const std::array<uint8_t, kG * kG>& region) {
    std::array<int, kG * kG> lab;
    lab.fill(-1);
    std::vector<std::vector<int>> out;
    std::vector<int> st;
    for (int i = 0; i < kG * kG; ++i) {
        if (!region[i] || lab[i] >= 0) continue;
        const int id = static_cast<int>(out.size());
        out.emplace_back();
        st.push_back(i);
        lab[i] = id;
        while (!st.empty()) {
            const int j = st.back();
            st.pop_back();
            out[id].push_back(j);
            const int x = j % kG, y = j / kG;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = x + dx, yy = y + dy;
                    if ((!dx && !dy) || xx < 0 || yy < 0 || xx >= kG || yy >= kG) continue;
                    const int k = yy * kG + xx;
                    if (region[k] && lab[k] < 0) {
                        lab[k] = id;
                        st.push_back(k);
                    }
                }
        }
        std::sort(out[id].begin(), out[id].end());
    }
    return out;
}

Skeleton skeletonize(const Grid& m, View view) {
    Skeleton sk;
    sk.sym = view != View::Side;
    const std::array<double, kG * kG> D = distance_map(m);
    const auto d_at = [&](int x, int y) { return m.at(x, y) ? D[static_cast<std::size_t>(y) * kG + x] : 0.0; };
    for (int y = 0; y < kG; ++y)
        for (int x = 0; x < kG; ++x)
            if (m.at(x, y)) {
                sk.ground = std::max(sk.ground, static_cast<double>(y));
                sk.top = std::min(sk.top, static_cast<double>(y));
            }
    // the core: the thick part around the deepest point (front / top: on the axis)
    int rx = kAx, ry = 0;
    double dmax = 0;
    for (int y = 0; y < kG; ++y)
        for (int x = 0; x < kG; ++x) {
            if (sk.sym && x != kAx) continue;
            if (d_at(x, y) > dmax) {
                dmax = d_at(x, y);
                rx = x;
                ry = y;
            }
        }
    if (dmax <= 0) return sk;
    // (thick enough to be body, not a stout limb)
    const double tau = std::max(1.8, 0.7 * dmax);
    std::array<uint8_t, kG * kG> thick{};
    for (int i = 0; i < kG * kG; ++i) thick[i] = m.c[i] && D[i] >= tau;
    std::array<uint8_t, kG * kG> core{};
    {
        std::vector<int> st{ry * kG + rx};
        core[ry * kG + rx] = 1;
        while (!st.empty()) {
            const int j = st.back();
            st.pop_back();
            const int x = j % kG, y = j / kG;
            const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
            for (const auto& q : nb) {
                if (q[0] < 0 || q[1] < 0 || q[0] >= kG || q[1] >= kG) continue;
                const int k = q[1] * kG + q[0];
                if (thick[k] && !core[k]) {
                    core[k] = 1;
                    st.push_back(k);
                }
            }
        }
    }
    // discs covering the core, deepest first (front / top: the left half;
    // discs close to the axis move onto it)
    std::array<uint8_t, kG * kG> covered{};
    std::vector<Disc> discs;
    while (discs.size() < 10) {
        int best = -1;
        for (int i = 0; i < kG * kG; ++i) {
            if (!core[i] || covered[i] || (sk.sym && i % kG > kAx)) continue;
            if (best < 0 || D[i] > D[best]) best = i;
        }
        if (best < 0) break;
        int x = best % kG;
        const int y = best / kG;
        if (sk.sym && kAx - x <= std::max(1.0, 0.35 * D[best]) && m.at(kAx, y)) x = kAx;
        const Disc d{{static_cast<double>(x), static_cast<double>(y)}, d_at(x, y)};
        discs.push_back(d);
        for (int i = 0; i < kG * kG; ++i) {
            const Pt p{static_cast<double>(i % kG), static_cast<double>(i / kG)};
            const Pt mp{2.0 * kAx - d.c.x, d.c.y};
            if (dist(p, d.c) <= 0.85 * d.r || (sk.sym && dist(p, mp) <= 0.85 * d.r)) covered[i] = 1;
        }
    }
    // the region the core flesh explains
    std::array<uint8_t, kG * kG> body{};
    const auto cover_cone = [&](Pt a, double ra, Pt b, double rb) {
        for (int i = 0; i < kG * kG; ++i) {
            const Pt p{static_cast<double>(i % kG), static_cast<double>(i / kG)};
            double t;
            const double d = seg_dist(p, a, b, t);
            if (d <= ra + (rb - ra) * t + 0.6) body[i] = 1;
            if (sk.sym) {
                const Pt mp{2.0 * kAx - p.x, p.y};
                if (seg_dist(mp, a, b, t) <= ra + (rb - ra) * t + 0.6) body[i] = 1;
            }
        }
    };
    if (sk.sym) {
        // the spine: the axis run through the root, sampled every two cells
        int y0 = ry, y1 = ry;
        while (m.at(kAx, y0 - 1)) --y0;
        while (m.at(kAx, y1 + 1)) ++y1;
        // (discs on the axis set where the spine is thick; the run's thin ends
        // are stems)
        for (int y = y0; y <= y1; y += 2) sk.spine.push_back({{static_cast<double>(kAx), static_cast<double>(y)}, flesh_radius(d_at(kAx, y))});
        if (sk.spine.back().c.y < y1) sk.spine.push_back({{static_cast<double>(kAx), static_cast<double>(y1)}, flesh_radius(d_at(kAx, y1))});
        for (std::size_t i = 0; i + 1 < sk.spine.size(); ++i)
            cover_cone(sk.spine[i].c, sk.spine[i].r, sk.spine[i + 1].c, sk.spine[i + 1].r);
        if (sk.spine.size() == 1) cover_cone(sk.spine[0].c, sk.spine[0].r, sk.spine[0].c, sk.spine[0].r);
        for (const Disc& d : discs) {
            if (d.c.x >= kAx) continue;
            Disc l = d;
            l.r = flesh_radius(d.r + 0.5);
            sk.lobes.push_back(l);
            const double ya = std::clamp(d.c.y, sk.spine.front().c.y, sk.spine.back().c.y);
            cover_cone({static_cast<double>(kAx), ya}, std::max(0.45, flesh_radius(d_at(kAx, static_cast<int>(ya)))), l.c, l.r);
        }
    } else {
        // a tree of the discs: each joins the nearest disc already placed
        for (std::size_t i = 0; i < discs.size(); ++i) {
            Disc d = discs[i];
            d.r = flesh_radius(d.r + 0.5);
            sk.discs.push_back(d);
            int par = -1;
            double best = 1e30;
            for (std::size_t j = 0; j < i; ++j) {
                const double dd = dist(discs[i].c, discs[j].c);
                if (dd < best) {
                    best = dd;
                    par = static_cast<int>(j);
                }
            }
            sk.disc_parent.push_back(par);
            if (par >= 0) cover_cone(sk.discs[par].c, sk.discs[par].r, d.c, d.r);
            else cover_cone(d.c, d.r, d.c, d.r);
        }
    }
    // limbs: the pieces of the shape outside the body flesh that touch it
    std::array<uint8_t, kG * kG> rest{};
    for (int i = 0; i < kG * kG; ++i) rest[i] = m.c[i] && !body[i] && (!sk.sym || i % kG < kAx);
    const auto near_body = [&](int c) {
        const int x = c % kG, y = c / kG;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int xx = x + dx, yy = y + dy;
                if (xx >= 0 && yy >= 0 && xx < kG && yy < kG && body[yy * kG + xx]) return true;
            }
        return false;
    };
    for (const std::vector<int>& cells : pieces(rest)) {
        if (cells.size() < 3) continue;
        std::vector<uint8_t> att(cells.size());
        bool any = false;
        for (std::size_t i = 0; i < cells.size(); ++i) any |= (att[i] = near_body(cells[i])) != 0;
        if (!any) continue;
        Chain ch;
        if (!ridge(cells, att, D, ch.pts, ch.rad)) continue;
        const int main_id = static_cast<int>(sk.chains.size());
        sk.chains.push_back(ch);
        // a fork: what lies well away from the main ridge
        std::array<uint8_t, kG * kG> off{};
        for (int c : cells) {
            const Pt p{static_cast<double>(c % kG), static_cast<double>(c / kG)};
            double best = 1e30;
            for (std::size_t i = 0; i < ch.pts.size(); ++i) best = std::min(best, dist(p, ch.pts[i]) - ch.rad[i]);
            off[c] = best > 1.5;
        }
        std::vector<std::vector<int>> forks = pieces(off);
        std::sort(forks.begin(), forks.end(),
                  [](const std::vector<int>& a, const std::vector<int>& b) { return a.size() > b.size(); });
        if (!forks.empty() && forks[0].size() >= 4) {
            const std::vector<int>& fc = forks[0];
            std::vector<uint8_t> fatt(fc.size());
            bool fany = false;
            for (std::size_t i = 0; i < fc.size(); ++i) {
                const int x = fc[i] % kG, y = fc[i] / kG;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx >= 0 && yy >= 0 && xx < kG && yy < kG && !off[yy * kG + xx] && m.at(xx, yy)) fatt[i] = 1;
                    }
                fany |= fatt[i] != 0;
            }
            Chain f;
            if (fany && ridge(fc, fatt, D, f.pts, f.rad)) {
                f.parent = main_id;
                sk.chains.push_back(f);
            }
        }
    }
    return sk;
}

// --- the rig ---------------------------------------------------------------------------------

struct BoneRef {
    int bone;
    Pt a, b;  // rest geometry (grid cells)
    double angle;  // absolute rest angle (turns)
};

// p in the frame of a bone (along, across).
void frame_of(const BoneRef& r, Pt p, double& along, double& across) {
    const double c = detmath::cos_turns(r.angle), s = detmath::sin_turns(r.angle);
    along = (p.x - r.a.x) * c + (p.y - r.a.y) * s;
    across = -(p.x - r.a.x) * s + (p.y - r.a.y) * c;
}

// The bone (of `bones`) nearest to p.
const BoneRef& nearest(const std::vector<BoneRef>& bones, Pt p) {
    std::size_t best = 0;
    double bd = 1e30;
    for (std::size_t i = 0; i < bones.size(); ++i) {
        double t;
        const double d = seg_dist(p, bones[i].a, bones[i].b, t);
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return bones[best];
}

}  // namespace

void build_freeform(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    Rig& r = b.rig();
    const FeatureRng base(seed, salt("freeform"));
    // grow until the shape has a body and limbs (a few attempts)
    Grid shape;
    Skeleton sk;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const FeatureRng root = attempt ? base.fork(1000 + static_cast<uint64_t>(attempt)) : base;
        shape = grow(root, view);
        sk = skeletonize(shape, view);
        const bool body = sk.sym ? !sk.spine.empty() : !sk.discs.empty();
        if (body && !sk.chains.empty() && shape.count() >= 40) break;
    }
    const bool sym = sk.sym;
    if (sym ? sk.spine.empty() : sk.discs.empty()) return;
    // classify the limbs: legs reach the ground (seen from above: spread
    // sideways); the longest other limb strikes
    for (Chain& c : sk.chains) {
        if (c.parent >= 0 || c.pts.size() < 2) continue;
        const Pt a = c.pts.front(), t = c.pts.back();
        const double L = c.length();
        // (a leg is long for its thickness and the creature; stubs waddle)
        const double thick = *std::max_element(c.rad.begin(), c.rad.end());
        const bool long_enough = L >= std::max(3.0, 0.15 * (sk.ground - sk.top)) && L >= 2.5 * thick;
        if (view == View::Top)  // sideways, below the head (antennae point forward)
            c.leg = long_enough && std::fabs(t.x - a.x) >= 0.75 * std::fabs(t.y - a.y) &&
                    t.y >= (sym ? sk.spine.front().c.y : 0.0) + 2;
        else
            c.leg = long_enough && t.y >= sk.ground - 1.0 && t.y - a.y >= 0.4 * L;
    }
    {
        int w = -1;
        double best = 0;
        for (std::size_t i = 0; i < sk.chains.size(); ++i) {
            const Chain& c = sk.chains[i];
            if (c.leg || c.parent >= 0) continue;
            const double score = view == View::Side ? c.pts.back().x + 0.3 * c.length() : c.length();
            if (w < 0 || score > best) {
                best = score;
                w = static_cast<int>(i);
            }
        }
        if (w >= 0) sk.chains[w].weapon = true;
    }
    // everything relative to the root (the fit places the creature)
    const Pt origin = sym ? sk.spine.front().c : sk.discs.front().c;
    const auto rel = [&](Pt p) { return Pt{p.x - origin.x, p.y - origin.y}; };
    std::vector<BoneRef> body_bones;
    const int core = b.group(0, true, 1.0);
    r.groups[core].k = 0.5 * (sym ? sk.spine.front().r : sk.discs.front().r);
    if (sym) {
        // spine: centre bones straight down the axis
        int prev = -1;
        if (sk.spine.size() == 1) {
            prev = b.bone(-1, 0.25, 0.5, kSpine, 0, 0.0, 0.0);
            b.ellipse(prev, core, 0.0, sk.spine[0].r, sk.spine[0].r);
            body_bones.push_back({prev, rel(sk.spine[0].c), rel({sk.spine[0].c.x, sk.spine[0].c.y + 0.5}), 0.25});
        }
        for (std::size_t i = 0; i + 1 < sk.spine.size(); ++i) {
            const double len = sk.spine[i + 1].c.y - sk.spine[i].c.y;
            const int bn = prev < 0 ? b.bone(-1, 0.25, len, kSpine, 0, 0.0, 0.0) : b.bone(prev, 0.0, len, kSpine);
            b.cone(bn, core, 0.0, 1.0, sk.spine[i].r, sk.spine[i + 1].r);
            body_bones.push_back({bn, rel(sk.spine[i].c), rel(sk.spine[i + 1].c), 0.25});
            prev = bn;
        }
        // lobes: from the axis out to each side disc
        const std::vector<BoneRef> spine_bones = body_bones;
        for (const Disc& l : sk.lobes) {
            const double ya = std::clamp(l.c.y, sk.spine.front().c.y, sk.spine.back().c.y);
            std::size_t seg = 0;
            while (seg + 1 < spine_bones.size() && spine_bones[seg].b.y + origin.y < ya) ++seg;
            const BoneRef& sp = spine_bones[seg];
            const Pt a{static_cast<double>(kAx), ya};
            const double len = dist(a, l.c);
            if (len < 0.5) continue;
            const double ang = detmath::atan2_turns(l.c.y - a.y, l.c.x - a.x);
            // the spine's radius where the lobe joins
            double ra = sk.spine.front().r;
            for (std::size_t i = 0; i + 1 < sk.spine.size(); ++i)
                if (ya >= sk.spine[i].c.y && ya <= sk.spine[i + 1].c.y) {
                    const double t = (ya - sk.spine[i].c.y) / std::max(1e-9, sk.spine[i + 1].c.y - sk.spine[i].c.y);
                    ra = sk.spine[i].r + (sk.spine[i + 1].r - sk.spine[i].r) * t;
                }
            const int bn = b.bone(sp.bone, wrap_half(ang - sp.angle), len, kLobe, -1, ya - (sp.a.y + origin.y), 0.0);
            const int g = b.group(0, false, 0.5 * std::min(ra, l.r), 1.0);
            b.cone(bn, g, 0.0, 1.0, ra, l.r);
            body_bones.push_back({bn, rel(a), rel(l.c), ang});
        }
    } else {
        // a tree of discs: the root points at its first child
        std::vector<int> bone_of(sk.discs.size(), -1);
        std::vector<double> ang_of(sk.discs.size(), 0.0);
        int first_child = -1;
        for (std::size_t i = 1; i < sk.discs.size(); ++i)
            if (sk.disc_parent[i] == 0) {
                first_child = static_cast<int>(i);
                break;
            }
        const Disc& d0 = sk.discs[0];
        const double a0 = first_child >= 0
                              ? detmath::atan2_turns(sk.discs[first_child].c.y - d0.c.y, sk.discs[first_child].c.x - d0.c.x)
                              : 0.0;
        const double l0 = first_child >= 0 ? dist(d0.c, sk.discs[first_child].c) : 0.5;
        bone_of[0] = b.bone(-1, a0, std::max(0.5, l0), kSpine, 0, 0.0, 0.0);
        ang_of[0] = a0;
        if (first_child >= 0) {
            b.cone(bone_of[0], core, 0.0, 1.0, d0.r, sk.discs[first_child].r);
            bone_of[first_child] = bone_of[0];
            ang_of[first_child] = a0;
        } else {
            b.ellipse(bone_of[0], core, 0.0, d0.r, d0.r);
        }
        body_bones.push_back({bone_of[0], rel(d0.c), rel(first_child >= 0 ? sk.discs[first_child].c : d0.c), a0});
        for (std::size_t i = 1; i < sk.discs.size(); ++i) {
            if (static_cast<int>(i) == first_child) continue;
            const int p = sk.disc_parent[i];
            const Disc& dp = sk.discs[p];
            const Disc& di = sk.discs[i];
            const double ang = detmath::atan2_turns(di.c.y - dp.c.y, di.c.x - dp.c.x);
            const double len = std::max(0.5, dist(dp.c, di.c));
            // children start at their parent disc: the parent bone's end, or
            // the root's start
            const int pb = bone_of[p];
            const double pang = ang_of[p];
            const int bn = p == 0 ? b.bone(pb, wrap_half(ang - pang), len, kSpine, 0, 0.0, 0.0)
                                  : b.bone(pb, wrap_half(ang - pang), len, kSpine);
            b.cone(bn, core, 0.0, 1.0, dp.r, di.r);
            bone_of[i] = bn;
            ang_of[i] = ang;
            body_bones.push_back({bn, rel(dp.c), rel(di.c), ang});
        }
    }
    // limbs: chains of bones along the ridges
    std::vector<std::vector<BoneRef>> chain_bones(sk.chains.size());
    int legs = 0, tendrils = 0;
    for (std::size_t ci = 0; ci < sk.chains.size(); ++ci) {
        const Chain& c = sk.chains[ci];
        const double L = c.length();
        if (L < 1.0) continue;
        int n;
        if (c.leg) n = L < 8 ? 2 : 3;
        else n = std::clamp(static_cast<int>(std::floor(L / 3.5 + 0.5)), 1, 4);
        // joints at equal arc length, radii from the path
        std::vector<Pt> J;
        std::vector<double> R;
        double acc = 0;
        std::size_t k = 0;
        for (int j = 0; j <= n; ++j) {
            const double want = L * j / n;
            while (k + 1 < c.pts.size() && acc + dist(c.pts[k], c.pts[k + 1]) < want) {
                acc += dist(c.pts[k], c.pts[k + 1]);
                ++k;
            }
            if (k + 1 >= c.pts.size()) {
                J.push_back(c.pts.back());
                R.push_back(c.rad.back());
                continue;
            }
            const double seg = dist(c.pts[k], c.pts[k + 1]);
            const double t = seg > 0 ? std::clamp((want - acc) / seg, 0.0, 1.0) : 0.0;
            J.push_back({c.pts[k].x + (c.pts[k + 1].x - c.pts[k].x) * t, c.pts[k].y + (c.pts[k + 1].y - c.pts[k].y) * t});
            R.push_back(c.rad[k] + (c.rad[k + 1] - c.rad[k]) * t);
        }
        // the parent: the nearest body bone, or (forks) the nearest bone of the
        // chain they branch from. The limb hinges where it leaves the body;
        // a fixed socket bone reaches there from the parent's centre line, so
        // the flesh always joins however the limb turns.
        const std::vector<BoneRef>& parents = c.parent >= 0 ? chain_bones[c.parent] : body_bones;
        if (parents.empty()) continue;
        const BoneRef& par = nearest(parents, rel(J[0]));
        Pt inner;
        {
            double t;
            seg_dist(rel(J[0]), par.a, par.b, t);
            inner = {par.a.x + (par.b.x - par.a.x) * t + origin.x, par.a.y + (par.b.y - par.a.y) * t + origin.y};
        }
        // (a fork must start at its parent: one that joins far from it is
        // two limbs grown together, and is left out)
        if (c.parent >= 0 && dist(inner, J[0]) > R[0] + 2.5) continue;
        double along, across;
        frame_of(par, rel(inner), along, across);
        // legs get a knee: the chain is at least a tenth longer than the
        // hip-foot span, so the IK has room to plant the feet. A knee keeps
        // its way, except that a leg splayed flat bends up (never into the
        // ground); a straight leg bends forward (side view) or outward.
        if (c.leg && n >= 2) {
            const double hx = J[2].x - J[0].x, hy = J[2].y - J[0].y;
            const double span = std::sqrt(hx * hx + hy * hy);
            if (span > 0) {
                double nx = -hy / span, ny = hx / span;  // a normal of the hip-foot line
                double side_of = (J[1].x - J[0].x) * nx + (J[1].y - J[0].y) * ny;
                const bool flat = std::fabs(hx) > std::fabs(hy);
                if (flat && side_of * ny > 0) {  // the knee hangs below the line: mirror it up
                    J[1].x -= 2 * side_of * nx;
                    J[1].y -= 2 * side_of * ny;
                    side_of = -side_of;
                }
                const double want = view == View::Side ? 1.0 : -1.0;  // forward (+x) / outward (-x, left legs)
                const bool flip = std::fabs(side_of) > 1e-9 ? side_of < 0 : (flat ? ny > 0 : nx * want < 0);
                if (flip) {
                    nx = -nx;
                    ny = -ny;
                }
                for (int step = 0; step < 20 && dist(J[0], J[1]) + dist(J[1], J[2]) < 1.10 * span; ++step) {
                    J[1].x += 0.02 * span * nx;
                    J[1].y += 0.02 * span * ny;
                }
            }
        }
        const int side = sym ? -1 : 0;
        const int g = b.group(0, false, 0.4 * std::max(0.45, *std::min_element(R.begin(), R.end())), 1.0);
        std::vector<int> bones;
        double prev_ang = par.angle;
        int attach = par.bone;
        bool at_end = false;
        if (dist(inner, J[0]) >= 0.3) {
            const double ang = detmath::atan2_turns(J[0].y - inner.y, J[0].x - inner.x);
            attach = b.bone(par.bone, wrap_half(ang - par.angle), dist(inner, J[0]), kSocket, side, along, across);
            b.cone(attach, g, 0.0, 1.0, R[0], R[0]);
            prev_ang = ang;
            at_end = true;
        }
        // a fork of a leg that reaches the ground is a toe: it keeps its
        // direction while the leg moves (the driver undoes the leg's turn)
        const bool toe = c.parent >= 0 && sk.chains[c.parent].leg && c.pts.back().y >= sk.ground - 1.5;
        const uint8_t tag = toe ? kToe : kLimb;
        for (int j = 0; j < n; ++j) {
            const double len = std::max(0.3, dist(J[j], J[j + 1]));
            const double ang = detmath::atan2_turns(J[j + 1].y - J[j].y, J[j + 1].x - J[j].x);
            const int bn = j > 0 ? b.bone(bones.back(), wrap_half(ang - prev_ang), len, tag, side)
                                 : (at_end ? b.bone(attach, wrap_half(ang - prev_ang), len, tag, side)
                                           : b.bone(attach, wrap_half(ang - prev_ang), len, tag, side, along, across));
            const Material mat = c.weapon && j == n - 1 ? Material::Accent : Material::Body;
            b.cone(bn, g, 0.0, 1.0, R[j], R[j + 1], 0.0, mat);
            chain_bones[ci].push_back({bn, rel(J[j]), rel(J[j + 1]), ang});
            bones.push_back(bn);
            prev_ang = ang;
        }
        RigLimb l;
        l.kind = c.leg && n >= 2 ? RigLimb::Leg : (c.weapon ? RigLimb::Arm : RigLimb::Tail);
        l.side = static_cast<int8_t>(sym ? -1 : 0);
        for (int bn : bones)
            if (l.n < 4) l.bone[l.n++] = static_cast<int16_t>(bn);
        if (l.kind == RigLimb::Leg) {
            // the knee bends the way it does at rest (left-hand geometry)
            const Pt h = J[0], kn = J[1], ft = J[2];
            const double cross = (ft.x - h.x) * (kn.y - h.y) - (ft.y - h.y) * (kn.x - h.x);
            l.bend = std::fabs(cross) < 1e-6 ? (view == View::Side ? 1.0 : -1.0) : (cross > 0 ? -1.0 : 1.0);
            l.phase = (legs % 2) * 0.5;
            l.foot_u = J[n].x - origin.x;
            ++legs;
        } else {
            l.phase = 0.13 * tendrils;
            ++tendrils;
        }
        r.limbs.push_back(l);
    }
    // side view legs alternate front to back; top views fan their legs out
    if (!sym) {
        std::vector<RigLimb*> lg;
        for (RigLimb& l : r.limbs)
            if (l.kind == RigLimb::Leg) lg.push_back(&l);
        std::sort(lg.begin(), lg.end(), [](const RigLimb* a, const RigLimb* b) { return a->foot_u < b->foot_u; });
        for (std::size_t i = 0; i < lg.size(); ++i) lg[i]->phase = (i % 2) * 0.5;
    }
    r.variant = static_cast<uint8_t>(std::min(legs, 3) + 4 * (tendrils > 0 ? 1 : 0));
    r.attack = 0;
    r.belly.bone = -1;
    if (sym) {
        b.mirror_pairs();
        for (RigLimb& l : r.limbs)
            if (l.side > 0) l.phase += 0.5;  // the right side alternates with the left
    }
}

// --- driver ------------------------------------------------------------------------------------

void freeform_contacts(const Rig& r, std::vector<double>& phases) {
    phases.clear();
    for (const RigLimb& l : r.limbs)
        if (l.kind == RigLimb::Leg) phases.push_back(l.phase);
}

void drive_freeform(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const View view = r.view;
    const bool top = view == View::Top, front = view == View::Front;
    const double g = in.gain, U = r.height;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.clear();
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    RigPose rest;
    rest.world = r.rest;
    if (rest.world.size() != r.bones.size()) rest_pose(r, rest);
    std::vector<const RigLimb*> legs, tendrils;
    for (const RigLimb& l : r.limbs) (l.kind == RigLimb::Leg ? legs : tendrils).push_back(&l);
    // rest foot of a leg (the end of its last bone) and the leg's length
    const auto foot = [&](const RigLimb& l, double& u, double& y) {
        const BoneXf& e = rest.world[l.bone[l.n - 1]];
        u = e.u + e.len * e.c;
        y = e.y + e.len * e.s;
    };
    double leg_len = 0;
    for (const RigLimb* l : legs) {
        double s = 0;
        for (int k = 0; k < l->n; ++k) s += rest.world[l->bone[k]].len;
        leg_len = std::max(leg_len, s);
    }
    // a leg's foot to an output position (3-bone legs keep their last bone's
    // rest direction)
    const auto place = [&](const RigLimb& l, double ou, double oy) {
        if (l.n >= 3) {
            const BoneXf& e = rest.world[l.bone[2]];
            const double end = detmath::atan2_turns(e.s, r.bones[l.bone[2]].side > 0 ? -e.c : e.c);
            double su, sy;
            output_to_source(r, out, ou - e.len * e.c, oy - e.len * e.s, su, sy);
            limb_ik(r, l, out, su, sy, true, end);
        } else {
            double su, sy;
            output_to_source(r, out, ou, oy, su, sy);
            limb_ik(r, l, out, su, sy, false, 0.0);
        }
    };
    // how far the body may sink (whole cells): the room between the ground
    // and the lowest flesh that is not a leg (a resting belly or tail has none)
    double clear;
    {
        std::vector<uint8_t> leg_bone(r.bones.size(), 0);
        for (const RigLimb* l : legs)
            for (int k = 0; k < l->n; ++k) leg_bone[l->bone[k]] = 1;
        double low = -1e30;
        for (const Flesh& fl : r.flesh) {
            if (leg_bone[fl.bone] || fl.interior) continue;
            const BoneXf& w = rest.world[fl.bone];
            const double ya = w.y + fl.t0 * w.len * w.s, yb = w.y + fl.t1 * w.len * w.s;
            const double ra = fl.thin ? 0.5 : fl.r0, rb = fl.thin ? 0.5 : fl.r1;
            low = std::max(low, fl.kind == Flesh::Cone ? std::max(ya + ra, yb + rb) : ya + std::max(fl.r0, fl.r1));
        }
        clear = std::max(0.0, std::floor(r.ground_y - low + 1e-9));
    }
    const auto sink = [&](double dy) { return std::min(dy, clear); };
    // where a foot's tip stands on the ground line: its cap (a solid foot) or
    // half a cell (a 1-cell line) above it
    const auto sole = [&](const RigLimb& l) {
        const int e = l.bone[l.n - 1];
        double cap = 0.5;
        for (const Flesh& fl : r.flesh)
            if (fl.bone == e && !fl.thin) cap = std::max(0.5, fl.r1);
        return r.ground_y - cap;
    };
    // the way a tendril turns to lift its tip (away from the ground; seen
    // from above: forward): a positive angle turns toward +y, so a tendril
    // reaching forward (+u, left-hand geometry) lifts with a negative one
    const auto lifts = [&](const RigLimb& l) {
        const BoneXf& a = rest.world[l.bone[0]];
        const BoneXf& e = rest.world[l.bone[l.n - 1]];
        const double du = (e.u + e.len * e.c - a.u) * (r.bones[l.bone[0]].side > 0 ? -1.0 : 1.0);
        return du > 0 ? -1.0 : 1.0;
    };
    // toes keep their rest direction (their first bone undoes the turn of
    // everything above it: the leg's angles add up along the chain), and
    // flex up where their tip would go into the ground
    const auto level_toes = [&]() {
        RigPose p;
        bool posed = false;
        for (const RigLimb* l : tendrils) {
            const int b0 = l->bone[0];
            if (r.bones[b0].tag != kToe) continue;
            if (!posed) {
                p = out;
                rig_fk(r, p);  // where the legs put the toes' roots
                posed = true;
            }
            double turn = 0;
            for (int q = r.bones[b0].parent; q >= 0; q = r.bones[q].parent) turn += out.angle[q];
            double a = -turn;
            if (!top) {
                const bool tw = r.bones[b0].side > 0;
                const BoneXf& rw = rest.world[b0];
                const double th0 = detmath::atan2_turns(rw.s, tw ? -rw.c : rw.c);  // left-hand geometry
                double len = 0;
                for (int k = 0; k < l->n; ++k) len += rest.world[l->bone[k]].len;
                double cap = 0.5;
                for (const Flesh& fl : r.flesh)
                    if (fl.bone == l->bone[l->n - 1] && !fl.thin) cap = std::max(0.5, fl.r1);
                double ou, oy;
                rig_to_output(r, p, p.world[b0].u, p.world[b0].y, ou, oy);
                const double room = r.ground_y - cap - oy;  // how far the tip may reach down
                if (len > 0 && room < len * detmath::sin_turns(th0)) {
                    const double sv = std::clamp(room / len, -1.0, 1.0);
                    double th = 0.25 - detmath::acos_turns(sv);  // asin
                    if (detmath::cos_turns(th0) < 0) th = 0.5 - th;
                    a += wrap_half(th - th0);
                }
            }
            out.angle[b0] = a;
            for (int k = 1; k < l->n; ++k) out.angle[l->bone[k]] = 0;
        }
    };
    // a tendril's wave: each bone lags the one before it
    const auto wave = [&](const RigLimb& l, double amp, double ph) {
        for (int k = 0; k < l.n; ++k)
            out.angle[l.bone[k]] += amp * (0.6 + 0.4 * k) * detmath::sin_turns(ph - 0.12 * k);
    };
    // the frame with the body raised by `up` (whole cells) and the tendrils'
    // motion scaled by `damp`
    const auto frame = [&](double up, double damp) {
        out.angle.assign(r.bones.size(), 0.0);
        out.root_du = out.root_dy = 0;
        out.sx = out.sy = 1;
        if (in.loop) {
            const Clock& clk = *in.clock;
            if (in.clip == ClipKind::Idle) {
                if (!top) out.root_dy = sink(std::floor(0.5 + 0.6 * (0.5 - 0.5 * clk.cos(in.frame)))) - up;  // a breath
                for (const RigLimb* l : tendrils) wave(*l, 5 * kDeg * g * damp, clk.turns(in.frame, l->phase));
                for (const RigLimb* l : legs) {
                    double fu, fy;
                    foot(*l, fu, fy);
                    place(*l, fu, fy);
                }
                level_toes();
                return;
            }
            const bool run = in.clip == ClipKind::Run;
            for (const RigLimb* l : tendrils) wave(*l, (run ? 16.0 : 10.0) * kDeg * g * damp, clk.turns(in.frame, l->phase));
            if (legs.size() < 2) {
                // no legs, or one: it hops (two hops a loop), squashing as it lands
                const double h = clk.turns(in.frame, 0.0, 2);
                const double hop = detmath::sin_turns(0.5 * h);
                out.root_dy = -std::floor(0.5 + (run ? 0.12 : 0.07) * U * g * hop * hop) - up;
                if (!top) {
                    const double land = std::max(0.0, detmath::cos_turns(h));
                    out.sx = 1 + 0.06 * g * land * land;
                    out.sy = 1 - 0.06 * g * land * land;
                }
                return;
            }
            // stepping legs: on the ground they push back, in the air they swing
            // forward and lift (front: they step in place; top: forward is up).
            // The body crouches (whole cells) if a foot could not reach the
            // ground, and the stride stays within every leg's reach.
            const double beta = run ? 0.42 : 0.6;
            double stride = (run ? 0.55 : 0.35) * leg_len * g;
            const double lift = (run ? 0.30 : 0.18) * leg_len * g;
            // the point the IK reaches for a planted foot (the top of a third bone)
            const auto ik_point = [&](const RigLimb& l, double& u, double& y) {
                foot(l, u, y);
                if (!top) y = std::max(y, sole(l));
                if (l.n >= 3) {
                    const BoneXf& e = rest.world[l.bone[2]];
                    u -= e.len * e.c;
                    y -= e.len * e.s;
                }
            };
            double drop = 0;
            if (!top)
                for (const RigLimb* l : legs) {
                    const BoneXf& h = rest.world[l->bone[0]];
                    double tu, ty;
                    ik_point(*l, tu, ty);
                    const double reach = 0.95 * (rest.world[l->bone[0]].len + rest.world[l->bone[1]].len);
                    const double du = tu - h.u, dy = ty - h.y;
                    if (du * du + dy * dy > reach * reach)
                        drop = std::max(drop, dy - std::sqrt(std::max(0.0, reach * reach - du * du)));
                }
            drop = sink(std::ceil(drop));
            for (const RigLimb* l : legs) {
                const BoneXf& h = rest.world[l->bone[0]];
                double tu, ty;
                ik_point(*l, tu, ty);
                const double reach = 0.97 * (rest.world[l->bone[0]].len + rest.world[l->bone[1]].len);
                const double across = top ? tu - h.u : ty - h.y - drop;  // the part the stride does not change
                const double room = std::sqrt(std::max(0.0, reach * reach - across * across));
                stride = std::min(stride, 1.6 * room);
            }
            if (front) {
                const double sway = std::floor(0.5 + 0.6 * g * clk.cos(in.frame, legs[0]->phase - beta / 2));
                out.root_du = -sway;  // toward the foot on the ground
                out.root_dy = sink(drop + std::floor(0.5 + 0.5 * g * (0.5 - 0.5 * clk.cos(in.frame, 0.0, 2)))) - up;
            } else if (!top) {
                out.root_dy = sink(drop + std::floor(0.5 + (run ? 0.05 : 0.03) * U * g * (0.5 + 0.5 * clk.cos(in.frame, 0.0, 2)))) - up;
            }
            for (const RigLimb* l : legs) {
                const double ph = clk.turns(in.frame, l->phase);
                double x01, up;
                if (ph < beta) {
                    x01 = 0.5 - ph / beta;
                    up = 0;
                } else {
                    const double x = (ph - beta) / (1 - beta);
                    x01 = -0.5 + x * x * (3 - 2 * x);
                    up = detmath::sin_turns(0.5 * x);
                }
                double fu, fy;
                foot(*l, fu, fy);
                if (!top) fy = std::max(fy, sole(*l));  // every stance foot on the ground
                if (top) place(*l, fu, fy - stride * x01);
                else if (front) place(*l, fu, fy - lift * up);
                else place(*l, fu + stride * x01, fy - lift * up);
            }
            level_toes();
            return;
        }
        // one-shots
        const Controls& c = in.ctl;
        const double wind = g * std::max(0.0, -c.reach), hit = g * std::max(0.0, c.reach);
        const double air = std::floor(0.5 + g * in.jump * c.lift);
        switch (in.clip) {
            case ClipKind::Attack:
                // the weapon curls back, then lashes out; the body lunges
                for (const RigLimb* l : tendrils) {
                    const double a = (l->kind == RigLimb::Arm ? 1.0 : 0.35) * lifts(*l) * damp;
                    for (int k = 0; k < l->n; ++k) out.angle[l->bone[k]] = a * (-22 * kDeg * wind + 28 * kDeg * hit) * (k ? 0.8 : 1.0);
                }
                if (view == View::Side) out.root_du = std::floor(0.5 + 0.05 * U * g * c.lunge);
                else out.sx = out.sy = 1 + 0.07 * hit - 0.03 * wind;
                if (!top) out.root_dy = sink(std::floor(0.5 + 0.04 * U * g * c.crouch)) - up;
                break;
            case ClipKind::Hurt:
                // it recoils; tendrils flail
                for (const RigLimb* l : tendrils) {
                    const double s = lifts(*l) * damp;
                    for (int k = 0; k < l->n; ++k) out.angle[l->bone[k]] = (k % 2 ? -14.0 : 14.0) * s * kDeg * g * c.recoil;
                }
                if (view == View::Side)
                    out.root_du = std::floor(0.5 - 0.04 * U * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
                else
                    out.sx = out.sy = 1 - 0.06 * g * c.recoil;
                if (!top) out.root_dy = sink(std::floor(0.5 + 0.03 * U * g * c.recoil)) - up;
                break;
            case ClipKind::Jump:
                if (top) {
                    out.sx = out.sy = 1 + 0.12 * g * c.lift - 0.04 * g * c.crouch;
                } else {
                    out.root_dy = sink(std::floor(0.5 + 0.06 * U * g * c.crouch)) - air - up;
                    out.sx = 1 + 0.5 * g * c.squash;
                    out.sy = 1 - g * c.squash;
                }
                for (const RigLimb* l : tendrils) {
                    const double s = lifts(*l) * damp;
                    for (int k = 0; k < l->n; ++k) out.angle[l->bone[k]] = 10 * s * kDeg * g * (c.tuck - c.crouch);
                }
                break;
            default: break;
        }
        // the feet: planted while on the ground, tucked up in the air
        // (seen from above the feet stay where they are while the body scales)
        for (const RigLimb* l : legs) {
            double fu, fy;
            foot(*l, fu, fy);
            const double tuck = !top && in.clip == ClipKind::Jump ? 0.35 * c.tuck * leg_len * g : 0.0;
            place(*l, fu, fy - (top ? 0.0 : air) - tuck);
        }
        level_toes();
    };
    // nothing goes into the ground: a leg (or the body) that would raises the
    // body; a tendril that would moves less. The lowest flesh decides (mirror
    // twins alike, so symmetric frames stay symmetric).
    std::vector<uint8_t> leg_bone(r.bones.size(), 0);
    for (const RigLimb* l : legs)
        for (int k = 0; k < l->n; ++k) leg_bone[l->bone[k]] = 1;
    const auto lowest = [&](double& low, bool& tendril) {
        RigPose p = out;
        rig_fk(r, p);
        low = -1e30;
        tendril = false;
        for (const Flesh& fl : r.flesh) {
            if (fl.interior) continue;
            const BoneXf& w = p.world[fl.bone];
            for (int e = 0; e < 2; ++e) {
                const double t = e ? fl.t1 : fl.t0;
                const double rad = fl.thin ? 0.5 : (fl.kind == Flesh::Cone ? (e ? fl.r1 : fl.r0) : std::max(fl.r0, fl.r1));
                double ou, oy;
                rig_to_output(r, p, w.u + t * w.len * w.c, w.y + t * w.len * w.s + rad, ou, oy);
                if (oy > low) {
                    low = oy;
                    const uint8_t tag = r.bones[fl.bone].tag;
                    tendril = !leg_bone[fl.bone] && tag == kLimb;  // (toes go with their leg)
                }
            }
        }
    };
    double up = 0, damp = 1;
    for (int it = 0; it < 6; ++it) {
        frame(up, damp);
        if (top) break;
        double low;
        bool tendril;
        lowest(low, tendril);
        const double over = low - (r.ground_y + 0.25);
        if (over <= 0) break;
        if (tendril) damp *= 0.5;
        else up += std::ceil(over);
    }
}

}  // namespace spritegen
