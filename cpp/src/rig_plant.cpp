// Plant creatures (front view): a pot or root legs, a stalk, leaf pairs and
// a head (flytrap, bulb, tulip, sunflower).
#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t { kPot = 1, kStalk, kHead, kJawUp, kJawDown, kLeaf, kPetal, kRoot, kRootShin, kRootFoot, kTooth };
enum Variant : uint8_t { kFlytrap, kBulb, kTulip, kSunflower };
constexpr double kDeg = 1.0 / 360.0;

}  // namespace

void build_plant(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)view;
    (void)f;
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2);
    Rig& r = b.rig();
    const double v = gv.uniform();
    const int variant = v < .35 ? kFlytrap : v < .55 ? kBulb : v < .80 ? kTulip : kSunflower;
    const bool pot = gv.chance(0.6);
    r.variant = static_cast<uint8_t>(variant * 2 + (pot ? 0 : 1));
    r.attack = variant == kFlytrap ? 1 : 0;  // snap / lunge
    const int segs = 3 + gp.below(3);
    const double stalk = gp.range(0.32, 0.42), stalk_r = gp.range(0.035, 0.05);
    const double head = gp.range(0.15, 0.19) * (variant == kSunflower ? 1.1 : 1.0);
    const int pairs = 1 + gp.below(3);
    const double leaf = gp.range(0.12, 0.18);
    const double base_h = pot ? gp.range(0.16, 0.20) : gp.range(0.18, 0.24);

    // the base: a pot (keratin clay) or two root legs
    const int base = b.bone(-1, -0.25, base_h, kPot, 0, 0.0, 0.0);
    const int core = b.group(0, true, 0.5 * stalk_r);
    if (pot) {
        const int pg = b.group(1, false, 0.3 * base_h, 0.3 * base_h);
        b.cone(base, pg, 0.15, 0.85, base_h * 0.55, base_h * 0.75, 0, Material::Keratin);
        b.ellipse(base, pg, 0.92, base_h * 0.14, base_h * 0.85, 0, 0, Material::Keratin);  // the rim
    } else {
        b.ellipse(base, core, 0.85, base_h * 0.30, stalk_r * 2.2);  // the root crown
        const int t = b.bone(base, 0.5 + 0.04, base_h * 0.55, kRoot, -1, base_h * 0.75, -stalk_r * 1.4);
        const int s = b.bone(t, -0.06, base_h * 0.50, kRootShin, -1);
        const int ft = b.bone(s, 0.04, base_h * 0.22, kRootFoot, -1);
        const int lg = b.group(0, false, 0.3 * stalk_r, 0.8 * stalk_r);
        b.cone(t, lg, 0.0, 1.0, stalk_r * 0.95, stalk_r * 0.75);
        b.cone(s, lg, 0.0, 1.0, stalk_r * 0.75, stalk_r * 0.6);
        b.ellipse(ft, lg, 0.6, base_h * 0.16, stalk_r * 1.3);
        b.limb(RigLimb::Leg, -1, {t, s, ft}, 0.0, -1.0);
    }
    // the stalk
    int top = base;
    std::vector<int> stem;
    for (int k = 0; k < segs; ++k) {
        top = b.bone(top, 0, stalk / segs, kStalk);
        stem.push_back(top);
        const double r0 = stalk_r * (1.0 - 0.25 * k / segs), r1 = stalk_r * (1.0 - 0.25 * (k + 1.0) / segs);
        b.cone(top, core, 0.0, 1.0, r0, r1);
    }
    // leaves: pairs along the stalk (the lowest pair in front)
    for (int p = 0; p < pairs; ++p) {
        const int at = stem[std::min<int>(segs - 1, p * segs / std::max(1, pairs + 1) + (pairs == 1 ? 0 : 0))];
        const int lf = b.bone(at, -0.10 - 0.03 * p, leaf * (1.0 - 0.15 * p), kLeaf, -1, stalk / segs * 0.4, -stalk_r * 0.6);
        const int lg = b.group(p == 0 ? 1 : -1, false, 0.3 * leaf * 0.2, 0.3 * stalk_r);
        b.ellipse(lf, lg, 0.55, leaf * 0.55 * (1.0 - 0.15 * p), leaf * 0.22, 0, 0, Material::Belly);
    }
    // the head
    const int hd = b.bone(top, 0, head * 0.6, kHead);
    switch (variant) {
        case kFlytrap: {
            // two lobes that open: the mouth and the teeth show between them
            const int up = b.bone(hd, 0, head * 0.45, kJawUp);
            const int dn = b.bone(hd, 0.5, head * 0.25, kJawDown, 0, head * 0.6, 0.0);
            b.ellipse(up, core, 1.0, head * 0.42, head * 1.0);
            b.ellipse(dn, core, 1.0, head * 0.34, head * 0.9);
            b.interior(hd, core, 0.75, 1.0, head * 0.40, head * 0.40, 0.0);
            {
                const int t = b.bone(up, 0.5, head * 0.22, kTooth, -1, head * 0.10, -head * 0.55);
                const int tg = b.group(0, false, 0.1 * head, 0.1 * head);
                b.cone(t, tg, 0.0, 1.0, head * 0.08, head * 0.02, 0, Material::Keratin);
            }
            break;
        }
        case kBulb:
            b.ellipse(hd, core, 1.0, head * 1.0, head * 0.95);
            break;
        case kTulip:
        case kSunflower: {
            // petals behind (tulip: a cup; sunflower: a ring), a face in front
            const int n = variant == kTulip ? 3 : 6;
            for (int k = 0; k < n; ++k) {
                const double a = variant == kTulip ? (-0.06 - 0.07 * k) : (-0.02 - 0.075 * k);
                const int pt = b.bone(hd, a, head * (variant == kTulip ? 0.95 : 1.15), kPetal, -1, head * 0.6, 0.0);
                const int pg = b.group(-1, false, 0.2 * head, 0.3 * head);
                b.ellipse(pt, pg, 0.65, head * (variant == kTulip ? 0.45 : 0.38), head * 0.30, 0, 0, Material::Accent);
            }
            if (variant == kTulip) {
                const int pt = b.bone(hd, 0, head * 0.95, kPetal, 0, head * 0.6, 0.0);
                const int pg = b.group(-1, false, 0.2 * head, 0.3 * head);
                b.ellipse(pt, pg, 0.65, head * 0.45, head * 0.30, 0, 0, Material::Accent);
            }
            b.ellipse(hd, core, 1.0, head * 0.75, head * 0.75, 0, 0, variant == kSunflower ? Material::Hole : Material::Body);
            break;
        }
    }
    r.belly.bone = -1;
    b.mirror_pairs();
    for (RigLimb& l : r.limbs)
        if (l.side > 0) l.phase = 0.5;
}

