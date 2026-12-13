// Tile generator: styles (see style.hpp).
//
// A style is a set of knobs. Each archetype says where it would turn them,
// all the way (the archetypes and the axes are records: see archetypes.hpp);
// a seed leans on every built-in axis, to its own extent, and then moves
// every knob a little on its own. Knobs that scale (chroma, densities) are
// blended as logarithms, so that twice and half as many cancel out; the
// others are blended as they are. Every knob ends within its range, and the
// colours of a family within the ranges of all families together.
#include "spritegen/tiles/style.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

namespace {

// The knobs, flat.
enum Knob : int {
    kGreensHue, kGreensChroma, kGreensLight, kGreensContrast,
    kSoilHue, kSoilChroma, kSoilLight, kSoilContrast,
    kStoneHue, kStoneChroma, kStoneLight, kStoneContrast,
    kStoneTint,  // above 0 sandy, below 0 bluish
    kWoodHue, kWoodChroma, kWoodLight,
    kWaterHue, kWaterChroma, kWaterLight,
    kBrickHue, kBrickChroma, kBrickLight,
    kMetalHue, kMetalChroma,
    kRustChroma,
    kDyeHue, kDyeChroma,
    kBloomHue, kBloomChroma,
    kMood, kLight, kChroma, kContrast,  // for every family
    kShadow, kRelief,
    kMasses, kToneSpread, kBlades, kTufts, kFlowers, kPebbles, kGrit, kShells, kTwigs,
    kCobbleSize, kCobbleRound, kWander,
    kTrees, kRocks, kGrasses, kDryGrass, kWaterPlants, kConifers, kBushes, kClump,
    kKnobCount
};
static_assert(kKnobCount == kKnobs, "every knob has its line in the table");

std::array<KnobInfo, kKnobs> knob_table() {
    std::array<KnobInfo, kKnobs> k{};
    const auto times = [&](Knob n, const char* name, double lo, double hi, double jitter) { k[n] = {name, true, lo, hi, jitter}; };
    const auto plus = [&](Knob n, const char* name, double lo, double hi, double jitter) { k[n] = {name, false, lo, hi, jitter}; };
    const auto hue = plus;
    hue(kGreensHue, "greens.hue", -16, 14, 5);
    times(kGreensChroma, "greens.chroma", 0.8, 1.2, 0.04);
    plus(kGreensLight, "greens.light", -0.035, 0.035, 0.006);
    times(kGreensContrast, "greens.contrast", 0.88, 1.12, 0.02);
    hue(kSoilHue, "soil.hue", -12, 12, 5);
    times(kSoilChroma, "soil.chroma", 0.8, 1.2, 0.04);
    plus(kSoilLight, "soil.light", -0.035, 0.035, 0.006);
    times(kSoilContrast, "soil.contrast", 0.88, 1.12, 0.02);
    hue(kStoneHue, "stone.hue", -25, 25, 12);
    times(kStoneChroma, "stone.chroma", 0.6, 1.6, 0.10);
    plus(kStoneLight, "stone.light", -0.035, 0.035, 0.006);
    times(kStoneContrast, "stone.contrast", 0.88, 1.12, 0.02);
    plus(kStoneTint, "stone.tint", -0.016, 0.016, 0.003);
    hue(kWoodHue, "wood.hue", -10, 10, 4);
    times(kWoodChroma, "wood.chroma", 0.8, 1.2, 0.04);
    plus(kWoodLight, "wood.light", -0.035, 0.035, 0.006);
    hue(kWaterHue, "water.hue", -16, 16, 6);
    times(kWaterChroma, "water.chroma", 0.8, 1.2, 0.04);
    plus(kWaterLight, "water.light", -0.035, 0.035, 0.006);
    hue(kBrickHue, "brick.hue", -10, 12, 4);
    times(kBrickChroma, "brick.chroma", 0.8, 1.2, 0.04);
    plus(kBrickLight, "brick.light", -0.035, 0.035, 0.006);
    hue(kMetalHue, "metal.hue", -20, 20, 6);
    times(kMetalChroma, "metal.chroma", 0.8, 1.2, 0.05);
    times(kRustChroma, "rust.chroma", 0.8, 1.2, 0.04);
    hue(kDyeHue, "dye.hue", -40, 40, 40);
    times(kDyeChroma, "dye.chroma", 0.8, 1.2, 0.06);
    hue(kBloomHue, "bloom.hue", -40, 40, 40);
    times(kBloomChroma, "bloom.chroma", 0.8, 1.2, 0.06);
    plus(kMood, "mood", -6, 6, 1);
    plus(kLight, "light", -0.06, 0.06, 0.005);
    times(kChroma, "chroma", 0.7, 1.35, 0.03);
    times(kContrast, "contrast", 0.8, 1.25, 0.02);
    times(kShadow, "shadow", 0.65, 1.45, 0.04);
    plus(kRelief, "relief", -1, 1, 0.1);
    plus(kMasses, "masses", -1, 1, 0.12);
    times(kToneSpread, "tone_spread", 0.7, 1.4, 0.06);
    plus(kBlades, "blades", -1, 1, 0.15);
    times(kTufts, "tufts", 0.45, 2.2, 0.06);
    times(kFlowers, "flowers", 0.35, 2.5, 0.08);
    times(kPebbles, "pebbles", 0.4, 2.2, 0.06);
    times(kGrit, "grit", 0.5, 1.8, 0.06);
    times(kShells, "shells", 0.5, 1.8, 0.06);
    times(kTwigs, "twigs", 0.5, 1.8, 0.06);
    times(kCobbleSize, "cobble_size", 0.75, 1.3, 0.03);
    plus(kCobbleRound, "cobble_round", -1, 1, 0.15);
    times(kWander, "wander", 0.55, 1.45, 0.04);
    times(kTrees, "trees", 0.45, 2.2, 0.06);
    times(kRocks, "rocks", 0.45, 2.2, 0.06);
    times(kGrasses, "grasses", 0.45, 2.2, 0.06);
    times(kDryGrass, "dry_grass", 0.45, 2.2, 0.06);
    times(kWaterPlants, "water_plants", 0.45, 2.2, 0.06);
    times(kConifers, "conifers", 0.4, 2.5, 0.3);
    times(kBushes, "bushes", 0.5, 2.0, 0.2);
    times(kClump, "clump", 0.75, 1.35, 0.05);
    return k;
}

// The built-in archetypes, as records, and the index of one of them by name.
const std::vector<ArchetypeRecord>& builtin_archetypes() { return builtin_records().archetypes; }

int builtin_archetype(const std::string& name) {
    const std::vector<ArchetypeRecord>& all = builtin_archetypes();
    for (std::size_t k = 0; k < all.size(); ++k)
        if (all[k].name == name) return static_cast<int>(k);
    return 0;
}

// A family's colours: its own knobs with those for every family, within the
// ranges of all families together (and of a family that has its own).
Recolour recolour(const Knobs& k, double hue, double chroma, double light, double contrast, double chroma_lo = 0.62,
                  double chroma_hi = 1.45) {
    Recolour r;
    r.hue = hue;
    r.chroma = std::clamp(chroma * k[kChroma], chroma_lo, chroma_hi);
    r.light = std::clamp(light + k[kLight], -0.06, 0.06);
    r.contrast = std::clamp(contrast * k[kContrast], 0.8, 1.25);
    return r;
}

}  // namespace

