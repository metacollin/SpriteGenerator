// Tile generator: plants as records (see flora.hpp): species from a seed.
//
// A species is drawn from all that the model can draw. There is no table of
// which parts suit which skeletons, and there are no rules of form: a habit,
// a body (its cross-section, how its girth runs, how it ends, how it stands,
// a mark on it, its colour), a course of the stem, a way of branching and an
// order are drawn each on its own, then up to three parts of any kind at any
// place, each in any colour, with a mark of any kind or none, and for every
// setting a number from its full range. Eight numbers in ten come from the
// usual part of a range, where plants are of a size with the known ones;
// thirteen in a hundred come from anywhere in the range, and seven from one
// of its ends: very tall and thin, squat and broad, a huge crown on a thread
// of a stem, a small one on a trunk as thick as the plant, many stems, many
// arms, deep forks, long droops, tight spirals, wide arches, closed rings,
// bare skeletons, plants without a stem, plants that float.
//
// How large the species is is a setting of its own: the proportions are
// drawn first, then a size (the larger of the width and the height of its
// largest individual: half a tile to nearly four tiles, mostly one to two
// and a half; a shrub a third of a tile to two, mostly a half to one), and
// all its lengths are set to it by one factor. So a plant of the strangest
// proportions is still of a size with the others, most of the time.
//
// Leanings (leanings.hpp) steer the draws toward a theme. Every option of
// every choice has a place on the axes it means something on (round, tall,
// heavy, ornate, order, glow); its weight is multiplied by
// exp(4 pull (closeness - 0.5)), where closeness is one less the distance of
// its places from the leanings, on average. A number that means something on
// an axis is drawn as without leanings, and its place in its range is then
// pushed toward the leaning by 0.8 pull of the way. No weight becomes 0, and
// both ends of every range stay reachable; at pull 0 nothing moves, to the
// bit. (This is the one place where the generator knows what suits what: it
// moves weights toward a theme, it never removes a form.)
//
// Nothing is drawn again for how it looks. A species with more parts than a
// picture holds has its counts lowered. Only what is broken is drawn again,
// from the next fork of the seed: a record that does not fit the largest
// size, an empty picture, a picture larger than the detail layer places.
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "flora_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

