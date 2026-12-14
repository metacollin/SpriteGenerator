// Tile generator checks for the rules of legibility (see legibility.hpp):
//  * archetypes_rules: the nine built-in biomes and the three of the sample
//    (amethyst, ember, cyan heath) pass every rule, in the classic style and
//    in the styles of the seeds 1 to 10; every rule is measured, and every
//    measure says what it is about; each rule catches what it is for, on a
//    record made to break it (grass and earth of one colour, flowers duller
//    than the grass, a ramp turned over, a shadow lighter than its ground,
//    garish grass, crowns that melt into the lawn, a biome full of things),
//    and its failure names the rule and the stuffs.
#include <algorithm>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/legibility.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

Records read_ok(const std::string& text) {
    Records r;
    std::string why;
    CHECK(read_records(text, r, why), "records do not read: %s", why.c_str());
    return r;
}

// The failures of a record of one biome, in the classic style.
std::vector<RuleCheck> failures_of(const std::string& text) {
    const Records r = read_ok(text);
    if (r.biomes.size() != 1) return {};
    return rule_failures(Tint{register_biome(r.biomes[0]), 1, 0});
}

// Is there a failure of the rule about all of these stuffs?
bool caught(const std::vector<RuleCheck>& fails, Rule rule, std::initializer_list<const char*> stuffs) {
    for (const RuleCheck& c : fails) {
        if (c.rule != rule) continue;
        bool all = true;
        for (const char* s : stuffs) all = all && std::find(c.stuffs.begin(), c.stuffs.end(), find_stuff(s)) != c.stuffs.end();
        if (all) return true;
    }
    return false;
}

std::string list(const std::vector<RuleCheck>& fails) {
    std::string s;
    for (const RuleCheck& c : fails) s += "\n    " + c.text();
    return s.empty() ? " none" : s;
}

}  // namespace

