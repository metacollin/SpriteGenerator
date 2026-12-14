// Tile generator: plants as records (see flora.hpp): species from a seed.
//
// A species is drawn from all that the model can draw. There is no table of
// which parts suit which skeletons, and there are no rules of form: a habit,
// a course of the stem, a way of branching and an order are drawn each on its
// own, then up to three parts of any kind at any place, and for every setting
// a number from its full range. Eight numbers in ten come from the usual part
// of a range, where plants are of a size with the known ones; thirteen in a
// hundred come from anywhere in the range, and seven from one of its ends:
// very tall and thin, squat and broad, a huge crown on a thread of a stem, a
// small one on a trunk as thick as the plant, many stems, many arms, deep
// forks, long droops, tight spirals, wide arches, closed rings, bare
// skeletons.
//
// How large the species is is a setting of its own: the proportions are
// drawn first, then a size (the larger of the width and the height of its
// largest individual: half a tile to nearly four tiles, mostly one to two
// and a half; a shrub a third of a tile to two, mostly a half to one), and
// all its lengths are set to it by one factor. So a plant of the strangest
// proportions is still of a size with the others, most of the time.
//
// Nothing is drawn again for how it looks. A species with more parts than a
// picture holds has its counts lowered. Only what is broken is drawn again,
// from the next fork of the seed: a record that does not fit the largest
// size, an empty picture, a plant in pieces or off its foot, a lost limb.
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "flora_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

