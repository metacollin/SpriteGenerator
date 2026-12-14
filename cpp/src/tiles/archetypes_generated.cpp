// Tile generator: biomes and archetypes from a seed (see archetypes.hpp), and
// the repair by the rules of legibility (legibility.hpp) that they share with
// the loose mode.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "archetypes_internal.hpp"
#include "materials_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/legibility.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {

const char* const kSchemeNames[kSchemes] = {"analogous", "complementary", "split-complementary", "triad", "square"};

// degrees, in [0, 360)
double around(double h) {
    h = std::fmod(h, 360.0);
    return h < 0 ? h + 360.0 : h;
}
// how far apart two hues are, the short way round: 0 to 180
double hue_gap(double a, double b) {
    const double d = around(a - b);
    return d > 180 ? 360 - d : d;
}

std::size_t at(Stuff s) { return static_cast<std::size_t>(s); }

// ------------------------------------------------------------- words ----

// The name of a colour, as a note says it: "violet", "dark teal", "pale gold", "ash".
std::string colour_word(double L, double C, double h) {
    if (C < 0.022) return L >= 0.82 ? "white" : (L >= 0.62 ? "pale grey" : (L >= 0.42 ? "ash" : "charcoal"));
    struct Band {
        double to;
        const char* name;
    };
    static const Band kBands[] = {{12, "rose"},   {36, "red"},    {58, "orange"}, {78, "amber"},  {97, "gold"},   {112, "yellow"}, {128, "lime"},
                                  {158, "green"}, {178, "jade"},  {200, "teal"},  {222, "cyan"},  {246, "azure"}, {270, "blue"},   {292, "indigo"},
                                  {318, "violet"}, {340, "plum"}, {350, "magenta"}, {360, "rose"}};
    const double hue = around(h);
    const char* name = "rose";
    for (const Band& b : kBands)
        if (hue < b.to) {
            name = b.name;
            break;
        }
    if (L < 0.40) return std::string("dark ") + name;
    if (L > 0.82) return std::string("pale ") + name;
    if (C < 0.045) return std::string("greyish ") + name;
    return name;
}

std::string word_of(uint32_t colour) {
    const OkLch c = to_lch(rgba_to_oklab(colour));
    return colour_word(c.L, c.C, c.h * 360.0);
}

// ------------------------------------------------------------- shifts ----

// The shift that brings the middle of a stuff of a world to (L, C, hue),
// keeping its own differences: `times` scales its spread of lightness
// (1: as in its world), `spread` its spread of hue.
StuffShift shift_to(int world, Stuff s, double L, double C, double hue, double times = 1, double spread = 1) {
    StuffShift sh;
    sh.turn = true;
    sh.hue = around(hue);
    sh.spread = spread;
    sh.light_times = times;
    sh.light_plus = L - times * stuff_light(world, static_cast<int>(s));
    sh.chroma_times = std::max(0.05, C / std::max(1e-3, stuff_chroma(world, static_cast<int>(s))));
    return sh;
}

// A number rounded to a unit (0.001, 0.05, 10 ...), so that a record is written short: 0.35, not 0.35000000000000003.
double rounded(double v, double unit) {
    if (unit >= 1) return std::round(v / unit) * unit;
    const double per = std::round(1.0 / unit);
    return std::round(v * per) / per;
}

// Every number of a shift rounded, so that a record reads well when printed.
void tidy(StuffShift& sh) {
    sh.hue = around(rounded(sh.hue, 0.1));
    if (sh.hue >= 360) sh.hue = 0;
    sh.spread = rounded(sh.spread, 0.01);
    sh.light_times = rounded(sh.light_times, 0.001);
    sh.light_plus = rounded(sh.light_plus, 0.001);
    sh.chroma_times = rounded(sh.chroma_times, 0.001);
    sh.chroma_plus = rounded(sh.chroma_plus, 0.001);
    sh.tint = rounded(sh.tint, 0.001);
    sh.tint_hue = around(rounded(sh.tint_hue, 0.1));
    if (sh.tint_hue >= 360) sh.tint_hue = 0;
    sh.contrast = rounded(sh.contrast, 0.001);
    if (sh.light_plus == 0) sh.light_plus = 0;  // (no minus zero)
    if (sh.chroma_plus == 0) sh.chroma_plus = 0;
}

