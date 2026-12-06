// Humanoid skeleton creatures: genome, side and front views, and the driver
// for the game clips (idle, walk, run, attack, hurt, jump).
#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t {
    kPelvis = 1, kSpine, kChest, kNeck, kHead, kUpperArm, kForearm, kHand, kThigh, kShin, kFoot, kTail, kEar, kHorn,
    kSpike
};

enum Variant : uint8_t { kNormal, kBrute, kImp, kLanky, kChibi, kKnight };

struct Genome {
    int variant = kNormal;
    double head_r, torso, neck, leg, thigh_frac;
    double foot_len, foot_h;
    double chest_r, waist_r, pelvis_r, thigh_r, knee_r, ankle_r;
    double upper_arm, forearm, hand, arm_r, wrist_r, hand_r;
    double eye_side, eye_front;  // eye radius / head radius
    bool tail, ears, horns, spikes;
    int tail_n;
    double tail_len, tail_r, ear_len, horn_len, horn_tilt;
};

Genome make_genome(uint64_t seed) {
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2), gf = root.fork(3);
    Genome g;
    const double v = gv.uniform();
    g.variant = v < .30 ? kNormal : v < .48 ? kBrute : v < .63 ? kImp : v < .78 ? kLanky : v < .90 ? kChibi : kKnight;
    struct Range {
        double head0, head1, torso0, torso1, leg0, leg1, chest0, chest1, arm0, arm1, armr0, armr1, thigh0, thigh1;
    };
    static constexpr Range kR[] = {
        {.13, .16, .25, .29, .32, .36, .085, .100, 1.00, 1.00, .032, .038, .045, .052},  // normal
        {.12, .14, .27, .31, .26, .30, .120, .150, 0.96, 0.96, .048, .058, .060, .070},  // brute
        {.15, .18, .22, .26, .27, .31, .070, .085, 0.86, 0.86, .026, .032, .036, .044},  // imp
        {.11, .14, .25, .29, .37, .41, .065, .080, 1.14, 1.14, .024, .030, .034, .040},  // lanky
        {.19, .22, .17, .20, .20, .24, .090, .110, 0.66, 0.66, .030, .036, .045, .050},  // chibi
        {.13, .15, .26, .30, .30, .34, .100, .120, 1.00, 1.00, .040, .046, .050, .058},  // knight
    };
    const Range& R = kR[g.variant];
    g.head_r = gp.range(R.head0, R.head1);
    g.torso = gp.range(R.torso0, R.torso1);
    g.leg = gp.range(R.leg0, R.leg1);
    g.chest_r = gp.range(R.chest0, R.chest1);
    const double arm = R.arm0 * gp.range(0.92, 1.08);
    g.arm_r = gp.range(R.armr0, R.armr1);
    g.thigh_r = gp.range(R.thigh0, R.thigh1);
    g.neck = g.variant == kChibi ? 0.012 : gp.range(0.025, 0.04);
    g.thigh_frac = gp.range(0.48, 0.54);
    g.foot_len = gp.range(0.065, 0.085);
    g.foot_h = gp.range(0.028, 0.035);
    g.waist_r = g.chest_r * gp.range(0.74, 0.90);
    g.pelvis_r = g.chest_r * gp.range(0.80, 0.95);
    g.knee_r = g.thigh_r * 0.80;
    g.ankle_r = g.thigh_r * 0.58;
    g.upper_arm = 0.155 * arm;
    g.forearm = 0.145 * arm;
    g.hand = 0.045 * arm;
    g.wrist_r = g.arm_r * 0.62;
    g.hand_r = g.arm_r * 0.95;
    g.eye_side = gp.range(0.26, 0.34);
    g.eye_front = gp.range(0.20, 0.25);
    const double pt = gf.uniform(), pe = gf.uniform(), ph = gf.uniform(), ps = gf.uniform();
    g.tail = pt < (g.variant == kImp ? 0.7 : 0.12);
    g.ears = pe < (g.variant == kImp ? 0.6 : (g.variant == kLanky ? 0.3 : (g.variant == kNormal ? 0.2 : 0.1)));
    g.horns = ph < (g.variant == kImp ? 0.5 : (g.variant == kBrute ? 0.4 : (g.variant == kKnight ? 0.3 : 0.1)));
    g.spikes = ps < (g.variant == kBrute ? 0.3 : 0.08);
    g.tail_n = 2 + gf.below(2);
    g.tail_len = gf.range(0.18, 0.28);
    g.tail_r = gf.range(0.020, 0.030);
    g.ear_len = g.head_r * gf.range(0.7, 1.1);
    g.horn_len = g.head_r * gf.range(0.6, 1.0);
    g.horn_tilt = gf.range(-0.05, 0.05);
    return g;
}

