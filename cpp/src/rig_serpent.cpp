// Serpents and fish: long spines driven by travelling waves.
#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t { kSpine = 1, kNeck, kHead, kJaw, kTongue, kHood, kFin, kTail, kPectoral, kLure, kTooth };

constexpr double kDeg = 1.0 / 360.0;

enum SerpentVariant : uint8_t { kViper, kCobra, kPython, kSeaSerpent };
enum FishVariant : uint8_t { kTuna, kPuffer, kAngler, kPiranha };

// radius profile along a serpent (0 tail tip .. 1 head)
double serpent_radius(double t, double rmax) {
    const double rise = detmath::smoothstep(0.0, 0.55, t);
    const double neck = 1.0 - 0.35 * detmath::smoothstep(0.75, 0.92, t);
    return rmax * (0.18 + 0.82 * rise) * neck;
}

}  // namespace

// --- serpent --------------------------------------------------------------------------

void build_serpent(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2);
    Rig& r = b.rig();
    const double v = gv.uniform();
    const int variant = v < .35 ? kViper : v < .60 ? kCobra : v < .85 ? kPython : kSeaSerpent;
    r.variant = static_cast<uint8_t>(variant);
    r.attack = 0;
    const int n = 8 + gp.below(3);  // spine segments
    const double length = gp.range(1.6, 2.2);
    const double rmax = gp.range(0.08, 0.12) * (variant == kPython ? 1.25 : (variant == kViper ? 0.85 : 1.0));
    const double head_r = rmax * gp.range(1.05, 1.3);
    const double humps = gp.range(1.0, 1.8);
    const double hump_a = gp.range(0.025, 0.05);
    const double eye = gp.range(0.28, 0.36);
    const bool top = view == View::Top;
    const int ng = n - 3;  // segments on the ground (side view)
    const double seg = length / n;

    // the spine runs from the tail tip (root) to the neck; side view: along
    // the ground with low humps, then rising in an S; top view: straight up
    const int tail_tip = b.bone(-1, top ? -0.25 : 0.0, seg, kTail, 0, 0.0, 0.0);
    std::vector<int> spine{tail_tip};
    double prev = top ? 0.0 : hump_a * detmath::cos_turns(0.0);
    for (int i = 1; i < n; ++i) {
        double rel = 0;
        if (!top) {
            double abs_angle;
            if (i < ng) abs_angle = hump_a * detmath::cos_turns(humps * i / ng);
            else abs_angle = i == ng ? -0.12 : (i == ng + 1 ? -0.20 : -0.06);
            rel = abs_angle - prev;
            prev = abs_angle;
        }
        spine.push_back(b.bone(spine.back(), rel, seg, i >= ng ? kNeck : kSpine));
    }
    const double head_len = head_r * 1.2;
    const int head = b.bone(spine.back(), top ? 0.0 : 0.08, head_len, kHead);
    const int core = b.group(0, true, 0.5 * rmax);
    for (int i = 0; i < n; ++i) {
        const double t0 = static_cast<double>(i) / n, t1 = (i + 1.0) / n;
        b.cone(spine[i], core, 0.0, 1.0, serpent_radius(t0, rmax), serpent_radius(t1, rmax));
    }
    b.ellipse(head, core, 0.45, head_r * 1.25, head_r * (variant == kViper ? 0.95 : 0.8));
    if (variant == kViper) b.ellipse(head, core, 0.15, head_r * 0.7, head_r * 1.0);  // triangular head
    // jaw and mouth (side view), tongue
    if (!top) {
        const int jaw = b.bone(head, 0.04, head_len * 0.95, kJaw, 0, head_len * 0.05, head_r * 0.35);
        const int jg = b.group(0, false, 0.3 * head_r, 0.4 * head_r);
        b.cone(jaw, jg, 0.1, 1.0, head_r * 0.42, head_r * 0.32);
        b.interior(head, core, 0.35, 1.05, head_r * 0.35, head_r * 0.28, head_r * 0.30);
        b.eye(head, head_len * 0.62, -0.38 * head_r, eye * head_r, 0);
    } else {
        b.eye(head, head_len * 0.62, -0.45 * head_r, 0.85 * eye * head_r, 0);
        b.eye(head, head_len * 0.62, 0.45 * head_r, 0.85 * eye * head_r, 0);
    }
    const int tongue = b.bone(head, 0.0, head_r * 1.1, kTongue, 0, head_len * 0.95, top ? 0.0 : head_r * 0.15);
    const int tg = b.group(0, false, 0.2 * head_r, 0.1 * head_r);
    b.cone(tongue, tg, 0.0, 1.0, head_r * 0.12, head_r * 0.08, 0, Material::Accent);
    // cobra hood, sea serpent fins
    if (variant == kCobra) {
        const int hood = spine[ng];
        if (top) {
            b.ellipse(hood, core, 0.7, seg * 1.1, rmax * 2.1);
        } else {
            const int hg = b.group(0, false, 0.3 * rmax, 0.4 * rmax);
            b.ellipse(hood, hg, 0.7, seg * 1.1, rmax * 1.2, -rmax * 0.45);
        }
    }
    if (variant == kSeaSerpent && !top) {
        for (int i = 2; i < ng; i += 2) {
            const int fin = b.bone(spine[i], -0.22, rmax * 1.6, kFin, 0, seg * 0.5, -serpent_radius((i + 0.5) / n, rmax) * 0.7);
            const int fg = b.group(0, false, 0.2 * rmax, 0.3 * rmax);
            b.cone(fin, fg, 0.0, 1.0, rmax * 0.45, rmax * 0.08, 0, Material::Accent);
        }
    }
    // the whole spine as one "limb" chain for the wave (tail to neck)
    for (int i = 0; i < n; i += 4) {
        RigLimb l;
        l.kind = RigLimb::Tail;
        for (int k = 0; k < 4 && i + k < n; ++k) l.bone[l.n++] = static_cast<int16_t>(spine[i + k]);
        r.limbs.push_back(l);
    }
    r.belly.bone = spine[ng / 2];
    r.belly.t = 0.5;
    r.belly.off = top ? 0.0 : 0.6 * rmax;
    r.belly.ra = length * 0.45;
    r.belly.rb = rmax * 0.45;
    if (top) b.mirror_pairs();
}

