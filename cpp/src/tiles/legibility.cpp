// Tile generator: the rules of legibility (see legibility.hpp), measured on
// the inks of a tint.
#include "spritegen/tiles/legibility.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "details_internal.hpp"
#include "materials_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles/details.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {

// The numbers, calibrated on the hand-made biomes (see legibility.hpp, and
// the README: "Biomes and archetypes from a seed").
const RuleThresholds kThresholds = {
    /* apart_light */ 0.045, /* apart_colour */ 0.055, /* apart_chroma */ 0.03,
    /* accent_chroma */ 0.85, /* accent_apart */ 0.08,
    /* mass_chroma */ 0.21,
    /* ramp_step */ 0.02, /* ramp_span */ 0.17, /* ramp_black */ 0.08, /* ramp_white */ 0.99,
    /* crown_light */ 0.04, /* crown_colour */ 0.055,
    /* shade_core */ 0.015, /* shade_fringe */ 0.006,
    /* calm_style */ 0.05, /* calm_habits */ 0.5,
};

const char* const kRuleNames[kRules] = {"grounds apart", "accents stronger", "masses calm", "ramps dark to light", "crowns off the lawn", "shade darker", "one light", "calm dominates"};

std::string num(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3f", v);
    return buf;
}

double lightness(uint32_t c) { return rgba_to_oklab(c).L; }
// (roots of sums of squares, as to_lch has them, not std::hypot: every machine rounds a square root alike, and what is
// measured here decides what a generated biome becomes)
double chroma(const OkLab& c) { return std::sqrt(c.a * c.a + c.b * c.b); }
double colour_gap(const OkLab& x, const OkLab& y) {
    const double da = x.a - y.a, db = x.b - y.b;
    return std::sqrt(da * da + db * db);
}

// A key colour: the middle tone of a ramp.
OkLab key(const Inks& inks, int ramp) { return rgba_to_oklab(inks.ramps[static_cast<std::size_t>(ramp)][kMidTone]); }

// How far two colours are apart, as the rule of grounds asks: in lightness,
// or in colour with enough chroma on both sides. The margin is the larger of
// the two ways; the numbers say both.
struct Apart {
    double margin;
    std::string numbers;
};
Apart apart(const OkLab& x, const OkLab& y, double want_light, double want_colour, double want_chroma) {
    const double dl = std::fabs(x.L - y.L), dc = colour_gap(x, y), least = std::min(chroma(x), chroma(y));
    const double by_light = dl - want_light, by_colour = std::min(dc - want_colour, least - want_chroma);
    return {std::max(by_light, by_colour), "lightness " + num(dl) + " apart (" + num(want_light) + " wanted), or colour " + num(dc) + " (" + num(want_colour) +
                                               ") with chroma " + num(least) + " (" + num(want_chroma) + ")"};
}

// The shadow of a thing over an opaque colour, as over_at mixes them (alpha
// is straight; in whole numbers, so that every machine mixes alike).
uint32_t shadowed(uint32_t ground, uint32_t shadow, int alpha) {
    uint32_t out = 0xFF000000u;
    for (int k = 0; k < 3; ++k) {
        const int s = static_cast<int>((shadow >> (8 * k)) & 0xFF), d = static_cast<int>((ground >> (8 * k)) & 0xFF);
        const int rest = 255 * (255 - alpha), total = alpha * 255 + rest;
        out |= static_cast<uint32_t>((s * alpha * 255 + d * rest + total / 2) / total) << (8 * k);
    }
    return out;
}

// A ground as the rule of grounds sees it: the middle tone of its main ramp (water: and of its shallows).
struct Seen {
    const char* name;
    Stuff stuff;
    OkLab body;
    bool water = false;
    OkLab shallows{};  // water: what lies along its banks
};

}  // namespace

const char* rule_name(Rule r) { return kRuleNames[std::clamp(static_cast<int>(r), 0, kRules - 1)]; }

const RuleThresholds& rule_thresholds() { return kThresholds; }

