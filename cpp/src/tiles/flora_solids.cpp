// Tile generator: plants as records (see flora.hpp): what is built of solids.
//
// A body with a cross-section (square, flat, ribbed, hollow; round where its
// top or its run asks for a solid), a pad, every part of the other kinds
// (caps, shelves, plates, pods, tubes, bells, spikes, orbs) and what a foot
// adds (fins, a bulb, a mound) is a surface: a cross-section swept along a
// path, its radius running as the kind says. The surface is sampled finer
// than a pixel (a third of one), and every sample is put where it shows if it
// is nearer the viewer than what is drawn there: the depth is the painter's
// own (Layer::near, as the painted limbs keep it), so a limb before a cap
// hides it and a cap before a limb hides that, whatever was drawn first. A
// sample keeps its normal and where on the surface it lies; when all are put,
// each pixel is shaded from what shows there (shade_solids): in the bands of
// the light from the north-west above (light_band, as the buildings and the
// objects are shaded), so that a flat face is one tone; a glow by how near its
// middle it is, brightest there, brighter at dusk, and shaded by nothing; a
// crystal face by face, with a highlight on its edges toward the light; the
// inside of a hollow dark. (The class Solids of the buildings is not used: it
// casts its rays from the ground, which the side view, where depth does not
// show, has none of; and its shapes are upright or straight, where a stem
// bows, waves and winds.)
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <vector>

#include "flora_internal.hpp"
#include "solids.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles::detail {

