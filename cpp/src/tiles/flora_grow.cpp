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
//
// A stem of pads is a chain of flat pads, each grown from the upper edge of the
// one below, to one side and the other in turn; forking, two from each. Stilts
// run from a way up the stem out and down to the ground around, and the stem
// below them is gone. A plant that floats is grown as it would stand, then
// lifted. A plant without a stem (height 0) has its stems' tops on the ground,
// where what it bears stands.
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

P3 plus(const P3& a, const P3& b, double k = 1.0) { return P3{a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

P3 unit(const P3& v) {
    const double l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 1e-12 ? P3{v.x / l, v.y / l, v.z / l} : P3{0, 0, 1};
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

// The way a limb runs at a share of its length (of length 1).
P3 way_at(const Limb& l, double share) {
    if (l.path.size() < 2) return P3{0, 0, 1};
    const LimbNode a = at_length(l, std::max(0.0, share - 0.05)), b = at_length(l, std::min(1.0, share + 0.05));
    const P3 d{b.p.x - a.p.x, b.p.y - a.p.y, b.p.z - a.p.z};
    if (d.x * d.x + d.y * d.y + d.z * d.z < 1e-18) {
        const P3 e{l.path.back().p.x - l.path.front().p.x, l.path.back().p.y - l.path.front().p.y, l.path.back().p.z - l.path.front().p.z};
        return unit(e);
    }
    return unit(d);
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

// How the girth of a stem runs beyond its taper and its swelling, at `up` of its height: beads, drums, a waist, a club.
double run_factor(const PlantRecord& rec, double up) {
    switch (rec.run) {
        case StemRun::beads: {
            const double u = up * rec.run_n - std::floor(up * rec.run_n), d = 2 * u - 1;
            const double f = rec.spindles ? 1.0 - std::abs(d) : std::sqrt(std::max(0.0, 1.0 - d * d));
            return std::max(0.22, f);
        }
        case StemRun::drums: return detmath::pow(rec.run_by, static_cast<double>(std::min(rec.run_n - 1, static_cast<int>(up * rec.run_n))));
        case StemRun::waist: return 1.0 - (1.0 - rec.run_by) * detmath::sin_turns(std::clamp(up, 0.0, 1.0) / 2);
        case StemRun::club: return 1.0 + (rec.run_by - 1.0) * up * up;
        default: return 1.0;
    }
}

// A pad: a flat body from `base` along `way`, `len` long and `wide` across, its face toward `face` (turns).
int add_pad(Skeleton& sk, int parent, int stem, int level, const P3& base, const P3& way, double len, double wide, double thick, double face) {
    Limb l;
    l.parent = parent;
    l.stem = stem;
    l.level = level;
    l.pad = true;
    l.pad_thick = std::max(kThin, 0.5 * wide * thick);
    l.pad_face = face;
    const int n = std::clamp(static_cast<int>(std::ceil(len / kStep)), 4, 120);
    for (int k = 0; k <= n; ++k) {
        const double s = static_cast<double>(k) / n, d = 2 * s - 1;
        // (as wide as an ellipse is there: the stroke of a pad that is too thin to be built)
        l.path.push_back(LimbNode{plus(base, way, len * s), std::max(kThin, 0.5 * wide * std::sqrt(std::max(0.0, 1.0 - d * d)))});
    }
    measure(l);
    sk.limbs.push_back(std::move(l));
    return static_cast<int>(sk.limbs.size()) - 1;
}

}  // namespace

double part_tall(PlantPartKind kind, int form) {
    switch (kind) {
        case PlantPartKind::cap: return form == 1 ? 0.25 : (form == 4 ? 0.7 : 0.55);  // (a disc is low, a funnel deep)
        case PlantPartKind::shelf: return 0.22;
        case PlantPartKind::plate: return 0.12;
        case PlantPartKind::pod: return form == 3 ? 1.8 : 1.25;
        case PlantPartKind::tube: return 3.0;
        case PlantPartKind::bell: return 1.1;
        case PlantPartKind::spike: return 4.0;
        case PlantPartKind::orb: return 1.0;
        default: return 1.0;
    }
}

void part_reach(PlantPartKind kind, int form, double wide, double tall, double deep, double& across, double& along) {
    const double w = std::max(wide, deep);
    switch (kind) {
        case PlantPartKind::shelf: across = 0.5 * w, along = 0.5 * w; break;  // (a half disc out from its base: as far out as half its width)
        case PlantPartKind::spike: across = 0.5 * wide, along = tall; break;
        case PlantPartKind::orb: across = 0.5 * wide, along = wide; break;  // (its threads reach round its middle, half its width up)
        case PlantPartKind::cap: across = 0.5 * w * (form == 5 ? 1.0 : 1.0), along = tall; break;
        default: across = 0.5 * w, along = tall; break;
    }
}

Skeleton grow_plant(const PlantRecord& rec, FeatureRng r, int individual, double size) {
    Skeleton sk;
    // ---- how large: two small ones, four of middle size, two large
    FeatureRng rs = r.fork(1);
    const int cls = individual < 2 ? 0 : (individual < 6 ? 1 : 2);
    const double jitter = rs.uniform();
    const double s = size >= 0 ? std::min(1.0, size) : (cls == 0 ? 0.02 + 0.16 * jitter : (cls == 1 ? 0.36 + 0.28 * jitter : 0.84 + 0.16 * jitter));
    const double H = rec.height_lo + s * (rec.height_hi - rec.height_lo);
    const double mid = (rec.height_lo + rec.height_hi) * 0.5;
    // (a plant without a stem: its individuals are larger and smaller by where they stand in the range all the same)
    const double k = mid > 0 ? H / mid : 0.8 + 0.4 * s;
    const double Hs = H > 0 ? H : 1.0;  // (to divide by)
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
    const bool pads = rec.section.kind == Section::pads;
    const bool stemless = rec.height_hi <= 0;
    const bool stilts = rec.foot == FootKind::stilts;
    bool tiered = false;
    for (const PlantPart& p : rec.bears) tiered = tiered || (p.kind == PlantPartKind::tiers && p.where == PlantPartWhere::around_stem);
    const double bend = tiered ? 0.0 : lean;  // (tiers hang around a stem that stands upright)
    if (arch) sk.span = rec.course_by * k * (stems > 1 ? 2.0 : 1.0);
    // the limb whose end is the top of each stem (a stem of pads: its highest pad)
    std::vector<int> top_limb(static_cast<std::size_t>(stems));

    // ---- stems
    for (int j = 0; j < stems; ++j) {
        top_limb[static_cast<std::size_t>(j)] = j;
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
        const double reach = H > 0 ? rec.course_by * k * hj / H : rec.course_by * k;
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
        if (pads) {
            // ---- a stem of pads: the first stands on the foot, upright; the rest are grown after all the stems
            FeatureRng rp = r.fork(900 + static_cast<uint64_t>(j));
            const int n = std::max(1, rec.section.n);
            const double levels = rec.section.fork ? 1.0 + 0.82 + 0.82 * 0.82 * (n > 2 ? 1.0 + 0.82 * (n > 3) : 0.0) : static_cast<double>(n);
            const double len = std::max(0.04, hj / (std::max(1.0, levels) * 0.9));
            const double lean0 = 0.035 * (rp.chance(0.5) ? 1.0 : -1.0) + 0.05 * wild(900 + static_cast<uint64_t>(j));
            const double face = 0.25 + 0.06 * (rp.chance(0.5) ? 1.0 : -1.0) + 0.1 * wild(910 + static_cast<uint64_t>(j));
            const double side_x = detmath::cos_turns(face + 0.25), side_y = detmath::sin_turns(face + 0.25);
            const P3 way = unit(P3{side_x * detmath::sin_turns(lean0) + 0.3 * top_x / std::max(0.05, hj), side_y * detmath::sin_turns(lean0), detmath::cos_turns(lean0)});
            const int id = add_pad(sk, -1, j, 0, P3{foot_x, foot_y, 0}, way, len, sk.girth, rec.section.k, face);
            Limb& l = sk.limbs[static_cast<std::size_t>(id)];
            l.roots = true;
            l.rings = rec.joints;
            continue;
        }
        // how long it runs, to set its nodes
        double run = 0;
        for (int q = 1; q <= 48; ++q) run += dist(at((q - 1) / 48.0), at(q / 48.0));
        int n = std::clamp(static_cast<int>(std::ceil(run / kStep)), 6, 240);
        if (rec.course == StemCourse::zigzag) n = bends * std::max(2, (n + bends - 1) / bends);  // (a node on every corner)
        if (rec.course == StemCourse::spiral) n = std::max(n, 12 * bends);                         // (a turn is round)
        if (rec.run == StemRun::beads) n = std::max(n, std::min(480, 12 * rec.run_n));             // (a bead is round)
        Limb l;
        l.stem = j;
        l.rings = rec.joints;
        l.roots = true;
        l.roots_end = arch;
        l.hidden = stemless;
        const auto radius = [&](double up) {
            double rad = 0.5 * sk.girth * (1.0 - rec.taper * up);
            if (rec.swell_by > 0) {
                const double d = (up - rec.swell_at) / 0.3;
                if (d > -1 && d < 1) rad *= 1.0 + rec.swell_by * 0.5 * (1.0 + detmath::cos_turns(d / 2));
            }
            if (rec.run != StemRun::smooth) rad *= run_factor(rec, up);
            if (rec.foot == FootKind::flared) {
                const double t0 = std::min(0.35, 1.6 * sk.girth / std::max(0.05, hj));
                if (up < t0) rad *= 1.0 + rec.foot_by * (1.0 - up / t0) * (1.0 - up / t0);
            }
            return std::max(kThin, rad);
        };
        if (rec.run == StemRun::drums) {
            // a stack of drums: their edges where they meet, each drum of one width (a node on each side of an edge)
            const int drums = std::max(2, rec.run_n), each = std::max(2, n / drums + 1);
            for (int d = 0; d < drums; ++d)
                for (int q = 0; q <= each; ++q) {
                    const double t = (d + static_cast<double>(q) / each) / drums, up = arch ? 1.0 - std::abs(2 * t - 1) : t;
                    double rad = 0.5 * sk.girth * (1.0 - rec.taper * up);
                    if (rec.swell_by > 0) {
                        const double sd = (up - rec.swell_at) / 0.3;
                        if (sd > -1 && sd < 1) rad *= 1.0 + rec.swell_by * 0.5 * (1.0 + detmath::cos_turns(sd / 2));
                    }
                    // (the drum is of its own width over all its height)
                    const double mid_up = arch ? 1.0 - std::abs(2 * ((d + 0.5) / drums) - 1) : (d + 0.5) / drums;
                    rad *= run_factor(rec, std::min(0.999, mid_up));
                    if (rec.foot == FootKind::flared) {
                        const double t0 = std::min(0.35, 1.6 * sk.girth / std::max(0.05, hj));
                        if (up < t0) rad *= 1.0 + rec.foot_by * (1.0 - up / t0) * (1.0 - up / t0);
                    }
                    l.path.push_back(LimbNode{at(t), std::max(kThin, rad)});
                }
        } else {
            for (int q = 0; q <= n; ++q) {
                const double t = static_cast<double>(q) / n, up = arch ? 1.0 - std::abs(2 * t - 1) : t;
                l.path.push_back(LimbNode{at(t), radius(up)});
            }
        }
        if (stilts && !stemless) {
            // stilts carry it from so far up: the stem below them is gone (an arch: at both ends)
            const double from = rec.foot_by;
            std::vector<LimbNode> kept;
            for (std::size_t q = 0; q < l.path.size(); ++q) {
                const double t = static_cast<double>(q) / static_cast<double>(l.path.size() - 1), up = arch ? 1.0 - std::abs(2 * t - 1) : t;
                if (up >= from) kept.push_back(l.path[q]);
            }
            if (kept.size() < 2) kept = {node_at(l, arch ? 0.5 : 1.0 - 1e-6), l.path[arch ? l.path.size() / 2 : l.path.size() - 1]};
            l.path = kept;
            l.roots = l.roots_end = false;
        }
        measure(l);
        sk.limbs.push_back(std::move(l));
    }

    // ---- the pads above the first of each stem: each grown from the upper edge of the one below
    if (pads)
        for (int j = 0; j < stems; ++j) {
            FeatureRng rp = r.fork(920 + static_cast<uint64_t>(j));
            const int n = std::max(1, rec.section.n);
            const Limb first = sk.limbs[static_cast<std::size_t>(j)];
            const double len0 = first.length;
            double highest = first.path.back().p.z;
            struct Open {
                int limb, level, index;
                double len, wide;
            };
            std::vector<Open> open = {{j, 0, 0, len0, sk.girth}};
            for (std::size_t q = 0; q < open.size(); ++q) {
                const Open o = open[q];
                const bool more = rec.section.fork ? o.level + 1 < n : o.index + 1 < n;
                if (!more) continue;
                const Limb below = sk.limbs[static_cast<std::size_t>(o.limb)];
                const P3 foot = below.path.front().p, tip = below.path.back().p;
                const P3 axis = unit(P3{tip.x - foot.x, tip.y - foot.y, tip.z - foot.z});
                const double side_x = detmath::cos_turns(below.pad_face + 0.25), side_y = detmath::sin_turns(below.pad_face + 0.25);
                const P3 across{side_x, side_y, 0};
                const P3 middle{(foot.x + tip.x) * 0.5, (foot.y + tip.y) * 0.5, (foot.z + tip.z) * 0.5};
                const int sides = rec.section.fork ? 2 : 1;
                for (int k2 = 0; k2 < sides; ++k2) {
                    const uint64_t key = static_cast<uint64_t>(q) * 4 + static_cast<uint64_t>(k2);
                    const double sgn = rec.section.fork ? (k2 == 0 ? -1.0 : 1.0) : ((o.index + (rp.fork(key).chance(0.5) ? 1 : 0)) % 2 ? 1.0 : -1.0);
                    // where on the rim of the one below: up from its middle, to its side, by an angle
                    const double alpha = (rec.section.fork ? 0.11 : 0.085) + 0.03 * wild(2000 + key);
                    const P3 rim = plus(plus(middle, axis, 0.5 * o.len * detmath::cos_turns(alpha)), across, sgn * 0.5 * o.wide * detmath::sin_turns(alpha));
                    const double tilt_by = (rec.section.fork ? 0.075 : 0.055) + 0.035 * wild(2100 + key);
                    const P3 way = unit(plus(P3{axis.x * detmath::cos_turns(tilt_by), axis.y * detmath::cos_turns(tilt_by), axis.z * detmath::cos_turns(tilt_by)}, across, sgn * detmath::sin_turns(tilt_by)));
                    const double shrink = rec.section.fork ? 0.82 : 1.0 - 0.6 * rec.taper / std::max(1, n - 1);
                    const double face = below.pad_face + (rec.section.fork ? 0.05 * sgn : 0.08 * sgn) + 0.08 * wild(2200 + key);
                    const double wide = o.wide * shrink, len = o.len * shrink;
                    const int id = add_pad(sk, o.limb, j, o.level + 1, rim, way, len, wide, rec.section.k, face);
                    sk.limbs[static_cast<std::size_t>(o.limb)].forked = true;
                    highest = std::max(highest, sk.limbs[static_cast<std::size_t>(id)].path.back().p.z);
                    if (sk.limbs[static_cast<std::size_t>(id)].path.back().p.z >= highest) top_limb[static_cast<std::size_t>(j)] = id;
                    open.push_back({id, o.level + 1, o.index + 1, len, wide});
                }
            }
        }

    // where a stem bears what sits on its top: its end (a stem of pads: its highest pad); an arch, its crest
    const auto top_of = [&](int j) {
        return arch && !pads ? node_at(sk.limbs[static_cast<std::size_t>(j)], 0.5) : sk.limbs[static_cast<std::size_t>(top_limb[static_cast<std::size_t>(j)])].path.back();
    };

    // ---- stilts: from the foot of the stem that is left out and down to the ground around
    if (stilts)
        for (int j = 0; j < stems; ++j) {
            FeatureRng rt = r.fork(940 + static_cast<uint64_t>(j));
            const Limb stem = sk.limbs[static_cast<std::size_t>(j)];
            std::vector<LimbNode> from = {pads ? at_length(stem, std::min(0.9, rec.foot_by)) : stem.path.front()};
            if (arch && !pads) from.push_back(stem.path.back());
            const double turn0 = rt.uniform();
            for (std::size_t e = 0; e < from.size(); ++e) {
                const LimbNode a = from[e];
                const int n = std::max(2, rec.foot_n);
                const double out = a.r + std::max(0.55 * a.p.z, 3.0 * a.r);
                for (int i = 0; i < n; ++i) {
                    const double az = turn0 + (i + 0.3 * wild(3000 + static_cast<uint64_t>(i) + 64 * e)) / n;
                    const double cx = detmath::cos_turns(az), cy = detmath::sin_turns(az);
                    const P3 p0{a.p.x + cx * a.r * 0.5, a.p.y + cy * a.r * 0.5, a.p.z};
                    const P3 p2{a.p.x + cx * out, a.p.y + cy * out, 0};
                    const P3 p1{a.p.x + cx * out * 0.72, a.p.y + cy * out * 0.72, a.p.z * 0.78};
                    Limb l;
                    l.parent = j, l.stem = j, l.level = 1, l.stilt = true, l.roots_end = true;
                    const double rr = std::max(kThin, a.r * 0.75 / std::sqrt(static_cast<double>(n)));
                    const double len = dist(p0, p1) + dist(p1, p2);
                    const int m = std::clamp(static_cast<int>(std::ceil(len / kStep)), 4, 120);
                    for (int q = 0; q <= m; ++q) {
                        const double t = static_cast<double>(q) / m;
                        const P3 p{(1 - t) * (1 - t) * p0.x + 2 * t * (1 - t) * p1.x + t * t * p2.x, (1 - t) * (1 - t) * p0.y + 2 * t * (1 - t) * p1.y + t * t * p2.y,
                                   std::max(0.0, (1 - t) * (1 - t) * p0.z + 2 * t * (1 - t) * p1.z + t * t * p2.z)};
                        l.path.push_back(LimbNode{p, rr * (1.0 - 0.25 * t)});
                    }
                    measure(l);
                    sk.limbs.push_back(std::move(l));
                }
            }
        }

    // ---- arms
    for (int j = 0; j < stems; ++j) {
        FeatureRng ra = r.fork(100 + static_cast<uint64_t>(j));
        const Wild wj = wild.of(100 + static_cast<uint64_t>(j));
        const Limb stem = sk.limbs[static_cast<std::size_t>(j)];
        const LimbNode top = top_of(j);
        const double hj = top.p.z, rel = H > 0 ? hj / H : 1.0;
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
        const int from_limb = top_limb[static_cast<std::size_t>(j)];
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
                    add_arm(sk, from_limb, 1, top.p, turn + (i + 1.2 * wj(key)) / n, a_long * (i == longer ? 1.14 : stretch) * longer_by(key + 1), thick(top.r, 1.0 / n), rec.attitude, how_by(key + 2), bow,
                            rec.crest);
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
                const Limb& tl = sk.limbs[static_cast<std::size_t>(from_limb)];
                const LimbNode before = tl.path[tl.path.size() - 2];
                const double ang = arch ? 0.0 : detmath::atan2_turns(tl.path.back().p.x - before.p.x, tl.path.back().p.z - before.p.z);
                if (!arch) sk.limbs[static_cast<std::size_t>(from_limb)].forked = true;
                fork(sk, from_limb, 1, rec.arms_lo, top.p, ang, a_long, std::max(kThin, top.r * 0.76), rec.arm_angle, rec.arm_shrink, ra.fork(5), wj.of(5000));
                break;
            }
            case Arms::wild: sk.wilds.push_back(WildTop{j, rec.arm_long * k * rel, rec.arm_wide * k * rel, top.p, top.r}); break;
        }
    }

    // ---- what it bears
    // The limbs that bear what sits at tips and along arms: its arms (at tips, those that end free) and the pads above
    // the first. A plant without arms bears on its stems instead; wild limbs are grown as they are drawn, and bear there.
    const auto bearers = [&](bool tips) {
        std::vector<int> out;
        for (std::size_t q = 0; q < sk.limbs.size(); ++q) {
            const Limb& l = sk.limbs[q];
            if (l.level >= 1 && !l.spike && !l.stilt && !l.stalk && !(tips && l.forked)) out.push_back(static_cast<int>(q));
        }
        if (out.empty() && sk.wilds.empty())
            for (int j = 0; j < stems; ++j) out.push_back(j);
        return out;
    };
    const auto tip_of = [&](int q) { return sk.limbs[static_cast<std::size_t>(q)].level == 0 ? top_of(q) : sk.limbs[static_cast<std::size_t>(q)].path.back(); };
    double longest = 0;
    for (const int q : bearers(true)) longest = std::max(longest, sk.limbs[static_cast<std::size_t>(q)].length);
    const auto size_on = [&](int q) { return longest > 0 ? std::clamp(sk.limbs[static_cast<std::size_t>(q)].length / std::max(1e-9, longest), 0.45, 1.0) : 1.0; };
    // the foot of each stem, and how thick it is there (a plant without a stem: its middle)
    const auto foot_of = [&](int j) {
        const Limb& l = sk.limbs[static_cast<std::size_t>(j)];
        LimbNode f = l.path.front();
        if (stilts && !pads) f.p.z = 0, f.r = std::max(f.r, kThin);
        f.p.z = 0;
        return f;
    };
    // how far round the foot of a stem what the foot adds reaches (a bulb, a mound, fins): what stands round the foot
    // stands beyond it
    const auto foot_reach = [&](int j) {
        const double r0 = std::max(foot_of(j).r, 0.03);
        switch (rec.foot) {
            case FootKind::bulb: return 0.5 * rec.foot_by * 2 * r0;
            case FootKind::mound: return 0.5 * (rec.foot_by > 0 ? rec.foot_by * k : 8 * std::max(r0, 0.04));
            case FootKind::fins: return 0.6 * (r0 + 0.8 * (rec.foot_by > 0 ? rec.foot_by * k : std::max(0.08, std::min(0.45 * std::max(H, 0.2), 4.0 * r0))));
            default: return stemless ? 0.0 : foot_of(j).r;
        }
    };
    // the lowest point of what sits at a tip (or on a top), where what hangs under it hangs from
    std::vector<double> lowest(sk.limbs.size(), 1e9);
    const auto note_low = [&](int q, double z) {
        if (q >= 0 && q < static_cast<int>(lowest.size())) lowest[static_cast<std::size_t>(q)] = std::min(lowest[static_cast<std::size_t>(q)], z);
    };
    // (what hangs under a tip is placed when all else is: two passes)
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t pi = 0; pi < rec.bears.size(); ++pi) {
            const PlantPart& p = rec.bears[pi];
            if ((p.where == PlantPartWhere::under) != (pass == 1)) continue;
            const Wild wp = wild.of(200 + pi);
            const int count = std::max(1, p.count + static_cast<int>(std::lround(s * (p.count_hi - p.count))));
            // the points under each tip that what hangs there hangs from (and the limb it is on)
            struct Hang {
                int limb;
                LimbNode at;
                double f;
            };
            const auto hangs = [&] {
                std::vector<Hang> out;
                for (const int q : bearers(true)) {
                    LimbNode t = tip_of(q);
                    const int on = sk.limbs[static_cast<std::size_t>(q)].level == 0 ? top_limb[static_cast<std::size_t>(q)] : q;
                    const double low = std::min(lowest[static_cast<std::size_t>(on)], lowest[static_cast<std::size_t>(q)]);
                    if (low < t.p.z - 0.02) {
                        // a stalk from the tip down to under what sits there
                        Limb st;
                        st.parent = on, st.stem = sk.limbs[static_cast<std::size_t>(on)].stem, st.level = sk.limbs[static_cast<std::size_t>(on)].level + 1, st.stalk = true;
                        const double down = t.p.z - std::max(0.0, low);
                        const int m = std::clamp(static_cast<int>(std::ceil(down / kStep)), 2, 80);
                        for (int e = 0; e <= m; ++e) st.path.push_back(LimbNode{P3{t.p.x, t.p.y, t.p.z - down * e / m}, kThin});
                        measure(st);
                        sk.limbs.push_back(std::move(st));
                        t.p.z = std::max(0.0, low);
                    }
                    out.push_back({on, t, size_on(q)});
                }
                return out;
            };
            if (p.kind == PlantPartKind::tiers) {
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
                    note_low(on, from.p.z);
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
                            const double rel = top_of(j).p.z / Hs;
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
                        for (int j = 0; j < stems; ++j) spike(top_limb[static_cast<std::size_t>(j)], top_of(j), std::min(1.0, top_of(j).p.z / Hs));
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
                    case PlantPartWhere::foot:
                        // a skirt of tiers around the foot of each stem, from the ground up
                        for (int j = 0; j < stems; ++j) spike(j, foot_of(j), 1.0);
                        break;
                    case PlantPartWhere::under:
                        // a stack that hangs under each tip, its top under what sits there
                        for (const Hang& hg : hangs()) {
                            LimbNode from = hg.at;
                            from.p.z = std::max(0.0, from.p.z - std::max(0.1, tall * hg.f));
                            spike(hg.limb, from, hg.f);
                        }
                        break;
                }
                continue;
            }
            if (p.kind != PlantPartKind::mass) {
                // ---- the other kinds: each one a solid, placed on its base and turned along its axis
                FeatureRng rb = r.fork(600 + pi);
                const double wide0 = p.wide * k, tall0 = (p.tall > 0 ? p.tall : part_tall(p.kind, p.form) * p.wide) * k, deep0 = p.deep * k;
                const bool hanging = p.kind == PlantPartKind::bell || (p.hangs && p.where != PlantPartWhere::foot) || p.where == PlantPartWhere::under;
                const auto place = [&](const P3& base, const P3& axis, double f, int limb, int index, int of, double turn, uint64_t key) {
                    FeatureRng rk = rb.fork(key);
                    const double g = f * rk.range(0.94, 1.06) * (1.0 + 0.3 * wp(key));
                    PartBody b;
                    b.part = static_cast<int>(pi), b.limb = limb, b.from = base, b.axis = unit(axis), b.turn = turn;
                    b.wide = std::max(1.0 / 32, wide0 * g), b.tall = std::max(1.0 / 32, tall0 * g), b.deep = deep0 * g;
                    b.index = index, b.count = of;
                    b.at = plus(base, b.axis, p.lift * k);
                    // (nothing under the ground: what would reach below it stands on it)
                    double across = 0, along = 0;
                    part_reach(p.kind, p.form, b.wide, b.tall, b.deep, across, along);
                    const double low = std::min(b.at.z - across * std::sqrt(std::max(0.0, 1.0 - b.axis.z * b.axis.z)), b.at.z + b.axis.z * along);
                    if (low < 0 && p.kind != PlantPartKind::orb) b.at.z -= low;
                    sk.bodies.push_back(b);
                    note_low(limb, std::min(b.at.z, b.at.z + b.axis.z * along) - 0.01);
                };
                // a cluster of `n` round a point: on a ring, the axis of each as the kind and its form say
                const auto cluster = [&](const P3& at, const P3& way, double f, int limb, int n, uint64_t key, bool hang) {
                    FeatureRng rc = rb.fork(key + 77);
                    const double turn_drawn = rc.uniform();
                    // (a fan stands across the view, turned only as far as the order lets the seed turn it)
                    const double turn0 = p.kind == PlantPartKind::spike && p.form == 1 ? 0.5 * wild(7000 + key) : turn_drawn;
                    const P3 up = hang ? P3{0, 0, -1} : (p.kind == PlantPartKind::spike ? way : P3{0, 0, 1});
                    const double ring = n > 1 ? std::max(0.5 * wide0 * f, 0.16 * n * wide0 * f) : 0.0;
                    for (int i = 0; i < n; ++i) {
                        const double az = turn0 + (i + 0.35 * wild(5000 + key + static_cast<uint64_t>(i))) / n;
                        const P3 out{detmath::cos_turns(az), detmath::sin_turns(az), 0};
                        P3 axis = up;
                        P3 base = plus(at, out, ring);
                        double size = 1.0;
                        if (p.kind == PlantPartKind::spike) {
                            if (p.form == 1) {
                                // a fan: in one upright plane, from one side to the other
                                const double a = n > 1 ? (-0.17 + 0.34 * i / (n - 1)) : 0.0;
                                const P3 side{detmath::cos_turns(turn0), detmath::sin_turns(turn0), 0};
                                axis = unit(plus(P3{up.x * detmath::cos_turns(a), up.y * detmath::cos_turns(a), up.z * detmath::cos_turns(a)}, side, detmath::sin_turns(a)));
                                base = at;
                            } else if (p.form == 2) {
                                // a burst: all ways from the point, as evenly as a spiral on a ball lays them
                                const double zz = 1.0 - 2.0 * (i + 0.5) / n, rr = std::sqrt(std::max(0.0, 1.0 - zz * zz));
                                const double az2 = turn0 + 0.381966 * i;
                                axis = P3{rr * detmath::cos_turns(az2), rr * detmath::sin_turns(az2), zz};
                                base = plus(at, axis, 0.15 * wide0 * f);
                            } else if (n > 1) {
                                axis = unit(plus(up, out, 0.25));
                            }
                        } else if (p.kind == PlantPartKind::shelf) {
                            axis = out;  // (a shelf stands out from where it is)
                            base = plus(at, out, 0.25 * wide0 * f);
                        } else if (p.kind == PlantPartKind::tube && n > 1) {
                            size = 0.62 + 0.38 * rc.fork(static_cast<uint64_t>(i)).uniform();  // (organ pipes: of other heights)
                        }
                        place(base, axis, f * size, limb, i, n, az, key * 64 + static_cast<uint64_t>(i));
                    }
                };
                switch (p.where) {
                    case PlantPartWhere::top:
                        for (int j = 0; j < stems; ++j) {
                            const int on = top_limb[static_cast<std::size_t>(j)];
                            const double f = stemless ? 1.0 : std::min(1.0, top_of(j).p.z / Hs);
                            cluster(top_of(j).p, P3{0, 0, 1}, f > 0 ? std::max(0.6, f) : 1.0, on, count, static_cast<uint64_t>(j), hanging);
                        }
                        break;
                    case PlantPartWhere::tips:
                        for (const int q : bearers(true)) {
                            const Limb& l = sk.limbs[static_cast<std::size_t>(q)];
                            const P3 way = l.level == 0 ? P3{0, 0, 1} : way_at(l, 1.0);
                            cluster(tip_of(q).p, way, size_on(q), l.level == 0 ? top_limb[static_cast<std::size_t>(q)] : q, count, 100 + static_cast<uint64_t>(q), hanging);
                        }
                        break;
                    case PlantPartWhere::along_arms:
                        for (const int q : bearers(false)) {
                            const Limb& l = sk.limbs[static_cast<std::size_t>(q)];
                            const double first = l.level == 0 ? (arch ? 0.08 : 0.3) : 0.3;
                            for (int i = 0; i < count; ++i) {
                                const double share = first + (1.0 - first) * (i + 0.5) / count;
                                const LimbNode on = at_length(l, share);
                                const P3 way = way_at(l, share);
                                // across the arm, level: to one side and the other in turn
                                P3 side = unit(P3{-way.y, way.x, 0});
                                if (side.x * side.x + side.y * side.y < 0.5) side = P3{1, 0, 0};
                                const double sgn = i % 2 ? -1.0 : 1.0;
                                const double f = size_on(q) * detmath::pow(p.shrink, static_cast<double>(i));
                                const uint64_t key = 200 + static_cast<uint64_t>(q) * 16 + static_cast<uint64_t>(i);
                                if (p.kind == PlantPartKind::shelf) place(plus(on.p, side, sgn * on.r), P3{side.x * sgn, side.y * sgn, 0}, f, q, i, count, 0, key);
                                else if (p.kind == PlantPartKind::spike) place(on.p, unit(plus(P3{0, 0, 1}, side, 0.6 * sgn)), f, q, i, count, 0, key);
                                else if (hanging) place(P3{on.p.x, on.p.y, std::max(0.0, on.p.z - on.r)}, P3{0, 0, -1}, f, q, i, count, 0, key);
                                else place(P3{on.p.x, on.p.y, on.p.z + on.r * 0.5}, P3{0, 0, 1}, f, q, i, count, 0, key);
                            }
                        }
                        break;
                    case PlantPartWhere::around_stem:
                        for (int j = 0; j < stems; ++j) {
                            const Limb& stem = sk.limbs[static_cast<std::size_t>(j)];
                            const double from = arch ? std::min(p.from, 0.45) : p.from;
                            FeatureRng ro = rb.fork(1000 + static_cast<uint64_t>(j));
                            const double turn0 = ro.uniform();
                            for (int i = 0; i < count; ++i) {
                                const double t = arch ? from + (1 - 2 * from) * (i + 0.5) / count : from + (1 - from) * (i + 0.5) / count;
                                const LimbNode on = stemless ? foot_of(j) : node_at(stem, t);
                                // round the stem: half a turn from the one below (a shelf alternately, or all to one side, or in a spiral); the
                                // others by the golden angle
                                const double az = p.kind == PlantPartKind::shelf ? (p.form == 1 ? turn0 : (p.form == 2 ? turn0 + 0.381966 * i : turn0 + 0.5 * i)) : turn0 + 0.381966 * i;
                                const P3 out{detmath::cos_turns(az), detmath::sin_turns(az), 0};
                                const double f = detmath::pow(p.shrink, static_cast<double>(i)) * (stem.path.back().p.z / Hs < 0.99 && !arch && !stemless ? 0.85 : 1.0);
                                const uint64_t key = 400 + static_cast<uint64_t>(j) * 16 + static_cast<uint64_t>(i);
                                const bool centred = p.kind == PlantPartKind::cap || p.kind == PlantPartKind::plate || p.kind == PlantPartKind::orb;
                                if (centred && !hanging) place(on.p, P3{0, 0, 1}, f, j, i, count, az, key);
                                else if (centred) place(on.p, P3{0, 0, -1}, f, j, i, count, az, key);
                                else if (p.kind == PlantPartKind::shelf) place(plus(on.p, out, on.r * 0.8), out, f, j, i, count, az, key);
                                else if (p.kind == PlantPartKind::spike) place(plus(on.p, out, on.r * 0.8), unit(plus(out, P3{0, 0, 1}, 0.35)), f, j, i, count, az, key);
                                else if (hanging) place(plus(on.p, out, on.r + 0.3 * wide0 * f), P3{0, 0, -1}, f, j, i, count, az, key);
                                else place(plus(P3{on.p.x, on.p.y, on.p.z - 0.2 * tall0 * f}, out, on.r + 0.45 * wide0 * f), P3{0, 0, 1}, f, j, i, count, az, key);
                            }
                        }
                        break;
                    case PlantPartWhere::foot:
                        for (int j = 0; j < stems; ++j) {
                            const LimbNode f0 = foot_of(j);
                            FeatureRng ro = rb.fork(2000 + static_cast<uint64_t>(j));
                            const double turn0 = ro.uniform();
                            const double ring = foot_reach(j) + 0.5 * wide0 + 0.01;
                            for (int i = 0; i < count; ++i) {
                                const double az = turn0 + (i + 0.3 * wild(6000 + static_cast<uint64_t>(i))) / count;
                                const P3 out{detmath::cos_turns(az), detmath::sin_turns(az), 0};
                                const P3 base{f0.p.x + out.x * ring, f0.p.y + out.y * ring, 0};
                                const uint64_t key = 600 + static_cast<uint64_t>(j) * 16 + static_cast<uint64_t>(i);
                                const double f = detmath::pow(p.shrink, static_cast<double>(i));
                                if (p.kind == PlantPartKind::shelf) place(plus(base, out, -0.25 * wide0), out, f, j, i, count, az, key);
                                else if (p.kind == PlantPartKind::spike) place(base, unit(plus(P3{0, 0, 1}, out, 0.45)), f, j, i, count, az, key);
                                else if (p.kind == PlantPartKind::bell) place(P3{base.x, base.y, tall0 * f}, P3{0, 0, -1}, f, j, i, count, az, key);
                                else place(base, P3{0, 0, 1}, f, j, i, count, az, key);
                            }
                        }
                        break;
                    case PlantPartWhere::under: {
                        uint64_t key = 800;
                        for (const Hang& hg : hangs()) cluster(hg.at.p, P3{0, 0, -1}, hg.f, hg.limb, count, key++, true);
                        break;
                    }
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
                // (a mass that floats: lifted from where it is carried, up, or down if it hangs)
                if (p.lift > 0) m.at.z += (p.where == PlantPartWhere::under ? -1.0 : 1.0) * p.lift * k;
                if (m.at.z - m.wz < 0 && p.lift > 0) m.at.z = m.wz, m.grounded = true;
                sk.masses.push_back(m);
                note_low(limb, m.at.z - m.wz);
            };
            switch (p.where) {
                case PlantPartWhere::top:
                    for (int j = 0; j < stems; ++j) {
                        const LimbNode on = top_of(j);
                        const bool shorter = sk.limbs[static_cast<std::size_t>(j)].path.back().p.z / Hs < 0.99 && !arch && !pads;
                        // over the top of the stem, and of the arms that rise from it
                        double over = 0;
                        if (rec.arms == Arms::top)
                            for (const Limb& l : sk.limbs)
                                if (l.parent == top_limb[static_cast<std::size_t>(j)] && l.level >= 1 && !l.spike && !l.stilt && !l.pad && !l.stalk) over = std::max(over, l.path.back().p.z - on.p.z);
                        if (count <= 1) {
                            add(on, shorter ? 0.8 : 1.0, top_limb[static_cast<std::size_t>(j)], std::min(1.0, p.flat_below) - 0.3, static_cast<uint64_t>(j), over);
                            continue;
                        }
                        // several: a cluster round the top
                        for (int i = 0; i < count; ++i) {
                            const double az = phase + static_cast<double>(i) / count;
                            const double ring = 0.3 * p.wide * k * std::sqrt(static_cast<double>(count));
                            const LimbNode at{P3{on.p.x + ring * detmath::cos_turns(az), on.p.y + ring * detmath::sin_turns(az), on.p.z}, on.r};
                            add(at, (shorter ? 0.8 : 1.0) * detmath::pow(p.shrink, static_cast<double>(i)), top_limb[static_cast<std::size_t>(j)], std::min(1.0, p.flat_below) - 0.3,
                                static_cast<uint64_t>(j) * 16 + static_cast<uint64_t>(i) + 1000, over);
                        }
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
                        const bool droop = rec.attitude == Attitude::droop && rec.arms != Arms::fork && l.level >= 1 && !l.pad;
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
                        for (int i = 0; i < count; ++i)
                            add(at_length(l, first + (1.0 - first) * (i + 0.5) / count), size_on(q) * detmath::pow(p.shrink, static_cast<double>(i)), q, droop ? 0.0 : 0.35,
                                static_cast<uint64_t>(q) * 8 + static_cast<uint64_t>(i));
                    }
                    break;
                case PlantPartWhere::around_stem:
                    for (int j = 0; j < stems; ++j) {
                        const Limb& stem = sk.limbs[static_cast<std::size_t>(j)];
                        const double from = arch ? std::min(p.from, 0.45) : p.from;
                        for (int i = 0; i < count; ++i) {
                            const double t = arch ? from + (1 - 2 * from) * (i + 0.5) / count : from + (1 - from) * (i + 0.5) / count;
                            add(stemless ? foot_of(j) : node_at(stem, t), detmath::pow(p.shrink, static_cast<double>(i)) * (stem.path.back().p.z / Hs < 0.99 && !arch && !stemless ? 0.85 : 1.0), j,
                                arch ? 0.3 : 0.0, static_cast<uint64_t>(j) * 8 + static_cast<uint64_t>(i));
                        }
                    }
                    break;
                case PlantPartWhere::foot:
                    // masses on the ground round the foot of each stem, close enough to meet it
                    for (int j = 0; j < stems; ++j) {
                        const LimbNode f0 = foot_of(j);
                        for (int i = 0; i < count; ++i) {
                            const double az = phase + (i + 0.3 * wild(7000 + static_cast<uint64_t>(i))) / count;
                            const double ring = foot_reach(j) + 0.3 * p.wide * k * (count > 1 ? 1.0 : 0.0);
                            const LimbNode at{P3{f0.p.x + ring * detmath::cos_turns(az), f0.p.y + ring * detmath::sin_turns(az), 0}, 0};
                            add(at, detmath::pow(p.shrink, static_cast<double>(i)), -1, 1.0, 5000 + static_cast<uint64_t>(j) * 16 + static_cast<uint64_t>(i));
                        }
                    }
                    break;
                case PlantPartWhere::under:
                    for (const Hang& hg : hangs())
                        for (int i = 0; i < count; ++i) {
                            const double az = phase + static_cast<double>(i) / count;
                            const double ring = count > 1 ? 0.25 * p.wide * k * hg.f : 0.0;
                            const LimbNode at{P3{hg.at.p.x + ring * detmath::cos_turns(az), hg.at.p.y + ring * detmath::sin_turns(az), hg.at.p.z}, hg.at.r};
                            // (it hangs: its top where it hangs from)
                            add(at, hg.f * detmath::pow(p.shrink, static_cast<double>(i)), hg.limb, -0.95, 6000 + static_cast<uint64_t>(hg.limb) * 16 + static_cast<uint64_t>(i));
                        }
                    break;
            }
        }

    // ---- what the foot adds: fins, a bulb, a mound, round the foot of each stem
    if (rec.foot == FootKind::fins || rec.foot == FootKind::bulb || rec.foot == FootKind::mound) {
        FeatureRng rf = r.fork(960);
        const double turn0 = rf.uniform();
        for (int j = 0; j < stems; ++j) {
            const LimbNode f0 = foot_of(j);
            FootBody fb;
            fb.stem = j, fb.at = f0.p, fb.r = stemless ? 0.0 : f0.r, fb.n = rec.foot_n, fb.turn = turn0 + 0.37 * j;
            const double hj = sk.limbs[static_cast<std::size_t>(j)].path.back().p.z;
            if (rec.foot == FootKind::fins) fb.size = rec.foot_by > 0 ? rec.foot_by * k : std::max(0.08, std::min(0.45 * std::max(hj, 0.2), 4.0 * std::max(f0.r, 0.03)));
            else if (rec.foot == FootKind::bulb) fb.size = rec.foot_by * 2 * std::max(f0.r, 0.03);
            else fb.size = rec.foot_by > 0 ? rec.foot_by * k : 8 * std::max(f0.r, 0.04);
            sk.feet.push_back(fb);
        }
    }

    // ---- a plant that floats: all of it so far over the ground, and nothing of it stands there
    if (rec.foot == FootKind::floats) {
        sk.lift = rec.foot_by * k;
        for (Limb& l : sk.limbs) {
            for (LimbNode& n : l.path) n.p.z += sk.lift;
            l.roots = l.roots_end = false;
        }
        for (MassBody& m : sk.masses) m.at.z += sk.lift, m.from.z += sk.lift, m.grounded = false;
        for (TierStack& t : sk.tiers) t.tip.z += sk.lift, t.end.z += sk.lift;
        for (WildTop& w : sk.wilds) w.at.z += sk.lift;
        for (PartBody& b : sk.bodies) b.at.z += sk.lift, b.from.z += sk.lift;
        for (FootBody& f : sk.feet) f.at.z += sk.lift;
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
    for (const PartBody& b : sk.bodies) {
        const PlantPart& p = rec.bears[static_cast<std::size_t>(b.part)];
        double across = 0, along = 0;
        part_reach(p.kind, p.form, b.wide, b.tall, b.deep, across, along);
        for (const double t : {0.0, 1.0}) {
            const P3 c = plus(b.at, b.axis, t * along);
            sk.left = std::min(sk.left, c.x - across), sk.right = std::max(sk.right, c.x + across);
            sk.top = std::max(sk.top, c.z + across);
            sk.back = std::min(sk.back, c.y - across), sk.front = std::max(sk.front, c.y + across);
        }
    }
    for (const FootBody& f : sk.feet) {
        const double reach = rec.foot == FootKind::fins ? f.r + 0.8 * f.size : 0.5 * f.size;
        const double up = rec.foot == FootKind::fins ? f.size : (rec.foot == FootKind::bulb ? 0.8 * f.size : 0.3 * f.size);
        sk.left = std::min(sk.left, f.at.x - reach), sk.right = std::max(sk.right, f.at.x + reach);
        sk.top = std::max(sk.top, f.at.z + up);
        sk.back = std::min(sk.back, f.at.y - reach), sk.front = std::max(sk.front, f.at.y + reach);
    }
    // (wild limbs are grown as they are drawn, in their field; what they bear sits at their tips and along them)
    double more_x = 0, more_y = 0, more_z = 0;
    for (const PlantPart& p : rec.bears) {
        if (p.where != PlantPartWhere::tips && p.where != PlantPartWhere::along_arms && p.where != PlantPartWhere::under) continue;
        const bool mass = p.kind == PlantPartKind::mass;
        if (mass || p.kind == PlantPartKind::tiers) {
            more_x = std::max(more_x, std::max(0.09, p.wide * 0.5 * k) * 1.1);
            more_y = std::max(more_y, std::max(0.09, (mass && p.deep > 0 ? p.deep : p.wide) * 0.5 * k) * 1.1);
            more_z = std::max(more_z, mass ? std::max(0.15, p.tall * k) * 1.1 : (p.tall > 0 ? p.tall : 0.9 * p.wide) * k + 0.1);
        } else {
            double across = 0, along = 0;
            part_reach(p.kind, p.form, p.wide * k * 1.3, (p.tall > 0 ? p.tall : part_tall(p.kind, p.form) * p.wide) * k * 1.3, p.deep * k * 1.3, across, along);
            const double far = std::max(across, along) + p.lift * k + 0.05;
            more_x = std::max(more_x, far), more_y = std::max(more_y, far), more_z = std::max(more_z, far);
        }
    }
    for (const WildTop& w : sk.wilds) {
        sk.left = std::min(sk.left, w.at.x - w.half - more_x), sk.right = std::max(sk.right, w.at.x + w.half + more_x);
        sk.top = std::max(sk.top, w.at.z + w.tall + more_z);
        sk.back = std::min(sk.back, w.at.y - more_y), sk.front = std::max(sk.front, w.at.y + more_y);
    }
    return sk;
}

}  // namespace spritegen::tiles::detail