const std::array<KnobInfo, kKnobs>& knob_info() {
    static const std::array<KnobInfo, kKnobs> info = knob_table();
    return info;
}

int find_knob(std::string_view name) {
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    for (int n = 0; n < kKnobs; ++n)
        if (name == info[static_cast<std::size_t>(n)].name) return n;
    return -1;
}

Knobs rest_knobs() {
    Knobs k{};
    for (int n = 0; n < kKnobs; ++n) k[static_cast<std::size_t>(n)] = knob_info()[static_cast<std::size_t>(n)].times ? 1.0 : 0.0;
    return k;
}

const char* archetype_name(int archetype) {
    const std::vector<ArchetypeRecord>& all = builtin_archetypes();
    return all.empty() ? "" : all[static_cast<std::size_t>(((archetype % kArchetypes) + kArchetypes) % kArchetypes)].name.c_str();
}

Style style_from_knobs(const Knobs& knobs) {
    Style s;
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    Knobs k = knobs;
    // The things of the detail layer: a style may want more of some families
    // and fewer of others, but not more of all of them together; a little
    // fewer, rather, so that most of a map stays calm in every style (the
    // mean of their logarithms is kept at most at that of 0.88). A busy style
    // is busy in its grounds.
    {
        const Knob families[] = {kTrees, kRocks, kGrasses, kDryGrass, kWaterPlants};
        double mean = 0;
        for (const Knob f : families) mean += detmath::log2(k[f]) / 5;
        const double over = mean - detmath::log2(0.88);
        if (over > 0)
            for (const Knob f : families) k[f] = std::max(info[f].lo, detmath::exp2(detmath::log2(k[f]) - over));
    }
    // ---- the colours
    // (the families whose colours are strong already stop sooner: vivid is not garish)
    s.greens = recolour(k, k[kGreensHue], k[kGreensChroma], k[kGreensLight], k[kGreensContrast], 0.62, 1.25);
    s.soil = recolour(k, k[kSoilHue], k[kSoilChroma], k[kSoilLight], k[kSoilContrast], 0.62, 1.25);
    s.stone = recolour(k, k[kStoneHue], k[kStoneChroma], k[kStoneLight], k[kStoneContrast], 0.5, 1.8);
    s.stone.tint = k[kStoneTint] < 0 ? -k[kStoneTint] : k[kStoneTint];
    s.stone.tint_hue = k[kStoneTint] < 0 ? 250 : 75;
    s.wood = recolour(k, k[kWoodHue], k[kWoodChroma], k[kWoodLight], 1.0);
    s.water = recolour(k, k[kWaterHue], k[kWaterChroma], k[kWaterLight], 1.0, 0.7, 1.3);  // (water stays water)
    s.brick = recolour(k, k[kBrickHue], k[kBrickChroma], k[kBrickLight], 1.0);
    s.metal = recolour(k, k[kMetalHue], k[kMetalChroma], 0.0, 1.0);
    s.rust = recolour(k, 0.0, k[kRustChroma], 0.0, 1.0);
    s.dye = recolour(k, k[kDyeHue], k[kDyeChroma], 0.0, 1.0, 0.62, 1.25);
    s.bloom = recolour(k, k[kBloomHue], k[kBloomChroma], 0.0, 1.0, 0.62, 1.3);
    s.mood = k[kMood];
    // ---- the values
    s.shadow = k[kShadow];
    s.relief = k[kRelief];
    // ---- the character
    s.masses = k[kMasses];
    s.tone_spread = k[kToneSpread];
    s.blades = k[kBlades];
    s.tufts = k[kTufts];
    s.flowers = k[kFlowers];
    s.pebbles = k[kPebbles];
    s.grit = k[kGrit];
    s.shells = k[kShells];
    s.twigs = k[kTwigs];
    s.cobble_size = k[kCobbleSize];
    s.cobble_round = k[kCobbleRound];
    s.wander = k[kWander];
    s.trees = k[kTrees];
    s.rocks = k[kRocks];
    s.grasses = k[kGrasses];
    s.dry_grass = k[kDryGrass];
    s.water_plants = k[kWaterPlants];
    s.conifers = k[kConifers];
    s.bushes = k[kBushes];
    s.clump = k[kClump];
    return s;
}