double clampd(double v, double lo, double hi) { return std::min(hi, std::max(lo, v)); }

}  // namespace

void build_humanoid(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    const Genome g = make_genome(seed);
    Rig& r = b.rig();
    r.variant = static_cast<uint8_t>(g.variant);
    r.attack = view == View::Front ? 1 : 0;  // 0 punch, 1 slam
    const bool front = view == View::Front;
    const Material armour = g.variant == kKnight ? Material::Accent : Material::Body;
    const double pelvis_len = 0.06;

    // spine (centre bones, vertical)
    const int pelvis = b.bone(-1, -0.25, pelvis_len, kPelvis, 0, 0.0, 0.0);
    const int spine = b.bone(pelvis, 0, g.torso * 0.5, kSpine);
    const int chest = b.bone(spine, 0, g.torso * 0.5, kChest);
    const int neck = b.bone(chest, 0, g.neck + g.head_r * 0.25, kNeck);
    const int head = b.bone(neck, 0, g.head_r * 0.75, kHead);

    // belly marking: the front of the torso (side view), its middle (front view)
    r.belly.bone = spine;
    r.belly.t = 0.9;
    r.belly.off = front ? 0.0 : 0.55 * g.chest_r * 0.95;
    r.belly.ra = g.torso * 0.42;
    r.belly.rb = front ? 0.62 * g.chest_r * 1.22 : 0.42 * g.chest_r;
    const double kc = 0.5 * std::min(g.waist_r, g.head_r);
    const int core = b.group(0, true, kc);
    const double width = front ? 1.22 : 0.95;  // the torso is wider than deep
    b.ellipse(pelvis, core, 0.4, 0.075, g.pelvis_r * width, 0, 0, armour == Material::Accent ? Material::Body : Material::Body);
    b.cone(spine, core, 0.0, 1.0, g.waist_r * width, g.chest_r * width * 0.95, 0, armour);
    b.ellipse(chest, core, 0.55, g.torso * 0.32, g.chest_r * width, 0, 0, armour);
    b.cone(neck, core, 0.0, 0.8, g.head_r * 0.32, g.head_r * 0.30);
    b.ellipse(head, core, 1.0, g.head_r * 1.05, g.head_r, 0, 0, armour);
    if (!front) b.ellipse(head, core, 0.9, g.head_r * 0.55, g.head_r * 0.62, g.head_r * 0.42);  // the face

    // eyes
    if (front) {
        b.eye(head, b.rig().bones[head].len + 0.06 * g.head_r, -0.36 * g.head_r, g.eye_front * g.head_r, 0);
        b.eye(head, b.rig().bones[head].len + 0.06 * g.head_r, 0.36 * g.head_r, g.eye_front * g.head_r, 0);
    } else {
        b.eye(head, b.rig().bones[head].len + 0.08 * g.head_r, 0.42 * g.head_r, g.eye_side * g.head_r, 0);
    }

    // legs
    const double thigh = g.leg * g.thigh_frac, shin = g.leg - thigh;
    const auto leg = [&](int side, int layer, double oy, double phase) {
        const int t = b.bone(pelvis, front ? 0.5 + 0.008 : 0.5, thigh, kThigh, front ? -1 : 0, 0.0, oy);
        const int s = b.bone(t, front ? -0.008 : -0.015, shin, kShin, front ? -1 : 0);
        const int ft = b.bone(s, front ? 0.0 : -0.25, front ? g.foot_h : g.foot_len, kFoot, front ? -1 : 0);
        const int grp = b.group(layer, false, 0.4 * g.ankle_r, 0.9 * g.thigh_r);
        b.cone(t, grp, 0.0, 1.0, g.thigh_r, g.knee_r);
        b.cone(s, grp, 0.0, 1.0, g.knee_r, g.ankle_r);
        if (front)
            b.ellipse(ft, grp, 0.55, g.foot_h * 0.6, g.foot_len * 0.45);
        else
            b.ellipse(ft, grp, 0.45, g.foot_len * 0.62, g.foot_h * 0.5, g.foot_h * 0.45);
        b.limb(RigLimb::Leg, side, {t, s, ft}, phase, front ? -1.0 : 1.0);
    };
    // arms
    const auto arm = [&](int side, int layer, double oy, double phase) {
        const double ox = g.torso * 0.5 * 0.86;
        const int u = b.bone(chest, front ? 0.5 + 0.03 : 0.5 - 0.02, g.upper_arm, kUpperArm, front ? -1 : 0, ox, oy);
        const int fa = b.bone(u, front ? 0.01 : -0.04, g.forearm, kForearm, front ? -1 : 0);
        const int h = b.bone(fa, 0, g.hand, kHand, front ? -1 : 0);
        const int grp = b.group(layer, false, 0.4 * g.wrist_r, 0.8 * g.arm_r);
        b.cone(u, grp, 0.0, 1.0, g.arm_r, g.arm_r * 0.85, 0, armour);
        b.cone(fa, grp, 0.0, 1.0, g.arm_r * 0.85, g.wrist_r);
        b.ellipse(h, grp, 0.5, g.hand * 0.75, g.hand_r);
        b.limb(RigLimb::Arm, side, {u, fa, h}, phase, front ? -1.0 : -1.0);
    };
    if (front) {
        leg(-1, 0, -std::max(g.pelvis_r * width * 0.5, g.thigh_r * 1.2), 0.0);
        arm(-1, 1, -(g.chest_r * width + g.arm_r * 0.55), 0.5);
    } else {
        leg(-1, -1, -0.25 * g.pelvis_r, 0.5);  // far leg, a little further back
        leg(1, 0, 0.0, 0.0);
        arm(-1, -1, -0.30 * g.chest_r, 0.0);  // far arm
        arm(1, 1, -0.10 * g.chest_r, 0.5);
    }

    // tail (side view only: hidden behind the body from the front)
    if (g.tail && !front) {
        const int grp = b.group(0, false, 0.4 * g.tail_r, 0.6 * g.pelvis_r);
        int parent = pelvis;
        double ox = pelvis_len * 0.3, oy = -0.85 * g.pelvis_r, rest = -0.375;
        const int first = static_cast<int>(r.bones.size());
        for (int k = 0; k < g.tail_n; ++k) {
            const int t = b.bone(parent, rest, g.tail_len / g.tail_n, kTail, 0, k == 0 ? ox : kBoneEnd, k == 0 ? oy : 0.0);
            const double r0 = g.tail_r * (1.0 - 0.3 * k / g.tail_n), r1 = g.tail_r * (1.0 - 0.3 * (k + 1.0) / g.tail_n);
            b.cone(t, grp, 0.0, 1.0, r0, r1);
            parent = t;
            rest = 0.06;
        }
        RigLimb tl;
        tl.kind = RigLimb::Tail;
        for (int k = 0; k < g.tail_n && k < 4; ++k) tl.bone[k] = static_cast<int16_t>(first + k);
        tl.n = std::min(g.tail_n, 4);
        r.limbs.push_back(tl);
    }
    // ears, horns, spikes
    const double hl = r.bones[head].len;
    if (g.ears) {
        const int side = front ? -1 : 0;
        const int e = b.bone(head, front ? -0.11 : -0.06, g.ear_len, kEar, side, hl, front ? -0.80 * g.head_r : -0.25 * g.head_r);
        const int grp = b.group(0, false, 0.3 * g.head_r, 0.25 * g.head_r);
        b.cone(e, grp, 0.0, 1.0, g.head_r * 0.30, g.head_r * 0.05);
    }
    if (g.horns) {
        const int side = front ? -1 : 0;
        const int h = b.bone(head, (front ? -0.06 : 0.03) + g.horn_tilt, g.horn_len, kHorn, side, hl + 0.55 * g.head_r,
                             front ? -0.45 * g.head_r : 0.05 * g.head_r);
        const int grp = b.group(0, false, 0.3 * g.head_r, 0.15 * g.head_r);
        b.cone(h, grp, 0.0, 1.0, g.head_r * 0.22, g.head_r * 0.04, 0, Material::Keratin);
    }
    if (g.spikes) {
        if (front) {
            const int sp = b.bone(chest, -0.10, g.head_r * 0.6, kSpike, -1, g.torso * 0.45, -g.chest_r * width * 0.85);
            const int grp = b.group(0, false, 0.2 * g.head_r, 0.15 * g.head_r);
            b.cone(sp, grp, 0.0, 1.0, g.head_r * 0.2, g.head_r * 0.04, 0, Material::Keratin);
        } else {
            for (int k = 0; k < 3; ++k) {
                const int sp = b.bone(k < 2 ? chest : spine, -0.20 - 0.03 * k, g.head_r * (0.55 - 0.1 * k), kSpike, 0,
                                      g.torso * (0.40 - 0.18 * k), -g.chest_r * 0.80);
                const int grp = b.group(0, false, 0.2 * g.head_r, 0.12 * g.head_r);
                b.cone(sp, grp, 0.0, 1.0, g.head_r * 0.18, g.head_r * 0.03, 0, Material::Keratin);
            }
        }
    }
    if (front) {
        b.mirror_pairs();
        for (RigLimb& l : r.limbs)
            if (l.side > 0) l.phase += 0.5;  // the right legs and arms alternate with the left
    }
    // smooth-union radii in cells are set after the fit (build_rig clamps them)
    (void)clampd;
}

