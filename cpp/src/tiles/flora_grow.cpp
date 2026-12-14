// Tile generator: plants as records (see flora.hpp): growing the skeleton of
// an individual.
//
// The growth is strict where the record says so (order 1): whorls at even
// steps up the stem, arms at even angles around it, forks by one angle and
// one shrink. The individual's seed moves what a record leaves open: where in
// the range of heights it stands (and with that all its sizes), the phase of
// its arms around the stem, which way it leans or bows, a small bend, which
// arm is a little longer. The lower the order, the more the seed moves the
// rest too: the steps, the angles, the lengths, how each arm leaves the stem;
// at order 0 the plant is a tangle. (What the order moves is drawn from a
// stream of its own: a strict plant is the same whatever is asked of the
// others.)
//
// A limb is as thick as what it carries: the arms of a wheel share the cross-
// section of the stem below them, an arm up the stem takes its share of what
// the stem carries from there on, the two arms of a fork share their parent's.
// No limb is thinner than a pixel on tiles of 16 pixels.
#include <algorithm>
#include <cmath>

#include "flora_internal.hpp"
#include "spritegen/detmath.hpp"

namespace spritegen::tiles::detail {

namespace {

const double kThin = 1.0 / 32;  // half a limb's least thickness: a pixel across on tiles of 16
const double kStep = 1.0 / 20;  // the nodes of a limb lie about this far apart
// Of several stems from one foot, the first is the tallest; the others are clearly shorter, each by another measure.
const double kStemTall[9] = {1.0, 0.74, 0.88, 0.64, 0.82, 0.70, 0.93, 0.78, 0.67};

// What the seed moves where the order is not strict: for a key a number from -1 to 1, times how wild the plant is.
struct Wild {
    FeatureRng r;
    double by = 0;  // 0 strict, to 1 wild
    double operator()(uint64_t key) const {
        if (by <= 0) return 0.0;
        FeatureRng rk = r.fork(key);
        const double u = rk.range(-1.0, 1.0);
        return u * by;
    }
    Wild of(uint64_t key) const { return Wild{r.fork(key), by}; }
};

double dist(const P3& a, const P3& b) {
    const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void measure(Limb& l) {
    l.length = 0;
    for (std::size_t k = 1; k < l.path.size(); ++k) l.length += dist(l.path[k - 1].p, l.path[k].p);
}

// A point of a limb at a share of its nodes.
LimbNode node_at(const Limb& l, double t) {
    const double at = std::clamp(t, 0.0, 1.0) * static_cast<double>(l.path.size() - 1);
    const std::size_t k = std::min(l.path.size() - 2, static_cast<std::size_t>(at));
    const double f = at - static_cast<double>(k);
    const LimbNode &a = l.path[k], &b = l.path[k + 1];
    return LimbNode{P3{a.p.x + (b.p.x - a.p.x) * f, a.p.y + (b.p.y - a.p.y) * f, a.p.z + (b.p.z - a.p.z) * f}, a.r + (b.r - a.r) * f};
}

// A point of a limb at a share of its length.
LimbNode at_length(const Limb& l, double share) {
    const double want = std::clamp(share, 0.0, 1.0) * l.length;
    double run = 0;
    for (std::size_t k = 1; k < l.path.size(); ++k) {
        const LimbNode &a = l.path[k - 1], &b = l.path[k];
        const double seg = dist(a.p, b.p);
        if (run + seg >= want && seg > 0) {
            const double f = (want - run) / seg;
            return LimbNode{P3{a.p.x + (b.p.x - a.p.x) * f, a.p.y + (b.p.y - a.p.y) * f, a.p.z + (b.p.z - a.p.z) * f}, a.r + (b.r - a.r) * f};
        }
        run += seg;
    }
    return l.path.back();
}

// An arm from `base`: `az` turns around the stem (0 east, a quarter toward the viewer), L long. No limb runs under
// the ground: where it would, it lies on it.
int add_arm(Skeleton& sk, int parent, int level, const P3& base, double az, double L, double r0, Attitude how, double by, double bend, double crest) {
    Limb l;
    l.parent = parent;
    l.stem = sk.limbs[static_cast<std::size_t>(parent)].stem;
    l.level = level;
    const double hx = detmath::cos_turns(az), hy = detmath::sin_turns(az);
    const auto put = [&](double out, double up, double s) {
        l.path.push_back(LimbNode{P3{base.x + hx * out, base.y + hy * out, std::max(0.0, base.z + up)}, std::max(kThin, r0 * (1.0 - 0.4 * s))});
    };
    if (how == Attitude::square) {
        const int n1 = std::clamp(static_cast<int>(std::ceil(L / kStep)), 2, 120), n2 = std::clamp(static_cast<int>(std::ceil(by / kStep)), 2, 120);
        for (int k = 0; k <= n1; ++k) put(L * k / n1, 0.0, 0.5 * k / n1);
        for (int k = 1; k <= n2; ++k) put(L, by * k / n2, 0.5 + 0.5 * k / n2);
    } else {
        const int n = std::clamp(static_cast<int>(std::ceil(L * (how == Attitude::droop ? 1.0 + by : 1.0) / kStep)), 3, 200);
        for (int k = 0; k <= n; ++k) {
            const double s = static_cast<double>(k) / n;
            if (how == Attitude::droop) {
                // out fast and then down: it rises to its crest first, and hangs `by` of its length below where it starts
                const double reach = L * (1.0 - 0.3 * std::min(1.0, by));
                put(reach * detmath::sin_turns(s / 4), L * (crest * detmath::sin_turns(s / 2) - by * s * s), s);
            } else {
                const double turns = how == Attitude::rise ? by / 360.0 : 0.0;
                put(L * s * detmath::cos_turns(turns), L * s * detmath::sin_turns(turns) + bend * L * 4 * s * (1 - s), s);
            }
        }
    }
    measure(l);
    sk.limbs.push_back(std::move(l));
    return static_cast<int>(sk.limbs.size()) - 1;
}

// A fork: two arms from the tip of `parent`, `angle` degrees to each side of the way it runs (`ang`: turns from
// upright in the plane of the screen), and so on for `levels`.
void fork(Skeleton& sk, int parent, int level, int levels, const P3& base, double ang, double L, double r0, double angle, double shrink, FeatureRng r, const Wild& wild) {
    FeatureRng rl = r.fork(1);
    const int longer = rl.chance(0.5) ? 1 : -1;  // which of the two is a little longer
    for (int side = -1; side <= 1; side += 2) {
        FeatureRng rc = r.fork(static_cast<uint64_t>(side + 3));
        const Wild mine = wild.of(static_cast<uint64_t>(side + 3));
        const double wobble = rc.range(-0.008, 0.008);
        const double a2 = ang + side * angle / 360.0 * (1.0 + 0.8 * mine(1)) + wobble + 0.06 * mine(2);
        const double len = L * (side == longer ? 1.1 : 1.0) * (1.0 + 0.5 * mine(3));
        // (a little toward the viewer or away, in turn: the fork is not a flat fan)
        const double dx = detmath::sin_turns(a2), dz = detmath::cos_turns(a2), dy = side * (level % 2 ? 0.22 : -0.22) + 0.6 * mine(4);
        const double norm = std::sqrt(dx * dx + dy * dy + dz * dz);
        Limb l;
        l.parent = parent;
        l.stem = sk.limbs[static_cast<std::size_t>(parent)].stem;
        l.level = level;
        l.forked = level < levels;
        const int n = std::clamp(static_cast<int>(std::ceil(len / kStep)), 3, 120);
        for (int k = 0; k <= n; ++k) {
            const double s = static_cast<double>(k) / n;
            l.path.push_back(LimbNode{P3{base.x + dx / norm * len * s, base.y + dy / norm * len * s, std::max(0.0, base.z + dz / norm * len * s)}, std::max(kThin, r0 * (1.0 - 0.2 * s))});
        }
        measure(l);
        const P3 tip = l.path.back().p;
        const double r_tip = l.path.back().r;
        sk.limbs.push_back(std::move(l));
        const int me = static_cast<int>(sk.limbs.size()) - 1;
        if (level < levels) fork(sk, me, level + 1, levels, tip, a2, L * shrink, std::max(kThin, r_tip * 0.76), angle, shrink, rc.fork(9), mine.of(9));
    }
}

}  // namespace

Skeleton grow_plant(const PlantRecord& rec, FeatureRng r, int individual, double size) {
    Skeleton sk;
    // ---- how large: two small ones, four of middle size, two large
    FeatureRng rs = r.fork(1);
    const int cls = individual < 2 ? 0 : (individual < 6 ? 1 : 2);
    const double jitter = rs.uniform();
    const double s = size >= 0 ? std::min(1.0, size) : (cls == 0 ? 0.02 + 0.16 * jitter : (cls == 1 ? 0.36 + 0.28 * jitter : 0.84 + 0.16 * jitter));
    const double H = rec.height_lo + s * (rec.height_hi - rec.height_lo);
    const double k = H / ((rec.height_lo + rec.height_hi) * 0.5);
    sk.scale = k;
    sk.girth = rec.girth * k;
    sk.dark = individual % 4 == 2;
    sk.fruit = rec.fruit > 0 && ((individual + 5) * rec.fruit_on) % 8 < rec.fruit_on;

    FeatureRng rn = r.fork(2);
    const int more_stems = rn.below(rec.stems_hi - rec.stems_lo + 1);
    const int stems = std::clamp(rec.stems_lo + more_stems, 1, 9);
    const int side = rn.chance(0.5) ? 1 : -1;  // which way it leans, bows, steps aside first
    const double phase = rn.uniform();         // of its arms around the stem
    const double lean = rn.range(-0.03, 0.03); // a small lean of its own
    const int shift = rn.below(stems);         // which of several stems is the tallest
    const double tilt = rn.range(0.12, 0.28);  // an arch: how far its plane is turned from the screen's
    const Wild wild{r.fork(7), std::clamp(1.0 - rec.order, 0.0, 1.0)};
    const bool arch = rec.course == StemCourse::arch;
    bool tiered = false;
    for (const PlantPart& p : rec.bears) tiered = tiered || (p.kind == PlantPartKind::tiers && p.where == PlantPartWhere::around_stem);
    const double bend = tiered ? 0.0 : lean;  // (tiers hang around a stem that stands upright)
    if (arch) sk.span = rec.course_by * k * (stems > 1 ? 2.0 : 1.0);

    // ---- stems
    for (int j = 0; j < stems; ++j) {
        const double hj = H * kStemTall[(j + shift) % stems] * (1.0 + 0.3 * wild(10 + static_cast<uint64_t>(j)));
        // several stems stand as a fan across the screen, in turn a little before and behind the middle
        double fan_x = 0, fan_y = 0;
        if (stems > 1) {
            fan_x = -detmath::cos_turns((j + 0.5) / stems / 2) + 0.5 * wild(30 + static_cast<uint64_t>(j));
            fan_y = (j % 2 ? 0.3 : -0.3) + 0.5 * wild(50 + static_cast<uint64_t>(j));
        }
        const double foot_x = fan_x * sk.girth * 0.3 * (stems - 1), foot_y = fan_y * sk.girth * 0.3 * (stems - 1);
        const double top_x = fan_x * rec.spread * k + bend * hj, top_y = fan_y * rec.spread * k;
        const double dir = stems > 1 ? (fan_x >= 0 ? 1.0 : -1.0) : side;
        const double by = rec.course_by * hj;
        const int bends = std::max(1, rec.course_n);
        // (several arches from one foot: each in its own direction around it, at even angles)
        const double around = phase + (j + 0.45 * wild(70 + static_cast<uint64_t>(j))) / stems;
        const double reach = rec.course_by * k * hj / H;
        const auto at = [&](double t) {
            if (arch && stems == 1) {
                const double out = -0.5 * reach * detmath::cos_turns(t / 2);
                return P3{out, out * tilt * side, hj * detmath::sin_turns(t / 2)};
            }
            if (arch) {
                const double out = 0.5 * reach * (1.0 - detmath::cos_turns(t / 2));
                return P3{foot_x + out * detmath::cos_turns(around), foot_y + out * detmath::sin_turns(around), hj * detmath::sin_turns(t / 2)};
            }
            P3 p{foot_x + t * top_x, foot_y + t * top_y, hj * t};
            switch (rec.course) {
                case StemCourse::lean: p.x += by * t * dir; break;
                case StemCourse::bow: p.x += by * 4 * t * (1 - t) * dir; break;
                case StemCourse::wavy: p.x += by * detmath::sin_turns(bends * t / 2) * std::min(1.0, 3 * t) * dir; break;
                case StemCourse::zigzag: {
                    const double u = t * bends;
                    const int seg = std::min(bends - 1, static_cast<int>(u));
                    const auto corner = [&](int c) { return c == 0 || c == bends ? 0.0 : (c % 2 ? 1.0 : -1.0); };
                    p.x += by * dir * (corner(seg) + (corner(seg + 1) - corner(seg)) * (u - seg));
                    break;
                }
                case StemCourse::spiral: {
                    const double rho = by * std::min(1.0, 4 * t), turn = phase + bends * t;
                    p.x += rho * detmath::cos_turns(turn);
                    p.y += rho * detmath::sin_turns(turn);
                    break;
                }
                default: break;
            }
            return p;
        };
        // how long it runs, to set its nodes
        double run = 0;
        for (int q = 1; q <= 48; ++q) run += dist(at((q - 1) / 48.0), at(q / 48.0));
        int n = std::clamp(static_cast<int>(std::ceil(run / kStep)), 6, 240);
        if (rec.course == StemCourse::zigzag) n = bends * std::max(2, (n + bends - 1) / bends);  // (a node on every corner)
        if (rec.course == StemCourse::spiral) n = std::max(n, 12 * bends);                         // (a turn is round)
        Limb l;
        l.stem = j;
        l.rings = rec.joints;
        l.roots = true;
        l.roots_end = arch;
        for (int q = 0; q <= n; ++q) {
            const double t = static_cast<double>(q) / n, up = arch ? 1.0 - std::abs(2 * t - 1) : t;
            double rad = 0.5 * sk.girth * (1.0 - rec.taper * up);
            if (rec.swell_by > 0) {
                const double d = (up - rec.swell_at) / 0.3;
                if (d > -1 && d < 1) rad *= 1.0 + rec.swell_by * 0.5 * (1.0 + detmath::cos_turns(d / 2));
            }
            l.path.push_back(LimbNode{at(t), std::max(kThin, rad)});
        }
        measure(l);
        sk.limbs.push_back(std::move(l));
    }
    // where a stem bears what sits on its top: its end; an arch, its crest
    const auto top_of = [&](int j) { return arch ? node_at(sk.limbs[static_cast<std::size_t>(j)], 0.5) : sk.limbs[static_cast<std::size_t>(j)].path.back(); };

    // ---- arms
    for (int j = 0; j < stems; ++j) {
        FeatureRng ra = r.fork(100 + static_cast<uint64_t>(j));
        const Wild wj = wild.of(100 + static_cast<uint64_t>(j));
        const Limb stem = sk.limbs[static_cast<std::size_t>(j)];
        const LimbNode top = top_of(j);
        const double hj = top.p.z, rel = hj / H;
        const double turn = phase + 0.37 * j;
        const double a_long = rec.arm_long * k * rel;
        const auto thick = [&](double at_r, double share) { return std::clamp(at_r * std::sqrt(share) * 1.2, kThin, std::max(kThin, at_r * 0.8)); };
        // where up the stem an arm leaves it (f: from the lowest, 0, to the highest, 1); along an arch, from one side to the other
        const auto up_stem = [&](double f) { return std::clamp(arch ? 0.5 * rec.arm_from + (1.0 - rec.arm_from) * f : rec.arm_from + (0.97 - rec.arm_from) * f, 0.02, 0.98); };
        // how an arm leaves the stem, and how long it is, where the order is not strict
        const auto how_by = [&](uint64_t key) {
            const double w = wj(key);
            return rec.attitude == Attitude::rise ? rec.attitude_by * k + 35.0 * w : rec.attitude_by * k * (1.0 + 0.5 * w);
        };
        const auto longer_by = [&](uint64_t key) { return 1.0 + 0.5 * wj(key); };
        switch (rec.arms) {
            case Arms::none: break;
            case Arms::top: {
                const int more = ra.below(rec.arms_hi - rec.arms_lo + 1);
                const int n = rec.arms_lo + more;
                const int longer = ra.below(n);
                for (int i = 0; i < n; ++i) {
                    FeatureRng ri = ra.fork(10 + static_cast<uint64_t>(i));
                    const double stretch = ri.range(0.95, 1.05);
                    const double bow = ri.range(-0.03, 0.03);
                    const uint64_t key = 1000 + static_cast<uint64_t>(i) * 4;
                    add_arm(sk, j, 1, top.p, turn + (i + 1.2 * wj(key)) / n, a_long * (i == longer ? 1.14 : stretch) * longer_by(key + 1), thick(top.r, 1.0 / n), rec.attitude, how_by(key + 2), bow, rec.crest);
                }
                break;
            }
            case Arms::whorls: {
                const int more_w = ra.below(rec.whorls_hi - rec.whorls_lo + 1);
                const int whorls = rec.whorls_lo + more_w;
                const int more = ra.below(rec.arms_hi - rec.arms_lo + 1);
                const int n = rec.arms_lo + more;
                for (int w = 0; w < whorls; ++w) {
                    FeatureRng rw = ra.fork(20 + static_cast<uint64_t>(w));
                    const double t = up_stem((whorls == 1 ? 0.0 : static_cast<double>(w) / (whorls - 1)) + 0.5 * wj(2000 + static_cast<uint64_t>(w)) / whorls);
                    const LimbNode from = node_at(stem, t);
                    const int longer = rw.below(n);
                    const double len = a_long * detmath::pow(rec.arm_shrink, static_cast<double>(w));
                    for (int i = 0; i < n; ++i) {
                        FeatureRng ri = rw.fork(10 + static_cast<uint64_t>(i));
                        const double stretch = ri.range(0.96, 1.04);
                        const double bow = ri.range(-0.02, 0.02);
                        const uint64_t key = 3000 + static_cast<uint64_t>(w) * 64 + static_cast<uint64_t>(i) * 4;
                        // (each whorl stands half a step around from the one below)
                        add_arm(sk, j, 1, from.p, turn + (i + 0.5 * (w % 2) + 1.2 * wj(key)) / n, len * (i == longer ? 1.1 : stretch) * longer_by(key + 1),
                                thick(from.r, 1.0 / (n + 1.0 + 0.6 * n * (whorls - 1 - w))), rec.attitude, how_by(key + 2), bow, rec.crest);
                    }
                }
                break;
            }
            case Arms::alternate: {
                const int more = ra.below(rec.arms_hi - rec.arms_lo + 1);
                const int n = rec.arms_lo + more;
                const int first = ra.below(2);
                for (int i = 0; i < n; ++i) {
                    FeatureRng ri = ra.fork(10 + static_cast<uint64_t>(i));
                    const uint64_t key = 4000 + static_cast<uint64_t>(i) * 4;
                    const double t = up_stem(static_cast<double>(i) / std::max(1, n - 1) + 0.5 * wj(key + 3) / n);
                    const LimbNode from = node_at(stem, t);
                    const double stretch = ri.range(0.95, 1.05);
                    const double bow = ri.range(-0.03, 0.03);
                    // to the left and to the right in turn, a little toward the viewer and away
                    const double az = ((i + first) % 2 ? 0.5 : 0.0) + (i % 4 < 2 ? 0.04 : -0.04) + 0.25 * wj(key);
                    add_arm(sk, j, 1, from.p, az, a_long * detmath::pow(rec.arm_shrink, static_cast<double>(i)) * stretch * longer_by(key + 1), thick(from.r, 1.0 / (2.0 + 0.7 * (n - 1 - i))), rec.attitude,
                            how_by(key + 2), bow, rec.crest);
                }
                break;
            }
            case Arms::fork: {
                // the way the stem runs where it ends (an arch forks upright from its crest)
                const LimbNode before = stem.path[stem.path.size() - 2];
                const double ang = arch ? 0.0 : detmath::atan2_turns(stem.path.back().p.x - before.p.x, stem.path.back().p.z - before.p.z);
                if (!arch) sk.limbs[static_cast<std::size_t>(j)].forked = true;
                fork(sk, j, 1, rec.arms_lo, top.p, ang, a_long, std::max(kThin, top.r * 0.76), rec.arm_angle, rec.arm_shrink, ra.fork(5), wj.of(5000));
                break;
            }
            case Arms::wild: sk.wilds.push_back(WildTop{j, rec.arm_long * k * rel, rec.arm_wide * k * rel, top.p, top.r}); break;
        }
    }

    // ---- what it bears
    // The limbs that bear what sits at tips and along arms: its arms (at tips, those that end free). A plant
    // without arms bears on its stems instead; wild limbs are grown as they are drawn, and bear there.
    const auto bearers = [&](bool tips) {
        std::vector<int> out;
        for (std::size_t q = 0; q < sk.limbs.size(); ++q) {
            const Limb& l = sk.limbs[q];
            if (l.level >= 1 && !l.spike && !(tips && l.forked)) out.push_back(static_cast<int>(q));
        }
        if (out.empty() && sk.wilds.empty())
            for (int j = 0; j < stems; ++j) out.push_back(j);
        return out;
    };
    const auto tip_of = [&](int q) { return sk.limbs[static_cast<std::size_t>(q)].level == 0 ? top_of(q) : sk.limbs[static_cast<std::size_t>(q)].path.back(); };
    double longest = 0;
    for (const int q : bearers(true)) longest = std::max(longest, sk.limbs[static_cast<std::size_t>(q)].length);
    const auto size_on = [&](int q) { return std::clamp(sk.limbs[static_cast<std::size_t>(q)].length / std::max(1e-9, longest), 0.45, 1.0); };
    for (std::size_t pi = 0; pi < rec.bears.size(); ++pi) {
        const PlantPart& p = rec.bears[pi];
        const Wild wp = wild.of(200 + pi);
        if (p.kind == PlantPartKind::tiers) {
            const int count = p.count + static_cast<int>(std::lround(s * (p.count_hi - p.count)));
            const double half = p.wide * 0.5 * k;
            // how tall a stack stands over a top or a tip, and how tall one tier on an arm is
            const double tall = (p.tall > 0 ? p.tall : 0.9 * p.wide) * k, one = (p.tall > 0 ? p.tall : 0.4 * p.wide) * k;
            // a stack over a top or a tip: around an upright spike that stands there
            const auto spike = [&](int on, const LimbNode& from, double f) {
                Limb l;
                l.parent = on;
                l.stem = sk.limbs[static_cast<std::size_t>(on)].stem;
                l.level = sk.limbs[static_cast<std::size_t>(on)].level + 1;
                l.spike = true;
                const double len = std::max(0.1, tall * f);
                const int n = std::clamp(static_cast<int>(std::ceil(len / kStep)), 2, 120);
                for (int q = 0; q <= n; ++q) l.path.push_back(LimbNode{P3{from.p.x, from.p.y, from.p.z + len * q / n}, std::max(kThin, std::min(from.r, 0.04) * (1.0 - 0.5 * q / n))});
                measure(l);
                sk.limbs.push_back(std::move(l));
                TierStack t;
                t.part = static_cast<int>(pi), t.limb = static_cast<int>(sk.limbs.size()) - 1, t.count = std::max(1, count), t.half = half * f;
                sk.tiers.push_back(t);
            };
            // one tier alone at a point of a limb, the `index`-th of `of` there
            const auto lone = [&](int on, const LimbNode& at, double f, int index, int of) {
                TierStack t;
                t.part = static_cast<int>(pi), t.limb = on, t.count = of, t.half = half * f, t.lone = true, t.index = index;
                const double low = std::max(0.0, at.p.z - 0.5 * one * f);
                t.tip = P3{at.p.x, at.p.y, low + one * f};
                t.end = P3{at.p.x, at.p.y, low};
                sk.tiers.push_back(t);
            };
            switch (p.where) {
                case PlantPartWhere::around_stem:
                    for (int j = 0; j < stems; ++j) {
                        const Limb& stem = sk.limbs[static_cast<std::size_t>(j)];
                        const double rel = top_of(j).p.z / H;
                        if (arch) {
                            // (along the back of an arch, from one side to the other)
                            const double from = std::min(p.from, 0.45);
                            for (int i = 0; i < count; ++i) lone(j, node_at(stem, from + (1 - 2 * from) * (i + 0.5) / count), rel, i, count);
                        } else {
                            TierStack t;
                            t.part = static_cast<int>(pi), t.limb = j, t.count = std::max(1, static_cast<int>(std::lround(count * (0.4 + 0.6 * rel)))), t.t0 = p.from, t.half = half * (0.5 + 0.5 * rel);
                            sk.tiers.push_back(t);
                        }
                    }
                    break;
                case PlantPartWhere::top:
                    for (int j = 0; j < stems; ++j) spike(j, top_of(j), std::min(1.0, top_of(j).p.z / H));
                    break;
                case PlantPartWhere::tips:
                    for (const int q : bearers(true)) spike(q, tip_of(q), size_on(q));
                    break;
                case PlantPartWhere::along_arms:
                    for (const int q : bearers(false)) {
                        const Limb& l = sk.limbs[static_cast<std::size_t>(q)];
                        const double first = l.level == 0 ? (arch ? 0.08 : 0.3) : 0.3;
                        // (the first of them is the one at the tip)
                        for (int i = 0; i < count; ++i) lone(q, at_length(l, first + (1.0 - first) * (count - i - 0.5) / count), size_on(q), i, count);
                    }
                    break;
            }
            continue;
        }
        FeatureRng rp = r.fork(200 + pi);
        const auto add = [&](const LimbNode& on, double f, int limb, double lift, uint64_t key, double rise = 0.0) {
            FeatureRng rm = rp.fork(key);
            const double g = f * rm.range(0.94, 1.06) * (1.0 + 0.4 * wp(key));
            const P3 at{on.p.x, on.p.y, on.p.z + rise};
            MassBody m;
            m.part = static_cast<int>(pi);
            m.limb = limb;
            m.from = on.p;
            m.from_r = on.r;
            // (a mass is a clump of leaves at least)
            m.wx = std::max(0.09, p.wide * 0.5 * k * g);
            m.wz = std::max(0.075, p.tall * 0.5 * k * g);
            m.wy = std::max(0.09, (p.deep > 0 ? p.deep : p.wide) * 0.5 * k * g);
            m.at = at;
            m.at.z += lift * m.wz;
            // no leaves under the ground: a mass that would reach below it stands on it
            const double bottom = m.at.z - m.wz * std::min(1.0, p.flat_below);
            if (bottom < 0) {
                m.at.z -= bottom;
                m.grounded = true;
            }
            sk.masses.push_back(m);
        };
        switch (p.where) {
            case PlantPartWhere::top:
                for (int j = 0; j < stems; ++j) {
                    const LimbNode on = top_of(j);
                    const bool shorter = sk.limbs[static_cast<std::size_t>(j)].path.back().p.z / H < 0.99 && !arch;
                    // over the top of the stem, and of the arms that rise from it
                    double over = 0;
                    if (rec.arms == Arms::top)
                        for (const Limb& l : sk.limbs)
                            if (l.parent == j && l.level == 1 && !l.spike) over = std::max(over, l.path.back().p.z - on.p.z);
                    add(on, shorter ? 0.8 : 1.0, j, std::min(1.0, p.flat_below) - 0.3, static_cast<uint64_t>(j), over);
                }
                break;
            case PlantPartWhere::tips:
                for (const int q : bearers(true)) {
                    const Limb& l = sk.limbs[static_cast<std::size_t>(q)];
                    if (l.level == 0) {
                        add(tip_of(q), size_on(q), q, 0.7, static_cast<uint64_t>(q));
                        continue;
                    }
                    const P3 tip = l.path.back().p, before = l.path[l.path.size() - 2].p;
                    const double up = (tip.z - before.z) / std::max(1e-9, dist(tip, before));
                    add(l.path.back(), size_on(q), q, 0.7 * up, static_cast<uint64_t>(q));
                }
                break;
            case PlantPartWhere::along_arms:
                for (const int q : bearers(false)) {
                    const Limb& l = sk.limbs[static_cast<std::size_t>(q)];
                    // (at even steps of its length. On a drooping arm the leaf hangs from its crest down to its tip, and
                    // the arm runs through it: a fountain of leaf, of which only the stem and the rising part of the
                    // arms show. On other arms the masses sit on the outer part, a little over the arm.)
                    const bool droop = rec.attitude == Attitude::droop && rec.arms != Arms::fork && l.level >= 1;
                    double first = l.level == 0 && arch ? 0.08 : 0.4;
                    if (droop) {
                        // its crest: the share of its length at which it is highest
                        double run = 0, at = 0, high = l.path.front().p.z;
                        for (std::size_t n = 1; n < l.path.size(); ++n) {
                            run += dist(l.path[n - 1].p, l.path[n].p);
                            if (l.path[n].p.z > high) high = l.path[n].p.z, at = run;
                        }
                        first = std::min(0.6, at / std::max(1e-9, l.length));
                    }
                    for (int i = 0; i < p.count; ++i)
                        add(at_length(l, first + (1.0 - first) * (i + 0.5) / p.count), size_on(q) * detmath::pow(p.shrink, static_cast<double>(i)), q, droop ? 0.0 : 0.35,
                            static_cast<uint64_t>(q) * 8 + static_cast<uint64_t>(i));
                }
                break;
            case PlantPartWhere::around_stem:
                for (int j = 0; j < stems; ++j) {
                    const Limb& stem = sk.limbs[static_cast<std::size_t>(j)];
                    const double from = arch ? std::min(p.from, 0.45) : p.from;
                    for (int i = 0; i < p.count; ++i) {
                        const double t = arch ? from + (1 - 2 * from) * (i + 0.5) / p.count : from + (1 - from) * (i + 0.5) / p.count;
                        add(node_at(stem, t), detmath::pow(p.shrink, static_cast<double>(i)) * (stem.path.back().p.z / H < 0.99 && !arch ? 0.85 : 1.0), j, arch ? 0.3 : 0.0,
                            static_cast<uint64_t>(j) * 8 + static_cast<uint64_t>(i));
                    }
                }
                break;
        }
    }

    // ---- what it reaches
    for (const Limb& l : sk.limbs)
        for (const LimbNode& n : l.path) {
            sk.left = std::min(sk.left, n.p.x - n.r), sk.right = std::max(sk.right, n.p.x + n.r);
            sk.top = std::max(sk.top, n.p.z + n.r);
            sk.back = std::min(sk.back, n.p.y), sk.front = std::max(sk.front, n.p.y);
        }
    for (const MassBody& m : sk.masses) {
        sk.left = std::min(sk.left, m.at.x - m.wx), sk.right = std::max(sk.right, m.at.x + m.wx);
        sk.top = std::max(sk.top, m.at.z + m.wz);
        sk.back = std::min(sk.back, m.at.y - m.wy), sk.front = std::max(sk.front, m.at.y + m.wy);
    }
    for (const TierStack& t : sk.tiers) {
        const auto reach = [&](const P3& p) {
            sk.left = std::min(sk.left, p.x - t.half), sk.right = std::max(sk.right, p.x + t.half);
            sk.back = std::min(sk.back, p.y - t.half), sk.front = std::max(sk.front, p.y + t.half);
            sk.top = std::max(sk.top, p.z + 0.07);
        };
        if (t.lone) reach(t.tip), reach(t.end);
        else
            for (const LimbNode& n : sk.limbs[static_cast<std::size_t>(t.limb)].path) reach(n.p);
    }
    // (wild limbs are grown as they are drawn, in their field; what they bear sits at their tips and along them)
    double more_x = 0, more_y = 0, more_z = 0;
    for (const PlantPart& p : rec.bears) {
        if (p.where != PlantPartWhere::tips && p.where != PlantPartWhere::along_arms) continue;
        const bool mass = p.kind == PlantPartKind::mass;
        more_x = std::max(more_x, std::max(0.09, p.wide * 0.5 * k) * 1.1);
        more_y = std::max(more_y, std::max(0.09, (mass && p.deep > 0 ? p.deep : p.wide) * 0.5 * k) * 1.1);
        more_z = std::max(more_z, mass ? std::max(0.15, p.tall * k) * 1.1 : (p.tall > 0 ? p.tall : 0.9 * p.wide) * k + 0.1);
    }
    for (const WildTop& w : sk.wilds) {
        sk.left = std::min(sk.left, w.at.x - w.half - more_x), sk.right = std::max(sk.right, w.at.x + w.half + more_x);
        sk.top = std::max(sk.top, w.at.z + w.tall + more_z);
        sk.back = std::min(sk.back, w.at.y - more_y), sk.front = std::max(sk.front, w.at.y + more_y);
    }
    return sk;
}

}  // namespace spritegen::tiles::detail