std::string RuleCheck::text() const { return std::string(rule_name(rule)) + ": " + what + ": " + numbers; }

std::vector<RuleCheck> measure_rules(const Tint& t, const RuleThresholds& th) {
    std::vector<RuleCheck> out;
    const auto add = [&](Rule rule, const std::string& what, std::initializer_list<Stuff> stuffs, double margin, const std::string& numbers,
                         std::initializer_list<double> lights = {}) {
        RuleCheck c;
        c.rule = rule;
        c.what = what;
        for (const Stuff s : stuffs) c.stuffs.push_back(static_cast<int>(s));
        c.lights = lights;
        c.margin = margin;
        c.numbers = numbers;
        out.push_back(c);
    };
    const Inks grass = grass_inks(t), dirt = dirt_inks(t), sand = sand_inks(t), water = water_inks(t), cobble = cobble_inks(t), forest = forest_inks(t),
               snow = snow_inks(t), ice = ice_inks(t), leaf = foliage_inks(t), planks = planks_inks(t);
    const Inks things = detail::inks(View::top, t);

    // ---- grounds that meet stay apart
    const Seen g_grass{"grass", Stuff::grass, key(grass, 0)}, g_earth{"earth", Stuff::earth, key(dirt, 0)}, g_sand{"sand", Stuff::sand, key(sand, 0)},
        g_water{"water", Stuff::water, key(water, 0), true, key(water, 3)}, g_stone{"cobbles", Stuff::stone, key(cobble, 1)},
        g_forest{"the floor of a forest", Stuff::earth, key(forest, 0)}, g_snow{"snow", Stuff::snow, key(snow, 0)}, g_ice{"ice", Stuff::ice, key(ice, 0)};
    const Seen* const kPairs[][2] = {{&g_grass, &g_earth}, {&g_grass, &g_sand},  {&g_grass, &g_water},  {&g_earth, &g_water}, {&g_sand, &g_water},
                                       {&g_earth, &g_stone}, {&g_grass, &g_forest}, {&g_earth, &g_forest}, {&g_forest, &g_water}, {&g_grass, &g_snow},
                                       {&g_earth, &g_snow},  {&g_ice, &g_snow},    {&g_ice, &g_water}};
    for (const auto& pair : kPairs) {
        const Seen &a = *pair[0], &b = *pair[1];
        Apart best = apart(a.body, b.body, th.apart_light, th.apart_colour, th.apart_chroma);
        // water: its body, or its shallows, which lie along every bank
        const Seen* wet = a.water ? &a : (b.water ? &b : nullptr);
        if (wet) {
            const Seen& dry = wet == &a ? b : a;
            const Apart bank = apart(wet->shallows, dry.body, th.apart_light, th.apart_colour, th.apart_chroma);
            best.numbers = "its body " + best.numbers + "; its shallows " + bank.numbers;
            best.margin = std::max(best.margin, bank.margin);
        }
        add(Rule::grounds, std::string(a.name) + " and " + b.name, {a.stuff, b.stuff}, best.margin, best.numbers, {a.body.L, b.body.L});
    }

    // ---- accents stronger than masses
    {
        const OkLab lawn = g_grass.body;
        const struct {
            const char* name;
            OkLab colour;
        } accents[] = {{"the yellow flowers", key(grass, 4)}, {"the pink flowers", key(grass, 5)}, {"the caps of toadstools", key(things, detail::kCapRed)}};
        double strongest = 0;
        for (const auto& a : accents) strongest = std::max(strongest, chroma(a.colour));
        const double ratio = strongest / std::max(chroma(lawn), 1e-6);
        add(Rule::accents, "the strongest accent against the grass", {Stuff::bloom, Stuff::grass}, ratio - th.accent_chroma,
            num(ratio) + " times the chroma of the grass (" + num(th.accent_chroma) + " wanted): " + num(strongest) + " against " + num(chroma(lawn)));
        for (const auto& a : accents) {
            const double d = delta_e(a.colour, lawn);
            add(Rule::accents, std::string(a.name) + " against the grass", {Stuff::bloom, Stuff::grass}, d - th.accent_apart,
                num(d) + " from the grass (" + num(th.accent_apart) + " wanted)", {a.colour.L, lawn.L});
        }
    }

    // ---- masses calm
    for (const Seen* g : {&g_grass, &g_earth, &g_sand, &g_stone, &g_water}) {
        const double c = chroma(g->body);
        add(Rule::masses, std::string("the chroma of the ") + g->name, {g->stuff}, th.mass_chroma - c, "chroma " + num(c) + " (at most " + num(th.mass_chroma) + ")",
            {g->body.L});
    }

    // ---- the key ramps run dark to light, in steps that show, never black or white at their ends
    {
        const struct {
            const char* name;
            Stuff stuff;
            const Inks* inks;
            int ramp;
        } ramps[] = {{"the grass", Stuff::grass, &grass, 0},           {"the sunlit grass", Stuff::grass, &grass, 1},
                     {"the grass in shade", Stuff::grass, &grass, 2},   {"the yellow flowers", Stuff::bloom, &grass, 4},
                     {"the pink flowers", Stuff::bloom, &grass, 5},     {"the earth", Stuff::earth, &dirt, 0},
                     {"the dry earth", Stuff::earth, &dirt, 1},         {"the damp earth", Stuff::earth, &dirt, 2},
                     {"the sand", Stuff::sand, &sand, 0},              {"the bleached sand", Stuff::sand, &sand, 1},
                     {"the water", Stuff::water, &water, 0},           {"the shallows", Stuff::water, &water, 3},
                     {"the cobbles", Stuff::stone, &cobble, 1},         {"the warm cobbles", Stuff::stone, &cobble, 2},
                     {"the slate cobbles", Stuff::stone, &cobble, 3},   {"the sandstone cobbles", Stuff::stone, &cobble, 4},
                     {"the floor of a forest", Stuff::earth, &forest, 0}, {"the moss of a forest", Stuff::moss, &forest, 1},
                     {"the fallen leaves", Stuff::litter, &forest, 2},  {"the snow", Stuff::snow, &snow, 0},
                     {"the ice", Stuff::ice, &ice, 0},                 {"the crowns", Stuff::leaf, &leaf, 0},
                     {"the sunlit crowns", Stuff::leaf, &leaf, 1},      {"the crowns in shade", Stuff::leaf, &leaf, 2},
                     {"the planks", Stuff::wood, &planks, 1},          {"the caps of toadstools", Stuff::bloom, &things, detail::kCapRed}};
        for (const auto& r : ramps) {
            const Ramp& ramp = r.inks->ramps[static_cast<std::size_t>(r.ramp)];
            // Every step lighter than the one before. A ramp built near white or near black is squeezed on that side
            // (see make_ramp): its steps there are small, and it models a surface with the steps of its other side,
            // which must show: the least step of the wider side.
            double least = 1, dark_side = 1, light_side = 1;
            for (int k = 1; k < kTones; ++k) {
                const double step = lightness(ramp[static_cast<std::size_t>(k)]) - lightness(ramp[static_cast<std::size_t>(k - 1)]);
                least = std::min(least, step);
                (k <= kMidTone ? dark_side : light_side) = std::min(k <= kMidTone ? dark_side : light_side, step);
            }
            const double side = std::max(dark_side, light_side);
            const double dark = lightness(ramp[0]), light = lightness(ramp[kTones - 1]), span = light - dark;
            const double margin = std::min({least, side - th.ramp_step, span - th.ramp_span, dark - th.ramp_black, th.ramp_white - light});
            add(Rule::ramps, std::string("the ramp of ") + r.name, {r.stuff}, margin,
                "every step lighter than the one before (the least " + num(least) + "), the steps of its wider side at least " + num(side) + " (" + num(th.ramp_step) +
                    " wanted), from " + num(dark) + " (at least " + num(th.ramp_black) + ") to " + num(light) + " (at most " + num(th.ramp_white) + "): a span of " +
                    num(span) + " (" + num(th.ramp_span) + ")",
                {lightness(ramp[kMidTone])});
        }
    }

    // ---- crowns stand off the lawn: their shaded clumps, apart from it
    {
        const Apart a = apart(key(leaf, 2), g_grass.body, th.crown_light, th.crown_colour, th.apart_chroma);
        add(Rule::crowns, "the crowns in shade and the lawn", {Stuff::leaf, Stuff::grass}, a.margin, a.numbers, {key(leaf, 2).L, g_grass.body.L});
    }

    // ---- shadows read darker than every ground they fall on
    {
        const uint32_t dark = thing_shadow(t);
        const struct {
            const char* name;
            Stuff stuff;
            const Inks* inks;
            int ramp;
        } grounds[] = {{"grass", Stuff::grass, &grass, 0}, {"earth", Stuff::earth, &dirt, 0},  {"sand", Stuff::sand, &sand, 0},
                       {"cobbles", Stuff::stone, &cobble, 1}, {"planks", Stuff::wood, &planks, 1}, {"snow", Stuff::snow, &snow, 0},
                       {"ice", Stuff::ice, &ice, 0},      {"water", Stuff::water, &water, 0}};
        for (const auto& g : grounds) {
            const uint32_t under = g.inks->ramps[static_cast<std::size_t>(g.ramp)][kMidTone];
            const double l = lightness(under), core = l - lightness(shadowed(under, dark, 92)), fringe = l - lightness(shadowed(under, dark, 46));
            add(Rule::shade, std::string("a shadow on the ") + g.name, {g.stuff}, std::min(core - th.shade_core, fringe - th.shade_fringe),
                "darker by " + num(core) + " under a thing (" + num(th.shade_core) + " wanted), " + num(fringe) + " at its fringe (" + num(th.shade_fringe) + ")", {l});
        }
    }

    // ---- one light: no ramp of any material lighter in its shadow tone than in its light
    for (const Material& m : materials()) {
        const Inks inks = m.inks(t);
        double least = 1;
        for (const Ramp& ramp : inks.ramps) {
            if ((ramp[kMidTone] >> 24) == 0) continue;  // (what has no colour)
            least = std::min(least, lightness(ramp[7]) - lightness(ramp[2]));
        }
        add(Rule::light, std::string("the ramps of the ") + m.name, {}, least, "its lights at least " + num(least) + " lighter than its shadows (above 0 wanted)");
    }

    // ---- calm dominates
    {
        const Style& st = style_of(t);
        const double mean = (detmath::log2(st.trees) + detmath::log2(st.rocks) + detmath::log2(st.grasses) + detmath::log2(st.dry_grass) + detmath::log2(st.water_plants)) / 5;
        add(Rule::calm, "the things of the style", {}, th.calm_style - mean,
            "the mean of the logarithms of its five families " + num(mean) + " (at most " + num(th.calm_style) + ")");
        double sum = 0;
        const std::vector<std::string>& kinds = detail_kinds();
        for (const std::string& kind : kinds) sum += detmath::log2(std::max(0.25, plenty_of(t, kind).times));
        const double habits = sum / static_cast<double>(kinds.size());
        add(Rule::calm, "the habits of the biome", {}, th.calm_habits - habits,
            "the mean of the logarithms of its habits " + num(habits) + " (at most " + num(th.calm_habits) + ")");
    }
    return out;
}

std::vector<RuleCheck> rule_failures(const Tint& t, const RuleThresholds& th) {
    std::vector<RuleCheck> out;
    for (RuleCheck& c : measure_rules(t, th))
        if (!c.passes()) out.push_back(std::move(c));
    return out;
}

RuleMargins rule_margins(const Tint& t, const RuleThresholds& th) {
    RuleMargins m;
    for (double& v : m.least) v = 1e9;
    for (const RuleCheck& c : measure_rules(t, th)) {
        double& v = m.least[static_cast<int>(c.rule)];
        v = std::min(v, c.margin);
    }
    return m;
}

}  // namespace spritegen::tiles