namespace {

double hundredths(double v) { return std::round(v * 100.0) / 100.0; }

// A number of the range from lo to hi, in hundredths (a record reads back as it was written): eight times in ten
// from its usual part, thirteen times in a hundred from anywhere in the range, seven times from one of its ends.
// Where the range does not start at nothing, "anywhere" is by ratio: as often so many times smaller as larger.
double span(FeatureRng& r, double lo, double hi, double usual_lo, double usual_hi) {
    const int from = r.below(100);
    const double u = r.uniform();
    if (from >= 20) return hundredths(usual_lo + (usual_hi - usual_lo) * u);
    const double t = from >= 7 ? u : (u < 0.5 ? 0.2 * u : 1.0 - 0.2 * (1.0 - u));
    if (lo > 0) return std::clamp(hundredths(lo * detmath::exp2(t * detmath::log2(hi / lo))), lo, hi);
    return hundredths(lo + (hi - lo) * t);
}

// ... and a whole number, the same way.
int count(FeatureRng& r, int lo, int hi, int usual_lo, int usual_hi) {
    const int from = r.below(100);
    const double u = r.uniform();
    const auto in = [&](int a, int b) { return std::min(b, a + static_cast<int>(u * (b - a + 1))); };
    if (from >= 20) return in(usual_lo, usual_hi);
    if (from >= 7) return in(lo, hi);
    return u < 0.5 ? lo : hi;
}

// One of n, each as likely as the others.
int any(FeatureRng& r, int n) { return r.below(n); }

// The colours of a part: leaves mostly; needles; or in bloom.
PlantRole foliage(FeatureRng& r, bool tiers) {
    const int k = r.below(20);
    const int needles = tiers ? 8 : 2, leaves = tiers ? 7 : 12;
    if (k < needles) return PlantRole::needle;
    if (k < needles + leaves) return PlantRole::leaf;
    return static_cast<PlantRole>(static_cast<int>(PlantRole::white) + k % 5);
}

PlantPart draw_part(FeatureRng& r) {
    PlantPart m;
    const bool tiers = r.below(100) < 38;
    m.kind = tiers ? PlantPartKind::tiers : PlantPartKind::mass;
    m.where = static_cast<PlantPartWhere>(any(r, 4));
    const bool many = m.where != PlantPartWhere::top;  // (several of them: each is smaller, mostly)
    if (tiers) {
        m.count = count(r, 1, 12, 2, 5);
        m.count_hi = std::min(12, m.count + count(r, 0, 4, 0, 2));
        if (m.where == PlantPartWhere::around_stem) m.from = span(r, 0, 0.95, 0.1, 0.45);
        m.wide = many && m.where != PlantPartWhere::around_stem ? span(r, 0.05, 3, 0.25, 0.6) : span(r, 0.05, 3, 0.4, 1.2);
        m.tall = 0;
        const bool own_height = r.chance(0.5);
        if (own_height) m.tall = span(r, 0.05, 3, 0.3, 1.0);
        m.profile = static_cast<TierProfile>(any(r, kTierProfiles));
        const bool spaced = r.chance(0.4);
        if (spaced) m.spaced = span(r, 0, 0.9, 0.2, 0.6);
        m.plates = r.chance(0.4);
        m.role = foliage(r, true);
        return m;
    }
    if (m.where == PlantPartWhere::along_arms) m.count = m.count_hi = count(r, 1, 8, 1, 3);
    if (m.where == PlantPartWhere::around_stem) {
        m.count = m.count_hi = count(r, 1, 12, 1, 4);
        m.from = span(r, 0, 0.95, 0.2, 0.6);
    }
    m.wide = many ? span(r, 0.05, 3, 0.2, 0.6) : span(r, 0.05, 3, 0.4, 1.4);
    // (from a plate to a spire: so many times as tall as wide)
    const double slim = span(r, 0.1, 6, 0.5, 1.1);
    m.tall = hundredths(std::clamp(m.wide * slim, 0.05, 3.0));
    const bool shallow = r.chance(0.3);
    if (shallow) m.deep = hundredths(std::clamp(m.wide * span(r, 0.1, 2, 0.3, 0.8), 0.05, 3.0));
    const bool round = r.chance(0.5);
    if (!round) m.shape = span(r, 0.6, 10, 1, 5);
    const int cut = r.below(10);  // cut flat below; above; both
    if (cut == 0 || cut == 1 || cut == 3) m.flat_below = span(r, -0.8, 0.95, 0, 0.6);
    if (cut == 2 || cut == 3) m.flat_above = span(r, -0.8, 0.95, 0.2, 0.8);
    const bool hollow = r.below(100) < 18;
    if (hollow) {
        m.hollow = span(r, 0.1, 0.9, 0.4, 0.65);
        // a closed ring, or open to one side: by a crack, or wide
        const bool closed = r.below(100) < 45;
        const int side = any(r, kMassOpens);
        if (!closed) m.open = static_cast<MassOpen>(side);
        m.gap = closed ? 0.0 : span(r, 0.01, 0.9, 0.15, 0.45);
    }
    if (many && m.count > 1) m.shrink = span(r, 0.3, 1.6, 0.75, 1.1);
    m.role = foliage(r, false);
    return m;
}

PlantRecord draw(FeatureRng r, uint64_t seed, double& size) {
    PlantRecord p;
    p.name = generated_name(seed);
    const bool shrub = r.chance(0.2);
    // (how large it is to be: the larger of the width and the height of its largest individual, in tiles)
    size = shrub ? span(r, 0.3, 2.0, 0.45, 1.1) : span(r, 0.5, 3.7, 1.0, 2.5);
    p.habit = shrub ? PlantHabit::shrub : PlantHabit::tree;
    p.height_lo = shrub ? span(r, 0.05, 1.2, 0.15, 0.6) : span(r, 0.05, 3.2, 0.45, 1.6);
    const double taller = span(r, 1.0, 2.5, 1.15, 1.5);
    p.height_hi = hundredths(std::min(3.2, p.height_lo * taller));

    // ---- the course of its stem
    p.course = static_cast<StemCourse>(any(r, kStemCourses));
    switch (p.course) {
        case StemCourse::lean: p.course_by = span(r, 0, 1.5, 0.08, 0.4); break;
        case StemCourse::bow: p.course_by = span(r, 0, 1, 0.08, 0.3); break;
        case StemCourse::wavy:
            p.course_by = span(r, 0, 0.6, 0.05, 0.2);
            p.course_n = count(r, 1, 12, 2, 4);
            break;
        case StemCourse::zigzag:
            p.course_by = span(r, 0, 0.6, 0.05, 0.2);
            p.course_n = count(r, 2, 16, 3, 6);
            break;
        case StemCourse::spiral:
            p.course_by = span(r, 0, 0.6, 0.08, 0.25);
            p.course_n = count(r, 1, 10, 1, 3);
            break;
        case StemCourse::arch: p.course_by = span(r, 0.1, 3.5, 0.8, 2.0); break;
        default: break;
    }

    // ---- stems: one, six times in ten; or several from one foot
    const bool several = r.below(10) >= 6;
    if (several) {
        p.stems_lo = count(r, 2, 9, 2, 4);
        p.stems_hi = std::min(9, p.stems_lo + count(r, 0, 3, 0, 1));
        p.spread = span(r, 0, 2, 0.2, 0.6);
    }
    p.girth = span(r, 0.02, 1.5, 0.06, 0.22);
    p.taper = span(r, 0, 0.95, 0, 0.6);
    const int stem = r.below(10);  // swollen; jointed; both
    if (stem == 0 || stem == 1 || stem == 4) {
        p.swell_at = span(r, 0, 1, 0.2, 0.9);
        p.swell_by = span(r, 0.05, 4, 0.4, 1.2);
    }
    if (stem == 2 || stem == 3 || stem == 4) p.joints = count(r, 1, 24, 3, 8);

    // ---- how it branches, and how its arms leave the stem
    p.arms = static_cast<Arms>(any(r, kArmWays));
    const Attitude how = static_cast<Attitude>(any(r, 4));
    const auto attitude = [&] {
        p.attitude = how;
        if (how == Attitude::rise) p.attitude_by = std::round(span(r, -80, 89, 10, 60));
        if (how == Attitude::droop) {
            p.attitude_by = span(r, 0.05, 3, 0.5, 1.3);
            const bool crest = r.chance(0.5);
            if (crest) p.crest = span(r, 0, 1, 0.1, 0.6);
        }
        if (how == Attitude::square) p.attitude_by = span(r, 0.05, 2, 0.2, 0.7);
    };
    switch (p.arms) {
        case Arms::top:
            p.arms_lo = count(r, 1, 16, 3, 8);
            p.arms_hi = std::min(16, p.arms_lo + count(r, 0, 4, 0, 2));
            p.arm_long = span(r, 0.03, 2.5, 0.3, 0.9);
            attitude();
            break;
        case Arms::whorls:
            p.whorls_lo = count(r, 1, 8, 1, 3);
            p.whorls_hi = std::min(8, p.whorls_lo + count(r, 0, 2, 0, 1));
            p.arms_lo = count(r, 1, 12, 2, 5);
            p.arms_hi = std::min(12, p.arms_lo + count(r, 0, 3, 0, 1));
            p.arm_long = span(r, 0.03, 2.5, 0.25, 0.7);
            p.arm_from = span(r, 0, 1, 0.2, 0.6);
            p.arm_shrink = span(r, 0.3, 1.6, 0.7, 1.1);
            attitude();
            break;
        case Arms::alternate:
            p.arms_lo = count(r, 1, 16, 3, 7);
            p.arms_hi = std::min(16, p.arms_lo + count(r, 0, 4, 0, 2));
            p.arm_long = span(r, 0.03, 2.5, 0.25, 0.7);
            p.arm_from = span(r, 0, 1, 0.15, 0.5);
            p.arm_shrink = span(r, 0.3, 1.6, 0.75, 1.05);
            attitude();
            break;
        case Arms::fork:
            p.arms_lo = p.arms_hi = count(r, 1, 6, 2, 4);
            p.arm_long = span(r, 0.03, 2.5, 0.25, 0.6);
            p.arm_angle = std::round(span(r, 0, 90, 15, 45));
            p.arm_shrink = span(r, 0.3, 1.3, 0.65, 0.9);
            break;
        case Arms::wild:
            p.arm_long = span(r, 0.1, 2.5, 0.6, 1.2);
            p.arm_wide = span(r, 0.1, 1.6, 0.3, 0.7);
            break;
        default: break;
    }

    // ---- its order: strict, half of the time; or anything down to a tangle
    const bool strict = r.chance(0.5);
    if (!strict) p.order = span(r, 0, 1, 0, 1);

    // ---- what it bears: nothing, or up to three parts, of any kind, at any place
    static const int kLines[4] = {12, 44, 28, 16};
    int lines = 0;
    for (int at = r.below(100); lines < 3 && at >= kLines[lines]; ++lines) at -= kLines[lines];
    for (int n = 0; n < lines; ++n) {
        FeatureRng rp = r.fork(40 + static_cast<uint64_t>(n));
        p.bears.push_back(draw_part(rp));
    }

    // ---- fruit, bark, where it stands
    const bool fruit = r.chance(0.25);
    if (fruit) {
        p.fruit = count(r, 1, 24, 1, 8);
        p.fruit_on = count(r, 1, 8, 1, 4);
        const bool usual = r.chance(0.6);
        p.fruit_role = usual ? PlantRole::fruit : static_cast<PlantRole>(static_cast<int>(PlantRole::white) + any(r, 5));
    }
    p.bark_streaks = r.chance(0.5);
    const int bark = r.below(10);
    p.bark = bark < 5 ? PlantRole::bark : (bark < 7 ? PlantRole::pine_bark : PlantRole::pale_bark);
    bool bloom = false;
    for (const PlantPart& part : p.bears) bloom = bloom || part.role >= PlantRole::white;
    p.on = "grass forest";
    if (r.chance(0.2)) p.on += " dirt";
    if (r.chance(0.15)) p.on += " sand";
    if (r.chance(p.bears.empty() ? 0.5 : 0.1)) p.on += " cracked";
    if (!bloom && r.chance(0.25)) p.on += " snow";
    p.thick = r.chance(0.7) ? "forest" : "";
    p.plenty_top = shrub ? 70 + r.below(81) : 60 + r.below(71);
    p.plenty_side = p.plenty_top * 7 / 5;
    return p;
}

// All the lengths of a record, f times as large (what is a share of a length stays), within what a record may say.
void resize(PlantRecord& p, double f) {
    const auto to = [&](double& v, double lo, double hi) { v = std::clamp(hundredths(v * f), lo, hi); };
    to(p.height_lo, 0.05, 3.2), to(p.height_hi, p.height_lo, 3.2);
    to(p.spread, 0, 2), to(p.girth, 0.02, 1.5);
    const bool wild = p.arms == Arms::wild;
    if (p.arms != Arms::none) to(p.arm_long, wild ? 0.1 : 0.03, 2.5);
    if (wild) to(p.arm_wide, 0.1, 1.6);
    if (p.attitude == Attitude::square) to(p.attitude_by, 0.05, 2);
    if (p.course == StemCourse::arch) to(p.course_by, 0.1, 3.5);
    for (PlantPart& part : p.bears) {
        to(part.wide, 0.05, 3);
        if (part.kind == PlantPartKind::mass || part.tall > 0) to(part.tall, 0.05, 3);
        if (part.deep > 0) to(part.deep, 0.05, 3);
    }
}

// Sets a species to its size: first the counts of one with more parts than a picture holds are lowered, the
// largest of them by one, again and again; then all its lengths are set by one factor, until the larger of the
// width and the height of its largest individual is `size` tiles, and its picture never more than the largest
// there may be. The factor in all.
double fit(PlantRecord& p, double size) {
    for (int pass = 0; pass < 400; ++pass) {
        const detail::PlantReach reach = detail::plant_reach(p);
        if (reach.parts <= kPlantParts && reach.limbs <= 4000) break;
        int* most = &p.stems_hi;
        const auto offer = [&](int& v) {
            if (v > *most) most = &v;
        };
        offer(p.arms_hi), offer(p.whorls_hi);
        for (PlantPart& part : p.bears) offer(part.count_hi);
        if (p.arms == Arms::fork && (1 << p.arms_hi) >= *most) most = &p.arms_hi;
        if (*most <= 1) break;
        --*most;
        p.stems_lo = std::min(p.stems_lo, p.stems_hi), p.arms_lo = std::min(p.arms_lo, p.arms_hi), p.whorls_lo = std::min(p.whorls_lo, p.whorls_hi);
        if (p.arms == Arms::fork) p.arms_lo = p.arms_hi;
        for (PlantPart& part : p.bears) part.count = part.kind == PlantPartKind::mass ? part.count_hi : std::min(part.count, part.count_hi);
    }
    double by = 1;
    for (int pass = 0; pass < 80; ++pass) {
        const detail::PlantReach reach = detail::plant_reach(p);
        // (its size is that of the plant itself; the largest there may be is that of its picture, margin and all)
        const double now = std::max(0.05, std::max(reach.wide, reach.tall) - detail::kReachMargin);
        const double over = std::max(reach.wide / kPlantWide, reach.tall / kPlantTall);
        // (the first passes set it to its size; the later ones only keep it inside the largest)
        const double f = over > 1.0 ? 0.97 / over : (pass < 4 && (now > size * 1.04 || now < size * 0.96) ? size / now : 1.0);
        if (f == 1.0) break;
        const PlantRecord before = p;
        resize(p, f);
        if (p == before) {
            // It is at the ends of what a record may say. If it is still too large, its arms or its masses grow
            // from each to the next: they grow by less.
            bool eased = false;
            const auto ease = [&](double& k) {
                if (k > 1.0) k = std::max(1.0, hundredths(k - 0.05)), eased = true;
            };
            if (over > 1.0) {
                ease(p.arm_shrink);
                for (PlantPart& part : p.bears) ease(part.shrink);
            }
            if (!eased) break;
            continue;
        }
        by *= f;
    }
    return by;
}

const char* count_word(int n) {
    static const char* const kWords[] = {"no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen"};
    return n >= 0 && n <= 16 ? kWords[n] : "many";
}

std::string count_words(int lo, int hi) { return std::string(count_word(lo)) + (hi > lo ? std::string(" to ") + count_word(hi) : std::string()); }

std::string colour_words(PlantRole role) { return role >= PlantRole::white ? std::string(" in ") + role_name(role) + " bloom" : std::string(role == PlantRole::needle ? " of needles" : ""); }

std::string outline_word(const PlantPart& m) {
    if (m.tall >= 2 * m.wide) return "tall";
    if (m.wide >= 3 * m.tall) return "flat";
    if (m.flat_above < 1 && m.flat_below < 1) return m.shape >= 3.5 ? "square" : "flat";
    if (m.shape >= 3.5) return "square";
    if (m.shape < 0.95) return "star-shaped";
    if (m.shape <= 1.5) return "diamond";
    if (m.flat_below < 1) return "flat-bottomed";
    return m.shape > 2 ? "squarish" : "round";
}

}  // namespace