// A record as it reads back from its text: what the reader keeps of it.
BiomeRecord canonical(const BiomeRecord& r) {
    BiomeRecord named = r;
    named.name = "canonical";  // (a name of the generator would be checked against the generator itself)
    Records back;
    std::string why;
    if (!read_records(write_record(named), back, why) || back.biomes.size() != 1) return r;
    back.biomes[0].name = r.name;
    return back.biomes[0];
}

// ------------------------------------------------------------- a draw ----

// The kinds of things whose habits a generated biome turns: those of the
// top-down view, and the vines and moss of the side view.
const char* const kHabitKinds[] = {"boulder", "stone",  "tall grass", "dry grass", "flowers", "lily pads", "reeds",   "puddle",      "leaves",  "mushrooms",
                                   "tree",    "pine",   "bare tree",  "bush",      "tuft",    "toadstools", "vine",   "hanging moss", "creeper", "roots"};
constexpr int kHabitCount = static_cast<int>(sizeof kHabitKinds / sizeof kHabitKinds[0]);

int kind_rank(const std::string& kind) {
    const std::vector<std::string>& all = detail_kinds();
    return static_cast<int>(std::find(all.begin(), all.end(), kind) - all.begin());
}

GeneratedBiome draw_biome(uint64_t seed, int world, int attempt) {
    FeatureRng r = FeatureRng(seed, salt("generated biome")).fork(static_cast<uint64_t>(attempt));
    GeneratedBiome g;
    BiomeRecord& b = g.record;
    b.name = generated_name(seed);
    b.world = world;

    // ---- the scheme: its key hue, and the hues of the scheme
    g.scheme = r.below(kSchemes);
    g.key_hue = rounded(r.range(0, 360), 0.1);
    const double key = g.key_hue;
    std::vector<double> others;  // the hues of the scheme other than the key
    switch (g.scheme) {
        case 0: {
            const double w = r.range(26, 40);
            others = {key + w, key - w};
            break;
        }
        case 1: others = {key + 180}; break;
        case 2: {
            const double w = r.range(24, 36);
            others = {key + 180 - w, key + 180 + w};
            break;
        }
        case 3: others = {key + 120, key + 240}; break;
        default: others = {key + 90, key + 180, key + 270}; break;
    }
    for (int i = static_cast<int>(others.size()) - 1; i > 0; --i) std::swap(others[static_cast<std::size_t>(i)], others[static_cast<std::size_t>(r.below(i + 1))]);
    const auto other = [&](int k) { return others[static_cast<std::size_t>(k) % others.size()]; };
    const auto any_hue = [&](int k) { return k == 0 ? key : other(k - 1); };
    const int hues = static_cast<int>(others.size()) + 1;

    // ---- which hue each family takes
    // the accents are set against the greens: the hue of the scheme furthest from the key, or the key's opposite
    double accent = key + 180;
    {
        double far = 0;
        for (const double h : others)
            if (hue_gap(h, key) > far) far = hue_gap(h, key), accent = h;
        if (far < 90) accent = key + 180 + r.range(-25, 25);
    }
    const double greens = key + r.range(-6, 6);
    const double soil = other(0) + r.range(-8, 8);
    // the water: another hue of the scheme; with only one other hue, that one or the key's (then apart in lightness)
    double water_hue = others.size() > 1 ? other(1) : (r.chance(0.5) ? other(0) : key);
    water_hue += r.range(-8, 8);
    const double wood = soil + r.range(-20, 20);
    const double straw = soil + r.range(-15, 15);
    const double moss = greens + r.range(-18, 18);
    const bool crowns_apart = r.chance(0.35);  // crowns of another hue of the scheme
    const int crown_hue = r.below(static_cast<int>(others.size()));
    const double crown_turn = r.range(-1, 1);
    const double leaf = crowns_apart ? other(crown_hue) + 10 * crown_turn : greens + 22 * crown_turn;
    // (brick, for roofs of clay tiles and walls: not of the greens' hue, so that a roof stands off the lawn)
    const int brick_hue = r.below(static_cast<int>(others.size()));
    const double brick = other(brick_hue) + r.range(-15, 15);
    const double stone_tint = any_hue(r.below(hues));
    const double metal_tint = any_hue(r.below(hues));
    // (the choice and the turn each a statement of its own: the two sides of a + may be evaluated in either order)
    const double rust_of = r.chance(0.5) ? accent : soil;
    const double rust = rust_of + r.range(-10, 10);
    const double litter_of = r.chance(0.5) ? accent : soil;
    const double litter = litter_of + r.range(-12, 12);
    const double gloom_tint = any_hue(r.below(hues));

    // ---- lightness: a plan that keeps the grounds that meet apart (further, where their hues are near: in an
    // analogous scheme lightness alone tells them apart)
    double grass_L = 0, sand_L = 0, earth_L = 0, water_L = 0, earth_times = 1;
    const double near = hue_gap(soil, greens) < 50 ? 0.04 : 0.0;
    const int plan = r.below(10) < 4 ? 0 : (r.below(10) < 6 ? 1 : 2);
    if (plan == 0) {
        // sand light, grass in the middle, earth darker, the water darker still
        grass_L = r.range(0.52, 0.70);
        sand_L = std::min(0.90, grass_L + r.range(0.14, 0.24));
        grass_L = std::min(grass_L, sand_L - 0.13);
        earth_L = std::max(0.40, grass_L - r.range(0.11, 0.19) - near);
        water_L = std::max(0.28, earth_L - r.range(0.09, 0.16));
    } else if (plan == 1) {
        // the water light, between the grass and the sand
        grass_L = r.range(0.50, 0.60);
        sand_L = r.range(std::max(grass_L + 0.25, 0.80), 0.90);
        water_L = std::min(0.74, (grass_L + sand_L) / 2 + r.range(-0.02, 0.02));
        earth_L = std::max(0.40, grass_L - r.range(0.11, 0.17) - near);
    } else {
        // a dark lawn on pale earth; the water dark, the sand light (the floor of a forest, of earth, stays dark: the
        // earth's ramps spread wider)
        grass_L = r.range(0.44, 0.56);
        earth_L = grass_L + r.range(0.13, 0.20) + near;
        earth_times = 1.75;
        sand_L = r.range(std::max(grass_L + 0.18, 0.70), 0.90);
        water_L = std::max(0.28, grass_L - r.range(0.11, 0.17));
    }
    const double stone_L = earth_L + 0.12 <= 0.84 ? earth_L + r.range(0.11, 0.17) : earth_L - r.range(0.11, 0.16);
    // crowns of the greens' own hue stand off the lawn by lightness alone: further down
    const double leaf_L = std::max(0.30, grass_L - (hue_gap(leaf, greens) < 45 ? r.range(0.13, 0.20) : r.range(0.09, 0.17)));
    const double moss_L = std::max(0.30, grass_L - r.range(0.0, 0.10));
    const double ice_L = std::clamp(water_L + 0.1, 0.78, 0.84);
    const double bloom_L = std::clamp(grass_L + r.range(0.06, 0.16), 0.62, 0.80);  // the pink of the flowers; the yellow lies lighter

    // ---- chroma: the masses calm, the accents strong
    double grass_C = r.range(0.07, 0.155);
    const double earth_C = r.range(0.04, 0.10), sand_C = r.range(0.03, 0.085), water_C = r.range(0.05, 0.13);
    double leaf_C = r.range(0.08, 0.15);
    // (greens of the yellows and the olives with little chroma read as mud, not as gold or lime: they keep more)
    const auto drab = [](double h) { return around(h) >= 50 && around(h) <= 130; };
    if (drab(greens)) grass_C = std::max(grass_C, 0.11);
    if (drab(leaf)) leaf_C = std::max(leaf_C, 0.11);
    const double moss_C = grass_C * r.range(0.8, 1.1), bloom_C = r.range(0.18, 0.24);

    // ---- the shifts (each draw a statement of its own, so that every compiler draws them in one order)
    const auto set = [&](Stuff s, const StuffShift& sh) { b.shift[at(s)] = sh; };
    const auto base_light = [&](Stuff s) { return stuff_light(world, static_cast<int>(s)); };
    {
        const double times = r.range(0.9, 1.25), spread = r.range(0.8, 1.6);
        set(Stuff::grass, shift_to(world, Stuff::grass, grass_L, grass_C, greens, times, spread));
    }
    set(Stuff::moss, shift_to(world, Stuff::moss, moss_L, moss_C, moss));
    {
        const double times = r.range(0.9, 1.2), spread = r.range(0.8, 1.5);
        set(Stuff::leaf, shift_to(world, Stuff::leaf, leaf_L, leaf_C, leaf, times, spread));
    }
    set(Stuff::earth, shift_to(world, Stuff::earth, earth_L, earth_C, soil, earth_times));
    {
        const double turn = r.range(-15, 15), spread = r.range(0.5, 1.0);
        set(Stuff::sand, shift_to(world, Stuff::sand, sand_L, sand_C, soil + turn, 1, spread));
    }
    {
        const double light = r.range(-0.06, 0.04), chroma = r.range(0.09, 0.15);
        set(Stuff::litter, shift_to(world, Stuff::litter, base_light(Stuff::litter) + light, chroma, litter));
    }
    {
        const double light = r.range(0.58, 0.82), chroma = r.range(0.04, 0.10);
        set(Stuff::straw, shift_to(world, Stuff::straw, light, chroma, straw));
    }
    {
        const double spread = r.range(0.8, 1.3);
        set(Stuff::water, shift_to(world, Stuff::water, water_L, water_C, water_hue, 1, spread));
        const double ice_C = r.range(0.03, 0.06);
        set(Stuff::ice, shift_to(world, Stuff::ice, ice_L, ice_C, water_hue));
    }
    {
        const double light = r.range(0.44, 0.70), chroma = r.range(0.04, 0.10);
        set(Stuff::wood, shift_to(world, Stuff::wood, light, chroma, wood));
    }
    {
        const double light = r.range(-0.08, 0.08), chroma = r.range(0.07, 0.13);
        set(Stuff::brick, shift_to(world, Stuff::brick, base_light(Stuff::brick) + light, chroma, brick));
    }
    {
        const double light = r.range(-0.06, 0.04), chroma = r.range(0.08, 0.13);
        set(Stuff::rust, shift_to(world, Stuff::rust, base_light(Stuff::rust) + light, chroma, rust));
    }
    // the accents: the flowers, the caps of toadstools, the dye of wool and paint (the rugs keep their colours apart)
    {
        const double spread = r.range(0.2, 0.5);
        set(Stuff::bloom, shift_to(world, Stuff::bloom, bloom_L, bloom_C, accent, 1, spread));
        const double light = r.range(-0.04, 0.06), chroma = r.range(0.11, 0.16), turn = r.range(-15, 15);
        set(Stuff::dye, shift_to(world, Stuff::dye, base_light(Stuff::dye) + light, chroma, accent + turn));
    }
    {
        // stone: nearly grey, tinted toward a hue of the scheme; its stones stay of several greys
        StuffShift st;
        st.spread = r.range(0.4, 0.9);
        st.light_plus = stone_L - stuff_light(world, static_cast<int>(Stuff::stone));
        st.chroma_times = r.range(0.8, 1.5);
        st.tint = r.range(0.01, 0.026);
        st.tint_hue = around(stone_tint);
        set(Stuff::stone, st);
        StuffShift metal;
        metal.light_plus = r.range(-0.04, 0.04);
        metal.tint = r.range(0.006, 0.016);
        metal.tint_hue = around(metal_tint);
        set(Stuff::metal, metal);
        StuffShift gloom;
        gloom.light_plus = r.range(-0.03, 0.02);
        gloom.tint = r.range(0.01, 0.024);
        gloom.tint_hue = around(gloom_tint);
        set(Stuff::gloom, gloom);
    }
    // (white foam and petals, snow and the glow of lava keep their colours)

    // ---- the sky: of a hue of the scheme by day; now and then a dusk, dark above and the colour of the accents below
    const bool dusk = r.chance(0.18);
    b.sky_high.lch = b.sky_low.lch = true;
    if (dusk) {
        b.sky_high.L = rounded(r.range(0.26, 0.42), 0.001);
        b.sky_high.C = rounded(r.range(0.04, 0.10), 0.001);
        b.sky_high.H = rounded(around(any_hue(r.below(hues))), 0.1);
        b.sky_low.L = rounded(b.sky_high.L + r.range(0.22, 0.36), 0.001);
        b.sky_low.C = rounded(r.range(0.06, 0.12), 0.001);
        b.sky_low.H = rounded(around(accent), 0.1);
    } else {
        b.sky_high.L = rounded(r.range(0.6, 0.82), 0.001);
        b.sky_high.C = rounded(r.range(0.03, 0.09), 0.001);
        b.sky_high.H = rounded(around(r.chance(0.6) ? water_hue : any_hue(r.below(hues))), 0.1);
        b.sky_low.L = rounded(r.range(0.86, 0.94), 0.001);
        b.sky_low.C = rounded(r.range(0.02, 0.06), 0.001);
        b.sky_low.H = rounded(around(any_hue(r.below(hues))), 0.1);
    }
    for (SkyColour* c : {&b.sky_high, &b.sky_low})
        if (c->H >= 360) c->H = 0;

    // ---- habits: more of a few kinds, fewer of a few others, calm as a whole
    {
        std::vector<int> order(kHabitCount);
        for (int k = 0; k < kHabitCount; ++k) order[static_cast<std::size_t>(k)] = k;
        for (int i = kHabitCount - 1; i > 0; --i) std::swap(order[static_cast<std::size_t>(i)], order[static_cast<std::size_t>(r.below(i + 1))]);
        const int more = 2 + r.below(2), fewer = 2 + r.below(2);
        double up = 0, down = 0;
        for (int k = 0; k < more + fewer; ++k) {
            Habit h;
            h.kind = kHabitKinds[order[static_cast<std::size_t>(k)]];
            if (k < more) {
                h.times = rounded(r.range(1.6, 3.0), 0.05);
                const bool drifts = r.chance(0.4);
                const double wider = r.range(40, 300);
                if (drifts) h.wider = static_cast<int>(rounded(wider, 10));
                up += detmath::log2(h.times);
            } else {
                h.times = r.chance(0.3) ? 0.0 : rounded(r.range(0.15, 0.6), 0.05);
                down += detmath::log2(std::max(0.25, h.times));
            }
            b.plenty.push_back(h);
        }
        // calm as a whole: what there is more of weighs no more than what there is less of
        if (up + down > 0)
            for (Habit& h : b.plenty)
                if (h.times > 1) h.times = rounded(detmath::exp2(detmath::log2(h.times) * (-down / up)), 0.05);
        std::sort(b.plenty.begin(), b.plenty.end(), [](const Habit& x, const Habit& y) { return kind_rank(x.kind) < kind_rank(y.kind); });
    }
    // snow where the world is cold and light (its grass and water of the blues), lit lamps where the sky is dark
    {
        const auto cold = [](double h) { return around(h) >= 160 && around(h) <= 300; };
        b.snow = cold(greens) && (cold(water_hue) || cold(b.sky_high.H)) && grass_L >= 0.55 && r.chance(0.4);
        b.lamps = dusk && r.chance(0.75);
    }
    for (StuffShift& sh : b.shift) tidy(sh);
    return g;
}

