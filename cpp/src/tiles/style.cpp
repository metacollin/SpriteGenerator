// Tile generator: styles (see style.hpp).
//
// A style is a set of knobs. Each archetype says where it would turn them,
// all the way; a seed leans on every axis, to its own extent, and then moves
// every knob a little on its own. Knobs that scale (chroma, densities) are
// blended as logarithms, so that twice and half as many cancel out; the
// others are blended as they are. Every knob ends within its range, and the
// colours of a family within the ranges of all families together.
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
    kShadow, kRelief,
    kMasses, kToneSpread, kBlades, kTufts, kFlowers, kPebbles, kGrit, kShells, kTwigs,
    kCobbleSize, kCobbleRound, kWander,
    kTrees, kRocks, kGrasses, kDryGrass, kWaterPlants, kConifers, kBushes, kClump,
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
        plus(kMood, -6, 6, 1);
        plus(kLight, -0.06, 0.06, 0.005);
        times(kChroma, 0.7, 1.35, 0.03);
        times(kContrast, 0.8, 1.25, 0.02);
        times(kShadow, 0.65, 1.45, 0.04);
        plus(kRelief, -1, 1, 0.1);
        plus(kMasses, -1, 1, 0.12);
        times(kToneSpread, 0.7, 1.4, 0.06);
        plus(kBlades, -1, 1, 0.15);
        times(kTufts, 0.45, 2.2, 0.06);
        times(kFlowers, 0.35, 2.5, 0.08);
        times(kPebbles, 0.4, 2.2, 0.06);
        times(kGrit, 0.5, 1.8, 0.06);
        times(kShells, 0.5, 1.8, 0.06);
        times(kTwigs, 0.5, 1.8, 0.06);
        times(kCobbleSize, 0.75, 1.3, 0.03);
        plus(kCobbleRound, -1, 1, 0.15);
        times(kWander, 0.55, 1.45, 0.04);
        times(kTrees, 0.45, 2.2, 0.06);
        times(kRocks, 0.45, 2.2, 0.06);
        times(kGrasses, 0.45, 2.2, 0.06);
        times(kDryGrass, 0.45, 2.2, 0.06);
        times(kWaterPlants, 0.45, 2.2, 0.06);
        times(kConifers, 0.4, 2.5, 0.3);
        times(kBushes, 0.5, 2.0, 0.2);
        times(kClump, 0.75, 1.35, 0.05);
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
        // lush: deep, rich greens and dark earth, more of what grows (tufts, flowers, trees), long blades, larger and
        // calmer masses of tone, fewer stones
        {{kGreensHue, 2},     {kGreensChroma, 1.18}, {kGreensLight, -0.03}, {kSoilChroma, 1.06},  {kSoilLight, -0.03}, {kWaterHue, -8},
         {kWoodLight, -0.015}, {kStoneLight, -0.015}, {kMasses, 0.45},      {kToneSpread, 1.08},  {kBlades, 1.0},      {kTufts, 1.5},
         {kFlowers, 2.0},     {kPebbles, 0.6},       {kGrit, 0.8},          {kShells, 0.9},       {kTwigs, 1.4},       {kTrees, 1.45},
         {kRocks, 0.65},      {kGrasses, 1.5},       {kDryGrass, 0.6},      {kWaterPlants, 1.5},  {kBushes, 1.4},      {kClump, 1.08}},
        // dry: greens toward yellow and pale, redder earth, sun-bleached wood and stone, more stones, short blades,
        // fewer tufts and flowers
        {{kGreensHue, -15},  {kGreensChroma, 0.78}, {kGreensLight, 0.035}, {kSoilHue, -10},     {kSoilChroma, 1.18}, {kSoilLight, 0.02},
         {kStoneLight, 0.03}, {kStoneTint, 0.006},  {kWoodLight, 0.03},    {kWoodChroma, 0.88}, {kWaterLight, 0.02}, {kWaterChroma, 0.88},
         {kBrickHue, 6},      {kBrickLight, 0.02},  {kToneSpread, 0.92},   {kBlades, -1.0},     {kTufts, 0.55},      {kFlowers, 0.4},
         {kPebbles, 1.9},     {kGrit, 1.4},         {kShells, 1.4},        {kTwigs, 0.75},      {kTrees, 0.65},      {kRocks, 2.0},
         {kGrasses, 0.6},     {kDryGrass, 1.8},     {kWaterPlants, 0.6},   {kClump, 0.95}},
        // tidy: calm, few small things, short blades, borders that wander little, larger cobbles with straighter joints,
        // clipped bushes, large clumps
        {{kContrast, 0.95}, {kGreensContrast, 0.97}, {kMasses, 0.6},     {kToneSpread, 0.72},  {kBlades, -0.6},     {kTufts, 0.6},
         {kFlowers, 0.85},  {kPebbles, 0.6},         {kGrit, 0.65},      {kShells, 0.75},      {kTwigs, 0.6},       {kCobbleSize, 1.2},
         {kCobbleRound, 1.0}, {kWander, 0.6},        {kTrees, 0.85},     {kRocks, 0.6},        {kGrasses, 0.75},    {kDryGrass, 0.7},
         {kWaterPlants, 0.85}, {kBushes, 1.3},       {kClump, 1.2}},
        // wild: busy, long blades, borders that wander much, more boulders and trees, small clumps, a little more contrast
        {{kContrast, 1.04}, {kMasses, -0.7},   {kToneSpread, 1.32}, {kBlades, 0.8},     {kTufts, 1.7},      {kFlowers, 1.2},   {kPebbles, 1.5},
         {kGrit, 1.4},      {kShells, 1.2},    {kTwigs, 1.5},       {kCobbleSize, 0.82}, {kCobbleRound, -1.0}, {kWander, 1.45},  {kTrees, 1.35},
         {kRocks, 1.7},     {kGrasses, 1.35},  {kDryGrass, 1.3},    {kWaterPlants, 1.3}, {kClump, 0.82}},
        // cool: every hue turned toward blue, bluish stone, less chroma, more pines
        {{kMood, -6},      {kGreensHue, 10},    {kGreensChroma, 0.92}, {kSoilHue, 7},        {kSoilChroma, 0.86}, {kStoneTint, -0.014},
         {kWoodHue, 6},    {kWoodChroma, 0.85}, {kWaterHue, 8},        {kWaterChroma, 0.95}, {kBrickHue, 8},      {kBrickChroma, 0.88},
         {kMetalHue, 14},  {kMetalChroma, 1.1}, {kRustChroma, 0.88},   {kChroma, 0.92},      {kLight, -0.015},    {kConifers, 1.8}},
        // warm: every hue turned toward gold, sandy stone, redder wood, a little more chroma, fewer pines
        {{kMood, 6},       {kGreensHue, -9},    {kGreensChroma, 1.06}, {kSoilHue, -7},        {kSoilChroma, 1.1},  {kStoneTint, 0.014},
         {kWoodHue, -8},   {kWoodChroma, 1.12}, {kWaterHue, -10},      {kWaterChroma, 1.05},  {kBrickHue, -6},    {kBrickChroma, 1.08},
         {kMetalHue, -14}, {kRustChroma, 1.1},  {kChroma, 1.06},       {kLight, 0.015},       {kConifers, 0.55}},
        // soft: close tones, light and a little pale, light shadows, faint rims and bevels, calmer masses
        {{kContrast, 0.8}, {kLight, 0.03}, {kChroma, 0.94}, {kShadow, 0.65}, {kRelief, -1.0}, {kToneSpread, 0.78}, {kMasses, 0.3}},
        // bold: tones far apart, deep shadows, strong rims, bevels and contours
        {{kContrast, 1.25}, {kLight, -0.02}, {kShadow, 1.45}, {kRelief, 1.0}, {kToneSpread, 1.15}},
        // muted: earthy, little chroma, greens toward olive
        {{kChroma, 0.7}, {kGreensHue, -5}, {kWaterChroma, 0.9}, {kBloomChroma, 0.85}, {kDyeChroma, 0.85}, {kMood, 2}, {kLight, -0.01}},
        // vivid: much chroma
        {{kChroma, 1.35}, {kGreensHue, 2}, {kWaterChroma, 1.06}, {kBloomChroma, 1.15}, {kDyeChroma, 1.12}, {kLight, 0.01}},
    }};
    return all[static_cast<std::size_t>(a)];
}

