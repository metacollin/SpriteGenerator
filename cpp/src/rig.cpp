// Skeleton creatures: forward kinematics, the rig builder, fitting a rig into
// the sprite, its colours and the skin parts.
#include "spritegen/rig.hpp"

#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/anatomy.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/noise.hpp"
#include "spritegen/model.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/raster_util.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

// --- names and views -----------------------------------------------------------

const char* archetype_name(Archetype a) {
    switch (a) {
        case Archetype::Humanoid: return "humanoid";
        case Archetype::Quadruped: return "quadruped";
        case Archetype::Serpent: return "serpent";
        case Archetype::Fish: return "fish";
        case Archetype::Bird: return "bird";
        case Archetype::Plant: return "plant";
        case Archetype::Spider: return "spider";
        case Archetype::Freeform: return "freeform";
    }
    return "?";
}

BodyPlan archetype_body(Archetype a) {
    return static_cast<BodyPlan>(static_cast<int>(BodyPlan::Humanoid) + static_cast<int>(a));
}

bool body_archetype(BodyPlan b, Archetype& out) {
    if (b < BodyPlan::Humanoid || b > BodyPlan::Freeform) return false;
    out = static_cast<Archetype>(static_cast<int>(b) - static_cast<int>(BodyPlan::Humanoid));
    return true;
}

BodyPlan resolve_body(BodyPlan b, uint64_t seed) {
    if (b == BodyPlan::Any) {
        FeatureRng rng(seed, salt("body_any"));
        b = rng.chance(0.4) ? BodyPlan::Random : BodyPlan::Rig;
    }
    if (b == BodyPlan::Rig) {
        // humanoid .17, quadruped .17, serpent .08, fish .08, bird .12, plant .08,
        // spider .12, freeform .18
        static constexpr double kCum[] = {0.17, 0.34, 0.42, 0.50, 0.62, 0.70, 0.82, 1.0};
        static constexpr Archetype kType[] = {Archetype::Humanoid, Archetype::Quadruped, Archetype::Serpent,
                                              Archetype::Fish,     Archetype::Bird,      Archetype::Plant,
                                              Archetype::Spider,   Archetype::Freeform};
        FeatureRng rng(seed, salt("rig_pick"));
        const double u = rng.uniform();
        int k = 0;
        while (k < 7 && u >= kCum[k]) ++k;
        b = archetype_body(kType[k]);
    }
    return b;
}

View default_view(Archetype a) {
    switch (a) {
        case Archetype::Plant: return View::Front;
        case Archetype::Spider: return View::Top;
        case Archetype::Freeform: return View::Front;
        default: return View::Side;
    }
}

View freeform_view(uint64_t seed) {
    FeatureRng rng(seed, salt("freeform_view"));
    const double u = rng.uniform();
    return u < 0.4 ? View::Front : (u < 0.7 ? View::Top : View::Side);
}

bool supports_view(Archetype a, View v) {
    switch (a) {
        case Archetype::Humanoid: return v == View::Side || v == View::Front;
        case Archetype::Serpent:
        case Archetype::Fish: return v == View::Side || v == View::Top;
        case Archetype::Plant: return v == View::Front;
        default: return v != View::Auto;
    }
}

void Rig::clear() {
    type = Archetype::Humanoid;
    view = View::Side;
    symmetric = organic = false;
    variant = attack = 0;
    bones.clear();
    flesh.clear();
    groups.clear();
    limbs.clear();
    tex = SkinTexture{};
    rest.clear();
    reserve_w = reserve_h = 0;
    belly = Belly{};
    ground_y = height = 0;
    unit = 1;
    part[0] = part[1] = part[2] = -1;
}

// --- forward kinematics ------------------------------------------------------------

void rig_fk(const Rig& r, RigPose& p) {
    const std::size_t n = r.bones.size();
    p.world.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        const Bone& b = r.bones[i];
        double rel = b.rest + (i < p.angle.size() ? p.angle[i] : 0.0);
        double oy = b.oy;
        if (b.side > 0) {  // mirror twin: conjugate rotation, mirrored offset
            rel = -rel;
            oy = -oy;
        }
        double rs, rc;
        detmath::sincos_sym(rel, rs, rc);
        BoneXf& w = p.world[i];
        w.len = b.len * (i < p.stretch.size() ? p.stretch[i] : 1.0);
        if (b.parent < 0) {
            w.u = b.ox;
            w.y = b.oy;
            w.c = rc;
            w.s = rs;
            continue;
        }
        const BoneXf& q = p.world[b.parent];
        const double plen = r.bones[b.parent].len;
        const double ox = b.ox == kBoneEnd ? q.len : (plen > 0 ? b.ox * (q.len / plen) : b.ox);
        w.u = q.u + ox * q.c - oy * q.s;
        w.y = q.y + ox * q.s + oy * q.c;
        w.c = q.c * rc - q.s * rs;
        w.s = q.c * rs + q.s * rc;
    }
}