// ------------------------------------------------------------ repairs ----

constexpr double kLow = 0.24, kHigh = 0.90;  // where a repair keeps the middle of a ground

// The lightness of the middle of a stuff that a record makes, before a style (see ramp_of).
double light_of(const BiomeRecord& r, Stuff s) {
    const StuffShift& sh = r.shift[at(s)];
    return std::clamp(sh.light_times * stuff_light(r.world, static_cast<int>(s)) + sh.light_plus, 0.16, 0.95);
}

// Moves two stuffs apart in lightness by `by` in all: the lighter up, the darker down, each by half if it has room
// for it, the other by the rest. Snow, which a generated biome leaves white, does not move.
void move_apart(BiomeRecord& r, Stuff a, double la, Stuff b, double lb, double by) {
    if (by <= 0) return;
    if (a == b) {
        // (two keys of one stuff, such as the earth and the floor of a forest: its ramps spread wider)
        r.shift[at(a)].light_times *= 1.2;
        return;
    }
    const bool a_up = la > lb || (la == lb && static_cast<int>(a) < static_cast<int>(b));
    const Stuff up = a_up ? a : b, down = a_up ? b : a;
    const double room_up = up == Stuff::snow ? 0 : std::max(0.0, kHigh - light_of(r, up));
    const double room_down = down == Stuff::snow ? 0 : std::max(0.0, light_of(r, down) - kLow);
    double go_up = std::min(by / 2, room_up);
    const double go_down = std::min(by - go_up, room_down);
    go_up = std::min(by - go_down, room_up);
    r.shift[at(up)].light_plus += go_up;
    r.shift[at(down)].light_plus -= go_down;
}

