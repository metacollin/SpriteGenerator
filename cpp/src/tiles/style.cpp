// Tile generator: styles (see style.hpp).
//
// A style is a set of knobs. Each archetype says where it would turn them,
// all the way; a seed blends a few archetypes, each to its own extent, and
// then moves every knob a little on its own. Knobs that scale (chroma,
// densities) are blended as logarithms, so that twice and half as many cancel
// out; the others are blended as they are. Every knob ends within its range.
#include "spritegen/tiles/style.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <mutex>

#include <vector>

#include "spritegen/detmath.hpp"
#include "spritegen/rng.hpp"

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
    kMasses, kToneSpread, kTufts, kFlowers, kPebbles, kGrit, kShells, kTwigs,
    kCobbleSize, kCobbleRound, kWander,
    kTrees, kRocks, kGrasses, kDryGrass, kWaterPlants, kClump,
    kKnobs
};

struct KnobInfo {
    bool times;     // scales (blended as a logarithm), or adds
    double lo, hi;  // its range
    double jitter;  // how far a seed moves it on its own: so much either way (for one that scales: of its logarithm to base 2)
};

const std::array<KnobInfo, kKnobs>& knob_info() {
    static const std::array<KnobInfo, kKnobs> info = [] {
        std::array<KnobInfo, kKnobs> k{};
        const auto times = [&](Knob n, double lo, double hi, double jitter) { k[n] = {true, lo, hi, jitter}; };
        const auto plus = [&](Knob n, double lo, double hi, double jitter) { k[n] = {false, lo, hi, jitter}; };
        const auto hue = plus;
        hue(kGreensHue, -16, 14, 5);
        times(kGreensChroma, 0.8, 1.2, 0.04);
        plus(kGreensLight, -0.035, 0.035, 0.006);
        times(kGreensContrast, 0.88, 1.12, 0.02);
        hue(kSoilHue, -12, 12, 5);
        times(kSoilChroma, 0.8, 1.2, 0.04);
        plus(kSoilLight, -0.035, 0.035, 0.006);
        times(kSoilContrast, 0.88, 1.12, 0.02);
        hue(kStoneHue, -25, 25, 12);
        times(kStoneChroma, 0.6, 1.6, 0.10);
        plus(kStoneLight, -0.035, 0.035, 0.006);
        times(kStoneContrast, 0.88, 1.12, 0.02);
        plus(kStoneTint, -0.016, 0.016, 0.003);
        hue(kWoodHue, -10, 10, 4);
        times(kWoodChroma, 0.8, 1.2, 0.04);
        plus(kWoodLight, -0.035, 0.035, 0.006);
        hue(kWaterHue, -16, 16, 6);
        times(kWaterChroma, 0.8, 1.2, 0.04);
        plus(kWaterLight, -0.035, 0.035, 0.006);
        hue(kBrickHue, -10, 12, 4);
        times(kBrickChroma, 0.8, 1.2, 0.04);
        plus(kBrickLight, -0.035, 0.035, 0.006);
        hue(kMetalHue, -20, 20, 6);
        times(kMetalChroma, 0.8, 1.2, 0.05);
        times(kRustChroma, 0.8, 1.2, 0.04);
        hue(kDyeHue, -40, 40, 40);
        times(kDyeChroma, 0.8, 1.2, 0.06);
        hue(kBloomHue, -40, 40, 40);
        times(kBloomChroma, 0.8, 1.2, 0.06);
        plus(kMood, -5, 5, 1);
        plus(kLight, -0.02, 0.02, 0.004);
        times(kChroma, 0.9, 1.1, 0.02);
        times(kContrast, 0.9, 1.1, 0.015);
        plus(kMasses, -1, 1, 0.12);
        times(kToneSpread, 0.7, 1.4, 0.06);
        times(kTufts, 0.45, 2.2, 0.06);
        times(kFlowers, 0.35, 2.5, 0.08);
        times(kPebbles, 0.4, 2.2, 0.06);
        times(kGrit, 0.5, 1.8, 0.06);
        times(kShells, 0.5, 1.8, 0.06);
        times(kTwigs, 0.5, 1.8, 0.06);
        times(kCobbleSize, 0.75, 1.3, 0.03);
        plus(kCobbleRound, -1, 1, 0.15);
        times(kWander, 0.55, 1.45, 0.04);
        times(kTrees, 0.55, 1.6, 0.06);
        times(kRocks, 0.45, 2.2, 0.06);
        times(kGrasses, 0.5, 1.7, 0.06);
        times(kDryGrass, 0.5, 2.0, 0.06);
        times(kWaterPlants, 0.55, 1.6, 0.06);
        times(kClump, 0.85, 1.2, 0.03);
        return k;
    }();
    return info;
}

// Where an archetype turns the knobs, all the way: a factor for a knob that
// scales, an offset for the others. What it does not name stays at rest.
struct Turn {
    Knob knob;
    double value;
};