TEST_SUITE(archetypes_rules) {
    // ---- the hand-made biomes pass every rule, in the classic style and in the styles of ten seeds
    {
        std::vector<std::pair<std::string, int>> biomes;
        for (std::size_t b = 0; b < builtin_biomes().size(); ++b) biomes.push_back({builtin_biomes()[b].name, static_cast<int>(b)});
        const Records sample = read_ok(sample_text());
        for (const char* name : {"amethyst", "ember", "cyan heath"}) {
            const BiomeRecord* r = sample.biome(name);
            CHECK(r, "the sample has no biome %s", name);
            if (r) biomes.push_back({name, register_biome(*r)});
        }
        CHECK(biomes.size() == 12, "%zu hand-made biomes", biomes.size());
        double least[kRules];
        for (double& v : least) v = 1e9;
        int measures = 0;
        for (const auto& [name, number] : biomes)
            for (int64_t style = 0; style <= 10; ++style) {
                const std::vector<RuleCheck> all = measure_rules(Tint{number, 1, style});
                measures += static_cast<int>(all.size());
                bool rules[kRules] = {};
                for (const RuleCheck& c : all) {
                    rules[static_cast<int>(c.rule)] = true;
                    least[static_cast<int>(c.rule)] = std::min(least[static_cast<int>(c.rule)], c.margin);
                    CHECK(!c.what.empty() && !c.numbers.empty(), "%s in style %lld: a measure of %s says nothing", name.c_str(), static_cast<long long>(style), rule_name(c.rule));
                    CHECK(c.passes(), "%s in style %lld fails: %s", name.c_str(), static_cast<long long>(style), c.text().c_str());
                }
                for (int r = 0; r < kRules; ++r) CHECK(rules[r], "%s in style %lld: the rule %s measures nothing", name.c_str(), static_cast<long long>(style), rule_name(static_cast<Rule>(r)));
            }
        // with a margin, every rule (one light needs none: it only checks that nothing undoes the drawing)
        for (int r = 0; r < kRules; ++r) CHECK(least[r] > 0.002, "the rule %s holds for the hand-made biomes with a margin of %.4f only", rule_name(static_cast<Rule>(r)), least[r]);
        CHECK(measures > 12 * 11 * 70, "%d measures", measures);
    }

    // ---- each rule catches what it is for: records made to break it, and the failure names the rule and the stuffs
    {
        // grass and earth of one colour: the earth of temperate is L 0.56, C 0.075, hue 55; so is this grass
        const std::vector<RuleCheck> mud = failures_of("define biome mud\nworld temperate\ngrass hue 55 spread 0 light minus 0.1 chroma times 0.5\nend\n");
        CHECK(caught(mud, Rule::grounds, {"grass", "earth"}), "grass and earth of one colour are not caught:%s", list(mud).c_str());
        // flowers duller than the grass: grey flowers
        const std::vector<RuleCheck> dull = failures_of("define biome dull\nworld temperate\nbloom chroma times 0.2\nend\n");
        CHECK(caught(dull, Rule::accents, {"bloom", "grass"}), "flowers duller than the grass are not caught:%s", list(dull).c_str());
        // ... or flowers of the colour of the grass
        const std::vector<RuleCheck> hidden = failures_of("define biome hidden\nworld temperate\nbloom hue 141 spread 0 light minus 0.04\nend\n");
        CHECK(caught(hidden, Rule::accents, {"bloom", "grass"}), "flowers of the colour of the grass are not caught:%s", list(hidden).c_str());
        // a shadow lighter than its ground: grass nearly black
        const std::vector<RuleCheck> dark = failures_of("define biome soot\nworld temperate\ngrass light times 0.2\nend\n");
        CHECK(caught(dark, Rule::shade, {"grass"}), "a shadow lighter than its ground is not caught:%s", list(dark).c_str());
        // garish masses: grass of a chroma that no hand-made biome has
        const std::vector<RuleCheck> garish = failures_of("define biome garish\nworld temperate\ngrass chroma times 1.8\nend\n");
        CHECK(caught(garish, Rule::masses, {"grass"}), "garish grass is not caught:%s", list(garish).c_str());
        // crowns that melt into the lawn: the leaves of the lawn's colour, a little lighter
        const std::vector<RuleCheck> melt = failures_of("define biome melt\nworld temperate\nleaf hue 141 spread 0 light plus 0.21 chroma times 1.15\nend\n");
        CHECK(caught(melt, Rule::crowns, {"leaf", "grass"}), "crowns that melt into the lawn are not caught:%s", list(melt).c_str());
        // a ramp flattened: the steps of the sand do not show
        const std::vector<RuleCheck> flat = failures_of("define biome flat\nworld temperate\nsand contrast 0.1\nend\n");
        CHECK(caught(flat, Rule::ramps, {"sand"}), "a flat ramp is not caught:%s", list(flat).c_str());
        // a biome full of things
        const std::vector<RuleCheck> busy = failures_of(
            "define biome busy\nworld temperate\nplenty boulder 4\nplenty stone 4\nplenty tall grass 4\nplenty dry grass 4\nplenty flowers 4\nplenty reeds 4\nplenty puddle 4\n"
            "plenty mushrooms 4\nplenty tree 4\nplenty bush 4\nplenty tuft 4\nplenty toadstools 4\nplenty vine 4\nplenty roots 4\nend\n");
        bool calm = false;
        for (const RuleCheck& c : busy) calm = calm || (c.rule == Rule::calm && c.what == "the habits of the biome");
        CHECK(calm, "a biome full of things is not caught:%s", list(busy).c_str());
        // a ramp turned over (no text says so, a factor of contrast is above 0: a record made by hand)
        BiomeRecord over = read_ok("define biome over\nworld temperate\nend\n").biomes.at(0);
        over.shift[static_cast<std::size_t>(find_stuff("grass"))].contrast = -1;
        const std::vector<RuleCheck> turned = rule_failures(Tint{register_biome(over), 1, 0});
        CHECK(caught(turned, Rule::ramps, {"grass"}), "a ramp turned over is not caught by the rule of ramps:%s", list(turned).c_str());
        bool light = false;
        for (const RuleCheck& c : turned) light = light || (c.rule == Rule::light && c.what == "the ramps of the grass");
        CHECK(light, "a ramp turned over is not caught by the rule of one light:%s", list(turned).c_str());
        // and what each of these breaks, it breaks alone: the rest of temperate still passes
        for (const RuleCheck& c : mud) CHECK(c.rule == Rule::grounds, "grass and earth of one colour break %s too", c.text().c_str());
        for (const RuleCheck& c : dark) CHECK(c.rule == Rule::shade || c.rule == Rule::grounds || c.rule == Rule::ramps || c.rule == Rule::crowns, "dark grass breaks %s too", c.text().c_str());
    }

    // ---- the thresholds are where the README says
    {
        const RuleThresholds& th = rule_thresholds();
        CHECK(th.apart_light > 0 && th.apart_colour > 0 && th.accent_chroma > 0.5 && th.mass_chroma < 0.3 && th.ramp_white < 1 && th.shade_core > th.shade_fringe,
              "the thresholds are out of order");
    }
}