// --- driver -------------------------------------------------------------------------------

void humanoid_contacts(const Rig& r, std::vector<double>& phases) {
    phases.clear();
    for (const RigLimb& l : r.limbs)
        if (l.kind == RigLimb::Leg) phases.push_back(l.phase);
}

namespace {

constexpr double kDeg = 1.0 / 360.0;

double ease_smooth(double x) { return x * x * (3 - 2 * x); }

}  // namespace

void drive_humanoid(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const bool front = r.view == View::Front;
    const double U = r.height;
    const double g = in.gain;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.clear();
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;

    RigPose rest;
    rest.world = r.rest;
    if (rest.world.size() != r.bones.size()) rest_pose(r, rest);
    const RigLimb* legs[2] = {nullptr, nullptr};
    const RigLimb* arms[2] = {nullptr, nullptr};
    const RigLimb* tail = nullptr;
    for (const RigLimb& l : r.limbs) {
        const int k = l.side > 0 ? 1 : 0;
        if (l.kind == RigLimb::Leg) legs[k] = &l;
        if (l.kind == RigLimb::Arm) arms[k] = &l;
        if (l.kind == RigLimb::Tail) tail = &l;
    }
    double L = 0;
    if (legs[1]) L = rest.world[legs[1]->bone[0]].len + rest.world[legs[1]->bone[1]].len;
    const int pelvis = 0;
    int chest = -1, head = -1;
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        if (r.bones[i].tag == kChest) chest = static_cast<int>(i);
        if (r.bones[i].tag == kHead) head = static_cast<int>(i);
    }
    // rest ankle positions (output space at rest = source space)
    const auto ankle = [&](const RigLimb* l, double& u, double& y) {
        const BoneXf& w = rest.world[l->bone[2] >= 0 ? l->bone[2] : l->bone[1]];
        u = w.u;
        y = w.y;
    };
    // places a foot (ankle) at an output position; flat foot
    const auto plant = [&](const RigLimb* l, double ou, double oy, double toe) {
        if (!l) return;
        double su, sy;
        output_to_source(r, out, ou, oy, su, sy);
        limb_ik(r, *l, out, su, sy, true, front ? 0.25 : toe);
    };
    const auto arm_angles = [&](const RigLimb* l, double a0, double a1) {
        if (!l) return;
        out.angle[l->bone[0]] += a0;
        out.angle[l->bone[1]] += a1;
    };

    if (in.loop) {
        const Clock& clk = *in.clock;
        if (in.clip == ClipKind::Idle) {
            const double ph = clk.turns(in.frame);
            out.root_dy = std::floor(0.5 + 0.6 * (0.5 - 0.5 * detmath::cos_turns(ph)));  // a 1-cell breath
            if (!front && head >= 0) out.angle[head] = 1.2 * kDeg * clk.sin(in.frame, -0.15);
            const double sway = 2.5 * kDeg * clk.sin(in.frame, -0.1);
            for (const RigLimb* a : arms) arm_angles(a, sway, -0.5 * sway);
            for (const RigLimb* l : legs) {
                if (!l) continue;
                double au, ay;
                ankle(l, au, ay);
                plant(l, au, ay, 0.0);
            }
            if (tail)
                for (int k = 0; k < tail->n; ++k) out.angle[tail->bone[k]] = 6 * kDeg * clk.sin(in.frame, -0.2 * k);
            return;
        }
        // walk / run
        const bool run = in.clip == ClipKind::Run;
        const double beta = run ? 0.38 : 0.62, stride = (run ? 0.9 : 0.55) * L * g, lift = (run ? 0.30 : 0.16) * L * g;
        const double ph_near = clk.turns(in.frame, legs[1] ? legs[1]->phase : 0.0);
        if (front) {
            const double sway = std::floor(0.5 + 0.6 * g * clk.cos(in.frame, (legs[0] ? legs[0]->phase : 0.0) - beta / 2));
            out.root_du = -sway;
        } else {
            const double bob = (run ? 0.045 : 0.025) * U * g;
            const double c = run ? clk.cos(in.frame, (legs[1] ? legs[1]->phase : 0.0) - beta / 2, 2)
                                 : clk.cos(in.frame, legs[1] ? legs[1]->phase : 0.0, 2);
            out.root_dy = std::floor(0.5 + bob * (0.5 + 0.5 * c));
            out.angle[pelvis] = (run ? 8.0 : 2.0) * kDeg * g;
            if (head >= 0) out.angle[head] = -0.7 * out.angle[pelvis];
        }
        (void)ph_near;
        for (const RigLimb* l : legs) {
            if (!l) continue;
            const double ph = clk.turns(in.frame, l->phase);
            double au, ay;
            ankle(l, au, ay);
            double du = 0, dy = 0, toe = 0;
            if (ph < beta) {
                du = front ? 0 : stride * (0.5 - ph / beta);
            } else {
                const double x = (ph - beta) / (1 - beta);
                du = front ? 0 : stride * (-0.5 + ease_smooth(x));
                dy = -lift * detmath::sin_turns(0.5 * x);
                toe = front ? 0 : 12 * kDeg * detmath::sin_turns(0.5 * x);
            }
            plant(l, au + du, ay + dy, toe);
        }
        const double amp = (front ? 4.0 : (run ? 32.0 : 16.0)) * kDeg * g;
        for (const RigLimb* a : arms) {
            if (!a) continue;
            const double c = clk.cos(in.frame, a->phase);
            arm_angles(a, front ? amp * c : amp * c, front ? 0.0 : -(run ? 0.16 : 0.05) - 0.02 * c);
        }
        if (tail)
            for (int k = 0; k < tail->n; ++k)
                out.angle[tail->bone[k]] = 10 * kDeg * g * clk.sin(in.frame, -0.2 * k, 2);
        return;
    }

    // one-shots
    const Controls& c = in.ctl;
    double lift_cells = 0;
    switch (in.clip) {
        case ClipKind::Attack: {
            if (front) {
                // slam: both arms up, then down and forward with the whole body
                const double a = g * std::max(0.0, -c.reach), s = g * std::max(0.0, c.reach);
                for (const RigLimb* l : arms) arm_angles(l, 150 * kDeg * a - 25 * kDeg * s, -20 * kDeg * a);
                const double grow = 1 + 0.10 * g * std::max(0.0, c.lunge);
                out.sx = grow * (1 + 0.5 * g * c.squash);
                out.sy = grow * (1 - g * c.squash);
                out.root_dy = std::floor(0.5 + 0.06 * U * g * c.crouch);
            } else {
                out.root_du = std::floor(0.5 + 0.07 * U * g * c.lunge);
                out.root_dy = std::floor(0.5 + 0.05 * U * g * c.crouch);
                out.angle[pelvis] = 8 * kDeg * g * c.lunge;
                if (chest >= 0) out.angle[chest] = 6 * kDeg * g * c.lunge;
                if (head >= 0) out.angle[head] = -10 * kDeg * g * c.lunge;
                // the near arm punches: wind-up back and bent, strike straight forward
                const double w = g * std::max(0.0, -c.reach), s = g * std::max(0.0, c.reach);
                arm_angles(arms[1], 55 * kDeg * w - 82 * kDeg * s, -95 * kDeg * w + 4 * kDeg * s);
                arm_angles(arms[0], -25 * kDeg * (w + s), -60 * kDeg * (w + s));  // guard
            }
            break;
        }
        case ClipKind::Hurt: {
            if (front) {
                const double shrink = 1 - 0.06 * g * c.recoil;
                out.sx = shrink * (1 + 0.06 * g * c.recoil);
                out.sy = shrink * (1 - 0.06 * g * c.recoil);
                out.root_dy = std::floor(0.5 + 0.6 * g * c.shake) - std::floor(0.5 + 0.5 * g * c.recoil);
                for (const RigLimb* l : arms) arm_angles(l, 35 * kDeg * g * c.recoil, -15 * kDeg * g * c.recoil);
            } else {
                out.root_du = std::floor(0.5 - 0.05 * U * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
                out.angle[pelvis] = -10 * kDeg * g * c.recoil;
                if (chest >= 0) out.angle[chest] = -6 * kDeg * g * c.recoil;
                if (head >= 0) out.angle[head] = -14 * kDeg * g * c.recoil;
                for (const RigLimb* l : arms) arm_angles(l, -30 * kDeg * g * c.recoil, -20 * kDeg * g * c.recoil);
            }
            break;
        }
        case ClipKind::Jump: {
            lift_cells = in.jump * c.lift;
            out.root_dy = std::floor(0.5 + 0.08 * U * g * c.crouch) - std::floor(0.5 + g * lift_cells);
            out.sx = 1 + 0.5 * g * c.squash;
            out.sy = 1 - g * c.squash;
            const double up = g * std::max(0.0, c.lift);
            for (const RigLimb* l : arms)
                arm_angles(l, front ? 60 * kDeg * up : (35 * kDeg * g * c.crouch - 70 * kDeg * up), -25 * kDeg * up);
            break;
        }
        default: break;
    }
    // feet: planted on the ground while it is under them, otherwise they
    // follow the body and tuck up
    for (const RigLimb* l : legs) {
        if (!l) continue;
        double au, ay;
        ankle(l, au, ay);
        // where the foot would be if it moved with the body (output space)
        double fu, fy;
        rig_to_output(r, out, au, ay, fu, fy);
        fy -= g * c.tuck * 0.30 * L;
        const double oy = std::min(fy, ay);  // never below the ground
        const double ou = fy < ay ? fu : au + (in.clip == ClipKind::Attack && !front ? 0.0 : 0.0);
        plant(l, ou, oy, fy < ay ? 18 * kDeg * c.tuck : 0.0);
    }
    if (tail)
        for (int k = 0; k < tail->n; ++k) out.angle[tail->bone[k]] = -8 * kDeg * g * (c.lift - c.crouch + c.recoil);
}

}  // namespace spritegen
