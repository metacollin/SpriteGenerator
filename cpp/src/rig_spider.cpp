// Spiders: cephalothorax, abdomen, keratin chelicerae and eight 3-segment
// legs (mostly 1-cell lines); top / side / front views and a tetrapod gait.
#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t { kCeph = 1, kAbdomen, kFang, kFemur, kTibia, kTarsus, kMark };
enum Variant : uint8_t { kWolf, kTarantula, kLongLeg };
constexpr double kDeg = 1.0 / 360.0;

}  // namespace

void build_spider(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2);
    Rig& r = b.rig();
    const double v = gv.uniform();
    const int variant = v < .45 ? kWolf : v < .80 ? kTarantula : kLongLeg;
    r.variant = static_cast<uint8_t>(variant);
    r.attack = 0;
    const double rc = gp.range(0.10, 0.13) * (variant == kLongLeg ? 0.75 : 1.0);  // cephalothorax
    const double ra = rc * gp.range(1.2, 1.8);                                      // abdomen
    const double legk = variant == kLongLeg ? gp.range(1.7, 2.0) : gp.range(0.95, 1.15);
    const double femur = 0.16 * legk, tibia = 0.17 * legk, tars = 0.10 * legk;
    const double leg_r = variant == kTarantula ? gp.range(0.026, 0.032) : gp.range(0.010, 0.016);
    const bool hourglass = gv.chance(0.45);
    const double eye = gp.range(0.22, 0.30);
    const Material fang = Material::Keratin;
    // the leg pairs, front to back: tetrapod gait (L1 R2 L3 R4 / R1 L2 R3 L4)
    static constexpr double kHip[4] = {35, 70, 110, 145};
    const auto phase_of = [](int pair, int side) { return ((pair + (side > 0 ? 1 : 0)) % 2) * 0.5; };

    if (view == View::Side) {
        // facing +u: abdomen behind, legs with their knees up
        const int ceph = b.bone(-1, 0.0, rc * 1.4, kCeph, 0, 0.0, 0.0);
        const int abd = b.bone(ceph, 0.5 - 0.04, ra * 1.6, kAbdomen, 0, 0.0, 0.0);
        const int core = b.group(0, true, 0.5 * rc);
        b.ellipse(ceph, core, 0.55, rc * 1.05, rc * 0.80);
        b.ellipse(abd, core, 0.62, ra * 1.0, ra * 0.85);
        if (hourglass) b.ellipse(abd, core, 0.62, ra * 0.30, ra * 0.12, -ra * 0.70, 0, Material::Accent);
        const int fg = b.bone(ceph, 0.22, rc * 0.7, kFang, 0, rc * 1.25, rc * 0.25);
        const int fgg = b.group(0, false, 0.2 * rc, 0.2 * rc);
        b.cone(fg, fgg, 0.0, 1.0, rc * 0.22, rc * 0.06, 0, fang);
        b.eye(ceph, rc * 1.2, -rc * 0.35, eye * rc, 0);
        for (int pair = 0; pair < 4; ++pair)
            for (int side = -1; side <= 1; side += 2) {
                // knees high, feet fanned: front feet forward, rear feet back
                const double a = -(55.0 + 23.0 * pair) * kDeg;  // femur: up and out
                const double t = (50.0 + 27.0 * pair) * kDeg;   // tibia: down and out
                const double far = side < 0 ? 1.0 : 0.0;
                const int fm = b.bone(ceph, a, femur, kFemur, 0, rc * (1.15 - 0.32 * pair) - far * rc * 0.12, rc * 0.15);
                const int tb = b.bone(fm, t - a, tibia, kTibia);
                const int ts = b.bone(tb, (pair < 2 ? -6.0 : 6.0) * kDeg, tars, kTarsus);
                const int grp = b.group(side > 0 ? 1 : -1, false, 0.2 * rc, 0.4 * leg_r + 0.02);
                b.cone(fm, grp, 0.0, 1.0, leg_r * 1.2, leg_r);
                b.cone(tb, grp, 0.0, 1.0, leg_r, leg_r * 0.8);
                b.cone(ts, grp, 0.0, 1.0, leg_r * 0.8, leg_r * 0.6);
                b.limb(RigLimb::Leg, side, {fm, tb, ts}, phase_of(pair, side), pair < 2 ? 1.0 : -1.0);
            }
        r.belly.bone = abd;
        r.belly.t = 0.6;
        r.belly.off = 0.5 * ra;
        r.belly.ra = ra * 0.7;
        r.belly.rb = ra * 0.4;
        return;
    }
    if (view == View::Top) {
        const int ceph = b.bone(-1, -0.25, rc * 1.4, kCeph, 0, 0.0, 0.0);
        const int abd = b.bone(ceph, 0.5, ra * 1.8, kAbdomen, 0, 0.0, 0.0);
        const int core = b.group(0, true, 0.5 * rc);
        b.ellipse(ceph, core, 0.5, rc * 1.05, rc * 0.92);
        b.ellipse(abd, core, 0.62, ra * 1.05, ra * 0.85);
        if (hourglass) {
            b.ellipse(abd, core, 0.45, ra * 0.25, ra * 0.16, 0, 0, Material::Accent);
            b.ellipse(abd, core, 0.80, ra * 0.25, ra * 0.16, 0, 0, Material::Accent);
        }
        const int fg = b.bone(ceph, -0.02, rc * 0.6, kFang, -1, rc * 1.3, -rc * 0.25);
        const int fgg = b.group(0, false, 0.2 * rc, 0.2 * rc);
        b.cone(fg, fgg, 0.0, 1.0, rc * 0.20, rc * 0.06, 0, fang);
        b.eye(ceph, rc * 1.2, -rc * 0.3, eye * rc * 0.8, 0);
        b.eye(ceph, rc * 1.2, rc * 0.3, eye * rc * 0.8, 0);
        for (int pair = 0; pair < 4; ++pair) {
            const double hip = kHip[pair] * kDeg;  // from the front, toward the left
            const double fwd = pair < 2 ? 1.0 : -1.0;
            const int fm = b.bone(ceph, -hip, femur, kFemur, -1, rc * (0.95 - 0.30 * pair), -rc * 0.7);
            const int tb = b.bone(fm, -0.05 * fwd, tibia, kTibia, -1);
            const int ts = b.bone(tb, 0.06 * fwd, tars, kTarsus, -1);
            const int grp = b.group(-1, false, 0.2 * rc, 0.4 * leg_r + 0.02);
            b.cone(fm, grp, 0.0, 1.0, leg_r * 1.2, leg_r);
            b.cone(tb, grp, 0.0, 1.0, leg_r, leg_r * 0.8);
            b.cone(ts, grp, 0.0, 1.0, leg_r * 0.8, leg_r * 0.6);
            b.limb(RigLimb::Leg, -1, {fm, tb, ts}, phase_of(pair, -1), 1.0);
        }
        b.mirror_pairs();
        for (RigLimb& l : r.limbs)
            if (l.side > 0) {
                const int pair = static_cast<int>(&l - &r.limbs[0]) - 4;
                l.phase = phase_of(pair, 1);
            }
        return;
    }
    // front view: the cephalothorax faces the viewer, legs radiate to the sides
    const int ceph = b.bone(-1, -0.25, rc * 1.2, kCeph, 0, 0.0, 0.0);
    const int abd = b.bone(ceph, 0, ra * 0.9, kAbdomen, 0, kBoneEnd, 0.0);
    const int core = b.group(0, true, 0.5 * rc);
    b.ellipse(abd, core, 0.6, ra * 0.85, ra * 1.0);  // behind and above
    b.ellipse(ceph, core, 0.45, rc * 1.0, rc * 1.1);
    const int fg = b.bone(ceph, 0.5 + 0.03, rc * 0.7, kFang, -1, rc * 0.3, -rc * 0.32);
    const int fgg = b.group(1, false, 0.2 * rc, 0.2 * rc);
    b.cone(fg, fgg, 0.0, 1.0, rc * 0.22, rc * 0.06, 0, fang);
    b.eye(ceph, rc * 0.75, -rc * 0.38, eye * rc * 1.1, 0);  // two big eyes
    b.eye(ceph, rc * 0.75, rc * 0.38, eye * rc * 1.1, 0);
    b.eye(ceph, rc * 1.05, -rc * 0.62, eye * rc * 0.45, 0);  // and beads
    b.eye(ceph, rc * 1.05, rc * 0.62, eye * rc * 0.45, 0);
    for (int pair = 0; pair < 4; ++pair) {
        // knees up and out, feet down at the sides
        const int fm = b.bone(ceph, -0.33 + 0.035 * pair, femur * (1.0 - 0.06 * pair), kFemur, -1,
                              rc * (0.55 - 0.08 * pair), -rc * 0.8);
        const int tb = b.bone(fm, -0.30 + 0.02 * pair, tibia, kTibia, -1);
        const int ts = b.bone(tb, -0.05, tars, kTarsus, -1);
        const int grp = b.group(pair < 2 ? 0 : -1, false, 0.2 * rc, 0.4 * leg_r + 0.02);
        b.cone(fm, grp, 0.0, 1.0, leg_r * 1.2, leg_r);
        b.cone(tb, grp, 0.0, 1.0, leg_r, leg_r * 0.8);
        b.cone(ts, grp, 0.0, 1.0, leg_r * 0.8, leg_r * 0.6);
        b.limb(RigLimb::Leg, -1, {fm, tb, ts}, phase_of(pair, -1), 1.0);
    }
    b.mirror_pairs();
    for (RigLimb& l : r.limbs)
        if (l.side > 0) {
            const int pair = static_cast<int>(&l - &r.limbs[0]) - 4;
            l.phase = phase_of(pair, 1);
        }
    r.belly.bone = -1;
}