// What a record is, in words: its stems, its arms, what it bears.
std::string plant_note(const PlantRecord& p) {
    static const char* const kCourse[kStemCourses] = {"straight", "leaning", "bowed", "wavy", "zigzag", "spiral", ""};
    static const char* const kHow[4] = {"rising", "level", "drooping", "square"};
    std::string out;
    const bool one = p.stems_hi <= 1, arch = p.course == StemCourse::arch;
    const std::string stem_words = std::string(p.swell_by > 0 ? (p.swell_at < 0.5 ? "bottle-shaped " : "club-headed ") : "") + (p.joints ? "jointed " : "");
    const double stout = p.girth / std::max(0.05, (p.height_lo + p.height_hi) * 0.5);
    const std::string thick = stout >= 0.5 ? "massive " : (stout <= 0.03 ? "thread-thin " : "");
    if (arch && one) out = "an arch of a " + thick + stem_words + "stem";
    else if (arch) out = count_words(p.stems_lo, p.stems_hi) + " arches of " + thick + stem_words + "stems from one foot";
    else if (one) out = std::string(p.course == StemCourse::straight && stem_words.empty() && thick.empty() ? "a straight " : "a ") + thick + (p.course == StemCourse::straight ? "" : std::string(kCourse[static_cast<int>(p.course)]) + " ") + stem_words + "stem";
    else out = count_words(p.stems_lo, p.stems_hi) + " " + thick + (p.course == StemCourse::straight ? "" : std::string(kCourse[static_cast<int>(p.course)]) + " ") + stem_words + "stems from one foot";
    if (p.habit == PlantHabit::shrub) out = "a shrub: " + out;
    const std::string how = p.attitude == Attitude::rise && p.attitude_by < 0 ? "descending" : kHow[static_cast<int>(p.attitude)];
    const auto arms_words = [&](int lo, int hi) { return count_words(lo, hi) + " " + how + (lo == 1 && hi == 1 ? " arm" : " arms"); };
    switch (p.arms) {
        case Arms::top: out += ", " + (p.arms_hi == 1 ? "one " + how + " arm from its top" : "a wheel of " + arms_words(p.arms_lo, p.arms_hi)); break;
        case Arms::whorls: out += ", " + (p.whorls_hi == 1 ? std::string("a whorl") : count_words(p.whorls_lo, p.whorls_hi) + " whorls") + " of " + arms_words(p.arms_lo, p.arms_hi); break;
        case Arms::alternate: out += ", " + (p.arms_hi == 1 ? "one " + how + " arm from its side" : arms_words(p.arms_lo, p.arms_hi) + " to the left and the right in turn"); break;
        case Arms::fork:
            out += std::string(", forking ") + (p.arms_lo == 1 ? "once" : (p.arms_lo == 2 ? "twice" : std::string(count_word(p.arms_lo)) + " times"));
            break;
        case Arms::wild: out += ", wild limbs"; break;
        default: break;
    }
    if (p.order < 0.34) out += ", grown as a tangle";
    else if (p.order < 0.8) out += ", loosely grown";
    if (p.bears.empty()) out += ", bare";
    const bool armed = p.arms != Arms::none;
    for (const PlantPart& m : p.bears) {
        out += ", ";
        if (m.kind == PlantPartKind::tiers) {
            static const char* const kIn[kTierProfiles] = {"a cone", "a column", "a lens", "a funnel", "an hourglass"};
            out += count_words(m.count, m.count_hi) + (m.spaced > 0 ? " spaced" : "") + (m.plates ? (m.count_hi == 1 ? " plate" : " plates") : (m.count_hi == 1 ? " tier of boughs" : " tiers of boughs"));
            if (m.count_hi > 1) out += std::string(" in ") + kIn[static_cast<int>(m.profile)];
            switch (m.where) {
                case PlantPartWhere::top: out += arch ? " on a spike on its crest" : (one ? " on a spike on top" : " on a spike on each top"); break;
                case PlantPartWhere::tips: out += p.arms == Arms::wild ? " on a spike on every twig" : (armed ? " on a spike at every tip" : " on a spike on every top"); break;
                case PlantPartWhere::along_arms: out += p.arms == Arms::wild ? " along the twigs" : (armed ? " along every arm" : " along the stem"); break;
                default: out += arch ? " along its back" : " around the stem"; break;
            }
            out += colour_words(m.role);
            continue;
        }
        static const char* const kOpen[kMassOpens] = {"below", "above", "to the left", "to the right"};
        const std::string shape = outline_word(m);
        const std::string ring = m.hollow > 0 ? (m.gap > 0 ? std::string("hollow ") + shape + " mass open " + kOpen[static_cast<int>(m.open)] : std::string("closed ") + shape + " ring") : shape + " mass";
        const std::string rings = m.hollow > 0 ? (m.gap > 0 ? std::string("hollow ") + shape + " masses open " + kOpen[static_cast<int>(m.open)] : std::string("closed ") + shape + " rings") : shape + " masses";
        switch (m.where) {
            case PlantPartWhere::top: out += "a " + ring + (arch ? " on its crest" : (one ? " on top" : " on each top")); break;
            case PlantPartWhere::tips: out += rings + (p.arms == Arms::wild ? " on the twigs" : (armed ? " at the tips" : " on the tops")); break;
            case PlantPartWhere::along_arms:
                if (p.attitude == Attitude::droop && armed && p.arms != Arms::fork && p.arms != Arms::wild) out += "leaf hanging along the arms";
                else out += rings + (p.arms == Arms::wild ? " along the twigs" : (armed ? " along the arms" : " along the stem"));
                break;
            default: out += (m.count == 1 ? "a " + ring : std::string(count_word(m.count)) + " " + rings) + (arch ? " along its back" : " up the stem"); break;
        }
        out += colour_words(m.role);
    }
    if (p.fruit) out += ", with fruit";
    return out;
}

GeneratedPlant generate_plant(uint64_t seed) {
    const FeatureRng base(seed, salt("flora generated"));
    GeneratedPlant g;
    for (int attempt = 0;; ++attempt) {
        g.draws = attempt + 1;
        double size = 1;
        g.record = draw(base.fork(static_cast<uint64_t>(attempt)), seed, size);
        g.fitted = fit(g.record, size);
        g.record.note = plant_note(g.record);
        if (attempt >= 63) break;  // (never seen: the last one is kept as it is)
        // only what is broken is drawn again
        std::string fault = plant_fault(g.record);
        if (fault.empty()) fault = plant_drawn_fault(g.record, 0);
        if (fault.empty()) break;
        g.why = fault;
    }
    return g;
}

const GeneratedPlant& generated_plant_info(uint64_t seed) {
    static std::mutex lock;
    static std::map<uint64_t, std::unique_ptr<GeneratedPlant>> kept;
    const std::lock_guard<std::mutex> hold(lock);
    auto& slot = kept[seed];
    if (!slot) slot = std::make_unique<GeneratedPlant>(generate_plant(seed));
    return *slot;
}

const PlantRecord& generated_plant(uint64_t seed) { return generated_plant_info(seed).record; }

}  // namespace spritegen::tiles
