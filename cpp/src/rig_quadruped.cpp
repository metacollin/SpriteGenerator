// Quadruped skeleton creatures: genome, side / front / top views, and the
// driver for the game clips.
#include <algorithm>
#include <cmath>

#include "rig_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/model.hpp"
#include "spritegen/skin.hpp"

namespace spritegen {

namespace {

enum Tag : uint8_t {
    kHips = 1, kSpine, kChest, kNeck, kHead, kSnout, kJaw, kTail, kHumerus, kForearm, kForePaw, kThigh, kShin,
    kMeta, kHindPaw, kEar, kHorn, kSpike
};

enum Variant : uint8_t { kHound, kBear, kCat, kBull, kLizard, kDragon };

struct Genome {
    int variant = kHound;
    double body, rb, rhip, neck, neck_r, head_r, snout, snout_r, fore, hind, leg_r, paw;
    double tail, tail_r, tail_up;
    int tail_n;
    bool ears, horns, spikes;
    double ear_len, horn_len;
    double eye;  // eye radius / head radius
};

Genome make_genome(uint64_t seed) {
    const FeatureRng root(seed, salt("rig"));
    FeatureRng gv = root.fork(1), gp = root.fork(2), gf = root.fork(3);
    Genome g;
    const double v = gv.uniform();
    g.variant = v < .28 ? kHound : v < .46 ? kBear : v < .64 ? kCat : v < .78 ? kBull : v < .95 ? kLizard : kDragon;
    struct Range {
        double body0, body1, rb0, rb1, leg0, leg1, head0, head1, snout0, snout1, tail0, tail1;
    };
    static constexpr Range kR[] = {
        {.95, 1.10, .15, .18, .44, .52, .12, .14, .16, .21, .28, .40},  // hound
        {.85, 0.98, .22, .27, .30, .36, .14, .16, .08, .11, .06, .10},  // bear
        {.90, 1.05, .14, .17, .38, .44, .11, .13, .05, .08, .45, .60},  // cat
        {.90, 1.05, .21, .25, .38, .44, .13, .15, .10, .13, .30, .40},  // bull
        {1.0, 1.20, .12, .15, .20, .26, .11, .13, .14, .19, .70, .95},  // lizard
        {1.0, 1.15, .14, .17, .28, .34, .12, .14, .15, .20, .70, .90},  // dragon
    };
    const Range& R = kR[g.variant];
    g.body = gp.range(R.body0, R.body1);
    g.rb = gp.range(R.rb0, R.rb1);
    g.rhip = g.rb * gp.range(0.80, 0.95);
    g.fore = gp.range(R.leg0, R.leg1);
    g.hind = g.fore * gp.range(1.00, 1.08);
    g.head_r = gp.range(R.head0, R.head1);
    g.snout = gp.range(R.snout0, R.snout1);
    g.snout_r = g.head_r * gp.range(0.45, 0.6);
    g.neck = gp.range(0.16, 0.24) * (g.variant == kBear || g.variant == kBull ? 0.75 : 1.0);
    g.neck_r = g.rb * gp.range(0.55, 0.7);
    g.leg_r = g.rb * gp.range(0.32, 0.40) * (g.variant == kBear ? 1.15 : 1.0);
    g.paw = gp.range(0.07, 0.09);
    g.tail = gp.range(R.tail0, R.tail1);
    g.tail_r = g.rb * gp.range(0.18, 0.28) * (g.variant == kLizard || g.variant == kDragon ? 1.6 : 1.0);
    g.tail_up = g.variant == kCat ? gp.range(0.05, 0.12) : (g.variant == kHound ? gp.range(0.02, 0.10) : gp.range(-0.06, 0.0));
    g.eye = gp.range(0.24, 0.32);
    g.tail_n = g.variant == kBear ? 2 : 3 + gf.below(3);
    const double pe = gf.uniform(), ph = gf.uniform(), ps = gf.uniform();
    g.ears = g.variant == kCat || g.variant == kHound ? pe < 0.9 : (g.variant == kBear ? pe < 0.95 : pe < 0.2);
    g.horns = g.variant == kBull || g.variant == kDragon ? ph < 0.95 : ph < 0.06;
    g.spikes = g.variant == kDragon ? ps < 0.9 : (g.variant == kLizard ? ps < 0.35 : ps < 0.04);
    g.ear_len = g.head_r * gf.range(0.6, 0.9) * (g.variant == kBear ? 0.45 : 1.0);
    g.horn_len = g.head_r * gf.range(0.8, 1.3);
    return g;
}

}  // namespace

void build_quadruped(RigBuilder& b, uint64_t seed, View view, const Features& f) {
    (void)f;
    const Genome g = make_genome(seed);
    Rig& r = b.rig();
    r.variant = static_cast<uint8_t>(g.variant);
    r.attack = view == View::Side ? 0 : (view == View::Front ? 1 : 2);  // bite, rear up, pounce
    const bool trot = g.variant == kHound || g.variant == kCat;
    const Material horn = Material::Keratin;
    // gait phases (lateral sequence walk; trotters move diagonal pairs)
    const double ph_lh = 0.0, ph_lf = trot ? 0.5 : 0.25, ph_rh = 0.5, ph_rf = trot ? 0.0 : 0.75;

    if (view == View::Side) {
        // facing +u; the spine runs forward from the hips
        const int hips = b.bone(-1, 0.0, 0.05, kHips, 0, 0.0, 0.0);
        const int s1 = b.bone(hips, 0, g.body * 0.32, kSpine);
        const int s2 = b.bone(s1, 0, g.body * 0.32, kSpine);
        const int chest = b.bone(s2, 0, g.body * 0.31, kChest);
        const int neck = b.bone(chest, -0.11, g.neck, kNeck);
        const int head = b.bone(neck, 0.13, g.head_r * 0.5, kHead);
        const int snout = b.bone(head, 0.02, g.snout, kSnout);
        const int jaw = b.bone(head, 0.05, g.snout * 0.95, kJaw, 0, g.head_r * 0.15, g.head_r * 0.35);
        const int core = b.group(0, true, 0.5 * g.rhip);
        b.ellipse(hips, core, 0.5, g.rhip * 1.05, g.rhip);
        b.cone(s1, core, 0.0, 1.0, g.rhip * 0.95, g.rb * 0.92);
        b.cone(s2, core, 0.0, 1.0, g.rb * 0.92, g.rb);
        b.ellipse(chest, core, 0.55, g.body * 0.22, g.rb * 1.05, g.rb * 0.08);
        b.cone(neck, core, 0.0, 1.0, g.neck_r, g.neck_r * 0.85);
        b.ellipse(head, core, 1.0, g.head_r * 1.05, g.head_r);
        b.cone(snout, core, 0.1, 1.0, g.snout_r, g.snout_r * 0.75);
        const int jg = b.group(0, false, 0.4 * g.snout_r, 0.5 * g.snout_r);
        b.cone(jaw, jg, 0.15, 0.95, g.snout_r * 0.6, g.snout_r * 0.45);
        b.interior(head, core, 1.0, 1.0 + g.snout / std::max(1e-6, g.head_r * 0.5) * 0.7, g.snout_r * 0.55,
                   g.snout_r * 0.4, g.snout_r * 0.35);
        b.eye(head, g.head_r * 0.55, -0.30 * g.head_r, g.eye * g.head_r, 0);  // above the snout line
        // belly: under the middle of the body
        r.belly.bone = s2;
        r.belly.t = 0.4;
        r.belly.off = 0.55 * g.rb;
        r.belly.ra = g.body * 0.35;
        r.belly.rb = 0.45 * g.rb;
        // tail
        {
            const int grp = b.group(0, false, 0.4 * g.tail_r, 0.6 * g.rhip);
            int parent = hips;
            const int first = static_cast<int>(r.bones.size());
            for (int k = 0; k < g.tail_n; ++k) {
                const double rest = k == 0 ? 0.5 + g.tail_up : -0.03;
                const int t = b.bone(parent, rest, g.tail / g.tail_n, kTail, 0, k == 0 ? 0.0 : kBoneEnd,
                                     k == 0 ? -0.35 * g.rhip : 0.0);
                b.cone(t, grp, 0.0, 1.0, g.tail_r * (1.0 - 0.55 * k / g.tail_n),
                       g.tail_r * (1.0 - 0.55 * (k + 1.0) / g.tail_n));
                parent = t;
            }
            RigLimb tl;
            tl.kind = RigLimb::Tail;
            for (int k = 0; k < g.tail_n && k < 4; ++k) tl.bone[k] = static_cast<int16_t>(first + k);
            tl.n = std::min(g.tail_n, 4);
            r.limbs.push_back(tl);
        }
        // legs: near (+1) in the body layer, far (-1) behind and a little back
        const auto fore = [&](int side, int layer, double phase, double back) {
            const int h = b.bone(chest, 0.25 + 0.01, g.fore * 0.46, kHumerus, 0, g.body * 0.31 * 0.62 - back,
                                 0.45 * g.rb);
            const int fa = b.bone(h, 0.0, g.fore * 0.44, kForearm);
            const int pw = b.bone(fa, -0.25, g.paw, kForePaw);
            const int grp = b.group(layer, false, 0.4 * g.leg_r, 0.9 * g.leg_r);
            b.cone(h, grp, 0.0, 1.0, g.leg_r * 1.25, g.leg_r * 0.95);
            b.cone(fa, grp, 0.0, 1.0, g.leg_r * 0.95, g.leg_r * 0.75);
            b.ellipse(pw, grp, 0.45, g.paw * 0.62, g.leg_r * 0.65, g.leg_r * 0.25);
            b.limb(RigLimb::Arm, side, {h, fa, pw}, phase, -1.0);  // fore legs: elbows point back
        };
        const auto hind = [&](int side, int layer, double phase, double back) {
            const int th = b.bone(hips, 0.25 - 0.06, g.hind * 0.38, kThigh, 0, -back, 0.30 * g.rhip);
            const int sh = b.bone(th, 0.17, g.hind * 0.34, kShin);
            const int mt = b.bone(sh, -0.15, g.hind * 0.28, kMeta);
            const int pw = b.bone(mt, -0.21, g.paw, kHindPaw);
            const int grp = b.group(layer, false, 0.4 * g.leg_r, 1.0 * g.leg_r);
            b.ellipse(th, grp, 0.45, g.hind * 0.24, g.leg_r * 1.45);
            b.cone(sh, grp, 0.0, 1.0, g.leg_r * 1.0, g.leg_r * 0.72);
            b.cone(mt, grp, 0.0, 1.0, g.leg_r * 0.72, g.leg_r * 0.62);
            b.ellipse(pw, grp, 0.45, g.paw * 0.62, g.leg_r * 0.62, g.leg_r * 0.25);
            b.limb(RigLimb::Leg, side, {th, sh, mt, pw}, phase, 1.0);  // knees point forward
        };
        hind(-1, -1, ph_lh, 0.25 * g.rb);
        fore(-1, -1, ph_lf, 0.25 * g.rb);
        hind(1, 0, ph_rh, 0.0);
        fore(1, 0, ph_rf, 0.0);
        if (g.ears) {
            const int e = b.bone(head, g.variant == kBear ? -0.30 : -0.22, g.ear_len, kEar, 0, g.head_r * 0.35,
                                 -0.55 * g.head_r);
            const int grp = b.group(0, false, 0.3 * g.head_r, 0.25 * g.head_r);
            b.cone(e, grp, 0.0, 1.0, g.head_r * (g.variant == kBear ? 0.38 : 0.30), g.head_r * 0.06);
        }
        if (g.horns) {
            const int h = b.bone(head, -0.30, g.horn_len, kHorn, 0, g.head_r * 0.25, -0.70 * g.head_r);
            const int grp = b.group(0, false, 0.3 * g.head_r, 0.15 * g.head_r);
            b.cone(h, grp, 0.0, 1.0, g.head_r * 0.24, g.head_r * 0.05, 0, horn);
        }
        if (g.spikes)
            for (int k = 0; k < 3; ++k) {
                const int bone_k = k == 0 ? s1 : (k == 1 ? s2 : chest);
                const int sp = b.bone(bone_k, -0.25 - 0.03, g.rb * 0.6, kSpike, 0, g.body * 0.32 * 0.5, -0.85 * g.rb);
                const int grp = b.group(0, false, 0.2 * g.rb, 0.15 * g.rb);
                b.cone(sp, grp, 0.0, 1.0, g.rb * 0.22, g.rb * 0.04, 0, horn);
            }
        return;
    }

    if (view == View::Front) {
        // facing the viewer: the chest seen end on, fore legs in front, hind
        // legs behind (darker, a little shorter)
        const double hb = g.rb * 1.1;
        const double hr = g.head_r * 1.25;  // the head is closer: larger
        const int body = b.bone(-1, -0.25, hb, kChest, 0, 0.0, 0.0);
        const int neck = b.bone(body, 0, g.neck * 0.25, kNeck);
        const int head = b.bone(neck, 0, hr * 0.55, kHead);
        const int core = b.group(0, true, 0.5 * g.head_r);
        b.ellipse(body, core, 0.45, g.rb * 0.95, g.rb * 1.35);
        b.cone(neck, core, 0.0, 1.0, g.neck_r * 1.2, g.neck_r * 1.1);
        b.ellipse(head, core, 1.0, hr * 1.0, hr * 1.05);
        b.ellipse(head, core, 0.62, g.snout_r * 1.05, g.snout_r * 1.25, 0, 0, Material::Belly);  // the muzzle
        b.eye(head, hr * 0.55 + 0.20 * hr, -0.42 * hr, 0.85 * g.eye * hr, 0);
        b.eye(head, hr * 0.55 + 0.20 * hr, 0.42 * hr, 0.85 * g.eye * hr, 0);
        r.belly.bone = body;
        r.belly.t = 0.3;
        r.belly.off = 0.0;
        r.belly.ra = g.rb * 0.55;
        r.belly.rb = g.rb * 0.65;
        const auto fore = [&](double phase) {
            const int h = b.bone(body, 0.5 + 0.012, g.fore * 0.46, kHumerus, -1, hb * 0.35, -0.62 * g.rb);
            const int fa = b.bone(h, -0.006, g.fore * 0.44, kForearm, -1);
            const int pw = b.bone(fa, 0.0, g.paw * 0.5, kForePaw, -1);
            const int grp = b.group(0, false, 0.4 * g.leg_r, 0.9 * g.leg_r);
            b.cone(h, grp, 0.0, 1.0, g.leg_r * 1.25, g.leg_r * 0.95);
            b.cone(fa, grp, 0.0, 1.0, g.leg_r * 0.95, g.leg_r * 0.75);
            b.ellipse(pw, grp, 0.5, g.paw * 0.35, g.leg_r * 1.05);
            b.limb(RigLimb::Arm, -1, {h, fa, pw}, phase, -1.0);
        };
        const auto hind = [&](double phase) {
            const double k = 0.85;  // further away: shorter
            const int th = b.bone(body, 0.5 + 0.03, g.hind * 0.40 * k, kThigh, -1, hb * 0.1, -1.05 * g.rb);
            const int sh = b.bone(th, -0.01, g.hind * 0.32 * k, kShin, -1);
            const int mt = b.bone(sh, 0.0, g.hind * 0.24 * k, kMeta, -1);
            const int pw = b.bone(mt, 0.0, g.paw * 0.45, kHindPaw, -1);
            const int grp = b.group(-1, false, 0.4 * g.leg_r, 1.0 * g.leg_r);
            b.cone(th, grp, 0.0, 1.0, g.leg_r * 1.35, g.leg_r * 1.0);
            b.cone(sh, grp, 0.0, 1.0, g.leg_r * 1.0, g.leg_r * 0.75);
            b.cone(mt, grp, 0.0, 1.0, g.leg_r * 0.75, g.leg_r * 0.65);
            b.ellipse(pw, grp, 0.5, g.paw * 0.3, g.leg_r * 0.95);
            b.limb(RigLimb::Leg, -1, {th, sh, mt, pw}, phase, -1.0);
        };
        fore(ph_lf);
        hind(ph_lh);
        if (g.ears) {
            const int e = b.bone(head, -0.10, g.ear_len * 1.2, kEar, -1, hr * 0.85, -0.70 * hr);
            const int grp = b.group(0, false, 0.3 * g.head_r, 0.25 * g.head_r);
            b.cone(e, grp, 0.0, 1.0, hr * (g.variant == kBear ? 0.36 : 0.28), hr * 0.06);
        }
        if (g.horns) {
            const int h = b.bone(head, -0.16, g.horn_len * 1.2, kHorn, -1, hr * 0.95, -0.55 * hr);
            const int grp = b.group(0, false, 0.3 * g.head_r, 0.15 * g.head_r);
            b.cone(h, grp, 0.0, 1.0, g.head_r * 0.22, g.head_r * 0.05, 0, horn);
        }
        b.mirror_pairs();
        for (RigLimb& l : r.limbs)
            if (l.side > 0) l.phase = l.kind == RigLimb::Arm ? ph_rf : ph_rh;
        return;
    }

    // top view: the spine runs up the image, legs sprawl to the sides
    const int hips = b.bone(-1, -0.25, 0.05, kHips, 0, 0.0, 0.0);
    const int s1 = b.bone(hips, 0, g.body * 0.32, kSpine);
    const int s2 = b.bone(s1, 0, g.body * 0.32, kSpine);
    const int chest = b.bone(s2, 0, g.body * 0.31, kChest);
    const int neck = b.bone(chest, 0, g.neck * 0.8, kNeck);
    const int head = b.bone(neck, 0, g.head_r * 0.5, kHead);
    const int snout = b.bone(head, 0, g.snout, kSnout);
    const int core = b.group(0, true, 0.5 * g.rhip);
    b.ellipse(hips, core, 0.5, g.rhip * 1.0, g.rhip * 0.95);
    b.cone(s1, core, 0.0, 1.0, g.rhip * 0.9, g.rb * 0.9);
    b.cone(s2, core, 0.0, 1.0, g.rb * 0.9, g.rb * 0.95);
    b.ellipse(chest, core, 0.55, g.body * 0.2, g.rb * 0.95);
    b.cone(neck, core, 0.0, 1.0, g.neck_r * 0.9, g.neck_r * 0.8);
    b.ellipse(head, core, 1.0, g.head_r * 1.05, g.head_r * 0.95);
    b.cone(snout, core, 0.1, 1.0, g.snout_r * 0.9, g.snout_r * 0.65);
    b.eye(head, g.head_r * 0.5 + 0.15 * g.head_r, -0.55 * g.head_r, 0.8 * g.eye * g.head_r, 0);
    b.eye(head, g.head_r * 0.5 + 0.15 * g.head_r, 0.55 * g.head_r, 0.8 * g.eye * g.head_r, 0);
    {
        const int grp = b.group(0, false, 0.4 * g.tail_r, 0.6 * g.rhip);
        int parent = hips;
        const int first = static_cast<int>(r.bones.size());
        for (int k = 0; k < g.tail_n; ++k) {
            const int t = b.bone(parent, k == 0 ? 0.5 : 0.0, g.tail / g.tail_n, kTail, 0, k == 0 ? 0.0 : kBoneEnd, 0.0);
            b.cone(t, grp, 0.0, 1.0, g.tail_r * (1.0 - 0.55 * k / g.tail_n), g.tail_r * (1.0 - 0.55 * (k + 1.0) / g.tail_n));
            parent = t;
        }
        RigLimb tl;
        tl.kind = RigLimb::Tail;
        for (int k = 0; k < g.tail_n && k < 4; ++k) tl.bone[k] = static_cast<int16_t>(first + k);
        tl.n = std::min(g.tail_n, 4);
        r.limbs.push_back(tl);
    }
    const double spread = g.variant == kLizard || g.variant == kDragon ? 1.0 : 0.75;
    const auto fore = [&](double phase) {
        const int h = b.bone(chest, -0.20 * spread - 0.02, g.fore * 0.42, kHumerus, -1, g.body * 0.31 * 0.6, -0.70 * g.rb);
        const int fa = b.bone(h, 0.16, g.fore * 0.40, kForearm, -1);
        const int pw = b.bone(fa, -0.05, g.paw, kForePaw, -1);
        const int grp = b.group(-1, false, 0.4 * g.leg_r, 0.9 * g.leg_r);
        b.cone(h, grp, 0.0, 1.0, g.leg_r * 1.2, g.leg_r * 0.9);
        b.cone(fa, grp, 0.0, 1.0, g.leg_r * 0.9, g.leg_r * 0.7);
        b.ellipse(pw, grp, 0.5, g.paw * 0.6, g.leg_r * 0.75);
        b.limb(RigLimb::Arm, -1, {h, fa, pw}, phase, -1.0);
    };
    const auto hind = [&](double phase) {
        const int th = b.bone(hips, -0.30 * spread - 0.06, g.hind * 0.40, kThigh, -1, 0.0, -0.70 * g.rhip);
        const int sh = b.bone(th, -0.18, g.hind * 0.36, kShin, -1);
        const int mt = b.bone(sh, 0.08, g.hind * 0.22, kMeta, -1);
        const int pw = b.bone(mt, 0.05, g.paw, kHindPaw, -1);
        const int grp = b.group(-1, false, 0.4 * g.leg_r, 1.0 * g.leg_r);
        b.cone(th, grp, 0.0, 1.0, g.leg_r * 1.35, g.leg_r * 1.0);
        b.cone(sh, grp, 0.0, 1.0, g.leg_r * 1.0, g.leg_r * 0.75);
        b.cone(mt, grp, 0.0, 1.0, g.leg_r * 0.75, g.leg_r * 0.65);
        b.ellipse(pw, grp, 0.5, g.paw * 0.6, g.leg_r * 0.75);
        b.limb(RigLimb::Leg, -1, {th, sh, mt, pw}, phase, 1.0);
    };
    fore(ph_lf);
    hind(ph_lh);
    if (g.ears) {
        const int e = b.bone(head, -0.06, g.ear_len, kEar, -1, g.head_r * 0.2, -0.75 * g.head_r);
        const int grp = b.group(0, false, 0.3 * g.head_r, 0.25 * g.head_r);
        b.cone(e, grp, 0.0, 1.0, g.head_r * 0.3, g.head_r * 0.06);
    }
    if (g.horns) {
        const int h = b.bone(head, -0.08, g.horn_len, kHorn, -1, g.head_r * 0.35, -0.6 * g.head_r);
        const int grp = b.group(0, false, 0.3 * g.head_r, 0.15 * g.head_r);
        b.cone(h, grp, 0.0, 1.0, g.head_r * 0.22, g.head_r * 0.05, 0, horn);
    }
    b.mirror_pairs();
    for (RigLimb& l : r.limbs)
        if (l.side > 0) l.phase = l.kind == RigLimb::Arm ? ph_rf : ph_rh;
}

void quadruped_contacts(const Rig& r, std::vector<double>& phases) {
    phases.clear();
    for (const RigLimb& l : r.limbs)
        if (l.kind == RigLimb::Leg || l.kind == RigLimb::Arm) phases.push_back(l.phase);
}

namespace {
constexpr double kDeg = 1.0 / 360.0;
double ease_smooth(double x) { return x * x * (3 - 2 * x); }
}  // namespace

void drive_quadruped(const SpriteModel& m, const RigDrive& in, RigPose& out) {
    const Rig& r = m.rig;
    const View view = r.view;
    const double U = r.height;
    const double g = in.gain;
    out.angle.assign(r.bones.size(), 0.0);
    out.stretch.clear();
    out.root_du = out.root_dy = 0;
    out.sx = out.sy = 1;
    RigPose rest_ref;
    rest_ref.world = r.rest;
    if (rest_ref.world.size() != r.bones.size()) rest_pose(r, rest_ref);
    int neck = -1, head = -1, jaw = -1;
    std::vector<int> spine;
    for (std::size_t i = 0; i < r.bones.size(); ++i) {
        const uint8_t t = r.bones[i].tag;
        if (t == kNeck) neck = static_cast<int>(i);
        if (t == kHead) head = static_cast<int>(i);
        if (t == kJaw) jaw = static_cast<int>(i);
        if (t == kSpine || t == kChest) spine.push_back(static_cast<int>(i));
    }
    std::vector<const RigLimb*> legs;
    const RigLimb* tail = nullptr;
    for (const RigLimb& l : r.limbs) {
        if (l.kind == RigLimb::Tail) tail = &l;
        else legs.push_back(&l);
    }
    double L = 0;
    for (const RigLimb* l : legs) L = std::max(L, rest_ref.world[l->bone[0]].len + rest_ref.world[l->bone[1]].len);
    // places a foot (its paw's origin) at an output position
    const auto plant = [&](const RigLimb* l, double ou, double oy, double toe) {
        double su, sy;
        output_to_source(r, out, ou, oy, su, sy);
        const int end = l->bone[l->n - 1];
        if (l->n == 4) {
            // hind leg: the metatarsus keeps its rest direction (left-hand geometry)
            const BoneXf& mt = rest_ref.world[l->bone[2]];
            const double mid = detmath::atan2_turns(mt.s, r.bones[l->bone[2]].side > 0 ? -mt.c : mt.c);
            const BoneXf& pw = rest_ref.world[end];
            const double endang = detmath::atan2_turns(pw.s, r.bones[end].side > 0 ? -pw.c : pw.c) + toe;
            limb_ik4(r, *l, out, su, sy, true, endang, true, mid);
        } else {
            const BoneXf& pw = rest_ref.world[end];
            const double endang = detmath::atan2_turns(pw.s, r.bones[end].side > 0 ? -pw.c : pw.c) + toe;
            limb_ik(r, *l, out, su, sy, true, endang);
        }
    };
    const auto rest_foot = [&](const RigLimb* l, double& u, double& y) {
        const BoneXf& w = rest_ref.world[l->bone[l->n - 1]];
        u = w.u;
        y = w.y;
    };
    const bool top = view == View::Top, front = view == View::Front;

    if (in.loop) {
        const Clock& clk = *in.clock;
        if (in.clip == ClipKind::Idle) {
            const double ph = clk.turns(in.frame);
            if (!top) out.root_dy = std::floor(0.5 + 0.6 * (0.5 - 0.5 * detmath::cos_turns(ph)));
            if (!front && !top && neck >= 0) out.angle[neck] = 2.0 * kDeg * clk.sin(in.frame, -0.15);
            for (const RigLimb* l : legs) {
                double u, y;
                rest_foot(l, u, y);
                if (!top) plant(l, u, y, 0.0);
            }
            if (tail)
                for (int k = 0; k < tail->n; ++k) {
                    const double w = clk.sin(in.frame, -0.2 * k);
                    out.angle[tail->bone[k]] = (top ? 5.0 * w : 7.0 * (0.5 + 0.5 * w)) * kDeg;
                }
            return;
        }
        const bool run = in.clip == ClipKind::Run;
        const double beta = run ? 0.38 : 0.68, lift = (run ? 0.28 : 0.15) * L * g;
        const double stride = (run ? 0.85 : 0.5) * (top ? 0.55 : 1.0) * L * g;
        if (!top) {
            // the body bobs down, but never onto the ground: low bellies
            // (lizards, dragons) keep at least a cell of air
            double clear = 1e9;
            for (const Flesh& f : r.flesh) {
                if (!r.groups[f.group].core || f.interior) continue;
                const BoneXf& b = rest_ref.world[f.bone];
                const double t0 = f.t0 * b.len, t1 = f.t1 * b.len;
                const double y_a = b.y + t0 * b.s, y_b = b.y + t1 * b.s;
                const double low = f.kind == Flesh::Cone ? std::max(y_a + f.r0, y_b + f.r1)
                                                         : y_a + std::max(f.r0, f.r1);
                clear = std::min(clear, r.ground_y - low);
            }
            const double bob = std::min((run ? 0.04 : 0.02) * U * g, std::max(0.0, std::floor(clear - 1.0)));
            out.root_dy = std::floor(0.5 + bob * (0.5 + 0.5 * clk.cos(in.frame, 0.0, 2)));
        }
        if (run && !top && !front)
            for (std::size_t k = 0; k < spine.size(); ++k)  // the gallop flexes the spine
                out.angle[spine[k]] = (k == 0 ? 5.0 : -2.5) * kDeg * g * clk.sin(in.frame, 0.0);
        if (top)
            for (std::size_t k = 0; k < spine.size(); ++k)  // lizard wave
                out.angle[spine[k]] = (run ? 7.0 : 5.0) * kDeg * g * clk.sin(in.frame, -0.15 * k);
        if (!front && !top && neck >= 0) out.angle[neck] = (run ? -4.0 : 2.0) * kDeg * g * clk.cos(in.frame, 0.0, 2);
        for (const RigLimb* l : legs) {
            const double ph = clk.turns(in.frame, l->phase);
            double au, ay;
            rest_foot(l, au, ay);
            double du = 0, dy = 0, toe = 0;
            if (ph < beta) {
                const double x = ph / beta;
                if (top) dy = -stride * (0.5 - x);  // feet slide back (down the image)
                else if (!front) du = stride * (0.5 - x);
            } else {
                const double x = (ph - beta) / (1 - beta);
                const double s = detmath::sin_turns(0.5 * x);
                if (top) dy = -stride * (-0.5 + ease_smooth(x));
                else if (!front) du = stride * (-0.5 + ease_smooth(x));
                if (!top) dy -= lift * s;
                toe = top ? 0 : 10 * kDeg * s;
            }
            plant(l, au + du, ay + dy, toe);
        }
        if (tail)
            for (int k = 0; k < tail->n; ++k) {
                // side views: the tail only swings up (it may rest on the ground)
                const double w = clk.sin(in.frame, -0.18 * k, top ? 1 : 2);
                out.angle[tail->bone[k]] = (run ? 12.0 : 8.0) * kDeg * g * (top ? w : 0.5 + 0.5 * w);
            }
        return;
    }

    // one-shots
    const Controls& c = in.ctl;
    switch (in.clip) {
        case ClipKind::Attack:
            if (top) {  // pounce: toward the viewer and forward
                const double grow = 1 + 0.12 * g * std::max(0.0, c.lunge);
                out.sx = out.sy = grow;
                out.root_dy = -std::floor(0.5 + 0.06 * U * g * c.lunge);
                if (neck >= 0) {
                    out.stretch.assign(r.bones.size(), 1.0);
                    out.stretch[neck] = 1 + 0.3 * g * std::max(0.0, c.reach);
                }
            } else if (front) {  // rear up, then slam down
                const double up = g * std::max(0.0, -c.reach), slam = g * std::max(0.0, c.reach);
                out.root_dy = -std::floor(0.5 + 0.10 * U * up);
                const double grow = 1 + 0.10 * slam;
                out.sx = grow * (1 + 0.5 * g * c.squash);
                out.sy = grow * (1 - g * c.squash);
                for (const RigLimb* l : legs)
                    if (l->kind == RigLimb::Arm) {
                        out.angle[l->bone[0]] += 70 * kDeg * up;
                        out.angle[l->bone[1]] += -40 * kDeg * up;
                    }
            } else {  // bite: head forward and down, jaw open, the body follows
                out.root_du = std::floor(0.5 + 0.06 * U * g * c.lunge);
                out.root_dy = std::floor(0.5 + 0.04 * U * g * c.crouch);
                if (neck >= 0) out.angle[neck] = 16 * kDeg * g * c.reach;
                if (head >= 0) out.angle[head] = -6 * kDeg * g * c.reach;
                if (jaw >= 0) out.angle[jaw] = 24 * kDeg * g * std::max(0.0, c.jaw);
            }
            break;
        case ClipKind::Hurt:
            if (top || front) {
                const double shrink = 1 - 0.06 * g * c.recoil;
                out.sx = shrink * (1 + 0.05 * g * c.recoil);
                out.sy = shrink * (1 - 0.05 * g * c.recoil);
                out.root_dy = std::floor(0.5 + 0.6 * g * c.shake) - (top ? 0.0 : std::floor(0.5 + 0.5 * g * c.recoil));
            } else {
                out.root_du = std::floor(0.5 - 0.05 * U * g * c.recoil) + std::floor(0.5 + 0.6 * g * c.shake);
                if (neck >= 0) out.angle[neck] = -14 * kDeg * g * c.recoil;
                if (jaw >= 0) out.angle[jaw] = 10 * kDeg * g * c.recoil;
            }
            break;
        case ClipKind::Jump:
            if (top) {
                const double grow = 1 + 0.14 * g * c.lift - 0.05 * g * c.crouch;
                out.sx = out.sy = grow;
            } else {
                out.root_dy = std::floor(0.5 + 0.07 * U * g * c.crouch) - std::floor(0.5 + g * in.jump * c.lift);
                out.sx = 1 + 0.5 * g * c.squash;
                out.sy = 1 - g * c.squash;
                if (!front && neck >= 0) out.angle[neck] = -8 * kDeg * g * c.lift;
            }
            break;
        default: break;
    }
    // feet: planted while the ground is under them, else they follow the body (tucked)
    if (!top)
        for (const RigLimb* l : legs) {
            double au, ay;
            rest_foot(l, au, ay);
            double fu, fy;
            rig_to_output(r, out, au, ay, fu, fy);
            fy -= g * c.tuck * 0.30 * L;
            if (front && in.clip == ClipKind::Attack && l->kind == RigLimb::Arm && c.reach < 0) continue;  // reared
            const double oy = std::min(fy, ay);
            plant(l, fy < ay ? fu : au, oy, 0.0);
        }
    if (tail && !r.symmetric)  // (symmetric views keep the centre bones straight)
        for (int k = 0; k < tail->n; ++k) out.angle[tail->bone[k]] = -6 * kDeg * g * (c.lift - c.crouch + c.recoil);
}

}  // namespace spritegen
