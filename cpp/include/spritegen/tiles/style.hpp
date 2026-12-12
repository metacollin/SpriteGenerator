// Tile generator: styles.
//
// A seed lays a world out: where the stones lie, where the tufts stand. It
// also chooses a style: how the artist who drew the tile set saw that world.
// Two seeds of one biome then give two tile sets that could be the work of
// two artists for one game: the same grass, earth and stone, but in greens of
// another kind, with more or fewer small things, larger or smaller cobbles,
// borders that wander more or less, a wood that is thicker or thinner.
//
// A style is a blend of archetypes, which come in opposite pairs on three
// axes: how things grow (lush, dry), how the world is kept (tidy, wild) and
// the light (cool, warm). A seed takes most of one archetype and some of
// another from a different axis, so that what it blends hangs together, and
// moves every knob a little on its own. The style of seed 0 is the classic
// one: every knob at rest, the tiles as they were before there were styles.
//
// Everything a style says holds for a whole tile set: every tile of the set
// has it, so the tiles still fit together. What has a lattice (planks, bricks,
// shingles) keeps its period.
#pragma once

#include <cstdint>
#include <string>

#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// The archetypes, in opposite pairs: lush and dry, tidy and wild, cool and warm.
enum class Archetype : uint8_t { lush, dry, tidy, wild, cool, warm };
constexpr int kArchetypes = 6;
const char* archetype_name(Archetype a);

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
    // The seed whose style this is; 0: the classic style.
    uint64_t number = 0;
    // What it is a blend of: mostly `first` (0.7 to 1 of it), `share` (0.25
    // to 0.7) of `second`, and a little of `third` (up to 0.3), one from
    // each axis.
    Archetype first = Archetype::lush, second = Archetype::tidy, third = Archetype::cool;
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
    Recolour dye;     // the wool of the rugs
    Recolour bloom;   // flowers, the caps of toadstools, fruit
    // Every hue leans toward gold by so many degrees (toward blue, below 0).
    double mood = 0;

    // ---- character: 1 (0 for the offsets) is the classic look.
    // The tone masses of grass, earth and the floor of a forest: below 0
    // smaller and busier, above 0 larger and calmer (-1 to 1).
    double masses = 0;
    // How far apart the tones of those masses lie (sunlit grass and grass in
    // cool shade, dry earth and damp, leaves in the sun and in shade): times
    // as far as in the classic look.
    double tone_spread = 1;
    // How many there are of the small things that the grounds draw.
    double tufts = 1;    // of grass
    double flowers = 1;  // in the grass
    double pebbles = 1;  // on bare earth
    double grit = 1;     // grains of earth and sand
    double shells = 1;   // shells and stones on sand
    double twigs = 1;    // twigs, ferns and fallen leaves on the floor of a forest
    // Cobbles: their size (below 1 smaller and more of them, above 1 fewer
    // and larger; the tiles of each size have a few steps of it) and how
    // round they are (-1: rough, with wobbly joints; 1: worn round).
    double cobble_size = 1, cobble_round = 0;
    // How far winding borders wander: times Ground::wander.
    double wander = 1;
    // The detail layer: how many there are of each family of things.
    double trees = 1;          // trees, pines, dead trees and bushes
    double rocks = 1;          // boulders and stones
    double grasses = 1;        // tall grass and flowers
    double dry_grass = 1;
    double water_plants = 1;   // reeds and lily pads
    // The leaf clumps of the crowns of trees and bushes: times their size.
    double clump = 1;

    bool classic() const { return number == 0; }
};

// The style of seed `number`; that of 0 is the classic style.
Style make_style(uint64_t number);
// The classic style: every knob at rest.
const Style& classic_style();
// The style that a tint asks for (see Tint::style). Each is made once and
// kept; the reference stays good.
const Style& style_of(const Tint& t);
// The number of the style that a tint asks for: its own, or its seed's.
uint64_t style_number(const Tint& t);
// What a style is, in a few words: "classic", "lush, and somewhat cool".
std::string style_name(const Style& s);

}  // namespace spritegen::tiles