void rest_pose(const Rig& r, RigPose& p) {
    p = RigPose{};
    rig_fk(r, p);
}

void rig_to_output(const Rig& r, const RigPose& p, double su, double sy, double& ou, double& oy) {
    if (p.sx == 1 && p.sy == 1) {
        ou = su + p.root_du;
        oy = sy + p.root_dy;
        return;
    }
    ou = su * p.sx + p.root_du;
    oy = r.ground_y + (sy - r.ground_y) * p.sy + p.root_dy;
}

void rig_to_source(const Rig& r, const RigPose& p, double ou, double oy, double& su, double& sy) {
    if (p.sx == 1 && p.sy == 1) {
        su = ou - p.root_du;
        sy = oy - p.root_dy;
        return;
    }
    su = (ou - p.root_du) / p.sx;
    sy = r.ground_y + (oy - p.root_dy - r.ground_y) / p.sy;
}

void output_to_source(const Rig& r, const RigPose& p, double ou, double oy, double& su, double& sy) {
    rig_to_source(r, p, ou, oy, su, sy);
}

// --- IK --------------------------------------------------------------------------------

namespace {

double wrap_half(double t) { return t - std::floor(t + 0.5); }  // (-1/2, 1/2]

}  // namespace

void limb_ik(const Rig& r, const RigLimb& limb, RigPose& p, double tu, double ty, bool keep_end, double end_angle) {
    limb_ik4(r, limb, p, tu, ty, keep_end, end_angle, false, 0.0);
}

void limb_ik4(const Rig& r, const RigLimb& limb, RigPose& p, double tu, double ty, bool keep_end, double end_angle,
              bool prescribe, double mid_angle) {
    const int b0 = limb.bone[0], b1 = limb.bone[1];
    if (b0 < 0 || b1 < 0) return;
    rig_fk(r, p);  // the parent's pose may have changed
    const bool mirrored = r.bones[b0].side > 0;
    const BoneXf& hip = p.world[b0];
    const int par = r.bones[b0].parent;
    // left-hand geometry: mirror twins are solved as their left twin
    const double m = mirrored ? -1.0 : 1.0;
    const double parent_angle =
        par < 0 ? 0.0 : detmath::atan2_turns(p.world[par].s, m * p.world[par].c);
    double lu = m * tu, ly = ty;
    const int b2 = limb.n > 2 ? limb.bone[2] : -1;
    const bool four = prescribe && limb.n > 3 && b2 >= 0;
    if (four) {
        // a prescribed third segment (metatarsus): the first two reach its top
        lu -= p.world[b2].len * detmath::cos_turns(mid_angle);
        ly -= p.world[b2].len * detmath::sin_turns(mid_angle);
    }
    double a0, a1;
    solve_two_bone(m * hip.u, hip.y, lu, ly, p.world[b0].len, p.world[b1].len, limb.bend, a0, a1);
    if (p.angle.size() < r.bones.size()) p.angle.resize(r.bones.size(), 0.0);
    p.angle[b0] = wrap_half(a0 - parent_angle - r.bones[b0].rest);
    p.angle[b1] = wrap_half(a1 - a0 - r.bones[b1].rest);
    if (four) {
        p.angle[b2] = wrap_half(mid_angle - a1 - r.bones[b2].rest);
        if (keep_end && limb.bone[3] >= 0)
            p.angle[limb.bone[3]] = wrap_half(end_angle - mid_angle - r.bones[limb.bone[3]].rest);
    } else if (keep_end && b2 >= 0) {
        p.angle[b2] = wrap_half(end_angle - a1 - r.bones[b2].rest);
    }
}

// --- builder ---------------------------------------------------------------------------