const std::vector<Turn>& archetype_turns(Archetype a) {
    static const std::array<std::vector<Turn>, kArchetypes> all = {{
        // lush: rich greens, more of what grows (tufts, flowers, trees), larger and calmer masses of tone, fewer stones
        {{kGreensHue, 1},    {kGreensChroma, 1.15}, {kGreensLight, -0.015}, {kSoilChroma, 1.05}, {kSoilLight, -0.02}, {kWaterHue, -8},
         {kWoodLight, -0.01}, {kStoneLight, -0.01}, {kMasses, 0.55},        {kToneSpread, 1.08},        {kTufts, 1.5},       {kFlowers, 2.0},     {kPebbles, 0.6},
         {kGrit, 0.8},        {kShells, 0.9},       {kTwigs, 1.4},          {kTrees, 1.45},      {kRocks, 0.65},      {kGrasses, 1.5},
         {kDryGrass, 0.6},    {kWaterPlants, 1.5},  {kClump, 1.06}},
        // dry: greens toward yellow and paler, redder earth, sun-bleached wood, more stones, fewer tufts and flowers
        {{kGreensHue, -15},  {kGreensChroma, 0.8}, {kGreensLight, 0.025}, {kSoilHue, -9},      {kSoilChroma, 1.16},  {kSoilLight, 0.01},
         {kStoneLight, 0.02}, {kStoneTint, 0.006}, {kWoodLight, 0.02},    {kWoodChroma, 0.88}, {kWaterLight, 0.01},  {kWaterChroma, 0.9},
         {kBrickHue, 6},      {kBrickLight, 0.015}, {kToneSpread, 0.92}, {kTufts, 0.55},       {kFlowers, 0.4},     {kPebbles, 1.9},      {kGrit, 1.4},
         {kShells, 1.4},      {kTwigs, 0.75},      {kTrees, 0.65},        {kRocks, 2.0},       {kGrasses, 0.6},      {kDryGrass, 1.8},
         {kWaterPlants, 0.6}, {kClump, 0.95}},
        // tidy: calm, few small things, borders that wander little, larger and rounder cobbles
        {{kContrast, 0.94}, {kGreensContrast, 0.97}, {kMasses, 0.6},  {kToneSpread, 0.72}, {kTufts, 0.6},     {kFlowers, 0.85},    {kPebbles, 0.6},
         {kGrit, 0.65},     {kShells, 0.75},         {kTwigs, 0.6},   {kCobbleSize, 1.2}, {kCobbleRound, 1.0}, {kWander, 0.6},
         {kTrees, 0.85},    {kRocks, 0.6},           {kGrasses, 0.75}, {kDryGrass, 0.7},  {kWaterPlants, 0.85}, {kClump, 1.12}},
        // wild: busy, borders that wander much, more boulders and trees, a little more contrast
        {{kContrast, 1.08}, {kMasses, -0.7}, {kToneSpread, 1.32}, {kTufts, 1.7},       {kFlowers, 1.2},     {kPebbles, 1.5}, {kGrit, 1.4},     {kShells, 1.2},
         {kTwigs, 1.5},     {kCobbleSize, 0.82}, {kCobbleRound, -1.0}, {kWander, 1.45}, {kTrees, 1.35},  {kRocks, 1.7},    {kGrasses, 1.35},
         {kDryGrass, 1.3},  {kWaterPlants, 1.3}, {kClump, 0.88}},
        // cool: every hue turned toward blue, bluish stone, less chroma
        {{kMood, -5},       {kGreensHue, 9},   {kGreensChroma, 0.9}, {kSoilHue, 6},     {kSoilChroma, 0.86}, {kStoneTint, -0.012},
         {kWoodHue, 6},     {kWoodChroma, 0.85}, {kWaterHue, 8},      {kWaterChroma, 0.95}, {kBrickHue, 8},    {kBrickChroma, 0.88},
         {kMetalHue, 14},   {kMetalChroma, 1.1}, {kRustChroma, 0.88}, {kChroma, 0.93},    {kLight, -0.012}},
        // warm: every hue turned toward gold, sandy stone, redder wood, a little more chroma
        {{kMood, 5},        {kGreensHue, -9},    {kGreensChroma, 1.06}, {kSoilHue, -7},     {kSoilChroma, 1.1},  {kStoneTint, 0.012},
         {kWoodHue, -8},    {kWoodChroma, 1.12}, {kWaterHue, -10},      {kWaterChroma, 1.05}, {kBrickHue, -6},   {kBrickChroma, 1.08},
         {kMetalHue, -14},  {kRustChroma, 1.1},  {kChroma, 1.05},       {kLight, 0.012}},
    }};
    return all[static_cast<std::size_t>(a)];
}

// A family's colours: its own knobs, with those for every family, within
// the ranges of every family (chroma: of most families).
Recolour recolour(const std::array<double, kKnobs>& k, double hue, double chroma, double light, double contrast, double chroma_lo = 0.8, double chroma_hi = 1.2) {
    Recolour r;
    r.hue = hue;
    r.chroma = std::clamp(chroma * k[kChroma], chroma_lo, chroma_hi);
    r.light = std::clamp(light + k[kLight], -0.035, 0.035);
    r.contrast = std::clamp(contrast * k[kContrast], 0.88, 1.12);
    return r;
}

}  // namespace