Style make_style(uint64_t number) {
    if (number == 0) return Style{};
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    const Records& builtin = builtin_records();
    // The blend: the axes in an order of their own; much of one archetype of
    // the first axis, clearly one of the second, less of the third and a
    // little of each of the last two.
    FeatureRng r(number, salt("style"));
    std::array<int, kAxes> axes = {0, 1, 2, 3, 4};
    for (int i = kAxes - 1; i > 0; --i) std::swap(axes[static_cast<std::size_t>(i)], axes[static_cast<std::size_t>(r.below(i + 1))]);
    const double lo[kAxes] = {0.75, 0.45, 0.25, 0.0, 0.0}, hi[kAxes] = {1.0, 0.8, 0.5, 0.25, 0.25};
    std::array<int, kAxes> pick{};
    std::array<double, kAxes> weight{}, lean{};
    for (int i = 0; i < kAxes; ++i) {
        const int axis = axes[static_cast<std::size_t>(i)];
        const int side = r.below(2);
        const AxisRecord& x = builtin.axes[static_cast<std::size_t>(axis)];
        pick[static_cast<std::size_t>(i)] = builtin_archetype(side ? x.second : x.first);
        weight[static_cast<std::size_t>(i)] = r.range(lo[i], hi[i]);
        lean[static_cast<std::size_t>(axis)] = side ? weight[static_cast<std::size_t>(i)] : -weight[static_cast<std::size_t>(i)];
    }
    // in logarithms for the knobs that scale
    std::array<double, kKnobs> sum{};
    for (int i = 0; i < kAxes; ++i)
        for (const KnobTurn& t : builtin_archetypes()[static_cast<std::size_t>(pick[static_cast<std::size_t>(i)])].turns)
            sum[static_cast<std::size_t>(t.knob)] += weight[static_cast<std::size_t>(i)] * (info[static_cast<std::size_t>(t.knob)].times ? detmath::log2(t.value) : t.value);
    // every knob a little on its own, and within its range
    Knobs k{};
    FeatureRng own = r.fork(1);
    for (int n = 0; n < kKnobs; ++n) {
        const KnobInfo& ki = info[static_cast<std::size_t>(n)];
        const double moved = sum[static_cast<std::size_t>(n)] + own.range(-ki.jitter, ki.jitter);
        k[static_cast<std::size_t>(n)] = std::clamp(ki.times ? detmath::exp2(moved) : moved, ki.lo, ki.hi);
    }
    Style s = style_from_knobs(k);
    s.number = number;
    s.lean = lean;
    s.first = pick[0];
    s.second = pick[1];
    s.third = pick[2];
    s.share = weight[1];
    s.third_share = weight[2];
    return s;
}