// The hue that the middle of a stuff takes in a record.
double middle_hue(const BiomeRecord& r, Stuff s) {
    const StuffShift& sh = r.shift[at(s)];
    return sh.turn ? sh.hue : (sh.from_set ? sh.from : stuff_hue(r.world, static_cast<int>(s)));
}

// Repairs what fails in one round; false if nothing could be done. Only what a repair touches changes.
bool repair_round(BiomeRecord& r, const std::vector<RuleCheck>& fails) {
    const RuleThresholds& th = rule_thresholds();
    const double extra = 0.03;  // a repair goes this much past the threshold
    std::vector<bool> touched(kStuffs, false);
    const auto touch = [&](Stuff s) -> StuffShift& {
        touched[at(s)] = true;
        return r.shift[at(s)];
    };
    bool accents_apart = false, habits = false;
    for (const RuleCheck& c : fails) {
        const auto stuff = [&](std::size_t k) { return static_cast<Stuff>(c.stuffs[k]); };
        switch (c.rule) {
            case Rule::grounds:
                if (c.stuffs.size() == 2 && c.lights.size() == 2) {
                    touch(stuff(0));
                    touch(stuff(1));
                    move_apart(r, stuff(0), c.lights[0], stuff(1), c.lights[1], th.apart_light + extra - std::fabs(c.lights[0] - c.lights[1]));
                }
                break;
            case Rule::crowns:
                if (c.lights.size() == 2) {
                    // the crowns darker than the lawn (or the lawn lighter, if they have no room)
                    const double need = th.crown_light + extra - std::fabs(c.lights[0] - c.lights[1]);
                    if (c.lights[0] <= c.lights[1] || light_of(r, Stuff::leaf) - kLow > need)
                        touch(Stuff::leaf).light_plus -= need + (c.lights[0] > c.lights[1] ? 2 * (c.lights[0] - c.lights[1]) : 0);
                    else touch(Stuff::grass).light_plus += need;
                }
                break;
            case Rule::accents:
                if (c.what == "the strongest accent against the grass") {
                    touch(Stuff::bloom).chroma_times *= 1.25;
                    touch(Stuff::grass).chroma_times *= 0.92;
                } else accents_apart = true;
                break;
            case Rule::masses:
                if (!c.stuffs.empty()) touch(stuff(0)).chroma_times *= (th.mass_chroma - 0.03) / std::max(0.05, th.mass_chroma - c.margin);
                break;
            case Rule::ramps:
                if (!c.stuffs.empty() && !c.lights.empty()) {
                    StuffShift& sh = touch(stuff(0));
                    if (c.lights[0] > 0.80) sh.light_plus -= 0.05;
                    else if (c.lights[0] < 0.32) sh.light_plus += 0.05;
                    else sh.contrast *= 1.15;
                }
                break;
            case Rule::shade:
                if (!c.stuffs.empty() && stuff(0) != Stuff::snow) touch(stuff(0)).light_plus += 0.05;
                break;
            case Rule::calm:
                if (c.what == "the habits of the biome") habits = true;
                break;
            case Rule::light: break;
        }
    }
    if (accents_apart) {
        // the accents turned further from the hue of the grass, and a little stronger
        const double grass = middle_hue(r, Stuff::grass), bloom = middle_hue(r, Stuff::bloom);
        double away = std::fmod(bloom - grass + 540.0, 360.0) - 180.0;
        StuffShift& sh = touch(Stuff::bloom);
        sh.turn = true;
        sh.hue = around(bloom + (away >= 0 ? 20.0 : -20.0));
        sh.chroma_times *= 1.1;
    }
    if (habits)
        for (Habit& h : r.plenty)
            if (h.times > 1) h.times = rounded(1 + (h.times - 1) * 0.7, 0.05);
    bool did = habits;
    for (int k = 0; k < kStuffs; ++k)
        if (touched[static_cast<std::size_t>(k)]) {
            tidy(r.shift[static_cast<std::size_t>(k)]);
            did = true;
        }
    return did;
}

