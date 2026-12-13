// Tile generator: solids in the one projection (see solids.hpp).
//
// Every shape is the meeting of a few conditions on a point: on one side of a
// plane, inside a cylinder without ends, under a radius that changes with the
// height. Along a ray each condition holds on a stretch, and the shape is
// where they all hold. The ray of a pixel comes from the viewer, so what the
// pixel shows is the end of that stretch nearest to the viewer, and the
// condition that ends it there says which face it is. A ray toward the light
// that meets a shape is in its shadow.
#include "solids.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "spritegen/detmath.hpp"

namespace spritegen::tiles::building_detail {

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();

double dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 along(const V3& o, const V3& d, double t) { return V3{o.x + d.x * t, o.y + d.y * t, o.z + d.z * t}; }
V3 unit(const V3& v) {
    const double l = std::sqrt(dot(v, v));
    return l > 0 ? V3{v.x / l, v.y / l, v.z / l} : V3{0, 0, 1};
}

// The way to the light: a step of it rises a pixel. And the ray of a pixel,
// from the point (x, y, 0) of the screen toward the viewer: as t grows, the
// point comes nearer, and y - z stays the row of the pixel.
const V3 kToLight{-kShadowEast, -kShadowSouth, 1.0};
const V3 kView{0, 1, 1};
const V3& light() {
    static const V3 l = unit(kToLight);
    return l;
}

// How many pixels of arc a turn of a radius r has.
double arc(double turns, double r) { return turns * detmath::kTau * r; }

}  // namespace

int light_band(const V3& n) {
    const double b = dot(n, light());
    return b >= 0.75 ? 7 : b >= 0.15 ? 6 : b >= -0.1 ? 5 : b >= -0.3 ? 4 : b >= -0.6 ? 3 : 2;
}

double sheen(const V3& n) {
    // half way between the way to the light and the way to the viewer, across the ground
    static const V3 half = [] {
        const V3 l = light(), v = unit(kView);
        return V3{l.x + v.x, l.y + v.y, 0};
    }();
    const double across = std::sqrt(n.x * n.x + n.y * n.y);
    if (across < 1e-9) return 0;
    return (n.x * half.x + n.y * half.y) / (across * std::sqrt(half.x * half.x + half.y * half.y));
}

// ============================================================== spans ==

struct Solids::Span {
    double t0 = -kInf, t1 = kInf;
    int face = -1;  // the condition that ends the stretch at t1
    void at_most(double t, int f) {
        if (t < t1) t1 = t, face = f;
    }
    void at_least(double t) {
        if (t > t0) t0 = t;
    }
    void none() { t0 = kInf, t1 = -kInf; }
    bool empty() const { return !(t0 <= t1); }
};