void drive_plant(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const double g = in.gain, U = r.height;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.assign(r.bones.size(), 1.0);
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    RigPose rest;
    rest.world = r.rest;
    if (rest.world.size() != r.bones.size()) rest_pose(r, rest);
    std::vector<const RigLimb*> legs;
    for (const RigLimb& l : r.limbs)
        if (l.kind == RigLimb::Leg) legs.push_back(&l);
    std::vector<int> stem, leaves, petals;
    int up = -1, dn = -1;
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        const uint8_t t = r.bones[i].tag;
        if (t == kStalk) stem.push_back(static_cast<int>(i));
        if (t == kLeaf) leaves.push_back(static_cast<int>(i));
        if (t == kPetal) petals.push_back(static_cast<int>(i));
        if (t == kJawUp) up = static_cast<int>(i);
        if (t == kJawDown) dn = static_cast<int>(i);
    }
    const auto plant_feet = [&](double lift_l, double lift_r) {
        for (const RigLimb* l : legs) {
            const BoneXf& w = rest.world[l->bone[2]];
            double su, sy;
            output_to_source(r, out, w.u, w.y - (l->side > 0 ? lift_r : lift_l), su, sy);
            const double end = detmath::atan2_turns(w.s, r.bones[l->bone[2]].side > 0 ? -w.c : w.c);
            limb_ik(r, *l, out, su, sy, true, end);
        }
    };
    if (in.loop) {
        const Clock& clk = *in.clock;
        if (in.clip == ClipKind::Idle) {
            // a gentle sway, leaves flutter
            for (std::size_t k = 0; k < stem.size(); ++k) out.angle[stem[k]] = 1.5 * kDeg * clk.sin(in.frame, -0.1 * k);
            for (int lf : leaves) out.angle[lf] = 5 * kDeg * clk.sin(in.frame, -0.3);
            plant_feet(0, 0);
            return;
        }
        const bool run = in.clip == ClipKind::Run;
        if (legs.empty()) {
            // the pot hops: up in the first half, a squash in the second
            const double s = clk.sin(in.frame);
            const double upm = std::max(0.0, s), down = std::max(0.0, -s);
            out.root_dy = -std::floor(0.5 + (run ? 0.12 : 0.08) * U * g * upm);
            out.sx = 1 + 0.08 * g * down;
            out.sy = 1 - 0.10 * g * down;
            for (int lf : leaves) out.angle[lf] = -12 * kDeg * g * upm;
        } else {
            // root legs walk like a biped seen from the front
            const double lift = (run ? 0.16 : 0.10) * U * g;
            double ll = 0, lr = 0;
            for (const RigLimb* l : legs) {
                const double ph = clk.turns(in.frame, l->phase);
                const double sw = ph >= 0.6 ? detmath::sin_turns(0.5 * (ph - 0.6) / 0.4) : 0.0;
                (l->side > 0 ? lr : ll) = lift * sw;
            }
            out.root_du = -std::floor(0.5 + 0.6 * g * clk.cos(in.frame, legs[0]->phase - 0.3));
            plant_feet(ll, lr);
            for (int lf : leaves) out.angle[lf] = 6 * kDeg * g * clk.cos(in.frame, 0.0, 2);
        }
        return;
    }
    const Controls& c = in.ctl;
    switch (in.clip) {
        case ClipKind::Attack: {
            // the stalk lunges toward the viewer; a flytrap snaps
            const double s = g * std::max(0.0, c.lunge);
            out.sx = out.sy = 1 + 0.10 * s;
            for (int k : stem) out.stretch[k] = 1 + 0.25 * s - 0.15 * g * std::max(0.0, -c.lunge);
            if (up >= 0) out.stretch[up] = 1 + 0.9 * g * std::max(0.0, c.jaw);
            if (dn >= 0) out.stretch[dn] = 1 + 0.9 * g * std::max(0.0, c.jaw);
            break;
        }
        case ClipKind::Hurt:
            out.sx = out.sy = 1 - 0.06 * g * c.recoil;
            for (int k : stem) out.stretch[k] = 1 - 0.12 * g * c.recoil;
            for (int lf : leaves) out.angle[lf] = 18 * kDeg * g * c.recoil;  // droop
            break;
        case ClipKind::Jump:
            out.root_dy = std::floor(0.5 + 0.05 * U * g * c.crouch) - std::floor(0.5 + g * in.jump * c.lift);
            out.sx = 1 + 0.5 * g * c.squash;
            out.sy = 1 - g * c.squash;
            for (int lf : leaves) out.angle[lf] = -16 * kDeg * g * c.tuck;
            break;
        default: break;
    }
    if (!legs.empty()) {
        // root feet: planted unless the plant is in the air
        double lift = 0;
        for (const RigLimb* l : legs) {
            const BoneXf& w = rest.world[l->bone[2]];
            double fu, fy;
            rig_to_output(r, out, w.u, w.y, fu, fy);
            lift = std::max(lift, w.y - fy);
        }
        plant_feet(lift + g * c.tuck * 0.06 * U, lift + g * c.tuck * 0.06 * U);
    }
    (void)petals;
}

void plant_contacts(const Rig& r, std::vector<double>& phases) {
    phases.clear();
    for (const RigLimb& l : r.limbs)
        if (l.kind == RigLimb::Leg) phases.push_back(l.phase);
}

}  // namespace spritegen