// A family's colours: its own knobs with those for every family, within the
// ranges of all families together (and of a family that has its own).
Recolour recolour(const std::array<double, kKnobs>& k, double hue, double chroma, double light, double contrast, double chroma_lo = 0.62,
                  double chroma_hi = 1.45) {
    Recolour r;
    r.hue = hue;
    r.chroma = std::clamp(chroma * k[kChroma], chroma_lo, chroma_hi);
    r.light = std::clamp(light + k[kLight], -0.06, 0.06);
    r.contrast = std::clamp(contrast * k[kContrast], 0.8, 1.25);
    return r;
}

}  // namespace

const char* archetype_name(Archetype a) {
    static const char* const kNames[kArchetypes] = {"lush", "dry", "tidy", "wild", "cool", "warm", "soft", "bold", "muted", "vivid"};
    return kNames[static_cast<int>(a) % kArchetypes];
}

Style make_style(uint64_t number) {
    Style s;
    if (number == 0) return s;
    s.number = number;
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    // The blend: the axes in an order of their own; much of one archetype of
    // the first axis, clearly one of the second, less of the third and a
    // little of each of the last two.
    FeatureRng r(number, salt("style"));
    std::array<int, kAxes> axes = {0, 1, 2, 3, 4};
    for (int i = kAxes - 1; i > 0; --i) std::swap(axes[static_cast<std::size_t>(i)], axes[static_cast<std::size_t>(r.below(i + 1))]);
    const double lo[kAxes] = {0.75, 0.45, 0.25, 0.0, 0.0}, hi[kAxes] = {1.0, 0.8, 0.5, 0.25, 0.25};
    std::array<Archetype, kAxes> pick{};
    std::array<double, kAxes> weight{};
    for (int i = 0; i < kAxes; ++i) {
        const int axis = axes[static_cast<std::size_t>(i)];
        const int side = r.below(2);
        pick[static_cast<std::size_t>(i)] = static_cast<Archetype>(2 * axis + side);
        weight[static_cast<std::size_t>(i)] = r.range(lo[i], hi[i]);
        s.lean[static_cast<std::size_t>(axis)] = side ? weight[static_cast<std::size_t>(i)] : -weight[static_cast<std::size_t>(i)];
    }
    s.first = pick[0];
    s.second = pick[1];
    s.third = pick[2];
    s.share = weight[1];
    s.third_share = weight[2];
    // in logarithms for the knobs that scale
    std::array<double, kKnobs> sum{};
    for (int i = 0; i < kAxes; ++i)
        for (const Turn& t : archetype_turns(pick[static_cast<std::size_t>(i)]))
            sum[t.knob] += weight[static_cast<std::size_t>(i)] * (info[t.knob].times ? detmath::log2(t.value) : t.value);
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
    return std::string(archetype_name(s.first)) + (s.share >= 0.6 ? " and " : ", somewhat ") + archetype_name(s.second);
}

int restep(int steps, const Style& s) {
    if (steps == 0 || (s.relief < 0.5 && s.relief > -0.5)) return steps;
    const int away = steps > 0 ? 1 : -1;
    return s.relief >= 0.5 ? steps + away : steps - away;
}

}  // namespace spritegen::tiles