// --- fish ------------------------------------------------------------------------------

void build_fish(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2);
    Rig& r = b.rig();
    const double v = gv.uniform();
    const int variant = v < .35 ? kTuna : v < .55 ? kPuffer : v < .75 ? kAngler : kPiranha;
    r.variant = static_cast<uint8_t>(variant);
    r.attack = variant == kPuffer ? 1 : 0;  // bite / inflate
    const bool top = view == View::Top;
    // body depth (half), length, fins
    const double len = gp.range(0.9, 1.1);
    double depth = gp.range(0.17, 0.21);
    if (variant == kPuffer) depth = gp.range(0.30, 0.36);
    if (variant == kPiranha) depth = gp.range(0.24, 0.28);
    if (variant == kAngler) depth = gp.range(0.22, 0.26);
    const double width = depth * (top ? 0.55 : 1.0);  // seen from above, fish are narrow
    const double head = variant == kAngler ? gp.range(0.20, 0.24) : gp.range(0.12, 0.16);
    const double fin = gp.range(0.16, 0.22);
    const double eye = gp.range(0.18, 0.26);
    // root: the body centre, pointing forward (+u; top view: up)
    const double dir = top ? -0.25 : 0.0;
    const int body = b.bone(-1, dir, len * 0.25, kSpine, 0, 0.0, 0.0);
    const int skull = b.bone(body, 0.0, head, kHead);
    const int rear = b.bone(body, 0.5, len * 0.25, kSpine, 0, 0.0, 0.0);
    const int ped = b.bone(rear, 0.0, len * 0.18, kTail);
    const int tail = b.bone(ped, 0.0, fin * 0.9, kFin);
    const int core = b.group(0, true, 0.5 * depth * 0.5);
    b.ellipse(body, core, 0.3, len * 0.30, width);
    b.ellipse(skull, core, 0.35, head * 0.95, width * (variant == kAngler ? 1.05 : 0.85));
    b.cone(rear, core, 0.0, 1.0, width * 0.92, width * 0.42);
    b.cone(ped, core, 0.0, 1.0, width * 0.42, width * 0.18);
    // the tail fin: a fork (side view) / a fan (top view)
    const int tg = b.group(0, false, 0.3 * fin * 0.3, 0.6 * width * 0.3);
    if (top) {
        b.ellipse(tail, tg, 0.6, fin * 0.55, fin * 0.22, 0, 0, Material::Accent);
    } else {
        const int up = b.bone(tail, -0.08, fin, kFin, 0, 0.0, 0.0);
        const int dn = b.bone(tail, 0.08, fin, kFin, 0, 0.0, 0.0);
        b.cone(up, tg, 0.0, 1.0, width * 0.20, width * 0.06, 0, Material::Accent);
        b.cone(dn, tg, 0.0, 1.0, width * 0.20, width * 0.06, 0, Material::Accent);
    }
    // jaw and mouth (side view)
    if (!top) {
        const int jaw = b.bone(skull, variant == kPiranha ? 0.02 : 0.04, head * 0.95, kJaw, 0, 0.0, width * 0.35);
        const int jg = b.group(0, false, 0.3 * width * 0.3, 0.4 * width * 0.3);
        b.cone(jaw, jg, 0.1, 1.0, width * 0.30, width * 0.18);
        b.interior(skull, core, 0.4, 1.0, width * 0.28, width * 0.18, width * 0.28);
        if (variant == kPiranha)
            for (int k = 0; k < 3; ++k) {
                const int t = b.bone(jaw, -0.25, width * 0.2, kTooth, 0, head * (0.55 + 0.15 * k), -width * 0.10);
                const int toothg = b.group(0, false, 0.2 * width * 0.1, 0.1 * width * 0.1);
                b.cone(t, toothg, 0.0, 1.0, width * 0.07, width * 0.02, 0, Material::Keratin);
            }
        b.eye(skull, head * 0.55, -0.42 * width, eye * width, 0);
    } else {
        b.eye(skull, head * 0.55, -0.48 * width, 0.7 * eye * width, 0);
        b.eye(skull, head * 0.55, 0.48 * width, 0.7 * eye * width, 0);
    }
    // fins: dorsal (side view), pectorals (near / far; top view: both sides)
    if (!top) {
        const int dorsal = b.bone(body, -0.20, fin * 0.9, kFin, 0, -len * 0.05, -width * 0.85);
        const int dg = b.group(0, false, 0.3 * fin * 0.2, 0.5 * width * 0.3);
        b.cone(dorsal, dg, 0.0, 1.0, width * 0.30, width * 0.06, 0, Material::Accent);
        const int ventral = b.bone(rear, 0.15, fin * 0.6, kFin, 0, len * 0.05, width * 0.75);
        b.cone(ventral, dg, 0.0, 1.0, width * 0.22, width * 0.05, 0, Material::Accent);
        for (int side = -1; side <= 1; side += 2) {
            const int pec = b.bone(body, 0.36, fin * 0.75, kPectoral, 0, len * 0.02, width * 0.25 * side);
            const int pg = b.group(side, false, 0.3 * fin * 0.2, 0.3 * width * 0.3);
            b.ellipse(pec, pg, 0.55, fin * 0.42, width * 0.16, 0, 0, Material::Accent);
            b.limb(RigLimb::Arm, side, {pec}, side > 0 ? 0.0 : 0.5, 1.0);
        }
    } else {
        const int pec = b.bone(body, -0.36, fin * 0.8, kPectoral, -1, len * 0.06, -width * 0.8);
        const int pg = b.group(-1, false, 0.3 * fin * 0.2, 0.3 * width * 0.3);
        b.ellipse(pec, pg, 0.55, fin * 0.45, width * 0.25, 0, 0, Material::Accent);
        b.limb(RigLimb::Arm, -1, {pec}, 0.0, 1.0);
    }
    // the angler's lure
    if (variant == kAngler && !top) {
        const int stalk = b.bone(skull, -0.20, head * 1.3, kLure, 0, head * 0.5, -width * 0.8);
        const int stip = b.bone(stalk, 0.25, head * 0.5, kLure);
        const int lg = b.group(0, false, 0.2 * width * 0.2, 0.1 * width * 0.2);
        b.cone(stalk, lg, 0.0, 1.0, width * 0.05, width * 0.04);
        b.cone(stip, lg, 0.0, 1.0, width * 0.04, width * 0.03);
        b.ellipse(stip, lg, 1.0, width * 0.14, width * 0.14, 0, 0, Material::Accent);
    }
    RigLimb tl;  // the wave chain: rear body, peduncle, tail
    tl.kind = RigLimb::Tail;
    tl.bone[0] = static_cast<int16_t>(rear);
    tl.bone[1] = static_cast<int16_t>(ped);
    tl.bone[2] = static_cast<int16_t>(tail);
    tl.n = 3;
    r.limbs.push_back(tl);
    r.belly.bone = body;
    r.belly.t = 0.1;
    r.belly.off = top ? 0.0 : 0.6 * width;
    r.belly.ra = len * 0.35;
    r.belly.rb = width * 0.45;
    if (top) b.mirror_pairs();  // (the pectorals paddle together: same phase)
}