int RigBuilder::bone(int parent, double rest, double len, uint8_t tag, int side, double ox, double oy) {
    Bone b;
    b.parent = static_cast<int16_t>(parent);
    b.side = static_cast<int8_t>(side);
    b.tag = tag;
    b.rest = rest;
    b.len = len;
    b.ox = ox;
    b.oy = oy;
    r_.bones.push_back(b);
    return static_cast<int>(r_.bones.size()) - 1;
}

int RigBuilder::group(int layer, bool core, double k, double k_blend) {
    FleshGroup g;
    g.layer = static_cast<int8_t>(layer);
    g.core = core;
    g.k = k;
    g.k_blend = k_blend;
    g.part = static_cast<int16_t>(r_.groups.size());
    r_.groups.push_back(g);
    return static_cast<int>(r_.groups.size()) - 1;
}

void RigBuilder::cone(int bone, int group, double t0, double t1, double r0, double r1, double off, Material mat) {
    Flesh f;
    f.kind = Flesh::Cone;
    f.bone = static_cast<int16_t>(bone);
    f.group = static_cast<int16_t>(group);
    f.mat = mat;
    f.t0 = t0;
    f.t1 = t1;
    f.r0 = r0;
    f.r1 = r1;
    f.off = off;
    r_.flesh.push_back(f);
}

void RigBuilder::ellipse(int bone, int group, double t, double ra, double rc, double off, double angle, Material mat) {
    Flesh f;
    f.kind = Flesh::Ellipse;
    f.bone = static_cast<int16_t>(bone);
    f.group = static_cast<int16_t>(group);
    f.mat = mat;
    f.t0 = f.t1 = t;
    f.r0 = ra;
    f.r1 = rc;
    f.off = off;
    f.angle = angle;
    r_.flesh.push_back(f);
}

void RigBuilder::interior(int bone, int group, double t0, double t1, double r0, double r1, double off) {
    cone(bone, group, t0, t1, r0, r1, off, Material::Hole);
    r_.flesh.back().interior = true;
}

int RigBuilder::limb(RigLimb::Kind kind, int side, std::initializer_list<int> bones, double phase, double bend) {
    RigLimb l;
    l.kind = kind;
    l.side = static_cast<int8_t>(side);
    for (int b : bones)
        if (l.n < 4) l.bone[l.n++] = static_cast<int16_t>(b);
    l.phase = phase;
    l.bend = bend;
    r_.limbs.push_back(l);
    return static_cast<int>(r_.limbs.size()) - 1;
}

bool RigBuilder::mirror_pairs() {
    Rig& r = r_;
    bool ok = true;
    // the core must be symmetric by itself: centre bones, on the axis
    for (const Flesh& f : r.flesh) {
        const Bone& b = r.bones[f.bone];
        if (r.groups[f.group].core &&
            (b.side != 0 || f.off != 0 || (f.kind == Flesh::Ellipse && f.angle != 0 && f.angle != 0.5)))
            ok = false;
    }
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        const Bone& b = r.bones[i];
        if (b.side == 0 && b.oy != 0) ok = false;
        if (b.side == 0 && b.parent >= 0 && b.rest != 0 && b.rest != 0.5) ok = false;
        if (b.side == 0 && b.parent < 0 && b.rest != 0.25 && b.rest != -0.25) ok = false;
    }
    const std::size_t nb = r.bones.size();
    std::vector<int> twin(nb, -1);
    for (std::size_t i = 0; i < nb; ++i) {
        if (r.bones[i].side >= 0) continue;
        Bone t = r.bones[i];
        t.side = 1;
        if (t.parent >= 0 && twin[t.parent] >= 0) t.parent = static_cast<int16_t>(twin[t.parent]);
        t.twin = static_cast<int16_t>(i);
        twin[i] = static_cast<int>(r.bones.size());
        r.bones[i].twin = static_cast<int16_t>(twin[i]);
        r.bones.push_back(t);
    }
    std::vector<int> gtwin(r.groups.size(), -1);
    const std::size_t nf = r.flesh.size();
    for (std::size_t i = 0; i < nf; ++i) {
        Flesh f = r.flesh[i];
        if (twin[f.bone] < 0) continue;
        if (gtwin[f.group] < 0) {
            gtwin[f.group] = static_cast<int>(r.groups.size());
            r.groups.push_back(r.groups[f.group]);
        }
        f.bone = static_cast<int16_t>(twin[f.bone]);
        f.group = static_cast<int16_t>(gtwin[f.group]);
        r.flesh.push_back(f);
    }
    const std::size_t nl = r.limbs.size();
    for (std::size_t i = 0; i < nl; ++i) {
        RigLimb l = r.limbs[i];
        if (l.bone[0] < 0 || twin[l.bone[0]] < 0) continue;
        for (int k = 0; k < l.n; ++k) l.bone[k] = static_cast<int16_t>(twin[l.bone[k]]);
        l.side = 1;
        r.limbs.push_back(l);
    }
    return ok;
}

