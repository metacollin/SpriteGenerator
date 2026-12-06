// Birds: body, neck, head with a keratin beak, thin legs and toes, 3-bone
// wings and a tail fan; side / front / top views.
#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t { kBody = 1, kNeck, kHead, kBeak, kTail, kThigh, kTarsus, kToe, kHumerus, kForearm, kHand };
enum Variant : uint8_t { kSongbird, kCrow, kRaptor, kHeron, kOwl };
constexpr double kDeg = 1.0 / 360.0;

}  // namespace

void build_bird(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2);
    Rig& r = b.rig();
    const double v = gv.uniform();
    const int variant = v < .30 ? kSongbird : v < .50 ? kCrow : v < .68 ? kRaptor : v < .84 ? kHeron : kOwl;
    r.variant = static_cast<uint8_t>(variant);
    r.attack = view == View::Side ? 0 : 1;  // peck / spread the wings
    const bool heron = variant == kHeron, owl = variant == kOwl;
    const double bl = gp.range(0.34, 0.42) * (owl ? 0.9 : 1.0);       // body length
    const double rb = gp.range(0.13, 0.16) * (owl ? 1.35 : (heron ? 0.85 : 1.0));
    const double neck = heron ? gp.range(0.26, 0.32) : (owl ? 0.02 : gp.range(0.06, 0.10));
    const double head = gp.range(0.085, 0.10) * (owl ? 1.45 : 1.0);
    const double beak = heron ? gp.range(0.16, 0.20) : (variant == kRaptor || owl ? gp.range(0.05, 0.07) : gp.range(0.06, 0.10));
    const double tarsus = heron ? gp.range(0.30, 0.36) : gp.range(0.10, 0.15);
    const double wing = bl * gp.range(0.9, 1.15) * (variant == kRaptor ? 1.15 : 1.0);
    const double tail = gp.range(0.12, 0.20) * (heron ? 0.6 : 1.0);
    const double eye = gp.range(0.30, 0.38) * (owl ? 1.25 : 1.0);
    const Material beakm = Material::Keratin;

    if (view == View::Side) {
        // the body tilts up toward the head; the legs hang from its middle
        const double tilt = heron ? -0.04 : -0.07;
        const int body = b.bone(-1, tilt, bl * 0.5, kBody, 0, 0.0, 0.0);
        const int nk = b.bone(body, -0.16, std::max(0.01, neck), kNeck);
        const int hd = b.bone(nk, heron ? 0.20 : 0.21, head * 0.6, kHead);
        const int bk = b.bone(hd, heron ? 0.01 : (variant == kRaptor ? 0.06 : 0.02), beak, kBeak, 0, head * 0.6 + head * 0.55,
                              head * 0.10);
        const int tl = b.bone(body, 0.5 - 0.05, tail, kTail, 0, 0.0, -rb * 0.15);
        const int core = b.group(0, true, 0.5 * head);
        b.ellipse(body, core, 0.35, bl * 0.62, rb);
        b.cone(nk, core, 0.0, 1.0, rb * 0.55, head * 0.6);
        b.ellipse(hd, core, 1.0, head, head * 0.95);
        const int kg = b.group(0, false, 0.3 * head, 0.3 * head);
        b.cone(bk, kg, 0.0, 1.0, head * 0.38, head * 0.06, 0, beakm);
        const int tg = b.group(0, false, 0.3 * rb, 0.5 * rb);
        b.ellipse(tl, tg, 0.55, tail * 0.6, rb * 0.30, 0, 0, Material::Accent);
        b.eye(hd, head * 0.6 + head * 0.05, -head * 0.25, eye * head, 0);
        r.belly.bone = body;
        r.belly.t = 0.3;
        r.belly.off = 0.55 * rb;
        r.belly.ra = bl * 0.4;
        r.belly.rb = rb * 0.5;
        // legs: a short thigh in the body, a thin tarsus and a toe
        const auto leg = [&](int side, int layer, double phase, double back) {
            const int th = b.bone(body, 0.25 - tilt - 0.03, rb * 0.9, kThigh, 0, bl * 0.18 - back, rb * 0.2);
            const int ts = b.bone(th, 0.02, tarsus, kTarsus);
            const int to = b.bone(ts, -0.25, beak * 0.6 + 0.04, kToe);
            const int grp = b.group(layer, false, 0.2 * rb, 0.3 * rb);
            b.cone(th, grp, 0.0, 0.7, rb * 0.30, rb * 0.18);
            b.cone(ts, grp, 0.0, 1.0, rb * 0.06, rb * 0.05, 0, beakm);
            b.cone(to, grp, 0.0, 1.0, rb * 0.05, rb * 0.04, 0, beakm);
            b.limb(RigLimb::Leg, side, {th, ts, to}, phase, 1.0);
        };
        leg(-1, -1, 0.5, 0.03);
        leg(1, 0, 0.0, 0.0);
        // wings (folded along the body at rest): near over the body, far behind
        const auto wing_fn = [&](int side, int layer) {
            const int hu = b.bone(body, 0.5 + 0.03, wing * 0.30, kHumerus, 0, bl * 0.42, -rb * 0.35);
            const int fa = b.bone(hu, -0.02, wing * 0.32, kForearm);
            const int hn = b.bone(fa, 0.02, wing * 0.38, kHand);
            const int grp = b.group(layer, false, 0.3 * rb, 0.5 * rb);
            b.ellipse(hu, grp, 0.5, wing * 0.18, rb * 0.42);
            b.ellipse(fa, grp, 0.5, wing * 0.19, rb * 0.36);
            b.ellipse(hn, grp, 0.55, wing * 0.24, rb * 0.26, 0, 0, Material::Accent);
            b.limb(RigLimb::Arm, side, {hu, fa, hn}, 0.0, 1.0);
        };
        wing_fn(-1, -1);
        wing_fn(1, 1);
        r.reserve_h = wing * 0.35;  // the raised wings in flight
        return;
    }

    // front / top: a symmetric bird
    const bool top = view == View::Top;
    const int body = b.bone(-1, -0.25, bl * (top ? 0.5 : 0.45), kBody, 0, 0.0, 0.0);
    const int nk = b.bone(body, 0, std::max(0.01, top ? neck * 0.8 : neck * 0.4), kNeck);
    const int hd = b.bone(nk, 0, head * 0.6, kHead);
    const int core = b.group(0, true, 0.5 * head);
    b.ellipse(body, core, 0.45, bl * (top ? 0.55 : 0.48), rb * (top ? 0.9 : 1.05));
    b.cone(nk, core, 0.0, 1.0, rb * 0.55, head * 0.7);
    b.ellipse(hd, core, 1.0, head * (top ? 1.0 : 0.95), head * 1.05);
    r.belly.bone = body;
    r.belly.t = 0.45;
    r.belly.off = 0.0;
    r.belly.ra = bl * 0.35;
    r.belly.rb = rb * 0.55;
    if (top) {
        // seen from above: beak up front, tail fan behind, wings spread
        const int bk = b.bone(hd, 0, beak, kBeak, 0, head * 0.6 + head * 0.7, 0.0);
        const int kg = b.group(0, false, 0.3 * head, 0.3 * head);
        b.cone(bk, kg, 0.0, 1.0, head * 0.34, head * 0.06, 0, beakm);
        const int tl = b.bone(body, 0.5, tail, kTail, 0, 0.0, 0.0);
        const int tg = b.group(0, false, 0.3 * rb, 0.5 * rb);
        b.ellipse(tl, tg, 0.6, tail * 0.6, rb * 0.55, 0, 0, Material::Accent);
        b.eye(hd, head * 0.6 + head * 0.35, -0.55 * head, 0.8 * eye * head, 0);
        b.eye(hd, head * 0.6 + head * 0.35, 0.55 * head, 0.8 * eye * head, 0);
        const int hu = b.bone(body, -0.24, wing * 0.32, kHumerus, -1, bl * 0.30, -rb * 0.7);
        const int fa = b.bone(hu, 0.02, wing * 0.32, kForearm, -1);
        const int hn = b.bone(fa, 0.05, wing * 0.40, kHand, -1);
        const int grp = b.group(0, false, 0.3 * rb, 0.6 * rb);
        b.ellipse(hu, grp, 0.5, wing * 0.18, rb * 0.55);
        b.ellipse(fa, grp, 0.5, wing * 0.18, rb * 0.48);
        b.ellipse(hn, grp, 0.55, wing * 0.24, rb * 0.36, 0, 0, Material::Accent);
        b.limb(RigLimb::Arm, -1, {hu, fa, hn}, 0.0, 1.0);
    } else {
        // facing the viewer: the beak points down, legs below, wings at the sides
        const int bk = b.bone(hd, 0.5, beak * 0.7, kBeak, 0, head * 0.6 - head * 0.05, 0.0);
        const int kg = b.group(1, false, 0.3 * head, 0.3 * head);
        b.cone(bk, kg, 0.0, 1.0, head * 0.30, head * 0.05, 0, beakm);
        b.eye(hd, head * 0.6 + head * 0.15, -0.42 * head, eye * head * 0.85, 0);
        b.eye(hd, head * 0.6 + head * 0.15, 0.42 * head, eye * head * 0.85, 0);
        const int th = b.bone(body, 0.5 + 0.01, rb * 0.55, kThigh, -1, bl * 0.02, -rb * 0.40);
        const int ts = b.bone(th, -0.01, tarsus, kTarsus, -1);
        const int to = b.bone(ts, 0.0, beak * 0.4 + 0.03, kToe, -1);
        const int lg = b.group(0, false, 0.2 * rb, 0.3 * rb);
        b.cone(th, lg, 0.0, 0.7, rb * 0.28, rb * 0.16);
        b.cone(ts, lg, 0.0, 1.0, rb * 0.06, rb * 0.05, 0, beakm);
        b.ellipse(to, lg, 0.5, beak * 0.2 + 0.015, rb * 0.22, 0, 0, beakm);
        b.limb(RigLimb::Leg, -1, {th, ts, to}, 0.0, -1.0);
        // folded wings seen from the front: shorter
        const int hu = b.bone(body, 0.5 + 0.05, wing * 0.30 * 0.72, kHumerus, -1, bl * 0.40, -rb * 0.85);
        const int fa = b.bone(hu, -0.02, wing * 0.30 * 0.72, kForearm, -1);
        const int hn = b.bone(fa, 0.01, wing * 0.36 * 0.72, kHand, -1);
        const int grp = b.group(1, false, 0.3 * rb, 0.5 * rb);
        b.ellipse(hu, grp, 0.5, wing * 0.17, rb * 0.36);
        b.ellipse(fa, grp, 0.5, wing * 0.17, rb * 0.30);
        b.ellipse(hn, grp, 0.55, wing * 0.22, rb * 0.24, 0, 0, Material::Accent);
        b.limb(RigLimb::Arm, -1, {hu, fa, hn}, 0.0, 1.0);
        r.reserve_w = wing * 0.9;  // spread wings
    }
    b.mirror_pairs();
    for (RigLimb& l : r.limbs)
        if (l.side > 0 && l.kind == RigLimb::Leg) l.phase = 0.5;  // legs alternate; wings beat together
}