namespace {

// n . P <= c along the ray o + t d.
template <class Span>
void half(Span& s, const V3& n, double c, const V3& o, const V3& d, int face) {
    const double nd = dot(n, d), rest = c - dot(n, o);
    if (nd > 0) s.at_most(rest / nd, face);
    else if (nd < 0) s.at_least(rest / nd);
    else if (rest < 0) s.none();
}

// a t^2 + b t + c <= 0, a > 0: between the roots.
template <class Span>
void quadratic(Span& s, double a, double b, double c, int face) {
    if (a <= 0) {
        if (b > 0) s.at_most(-c / b, face);
        else if (b < 0) s.at_least(-c / b);
        else if (c > 0) s.none();
        return;
    }
    const double disc = b * b - 4 * a * c;
    if (disc < 0) {
        s.none();
        return;
    }
    const double root = std::sqrt(disc);
    s.at_least((-b - root) / (2 * a));
    s.at_most((-b + root) / (2 * a), face);
}

// Inside a circle of radius r round (cx, cy) in the plane of two of the coordinates, along the ray.
template <class Span>
void in_circle(Span& s, double o1, double d1, double c1, double o2, double d2, double c2, double r, int face) {
    const double e1 = o1 - c1, e2 = o2 - c2;
    quadratic(s, d1 * d1 + d2 * d2, 2 * (e1 * d1 + e2 * d2), e1 * e1 + e2 * e2 - r * r, face);
}

// The faces of the conditions.
enum : int { kTopFace = 0, kSouthFace = 1, kSideFace = 2, kEndA = 3, kEndB = 4, kFloorFace = -2, kOtherFace = -3 };

V3 minus(const V3& a, const V3& b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 scaled(const V3& a, double k) { return V3{a.x * k, a.y * k, a.z * k}; }
V3 cross(const V3& a, const V3& b) { return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

}  // namespace

bool Solids::span(const Shape& s, const V3& o, const V3& d, Span& sp) const {
    switch (s.type) {
        case Shape::box:
            half(sp, V3{0, 0, 1}, s.b.z, o, d, kTopFace);
            half(sp, V3{0, 1, 0}, s.b.y, o, d, kSouthFace);
            half(sp, V3{1, 0, 0}, s.b.x, o, d, kOtherFace);
            half(sp, V3{-1, 0, 0}, -s.a.x, o, d, kOtherFace);
            half(sp, V3{0, -1, 0}, -s.a.y, o, d, kOtherFace);
            half(sp, V3{0, 0, -1}, -s.a.z, o, d, kOtherFace);
            break;
        case Shape::cylinder:
            half(sp, V3{0, 0, 1}, s.a.z + s.h, o, d, kTopFace);
            half(sp, V3{0, 0, -1}, -s.a.z, o, d, kOtherFace);
            in_circle(sp, o.x, d.x, s.a.x, o.y, d.y, s.a.y, s.r, kSideFace);
            break;
        case Shape::lying_x:
            half(sp, V3{1, 0, 0}, s.b.x, o, d, kOtherFace);
            half(sp, V3{-1, 0, 0}, -s.a.x, o, d, kOtherFace);
            in_circle(sp, o.y, d.y, s.a.y, o.z, d.z, s.a.z, s.r, kSideFace);
            break;
        case Shape::lying_y:
            half(sp, V3{0, 1, 0}, s.b.y, o, d, kSouthFace);
            half(sp, V3{0, -1, 0}, -s.a.y, o, d, kOtherFace);
            in_circle(sp, o.x, d.x, s.a.x, o.z, d.z, s.a.z, s.r, kSideFace);
            break;
        case Shape::pyramid: {
            // the slopes: (x - cx) / hw + (z - z0) / h <= 1 and so on; faces 10 + slope
            const double hw = s.r, hd = s.b.x, h = s.h, cx = s.a.x, cy = s.a.y, z0 = s.a.z;
            half(sp, V3{0, 1 / hd, 1 / h}, 1 + cy / hd + z0 / h, o, d, 10);
            half(sp, V3{1 / hw, 0, 1 / h}, 1 + cx / hw + z0 / h, o, d, 11);
            half(sp, V3{-1 / hw, 0, 1 / h}, 1 - cx / hw + z0 / h, o, d, 12);
            half(sp, V3{0, -1 / hd, 1 / h}, 1 - cy / hd + z0 / h, o, d, 13);
            half(sp, V3{0, 0, -1}, -z0, o, d, kOtherFace);
            break;
        }
        case Shape::wedge: {
            // a box whose top is the plane through its south edge at hi.z and its north edge at its back
            const double k = (s.h - s.b.z) / std::max(1e-9, s.b.y - s.a.y);
            half(sp, V3{0, k, 1}, s.b.z + k * s.b.y, o, d, kTopFace);
            half(sp, V3{0, 1, 0}, s.b.y, o, d, kSouthFace);
            half(sp, V3{1, 0, 0}, s.b.x, o, d, kOtherFace);
            half(sp, V3{-1, 0, 0}, -s.a.x, o, d, kOtherFace);
            half(sp, V3{0, -1, 0}, -s.a.y, o, d, kOtherFace);
            half(sp, V3{0, 0, -1}, -s.a.z, o, d, kOtherFace);
            break;
        }
        case Shape::rod: {
            // within r of its axis (the parts of the ray and of the way to it across the axis), between its ends
            const V3& ax = s.axis;
            const V3 w = minus(o, s.a);
            const V3 wp = minus(w, scaled(ax, dot(w, ax))), dp = minus(d, scaled(ax, dot(d, ax)));
            quadratic(sp, dot(dp, dp), 2 * dot(wp, dp), dot(wp, wp) - s.r * s.r, kSideFace);
            half(sp, ax, dot(s.a, ax) + s.h, o, d, kEndB);
            half(sp, scaled(ax, -1), -dot(s.a, ax), o, d, kEndA);
            break;
        }
        default:
            return false;
    }
    half(sp, V3{0, s.floor_slope, -1}, s.floor_slope * s.floor_y0 - s.floor_z0, o, d, kFloorFace);
    return !sp.empty();
}

// ============================================================ shapes ==

Solids::Solids(Pic& p) : p_(p), depth_(p.c.px.size(), lowest()), owner_(p.c.px.size(), -1), facing_(p.c.px.size(), 0) {}

void Solids::open(int shape, std::function<bool(const V3&)> where) {
    if (shape >= 0 && shape < count()) shapes_[static_cast<std::size_t>(shape)].open = std::move(where);
}

void Solids::floor(double y0, double z0, double slope) {
    floor_y0_ = y0;
    floor_z0_ = z0;
    floor_slope_ = slope;
}

int Solids::add(Shape s, const Skin& skin) {
    s.floor_y0 = floor_y0_;
    s.floor_z0 = floor_z0_;
    s.floor_slope = floor_slope_;
    shapes_.push_back(std::move(s));
    const int id = static_cast<int>(shapes_.size()) - 1;
    draw(id, skin);
    return id;
}

int Solids::box(V3 lo, V3 hi, const Skin& skin) {
    Shape s;
    s.type = Shape::box;
    s.a = lo;
    s.b = hi;
    s.lo = lo;
    s.hi = hi;
    return add(std::move(s), skin);
}

int Solids::cylinder(V3 foot, double r, double h, const Skin& skin, double hole) {
    Shape s;
    s.type = Shape::cylinder;
    s.a = foot;
    s.r = r;
    s.h = h;
    s.hole = hole;
    s.lo = V3{foot.x - r, foot.y - r, foot.z};
    s.hi = V3{foot.x + r, foot.y + r, foot.z + h};
    return add(std::move(s), skin);
}

int Solids::lying(V3 a, V3 b, double r, const Skin& skin) {
    Shape s;
    s.type = a.y == b.y ? Shape::lying_x : Shape::lying_y;
    if (s.type == Shape::lying_x && b.x < a.x) std::swap(a, b);
    if (s.type == Shape::lying_y && b.y < a.y) std::swap(a, b);
    s.a = a;
    s.b = b;
    s.r = r;
    s.lo = s.type == Shape::lying_x ? V3{a.x, a.y - r, a.z - r} : V3{a.x - r, a.y, a.z - r};
    s.hi = s.type == Shape::lying_x ? V3{b.x, a.y + r, a.z + r} : V3{a.x + r, b.y, a.z + r};
    return add(std::move(s), skin);
}

int Solids::rod(V3 a, V3 b, double r, const Skin& skin) {
    Shape s;
    s.type = Shape::rod;
    s.a = a;
    s.b = b;
    s.r = r;
    const V3 ab = minus(b, a);
    s.h = std::sqrt(dot(ab, ab));
    s.axis = s.h > 1e-9 ? scaled(ab, 1 / s.h) : V3{0, 0, 1};
    // u is measured round the rod from the side that faces up most (or, for an upright rod, the south)
    const V3 up = std::fabs(s.axis.z) > 0.999 ? V3{0, 1, 0} : V3{0, 0, 1};
    s.across = unit(minus(up, scaled(s.axis, dot(up, s.axis))));
    s.lo = V3{std::min(a.x, b.x) - r, std::min(a.y, b.y) - r, std::min(a.z, b.z) - r};
    s.hi = V3{std::max(a.x, b.x) + r, std::max(a.y, b.y) + r, std::max(a.z, b.z) + r};
    return add(std::move(s), skin);
}

int Solids::revolve(V3 foot, double h, const Profile& radius, const Skin& skin) {
    Shape s;
    s.type = Shape::revolve;
    s.a = foot;
    s.h = h;
    s.profile = radius;
    double widest = 0;
    for (int k = 0; k <= 64; ++k) widest = std::max(widest, radius(h * k / 64.0));
    s.r = widest + 0.5;
    s.lo = V3{foot.x - s.r, foot.y - s.r, foot.z};
    s.hi = V3{foot.x + s.r, foot.y + s.r, foot.z + h};
    return add(std::move(s), skin);
}

int Solids::cone(V3 foot, double r, double h, const Skin& skin) {
    return revolve(foot, h, [r, h](double s) { return r * (1 - s / h); }, skin);
}

int Solids::dome(V3 foot, double r, double h, const Skin& skin) {
    const double R = (r * r + h * h) / (2 * h);  // the radius of its sphere
    return revolve(foot, h, [R, h](double s) {
        const double d = R - h + s;
        return std::sqrt(std::max(0.0, R * R - d * d));
    }, skin);
}

int Solids::pyramid(V3 foot, double half_w, double half_d, double h, const Skin& skin) {
    Shape s;
    s.type = Shape::pyramid;
    s.a = foot;
    s.r = half_w;
    s.b.x = half_d;
    s.h = h;
    s.lo = V3{foot.x - half_w, foot.y - half_d, foot.z};
    s.hi = V3{foot.x + half_w, foot.y + half_d, foot.z + h};
    return add(std::move(s), skin);
}

int Solids::wedge(V3 lo, V3 hi, double back, const Skin& skin) {
    Shape s;
    s.type = Shape::wedge;
    s.a = lo;
    s.b = hi;
    s.h = back;
    s.lo = lo;
    s.hi = V3{hi.x, hi.y, std::max(hi.z, back)};
    return add(std::move(s), skin);
}

int Solids::disc(V3 centre, double r, const Skin& skin, double hole) {
    Shape s;
    s.type = Shape::disc;
    s.a = centre;
    s.r = r;
    s.hole = hole;
    s.lo = V3{centre.x - r, centre.y - r, centre.z};
    s.hi = V3{centre.x + r, centre.y + r, centre.z};
    return add(std::move(s), skin);
}

// ============================================================ drawing ==

namespace {

// Is the point inside a solid of revolution (and above its floor)?
bool in_revolve(const V3& q, const V3& foot, double h, const Profile& radius, double fy0, double fz0, double fs) {
    const double s = q.z - foot.z;
    if (s < 0 || s > h || q.z < fz0 + fs * (q.y - fy0)) return false;
    const double r = radius(s), dx = q.x - foot.x, dy = q.y - foot.y;
    return dx * dx + dy * dy <= r * r;
}

}  // namespace

void Solids::draw(int id, const Skin& skin) {
    const Shape& s = shapes_[static_cast<std::size_t>(id)];
    const int x0 = static_cast<int>(std::floor(s.lo.x)) - 1, x1 = static_cast<int>(std::ceil(s.hi.x)) + 1;
    const int y0 = static_cast<int>(std::floor(s.lo.y - s.hi.z)) - 1, y1 = static_cast<int>(std::ceil(s.hi.y - s.lo.z)) + 1;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            if (!p_.in(x, y)) continue;
            const V3 o{x + 0.5, y + 0.5, 0};
            Surf f;
            double t = 0;
            bool seen = false;
            if (s.type == Shape::revolve) {
                // from the top down, in steps of a quarter of a pixel, to the first point inside; then halved to the surface
                const double dx = o.x - s.a.x;
                if (std::fabs(dx) > s.r) continue;
                double hi = std::min(s.a.z + s.h, s.a.y + s.r - o.y), lo = std::max(s.a.z, s.a.y - s.r - o.y);
                if (1 - s.floor_slope > 0) lo = std::max(lo, (s.floor_z0 + s.floor_slope * (o.y - s.floor_y0)) / (1 - s.floor_slope));
                if (hi < lo) continue;
                const auto inside = [&](double tt) { return in_revolve(along(o, kView, tt), s.a, s.h, s.profile, s.floor_y0, s.floor_z0, s.floor_slope); };
                if (inside(hi)) {
                    t = hi;
                    seen = true;
                    f.face = hi == s.a.z + s.h ? Face::top : Face::side;
                } else {
                    for (double tt = hi - 0.25; tt >= lo - 1e-9 && !seen; tt -= 0.25) {
                        if (!inside(tt)) continue;
                        double in = tt, out = tt + 0.25;
                        for (int k = 0; k < 18; ++k) {
                            const double m = 0.5 * (in + out);
                            (inside(m) ? in : out) = m;
                        }
                        t = in;
                        seen = true;
                        f.face = Face::side;
                    }
                }
                if (!seen) continue;
                f.p = along(o, kView, t);
                const double ex = f.p.x - s.a.x, ey = f.p.y - s.a.y, h = f.p.z - s.a.z;
                if (f.face == Face::top) {
                    f.n = V3{0, 0, 1};
                    f.u = ex;
                    f.v = ey;
                } else {
                    const double r = std::max(1e-6, std::sqrt(ex * ex + ey * ey));
                    const double e = 0.25, below = std::max(0.0, h - e), above = std::min(s.h, h + e);
                    const double slope = above > below ? (s.profile(above) - s.profile(below)) / (above - below) : 0;
                    f.n = unit(V3{ex / r, ey / r, -slope});
                    f.u = arc(detmath::atan2_turns(ex, ey), r);
                    f.v = h;
                }
            } else if (s.type == Shape::disc) {
                t = s.a.z;
                f.p = along(o, kView, t);
                const double ex = f.p.x - s.a.x, ey = f.p.y - s.a.y, d2 = ex * ex + ey * ey;
                if (d2 > s.r * s.r || d2 < s.hole * s.hole) continue;
                seen = true;
                f.face = Face::top;
                f.n = V3{0, 0, 1};
                f.u = ex;
                f.v = ey;
            } else {
                Span sp;
                if (!span(s, o, kView, sp)) continue;
                t = sp.t1;
                f.p = along(o, kView, t);
                seen = true;
                switch (s.type) {
                    case Shape::box:
                    case Shape::wedge:
                        if (sp.face == kTopFace) {
                            f.face = Face::top;
                            f.n = s.type == Shape::box ? V3{0, 0, 1} : unit(V3{0, (s.h - s.b.z) / std::max(1e-9, s.b.y - s.a.y), 1});
                            f.u = f.p.x - s.a.x;
                            f.v = f.p.y - s.a.y;
                        } else {
                            f.face = Face::south;
                            f.n = V3{0, 1, 0};
                            f.u = f.p.x - s.a.x;
                            f.v = f.p.z - s.a.z;
                        }
                        break;
                    case Shape::cylinder: {
                        const double ex = f.p.x - s.a.x, ey = f.p.y - s.a.y;
                        if (sp.face == kTopFace && s.hole > 0 && ex * ex + ey * ey < s.hole * s.hole) {
                            // through the mouth: down to the inside of the far wall
                            Span in;
                            in_circle(in, o.x, kView.x, s.a.x, o.y, kView.y, s.a.y, s.hole, kSideFace);
                            if (in.empty()) {
                                seen = false;
                                break;
                            }
                            // (the hole goes on below the shape, as a flue goes on down a stack, to the floor)
                            t = in.t0;
                            if (1 - s.floor_slope > 0) t = std::max(t, (s.floor_z0 + s.floor_slope * (o.y - s.floor_y0)) / (1 - s.floor_slope));
                            f.p = along(o, kView, t);
                            const double ix = f.p.x - s.a.x, iy = f.p.y - s.a.y, r = std::max(1e-6, std::sqrt(ix * ix + iy * iy));
                            f.face = Face::inside;
                            f.n = V3{-ix / r, -iy / r, 0};
                            f.u = arc(detmath::atan2_turns(ix, -iy), s.hole);
                            f.v = s.a.z + s.h - f.p.z;
                        } else if (sp.face == kTopFace) {
                            f.face = Face::top;
                            f.n = V3{0, 0, 1};
                            f.u = ex;
                            f.v = ey;
                        } else {
                            const double r = std::max(1e-6, std::sqrt(ex * ex + ey * ey));
                            f.face = Face::side;
                            f.n = V3{ex / r, ey / r, 0};
                            f.u = arc(detmath::atan2_turns(ex, ey), s.r);
                            f.v = f.p.z - s.a.z;
                        }
                        break;
                    }
                    case Shape::lying_x: {
                        const double ey = f.p.y - s.a.y, ez = f.p.z - s.a.z;
                        f.face = Face::side;
                        f.n = unit(V3{0, ey, ez});
                        f.u = f.p.x - s.a.x;
                        f.v = arc(detmath::atan2_turns(ey, ez), s.r);
                        break;
                    }
                    case Shape::lying_y: {
                        const double ex = f.p.x - s.a.x, ez = f.p.z - s.a.z;
                        if (sp.face == kSouthFace) {
                            f.face = Face::south;
                            f.n = V3{0, 1, 0};
                            f.u = ex;
                            f.v = ez;
                        } else {
                            f.face = Face::side;
                            f.n = unit(V3{ex, 0, ez});
                            f.u = arc(detmath::atan2_turns(ex, ez), s.r);
                            f.v = s.b.y - f.p.y;
                        }
                        break;
                    }
                    case Shape::pyramid: {
                        const double hw = s.r, hd = s.b.x, h = s.h;
                        const int k = std::clamp(sp.face - 10, 0, 3);
                        f.face = Face::side;
                        f.slope = k;
                        f.n = k == 0 ? unit(V3{0, 1 / hd, 1 / h}) : k == 1 ? unit(V3{1 / hw, 0, 1 / h}) : k == 2 ? unit(V3{-1 / hw, 0, 1 / h}) : unit(V3{0, -1 / hd, 1 / h});
                        f.u = f.p.x - s.a.x;
                        f.v = f.p.z - s.a.z;
                        break;
                    }
                    case Shape::rod: {
                        const V3 w = minus(f.p, s.a);
                        const double along_axis = dot(w, s.axis);
                        const V3 out = minus(w, scaled(s.axis, along_axis));
                        if (sp.face == kEndA || sp.face == kEndB) {
                            f.face = Face::south;
                            f.n = sp.face == kEndB ? s.axis : scaled(s.axis, -1);
                            f.u = out.x;
                            f.v = out.z;
                        } else {
                            const V3 other = cross(s.axis, s.across);
                            f.face = Face::side;
                            f.n = unit(out);
                            f.u = arc(detmath::atan2_turns(dot(out, other), dot(out, s.across)), s.r);
                            f.v = along_axis;
                        }
                        break;
                    }
                    default:
                        break;
                }
                if (!seen) continue;
            }
            const double d = f.p.y + f.p.z;
            const std::size_t i = p_.at(x, y);
            if (!(d > depth_[i])) continue;
            f.band = light_band(f.n);
            const Paint paint = skin(f);
            if (paint.ramp == kAir) continue;
            p_.put(x, y, paint.ramp, paint.tone);
            depth_[i] = d;
            owner_[i] = id;
            facing_[i] = dot(f.n, light()) > 0.05 ? 1 : 0;
        }
}

double Solids::depth(int x, int y) const { return p_.in(x, y) ? depth_[p_.at(x, y)] : lowest(); }

int Solids::owner(int x, int y) const { return p_.in(x, y) ? owner_[p_.at(x, y)] : -1; }

V3 Solids::point(int x, int y) const {
    const double d = depth(x, y), row = y + 0.5;
    return V3{x + 0.5, 0.5 * (d + row), 0.5 * (d - row)};
}

// ============================================================ the light ==

namespace {

// Does the ray o + t d (t > tmin) pass through the box lo, hi (a little larger)?
bool through_box(const V3& lo, const V3& hi, const V3& o, const V3& d, double tmin, double& t0, double& t1) {
    t0 = tmin;
    t1 = kInf;
    const double a[3] = {o.x, o.y, o.z}, v[3] = {d.x, d.y, d.z}, l[3] = {lo.x - 0.5, lo.y - 0.5, lo.z - 0.5}, h[3] = {hi.x + 0.5, hi.y + 0.5, hi.z + 0.5};
    for (int k = 0; k < 3; ++k) {
        if (v[k] == 0) {
            if (a[k] < l[k] || a[k] > h[k]) return false;
            continue;
        }
        double p = (l[k] - a[k]) / v[k], q = (h[k] - a[k]) / v[k];
        if (p > q) std::swap(p, q);
        t0 = std::max(t0, p);
        t1 = std::min(t1, q);
    }
    return t0 <= t1;
}

}  // namespace

bool Solids::lit(const V3& q, int except) const {
    for (std::size_t k = 0; k < shapes_.size(); ++k) {
        if (static_cast<int>(k) == except) continue;
        const Shape& s = shapes_[k];
        double b0 = 0, b1 = 0;
        if (!through_box(s.lo, s.hi, q, kToLight, 1e-6, b0, b1)) continue;
        if (s.type == Shape::revolve) {
            for (double t = b0; t <= b1; t += 0.25)
                if (in_revolve(along(q, kToLight, t), s.a, s.h, s.profile, s.floor_y0, s.floor_z0, s.floor_slope)) return false;
            continue;
        }
        if (s.type == Shape::disc) {
            const double t = (s.a.z - q.z) / kToLight.z;
            if (t <= 1e-6) continue;
            const V3 at = along(q, kToLight, t);
            const double ex = at.x - s.a.x, ey = at.y - s.a.y, d2 = ex * ex + ey * ey;
            if (d2 <= s.r * s.r && d2 >= s.hole * s.hole) return false;
            continue;
        }
        Span sp;
        if (span(s, q, kToLight, sp) && sp.t1 > 1e-6) {
            if (s.open && s.open(along(q, kToLight, 0.5 * (std::max(sp.t0, 1e-6) + sp.t1)))) continue;
            return false;
        }
    }
    return true;
}

void Solids::shade(int first, int last) {
    const int W = p_.c.w, H = p_.c.h, M = p_.M;
    std::vector<uint8_t> core(depth_.size(), 0);
    for (int y = -M; y < H - M; ++y)
        for (int x = -M; x < W - M; ++x) {
            const std::size_t i = p_.at(x, y);
            const int who = owner_[i];
            if (who < first || who >= last || !facing_[i]) continue;
            if (!lit(point(x, y), who)) core[i] = 1;
        }
    for (int y = -M; y < H - M; ++y)
        for (int x = -M; x < W - M; ++x) {
            const std::size_t i = p_.at(x, y);
            const int who = owner_[i];
            if (who < first || who >= last) continue;
            if (core[i]) {
                p_.shade(x, y, -2);
                continue;
            }
            // the fringe: along the far side of the shade, away from the light
            if ((p_.in(x - 1, y) && core[p_.at(x - 1, y)]) || (p_.in(x, y - 1) && core[p_.at(x, y - 1)])) p_.shade(x, y, -1);
        }
}

void Solids::outline(int first, int last) {
    const int W = p_.c.w, H = p_.c.h, M = p_.M;
    std::vector<std::pair<std::size_t, uint8_t>> tones;
    for (int y = -M; y < H - M; ++y)
        for (int x = -M; x < W - M; ++x) {
            const std::size_t i = p_.at(x, y);
            const int who = owner_[i];
            if (who < first || who >= last) continue;
            const auto air = [&](int dx, int dy) { return !p_.solid(x + dx, y + dy); };
            const bool far = air(1, 0) || air(0, 1), near = air(-1, 0) || air(0, -1);
            if (!far && !near) continue;
            const int tone = p_.c.px[i].tone;
            tones.push_back({i, static_cast<uint8_t>(std::clamp(far ? std::min(tone - 2, 2) : tone - 1, 0, kTones - 1))});
        }
    for (const auto& [i, tone] : tones) p_.c.px[i].tone = tone;
}

void Solids::shadow(int first, int last, uint8_t core_ink, uint8_t fringe_ink) {
    if (first >= last) return;
    // the box the shadow may fall in: under the shapes and beyond them, away from the light
    double x0 = kInf, y0 = kInf, x1 = -kInf, y1 = -kInf;
    for (int k = first; k < last; ++k) {
        const Shape& s = shapes_[static_cast<std::size_t>(k)];
        x0 = std::min(x0, s.lo.x);
        y0 = std::min(y0, s.lo.y);
        x1 = std::max(x1, s.hi.x + kShadowEast * std::max(0.0, s.hi.z));
        y1 = std::max(y1, s.hi.y + kShadowSouth * std::max(0.0, s.hi.z));
    }
    const int M = p_.M;
    const int gx0 = std::max(-M, static_cast<int>(std::floor(x0)) - 1), gx1 = std::min(p_.c.w - M - 1, static_cast<int>(std::ceil(x1)) + 1);
    const int gy0 = std::max(-M, static_cast<int>(std::floor(y0)) - 1), gy1 = std::min(p_.c.h - M - 1, static_cast<int>(std::ceil(y1)) + 1);
    if (gx0 > gx1 || gy0 > gy1) return;
    const int w = gx1 - gx0 + 1, h = gy1 - gy0 + 1;
    std::vector<uint8_t> core(static_cast<std::size_t>(w) * h, 0);
    const auto in_core = [&](int x, int y) { return x >= gx0 && x <= gx1 && y >= gy0 && y <= gy1 && core[static_cast<std::size_t>(y - gy0) * w + (x - gx0)]; };
    for (int y = gy0; y <= gy1; ++y)
        for (int x = gx0; x <= gx1; ++x) {
            const V3 g{x + 0.5, y + 0.5, 0};
            for (int k = first; k < last; ++k) {
                const Shape& s = shapes_[static_cast<std::size_t>(k)];
                double b0 = 0, b1 = 0;
                if (!through_box(s.lo, s.hi, g, kToLight, 1e-6, b0, b1)) continue;
                bool hit = false;
                if (s.type == Shape::revolve) {
                    for (double t = b0; t <= b1 && !hit; t += 0.25) hit = in_revolve(along(g, kToLight, t), s.a, s.h, s.profile, s.floor_y0, s.floor_z0, s.floor_slope);
                } else if (s.type == Shape::disc) {
                    const double t = s.a.z / kToLight.z;
                    const V3 at = along(g, kToLight, t);
                    const double ex = at.x - s.a.x, ey = at.y - s.a.y, d2 = ex * ex + ey * ey;
                    hit = t > 1e-6 && d2 <= s.r * s.r && d2 >= s.hole * s.hole;
                } else {
                    Span sp;
                    hit = span(s, g, kToLight, sp) && sp.t1 > 1e-6 && !(s.open && s.open(along(g, kToLight, 0.5 * (std::max(sp.t0, 1e-6) + sp.t1))));
                }
                if (hit) {
                    core[static_cast<std::size_t>(y - gy0) * w + (x - gx0)] = 1;
                    break;
                }
            }
        }
    for (int y = gy0; y <= gy1 + 1; ++y)
        for (int x = gx0; x <= gx1 + 1; ++x) {
            if (!p_.in(x, y) || p_.solid(x, y)) continue;
            if (in_core(x, y)) p_.put(x, y, core_ink, 4);
            else if ((in_core(x - 1, y) || in_core(x, y - 1)) && p_.get(x, y).ramp != core_ink) p_.put(x, y, fringe_ink, 4);
        }
}

}  // namespace spritegen::tiles::building_detail