void drive_spider(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const View view = r.view;
    const bool top = view == View::Top;
    const double g = in.gain, U = r.height;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.clear();
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    RigPose rest;
    rest.world = r.rest;
    if (rest.world.size() != r.bones.size()) rest_pose(r, rest);
    std::vector<const RigLimb*> legs;
    std::vector<int> fangs;
    for (const RigLimb& l : r.limbs) legs.push_back(&l);
    for (std::size_t i = 0; i < r.bones.size(); ++i)
        if (r.bones[i].tag == kFang) fangs.push_back(static_cast<int>(i));
    const auto pair_of = [&](const RigLimb* l) {
        const int k = static_cast<int>(l - &r.limbs[0]);
        return view == View::Side ? k / 2 : k % 4;
    };
    if (in.loop) {
        const Clock& clk = *in.clock;
        const bool idle = in.clip == ClipKind::Idle, run = in.clip == ClipKind::Run;
        if (idle) {
            out.root_dy = top ? 0.0 : std::floor(0.5 + 0.6 * (0.5 - 0.5 * clk.cos(in.frame)));
            for (const RigLimb* l : legs) {
                const int pair = pair_of(l);
                if (pair == 0) out.angle[l->bone[0]] = 4 * kDeg * clk.sin(in.frame, 0.25);  // feelers
                // body bob: the knees take it up
                if (!top) out.angle[l->bone[1]] = -2 * kDeg * clk.cos(in.frame);
            }
            return;
        }
        // tetrapod gait: legs swing forward in the air, push back on the ground
        const double beta = 0.55;
        if (!top) out.root_dy = std::floor(0.5 + 0.4 * g * (0.5 - 0.5 * clk.cos(in.frame, 0.0, 2)));
        const double swing = (run ? 20.0 : 14.0) * kDeg * g, lift = (run ? 0.10 : 0.06) * U * g;
        const double stride = (run ? 0.14 : 0.09) * U * g;
        for (const RigLimb* l : legs) {
            const double ph = clk.turns(in.frame, l->phase);
            const double fwd = pair_of(l) < 2 ? 1.0 : -1.0;
            double x01, up;  // stride position (+1/2 front .. -1/2 back), lift
            if (ph < beta) {
                x01 = 0.5 - ph / beta;
                up = 0;
            } else {
                const double x = (ph - beta) / (1 - beta);
                x01 = -0.5 + x * x * (3 - 2 * x);
                up = detmath::sin_turns(0.5 * x);
            }
            if (top) {
                out.angle[l->bone[0]] = -swing * x01;  // forward swing in the image plane
                out.angle[l->bone[1]] = 0.3 * fwd * swing * up;
                continue;
            }
            // side / front: the foot tip slides on the ground, lifts in the air
            const BoneXf& ts = rest.world[l->bone[2]];
            const double tip_u = ts.u + ts.len * ts.c, tip_y = ts.y + ts.len * ts.s;
            const double du = view == View::Side ? stride * x01 : 0.0;
            double su, sy;
            output_to_source(r, out, tip_u + du - ts.len * ts.c, tip_y - lift * up - ts.len * ts.s, su, sy);
            const double end = detmath::atan2_turns(ts.s, r.bones[l->bone[2]].side > 0 ? -ts.c : ts.c);
            limb_ik(r, *l, out, su, sy, true, end);
        }
        return;
    }
    const Controls& c = in.ctl;
    const double w = g * std::max(0.0, -c.reach), s = g * std::max(0.0, c.reach);
    switch (in.clip) {
        case ClipKind::Attack:
            // the front legs rise, the fangs strike
            for (const RigLimb* l : legs)
                if (pair_of(l) == 0) {
                    out.angle[l->bone[0]] = top ? 25 * kDeg * w - 10 * kDeg * s : -35 * kDeg * w + 10 * kDeg * s;
                    out.angle[l->bone[1]] = -20 * kDeg * w;
                }
            for (int fg : fangs) out.angle[fg] = 25 * kDeg * s - 10 * kDeg * w;
            if (top) out.sx = out.sy = 1 + 0.08 * s;
            else if (view == View::Side) out.root_du = std::floor(0.5 + 0.05 * U * g * c.lunge);
            else out.sx = out.sy = 1 + 0.08 * s;
            break;
        case ClipKind::Hurt:
            for (const RigLimb* l : legs) out.angle[l->bone[1]] = -18 * kDeg * g * c.recoil;  // legs curl
            if (view == View::Side) out.root_du = std::floor(0.5 - 0.04 * U * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
            else out.sx = out.sy = 1 - 0.06 * g * c.recoil;
            break;
        case ClipKind::Jump:
            if (top) {
                out.sx = out.sy = 1 + 0.12 * g * c.lift - 0.04 * g * c.crouch;
            } else {
                out.root_dy = std::floor(0.5 + 0.06 * U * g * c.crouch) - std::floor(0.5 + g * in.jump * c.lift);
                out.sx = 1 + 0.5 * g * c.squash;
                out.sy = 1 - g * c.squash;
            }
            for (const RigLimb* l : legs) out.angle[l->bone[1]] = -14 * kDeg * g * c.tuck;
            break;
        default: break;
    }
}

void spider_contacts(const Rig& r, std::vector<double>& phases) {
    phases.clear();
    if (!r.limbs.empty()) phases.push_back(r.limbs[0].phase);
    if (r.limbs.size() > 1) phases.push_back(r.limbs[1].phase);
}

}  // namespace spritegen