void drive_bird(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const View view = r.view;
    const bool side = view == View::Side, top = view == View::Top;
    const double g = in.gain, U = r.height;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.clear();
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    RigPose rest;
    rest.world = r.rest;
    if (rest.world.size() != r.bones.size()) rest_pose(r, rest);
    std::vector<const RigLimb*> legs, wings;
    int neck = -1, head = -1, tail = -1;
    for (const RigLimb& l : r.limbs) (l.kind == RigLimb::Leg ? legs : wings).push_back(&l);
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        if (r.bones[i].tag == kNeck) neck = static_cast<int>(i);
        if (r.bones[i].tag == kHead) head = static_cast<int>(i);
        if (r.bones[i].tag == kTail) tail = static_cast<int>(i);
    }
    const auto plant = [&](const RigLimb* l, double ou, double oy) {
        double su, sy;
        output_to_source(r, out, ou, oy, su, sy);
        // the toe stays flat: its rest direction (left-hand geometry)
        const BoneXf& to = rest.world[l->bone[2]];
        const double endang = detmath::atan2_turns(to.s, r.bones[l->bone[2]].side > 0 ? -to.c : to.c);
        limb_ik(r, *l, out, su, sy, true, endang);
    };
    const auto rest_ankle = [&](const RigLimb* l, double& u, double& y) {
        u = rest.world[l->bone[2]].u;
        y = rest.world[l->bone[2]].y;
    };
    // wing beat: the humerus swings, forearm and hand lag behind. Positive is
    // up (side view: a backward wing) / out and up (front view: the left
    // wing in left-hand geometry, its twin mirrored)
    const auto flap = [&](double beat, double lag1, double lag2) {
        for (const RigLimb* w : wings) {
            out.angle[w->bone[0]] += beat;
            out.angle[w->bone[1]] += lag1;
            out.angle[w->bone[2]] += lag2;
        }
    };
    if (in.loop) {
        const Clock& clk = *in.clock;
        if (in.clip == ClipKind::Idle) {
            if (!top) out.root_dy = std::floor(0.5 + 0.6 * (0.5 - 0.5 * clk.cos(in.frame)));
            if (side && head >= 0) out.angle[head] = 3 * kDeg * clk.sin(in.frame, -0.2);
            if (side && tail >= 0) out.angle[tail] = 4 * kDeg * clk.sin(in.frame, -0.3);
            if (top) flap(4 * kDeg * clk.sin(in.frame), 2 * kDeg * clk.sin(in.frame, -0.1), 2 * kDeg * clk.sin(in.frame, -0.2));
            for (const RigLimb* l : legs) {
                double u, y;
                rest_ankle(l, u, y);
                plant(l, u, y);
            }
            return;
        }
        if (in.clip == ClipKind::Run || top) {
            // flight in place: the body hovers, the wings beat (seen from the
            // front: spread out to about level, beating around it)
            const double amp = (in.clip == ClipKind::Run ? (side ? 55.0 : 28.0) : 35.0) * kDeg * g;
            const double spread = side ? 0.0 : 55.0 * kDeg * g;
            // the downstroke is shallower than the upstroke (the wing stays
            // above the feet)
            const auto beat = [&](double phi) {
                const double w = clk.sin(in.frame, phi);
                return w > 0 ? w : 0.5 * w;
            };
            flap(spread + amp * beat(0.0), -0.4 * spread + 0.6 * amp * beat(-0.12), 0.5 * amp * beat(-0.24));
            if (top) {
                // seen from above the beat foreshortens the wings
                for (const RigLimb* w : wings)
                    for (int k = 0; k < 3; ++k) {
                        if (out.stretch.empty()) out.stretch.assign(r.bones.size(), 1.0);
                        out.stretch[w->bone[k]] = 1 - 0.25 * g * (0.5 - 0.5 * clk.cos(in.frame, -0.1 * k));
                    }
                for (const RigLimb* w : wings) out.angle[w->bone[0]] = 0;
                return;
            }
            const double hover = g * std::max(1.0, std::min(in.jump * 0.8, 0.08 * m.height));
            out.root_dy = -std::floor(0.5 + hover + 0.6 * g * clk.sin(in.frame, 0.25));
            for (const RigLimb* l : legs) {  // legs tucked up
                double u, y;
                rest_ankle(l, u, y);
                double fu, fy;
                rig_to_output(r, out, u, y, fu, fy);
                plant(l, fu - 0.15 * U * (side ? 1.0 : 0.0), fy - 0.10 * U);
            }
            return;
        }
        // walk: a hop (most birds) or a stride with a head bob (herons, front views waddle)
        const bool stride = r.variant == kHeron || !side;
        if (stride) {
            const double lift = 0.10 * U * g, step = side ? 0.10 * U * g : 0.0;
            for (const RigLimb* l : legs) {
                const double ph = clk.turns(in.frame, l->phase);
                double u, y;
                rest_ankle(l, u, y);
                const double swing = ph >= 0.6 ? detmath::sin_turns(0.5 * (ph - 0.6) / 0.4) : 0.0;
                const double du = ph < 0.6 ? step * (0.5 - ph / 0.6) : step * (-0.5 + (ph - 0.6) / 0.4);
                plant(l, u + du, y - lift * swing);
            }
            if (side && neck >= 0) out.angle[neck] = 10 * kDeg * g * clk.cos(in.frame, 0.0, 2);
            if (!side) out.root_du = -std::floor(0.5 + 0.6 * g * clk.cos(in.frame, legs.empty() ? 0.0 : legs[0]->phase - 0.3));
        } else {
            const double s = clk.sin(in.frame);
            const double up = std::max(0.0, s), down = std::max(0.0, -s);
            out.root_dy = -std::floor(0.5 + 0.10 * U * g * up);
            out.sx = 1 + 0.05 * g * down;
            out.sy = 1 - 0.08 * g * down;
            for (const RigLimb* l : legs) {
                double u, y;
                rest_ankle(l, u, y);
                double fu, fy;
                rig_to_output(r, out, u, y, fu, fy);
                plant(l, u, std::min(y, fy - 0.08 * U * up));
            }
            flap(15 * kDeg * g * up, 0, 0);
        }
        return;
    }
    const Controls& c = in.ctl;
    switch (in.clip) {
        case ClipKind::Attack:
            if (side) {  // peck
                if (neck >= 0) out.angle[neck] = 30 * kDeg * g * c.reach;
                if (head >= 0) out.angle[head] = 12 * kDeg * g * c.reach;
                out.root_du = std::floor(0.5 + 0.05 * U * g * c.lunge);
                flap(25 * kDeg * g * std::max(0.0, -c.reach), 0, 0);
            } else {  // the wings spread, then the body lunges
                const double w = g * std::max(0.0, -c.reach), s = g * std::max(0.0, c.reach);
                flap(80 * kDeg * w + 20 * kDeg * s, -25 * kDeg * w, -10 * kDeg * w);
                out.sx = out.sy = 1 + 0.08 * s;
            }
            break;
        case ClipKind::Hurt:
            if (side) {
                out.root_du = std::floor(0.5 - 0.05 * U * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
                if (neck >= 0) out.angle[neck] = -14 * kDeg * g * c.recoil;
            } else {
                out.sx = out.sy = 1 - 0.06 * g * c.recoil;
            }
            flap((side ? 30.0 : 35.0) * kDeg * g * c.recoil, -10 * kDeg * g * c.recoil, 0);
            break;
        case ClipKind::Jump:
            if (top) {
                out.sx = out.sy = 1 + 0.12 * g * c.lift - 0.04 * g * c.crouch;
            } else {
                out.root_dy = std::floor(0.5 + 0.06 * U * g * c.crouch) - std::floor(0.5 + g * in.jump * c.lift);
                out.sx = 1 + 0.5 * g * c.squash;
                out.sy = 1 - g * c.squash;
            }
            flap((side ? 50.0 : 55.0) * kDeg * g * c.tuck, -15 * kDeg * g * c.tuck, -10 * kDeg * g * c.tuck);
            break;
        default: break;
    }
    if (!top)
        for (const RigLimb* l : legs) {
            double u, y;
            rest_ankle(l, u, y);
            double fu, fy;
            rig_to_output(r, out, u, y, fu, fy);
            fy -= g * c.tuck * 0.08 * U;
            plant(l, fy < y ? fu : u, std::min(fy, y));
        }
}

void bird_contacts(const Rig& r, std::vector<double>& phases) {
    phases.clear();
    for (const RigLimb& l : r.limbs)
        if (l.kind == RigLimb::Leg) phases.push_back(l.phase);
}

}  // namespace spritegen