// --- drivers -----------------------------------------------------------------------------

namespace {

// lowest point of the serpent's spine (joint y plus the flesh radius)
double spine_bottom(const Rig& r, const RigPose& p) {
    double low = -1e30;
    for (const Flesh& f : r.flesh) {
        const uint8_t t = r.bones[f.bone].tag;
        if (f.kind != Flesh::Cone || (t != kSpine && t != kNeck && t != kTail)) continue;
        const BoneXf& b = p.world[f.bone];
        low = std::max({low, b.y + f.r0, b.y + b.len * b.s + f.r1});
    }
    return low;
}

}  // namespace

void drive_serpent(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const bool top = r.view == View::Top;
    const double g = in.gain;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.assign(r.bones.size(), 1.0);
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    std::vector<int> spine, neck;
    int head = -1, jaw = -1, tongue = -1;
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        const uint8_t t = r.bones[i].tag;
        if (t == kTail || t == kSpine) spine.push_back(static_cast<int>(i));
        if (t == kNeck) neck.push_back(static_cast<int>(i));
        if (t == kHead) head = static_cast<int>(i);
        if (t == kJaw) jaw = static_cast<int>(i);
        if (t == kTongue) tongue = static_cast<int>(i);
    }
    const int n = static_cast<int>(spine.size() + neck.size());
    std::vector<int> all = spine;
    all.insert(all.end(), neck.begin(), neck.end());
    if (tongue >= 0) out.stretch[tongue] = 0.0;  // in the mouth
    if (in.loop) {
        const Clock& clk = *in.clock;
        const bool idle = in.clip == ClipKind::Idle;
        const bool run = in.clip == ClipKind::Run;
        // travelling wave from the head to the tail
        const double amp = (idle ? 2.5 : (run ? 13.0 : 9.0)) * kDeg * g;
        for (int i = 0; i < static_cast<int>(spine.size()); ++i) {
            const double w = top ? 1.0 : 0.8;
            out.angle[spine[i]] = w * amp * clk.sin(in.frame, static_cast<double>(i) / (0.9 * n), idle ? 1 : 1);
        }
        // the neck holds the head steady (a smaller counter wave)
        for (std::size_t k = 0; k < neck.size(); ++k)
            out.angle[neck[k]] = -0.4 * amp * clk.sin(in.frame, static_cast<double>(spine.size() + k) / (0.9 * n));
        if (tongue >= 0 && idle) {
            // the tongue flicks out now and then
            const double ph = clk.turns(in.frame, 0.3);
            out.stretch[tongue] = ph < 0.25 ? detmath::sin_turns(2 * ph) : 0.0;
        }
        if (!top) {
            // the body stays on the ground: an exact (not whole-cell) lift
            // brings its lowest point back to the rest pose's
            rig_fk(r, out);
            RigPose rest;
            rest.world = r.rest;
            out.root_dy = spine_bottom(r, rest) - spine_bottom(r, out);
        }
        return;
    }
    const Controls& c = in.ctl;
    switch (in.clip) {
        case ClipKind::Attack: {
            // coil (wind-up), then strike: the neck straightens, the jaw opens
            const double w = g * std::max(0.0, -c.reach), s = g * std::max(0.0, c.reach);
            if (top) {
                // seen from above: the neck draws back, then shoots forward
                for (int k : neck) out.stretch[k] = 1 - 0.35 * w + 0.45 * s;
                out.sx = out.sy = 1 + 0.08 * s;
                out.root_dy = -std::floor(0.5 + 0.05 * r.height * g * c.lunge);
            } else {
                for (std::size_t k = 0; k < neck.size(); ++k) {
                    const double rest_rel = r.bones[neck[k]].rest;
                    out.angle[neck[k]] = rest_rel * (0.6 * w - 0.85 * s);
                }
                if (head >= 0) out.angle[head] = -6 * kDeg * w + 4 * kDeg * s;
                if (jaw >= 0) out.angle[jaw] = 30 * kDeg * g * std::max(0.0, c.jaw);
                out.root_du = std::floor(0.5 + 0.05 * r.height * g * c.lunge);
            }
            break;
        }
        case ClipKind::Hurt:
            if (!top) {
                for (std::size_t k = 0; k < neck.size(); ++k)
                    out.angle[neck[k]] = -0.4 * r.bones[neck[k]].rest * g * c.recoil;
                if (jaw >= 0) out.angle[jaw] = 12 * kDeg * g * c.recoil;
            }
            if (top) {
                const double shrink = 1 - 0.06 * g * c.recoil;
                out.sx = out.sy = shrink;
            } else {
                out.root_du = std::floor(0.5 - 0.04 * r.height * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
            }
            break;
        case ClipKind::Jump:
            if (top) {
                out.sx = out.sy = 1 + 0.12 * g * c.lift - 0.04 * g * c.crouch;
            } else {
                out.root_dy = std::floor(0.5 + 0.04 * r.height * g * c.crouch) - std::floor(0.5 + g * in.jump * c.lift);
                out.sx = 1 + 0.5 * g * c.squash;
                out.sy = 1 - g * c.squash;
                for (std::size_t i = 0; i < spine.size(); ++i)  // the body arches in the air
                    out.angle[spine[i]] = (i < spine.size() / 2 ? -1.0 : 1.0) * 6 * kDeg * g * c.tuck;
            }
            break;
        default: break;
    }
}

