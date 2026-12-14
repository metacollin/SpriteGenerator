// Tile generator: the rules of legibility.
//
// A world may be strange (violet grass, teal earth, amber water) but it is
// never muddy: at 16 pixels the grounds that meet are told apart at a
// glance, the flowers and what is lit stand out, the crowns of trees stand
// off the lawn, and shade reads. These rules say so in numbers. They are
// measured on the inks that a tint gives (its biome in its style): the key
// colours of the grounds, of the things that stand on them and of the shade,
// never on the records that made them, so that they hold for a biome however
// it was made: built in, of one's own, generated from a seed (see
// generate_biome in archetypes.hpp) or loosened (see loose_biome).
//
//   grounds   Grounds that meet stay apart: in lightness, or in colour with
//             enough chroma on both sides. The pairs are those that meet on
//             the stacks and the sample maps (grass and earth, grass and
//             sand, sand and water, earth and cobbles ...). A ground is seen
//             by the middle tone of its main ramp; water by its body or by
//             its shallows, which lie along every bank.
//   accents   The flowers and the caps of toadstools are stronger than the
//             grass: the strongest of them has more chroma than the grass,
//             and each stands apart from it.
//   masses    The masses stay calm: grass, earth, sand, stone and water have
//             a chroma of at most so much.
//   ramps     The key ramps run dark to light, in steps that show at 16
//             pixels, never black and never white at their ends.
//   crowns    The crowns of trees and bushes stand off the lawn: their
//             shaded clumps are apart from it, in lightness or in colour.
//   shade     Shadows read as darker than every ground they fall on.
//   light     One light: the drawing gives it, and nothing undoes it: no
//             ramp of any material is lighter in its shadow tone than in its
//             light.
//   calm      Calm dominates: a style asks for no more things of the detail
//             layer than the classic style, all families together, and a
//             biome's habits are no busier than the busiest hand-made one.
//
// The thresholds (rule_thresholds) were calibrated on the hand-made biomes:
// the nine built-in ones and the three of the sample (amethyst, ember, cyan
// heath) pass every rule, with a margin, in the classic style and in the
// styles of the seeds 1 to 10.
#pragma once

#include <string>
#include <vector>

#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

enum class Rule : int { grounds, accents, masses, ramps, crowns, shade, light, calm };
constexpr int kRules = 8;
// "grounds apart", "accents stronger", "masses calm", "ramps dark to light",
// "crowns off the lawn", "shade darker", "one light", "calm dominates"
const char* rule_name(Rule r);

struct RuleThresholds {
    // grounds that meet: apart in lightness by at least `apart_light` (OKLab
    // L), or in colour (the distance of a and b) by at least `apart_colour`
    // with a chroma of at least `apart_chroma` on both sides
    double apart_light, apart_colour, apart_chroma;
    // accents: the strongest has at least `accent_chroma` times the chroma of
    // the grass, and every one lies at least `accent_apart` from the grass
    // (OKLab distance)
    double accent_chroma, accent_apart;
    // masses: a chroma of at most `mass_chroma`
    double mass_chroma;
    // ramps: every step at least `ramp_step` lighter than the one before,
    // from the darkest tone to the lightest at least `ramp_span`, the darkest
    // at least `ramp_black` light, the lightest at most `ramp_white`
    double ramp_step, ramp_span, ramp_black, ramp_white;
    // crowns: their shade apart from the lawn by at least `crown_light` in
    // lightness, or `crown_colour` in colour (with `apart_chroma` on both sides)
    double crown_light, crown_colour;
    // shade: the shadow of a thing, as it falls (its two steps of alpha),
    // makes the middle tone of every ground at least `shade_core` darker
    // under it, and `shade_fringe` darker at its fringe
    double shade_core, shade_fringe;
    // calm: the mean of the logarithms (base 2) of the five families of
    // things that a style asks for (trees, rocks, grasses, dry grass, water
    // plants) is at most `calm_style`; the mean over every kind of thing of
    // the logarithm of a biome's habit (none counting as a quarter) at most
    // `calm_habits`
    double calm_style, calm_habits;
};
const RuleThresholds& rule_thresholds();

// One measure of a rule.
struct RuleCheck {
    Rule rule = Rule::grounds;
    // what is measured, in words: "grass and earth", "the strongest accent
    // against the grass", "the ramp of the sand"
    std::string what;
    // the stuffs it is about (see stuff_name in archetypes.hpp), as numbers;
    // what a rule measures of a style or of the habits has none
    std::vector<int> stuffs;
    // the lightness (OKLab L) of what it measures of each of those stuffs
    // (grounds: their key colours; the crowns: their shade, then the lawn; a
    // shadow: the ground), so that a repair knows which way to move them
    std::vector<double> lights;
    // How far it is from failing, in the units it is measured in (OKLab
    // lightness, distance or chroma; a factor of chroma; a logarithm): 0 or
    // more passes, below 0 fails. For a measure that passes either of two
    // ways (in lightness or in colour), the larger of the two.
    double margin = 0;
    // what was measured, with the numbers: "lightness 0.031 apart (0.06
    // wanted), colour 0.020 (0.07), chroma 0.010 (0.03)"
    std::string numbers;
    bool passes() const { return margin >= 0; }
    // "grounds apart: grass and earth: lightness 0.031 apart ..."
    std::string text() const;
};

// Every measure of every rule, for a tint (its biome, its seed's small shift
// of hue, and its style), in the order of the rules.
std::vector<RuleCheck> measure_rules(const Tint& t, const RuleThresholds& th = rule_thresholds());
// The measures that fail; none if the tint is legible.
std::vector<RuleCheck> rule_failures(const Tint& t, const RuleThresholds& th = rule_thresholds());
inline bool legible(const Tint& t) { return rule_failures(t).empty(); }
// The least margin of each rule over the measures of a tint.
struct RuleMargins {
    double least[kRules];
};
RuleMargins rule_margins(const Tint& t, const RuleThresholds& th = rule_thresholds());

}  // namespace spritegen::tiles