namespace {

const double kEast = 0.4, kSouth = 0.2;  // where the shadow of a point falls, for its height (see Projection)

struct D3 {
    double x = 0, y = 0, z = 0;
};
D3 add(const D3& a, const D3& b, double k = 1.0) { return D3{a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
D3 sub(const D3& a, const D3& b) { return D3{a.x - b.x, a.y - b.y, a.z - b.z}; }
D3 times(const D3& a, double k) { return D3{a.x * k, a.y * k, a.z * k}; }
double dot(const D3& a, const D3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
D3 cross(const D3& a, const D3& b) { return D3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
D3 unit(const D3& v) {
    const double l = std::sqrt(dot(v, v));
    return l > 1e-12 ? D3{v.x / l, v.y / l, v.z / l} : D3{0, 0, 1};
}
D3 of(const P3& p) { return D3{p.x, p.y, p.z}; }
P3 at(const D3& d) { return P3{d.x, d.y, d.z}; }

// The outline of a cross-section, in units of its radius: its point at `t` turns round it, its outward normal, and
// which face that is.
enum class Shape : uint8_t { round = 0, square = 1, flat = 2, ribbed = 3, polygon = 4, half = 5 };
struct Outline {
    Shape shape = Shape::round;
    int n = 0;     // ribs, faces
    double k = 0;  // flat: how thin; ribbed: how deep
    void at(double t, double& px, double& py, double& nx, double& ny, int& face) const {
        t -= std::floor(t);
        const double c = detmath::cos_turns(t), s = detmath::sin_turns(t);
        face = 0;
        switch (shape) {
            case Shape::square: {
                // a corner toward each of the four ways: the faces look half way between them
                const double m = std::abs(c) + std::abs(s);
                px = c / m, py = s / m;
                nx = (c >= 0 ? 1.0 : -1.0) * 0.7071067811865476, ny = (s >= 0 ? 1.0 : -1.0) * 0.7071067811865476;
                face = (c >= 0 ? 0 : 1) + (s >= 0 ? 0 : 2);
                break;
            }
            case Shape::flat: {
                const double kk = std::max(0.05, k);
                const double m = std::max(std::abs(c), std::abs(s) / kk);
                px = c / m, py = s / m;
                if (std::abs(c) >= std::abs(s) / kk) nx = c >= 0 ? 1.0 : -1.0, ny = 0, face = c >= 0 ? 0 : 1;
                else nx = 0, ny = s >= 0 ? 1.0 : -1.0, face = s >= 0 ? 2 : 3;
                break;
            }
            case Shape::ribbed: {
                const double rr = 1.0 - k * 0.5 * (1.0 - detmath::cos_turns(n * t));
                const double t2 = t + 1e-3;
                const double r2 = 1.0 - k * 0.5 * (1.0 - detmath::cos_turns(n * t2));
                px = rr * c, py = rr * s;
                const double qx = r2 * detmath::cos_turns(t2) - px, qy = r2 * detmath::sin_turns(t2) - py;
                const double l = std::sqrt(qx * qx + qy * qy);
                nx = l > 0 ? qy / l : c, ny = l > 0 ? -qx / l : s;
                face = static_cast<int>(std::floor(t * n * 2)) % 64;
                break;
            }
            case Shape::polygon: {
                const int f = std::max(3, n);
                const double seg = t * f, mid = (std::floor(seg) + 0.5) / f;
                const double rr = detmath::cos_turns(0.5 / f) / detmath::cos_turns(t - mid);
                px = rr * c, py = rr * s;
                nx = detmath::cos_turns(mid), ny = detmath::sin_turns(mid);
                face = static_cast<int>(std::floor(seg)) % f;
                break;
            }
            case Shape::half: {
                // a D: the half round out to x > 0, then its straight edge back (against what carries it)
                if (t < 0.5) {
                    const double a = t - 0.25;
                    px = detmath::cos_turns(a), py = detmath::sin_turns(a);
                    nx = px, ny = py;
                } else {
                    px = 0, py = 1.0 - 4.0 * (t - 0.5);
                    nx = -1, ny = 0;
                    face = 1;
                }
                break;
            }
            default:
                px = c, py = s, nx = c, ny = s;
                break;
        }
    }
    // how long it is round, in units of its radius
    double around() const {
        switch (shape) {
            case Shape::square: return 5.657;
            case Shape::flat: return 4.0 + 4.0 * std::max(0.05, k);
            case Shape::ribbed: return 6.283 * (1.0 + 0.35 * k * n / 4.0);
            case Shape::half: return 5.142;
            default: return 6.283;
        }
    }
};

// A frame across a way: two ways at right angles to it and to each other, the first as near east (or, for a way
// that runs east, as near up) as it can be.
void across(const D3& t, D3& X, D3& Y) {
    const D3 ref = std::abs(t.z) > 0.7 ? D3{1, 0, 0} : D3{0, 0, 1};
    X = unit(sub(ref, times(t, dot(ref, t))));
    Y = cross(t, X);
}

// The radius of a part of the other kinds at `z` of its length (0 at its base, 1 at its end), in shares of half its
// width.
double profile(PlantPartKind kind, int form, double z, bool hangs) {
    const double zz = std::clamp(z, 0.0, 1.0);
    switch (kind) {
        case PlantPartKind::cap:
            switch (form) {
                case 1: {  // disc: a thick disc with round edges
                    if (zz < 0.25) return 0.86 + 0.14 * detmath::sin_turns(zz / 0.25 / 4);
                    if (zz < 0.7) return 1.0;
                    const double u = (zz - 0.7) / 0.3;
                    return std::sqrt(std::max(0.0, 1.0 - u * u));
                }
                case 2: {  // bell: wide at its foot, round above
                    if (zz < 0.12) return 0.9 + 0.1 * zz / 0.12;
                    const double u = (zz - 0.12) / 0.88;
                    return (1.0 - 0.45 * detmath::pow(u, 1.4)) * std::sqrt(std::max(0.0, 1.0 - detmath::pow(u, 6.0)));
                }
                case 3:  // cone
                    if (zz < 0.1) return 0.85 + 0.15 * zz / 0.1;
                    return 1.0 - (zz - 0.1) / 0.9;
                case 4:  // funnel: narrow below, wide and open above
                    return 0.22 + 0.78 * detmath::pow(zz, 1.3);
                case 5: {  // umbrella: a thin brim, a dome over it
                    if (zz < 0.16) return 1.0;
                    const double u = (zz - 0.16) / 0.84;
                    return 0.8 * std::sqrt(std::max(0.0, 1.0 - u * u));
                }
                default: {  // dome: its rim turned under
                    if (zz < 0.12) return 0.86 + 0.14 * zz / 0.12;
                    const double u = (zz - 0.12) / 0.88;
                    return std::sqrt(std::max(0.0, 1.0 - u * u));
                }
            }
        case PlantPartKind::pod: {
            const double w = hangs ? 1.0 - zz : zz;  // (a drop that hangs has its point above)
            const double d = 2 * w - 1;
            switch (form) {
                case 1: return std::sqrt(std::max(0.0, 1.0 - d * d)) * (1.0 - 0.22 * d);  // egg: wider below
                case 2:                                                                    // drop: round below, a point above
                    if (w < 0.45) {
                        const double u = (0.45 - w) / 0.45;
                        return std::sqrt(std::max(0.0, 1.0 - u * u));
                    }
                    return detmath::pow(std::max(0.0, 1.0 - (w - 0.45) / 0.55), 1.15);
                case 3: return detmath::sin_turns(w / 2);  // spindle
                default: return std::sqrt(std::max(0.0, 1.0 - d * d));
            }
        }
        case PlantPartKind::tube: return form == 1 ? 0.42 + 0.58 * zz * zz * zz : 1.0;
        case PlantPartKind::bell: {
            // from where it hangs (a round crown) down a waist to its mouth, which flares wide
            if (zz < 0.25) return 0.52 * detmath::sin_turns(zz / 0.25 / 4);
            if (zz < 0.7) return 0.52 + 0.06 * (zz - 0.25) / 0.45;
            const double u = (zz - 0.7) / 0.3;
            return 0.58 + 0.42 * u * u;
        }
        case PlantPartKind::spike: return zz < 0.62 ? 1.0 : 1.0 - (zz - 0.62) / 0.38;
        case PlantPartKind::plate: return 0.84 + 0.16 * detmath::sin_turns(zz / 2);
        case PlantPartKind::shelf: return 0.8 + 0.2 * detmath::sin_turns(zz / 2);
        default: return 1.0;
    }
}

}  // namespace

SolidPainter::SolidPainter(const Lens& lens, Layer& L, std::vector<SolidHit>& hits, std::vector<SolidItem>& items, bool shadow)
    : lens_(lens), L_(L), hits_(hits), items_(items), shadow_(shadow), step_(0.34 / lens.T) {}

int SolidPainter::item(const SolidItem& it) {
    items_.push_back(it);
    return static_cast<int>(items_.size()) - 1;
}

void SolidPainter::put(int owner, const P3& p, double nx, double ny, double nz, double u, double v, int face, int inner) {
    const double col = lens_.col(p), row = lens_.row(p);
    if (shadow_ && !inner) {
        const double z = p.z * lens_.T, ground = lens_.ground(p);
        const int sx = static_cast<int>(std::floor(col + kEast * z)), sy = static_cast<int>(std::floor(ground - 0.5 + kSouth * z));
        if (L_.core.inside(sx, sy)) L_.core.at(sx, sy) = 1;
    }
    const int x = static_cast<int>(std::floor(col)), y = static_cast<int>(std::floor(row));
    if (!L_.inside(x, y)) return;
    const std::size_t i = L_.idx(x, y);
    const double near = lens_.near(p);
    if (near < L_.near[i]) return;
    const SolidItem& it = items_[static_cast<std::size_t>(owner)];
    L_.near[i] = static_cast<float>(near);
    L_.limb[i] = static_cast<int16_t>(it.limb >= 0 ? it.limb + 1 : 0);
    L_.who[i] = it.whose;
    SolidHit& h = hits_[i];
    h.owner = static_cast<int16_t>(owner);
    h.face = static_cast<uint8_t>(face);
    h.inner = static_cast<uint8_t>(inner);
    h.nx = static_cast<float>(nx), h.ny = static_cast<float>(ny), h.nz = static_cast<float>(nz);
    h.u = static_cast<float>(u), h.v = static_cast<float>(v);
}

void SolidPainter::thread(int owner, const P3& a, const P3& b) {
    const double T = lens_.T;
    const D3 d = sub(of(b), of(a));
    const double len = std::sqrt(dot(d, d));
    const int n = std::max(2, static_cast<int>(std::ceil(len * T / 0.4)));
    const D3 w = unit(d);
    for (int k = 0; k <= n; ++k) {
        const double t = static_cast<double>(k) / n;
        put(owner, at(add(of(a), d, t)), w.x, w.y, w.z, 0, t * len * T, 40, 0);
    }
}

void SolidPainter::sweep(int owner, const std::vector<LimbNode>& path0, int shape_code, int sides, double k_shape, double hollow_k, double twist, double turn, StemTop top, double cup, double squash) {
    if (path0.size() < 2) return;
    const double T = lens_.T;
    Outline o;
    o.shape = static_cast<Shape>(shape_code);
    o.n = sides;
    o.k = k_shape;
    const bool hollow = hollow_k > 0;
    std::vector<LimbNode> path = path0;
    const std::size_t n = path.size();
    // its length, node by node
    std::vector<double> s(n, 0.0);
    for (std::size_t k = 1; k < n; ++k) {
        const D3 d = sub(of(path[k].p), of(path[k - 1].p));
        s[k] = s[k - 1] + std::sqrt(dot(d, d));
    }
    const double L = std::max(1e-9, s.back());
    // a pointed top: over its last stretch it narrows to nothing
    if (top == StemTop::point && !hollow && path.back().r > 0) {
        const double reach = std::min(0.45 * L, 2.5 * path.back().r);
        for (std::size_t k = 0; k < n; ++k)
            if (s[k] > L - reach) path[k].r *= std::clamp((L - s[k]) / std::max(1e-9, reach), 0.0, 1.0);
    }
    // its ways, and frames across them carried from node to node (so that a section does not turn where its way does)
    std::vector<D3> t(n), X(n), Y(n);
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t a = k == 0 ? 0 : k - 1, b = k + 1 < n ? k + 1 : n - 1;
        t[k] = unit(sub(of(path[b].p), of(path[a].p)));
    }
    across(t[0], X[0], Y[0]);
    for (std::size_t k = 1; k < n; ++k) {
        const D3 x = sub(X[k - 1], times(t[k], dot(X[k - 1], t[k])));
        if (dot(x, x) < 1e-12) across(t[k], X[k], Y[k]);
        else X[k] = unit(x), Y[k] = cross(t[k], X[k]);
    }
    const double inner_k = hollow ? std::clamp(hollow_k, 0.2, 0.9) : 0.65;
    const double perimeter = o.around();
    const double sq = squash > 0 ? squash : 1.0;
    // (where a point lies round it: by its turn, over the length round the solid at its widest, where its marks wrap)
    const double wrap = std::max(1.0, items_[static_cast<std::size_t>(owner)].around);
    // the frame of the section turned by phi, and the depth squashed
    const auto turned = [&](const D3& XX, const D3& YY, double phi, D3& Xr, D3& Yr) {
        const double cp = detmath::cos_turns(phi), sp = detmath::sin_turns(phi);
        Xr = D3{XX.x * cp + YY.x * sp, XX.y * cp + YY.y * sp, XX.z * cp + YY.z * sp};
        Yr = D3{YY.x * cp - XX.x * sp, YY.y * cp - XX.y * sp, YY.z * cp - XX.z * sp};
    };
    // one ring of the surface at a point of the path
    const auto ring = [&](const D3& c, const D3& tt, const D3& XX, const D3& YY, double r, double slope, double phi, double v) {
        if (r <= 0) return;
        D3 Xr, Yr;
        turned(XX, YY, phi, Xr, Yr);
        const double around = perimeter * r;
        const int m = std::clamp(static_cast<int>(std::ceil(around / step_)), 6, 4000);
        for (int q = 0; q < m; ++q) {
            const double th = static_cast<double>(q) / m;
            double px = 0, py = 0, nx = 0, ny = 0;
            int face = 0;
            o.at(th, px, py, nx, ny, face);
            const D3 p = add(add(c, Xr, r * px), Yr, r * py * sq);
            // (where the girth changes along it, the face leans toward or away from its way)
            const double out = px * nx + py * ny;
            const D3 nn = unit(add(add(times(Xr, nx), Yr, ny / sq), tt, -slope * out));
            put(owner, at(p), nn.x, nn.y, nn.z, th * wrap, v * T, face, 0);
            if (hollow) {
                const D3 pi = add(add(c, Xr, r * inner_k * px), Yr, r * inner_k * py * sq);
                put(owner, at(pi), -nn.x, -nn.y, -nn.z, th * wrap, v * T, face, 1);
            }
        }
    };
    // along it: steps no longer than a third of a pixel, over its surface
    for (std::size_t k = 0; k + 1 < n; ++k) {
        const D3 a = of(path[k].p), b = of(path[k + 1].p);
        const double seg = s[k + 1] - s[k], dr = path[k + 1].r - path[k].r;
        const int m = std::clamp(static_cast<int>(std::ceil(std::sqrt(seg * seg + dr * dr) / step_)), 1, 4000);
        const double slope = seg > 1e-9 ? dr / seg : (dr > 0 ? 8.0 : (dr < 0 ? -8.0 : 0.0));
        const int last = k + 2 == n ? m : m - 1;
        for (int q = 0; q <= last; ++q) {
            const double f = static_cast<double>(q) / m;
            const D3 c = add(a, sub(b, a), f);
            const double r = path[k].r + dr * f;
            const D3 tt = unit(add(t[k], sub(t[k + 1], t[k]), f));
            D3 XX = add(X[k], sub(X[k + 1], X[k]), f);
            XX = unit(sub(XX, times(tt, dot(XX, tt))));
            const D3 YY = cross(tt, XX);
            const double along = s[k] + seg * f;
            ring(c, tt, XX, YY, r, slope, turn + twist * along / L, along);
        }
    }
    // its top
    const D3 e = of(path.back().p), te = t[n - 1];
    const double re = path.back().r;
    D3 Xe, Ye;
    turned(X[n - 1], Y[n - 1], turn + twist, Xe, Ye);
    // a disc of the section at a point, from rho0 to rho1 of its radius, its normal along `nn`
    const auto disc = [&](const D3& c, double r, double rho0, double rho1, const D3& nn, double v, int face, int inner) {
        if (r <= 0) return;
        const int rings = std::max(1, static_cast<int>(std::ceil((rho1 - rho0) * r / step_)));
        for (int q = 0; q <= rings; ++q) {
            const double rho = rho0 + (rho1 - rho0) * q / rings;
            const double around = perimeter * r * rho;
            const int m = std::clamp(static_cast<int>(std::ceil(around / step_)), 1, 4000);
            for (int w = 0; w < m; ++w) {
                const double th = static_cast<double>(w) / m;
                double px = 0, py = 0, nx = 0, ny = 0;
                int f = 0;
                o.at(th, px, py, nx, ny, f);
                const D3 p = add(add(c, Xe, r * rho * px), Ye, r * rho * py * sq);
                put(owner, at(p), nn.x, nn.y, nn.z, th * wrap, v * T, face, inner);
            }
        }
    };
    if (hollow || top == StemTop::open) {
        // open: a light rim, and the dark inside down to its floor
        disc(e, re, inner_k, 1.0, te, L, 20, 0);
        if (!hollow) {
            const double deep = cup > 0 ? std::min(cup, L) : std::min(0.85 * L, 2.0 * re);
            const int m = std::max(1, static_cast<int>(std::ceil(deep / step_)));
            for (int q = 0; q <= m; ++q) {
                const double down = deep * q / m;
                const D3 c = add(e, te, -down);
                // (the inside of a cup is as wide as the body is there)
                double rq = re;
                for (std::size_t k = n; k-- > 0;)
                    if (s[k] <= L - down) {
                        rq = path[k].r;
                        break;
                    }
                const double around = perimeter * rq * inner_k;
                const int mm = std::clamp(static_cast<int>(std::ceil(around / step_)), 6, 4000);
                for (int w = 0; w < mm; ++w) {
                    const double th = static_cast<double>(w) / mm;
                    double px = 0, py = 0, nx = 0, ny = 0;
                    int f = 0;
                    o.at(th, px, py, nx, ny, f);
                    const D3 p = add(add(c, Xe, rq * inner_k * px), Ye, rq * inner_k * py * sq);
                    const D3 nn = unit(add(times(Xe, nx), Ye, ny));
                    put(owner, at(p), -nn.x, -nn.y, -nn.z, th * wrap, (L - down) * T, f, 1);
                }
            }
            double rf = re;
            for (std::size_t k = n; k-- > 0;)
                if (s[k] <= L - deep) {
                    rf = path[k].r;
                    break;
                }
            disc(add(e, te, -deep), rf, 0.0, inner_k, te, L - deep, 21, 2);
        } else {
            disc(of(path.front().p), path.front().r, 0.0, inner_k, t[0], 0, 21, 2);
        }
    } else if (top == StemTop::flat) {
        disc(e, re, 0.0, 1.0, te, L, 20, 0);
    } else if (top == StemTop::round) {
        const int m = std::max(3, static_cast<int>(std::ceil(1.5708 * re / step_)));
        for (int q = 1; q <= m; ++q) {
            const double a = 0.25 * q / m;  // up to a quarter turn
            const double ca = detmath::cos_turns(a), sa = detmath::sin_turns(a);
            const D3 c = add(e, te, re * sa);
            const double r = re * ca, around = perimeter * r;
            const int mm = std::clamp(static_cast<int>(std::ceil(around / step_)), 1, 4000);
            for (int w = 0; w < mm; ++w) {
                const double th = static_cast<double>(w) / mm;
                double px = 0, py = 0, nx = 0, ny = 0;
                int f = 0;
                o.at(th, px, py, nx, ny, f);
                const D3 p = add(add(c, Xe, r * px), Ye, r * py * sq);
                const D3 nn = unit(add(times(add(times(Xe, nx), Ye, ny / sq), ca), te, sa));
                put(owner, at(p), nn.x, nn.y, nn.z, th * wrap, (L + re * sa) * T, 20 + f, 0);
            }
        }
    }
}

void SolidPainter::body(int owner, const std::vector<LimbNode>& path, const BodySection& section, double turn, StemTop top, bool closed_start, double cup) {
    (void)closed_start;  // (a body's first end stands on the ground, or in what carries it: it never shows)
    int shape = 0;
    switch (section.kind) {
        case Section::square: shape = 1; break;
        case Section::flat: shape = 2; break;
        case Section::ribbed: shape = 3; break;
        default: break;
    }
    sweep(owner, path, shape, section.n, section.k, section.kind == Section::hollow ? section.k : 0.0, section.kind == Section::flat ? section.twist : 0.0, turn, top, cup, 1.0);
}

void SolidPainter::pad(int owner, const P3& foot, const P3& tip, double half_wide, double half_thick, double face) {
    // an ellipsoid: along its way from foot to tip, across it in its plane as wide as it is, and thin through it
    const D3 a = of(foot), b = of(tip);
    const D3 way = unit(sub(b, a));
    const double half_long = 0.5 * std::sqrt(dot(sub(b, a), sub(b, a)));
    const D3 c = add(a, way, half_long);
    // its face: level, toward `face`; across it in its plane: at right angles to its way and its face
    D3 nf{detmath::cos_turns(face), detmath::sin_turns(face), 0};
    nf = sub(nf, times(way, dot(nf, way)));
    if (dot(nf, nf) < 1e-9) nf = D3{0, 1, 0};
    nf = unit(nf);
    const D3 side = cross(way, nf);
    const double T = lens_.T;
    const double big = std::max(half_long, half_wide);
    const int m1 = std::clamp(static_cast<int>(std::ceil(3.1416 * big / step_)), 8, 2000);
    const int m2 = std::clamp(static_cast<int>(std::ceil(6.2832 * big / step_)), 12, 4000);
    const double ht = std::max(1e-6, half_thick);
    for (int i = 0; i <= m1; ++i) {
        const double th = 0.5 * i / m1;  // from one end to the other, half a turn
        const double ct = detmath::cos_turns(th), st = detmath::sin_turns(th);
        for (int j = 0; j < m2; ++j) {
            const double ph = static_cast<double>(j) / m2;
            const double cp = detmath::cos_turns(ph), sp = detmath::sin_turns(ph);
            // the point on the unit ball, stretched: along, across, through
            const double ua = ct, ub = st * cp, uc = st * sp;
            const D3 p = add(add(add(c, way, half_long * ua), side, half_wide * ub), nf, ht * uc);
            const D3 nn = unit(add(add(times(way, ua / std::max(1e-6, half_long)), side, ub / std::max(1e-6, half_wide)), nf, uc / ht));
            put(owner, at(p), nn.x, nn.y, nn.z, ph * 6.2832 * half_wide * T, (ua + 1) * half_long * T, uc >= 0 ? 0 : 1, 0);
        }
    }
}

void SolidPainter::part(int owner, const PartBody& b, const PlantPart& p, FeatureRng r, double detail) {
    const double R = 0.5 * b.wide;
    const D3 base = of(b.at), axis = unit(of(b.axis));
    const double squash = b.deep > 0 ? std::clamp(b.deep / std::max(1e-6, b.wide), 0.2, 5.0) : 1.0;
    if (p.kind == PlantPartKind::orb) {
        // threads from its middle, a dot at the end of each, and a small core: fewer threads on small tiles
        const D3 c = add(base, axis, R);
        int n = p.rays > 0 ? p.rays : std::clamp(static_cast<int>(std::lround(R * 90)), 9, 40);
        n = std::max(5, static_cast<int>(std::lround(n * (0.45 + 0.55 * detail))));
        const double turn0 = r.uniform();
        const double dot_r = std::max(0.7 / lens_.T, 0.085 * R);
        const auto ball = [&](const D3& m, double rad) {
            std::vector<LimbNode> nodes;
            for (int k = 0; k <= 8; ++k) {
                const double z = static_cast<double>(k) / 8, dd = 2 * z - 1;
                nodes.push_back(LimbNode{at(add(m, D3{0, 0, 1}, rad * dd)), rad * std::sqrt(std::max(0.0, 1.0 - dd * dd))});
            }
            sweep(owner, nodes, 0, 0, 0, 0, 0, 0, StemTop::point, 0, 1.0);
        };
        for (int i = 0; i < n; ++i) {
            const double zz = 1.0 - 2.0 * (i + 0.5) / n, rr = std::sqrt(std::max(0.0, 1.0 - zz * zz));
            const double az = turn0 + 0.381966 * i;
            const D3 d{rr * detmath::cos_turns(az), rr * detmath::sin_turns(az), zz};
            const D3 end = add(c, d, R - dot_r);
            thread(owner, at(add(c, d, 0.12 * R)), at(end));
            ball(end, dot_r);
        }
        ball(c, std::max(0.75 / lens_.T, 0.14 * R));
        return;
    }
    // the others: a section swept along the axis, its radius as the kind's profile says
    const bool hangs = b.axis.z < -0.5;
    const double len = b.tall;
    const int steps = std::clamp(static_cast<int>(std::ceil(len * lens_.T * 1.5)) + 4, 8, 400);
    std::vector<LimbNode> path;
    for (int k = 0; k <= steps; ++k) {
        const double z = static_cast<double>(k) / steps;
        path.push_back(LimbNode{at(add(base, axis, len * z)), std::max(0.0, R * profile(p.kind, p.form, z, hangs))});
    }
    switch (p.kind) {
        case PlantPartKind::spike:
            // a prism of so many faces with a point, a face turned to the light
            sweep(owner, path, 4, p.faces > 0 ? p.faces : 4, 0, 0, 0, b.turn, StemTop::point, 0, squash);
            break;
        case PlantPartKind::shelf: {
            // a half round slab, standing out from where it is along its axis: swept up through its thickness
            const D3 out = unit(D3{axis.x, axis.y, 0});
            std::vector<LimbNode> slab;
            const double thick = std::max(0.9 / lens_.T, b.tall);
            for (int k = 0; k <= steps; ++k) {
                const double z = static_cast<double>(k) / steps;
                slab.push_back(LimbNode{at(add(base, D3{0, 0, 1}, thick * (z - 0.5))), std::max(0.0, R * profile(p.kind, p.form, z, false))});
            }
            sweep(owner, slab, 5, 0, 0, 0, 0, detmath::atan2_turns(out.y, out.x), StemTop::flat, 0, squash);
            break;
        }
        case PlantPartKind::tube: {
            const double hollow = std::clamp(1.0 - std::max(0.9 / lens_.T, 0.22 * R) / std::max(1e-9, R), 0.3, 0.86);
            sweep(owner, path, 0, 0, 0, hollow, 0, b.turn, StemTop::open, 0, squash);
            break;
        }
        case PlantPartKind::cap: sweep(owner, path, 0, 0, 0, 0, 0, b.turn, p.form == 4 ? StemTop::open : StemTop::point, p.form == 4 ? 0.8 * len : 0.0, squash); break;
        case PlantPartKind::plate: sweep(owner, path, 0, 0, 0, 0, 0, b.turn, StemTop::flat, 0, squash); break;
        default: sweep(owner, path, 0, 0, 0, 0, 0, b.turn, StemTop::point, 0, squash); break;
    }
}

void SolidPainter::foot(int owner, const FootBody& f, FootKind kind) {
    const D3 base = of(f.at);
    const double T = lens_.T;
    if (kind == FootKind::fins) {
        // thin wedges round the stem: from its side out over the ground, their edges falling in a curve
        const int n = std::max(2, f.n);
        const double H = f.size, D = 0.8 * f.size, tau = std::max(0.55 / T, 0.16 * f.r + 0.01);
        for (int i = 0; i < n; ++i) {
            const double az = f.turn + static_cast<double>(i) / n;
            const D3 out{detmath::cos_turns(az), detmath::sin_turns(az), 0}, side{-out.y, out.x, 0};
            const int mr = std::max(2, static_cast<int>(std::ceil(D / step_))), mz = std::max(2, static_cast<int>(std::ceil(H / step_)));
            for (int a = 0; a <= mr; ++a) {
                const double rho = static_cast<double>(a) / mr;
                const double top = H * detmath::pow(std::max(0.0, 1.0 - rho), 1.4);
                for (int b = 0; b <= mz; ++b) {
                    const double z = top * b / mz;
                    for (const double sg : {-1.0, 1.0}) {
                        const D3 p = add(add(add(base, out, f.r * 0.8 + D * rho), side, sg * 0.5 * tau), D3{0, 0, 1}, z);
                        put(owner, at(p), side.x * sg, side.y * sg, 0, (D * rho) * T, z * T, sg > 0 ? 0 : 1, 0);
                    }
                }
                // its edge: out and up
                const double slope = H * 1.4 / std::max(1e-6, D) * detmath::pow(std::max(1e-6, 1.0 - rho), 0.4);
                const D3 nn = unit(add(out, D3{0, 0, 1}, 1.0 / std::max(0.05, slope)));
                for (int w = -1; w <= 1; ++w) {
                    const D3 p = add(add(add(base, out, f.r * 0.8 + D * rho), side, 0.5 * tau * w), D3{0, 0, 1}, top);
                    put(owner, at(p), nn.x, nn.y, nn.z, (D * rho) * T, top * T, 2, 0);
                }
            }
        }
        return;
    }
    // a bulb (a ball sunk a little in the ground) or a mound (a low dome)
    const bool bulb = kind == FootKind::bulb;
    const double W = f.size, h = bulb ? 0.8 * W : 0.3 * W;
    const int steps = std::clamp(static_cast<int>(std::ceil(h * T * 1.5)) + 4, 8, 300);
    std::vector<LimbNode> path;
    for (int k = 0; k <= steps; ++k) {
        const double z = static_cast<double>(k) / steps;
        double rr;
        if (bulb) {
            const double u = (z - 0.4) / 0.6;
            rr = 0.5 * W * std::sqrt(std::max(0.0, 1.0 - u * u));
        } else rr = 0.5 * W * std::sqrt(std::max(0.0, 1.0 - z * z));
        path.push_back(LimbNode{at(add(base, D3{0, 0, 1}, h * z)), rr});
    }
    sweep(owner, path, 0, 0, 0, 0, 0, 0, StemTop::point, 0, 1.0);
}

// ------------------------------------------------------------- shading --

void shade_solids(const Scale& S, Sprite& s, Layer& L, const std::vector<SolidHit>& hits, const std::vector<SolidItem>& items, const Style& style, bool dusk, double a) {
    if (items.empty()) return;
    (void)style;
    const int W = L.w, H = L.h;
    // the way to the viewer: from the south and above (from the side, from the south)
    const double vn = std::sqrt(1.0 + a * a);
    const double vy = 1.0 / vn, vz = a / vn;
    // the layouts of marks and of streaks, item by item, made when they are first wanted
    std::vector<Grid> marks(items.size()), streak(items.size());
    std::vector<uint8_t> made(items.size(), 0);
    const auto layouts = [&](std::size_t q) {
        if (made[q]) return;
        made[q] = 1;
        const SolidItem& it = items[q];
        const int w = std::max(4, static_cast<int>(std::ceil(it.around)) + 2), h = std::max(4, static_cast<int>(std::ceil(it.length)) + 4);
        FeatureRng r(it.seed, salt("flora solid"));
        if (it.mark.kind != MarkKind::none && it.mark.kind != MarkKind::thorns) marks[q] = mark_layout(it.mark, w, h, S, r.fork(1));
        if (it.streaks) {
            StreakParams sp;
            sp.start = 0.30;
            sp.keep = 0.86;
            sp.wander = 0.10;
            sp.split = 0.03;
            sp.birth = 0.03;
            streak[q] = streaks(w + 6, h + 8, sp, r.fork(2), false);
        }
    };
    const auto read = [](const Grid& g, double u, double v) {
        if (g.w == 0 || g.h == 0) return false;
        int x = static_cast<int>(std::floor(u)) % g.w;
        if (x < 0) x += g.w;
        const int y = std::clamp(static_cast<int>(std::floor(v)), 0, g.h - 1);
        return g.get(x, y) != 0;
    };
    std::vector<uint8_t> band_of(static_cast<std::size_t>(W) * H, 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const std::size_t i = L.idx(x, y);
            const SolidHit& h = hits[i];
            if (h.owner < 0) continue;
            const std::size_t q = static_cast<std::size_t>(h.owner);
            const SolidItem& it = items[q];
            layouts(q);
            const PlantRole role = h.inner && it.inside_set ? it.inside : it.role;
            int band;
            if (role == PlantRole::glow) {
                // lit from inside: brightest where it faces the viewer, banded toward its rim; brighter at dusk
                const double c = h.inner ? 0.75 : h.ny * vy + h.nz * vz;
                band = c >= 0.92 ? 7 : (c >= 0.7 ? 6 : (c >= 0.4 ? 5 : 4));
                if (dusk) band = std::min(8, band + 1 + (band <= 5 ? 1 : 0));
            } else if (h.inner) {
                band = h.inner == 2 ? 1 : 2;  // the inside of a hollow, its floor darkest
            } else {
                building_detail::V3 n{h.nx, h.ny, h.nz};
                if (role == PlantRole::crystal && !it.faceted) {
                    // hard facets: the normal turned to the nearest of six ways round and three heights
                    const double az = detmath::atan2_turns(n.y, n.x), up = std::clamp(n.z, -1.0, 1.0);
                    const double qa = (std::floor(az * 6 + 0.5)) / 6, qz = up > 0.55 ? 0.8 : (up > -0.2 ? 0.25 : -0.5);
                    const double rr = std::sqrt(std::max(0.0, 1.0 - qz * qz));
                    n = building_detail::V3{rr * detmath::cos_turns(qa), rr * detmath::sin_turns(qa), qz};
                }
                band = building_detail::light_band(n);
            }
            band_of[i] = static_cast<uint8_t>(band);
            Ink ink = role_ink(role, band, kBody);
            if (!h.inner) {
                // the streaks of the bark, along it
                if (it.streaks && band > 2 && read(streak[q], h.u + 1, h.v)) ink.tone = static_cast<uint8_t>(std::max(1, ink.tone - 1));
                // its joints: rings across it at even steps, no closer than three pixels
                if (it.rings > 0 && it.length > 0) {
                    const double step = it.length / (it.rings + 1);
                    const int stride = std::max(1, static_cast<int>(std::ceil(3.0 / std::max(0.01, step))));
                    const double k = h.v / step;
                    const int nearest = static_cast<int>(std::floor(k + 0.5));
                    if (nearest >= 1 && nearest <= it.rings && nearest % stride == 0 && std::abs(h.v - nearest * step) < 0.6) ink.tone = static_cast<uint8_t>(std::max(1, ink.tone - 2));
                }
                // a mark: in its own colour, at the tone of the light there (two darker in a colour of the same ramp)
                if (read(marks[q], h.u, h.v)) {
                    Ink m = role_ink(it.mark.role, band, kBody);
                    if (m.ramp == ink.ramp) m.tone = static_cast<uint8_t>(std::max(1, m.tone - 2));
                    ink = m;
                    L.marked.at(x, y) = 1;
                }
            }
            s.put(x, y, ink);
        }
    // the outlines: a tone darker where what is next to it on the right or below is not of it (but what glows); a
    // crystal's edges toward the light, a highlight
    std::vector<Ink> out(static_cast<std::size_t>(W) * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) out[L.idx(x, y)] = s.get(x, y);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const std::size_t i = L.idx(x, y);
            const SolidHit& h = hits[i];
            if (h.owner < 0) continue;
            const SolidItem& it = items[static_cast<std::size_t>(h.owner)];
            const PlantRole role = h.inner && it.inside_set ? it.inside : it.role;
            if (role == PlantRole::glow) continue;
            const auto other = [&](int dx, int dy) {
                if (!L.inside(x + dx, y + dy)) return true;
                const SolidHit& o = hits[L.idx(x + dx, y + dy)];
                return o.owner != h.owner;
            };
            const auto other_face = [&](int dx, int dy) {
                if (!L.inside(x + dx, y + dy)) return true;
                const SolidHit& o = hits[L.idx(x + dx, y + dy)];
                return o.owner != h.owner || o.face != h.face || o.inner != h.inner;
            };
            Ink ink = out[i];
            if (role == PlantRole::crystal && !h.inner && band_of[i] >= 5 && (other_face(-1, 0) || other_face(0, -1)) && !other(1, 0) && !other(0, 1)) {
                ink = role_ink(role, 8, kCrisp);
            } else if (other(1, 0) || other(0, 1)) {
                ink.tone = static_cast<uint8_t>(std::max(1, ink.tone - 1));
            }
            s.put(x, y, ink);
        }
}

}  // namespace spritegen::tiles::detail