// The failures of a record in the classic style and in `style`, for tints of `seed`; and the least margin of all.
std::vector<RuleCheck> failures_of(const BiomeRecord& r, uint64_t seed, int64_t style, double& least) {
    const TrialBiome trial(r);
    std::vector<RuleCheck> out;
    least = 1e9;
    std::vector<int64_t> styles = {0};
    if (style != 0) styles.push_back(style);
    for (const int64_t s : styles)
        for (RuleCheck& c : measure_rules(Tint{trial.number(), seed, s})) {
            least = std::min(least, c.margin);
            if (!c.passes()) out.push_back(std::move(c));
        }
    return out;
}

}  // namespace

// ------------------------------------------------------------ shared ----

void no_dark_puddles(BiomeRecord& r) {
    if (light_of(r, Stuff::water) >= 0.45) return;
    // (a puddle is water in a hollow of the earth with a glint on it: dark water makes it a dark lens with a white
    // dash, which reads as an eye)
    for (Habit& h : r.plenty)
        if (h.kind == "puddle") {
            h.times = 0;
            h.wider = 0;
            return;
        }
    Habit none;
    none.kind = "puddle";
    none.times = 0;
    r.plenty.push_back(none);
    std::sort(r.plenty.begin(), r.plenty.end(), [](const Habit& x, const Habit& y) { return kind_rank(x.kind) < kind_rank(y.kind); });
}