// --- fitting ---------------------------------------------------------------------------

namespace {

bool rest_bounds(const Rig& r, double& u0, double& y0, double& u1, double& y1) {
    RigPose p;
    rest_pose(r, p);
    SkinField f;
    bool any = false;
    u0 = y0 = 1e30;
    u1 = y1 = -1e30;
    for (int layer = -1; layer <= 1; ++layer) {
        f.pose(r, p, layer);
        double a, b, c, d;
        if (!f.bounds(a, b, c, d)) continue;
        any = true;
        u0 = std::min(u0, a);
        y0 = std::min(y0, b);
        u1 = std::max(u1, c);
        y1 = std::max(y1, d);
    }
    return any;
}

void scale_rig(Rig& r, double s) {
    for (Bone& b : r.bones) {
        b.len *= s;
        if (b.ox != kBoneEnd) b.ox *= s;
        b.oy *= s;
    }
    for (Flesh& f : r.flesh) {
        f.r0 *= s;
        f.r1 *= s;
        f.off *= s;
    }
    for (FleshGroup& g : r.groups) {
        g.k *= s;
        g.k_blend *= s;
    }
    r.belly.off *= s;
    r.belly.ra *= s;
    r.belly.rb *= s;
}

// Cones thinner than 0.75 cells become 1-cell lines; other radii are at
// least one cell.
void raise_radii(Rig& r) {
    for (Flesh& f : r.flesh) {
        if (f.interior || f.thin) continue;
        // (a 1-cell line on the mirror axis cannot be symmetric when the axis
        // lies between two columns: centre flesh of symmetric views stays solid)
        const bool on_axis = r.symmetric && r.bones[f.bone].side == 0;
        if (f.kind == Flesh::Cone && std::max(f.r0, f.r1) < 0.75 && !on_axis) {
            f.thin = true;
            continue;
        }
        f.r0 = std::max(f.r0, 1.0);
        f.r1 = std::max(f.r1, 1.0);
    }
}

// Scales the rig (built about 1 unit tall) to `target` cells (at most
// W - 2 wide), makes thin primitives lines and raises small radii to one
// cell, and stands it on the ground line.
void fit(Rig& r, int W, int H, double target) {
    double u0, y0, u1, y1;
    if (!rest_bounds(r, u0, y0, u1, y1)) return;
    double s = std::min(target / (y1 - y0 + r.reserve_h), (W - 2) / (u1 - u0 + r.reserve_w));
    scale_rig(r, s);
    raise_radii(r);
    // the raised radii may have grown the creature: shrink to fit again
    if (rest_bounds(r, u0, y0, u1, y1)) {
        const double s2 = std::min({1.0, target / (y1 - y0 + r.reserve_h * s), (W - 2) / (u1 - u0 + r.reserve_w * s)});
        if (s2 < 1.0) {
            scale_rig(r, s2);
            raise_radii(r);
            s *= s2;
        }
        rest_bounds(r, u0, y0, u1, y1);
    }
    for (FleshGroup& g : r.groups) {
        g.k = std::clamp(g.k, g.core ? 0.5 : 0.4, 1.0);
        g.k_blend = std::clamp(g.k_blend, 0.6, 1.5);
    }
    r.unit = s;
    r.height = y1 - y0;
    r.ground_y = H - 0.5;
    // stand on the ground line (top views: centred); centred (front) or on
    // the feet (side)
    Bone& root = r.bones[0];
    const bool floating = r.view == View::Top || r.type == Archetype::Fish;  // no ground: centred
    root.oy = floating ? 0.5 * (H - 1) - 0.5 * (y0 + y1) : r.ground_y - y1;
    double mid = 0;
    if (!r.symmetric) {
        RigPose p;
        rest_pose(r, p);
        double sum = 0;
        int n = 0;
        for (const RigLimb& l : r.limbs)
            if (l.kind == RigLimb::Leg && l.n >= 2) {
                const BoneXf& b = p.world[l.bone[l.n - 1]];
                sum += b.u + 0.5 * b.len * b.c;
                ++n;
            }
        mid = n ? sum / n : 0.5 * (u0 + u1);
        const double half = 0.5 * (W - 2);
        mid = std::clamp(mid, u1 - half, u0 + half);
    }
    root.ox = r.symmetric ? 0.0 : -mid;
}

}  // namespace

