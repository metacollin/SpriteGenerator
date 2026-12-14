// Tile generator: styles.
//
// A seed lays a world out: where the stones lie, where the tufts stand. It
// also chooses a style: how the artist who drew the tile set saw that world.
// Two seeds of one biome then give two tile sets that could be the work of
// two artists for one game: the same grass, earth and stone, but in greens of
// another kind, muted or vivid, soft or bold, with more or fewer small things,
// longer or shorter blades, larger or smaller cobbles, borders that wander
// more or less, a wood of other trees.
//
// A style is a blend of archetypes, which come in opposite pairs on five
// axes: how things grow (lush, dry), how the world is kept (tidy, wild), the
// light (cool, warm), the values (soft: close tones, light shadows, faint
// rims; bold: far apart tones, deep shadows, strong rims) and the colour
// (muted and earthy, vivid). A seed leans on every axis: much on one, clearly
// on a second, less on a third and a little on the other two, so that every
// style is a look of its own; then it moves every knob a little on its own.
// The style of seed 0 is the classic one: every knob at rest, the tiles as
// they were before there were styles. The archetypes and the axes are
// records (see archetypes.hpp): those of a seed are the built-in ones, and a
// style can also be mixed by hand, from archetypes of one's own too.
//
// Everything a style says holds for a whole tile set: every tile of the set
// has it, so the tiles still fit together. What has a lattice (planks, bricks,
// shingles) keeps its period. Shadows stay in two steps and every tone in
// bands; a biome stays itself (snow white, frost pale, autumn gold, the
// ashlands dark, lava aglow), and most of a map stays calm.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// The built-in archetypes, in opposite pairs, one pair to a built-in axis:
// 0 lush, 1 dry, 2 tidy, 3 wild, 4 cool, 5 warm, 6 soft, 7 bold, 8 muted,
// 9 vivid (see builtin_records() in archetypes.hpp).
constexpr int kArchetypes = 10;
constexpr int kAxes = 5;  // growth, order, light, values, colour
const char* archetype_name(int archetype);  // of a built-in archetype

// What a style does to the colours of a family of stuffs, after the biome
// has done its part (see palettes.cpp).
struct Recolour {
    double hue = 0;       // degrees
    double chroma = 1;    // times
    double light = 0;     // added to the lightness (OKLab, 0 to 1)
    double contrast = 1;  // of the ramp: scales its steps of lightness
    // Then so much chroma of this hue is mixed in: what is nearly grey takes
    // the hue (bluish or sandy stone), what has a colour of its own leans
    // toward it.
    double tint = 0, tint_hue = 0;
    bool neutral() const { return hue == 0 && chroma == 1 && light == 0 && contrast == 1 && tint == 0; }
};

struct Style {
    // The seed whose style this is; 0: the classic style, or one made
    // otherwise.
    uint64_t number = 0;
    // How a style that is not a seed's was made, in a few words that read
    // back: "mix lush:0.6 tidy:0.4" (see archetypes.hpp). Empty for the
    // style of a seed, and for the classic style.
    std::string made;
    // How far it leans on each axis (growth, order, light, values, colour):
    // -1 all the way to the first archetype of the pair (lush, tidy, cool,
    // soft, muted), 1 to the second (dry, wild, warm, bold, vivid).
    std::array<double, kAxes> lean{};
    // The three archetypes it leans on most: `first` (0.75 to 1 of it),
    // `second` (`share`: 0.45 to 0.8) and `third` (`third_share`: 0.25 to
    // 0.5), one from each of three axes. On the other two it leans 0.25 at
    // most (built-in archetypes: see archetype_name). For a style made
    // otherwise only `lean` says something: how far it leans on each axis.
    int first = 0, second = 2, third = 4;
    double share = 0, third_share = 0;

    // ---- colours, by families of stuffs. The white of foam and petals,
    // snow and the glow of lava keep their colours.
    Recolour greens;  // grass, moss, leaves
    Recolour soil;    // earth, sand, fallen leaves, straw
    Recolour stone;   // stone, and the gloom of a wall in the background
    Recolour wood;
    Recolour water;   // water and ice
    Recolour brick;
    Recolour metal;
    Recolour rust;    // rust, copper, brass
    Recolour dye;     // the wool of the rugs, paint
    Recolour bloom;   // flowers, the caps of toadstools, fruit
    // Every hue leans toward gold by so many degrees (toward blue, below 0).
    double mood = 0;

    // ---- values: 1 (0 for the steps) is the classic look.
    // How dark the shadows of things and buildings are: times as dark.
    double shadow = 1;
    // Tone steps added to rims, bevels and contours (the rims of grounds,
    // the bevels of cobbles and boards, the outlines of crowns, hedges and
    // boulders): -1 fainter, 1 stronger; in between, as near as it is.
    double relief = 0;

