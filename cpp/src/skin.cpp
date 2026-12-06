// Skin of a skeleton creature: signed distance field of the posed flesh,
// shading, and the 1x rasterization of a layer.
#include "spritegen/skin.hpp"

#include <algorithm>
#include <cmath>

#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/raster_util.hpp"
#include "spritegen/rng.hpp"

namespace spritegen {

namespace {

constexpr double kFar = 1e30;

// Distance-only smooth minimum (polynomial, k > 0). Commutative bit for bit.
inline double smin(double a, double b, double k) {
    const double h = std::max(k - std::fabs(a - b), 0.0) / k;
    return std::min(a, b) - 0.25 * k * h * h;
}

// Smooth minimum carrying the attributes (normal blended by the weight,
// material of the nearer operand).
inline void smin_attr(SkinSample& acc, const SkinSample& b, double k) {
    const double h = std::max(k - std::fabs(acc.d - b.d), 0.0) / k;
    const double w = std::clamp(0.5 + 0.5 * (b.d - acc.d) / k, 0.0, 1.0);  // weight of acc
    acc.nx = w * acc.nx + (1 - w) * b.nx;
    acc.ny = w * acc.ny + (1 - w) * b.ny;
    acc.nz = w * acc.nz + (1 - w) * b.nz;
    if (b.d < acc.d) {
        acc.mat = b.mat;
        acc.core = b.core;
        acc.ru = b.ru;
        acc.ry = b.ry;
    }
    acc.d = std::min(acc.d, b.d) - 0.25 * k * h * h;
}

// lower bound of the distance from (u, y) to a box (0 inside)
inline double box_gap(double u, double y, double u0, double y0, double u1, double y1) {
    double g = 0;
    if (u0 - u > g) g = u0 - u;
    if (u - u1 > g) g = u - u1;
    if (y0 - y > g) g = y0 - y;
    if (y - y1 > g) g = y - y1;
    return g;
}

// value noise in [-1, 1] on a periodic 64 x 64 lattice, C1 (smoothstep)
// interpolation
double value_noise(const std::vector<float>& lat, double x, double y) {
    const double fx = std::floor(x), fy = std::floor(y);
    const int64_t ix = static_cast<int64_t>(fx), iy = static_cast<int64_t>(fy);
    double tx = x - fx, ty = y - fy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    const auto at = [&](int64_t i, int64_t j) { return static_cast<double>(lat[((j & 63) << 6) | (i & 63)]); };
    const double a = at(ix, iy), b = at(ix + 1, iy), c = at(ix, iy + 1), d = at(ix + 1, iy + 1);
    const double top = a + (b - a) * tx, bot = c + (d - c) * tx;
    return top + (bot - top) * ty;
}

double grid_at(const std::vector<float>& g, int w, int h, double x, double y) {
    if (g.empty() || !(x == x) || !(y == y)) return 0;
    x = std::clamp(x, 0.0, w - 1.0);
    y = std::clamp(y, 0.0, h - 1.0);
    const int ix = std::min(static_cast<int>(x), w - 2 < 0 ? 0 : w - 2), iy = std::min(static_cast<int>(y), h - 2 < 0 ? 0 : h - 2);
    const double tx = w > 1 ? x - ix : 0, ty = h > 1 ? y - iy : 0;
    const auto at = [&](int xx, int yy) {
        return static_cast<double>(g[static_cast<std::size_t>(std::min(yy, h - 1)) * w + std::min(xx, w - 1)]);
    };
    const double top = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * tx;
    const double bot = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * tx;
    return top + (bot - top) * ty;
}

}  // namespace

void SkinTexture::build_lattice() {
    FeatureRng rng(seed, salt("skin_noise"));
    for (std::vector<float>& lat : lattice) {
        lat.resize(64 * 64);
        for (float& v : lat) v = static_cast<float>(2 * rng.uniform() - 1);
    }
}

double SkinTexture::noise(double u, double y) const {
    if (lattice[0].empty()) return 0;
    const double x = (symmetric ? std::fabs(u) : u) * freq, yy = y * freq;
    return (value_noise(lattice[0], x, yy) + 0.5 * value_noise(lattice[1], 2 * x + 17.25, 2 * yy + 5.125)) / 1.5;
}

bool SkinTexture::detail_bit(double u, double y) const {
    return grid_at(fine, gw, gh, (symmetric ? std::fabs(u) : u) - gu0, y - gy0) > 0.5;
}

bool SkinTexture::spot_bit(double u, double y) const {
    const int cw = gw / 2 + 1, ch = gh / 2 + 1;
    return grid_at(coarse, cw, ch, 0.5 * ((symmetric ? std::fabs(u) : u) - gu0), 0.5 * (y - gy0)) > 0.5;
}

void SkinField::pose(const Rig& rig, const RigPose& p, int layer) {
    prims_.clear();
    groups_.clear();
    interior_.clear();
    lines_.clear();
    tex_ = &rig.tex;
    amp_max_ = 0;
    const bool have_rest = rig.rest.size() == rig.bones.size();
    // groups of this layer, the core first; primitives grouped contiguously
    std::vector<int> order;
    for (std::size_t g = 0; g < rig.groups.size(); ++g)
        if (rig.groups[g].layer == layer && rig.groups[g].core) order.push_back(static_cast<int>(g));
    for (std::size_t g = 0; g < rig.groups.size(); ++g)
        if (rig.groups[g].layer == layer && !rig.groups[g].core) order.push_back(static_cast<int>(g));
    for (int g : order) {
        Group grp;
        grp.first = static_cast<int>(prims_.size());
        grp.core = rig.groups[g].core;
        grp.k = rig.groups[g].k;
        grp.k_blend = rig.groups[g].k_blend;
        for (const Flesh& f : rig.flesh) {
            if (f.group != g) continue;
            const BoneXf& b = p.world[f.bone];
            const bool tw = rig.bones[f.bone].side > 0;
            const double off = tw ? -f.off : f.off;
            const double pu = -b.s, py = b.c;  // the bone's left-hand normal
            if (f.thin) {
                Line l;
                for (int e = 0; e < 2; ++e) {
                    const double t = (e ? f.t1 : f.t0) * b.len;
                    l.u[e] = b.u + t * b.c + off * pu;
                    l.y[e] = b.y + t * b.s + off * py;
                }
                l.mat = f.mat;
                lines_.push_back(l);
                continue;
            }
            Prim q{};
            q.kind = f.kind;
            q.mat = f.mat;
            q.interior = f.interior;
            q.core = grp.core;
            // texture frames: posed bone -> rest bone
            q.fu = b.u;
            q.fy = b.y;
            q.fc = b.c;
            q.fs = b.s;
            const BoneXf& rb = have_rest ? rig.rest[f.bone] : b;
            q.ru = rb.u;
            q.ry = rb.y;
            q.rc = rb.c;
            q.rs = rb.s;
            q.str = rb.len > 0 ? std::max(1e-3, b.len / rb.len) : 1.0;  // (a retracted bone has length 0)
            q.amp = 0;
            if (rig.tex.organic && !f.interior) {
                const double rad = f.kind == Flesh::Cone ? 0.5 * (f.r0 + f.r1) : std::min(f.r0, f.r1);
                q.amp = 0.55 * std::clamp(rad / 2.5, 0.3, 1.0);
            }
            const double ta = f.t0 * b.len;
            q.au = b.u + ta * b.c + off * pu;
            q.ay = b.y + ta * b.s + off * py;
            q.r0 = f.r0;
            q.r1 = f.r1;
            double reach;
            if (f.kind == Flesh::Cone) {
                const double tb = f.t1 * b.len;
                q.bu = b.u + tb * b.c + off * pu;
                q.by = b.y + tb * b.s + off * py;
                q.bau = q.bu - q.au;
                q.bay = q.by - q.ay;
                q.l2 = q.bau * q.bau + q.bay * q.bay;
                q.rr = q.r0 - q.r1;
                q.a2 = q.l2 - q.rr * q.rr;
                q.il2 = q.l2 > 0 ? 1.0 / q.l2 : 0.0;
                // tight bounds: the end circles
                q.u0 = std::min(q.au - q.r0, q.bu - q.r1);
                q.u1 = std::max(q.au + q.r0, q.bu + q.r1);
                q.y0 = std::min(q.ay - q.r0, q.by - q.r1);
                q.y1 = std::max(q.ay + q.r0, q.by + q.r1);
                q.lb = 1.0;
            } else {
                double rs, rc;
                detmath::sincos_sym(tw ? -f.angle : f.angle, rs, rc);
                q.c = b.c * rc - b.s * rs;
                q.s = b.c * rs + b.s * rc;
                // tight bounds of the rotated ellipse
                const double hu = std::sqrt(q.r0 * q.c * (q.r0 * q.c) + q.r1 * q.s * (q.r1 * q.s));
                const double hy = std::sqrt(q.r0 * q.s * (q.r0 * q.s) + q.r1 * q.c * (q.r1 * q.c));
                q.u0 = q.au - hu;
                q.u1 = q.au + hu;
                q.y0 = q.ay - hy;
                q.y1 = q.ay + hy;
                // the approximate distance is at least (rmin/rmax)^2 times the
                // distance to the bounds, so culling with that factor stays exact
                const double ratio = std::min(q.r0, q.r1) / std::max(q.r0, q.r1);
                q.lb = ratio * ratio * 0.999;
                q.i0 = 1.0 / q.r0;
                q.i1 = 1.0 / q.r1;
            }
            (void)reach;
            if (f.interior) {
                interior_.push_back(static_cast<int>(prims_.size()));
                prims_.push_back(q);
                continue;
            }
            grp.u0 = std::min(grp.u0, q.u0);
            grp.y0 = std::min(grp.y0, q.y0);
            grp.u1 = std::max(grp.u1, q.u1);
            grp.y1 = std::max(grp.y1, q.y1);
            grp.lb = std::min(grp.lb, q.lb);
            grp.amp = std::max(grp.amp, q.amp);
            amp_max_ = std::max(amp_max_, q.amp);
            prims_.push_back(q);
            ++grp.count;
        }
        // a smooth union of n primitives can dip below the nearest one by up
        // to (n - 1) k / 4
        grp.bulge = (grp.count > 1 ? grp.count - 1 : 0) * 0.25 * grp.k;
        // interior primitives were appended in between: keep the group's
        // primitives contiguous by moving interiors to the end afterwards
        if (grp.count) groups_.push_back(grp);
    }
    // make every group's primitives contiguous (interiors last)
    if (!interior_.empty()) {
        std::vector<Prim> flesh, inner;
        std::vector<char> is_in(prims_.size(), 0);
        for (int i : interior_) is_in[i] = 1;
        std::vector<int> remap(prims_.size());
        for (std::size_t i = 0; i < prims_.size(); ++i)
            if (!is_in[i]) {
                remap[i] = static_cast<int>(flesh.size());
                flesh.push_back(prims_[i]);
            }
        int start = 0;
        for (Group& g : groups_) {
            g.first = start;
            start += g.count;
        }
        interior_.clear();
        for (std::size_t i = 0; i < prims_.size(); ++i)
            if (is_in[i]) {
                interior_.push_back(static_cast<int>(flesh.size() + inner.size()));
                inner.push_back(prims_[i]);
            }
        prims_ = std::move(flesh);
        prims_.insert(prims_.end(), inner.begin(), inner.end());
    }
}

double SkinField::max_k() const {
    // how far below the nearest primitive the field can reach (times 4):
    // the core's own union, a group's union and its blend into the core
    double core = 0, rest = 0;
    for (const Group& g : groups_) {
        if (g.core) core = 4 * g.bulge;
        else rest = std::max(rest, 4 * g.bulge + g.k_blend);
    }
    return core + rest + 1e-9;
}

bool SkinField::bounds(double& u0, double& y0, double& u1, double& y1) const {
    u0 = y0 = kFar;
    u1 = y1 = -kFar;
    for (const Prim& q : prims_) {
        u0 = std::min(u0, q.u0 - q.amp);
        y0 = std::min(y0, q.y0 - q.amp);
        u1 = std::max(u1, q.u1 + q.amp);
        y1 = std::max(y1, q.y1 + q.amp);
    }
    for (const Line& l : lines_)
        for (int e = 0; e < 2; ++e) {
            u0 = std::min(u0, l.u[e] - 0.5);
            u1 = std::max(u1, l.u[e] + 0.5);
            y0 = std::min(y0, l.y[e] - 0.5);
            y1 = std::max(y1, l.y[e] + 0.5);
        }
    return u0 <= u1;
}

double SkinField::eval(double u, double y, SkinSample* attr, bool cull) const {
    // one primitive: distance and (optionally) attributes
    const auto prim = [&](const Prim& q, SkinSample* out) -> double {
        double d;
        if (q.kind == Flesh::Cone) {
            // exact round cone (I. Quilez); 2D, dot products only (mirror exact)
            const double pau = u - q.au, pay = y - q.ay;
            if (q.l2 <= 0 || q.a2 <= 0) {
                // degenerate: the larger circle
                const double rr = std::max(q.r0, q.r1);
                const double cu = q.r0 >= q.r1 ? q.au : q.bu, cy = q.r0 >= q.r1 ? q.ay : q.by;
                d = std::sqrt((u - cu) * (u - cu) + (y - cy) * (y - cy)) - rr;
            } else {
                const double yy = pau * q.bau + pay * q.bay;
                const double z = yy - q.l2;
                const double xu = pau * q.l2 - q.bau * yy, xy = pay * q.l2 - q.bay * yy;
                const double x2 = xu * xu + xy * xy;
                const double y2 = yy * yy * q.l2;
                const double z2 = z * z * q.l2;
                const double k = (q.rr > 0 ? 1.0 : (q.rr < 0 ? -1.0 : 0.0)) * q.rr * q.rr * x2;
                if ((z > 0 ? 1.0 : (z < 0 ? -1.0 : 0.0)) * q.a2 * z2 > k)
                    d = std::sqrt(x2 + z2) * q.il2 - q.r1;
                else if ((yy > 0 ? 1.0 : (yy < 0 ? -1.0 : 0.0)) * q.a2 * y2 < k)
                    d = std::sqrt(x2 + y2) * q.il2 - q.r0;
                else
                    d = (std::sqrt(x2 * q.a2 * q.il2) + yy * q.rr) * q.il2 - q.r0;
            }
            if (out) {
                // normal of a tube: from the axis point, tilted toward the viewer
                double t = q.l2 > 0 ? (pau * q.bau + pay * q.bay) * q.il2 : 0.0;
                t = std::clamp(t, 0.0, 1.0);
                const double du = u - (q.au + t * q.bau), dy = y - (q.ay + t * q.bay);
                const double rho = std::sqrt(du * du + dy * dy);
                const double rad = std::max(1e-6, q.r0 + (q.r1 - q.r0) * t);
                const double e = std::min(1.0, rho / rad);
                const double inv = rho > 1e-9 ? e / rho : 0.0;
                out->nx = du * inv;
                out->ny = dy * inv;
                out->nz = std::sqrt(std::max(0.0, 1 - e * e));
            }
        } else {
            // ellipse (approximate distance, I. Quilez), ellipsoid normal
            const double du = u - q.au, dy = y - q.ay;
            const double lx = du * q.c + dy * q.s, ly = -du * q.s + dy * q.c;
            const double ax = lx * q.i0, ay = ly * q.i1;
            const double k0 = std::sqrt(ax * ax + ay * ay);
            const double bx = ax * q.i0, by = ay * q.i1;
            const double k1 = std::sqrt(bx * bx + by * by);
            d = k1 > 0 ? k0 * (k0 - 1.0) / k1 : -std::min(q.r0, q.r1);
            if (out) {
                const double rz = std::min(q.r0, q.r1);
                const double e = std::min(1.0, k0);
                const double nz = std::sqrt(std::max(0.0, 1 - e * e)) / rz;
                const double gx = bx * q.c - by * q.s, gy = bx * q.s + by * q.c;
                const double n = std::sqrt(gx * gx + gy * gy + nz * nz);
                out->nx = n > 0 ? gx / n : 0.0;
                out->ny = n > 0 ? gy / n : 0.0;
                out->nz = n > 0 ? nz / n : 1.0;
            }
        }
        // the organic displacement acts near the surface only (it fades out
        // within three amplitudes, so deep inside and far away skip the noise)
        const bool displace = q.amp > 0 && std::fabs(d) < 3 * q.amp;
        if (displace || out) {
            // rest-space position (texture coordinates)
            const double du = u - q.fu, dv = y - q.fy;
            const double lx = (du * q.fc + dv * q.fs) / q.str, ly = -du * q.fs + dv * q.fc;
            const double ru = q.ru + lx * q.rc - ly * q.rs, ry = q.ry + lx * q.rs + ly * q.rc;
            if (displace) {
                const double fade = std::clamp((tex_->ground_y - ry) * 0.5, 0.0, 1.0) *
                                    (1.0 - std::fabs(d) / (3 * q.amp));
                if (fade > 0) d -= q.amp * fade * tex_->noise(ru, ry);
            }
            if (out) {
                out->ru = ru;
                out->ry = ry;
            }
        }
        if (out) {
            out->d = d;
            out->mat = q.mat;
            out->interior = false;
            out->core = q.core;
        }
        return d;
    };

    // fold of one group: smin over its primitives in order; a primitive that
    // cannot reach acc - k is skipped (exact: it would not change acc)
    SkinSample tmp;
    const auto fold = [&](const Group& g, SkinSample* out) -> double {
        double acc = kFar;
        if (out) out->d = kFar;
        for (int i = g.first; i < g.first + g.count; ++i) {
            const Prim& q = prims_[i];
            if (cull) {
                // outside its bounds a primitive is at least lb x gap away
                const double gap = box_gap(u, y, q.u0, q.y0, q.u1, q.y1);
                if (gap > 0 && q.lb * gap - q.amp >= acc + g.k) continue;
            }
            if (out) {
                prim(q, &tmp);
                if (out->d >= kFar) *out = tmp;
                else smin_attr(*out, tmp, g.k);
                acc = out->d;
            } else {
                const double d = prim(q, nullptr);
                acc = acc >= kFar ? d : smin(acc, d, g.k);
            }
        }
        return acc;
    };

    double F;
    SkinSample core, grp;
    const bool has_core = !groups_.empty() && groups_[0].core;
    double C = kFar;
    if (has_core) C = fold(groups_[0], attr ? &core : nullptr);
    F = C;
    if (attr) *attr = core;
    for (std::size_t gi = has_core ? 1 : 0; gi < groups_.size(); ++gi) {
        const Group& g = groups_[gi];
        // smin(C, G) == C exactly when G >= C + k_blend; and the final min
        // cannot change when the group is beyond the current result
        if (cull) {
            const double gap = box_gap(u, y, g.u0, g.y0, g.u1, g.y1);
            if (gap > 0 && g.lb * gap - g.amp - g.bulge >= (has_core ? C + g.k_blend : F)) continue;
        }
        const double G = fold(g, attr ? &grp : nullptr);
        double v;
        if (has_core) {
            if (attr) {
                SkinSample blended = core;
                if (G < kFar) smin_attr(blended, grp, g.k_blend);
                v = blended.d;
                if (v < F) {
                    F = v;
                    *attr = blended;
                }
            } else {
                v = G < kFar ? smin(C, G, g.k_blend) : C;
                F = std::min(F, v);
            }
        } else {
            if (G < F) {
                F = G;
                if (attr) *attr = grp;
            }
        }
    }
    // mouth cavities fill the gaps; flesh is drawn over them
    if (F >= 0) {
        for (int i : interior_) {
            const Prim& q = prims_[i];
            if (cull && box_gap(u, y, q.u0, q.y0, q.u1, q.y1) > 0) continue;
            SkinSample s;
            const double d = prim(q, attr ? &s : nullptr);
            if (d < 0) {
                if (attr) {
                    *attr = s;
                    attr->mat = Material::Hole;
                    attr->interior = true;
                }
                return d;
            }
        }
    }
    return F;
}

// --- shading ---------------------------------------------------------------------

uint32_t skin_color(const SpriteModel& m, const SkinSample& s, int layer, bool dither) {
    const Ramps& R = m.ramps;
    const SkinTexture& T = m.rig.tex;
    double lx = m.light == Light::Top ? 0.0 : -1.0, ly = -1.0, lz = 1.2;
    const double ln = std::sqrt(lx * lx + ly * ly + lz * lz);
    lx /= ln;
    ly /= ln;
    lz /= ln;
    double hx = lx, hy = ly, hz = lz + 1.0;
    const double hn = std::sqrt(hx * hx + hy * hy + hz * hz);
    hx /= hn;
    hy /= hn;
    hz /= hn;
    const double ndl = s.nx * lx + s.ny * ly + s.nz * lz;
    const double diffuse = std::max(0.0, (ndl + 0.3) / 1.3);
    double spec = std::max(0.0, s.nx * hx + s.ny * hy + s.nz * hz);
    spec *= spec;
    spec *= spec;
    spec *= spec;
    spec *= spec;
    // markings (rest space) recolour plain body flesh
    Material mat = s.mat;
    if (mat == Material::Body && !s.interior) {
        switch (T.markings) {
            case Markings::Belly: {
                const double eu = (s.ru - T.belly_u) / T.belly_a, ey = (s.ry - T.belly_y) / T.belly_b;
                if (s.core && eu * eu + ey * ey <= 1.0) mat = Material::Belly;
                break;
            }
            case Markings::Spots:
                if (T.spot_bit(s.ru, s.ry)) mat = Material::Accent;
                break;
            case Markings::Stripes:
                if (detmath::sin_turns(s.ry / T.stripe_len + 0.25 * T.noise(s.ru, s.ry)) > 0.6) mat = Material::Accent;
                break;
            default: break;
        }
    }
    const double detail = T.organic && !s.interior ? (T.detail_bit(s.ru, s.ry) ? 0.07 : -0.05) : 0.0;
    const double v = std::clamp(0.10 + 0.72 * diffuse + (spec > 0.6 ? 0.30 : 0.0) + detail -
                                    (layer < 0 ? 0.18 : 0.0) - (s.interior ? 0.25 : 0.0),
                                0.0, 1.0);
    const std::vector<uint32_t>* r = &R.body;
    switch (mat) {
        case Material::Belly: r = &R.belly; break;
        case Material::Accent: r = &R.accent; break;
        case Material::Keratin: r = &R.keratin; break;
        case Material::Hole: r = &R.hole; break;
        default: break;
    }
    if (r->empty()) r = &R.body;
    if (r->empty()) return 0xFF808080u;
    const int N = static_cast<int>(r->size());
    const double x = v * (N - 1);
    int idx = static_cast<int>(std::floor(x));
    const double frac = x - idx;
    double threshold = 0.5;
    if (dither && std::fabs(frac - 0.5) < 0.2) {
        // 4x4 ordered dither in rest space (mirrored column in symmetric views)
        static constexpr int kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        const int cu = static_cast<int>(std::floor((T.symmetric ? std::fabs(s.ru) : s.ru) + 0.5)) & 3;
        const int cy = static_cast<int>(std::floor(s.ry + 0.5)) & 3;
        threshold = (kBayer[cy][cu] + 0.5) / 16.0;
    }
    idx += frac >= threshold;
    return (*r)[std::clamp(idx, 0, N - 1)];
}

// --- the source <-> output maps are in rig.cpp ----------------------------------------

void SkinRaster::render(const SpriteModel& m, const RigPose& pose, const std::vector<EyeState>& eyes, int layer,
                        std::vector<SkinCell>& out) {
    out.clear();
    const Rig& r = m.rig;
    field_.pose(r, pose, layer);
    if (field_.empty()) return;
    const int W = m.width;
    const double xc = (W - 1) * 0.5;
    // output cell range: the field's bounds through the forward map
    double u0, y0, u1, y1;
    if (!field_.bounds(u0, y0, u1, y1)) return;
    double ou0 = 1e30, oy0 = 1e30, ou1 = -1e30, oy1 = -1e30;
    for (int k = 0; k < 4; ++k) {
        double ou, oy;
        rig_to_output(r, pose, k & 1 ? u1 : u0, k & 2 ? y1 : y0, ou, oy);
        ou0 = std::min(ou0, ou);
        oy0 = std::min(oy0, oy);
        ou1 = std::max(ou1, ou);
        oy1 = std::max(oy1, oy);
    }
    const int lim = 4 * (W + m.height);
    const int x0 = std::max(-lim, static_cast<int>(std::floor(ou0 + xc)) - 1);
    const int x1 = std::min(lim, static_cast<int>(std::ceil(ou1 + xc)) + 1);
    const int yy0 = std::max(-lim, static_cast<int>(std::floor(oy0)) - 1);
    const int yy1 = std::min(lim, static_cast<int>(std::ceil(oy1)) + 1);
    const int gw = x1 - x0 + 1, gh = yy1 - yy0 + 1;
    if (gw <= 0 || gh <= 0) return;
    const std::size_t n = static_cast<std::size_t>(gw) * gh;
    cover_.assign(n, 0);
    line_mat_.assign(n, 0xFF);
    // only cells near a primitive can be covered: outside every primitive's
    // bounds (grown by the largest smooth-union reach) the field is positive
    near_.assign(n, 0);
    const double grow = field_.max_k() * 0.25 + field_.max_disp() + 1e-6;
    field_.for_each_bounds([&](double a0, double b0, double a1, double b1) {
        double ou0 = 1e30, oy0 = 1e30, ou1 = -1e30, oy1 = -1e30;
        for (int k = 0; k < 4; ++k) {
            double ou, oy;
            rig_to_output(r, pose, k & 1 ? a1 + grow : a0 - grow, k & 2 ? b1 + grow : b0 - grow, ou, oy);
            ou0 = std::min(ou0, ou);
            oy0 = std::min(oy0, oy);
            ou1 = std::max(ou1, ou);
            oy1 = std::max(oy1, oy);
        }
        const int cx0 = std::max(x0, static_cast<int>(std::floor(ou0 + xc)));
        const int cx1 = std::min(x1, static_cast<int>(std::ceil(ou1 + xc)));
        const int cy0 = std::max(yy0, static_cast<int>(std::floor(oy0)));
        const int cy1 = std::min(yy1, static_cast<int>(std::ceil(oy1)));
        for (int y = cy0; y <= cy1; ++y)
            std::fill(near_.begin() + (static_cast<std::size_t>(y - yy0) * gw + (cx0 - x0)),
                      near_.begin() + (static_cast<std::size_t>(y - yy0) * gw + (cx1 - x0) + 1), uint8_t{1});
    });
    for (int y = yy0; y <= yy1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const std::size_t k = static_cast<std::size_t>(y - yy0) * gw + (x - x0);
            if (!near_[k]) continue;
            double su, sy;
            rig_to_source(r, pose, x - xc, y, su, sy);
            if (field_.distance(su, sy) < 0) cover_[k] = 1;
        }
    // thin limbs: 1-cell lines (drawn through the forward map)
    for (const SkinField::Line& l : field_.lines()) {
        double pu[2], py[2];
        for (int e = 0; e < 2; ++e) rig_to_output(r, pose, l.u[e], l.y[e], pu[e], py[e]);
        thin_polyline(pu, py, 2, W, line_cells_);
        for (const auto& [x, y] : line_cells_) {
            if (x < x0 || x > x1 || y < yy0 || y > yy1) continue;
            const std::size_t k = static_cast<std::size_t>(y - yy0) * gw + (x - x0);
            if (!cover_[k]) {
                cover_[k] = 1;
                line_mat_[k] = static_cast<uint8_t>(l.mat);
            }
        }
    }
    // cleanup (from the original coverage, so it stays mirror symmetric):
    // drop single specks, fill pinholes
    cover2_ = cover_;
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            const auto at = [&](int xx, int yy) {
                return xx >= 0 && yy >= 0 && xx < gw && yy < gh && cover_[static_cast<std::size_t>(yy) * gw + xx];
            };
            const int nb = at(x - 1, y) + at(x + 1, y) + at(x, y - 1) + at(x, y + 1);
            const std::size_t k = static_cast<std::size_t>(y) * gw + x;
            if (cover_[k] && nb == 0 && line_mat_[k] == 0xFF) cover2_[k] = 0;
            if (!cover_[k] && nb == 4) cover2_[k] = 1;
        }
    // colours
    SkinSample smp;
    index_.assign(n, -1);
    for (int y = yy0; y <= yy1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const std::size_t k = static_cast<std::size_t>(y - yy0) * gw + (x - x0);
            if (!cover2_[k]) continue;
            index_[k] = static_cast<int>(out.size());
            uint32_t col;
            if (line_mat_[k] != 0xFF) {
                SkinSample ls;
                ls.mat = static_cast<Material>(line_mat_[k]);
                ls.nx = ls.ny = 0;
                ls.nz = 0.55;  // a mid tone
                col = skin_color(m, ls, layer);
            } else {
                double su, sy;
                rig_to_source(r, pose, x - xc, y, su, sy);
                field_.sample(su, sy, smp);
                if (smp.d >= 0) {
                    // a filled pinhole: the nearest flesh decides
                    smp.nx = smp.ny = 0;
                    smp.nz = 1;
                }
                col = skin_color(m, smp, layer, r.tex.dither);
            }
            out.push_back(SkinCell{static_cast<int16_t>(x), static_cast<int16_t>(y), col});
        }
    // eye stamps: computed at rest, moved by whole cells with the head
    for (const RigEye& e : r.eyes) {
        if (e.layer != layer || e.eye < 0 || e.eye >= static_cast<int>(m.eyes.size())) continue;
        const BoneXf& b = pose.world[e.bone];
        const double lv = r.bones[e.bone].side > 0 ? -e.lv : e.lv;
        double ou, oy;
        rig_to_output(r, pose, b.u + e.lu * b.c - lv * b.s, b.y + e.lu * b.s + lv * b.c, ou, oy);
        const int dx = round_u(ou, W) - round_u(e.rest_u, W), dy = round_y(oy) - round_y(e.rest_y);
        const EyeState st = e.eye < static_cast<int>(eyes.size()) ? eyes[e.eye] : EyeState{};
        eye_colors(m.eyes[e.eye], W, e.stamp, st, eye_cols_);
        for (std::size_t i = 0; i < e.stamp.size(); ++i) {
            const int x = e.stamp[i].x + dx, y = e.stamp[i].y + dy;
            if (x < x0 || x > x1 || y < yy0 || y > yy1) continue;
            const int idx = index_[static_cast<std::size_t>(y - yy0) * gw + (x - x0)];
            if (idx >= 0) out[idx].rgba = eye_cols_[i];
        }
    }
}

}  // namespace spritegen