// --- drivers -----------------------------------------------------------------------------

void drive_rig(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    switch (m.rig.type) {
        case Archetype::Humanoid: drive_humanoid(m, in, out); break;
        case Archetype::Quadruped: drive_quadruped(m, in, out); break;
        case Archetype::Serpent: drive_serpent(m, in, out); break;
        case Archetype::Fish: drive_fish(m, in, out); break;
        case Archetype::Bird: drive_bird(m, in, out); break;
        case Archetype::Spider: drive_spider(m, in, out); break;
        case Archetype::Plant: drive_plant(m, in, out); break;
        case Archetype::Freeform: drive_freeform(m, in, out); break;
        default:
            out.angle.assign(m.rig.bones.size(), 0.0);
            break;
    }
}

void rig_contact_phases(const Rig& r, std::vector<double>& phases) {
    switch (r.type) {
        case Archetype::Humanoid: humanoid_contacts(r, phases); break;
        case Archetype::Quadruped: quadruped_contacts(r, phases); break;
        case Archetype::Serpent:
        case Archetype::Fish: serpent_contacts(r, phases); break;
        case Archetype::Bird: bird_contacts(r, phases); break;
        case Archetype::Spider: spider_contacts(r, phases); break;
        case Archetype::Plant: plant_contacts(r, phases); break;
        case Archetype::Freeform: freeform_contacts(r, phases); break;
        default: phases.clear(); break;
    }
}

// --- texture ---------------------------------------------------------------------------

namespace {

// One sample per `step` cells of the classic automaton (3 steps, zero
// padded), box filtered.
void automaton_grid(FeatureRng& rng, int w, int h, std::vector<float>& out) {
    std::vector<uint8_t> a(static_cast<std::size_t>(w + 2) * (h + 2), 0), b;
    for (int y = 1; y <= h; ++y)
        for (int x = 1; x <= w; ++x) a[static_cast<std::size_t>(y) * (w + 2) + x] = rng.chance(0.48) ? 1 : 0;
    for (int step = 0; step < 3; ++step) {
        b.assign(a.size(), 0);
        for (int y = 1; y <= h; ++y)
            for (int x = 1; x <= w; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (dx || dy) n += a[static_cast<std::size_t>(y + dy) * (w + 2) + (x + dx)];
                const uint8_t alive = a[static_cast<std::size_t>(y) * (w + 2) + x];
                b[static_cast<std::size_t>(y) * (w + 2) + x] = alive ? n >= 4 : n > 5;
            }
        a.swap(b);
    }
    out.assign(static_cast<std::size_t>(w) * h, 0.0f);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int sum = 0, cnt = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = x + dx, yy = y + dy;
                    if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                    sum += a[static_cast<std::size_t>(yy + 1) * (w + 2) + (xx + 1)];
                    ++cnt;
                }
            out[static_cast<std::size_t>(y) * w + x] = static_cast<float>(sum) / static_cast<float>(cnt);
        }
}

}  // namespace