const Style& classic_style() {
    static const Style classic;
    return classic;
}

uint64_t style_number(const Tint& t) { return t.style == -1 ? t.seed : (t.style >= 0 ? static_cast<uint64_t>(t.style) : 0); }

namespace {

// The styles made otherwise than from a seed, registered: a style is never
// moved or dropped, so a reference to one stays good.
struct Registered {
    std::mutex lock;
    std::vector<std::unique_ptr<Style>> styles;
    std::map<std::string, int64_t> by_key;
};

Registered& registered() {
    static Registered r;
    return r;
}

// Every knob of a style and how it was made, to the bit.
std::string style_key(const Style& s) {
    std::string key = s.made + "|";
    const auto put = [&](double v) {
        uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        char buf[20];
        std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(bits));
        key += buf;
    };
    for (const Recolour* r : {&s.greens, &s.soil, &s.stone, &s.wood, &s.water, &s.brick, &s.metal, &s.rust, &s.dye, &s.bloom})
        for (const double v : {r->hue, r->chroma, r->light, r->contrast, r->tint, r->tint_hue}) put(v);
    for (const double v : s.lean) put(v);
    for (const double v : {s.mood, s.shadow, s.relief, s.masses, s.tone_spread, s.blades, s.tufts, s.flowers, s.pebbles, s.grit, s.shells, s.twigs, s.cobble_size,
                           s.cobble_round, s.wander, s.trees, s.rocks, s.grasses, s.dry_grass, s.water_plants, s.conifers, s.bushes, s.clump, s.share, s.third_share})
        put(v);
    key += "|" + std::to_string(s.number) + "|" + std::to_string(s.first) + "," + std::to_string(s.second) + "," + std::to_string(s.third);
    return key;
}

}  // namespace

int64_t register_style(const Style& s) {
    Registered& reg = registered();
    const std::string key = style_key(s);
    const std::lock_guard<std::mutex> hold(reg.lock);
    const auto it = reg.by_key.find(key);
    if (it != reg.by_key.end()) return it->second;
    reg.styles.push_back(std::make_unique<Style>(s));
    const int64_t number = -1 - static_cast<int64_t>(reg.styles.size());
    reg.by_key.emplace(key, number);
    return number;
}

const Style& style_of(const Tint& t) {
    if (t.style < -1) {
        Registered& reg = registered();
        const std::lock_guard<std::mutex> hold(reg.lock);
        const uint64_t k = static_cast<uint64_t>(-2 - t.style);
        return k < reg.styles.size() ? *reg.styles[static_cast<std::size_t>(k)] : classic_style();
    }
    const uint64_t number = style_number(t);
    if (number == 0) return classic_style();
    static std::mutex lock;
    static std::map<uint64_t, std::unique_ptr<Style>> made;
    const std::lock_guard<std::mutex> hold(lock);
    std::unique_ptr<Style>& s = made[number];
    if (!s) s = std::make_unique<Style>(make_style(number));
    return *s;
}

std::string style_name(const Style& s) {
    if (!s.made.empty()) return s.made;
    if (s.classic()) return "classic";
    return std::string(archetype_name(s.first)) + (s.share >= 0.6 ? " and " : ", somewhat ") + archetype_name(s.second);
}

int restep(int steps, const Style& s) {
    if (steps == 0 || (s.relief < 0.5 && s.relief > -0.5)) return steps;
    const int away = steps > 0 ? 1 : -1;
    return s.relief >= 0.5 ? steps + away : steps - away;
}

}  // namespace spritegen::tiles