// "violet grass, teal earth, amber water, gold flowers, blue crowns": the
// colours of a biome as they are drawn, in the classic style.
std::string generated_note(const BiomeRecord& r, uint64_t seed) {
    const TrialBiome trial(r);
    const Tint t{trial.number(), seed, 0};
    const Inks grass = grass_inks(t), dirt = dirt_inks(t), water = water_inks(t), leaf = foliage_inks(t);
    // the flowers: the stronger of the two in the grass
    const OkLch a = to_lch(rgba_to_oklab(grass.ramps[4][kMidTone])), b = to_lch(rgba_to_oklab(grass.ramps[5][kMidTone]));
    const OkLch& flower = a.C >= b.C ? a : b;
    std::string note = word_of(grass.ramps[0][kMidTone]) + " grass, " + word_of(dirt.ramps[0][kMidTone]) + " earth, " + word_of(water.ramps[0][kMidTone]) +
                       " water, " + colour_word(flower.L, flower.C, flower.h * 360.0) + " flowers, " + word_of(leaf.ramps[0][kMidTone]) + " crowns";
    if (r.snow) note += ", snow on the roofs";
    if (r.lamps) note += ", lamps lit";
    return note;
}


bool repair_by_rules(BiomeRecord& r, uint64_t seed, int64_t style, int& rounds, double& least) {
    rounds = 0;
    for (int round = 0;; ++round) {
        const std::vector<RuleCheck> fails = failures_of(r, seed, style, least);
        if (fails.empty()) return true;
        if (round == kRepairRounds || !repair_round(r, fails)) return false;
        ++rounds;
    }
}