void build_texture(SpriteModel& m, const Features& f) {
    Rig& r = m.rig;
    SkinTexture& T = r.tex;
    T = SkinTexture{};
    RigPose rest;
    rig_fk(r, rest);
    r.rest = rest.world;
    T.organic = r.organic;
    T.symmetric = r.symmetric;
    T.ground_y = r.ground_y;
    const FeatureRng root(m.seed, salt("skin"));
    FeatureRng rn = root.fork(1), rg = root.fork(2), rm = root.fork(3);
    T.seed = rn.next();
    // the seed's own palettes: the original generator's body and hole schemes
    const std::vector<Color>& scheme = m.classic.scheme;
    const std::vector<Color>& second = m.classic.eye_scheme;
    for (const Color& c : scheme) T.palette.push_back(pack_rgba8(c));
    for (const Color& c : second) T.accent.push_back(pack_rgba8(c));
    // markings add variety (no belly seen from above)
    Markings mk = f.markings;
    const double pick = rm.uniform();
    if (mk == Markings::Auto)
        mk = pick < 0.40 ? Markings::None : pick < 0.65 ? Markings::Belly : pick < 0.85 ? Markings::Spots : Markings::Stripes;
    if (mk == Markings::Belly && (r.view == View::Top || r.belly.bone < 0)) mk = Markings::None;
    T.markings = mk;
    T.stripe_len = rm.range(4.0, 6.0);
    if (T.organic || mk == Markings::Stripes) T.build_lattice();
    // grids over the rest bounds (u >= 0 only in symmetric views)
    double u0, y0, u1, y1;
    if (rest_bounds(r, u0, y0, u1, y1)) {
        T.gu0 = r.symmetric ? 0 : static_cast<int>(std::floor(u0)) - 2;
        const int ue = static_cast<int>(std::ceil(r.symmetric ? std::max(-u0, u1) : u1)) + 2;
        T.gy0 = static_cast<int>(std::floor(y0)) - 2;
        T.gw = std::max(2, ue - T.gu0 + 1);
        T.gh = std::max(2, static_cast<int>(std::ceil(y1)) + 2 - T.gy0 + 1);
        // the tone field, as the original ColorFiller computes it: fractal
        // noise (5 octaves, period 30, persistence 0.4, lacunarity 3) at the
        // cells, |v|^1.5 * 3, and a highlight where the palette entry picked
        // by v changes a lot between neighbouring cells
        OpenSimplexNoise noise;
        noise.octaves = 5;
        noise.period = 30.0f;
        noise.persistence = 0.4f;
        noise.lacunarity = 3.0f;
        noise.set_seed(static_cast<int32_t>(rg.next() & 0x7FFFFFFF));
        const int sw = T.gw + 2, sh = T.gh + 2;  // with a ring of neighbours
        std::vector<float> qx(static_cast<std::size_t>(sw) * sh), qy(qx.size()), v(qx.size());
        for (int y = 0; y < sh; ++y)
            for (int x = 0; x < sw; ++x) {
                qx[static_cast<std::size_t>(y) * sw + x] = static_cast<float>(T.gu0 + x - 1);
                qy[static_cast<std::size_t>(y) * sw + x] = static_cast<float>(T.gy0 + y - 1);
            }
        noise.get_noise_2d_batch(qx.data(), qy.data(), v.data(), v.size());
        const int N = static_cast<int>(scheme.size());
        const auto entry = [&](float val) -> const Color& {
            int i = static_cast<int>(std::floor(val * (N - 1)));
            if (i < 0) i += N;  // (GDScript arrays count negative indices from the end)
            return scheme[std::clamp(i, 0, N - 1)];
        };
        const auto dist = [](const Color& p, const Color& q) {
            return std::fabs(static_cast<double>(p.r) - q.r) + std::fabs(static_cast<double>(p.g) - q.g) +
                   std::fabs(static_cast<double>(p.b) - q.b);
        };
        T.tone.assign(static_cast<std::size_t>(T.gw) * T.gh, 0.0f);
        T.contrast.assign(T.tone.size(), 0);
        for (int y = 0; y < T.gh; ++y)
            for (int x = 0; x < T.gw; ++x) {
                const auto at = [&](int dx, int dy) { return v[static_cast<std::size_t>(y + 1 + dy) * sw + (x + 1 + dx)]; };
                const float v0 = at(0, 0);
                const std::size_t k = static_cast<std::size_t>(y) * T.gw + x;
                T.tone[k] = static_cast<float>(detmath::pow(std::fabs(static_cast<double>(v0)), 1.5) * 3.0);
                if (N > 0) {
                    const Color& c0 = entry(v0);
                    const double diff = dist(c0, entry(at(0, -1))) + dist(c0, entry(at(0, 1))) +
                                        dist(c0, entry(at(-1, 0))) + dist(c0, entry(at(1, 0)));
                    T.contrast[k] = diff > 2.0;
                }
            }
        FeatureRng rs = root.fork(4);
        automaton_grid(rs, T.gw / 2 + 1, T.gh / 2 + 1, T.coarse);
    }
    // parts vary: limbs and features shift along the palette, some take the
    // second palette (mirror twins share their left twin's choice)
    const FeatureRng rv = root.fork(5);
    for (std::size_t g = 0; g < r.groups.size(); ++g) {
        FleshGroup& G = r.groups[g];
        G.tone = 0;
        G.accent = false;
        if (G.core) continue;
        int key = -1;
        for (const Flesh& fl : r.flesh)
            if (fl.group == static_cast<int>(g)) {
                const Bone& bone = r.bones[fl.bone];
                key = bone.side > 0 && bone.twin >= 0 ? bone.twin : fl.bone;
                break;
            }
        FeatureRng gr = rv.fork(static_cast<uint64_t>(key + 1));
        G.tone = static_cast<float>(gr.range(-0.22, 0.22));
        G.accent = gr.chance(0.3);
    }
    if (r.belly.bone >= 0) {
        const BoneXf& b = r.rest[r.belly.bone];
        const double off = r.bones[r.belly.bone].side > 0 ? -r.belly.off : r.belly.off;
        const double t = r.belly.t * b.len;
        T.belly_u = b.u + t * b.c - off * b.s;
        T.belly_y = b.y + t * b.s + off * b.c;
        // axis aligned: the bone is vertical (humanoids) or horizontal (quadrupeds)
        const bool vertical = std::fabs(b.s) > std::fabs(b.c);
        T.belly_a = std::max(1.0, vertical ? r.belly.rb : r.belly.ra);
        T.belly_b = std::max(1.0, vertical ? r.belly.ra : r.belly.rb);
    }
}