    // ---- character: 1 (0 for the offsets) is the classic look.
    // The tone masses of grass, earth and the floor of a forest: below 0
    // smaller and busier, above 0 larger and calmer (-1 to 1).
    double masses = 0;
    // How far apart the tones of those masses lie (sunlit grass and grass in
    // cool shade, dry earth and damp, leaves in the sun and in shade): times
    // as far as in the classic look.
    double tone_spread = 1;
    // The blades of the tufts of grass: -1 short flecks, 1 long blades.
    double blades = 0;
    // How many there are of the small things that the grounds draw.
    double tufts = 1;    // of grass
    double flowers = 1;  // in the grass
    double pebbles = 1;  // on bare earth
    double grit = 1;     // grains of earth and sand
    double shells = 1;   // shells and stones on sand
    double twigs = 1;    // twigs, ferns and fallen leaves on the floor of a forest
    // Cobbles: their size (below 1 smaller and more of them, above 1 fewer
    // and larger; the tiles of each size have a few steps of it) and how
    // round they are (-1: rough, with wobbly joints; 1: with straight joints).
    double cobble_size = 1, cobble_round = 0;
    // How far winding borders wander: times Ground::wander.
    double wander = 1;
    // The detail layer: how many there are of each family of things.
    double trees = 1;          // trees, pines, dead trees and bushes
    double rocks = 1;          // boulders and stones
    double grasses = 1;        // tall grass and flowers
    double dry_grass = 1;
    double water_plants = 1;   // reeds and lily pads
    // The mix of the trees, where the biome has them: pines (and bushes)
    // against broadleaved trees, as many in all.
    double conifers = 1, bushes = 1;
    // The leaf clumps of the crowns of trees and bushes: times their size.
    double clump = 1;

    bool classic() const { return number == 0 && made.empty(); }
};

// ----------------------------------------------------------------- knobs --
//
// A style is made of knobs: the colours of each family of stuffs, the
// values, the character. An archetype says where it turns them (see
// archetypes.hpp). A knob that scales (chroma, densities, sizes) is at rest
// at 1 and blended as a logarithm, so that twice and half as many cancel
// out; the others are at rest at 0 and blended as they are.
constexpr int kKnobs = 55;
struct KnobInfo {
    const char* name;  // "greens.hue", "stone.tint", "mood", "tufts", "cobble_size" ...
    bool times;        // scales, or adds
    double lo, hi;     // its range
    double jitter;     // how far a seed moves it on its own: so much either way (for one that scales: of its logarithm to base 2)
    // Its wide limits: how far its range widens at freedom 1 (see
    // loose_style). Chosen so that the rules of legibility can still hold:
    // the chroma of the masses and of the flowers widens little, the knobs
    // of character much.
    double wide_lo, wide_hi;
};
const std::array<KnobInfo, kKnobs>& knob_info();
int find_knob(std::string_view name);  // -1 if there is none of that name
using Knobs = std::array<double, kKnobs>;
// Every knob at rest.
Knobs rest_knobs();
// The range of a knob at a freedom (0 to 1): its own range at 0, widened
// toward its wide limits (in logarithms for a knob that scales), reaching
// them at 1.
void knob_range(int knob, double freedom, double& lo, double& hi);
// The style that knobs say (each within its range: see knob_info()). The
// things of the detail layer are kept calm: a style may want more of some
// families and fewer of others, but not more of all of them together (the
// mean of their logarithms is kept at most at that of 0.88; no family goes
// below its range). The colours of a family are its own knobs with those
// for every family, within the ranges of all families together. At a
// freedom above 0 the ranges are those of knob_range, and the ranges of all
// families together widen alike.
Style style_from_knobs(const Knobs& k, double freedom = 0);

// The style of seed `number`; that of 0 is the classic style.
Style make_style(uint64_t number);
// The style of seed `number` at a freedom above 0 and at most 1: its blend of
// archetypes as make_style has it, plus the seed's generated archetype
// (generated_archetype in archetypes.hpp) at weight `freedom`; the seed's own
// moves grow to three times as far at freedom 1, and every knob keeps within
// its range at that freedom (knob_range). Made says so in words that read
// back: "style 7 freedom 0.5". At freedom 0 it is make_style(number); for
// the classic style (number 0) it is the classic style.
Style loose_style(uint64_t number, double freedom);
// "style 7 freedom 0.5"; and read back: false if the text is not that.
std::string loose_words(uint64_t number, double freedom);
bool read_loose_words(std::string_view text, uint64_t& number, double& freedom);
// The knobs of the style of seed `number` (above 0) at a freedom from 0 to 1,
// each within its range at that freedom (see knob_range), before
// style_from_knobs keeps the things calm: what make_style and loose_style
// make their styles of.
Knobs style_knobs(uint64_t number, double freedom = 0);
// The classic style: every knob at rest.
const Style& classic_style();
// The style that a tint asks for (see Tint::style). Each is made once and
// kept; the reference stays good. A number below -1 that names no
// registered style is the classic style.
const Style& style_of(const Tint& t);
// The number of the seed whose style a tint asks for: its own, or its
// seed's; 0 for the classic style and for a registered one.
uint64_t style_number(const Tint& t);
// The number for Tint::style of a style made otherwise than from a seed (a
// mix: see archetypes.hpp): -2, -3 and on, in the order they come. The same
// style (every knob, and how it was made) always gets the same number;
// registering is safe from any thread, and a style once registered stays.
int64_t register_style(const Style& s);
// What a style is, in a few words: "classic", "lush and bold", "muted,
// somewhat cool"; a style made otherwise says how: "mix lush:0.6 tidy:0.4".
std::string style_name(const Style& s);
// A tone step of a rim, a bevel or a contour (+1 a tone lighter, -2 two
// darker...) as a style draws it: a step further from 0 with a strong
// relief, a step nearer with a faint one. 0 stays 0.
int restep(int steps, const Style& s);

}  // namespace spritegen::tiles