// ------------------------------------------------------------ public ----

const char* scheme_name(int scheme) { return kSchemeNames[std::clamp(scheme, 0, kSchemes - 1)]; }

GeneratedBiome generate_biome(uint64_t seed, int world) {
    if (world < 0 || world > 1) world = FeatureRng(seed, salt("generated world")).below(2);
    GeneratedBiome best;
    double best_least = -1e9;
    for (int attempt = 0; attempt < kDraws; ++attempt) {
        GeneratedBiome g = draw_biome(seed, world, attempt);
        double least = 0;
        int rounds = 0;
        const bool ok = repair_by_rules(g.record, seed, -1, rounds, least);
        g.repairs = rounds;
        g.draws = attempt + 1;
        g.legible = ok;
        if (ok || least > best_least) {
            best = g;
            best_least = least;
        }
        if (ok) break;
    }
    best.draws = std::max(best.draws, 1);
    no_dark_puddles(best.record);
    best.record.note = generated_note(best.record, seed);
    best.record = canonical(best.record);
    return best;
}

namespace {

struct GeneratedCache {
    std::mutex lock;
    std::map<uint64_t, std::unique_ptr<GeneratedBiome>> biomes;
    std::map<uint64_t, std::unique_ptr<ArchetypeRecord>> archetypes;
};

GeneratedCache& cache() {
    static GeneratedCache c;
    return c;
}

const GeneratedBiome& generated(uint64_t seed) {
    GeneratedCache& c = cache();
    {
        const std::lock_guard<std::mutex> hold(c.lock);
        const auto it = c.biomes.find(seed);
        if (it != c.biomes.end()) return *it->second;
    }
    // (made outside the lock: another thread may make the same one meanwhile, and it is the same)
    auto made = std::make_unique<GeneratedBiome>(generate_biome(seed));
    const std::lock_guard<std::mutex> hold(c.lock);
    std::unique_ptr<GeneratedBiome>& slot = c.biomes[seed];
    if (!slot) slot = std::move(made);
    return *slot;
}

// ------------------------------------------------------ the archetype ----

// A turn of a knob in words: "flowers 2.9", "greens.hue -41".
std::string turn_words(const KnobInfo& k, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, k.times ? "%s %.2f" : (std::fabs(v) >= 1 ? "%s %.0f" : "%s %.3f"), k.name, v);
    return buf;
}