// --- build -------------------------------------------------------------------------------

bool build_rig(SpriteModel& m, const Features& f, Archetype type) {
    const int W = m.width, H = m.height;
    if (W < 20 || H < 20) return false;
    Rig& r = m.rig;
    r.clear();
    r.type = type;
    View v = f.view != View::Auto ? f.view : (type == Archetype::Freeform ? freeform_view(m.seed) : default_view(type));
    if (!supports_view(type, v)) v = default_view(type);
    r.view = v;
    r.symmetric = v != View::Side;
    r.organic = f.texture == Texture::Organic;
    RigBuilder b(r);
    switch (type) {
        case Archetype::Humanoid: build_humanoid(b, m.seed, v, f); break;
        case Archetype::Quadruped: build_quadruped(b, m.seed, v, f); break;
        case Archetype::Serpent: build_serpent(b, m.seed, v, f); break;
        case Archetype::Fish: build_fish(b, m.seed, v, f); break;
        case Archetype::Bird: build_bird(b, m.seed, v, f); break;
        case Archetype::Spider: build_spider(b, m.seed, v, f); break;
        case Archetype::Plant: build_plant(b, m.seed, v, f); break;
        case Archetype::Freeform: build_freeform(b, m.seed, v, f); break;
        default: return false;
    }
    if (r.empty()) return false;
    FeatureRng rng(m.seed, salt("rig_fit"));
    // top views have no ground: a little smaller, room to move on every side
    const double target = rng.range(0.86, 0.94) * (v == View::Top || type == Archetype::Fish ? 0.88 : 1.0);
    fit(r, W, H, target * H);

    // skin parts: one per layer with flesh
    m.parts.clear();
    m.eyes.clear();  // skeleton creatures have no eyes
    m.chains.clear();
    bool layers[3] = {false, false, false};
    for (const Flesh& fl : r.flesh) layers[r.groups[fl.group].layer + 1] = true;
    const bool selective = f.selective_outline();
    for (int layer = -1; layer <= 1; ++layer) {
        if (!layers[layer + 1]) continue;
        Part p;
        p.kind = PartKind::Skin;
        p.z = static_cast<int8_t>(layer);
        p.outline = m.outline;
        p.outline_lit = selective ? m.ramps.outline_lit : 0xFF000000u;
        p.outline_shadow = selective ? m.ramps.outline_shadow : 0xFF000000u;
        r.part[layer + 1] = static_cast<int>(m.parts.size());
        m.parts.push_back(std::move(p));
    }
    m.outline_lit_dirs = selective ? (f.light == Light::Top ? (1u << 2) : ((1u << 2) | (1u << 3))) : 0;
    m.main_body = r.part[1];

    build_texture(m, f);
    m.body = archetype_body(type);
    m.natural_anim = AnimStyle::Walk;
    m.rebuild_labels();
    return true;
}

}  // namespace spritegen