void drive_fish(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const bool top = r.view == View::Top;
    const double g = in.gain;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.clear();
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    const RigLimb* wave = nullptr;
    std::vector<const RigLimb*> fins;
    int skull = -1, jaw = -1;
    for (const RigLimb& l : r.limbs) {
        if (l.kind == RigLimb::Tail) wave = &l;
        if (l.kind == RigLimb::Arm) fins.push_back(&l);
    }
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        if (r.bones[i].tag == kHead) skull = static_cast<int>(i);
        if (r.bones[i].tag == kJaw) jaw = static_cast<int>(i);
    }
    if (in.loop) {
        const Clock& clk = *in.clock;
        const bool idle = in.clip == ClipKind::Idle, run = in.clip == ClipKind::Run;
        const double tail = (idle ? 5.0 : (run ? 24.0 : 18.0)) * kDeg * g;
        if (wave)
            for (int k = 0; k < wave->n; ++k)
                out.angle[wave->bone[k]] = tail * (0.35 + 0.65 * k / 2.0) * clk.sin(in.frame, -0.15 * k);
        if (skull >= 0) out.angle[skull] = -0.25 * tail * clk.sin(in.frame, 0.1);  // the head holds steady
        const double fin = (idle ? 10.0 : 25.0) * kDeg * g;
        for (const RigLimb* l : fins) out.angle[l->bone[0]] = fin * clk.sin(in.frame, l->phase, idle ? 1 : 2);
        if (!top) out.root_dy = std::floor(0.5 + 0.6 * (0.5 - 0.5 * clk.cos(in.frame)));
        return;
    }
    const Controls& c = in.ctl;
    switch (in.clip) {
        case ClipKind::Attack:
            if (r.attack == 1) {  // the puffer inflates
                const double puff = 1 + 0.22 * g * std::max(0.0, c.lunge);
                out.sx = out.sy = puff;
            } else if (top) {
                out.root_dy = -std::floor(0.5 + 0.08 * r.height * g * c.lunge);
            } else {
                out.root_du = std::floor(0.5 + 0.08 * r.height * g * c.lunge);
            }
            if (jaw >= 0) out.angle[jaw] = 28 * kDeg * g * std::max(0.0, c.jaw);
            if (wave && !top)
                for (int k = 0; k < wave->n; ++k) out.angle[wave->bone[k]] = -12 * kDeg * g * c.reach * (k + 1) / 3.0;
            break;
        case ClipKind::Hurt:
            if (top) {
                out.sx = out.sy = 1 - 0.06 * g * c.recoil;
            } else {
                out.root_du = std::floor(0.5 - 0.05 * r.height * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
                out.angle[0] = -10 * kDeg * g * c.recoil;
            }
            if (jaw >= 0) out.angle[jaw] = 10 * kDeg * g * c.recoil;
            break;
        case ClipKind::Jump:
            if (top) {
                out.sx = out.sy = 1 + 0.12 * g * c.lift - 0.04 * g * c.crouch;
            } else {
                // a leap: up, nose up then down
                out.root_dy = -std::floor(0.5 + g * in.jump * c.lift);
                out.angle[0] = (-14.0 * c.tuck + 6.0 * c.crouch) * kDeg * g;
                out.sx = 1 + 0.5 * g * c.squash;
                out.sy = 1 - g * c.squash;
            }
            if (wave && !top)
                for (int k = 0; k < wave->n; ++k) out.angle[wave->bone[k]] = 10 * kDeg * g * c.tuck * (k + 1) / 3.0;
            break;
        default: break;
    }
}

void serpent_contacts(const Rig&, std::vector<double>& phases) { phases.clear(); }

}  // namespace spritegen