ArchetypeRecord make_archetype(uint64_t seed) {
    FeatureRng r(seed, salt("generated archetype"));
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    ArchetypeRecord a;
    a.name = generated_name(seed);
    std::vector<int> order(kKnobs);
    for (int k = 0; k < kKnobs; ++k) order[static_cast<std::size_t>(k)] = k;
    for (int i = kKnobs - 1; i > 0; --i) std::swap(order[static_cast<std::size_t>(i)], order[static_cast<std::size_t>(r.below(i + 1))]);
    const int strong = 3 + r.below(2), little = 4 + r.below(3);
    std::string strongly, a_little;
    for (int k = 0; k < strong + little; ++k) {
        const int n = order[static_cast<std::size_t>(k)];
        const KnobInfo& ki = info[static_cast<std::size_t>(n)];
        const bool up = r.below(2) == 1;
        // strongly: most of the way to a wide limit; a little: some of the way to an end of its range
        const double f = k < strong ? r.range(0.6, 1.0) : r.range(0.2, 0.5);
        const double end = k < strong ? (up ? ki.wide_hi : ki.wide_lo) : (up ? ki.hi : ki.lo);
        double v = ki.times ? detmath::exp2(f * detmath::log2(end)) : f * end;
        v = ki.times ? rounded(v, 0.01) : (std::fabs(end) >= 2 ? rounded(v, 0.1) : rounded(v, 0.001));
        if (v == 0 || (ki.times && v == 1)) continue;
        a.turns.push_back({n, v});
        std::string& words = k < strong ? strongly : a_little;
        words += (words.empty() ? "" : ", ") + turn_words(ki, v);
    }
    std::sort(a.turns.begin(), a.turns.end(), [](const KnobTurn& x, const KnobTurn& y) { return x.knob < y.knob; });
    a.note = "from seed " + std::to_string(seed) + ": strongly " + strongly + (a_little.empty() ? "" : "; a little " + a_little);
    return a;
}

}  // namespace

const BiomeRecord& generated_biome(uint64_t seed) { return generated(seed).record; }

const GeneratedBiome& generated_biome_info(uint64_t seed) { return generated(seed); }

std::string generated_scheme(uint64_t seed) {
    const GeneratedBiome& g = generated(seed);
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s, key hue %.0f", scheme_name(g.scheme), g.key_hue);
    return buf;
}

const ArchetypeRecord& generated_archetype(uint64_t seed) {
    GeneratedCache& c = cache();
    {
        const std::lock_guard<std::mutex> hold(c.lock);
        const auto it = c.archetypes.find(seed);
        if (it != c.archetypes.end()) return *it->second;
    }
    auto made = std::make_unique<ArchetypeRecord>(make_archetype(seed));
    const std::lock_guard<std::mutex> hold(c.lock);
    std::unique_ptr<ArchetypeRecord>& slot = c.archetypes[seed];
    if (!slot) slot = std::move(made);
    return *slot;
}

}  // namespace spritegen::tiles