namespace {

double hundredths(double v) { return std::round(v * 100.0) / 100.0; }

// ------------------------------------------------------------ leanings --

// The axes of the leanings, in the order of the struct.
enum Axis : int { kNoAxis = -1, kRound = 0, kTall, kHeavy, kOrnate, kOrder, kGlow };

// The places of an option on the axes it means something on (-1: none).
struct Profile {
    double round = -1, tall = -1, heavy = -1, ornate = -1, order = -1, glow = -1;
};

struct Lean {
    Leanings l;
    double of(int axis) const {
        switch (axis) {
            case kRound: return l.round;
            case kTall: return l.tall;
            case kHeavy: return l.heavy;
            case kOrnate: return l.ornate;
            case kOrder: return l.order;
            default: return l.glow;
        }
    }
    bool on() const { return l.pull > 0; }
    // what a weight is multiplied by: exp(4 pull (closeness - 0.5)); 1 for an option that means nothing on any axis
    double factor(const Profile& p) const {
        if (!on()) return 1.0;
        const double places[6] = {p.round, p.tall, p.heavy, p.ornate, p.order, p.glow};
        double sum = 0;
        int n = 0;
        for (int a = 0; a < 6; ++a)
            if (places[a] >= 0) sum += 1.0 - std::abs(places[a] - of(a)), ++n;
        if (n == 0) return 1.0;
        return detmath::exp2(4.0 * std::min(1.0, l.pull) * (sum / n - 0.5) * 1.4426950408889634);
    }
    // a place in a range pushed toward the leaning on an axis (`inverse`: where more of the number is less of the axis)
    double place(double u, int axis, bool inverse) const {
        if (!on() || axis < 0) return u;
        const double target = inverse ? 1.0 - of(axis) : of(axis);
        return std::clamp(u + 0.8 * std::min(1.0, l.pull) * (target - u), 0.0, 1.0);
    }
};

struct Option {
    double weight;
    Profile profile;
};

// One of the options, by their weights as the leanings move them: one draw.
int pick(FeatureRng& r, const Lean& lean, std::initializer_list<Option> options) {
    std::vector<double> w;
    double total = 0;
    for (const Option& o : options) {
        w.push_back(o.weight * lean.factor(o.profile));
        total += w.back();
    }
    const double u = r.uniform() * total;
    double run = 0;
    for (std::size_t k = 0; k < w.size(); ++k) {
        run += w[k];
        if (u < run) return static_cast<int>(k);
    }
    return static_cast<int>(w.size()) - 1;
}

// Whether: yes with the weight p, no with 1 - p, each leaned by its profile.
bool whether(FeatureRng& r, const Lean& lean, double p, const Profile& yes, const Profile& no = Profile{}) { return pick(r, lean, {{p, yes}, {1.0 - p, no}}) == 0; }

// A number of the range from lo to hi, in hundredths (a record reads back as it was written): eight times in ten
// from its usual part, thirteen times in a hundred from anywhere in the range, seven times from one of its ends.
// Where the range does not start at nothing, "anywhere" is by ratio: as often so many times smaller as larger. Its
// place in the range is then leaned on `axis`.
double span(FeatureRng& r, const Lean& lean, double lo, double hi, double usual_lo, double usual_hi, int axis = kNoAxis, bool inverse = false) {
    const int from = r.below(100);
    const double u = r.uniform();
    double v;
    if (from >= 20) v = hundredths(usual_lo + (usual_hi - usual_lo) * u);
    else {
        const double t = from >= 7 ? u : (u < 0.5 ? 0.2 * u : 1.0 - 0.2 * (1.0 - u));
        if (lo > 0) v = std::clamp(hundredths(lo * detmath::exp2(t * detmath::log2(hi / lo))), lo, hi);
        else v = hundredths(lo + (hi - lo) * t);
    }
    if (!lean.on() || axis < 0) return v;
    const bool ratio = lo > 0;
    const double at = ratio ? detmath::log2(std::max(lo, v) / lo) / detmath::log2(hi / lo) : (v - lo) / (hi - lo);
    const double moved = lean.place(std::clamp(at, 0.0, 1.0), axis, inverse);
    const double back = ratio ? lo * detmath::exp2(moved * detmath::log2(hi / lo)) : lo + (hi - lo) * moved;
    return std::clamp(hundredths(back), lo, hi);
}

// ... and a whole number, the same way.
int count(FeatureRng& r, const Lean& lean, int lo, int hi, int usual_lo, int usual_hi, int axis = kNoAxis, bool inverse = false) {
    const int from = r.below(100);
    const double u = r.uniform();
    const auto in = [&](int a, int b) { return std::min(b, a + static_cast<int>(u * (b - a + 1))); };
    int n;
    if (from >= 20) n = in(usual_lo, usual_hi);
    else if (from >= 7) n = in(lo, hi);
    else n = u < 0.5 ? lo : hi;
    if (!lean.on() || axis < 0 || hi <= lo) return n;
    const double moved = lean.place(static_cast<double>(n - lo) / (hi - lo), axis, inverse);
    return std::clamp(lo + static_cast<int>(std::lround(moved * (hi - lo))), lo, hi);
}

// ------------------------------------------------------------- choices --

// A colour: the roles, each with its place on the axes. `w` the weights of the families: the leaf and the needle,
// the barks, fruit, the flowers, and the four that are no tree's (glow, crystal, flesh, moss). Each has a place on
// two or three axes only, and the places are spread, so that one set of leanings favours a few colours (a theme
// reads by its colours first): the leaf is round and unlit, the needle angular and tall, the dark bark massive, the
// pale one light and plain; white is ordered and a little lit, yellow round and lit, pink round and rich, violet
// angular and tall, red bold and wild; the glow role glows, crystal is angular, ordered and lit, flesh round and
// massive, moss massive, plain and wild.
PlantRole colour(FeatureRng& r, const Lean& lean, double leaf, double needle, double barks, double fruit, double flowers, double others) {
    const int k = pick(r, lean,
                       {{leaf, {.round = 0.75, .ornate = 0.3, .glow = 0.0}},
                        {needle, {.round = 0.0, .tall = 0.9, .glow = 0.0}},
                        {barks, {.heavy = 1.0, .glow = 0.0}},
                        {barks * 0.6, {.tall = 0.9, .heavy = 0.7}},
                        {barks * 0.8, {.heavy = 0.15, .ornate = 0.1}},
                        {fruit, {.round = 1.0, .ornate = 0.8}},
                        {flowers, {.heavy = 0.2, .order = 1.0, .glow = 0.6}},
                        {flowers, {.round = 0.8, .glow = 0.85}},
                        {flowers, {.round = 1.0, .heavy = 0.3, .ornate = 1.0}},
                        {flowers, {.round = 0.1, .tall = 0.8, .ornate = 0.7}},
                        {flowers, {.heavy = 0.8, .ornate = 0.9, .order = 0.1}},
                        {others, {.glow = 1.0}},
                        {others, {.round = 0.0, .order = 0.8, .glow = 0.85}},
                        {others, {.round = 1.0, .heavy = 0.9}},
                        {others, {.heavy = 0.8, .ornate = 0.0, .order = 0.1, .glow = 0.0}}});
    return static_cast<PlantRole>(k);
}

// A mark: none, or one of the eight, so many, in a colour.
PlantMark mark_of(FeatureRng& r, const Lean& lean, double p) {
    PlantMark m;
    if (!whether(r, lean, p, {.ornate = 0.9}, {.ornate = 0.05})) return m;
    const int k = pick(r, lean,
                       {{1, {.ornate = 0.5, .order = 0.3}},
                        {1, {.round = 0.7, .ornate = 0.6, .order = 1.0}},
                        {1, {.round = 0.8, .ornate = 1.0, .order = 0.7}},
                        {1, {.round = 1.0, .ornate = 0.8, .order = 0.2}},
                        {1, {.round = 0.2, .ornate = 0.6, .order = 1.0}},
                        {1, {.ornate = 0.8, .order = 0.8}},
                        {1, {.round = 0.0, .heavy = 0.3, .ornate = 0.7}},
                        {1, {.ornate = 0.9, .order = 0.2, .glow = 0.7}}});
    m.kind = static_cast<MarkKind>(k + 1);
    const bool counted = r.chance(0.5);
    if (counted) m.count = count(r, lean, 1, 32, 3, 10, kOrnate);
    m.role = colour(r, lean, 0.12, 0.05, 0.15, 0.08, 0.08, 0.08);
    return m;
}

PlantPart draw_part(FeatureRng& r, const Lean& lean) {
    PlantPart m;
    m.kind = static_cast<PlantPartKind>(pick(r, lean,
                                             {{1, {.round = 0.8, .heavy = 0.7, .glow = 0.1}},
                                              {1, {.round = 0.2, .tall = 0.85, .order = 0.8, .glow = 0.1}},
                                              {1, {.round = 1.0, .tall = 0.3, .heavy = 0.75}},
                                              {1, {.round = 0.55, .heavy = 0.6, .order = 0.8}},
                                              {1, {.round = 0.45, .tall = 0.1, .order = 0.9}},
                                              {1, {.round = 1.0, .ornate = 0.6, .glow = 0.75}},
                                              {1, {.round = 0.6, .tall = 0.9, .order = 0.8}},
                                              {1, {.round = 0.9, .ornate = 0.6, .glow = 0.6}},
                                              {1, {.round = 0.0, .heavy = 0.2, .ornate = 0.6, .glow = 0.45}},
                                              {1, {.round = 1.0, .heavy = 0.0, .ornate = 1.0}}}));
    m.where = static_cast<PlantPartWhere>(pick(r, lean,
                                               {{1, {.ornate = 0.3, .order = 0.8}},
                                                {1, {.ornate = 0.6, .order = 0.7}},
                                                {1, {.ornate = 0.9}},
                                                {1, {.tall = 0.8, .order = 0.8}},
                                                {1, {.tall = 0.0, .heavy = 0.7}},
                                                {1, {.heavy = 0.2, .ornate = 0.7, .glow = 0.6}}}));
    const bool mass = m.kind == PlantPartKind::mass, tiers = m.kind == PlantPartKind::tiers;
    const bool many = m.where != PlantPartWhere::top;  // (several of them: each is smaller, mostly)
    if (tiers) {
        m.count = count(r, lean, 1, 12, 2, 5, kOrnate);
        const int more = count(r, lean, 0, 4, 0, 2, kOrnate);
        m.count_hi = std::min(12, m.count + more);
        if (m.where == PlantPartWhere::around_stem) m.from = span(r, lean, 0, 0.95, 0.1, 0.45);
        m.wide = many && m.where != PlantPartWhere::around_stem ? span(r, lean, 0.05, 3, 0.25, 0.6, kHeavy) : span(r, lean, 0.05, 3, 0.4, 1.2, kHeavy);
        m.tall = 0;
        const bool own_height = r.chance(0.5);
        if (own_height) m.tall = span(r, lean, 0.05, 3, 0.3, 1.0, kTall);
        m.profile = static_cast<TierProfile>(pick(r, lean,
                                                  {{1, {.round = 0.0, .tall = 0.8}},
                                                   {1, {.tall = 1.0, .order = 1.0}},
                                                   {1, {.round = 1.0}},
                                                   {1, {.tall = 0.2, .ornate = 0.6}},
                                                   {1, {.ornate = 0.8, .order = 0.8}}}));
        const bool spaced = whether(r, lean, 0.4, {.heavy = 0.3, .ornate = 0.6});
        if (spaced) m.spaced = span(r, lean, 0, 0.9, 0.2, 0.6);
        m.plates = whether(r, lean, 0.4, {.round = 0.6, .order = 0.9}, {.round = 0.2});
    } else if (mass) {
        const int places = m.where == PlantPartWhere::along_arms ? 8 : 12;
        const bool counted = m.where == PlantPartWhere::along_arms || m.where == PlantPartWhere::around_stem || m.where == PlantPartWhere::foot;
        if (counted) m.count = m.count_hi = count(r, lean, 1, places, 1, 4, kOrnate);
        if (m.where == PlantPartWhere::around_stem) m.from = span(r, lean, 0, 0.95, 0.2, 0.6);
        m.wide = many ? span(r, lean, 0.05, 3, 0.2, 0.6, kHeavy) : span(r, lean, 0.05, 3, 0.4, 1.4, kHeavy);
        // (from a plate to a spire: so many times as tall as wide)
        const double slim = span(r, lean, 0.1, 6, 0.5, 1.1, kTall);
        m.tall = hundredths(std::clamp(m.wide * slim, 0.05, 3.0));
        const bool shallow = r.chance(0.3);
        if (shallow) m.deep = hundredths(std::clamp(m.wide * span(r, lean, 0.1, 2, 0.3, 0.8), 0.05, 3.0));
        const bool round = whether(r, lean, 0.5, {.round = 1.0}, {.round = 0.0});
        if (!round) m.shape = span(r, lean, 0.6, 10, 1, 5, kRound, true);
        const int cut = r.below(10);  // cut flat below; above; both
        if (cut == 0 || cut == 1 || cut == 3) m.flat_below = span(r, lean, -0.8, 0.95, 0, 0.6);
        if (cut == 2 || cut == 3) m.flat_above = span(r, lean, -0.8, 0.95, 0.2, 0.8);
        const bool hollow = whether(r, lean, 0.18, {.round = 0.8, .ornate = 0.8, .order = 0.7});
        if (hollow) {
            m.hollow = span(r, lean, 0.1, 0.9, 0.4, 0.65);
            // a closed ring, or open to one side: by a crack, or wide
            const bool closed = whether(r, lean, 0.45, {.order = 1.0}, {.order = 0.2});
            const int side = r.below(kMassOpens);
            if (!closed) m.open = static_cast<MassOpen>(side);
            m.gap = closed ? 0.0 : span(r, lean, 0.01, 0.9, 0.15, 0.45);
        }
        if (many && m.count > 1) m.shrink = span(r, lean, 0.3, 1.6, 0.75, 1.1);
    } else {
        // the other kinds: how many at the place, how wide, how tall for their width, of which form (what is not drawn is
        // as a record that does not say it reads: tall by the kind, from 0.3 up the stem)
        m.tall = 0, m.from = 0.3;
        const bool must = m.where == PlantPartWhere::along_arms || m.where == PlantPartWhere::around_stem || m.where == PlantPartWhere::foot;
        const bool cluster = whether(r, lean, must ? 1.0 : 0.4, {.ornate = 0.8});
        if (cluster) {
            m.count = count(r, lean, 1, 12, must ? 2 : 2, must ? 6 : 5, kOrnate);
            const int more = count(r, lean, 0, 4, 0, 1, kOrnate);
            m.count_hi = std::min(12, m.count + more);
        }
        if (m.where == PlantPartWhere::around_stem) m.from = span(r, lean, 0, 0.95, 0.15, 0.6);
        const bool alone = m.count_hi <= 1 && (m.where == PlantPartWhere::top || m.where == PlantPartWhere::under);
        m.wide = alone ? span(r, lean, 0.03, 3, 0.25, 1.0, kHeavy) : span(r, lean, 0.03, 3, 0.1, 0.4, kHeavy);
        const int forms = part_forms(m.kind);
        switch (m.kind) {
            case PlantPartKind::cap:
                m.form = pick(r, lean,
                              {{1, {.round = 1.0}},
                               {1, {.round = 0.6, .tall = 0.0}},
                               {1, {.round = 0.9, .tall = 0.7}},
                               {1, {.round = 0.0, .tall = 0.8}},
                               {1, {.round = 0.5, .ornate = 0.6, .glow = 0.6}},
                               {1, {.round = 0.9, .ornate = 0.7}}});
                break;
            case PlantPartKind::shelf: m.form = pick(r, lean, {{1, {.order = 0.8}}, {1, {.ornate = 0.2, .order = 0.5}}, {1, {.ornate = 0.8, .order = 1.0}}}); break;
            case PlantPartKind::pod:
                m.form = pick(r, lean, {{1, {.round = 1.0}}, {1, {.round = 0.9, .tall = 0.6}}, {1, {.round = 0.7, .ornate = 0.6, .glow = 0.6}}, {1, {.round = 0.2, .tall = 0.9}}});
                break;
            case PlantPartKind::tube: m.form = pick(r, lean, {{1, {.round = 0.4, .order = 0.9}}, {1, {.round = 0.9, .ornate = 0.8}}}); break;
            case PlantPartKind::spike: m.form = pick(r, lean, {{1, {.ornate = 0.2}}, {1, {.ornate = 0.7, .order = 0.9}}, {1, {.ornate = 1.0, .order = 0.8, .glow = 0.6}}}); break;
            default: break;
        }
        (void)forms;
        const bool own_tall = whether(r, lean, 0.6, {.tall = 0.6});
        if (own_tall) m.tall = hundredths(std::clamp(m.wide * span(r, lean, 0.1, 8, 0.4, 2.0, kTall) * detail::part_tall(m.kind, m.form), 0.03, 3.0));
        const bool deep = r.chance(0.2);
        if (deep) m.deep = hundredths(std::clamp(m.wide * span(r, lean, 0.2, 3, 0.5, 1.6), 0.03, 3.0));
        if (m.kind == PlantPartKind::spike) {
            const bool faces = r.chance(0.6);
            if (faces) m.faces = count(r, lean, 3, 8, 3, 6, kRound);
        }
        if (m.kind == PlantPartKind::orb) {
            const bool rays = r.chance(0.5);
            if (rays) m.rays = count(r, lean, 3, 64, 8, 24, kOrnate);
        }
        if (m.kind == PlantPartKind::pod) m.hangs = whether(r, lean, 0.35, {.heavy = 0.3, .glow = 0.6});
        if (m.count_hi > 1 && m.where != PlantPartWhere::top && m.where != PlantPartWhere::tips && m.where != PlantPartWhere::under) {
            const bool shrinks = r.chance(0.4);
            if (shrinks) m.shrink = span(r, lean, 0.3, 1.6, 0.75, 1.1);
        }
    }
    // it floats from what carries it, now and then
    const bool floats = whether(r, lean, 0.1, {.heavy = 0.0, .glow = 0.8}, {.heavy = 0.7});
    if (floats) m.lift = span(r, lean, 0.02, 2, 0.05, 0.3, kHeavy, true);
    m.mark = mark_of(r, lean, 0.3);
    m.role = colour(r, lean, tiers ? 0.25 : 0.32, tiers ? 0.25 : 0.06, 0.04, 0.05, 0.05, 0.05);
    return m;
}

PlantRecord draw(FeatureRng r, uint64_t seed, double& size, const Lean& lean) {
    PlantRecord p;
    p.name = generated_name(seed);
    const bool shrub = whether(r, lean, 0.2, {.tall = 0.15, .heavy = 0.6}, {.tall = 0.75});
    // (how large it is to be: the larger of the width and the height of its largest individual, in tiles)
    size = shrub ? span(r, lean, 0.3, 2.0, 0.45, 1.1) : span(r, lean, 0.5, 3.7, 1.0, 2.5);
    p.habit = shrub ? PlantHabit::shrub : PlantHabit::tree;
    // ---- its height: none, now and then (what it bears stands on the ground itself)
    const bool stemless = whether(r, lean, 0.07, {.tall = 0.0, .heavy = 0.6}, {.tall = 0.6});
    p.height_lo = shrub ? span(r, lean, 0.05, 1.2, 0.15, 0.6, kTall) : span(r, lean, 0.05, 3.2, 0.45, 1.6, kTall);
    const double taller = span(r, lean, 1.0, 2.5, 1.15, 1.5, kOrder, true);
    p.height_hi = hundredths(std::min(3.2, p.height_lo * taller));
    if (stemless) p.height_lo = p.height_hi = 0;

    // ---- the course of its stem
    p.course = static_cast<StemCourse>(pick(r, lean,
                                            {{1, {.round = 0.3, .order = 1.0}},
                                             {1, {.order = 0.1}},
                                             {1, {.round = 0.8, .order = 0.4}},
                                             {1, {.round = 0.9, .ornate = 0.6, .order = 0.3}},
                                             {1, {.round = 0.0, .ornate = 0.6, .order = 0.5}},
                                             {1, {.round = 1.0, .ornate = 0.8, .order = 0.8}},
                                             {1, {.round = 1.0, .tall = 0.2}}}));
    switch (p.course) {
        case StemCourse::lean: p.course_by = span(r, lean, 0, 1.5, 0.08, 0.4, kOrder, true); break;
        case StemCourse::bow: p.course_by = span(r, lean, 0, 1, 0.08, 0.3, kRound); break;
        case StemCourse::wavy:
            p.course_by = span(r, lean, 0, 0.6, 0.05, 0.2, kRound);
            p.course_n = count(r, lean, 1, 12, 2, 4, kOrnate);
            break;
        case StemCourse::zigzag:
            p.course_by = span(r, lean, 0, 0.6, 0.05, 0.2);
            p.course_n = count(r, lean, 2, 16, 3, 6, kOrnate);
            break;
        case StemCourse::spiral:
            p.course_by = span(r, lean, 0, 0.6, 0.08, 0.25, kRound);
            p.course_n = count(r, lean, 1, 10, 1, 3, kOrnate);
            break;
        case StemCourse::arch: p.course_by = span(r, lean, 0.1, 3.5, 0.8, 2.0, kTall, true); break;
        default: break;
    }

    // ---- stems: one, six times in ten; or several from one foot
    const bool several = whether(r, lean, 0.4, {.heavy = 0.3, .ornate = 0.6}, {.heavy = 0.6, .order = 0.6});
    if (several) {
        p.stems_lo = count(r, lean, 2, 9, 2, 4, kOrnate);
        const int more = count(r, lean, 0, 3, 0, 1);
        p.stems_hi = std::min(9, p.stems_lo + more);
        p.spread = span(r, lean, 0, 2, 0.2, 0.6, kTall, true);
    }
    p.girth = span(r, lean, 0.02, 2, 0.06, 0.22, kHeavy);
    p.taper = span(r, lean, 0, 0.95, 0, 0.6, kTall);
    const int stem = pick(r, lean, {{0.5, {.ornate = 0.1}}, {0.2, {.round = 0.9, .heavy = 0.8}}, {0.2, {.round = 0.3, .ornate = 0.7, .order = 0.8}}, {0.1, {.ornate = 0.9}}});
    if (stem == 1 || stem == 3) {
        p.swell_at = span(r, lean, 0, 1, 0.2, 0.9);
        p.swell_by = span(r, lean, 0.05, 4, 0.4, 1.2, kHeavy);
    }
    if (stem == 2 || stem == 3) p.joints = count(r, lean, 1, 24, 3, 8, kOrnate);
    // ---- how its girth runs, its section, its top, its foot
    p.run = static_cast<StemRun>(pick(r, lean,
                                      {{0.55, {.ornate = 0.2}},
                                       {0.1, {.round = 1.0, .ornate = 0.9, .order = 0.9}},
                                       {0.1, {.round = 0.5, .heavy = 0.7, .ornate = 0.6, .order = 1.0}},
                                       {0.12, {.round = 0.8, .ornate = 0.6}},
                                       {0.13, {.round = 0.8, .heavy = 0.9}}}));
    switch (p.run) {
        case StemRun::beads:
            p.run_n = count(r, lean, 2, 24, 3, 8, kOrnate);
            p.spindles = whether(r, lean, 0.4, {.round = 0.2}, {.round = 1.0});
            break;
        case StemRun::drums:
            p.run_n = count(r, lean, 2, 16, 2, 6, kOrnate);
            p.run_by = span(r, lean, 0.5, 1.5, 0.7, 1.1, kTall, true);
            break;
        case StemRun::waist: p.run_by = span(r, lean, 0.1, 0.95, 0.35, 0.75, kHeavy); break;
        case StemRun::club: p.run_by = span(r, lean, 1.1, 5, 1.4, 2.6, kHeavy); break;
        default: break;
    }
    p.section.kind = static_cast<Section>(pick(r, lean,
                                               {{0.4, {.round = 1.0, .ornate = 0.3}},
                                                {0.12, {.round = 0.0, .heavy = 0.6, .order = 0.9}},
                                                {0.12, {.round = 0.2, .tall = 0.6, .heavy = 0.1}},
                                                {0.12, {.round = 0.6, .ornate = 0.8, .order = 1.0}},
                                                {0.12, {.round = 0.9, .heavy = 0.5, .glow = 0.6}},
                                                {0.12, {.round = 0.9, .tall = 0.3, .heavy = 0.7, .order = 0.3}}}));
    switch (p.section.kind) {
        case Section::flat: {
            p.section.k = 0.2;
            const bool thin = r.chance(0.5);
            if (thin) p.section.k = span(r, lean, 0.05, 0.6, 0.1, 0.35, kHeavy);
            const bool twists = whether(r, lean, 0.5, {.ornate = 0.7, .order = 0.3});
            if (twists) p.section.twist = span(r, lean, -4, 4, -1.5, 1.5);
            break;
        }
        case Section::ribbed:
            p.section.n = count(r, lean, 3, 16, 5, 10, kOrnate);
            p.section.k = span(r, lean, 0.05, 0.7, 0.15, 0.4, kOrnate);
            break;
        case Section::hollow: {
            p.section.k = span(r, lean, 0.2, 0.9, 0.45, 0.75, kHeavy, true);
            const bool lined = whether(r, lean, 0.3, {.ornate = 0.7, .glow = 0.9});
            if (lined) p.section.inside_set = true, p.section.inside = colour(r, lean, 0.05, 0.02, 0.05, 0.08, 0.08, 0.15);
            break;
        }
        case Section::pads:
            p.section.fork = whether(r, lean, 0.4, {.ornate = 0.8, .order = 0.8});
            p.section.n = p.section.fork ? count(r, lean, 1, 5, 2, 3, kOrnate) : count(r, lean, 1, 8, 2, 5, kTall);
            p.section.k = span(r, lean, 0.1, 1, 0.2, 0.45, kHeavy);
            break;
        default: break;
    }
    p.top = static_cast<StemTop>(pick(r, lean, {{0.4, {.round = 0.0, .tall = 0.9}}, {0.2, {.round = 1.0}}, {0.2, {.round = 0.0, .tall = 0.2, .order = 0.9}}, {0.2, {.ornate = 0.6, .glow = 0.7}}}));
    p.foot = static_cast<FootKind>(pick(r, lean,
                                        {{0.36, {.ornate = 0.2}},
                                         {0.11, {.round = 0.7, .heavy = 0.9}},
                                         {0.11, {.round = 0.0, .heavy = 0.7, .ornate = 0.6, .order = 0.9}},
                                         {0.11, {.tall = 0.8, .heavy = 0.0, .ornate = 0.6, .order = 0.4}},
                                         {0.11, {.round = 1.0, .heavy = 1.0}},
                                         {0.1, {.round = 1.0, .tall = 0.0, .heavy = 0.9}},
                                         {0.1, {.heavy = 0.0, .glow = 0.8}}}));
    switch (p.foot) {
        case FootKind::flared: p.foot_by = span(r, lean, 0.2, 3, 0.5, 1.4, kHeavy); break;
        case FootKind::fins: {
            p.foot_n = count(r, lean, 2, 12, 3, 6, kOrnate);
            const bool tall = r.chance(0.4);
            if (tall) p.foot_by = span(r, lean, 0.05, 2, 0.15, 0.5, kTall);
            break;
        }
        case FootKind::stilts:
            p.foot_n = count(r, lean, 2, 16, 3, 8, kOrnate);
            p.foot_by = span(r, lean, 0.05, 0.9, 0.2, 0.5, kTall);
            break;
        case FootKind::bulb: p.foot_by = span(r, lean, 1.2, 6, 1.8, 3.5, kHeavy); break;
        case FootKind::mound: {
            const bool wide = r.chance(0.5);
            if (wide) p.foot_by = span(r, lean, 0.1, 3, 0.3, 1.2, kHeavy);
            break;
        }
        case FootKind::floats: p.foot_by = span(r, lean, 0.02, 2, 0.08, 0.5, kHeavy, true); break;
        default: break;
    }
    if (p.foot != FootKind::plain && p.foot != FootKind::floats) {
        const bool own = whether(r, lean, 0.25, {.ornate = 0.7});
        if (own) p.foot_role_set = true, p.foot_role = colour(r, lean, 0.1, 0.03, 0.2, 0.05, 0.05, 0.12);
    }

    // ---- how it branches, and how its arms leave the stem
    p.arms = static_cast<Arms>(pick(r, lean,
                                    {{1, {.tall = 0.6, .ornate = 0.0, .order = 0.5}},
                                     {1, {.round = 0.6, .order = 0.9}},
                                     {1, {.tall = 0.7, .ornate = 0.8, .order = 1.0}},
                                     {1, {.tall = 0.7, .order = 0.6}},
                                     {1, {.round = 0.2, .ornate = 0.6, .order = 1.0}},
                                     {1, {.heavy = 0.2, .ornate = 0.6, .order = 0.0}}}));
    const Attitude how = static_cast<Attitude>(pick(r, lean,
                                                    {{1, {.tall = 0.8}},
                                                     {1, {.round = 0.0, .tall = 0.2, .order = 0.8}},
                                                     {1, {.round = 1.0, .tall = 0.3, .heavy = 0.6}},
                                                     {1, {.round = 0.0, .order = 1.0}}}));
    const auto attitude = [&] {
        p.attitude = how;
        if (how == Attitude::rise) p.attitude_by = std::round(span(r, lean, -80, 89, 10, 60, kTall));
        if (how == Attitude::droop) {
            p.attitude_by = span(r, lean, 0.05, 3, 0.5, 1.3, kTall, true);
            const bool crest = r.chance(0.5);
            if (crest) p.crest = span(r, lean, 0, 1, 0.1, 0.6);
        }
        if (how == Attitude::square) p.attitude_by = span(r, lean, 0.05, 2, 0.2, 0.7, kTall);
    };
    switch (p.arms) {
        case Arms::top: {
            p.arms_lo = count(r, lean, 1, 16, 3, 8, kOrnate);
            const int more = count(r, lean, 0, 4, 0, 2);
            p.arms_hi = std::min(16, p.arms_lo + more);
            p.arm_long = span(r, lean, 0.03, 2.5, 0.3, 0.9, kTall, true);
            attitude();
            break;
        }
        case Arms::whorls: {
            p.whorls_lo = count(r, lean, 1, 8, 1, 3, kOrnate);
            const int more_w = count(r, lean, 0, 2, 0, 1);
            p.whorls_hi = std::min(8, p.whorls_lo + more_w);
            p.arms_lo = count(r, lean, 1, 12, 2, 5, kOrnate);
            const int more = count(r, lean, 0, 3, 0, 1);
            p.arms_hi = std::min(12, p.arms_lo + more);
            p.arm_long = span(r, lean, 0.03, 2.5, 0.25, 0.7, kTall, true);
            p.arm_from = span(r, lean, 0, 1, 0.2, 0.6);
            p.arm_shrink = span(r, lean, 0.3, 1.6, 0.7, 1.1, kTall, true);
            attitude();
            break;
        }
        case Arms::alternate: {
            p.arms_lo = count(r, lean, 1, 16, 3, 7, kOrnate);
            const int more = count(r, lean, 0, 4, 0, 2);
            p.arms_hi = std::min(16, p.arms_lo + more);
            p.arm_long = span(r, lean, 0.03, 2.5, 0.25, 0.7, kTall, true);
            p.arm_from = span(r, lean, 0, 1, 0.15, 0.5);
            p.arm_shrink = span(r, lean, 0.3, 1.6, 0.75, 1.05, kTall, true);
            attitude();
            break;
        }
        case Arms::fork:
            p.arms_lo = p.arms_hi = count(r, lean, 1, 6, 2, 4, kOrnate);
            p.arm_long = span(r, lean, 0.03, 2.5, 0.25, 0.6, kTall, true);
            p.arm_angle = std::round(span(r, lean, 0, 90, 15, 45, kTall, true));
            p.arm_shrink = span(r, lean, 0.3, 1.3, 0.65, 0.9);
            break;
        case Arms::wild:
            p.arm_long = span(r, lean, 0.1, 2.5, 0.6, 1.2, kTall);
            p.arm_wide = span(r, lean, 0.1, 1.6, 0.3, 0.7, kTall, true);
            break;
        default: break;
    }
    if (p.arms != Arms::none && p.arms != Arms::wild) {
        const int sec = pick(r, lean,
                             {{0.6, {.round = 1.0}},
                              {0.1, {.round = 0.0, .order = 0.9}},
                              {0.1, {.tall = 0.6, .heavy = 0.0}},
                              {0.1, {.round = 0.6, .ornate = 0.8, .order = 1.0}},
                              {0.1, {.round = 0.9, .glow = 0.5}}});
        p.arm_section.kind = static_cast<Section>(sec);
        if (p.arm_section.kind == Section::flat) p.arm_section.k = 0.2;
        if (p.arm_section.kind == Section::ribbed) p.arm_section.n = count(r, lean, 3, 16, 4, 8, kOrnate), p.arm_section.k = 0.3;
        if (p.arm_section.kind == Section::hollow) p.arm_section.k = 0.6;
    }

    // ---- its order: strict, half of the time; or anything down to a tangle
    const bool strict = whether(r, lean, 0.5, {.order = 1.0}, {.order = 0.2});
    if (!strict) p.order = span(r, lean, 0, 1, 0, 1, kOrder);

    // ---- what it bears: nothing, or up to three parts, of any kind, at any place
    const int lines = pick(r, lean, {{12, {.ornate = 0.0}}, {44, {.ornate = 0.35}}, {28, {.ornate = 0.7}}, {16, {.ornate = 1.0}}});
    for (int n = 0; n < lines; ++n) {
        FeatureRng rp = r.fork(40 + static_cast<uint64_t>(n));
        p.bears.push_back(draw_part(rp, lean));
    }

    // ---- fruit, its body's colour and marks, where it stands
    const bool fruit = whether(r, lean, 0.25, {.round = 0.8, .ornate = 0.8});
    if (fruit) {
        p.fruit = count(r, lean, 1, 24, 1, 8, kOrnate);
        p.fruit_on = count(r, lean, 1, 8, 1, 4);
        p.fruit_role = colour(r, lean, 0.02, 0.01, 0.02, 0.5, 0.06, 0.04);
    }
    p.bark_streaks = whether(r, lean, 0.5, {.ornate = 0.6, .order = 0.3}, {.ornate = 0.2});
    p.bark = colour(r, lean, 0.05, 0.02, 0.3, 0.02, 0.02, 0.05);
    {
        FeatureRng rm = r.fork(60);
        p.mark = mark_of(rm, lean, 0.35);
    }
    bool bloom = false;
    for (const PlantPart& part : p.bears) bloom = bloom || (part.role >= PlantRole::white && part.role <= PlantRole::red);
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
    if (p.height_hi > 0) to(p.height_lo, 0.05, 3.2), to(p.height_hi, p.height_lo, 3.2);
    to(p.spread, 0, 2), to(p.girth, 0.02, 2);
    const bool wild = p.arms == Arms::wild;
    if (p.arms != Arms::none) to(p.arm_long, wild ? 0.1 : 0.03, 2.5);
    if (wild) to(p.arm_wide, 0.1, 1.6);
    if (p.attitude == Attitude::square) to(p.attitude_by, 0.05, 2);
    if (p.course == StemCourse::arch) to(p.course_by, 0.1, 3.5);
    if (p.foot == FootKind::fins && p.foot_by > 0) to(p.foot_by, 0.05, 2);
    if (p.foot == FootKind::mound && p.foot_by > 0) to(p.foot_by, 0.1, 3);
    if (p.foot == FootKind::floats) to(p.foot_by, 0.02, 2);
    for (PlantPart& part : p.bears) {
        const bool other = part.kind != PlantPartKind::mass && part.kind != PlantPartKind::tiers;
        to(part.wide, other ? 0.03 : 0.05, 3);
        if (part.kind == PlantPartKind::mass || part.tall > 0) to(part.tall, other ? 0.03 : 0.05, 3);
        if (part.deep > 0) to(part.deep, other ? 0.03 : 0.05, 3);
        if (part.lift > 0) to(part.lift, 0, 2);
    }
}

// Sets a species to its size: first the counts of one with more parts than a picture holds are lowered, the
// largest of them by one, again and again; then all its lengths are set by one factor, until the larger of the
// width and the height of its largest individual is `size` tiles, and its picture never more than the largest
// there may be (a size of 0: only that). The factor in all.
double fit(PlantRecord& p, double size) {
    for (int pass = 0; pass < 400; ++pass) {
        // (with room to spare: a copy under another name has other individuals, a few more parts on some)
        const detail::PlantReach reach = detail::plant_reach(p);
        if (reach.parts <= kPlantParts * 85 / 100 && reach.limbs <= 3400) break;
        int* most = &p.stems_hi;
        const auto offer = [&](int& v) {
            if (v > *most) most = &v;
        };
        offer(p.arms_hi), offer(p.whorls_hi);
        for (PlantPart& part : p.bears) offer(part.count_hi);
        if (p.arms == Arms::fork && (1 << p.arms_hi) >= *most) most = &p.arms_hi;
        if (p.section.kind == Section::pads && p.section.fork && (1 << p.section.n) >= *most) most = &p.section.n;
        if (*most <= 1) break;
        --*most;
        p.stems_lo = std::min(p.stems_lo, p.stems_hi), p.arms_lo = std::min(p.arms_lo, p.arms_hi), p.whorls_lo = std::min(p.whorls_lo, p.whorls_hi);
        if (p.arms == Arms::fork) p.arms_lo = p.arms_hi;
        for (PlantPart& part : p.bears) part.count = part.kind == PlantPartKind::mass ? std::min(part.count, part.count_hi) : std::min(part.count, part.count_hi);
    }
    double by = 1;
    for (int pass = 0; pass < 80; ++pass) {
        const detail::PlantReach reach = detail::plant_reach(p);
        // (its size is that of the plant itself; the largest there may be is that of its picture, margin and all)
        const double now = std::max(0.05, std::max(reach.wide, reach.tall) - detail::kReachMargin);
        // (the largest there may be, with room to spare: a copy under another name has other individuals)
        const double over = std::max(reach.wide / (0.94 * kPlantWide), reach.tall / (0.94 * kPlantTall));
        // (the first passes set it to its size; the later ones only keep it inside the largest)
        const double f = over > 1.0 ? 0.97 / over : (size > 0 && pass < 4 && (now > size * 1.04 || now < size * 0.96) ? size / now : 1.0);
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

// A colour, as a note says it: "in pink bloom", "of needles", "glowing", "of crystal" ...
std::string colour_words(PlantRole role) {
    switch (role) {
        case PlantRole::leaf: return "";
        case PlantRole::needle: return " of needles";
        case PlantRole::glow: return ", glowing";
        case PlantRole::crystal: return " of crystal";
        case PlantRole::flesh: return " of flesh";
        case PlantRole::moss: return " of moss";
        case PlantRole::fruit: return " in the colour of fruit";
        case PlantRole::bark: case PlantRole::pine_bark: case PlantRole::pale_bark: return std::string(" of ") + role_name(role);
        default: return std::string(" in ") + role_name(role) + " bloom";
    }
}

std::string mark_words(const PlantMark& m) {
    if (m.kind == MarkKind::none) return "";
    static const char* const kSay[kMarkKinds] = {"", "streaked", "ringed", "scaled", "spotted", "ribbed", "banded", "thorny", "veined"};
    return std::string(kSay[static_cast<int>(m.kind)]) + " " + role_name(m.role) + " ";
}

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

// What a record is, in words: its stems and their body, its arms, what it bears.
std::string plant_note(const PlantRecord& p) {
    static const char* const kCourse[kStemCourses] = {"straight", "leaning", "bowed", "wavy", "zigzag", "spiral", ""};
    static const char* const kHow[4] = {"rising", "level", "drooping", "square"};
    std::string out;
    const bool one = p.stems_hi <= 1, arch = p.course == StemCourse::arch, stemless = p.height_hi <= 0;
    static const char* const kSection[kSections] = {"", "square ", "flat ", "ribbed ", "hollow ", ""};
    static const char* const kRun[kStemRuns] = {"", "beaded ", "drum-stacked ", "waisted ", "club-headed "};
    const std::string twist = p.section.kind == Section::flat && p.section.twist != 0 ? "twisting " : "";
    const std::string stem_words = twist + kSection[static_cast<int>(p.section.kind)] + kRun[static_cast<int>(p.run)] +
                                   std::string(p.swell_by > 0 && p.run == StemRun::smooth ? (p.swell_at < 0.5 ? "bottle-shaped " : "club-headed ") : "") + (p.joints ? "jointed " : "") +
                                   mark_words(p.mark);
    const double stout = p.girth / std::max(0.05, (p.height_lo + p.height_hi) * 0.5);
    const std::string thick = stout >= 0.5 ? "massive " : (stout <= 0.03 ? "thread-thin " : "");
    const std::string what = p.section.kind == Section::pads ? (p.section.fork ? "forking chain of pads" : "chain of pads") : "stem";
    const std::string whats = p.section.kind == Section::pads ? (p.section.fork ? "forking chains of pads" : "chains of pads") : "stems";
    if (stemless) out = std::string("no stem") + (one ? "" : ", " + count_words(p.stems_lo, p.stems_hi) + " places on the ground");
    else if (arch && one) out = "an arch of a " + thick + stem_words + what;
    else if (arch) out = count_words(p.stems_lo, p.stems_hi) + " arches of " + thick + stem_words + whats + " from one foot";
    else if (one)
        out = std::string(p.course == StemCourse::straight && stem_words.empty() && thick.empty() ? "a straight " : "a ") + thick + (p.course == StemCourse::straight ? "" : std::string(kCourse[static_cast<int>(p.course)]) + " ") +
              stem_words + what;
    else out = count_words(p.stems_lo, p.stems_hi) + " " + thick + (p.course == StemCourse::straight ? "" : std::string(kCourse[static_cast<int>(p.course)]) + " ") + stem_words + whats + " from one foot";
    if (!stemless && p.bark != PlantRole::bark && p.bark != PlantRole::pine_bark && p.bark != PlantRole::pale_bark) out += colour_words(p.bark);
    if (p.habit == PlantHabit::shrub) out = "a shrub: " + out;
    if (!stemless) {
        switch (p.top) {
            case StemTop::round: out += " with a round top"; break;
            case StemTop::flat: out += " with a flat top"; break;
            case StemTop::open: out += p.section.kind == Section::hollow ? "" : " with an open top"; break;
            default: break;
        }
        if (p.section.kind == Section::hollow && p.section.inside_set) out += ", " + std::string(role_name(p.section.inside)) + " inside";
    }
    switch (p.foot) {
        case FootKind::flared: out += ", flared at its foot"; break;
        case FootKind::fins: out += std::string(", on ") + count_word(p.foot_n) + " fins"; break;
        case FootKind::stilts: out += std::string(", on ") + count_word(p.foot_n) + " stilts"; break;
        case FootKind::bulb: out += ", on a bulb"; break;
        case FootKind::mound: out += ", on a mound"; break;
        case FootKind::floats: out += ", floating"; break;
        default: break;
    }
    if (p.foot_role_set && p.foot != FootKind::plain && p.foot != FootKind::floats) out += colour_words(p.foot_role);
    const std::string how = p.attitude == Attitude::rise && p.attitude_by < 0 ? "descending" : kHow[static_cast<int>(p.attitude)];
    const std::string arm_kind = p.arm_section.kind != Section::round && p.arm_section.kind != Section::pads ? kSection[static_cast<int>(p.arm_section.kind)] : "";
    const auto arms_words = [&](int lo, int hi) { return count_words(lo, hi) + " " + how + " " + arm_kind + (lo == 1 && hi == 1 ? "arm" : "arms"); };
    switch (p.arms) {
        case Arms::top: out += ", " + (p.arms_hi == 1 ? "one " + how + " " + arm_kind + "arm from its top" : "a wheel of " + arms_words(p.arms_lo, p.arms_hi)); break;
        case Arms::whorls: out += ", " + (p.whorls_hi == 1 ? std::string("a whorl") : count_words(p.whorls_lo, p.whorls_hi) + " whorls") + " of " + arms_words(p.arms_lo, p.arms_hi); break;
        case Arms::alternate: out += ", " + (p.arms_hi == 1 ? "one " + how + " " + arm_kind + "arm from its side" : arms_words(p.arms_lo, p.arms_hi) + " to the left and the right in turn"); break;
        case Arms::fork:
            out += std::string(", forking ") + (p.arms_lo == 1 ? "once" : (p.arms_lo == 2 ? "twice" : std::string(count_word(p.arms_lo)) + " times"));
            if (!arm_kind.empty()) out += " in " + arm_kind + "arms";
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
        const std::string marks = mark_words(m.mark);
        if (m.kind == PlantPartKind::tiers) {
            static const char* const kIn[kTierProfiles] = {"a cone", "a column", "a lens", "a funnel", "an hourglass"};
            out += count_words(m.count, m.count_hi) + (m.spaced > 0 ? " spaced " : " ") + marks + (m.plates ? (m.count_hi == 1 ? "plate" : "plates") : (m.count_hi == 1 ? "tier of boughs" : "tiers of boughs"));
            if (m.count_hi > 1) out += std::string(" in ") + kIn[static_cast<int>(m.profile)];
            switch (m.where) {
                case PlantPartWhere::top: out += arch ? " on a spike on its crest" : (one ? " on a spike on top" : " on a spike on each top"); break;
                case PlantPartWhere::tips: out += p.arms == Arms::wild ? " on a spike on every twig" : (armed ? " on a spike at every tip" : " on a spike on every top"); break;
                case PlantPartWhere::along_arms: out += p.arms == Arms::wild ? " along the twigs" : (armed ? " along every arm" : " along the stem"); break;
                case PlantPartWhere::foot: out += " round its foot"; break;
                case PlantPartWhere::under: out += " hanging under every tip"; break;
                default: out += arch ? " along its back" : " around the stem"; break;
            }
            out += colour_words(m.role);
            if (m.lift > 0) out += ", floating";
            continue;
        }
        if (m.kind == PlantPartKind::mass) {
            static const char* const kOpen[kMassOpens] = {"below", "above", "to the left", "to the right"};
            const std::string shape = outline_word(m);
            const std::string ring = m.hollow > 0 ? (m.gap > 0 ? std::string("hollow ") + marks + shape + " mass open " + kOpen[static_cast<int>(m.open)] : std::string("closed ") + marks + shape + " ring")
                                                  : marks + shape + " mass";
            const std::string rings = m.hollow > 0 ? (m.gap > 0 ? std::string("hollow ") + marks + shape + " masses open " + kOpen[static_cast<int>(m.open)] : std::string("closed ") + marks + shape + " rings")
                                                   : marks + shape + " masses";
            const bool several = m.count_hi > 1;
            switch (m.where) {
                case PlantPartWhere::top: out += several ? count_words(m.count, m.count_hi) + " " + rings + (one ? " on top" : " on each top") : "a " + ring + (arch ? " on its crest" : (one ? " on top" : " on each top")); break;
                case PlantPartWhere::tips: out += rings + (p.arms == Arms::wild ? " on the twigs" : (armed ? " at the tips" : " on the tops")); break;
                case PlantPartWhere::along_arms:
                    if (p.attitude == Attitude::droop && armed && p.arms != Arms::fork && p.arms != Arms::wild) out += "leaf hanging along the arms";
                    else out += rings + (p.arms == Arms::wild ? " along the twigs" : (armed ? " along the arms" : " along the stem"));
                    break;
                case PlantPartWhere::foot: out += (m.count == 1 ? "a " + ring : std::string(count_word(m.count)) + " " + rings) + " round its foot"; break;
                case PlantPartWhere::under: out += rings + " hanging under every tip"; break;
                default: out += (m.count == 1 ? "a " + ring : std::string(count_word(m.count)) + " " + rings) + (arch ? " along its back" : " up the stem"); break;
            }
            out += colour_words(m.role);
            if (m.lift > 0) out += ", floating";
            continue;
        }
        // the other kinds: so many of a form, where
        const std::string form = part_forms(m.kind) > 1 ? std::string(part_form_name(m.kind, m.form)) + " " : "";
        std::string kind = part_kind_name(m.kind);
        if (m.kind == PlantPartKind::spike && m.form == 1) kind = "fan of spikes", (void)0;
        if (m.kind == PlantPartKind::spike && m.form == 2) kind = "burst of spikes";
        if (m.kind == PlantPartKind::orb) kind = "orb of threads";
        const std::string spike_form = m.kind == PlantPartKind::spike ? "" : form;
        const bool several = m.count_hi > 1 && !(m.kind == PlantPartKind::spike && m.form > 0);
        const std::string plural = kind == "orb of threads" ? "orbs of threads" : (kind == "fan of spikes" ? "fans of spikes" : (kind == "burst of spikes" ? "bursts of spikes" : (kind == "shelf" ? "shelves" : kind + "s")));
        const std::string many = count_words(m.count, m.count_hi) + " " + marks + spike_form + plural;
        const std::string single = std::string(kind[0] == 'o' ? "an " : "a ") + marks + spike_form + kind;
        const std::string hang = m.hangs && m.where != PlantPartWhere::under ? " hanging" : "";
        switch (m.where) {
            case PlantPartWhere::top: out += (several ? many : single) + hang + (stemless ? " on the ground" : (one ? " on top" : " on each top")); break;
            case PlantPartWhere::tips: out += (several ? many + " at every tip" : marks + spike_form + plural + hang + (stemless || !armed ? " on the tops" : " at the tips")); break;
            case PlantPartWhere::along_arms: out += many + hang + (p.arms == Arms::wild ? " along the twigs" : (armed ? " along every arm" : " along the stem")); break;
            case PlantPartWhere::foot: out += many + " round its foot"; break;
            case PlantPartWhere::under: out += (several ? many : marks + spike_form + plural) + " hanging under every tip"; break;
            default: out += many + (arch ? " along its back" : " up the stem"); break;
        }
        out += colour_words(m.role);
        if (m.lift > 0) out += ", floating";
    }
    if (p.fruit) out += ", with fruit";
    return out;
}

std::string plant_fit(PlantRecord& r) {
    if (plant_fault(r).empty()) return "";
    fit(r, 0);
    return plant_fault(r);
}

GeneratedPlant generate_plant(uint64_t seed, const Leanings& leanings) {
    const FeatureRng base(seed, salt("flora generated"));
    const Lean lean{leanings};
    GeneratedPlant g;
    for (int attempt = 0;; ++attempt) {
        g.draws = attempt + 1;
        double size = 1;
        g.record = draw(base.fork(static_cast<uint64_t>(attempt)), seed, size, lean);
        g.fitted = fit(g.record, size);
        g.record.note = plant_note(g.record);
        if (attempt >= 63) break;  // (never seen: the last one is kept as it is)
        // only what is broken is drawn again: a record that cannot be drawn, a picture that is empty or too large
        std::string fault = plant_fault(g.record);
        if (fault.empty()) fault = plant_broken(g.record);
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