const char* archetype_name(Archetype a) {
    static const char* const kNames[kArchetypes] = {"lush", "dry", "tidy", "wild", "cool", "warm"};
    return kNames[static_cast<int>(a) % kArchetypes];
}

Style make_style(uint64_t number) {
    Style s;
    if (number == 0) return s;
    s.number = number;
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    // The blend: most of one archetype, some of one of another axis, and a
    // little of one of the third.
    FeatureRng r(number, salt("style"));
    s.first = static_cast<Archetype>(r.below(kArchetypes));
    const int axis_first = static_cast<int>(s.first) / 2;
    const int axis_second = (axis_first + 1 + r.below(2)) % 3, axis_third = 3 - axis_first - axis_second;
    s.second = static_cast<Archetype>(2 * axis_second + r.below(2));
    s.third = static_cast<Archetype>(2 * axis_third + r.below(2));
    const double w_first = r.range(0.7, 1.0);
    s.share = r.range(0.25, 0.7);
    s.third_share = r.range(0.0, 0.3);
    // in logarithms for the knobs that scale
    std::array<double, kKnobs> sum{};
    const auto add = [&](Archetype a, double weight) {
        for (const Turn& t : archetype_turns(a)) sum[t.knob] += weight * (info[t.knob].times ? detmath::log2(t.value) : t.value);
    };
    add(s.first, w_first);
    add(s.second, s.share);
    add(s.third, s.third_share);
    // every knob a little on its own, and within its range
    std::array<double, kKnobs> k{};
    FeatureRng own = r.fork(1);
    for (int n = 0; n < kKnobs; ++n) {
        const KnobInfo& ki = info[static_cast<std::size_t>(n)];
        const double moved = sum[static_cast<std::size_t>(n)] + own.range(-ki.jitter, ki.jitter);
        k[static_cast<std::size_t>(n)] = std::clamp(ki.times ? detmath::exp2(moved) : moved, ki.lo, ki.hi);
    }
    // The things of the detail layer: a style may want more of some families
    // and fewer of others, but not more of all of them together; a little
    // fewer, rather, so that most of a map stays calm in every style (the
    // mean of their logarithms is kept at most at that of 0.92). A busy style
    // is busy in its grounds.
    {
        const Knob families[] = {kTrees, kRocks, kGrasses, kDryGrass, kWaterPlants};
        double mean = 0;
        for (const Knob f : families) mean += detmath::log2(k[f]) / 5;
        const double over = mean - detmath::log2(0.92);
        if (over > 0)
            for (const Knob f : families) k[f] = std::max(info[f].lo, detmath::exp2(detmath::log2(k[f]) - over));
    }
    // ---- the colours
    s.greens = recolour(k, k[kGreensHue], k[kGreensChroma], k[kGreensLight], k[kGreensContrast]);
    s.soil = recolour(k, k[kSoilHue], k[kSoilChroma], k[kSoilLight], k[kSoilContrast]);
    s.stone = recolour(k, k[kStoneHue], k[kStoneChroma], k[kStoneLight], k[kStoneContrast], 0.6, 1.6);
    s.stone.tint = k[kStoneTint] < 0 ? -k[kStoneTint] : k[kStoneTint];
    s.stone.tint_hue = k[kStoneTint] < 0 ? 250 : 75;
    s.wood = recolour(k, k[kWoodHue], k[kWoodChroma], k[kWoodLight], 1.0);
    s.water = recolour(k, k[kWaterHue], k[kWaterChroma], k[kWaterLight], 1.0);
    s.brick = recolour(k, k[kBrickHue], k[kBrickChroma], k[kBrickLight], 1.0);
    s.metal = recolour(k, k[kMetalHue], k[kMetalChroma], 0.0, 1.0);
    s.rust = recolour(k, 0.0, k[kRustChroma], 0.0, 1.0);
    s.dye = recolour(k, k[kDyeHue], k[kDyeChroma], 0.0, 1.0);
    s.bloom = recolour(k, k[kBloomHue], k[kBloomChroma], 0.0, 1.0);
    s.mood = k[kMood];
    // ---- the character
    s.masses = k[kMasses];
    s.tone_spread = k[kToneSpread];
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
    s.clump = k[kClump];
    return s;
}

const Style& classic_style() {
    static const Style classic;
    return classic;
}

uint64_t style_number(const Tint& t) { return t.style < 0 ? t.seed : static_cast<uint64_t>(t.style); }

const Style& style_of(const Tint& t) {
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
    if (s.classic()) return "classic";
    return std::string(archetype_name(s.first)) + (s.share >= 0.45 ? " and " : ", somewhat ") + archetype_name(s.second);
}

}  // namespace spritegen::tiles
