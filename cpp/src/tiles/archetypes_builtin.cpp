// Tile generator: the built-in biomes, archetypes and axes, as data (see
// archetypes.hpp). This is the one source of them: the library reads the
// text below when it first needs a biome or an archetype, and `tilegen
// archetypes --print` writes it as it is.
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

const char* builtin_text() {
    return R"builtin(# The biomes, archetypes and axes that are built in, as data.
#
# `tilegen archetypes --print` writes this file as it is. A file of your own
# in the same form adds biomes and archetypes of your own (`tilegen ...
# --archetypes FILE`), and so do the same lines in a map (see the README:
# "Biomes and archetypes of your own"). `tilegen archetypes --print NAME`
# writes one record in its canonical form, ready to paste.
#
# A line that starts with # is a note to the reader; blank lines are skipped.
# A record starts with `define`; a biome and an archetype end with `end`,
# and an axis is one line. A name is small letters, digits, - and _ (a
# biome's may have single spaces). A record of your own may not take the
# name of one of these; two records of one name must be the same.
#
# A name that starts with `generated` is the generator's: generated-N is the
# biome, and the archetype, that seed N makes by abstract rules (see the
# README: "Biomes and archetypes from a seed, and the loose mode").
# `tilegen archetypes --print generated-N` writes them; a record of your own
# may start `like generated-N` and change what it likes.
#
# ---------------------------------------------------------------- biomes --
#
# define biome NAME ... end
#
# A biome is what the world is: which of the two worlds it is painted over,
# what becomes of the colour of every stuff, how much there is of each kind
# of thing, and its sky. Its lines, in any order but `like`:
#
#   like NAME       first, if at all: the biome starts as a copy of that one
#                   (its world, stuffs, habits and sky), and the lines after
#                   it replace what they name; a stuff line replaces all of
#                   that stuff, a plenty line that kind
#   note TEXT       a line about it
#   world W         temperate or pine coast: the two worlds whose colours
#                   were chosen one by one; a biome is one of them repainted,
#                   stone for stone and blade for blade
#   sky HIGH LOW    its sky in side view, high up and low down; a colour is
#                   #RRGGBB, or three numbers: OKLCh lightness (0 to 1),
#                   chroma (0 to 0.5) and hue (degrees). Left out: its world's
#   STUFF ...       what becomes of the colour of a stuff (below)
#   plenty KIND TIMES [WIDER]
#                   TIMES as much of a kind of thing as in its world (0: none,
#                   2: twice as much); things lie in drifts, and WIDER (a
#                   whole number, of 1024) widens them. The kinds: boulder,
#                   stone, tall grass, dry grass, flowers, lily pads, reeds,
#                   puddle, leaves, mushrooms, tree, pine, bare tree, bush,
#                   tuft, toadstools, vine, roots, hanging moss, creeper,
#                   stalactite, stalagmite. A kind left out is as in its world
#   snowfall on     snow lies on roofs, walls, objects and poles
#   lamps lit       windows, lamps and screens are lit, as at dusk
#
# The stuffs: grass, moss, water, white (foam, glints, white petals,
# shells), earth, sand, stone, wood, straw, brick, bloom (petals, the caps of
# toadstools), litter (fallen leaves), dye (wool, paint, glass), glow (lava,
# lights), gloom (the wall in the background, soot), leaf (trees, bushes,
# hedges), snow, ice, metal, rust (rust, copper, brass). A stuff without a
# line keeps the colours of its world, bit for bit.
#
# Every colour is a lightness L (0 to 1), a chroma C and a hue (OKLCh). A
# stuff has several colours (sunlit grass and grass in shade, the boards of a
# floor); its line says what becomes of all of them, with any of:
#
#   hue H           the middle of the stuff's hues turns to H (degrees); the
#                   others keep their distances from it: grass hue 300 is
#                   violet grass, lighter and yellower where the sun is
#   from F          where that middle lies; left out, where the stuff lies in
#                   the biome's world (the table below)
#   spread S        those distances, times S: below 1 closer, above 1 further
#                   apart, 0 all one hue, below 0 turned over
#   light times K plus D
#                   the lightness, times K, plus D (or minus D); either part
#                   may be left out
#   chroma times K plus D
#                   the chroma, times K, plus D (or minus D)
#   tint A toward H then so much chroma (A, such as 0.02) of hue H is mixed
#                   in: what is nearly grey takes that hue, what has a colour
#                   of its own leans toward it
#   contrast K      the steps of lightness between its tones, times K
#
# What a line leaves out stays as in its world. A factor (times, contrast)
# is above 0. Where the middle of each stuff lies, in degrees, in temperate
# and on the pine coast:
#
#   grass 136 153   moss 124 146    water 240 218   white 205 205
#   earth 55 42     sand 88 78      stone 255 62    wood 70 46
#   straw 82 78     brick 33 25     bloom 350 350   litter 60 59
#   dye 25 38       glow 52 58      gloom 285 265   leaf 148 162
#   snow 245 222    ice 226 208     metal 245 215   rust 48 40
#
# ------------------------------------------------------------ archetypes --
#
# define archetype NAME ... end
#
# An archetype is a lean of style: where it turns the knobs of a style, all
# the way. A style blends archetypes: a seed leans on every axis below, and
# a mix by hand (`style mix lush:0.6 tidy:0.4`) takes the weights it is
# given. Its lines: `like NAME` (first, if at all), `note TEXT`, and one line
# per knob it turns, KNOB VALUE: a factor for a knob that scales (marked *
# below, at rest at 1, above 0), an offset for the others (at rest at 0). A
# knob it does not name stays at rest. Whatever the blend, every knob stays
# within its range (in brackets).
#
# The colours, family by family (greens: grass, moss, leaves; soil: earth,
# sand, fallen leaves, straw; stone: stone and the wall in the background;
# water: water and ice; rust: rust, copper, brass; dye: wool, paint; bloom:
# flowers, toadstools), each after its biome:
#   greens.hue (-16 to 14 degrees)  greens.chroma* (0.8 to 1.2)
#   greens.light (-0.035 to 0.035)  greens.contrast* (0.88 to 1.12)
#   soil.hue (-12 to 12)  soil.chroma* (0.8 to 1.2)  soil.light (-0.035 to
#   0.035)  soil.contrast* (0.88 to 1.12)
#   stone.hue (-25 to 25)  stone.chroma* (0.6 to 1.6)  stone.light (-0.035 to
#   0.035)  stone.contrast* (0.88 to 1.12)  stone.tint (-0.016 to 0.016:
#   above 0 sandy, below 0 bluish)
#   wood.hue (-10 to 10)  wood.chroma* (0.8 to 1.2)  wood.light (-0.035 to
#   0.035)
#   water.hue (-16 to 16)  water.chroma* (0.8 to 1.2)  water.light (-0.035
#   to 0.035)
#   brick.hue (-10 to 12)  brick.chroma* (0.8 to 1.2)  brick.light (-0.035
#   to 0.035)
#   metal.hue (-20 to 20)  metal.chroma* (0.8 to 1.2)  rust.chroma* (0.8 to
#   1.2)  dye.hue (-40 to 40)  dye.chroma* (0.8 to 1.2)  bloom.hue (-40 to
#   40)  bloom.chroma* (0.8 to 1.2)
# For every family: mood (-6 to 6: every hue so many degrees toward gold,
#   below 0 toward blue), light (-0.06 to 0.06), chroma* (0.7 to 1.35),
#   contrast* (0.8 to 1.25)
# The values: shadow* (0.65 to 1.45: how dark shadows are), relief (-1 to
#   1: rims, bevels and contours a tone fainter or stronger)
# The character: masses (-1 to 1: the masses of tone of grass, earth and
#   the floor of a forest, smaller and busier or larger and calmer),
#   tone_spread* (0.7 to 1.4: how far apart their tones lie), blades (-1 to
#   1: short flecks or long blades), tufts* (0.45 to 2.2), flowers* (0.35
#   to 2.5), pebbles* (0.4 to 2.2), grit* (0.5 to 1.8), shells* (0.5 to
#   1.8), twigs* (0.5 to 1.8), cobble_size* (0.75 to 1.3), cobble_round (-1
#   to 1: rough with wobbly joints, or straight joints), wander* (0.55 to
#   1.45: how far winding borders wander)
# The detail layer: trees* (0.45 to 2.2), rocks*, grasses*, dry_grass*,
#   water_plants* (each 0.45 to 2.2), conifers* (0.4 to 2.5: pines against
#   broadleaved trees), bushes* (0.5 to 2), clump* (0.75 to 1.35: the leaf
#   clumps of crowns). A style may want more of some of the five families
#   and fewer of others, but not more of all of them together.
#
# ------------------------------------------------------------------ axes --
#
# define axis NAME FIRST SECOND
#
# An axis is a pair of opposite archetypes. The style of a seed leans on
# every axis here: much on one, clearly on a second, less on a third, a
# little on the other two, and moves every knob a little on its own.
#
# ------------------------------------------------------------------------

define biome temperate
note green lawns, brown earth, blue water
world temperate
sky #84B8E4 #BCDEF0
end

define biome pine coast
note blue-green grass, dark earth, teal water, warm stone
world pine coast
sky #686EA0 #ECBEA0
plenty pine 4 110
plenty tree 0.3
plenty bush 0.7
end

define biome autumn
note the grass turning gold and amber, leaves down, the moss as green as ever
world temperate
sky 0.78 0.055 240  0.92 0.045 85
grass hue 97 spread -3 light times 1.6 minus 0.391 chroma times 0.78
litter hue 38 chroma times 1.1
moss chroma times 0.92 tint 0.01 toward 100
leaf hue 60 spread -1.8 light plus 0.06 chroma times 1.1
water hue 244 light minus 0.05 chroma times 0.78
earth hue 50 light minus 0.015 chroma times 1.12
sand light minus 0.01 chroma times 0.9
metal tint 0.008 toward 70
rust chroma times 1.08
plenty leaves 4 450
plenty mushrooms 2.5
plenty toadstools 2
plenty flowers 0.35
plenty tall grass 0.8
plenty tree 0.85
plenty bare tree 2 80
end

define biome frost
note hoarfrost on the grass, snow for sand, dark water
world pine coast
sky 0.8 0.03 250  0.93 0.015 240
grass hue 185 spread -1.2 light times 2.6 minus 0.806 chroma times 0.25 contrast 0.7
moss light plus 0.04 chroma times 0.6
leaf hue 195 light times 1.5 minus 0.06 chroma times 0.3
water hue 238 light times 2 minus 0.66 chroma times 0.65
earth light plus 0.05 chroma times 0.5
sand hue 245 spread 0 light plus 0.085 chroma times 0.35 contrast 0.8
stone light plus 0.02 chroma times 0.7 tint 0.012 toward 250
wood chroma times 0.7 tint 0.008 toward 260
straw light plus 0.04 chroma times 0.6
brick light minus 0.01 chroma times 0.8
bloom chroma times 0.75
litter light minus 0.03 chroma times 0.6
gloom tint 0.01 toward 250
ice hue 232 light plus 0.015 chroma times 0.9
metal light plus 0.03 chroma times 0.8 tint 0.01 toward 240
rust light minus 0.02 chroma times 0.75
plenty flowers 0.15
plenty mushrooms 0
plenty toadstools 0
plenty lily pads 0
plenty leaves 0.5
plenty reeds 0.6
plenty tall grass 0.6
plenty tuft 0.7
plenty puddle 0
plenty vine 0.5
plenty creeper 0.5
plenty hanging moss 0.7
plenty tree 0.25
plenty bare tree 5 100
plenty pine 2.5 60
plenty bush 0.3
snowfall on
end

define biome savanna
note grass like straw, red earth, turquoise water
world temperate
sky 0.74 0.085 235  0.93 0.05 95
grass hue 97 spread 1.5 light times 2.24 minus 0.74 chroma times 0.66
moss hue 112 light plus 0.03 chroma times 0.8
leaf hue 118 spread 0.8 light plus 0.02 chroma times 0.75
water hue 195 light plus 0.04 chroma times 0.9
earth hue 43 light plus 0.04 chroma times 1.35
sand hue 74 light minus 0.02 chroma times 1.25
stone light plus 0.03 chroma times 0.8 tint 0.022 toward 70
wood light plus 0.04 chroma times 0.75
brick hue 45 light plus 0.08 chroma times 0.8
gloom tint 0.02 toward 40
metal light plus 0.02 chroma times 0.9 tint 0.012 toward 70
rust light plus 0.03 chroma times 1.15
plenty tall grass 0.5
plenty dry grass 2.2
plenty flowers 0.4
plenty mushrooms 0
plenty toadstools 0
plenty leaves 0.3
plenty boulder 1.6
plenty stone 1.6
plenty lily pads 0.5
plenty puddle 0
plenty tuft 0.7
plenty vine 0.5
plenty hanging moss 0.4
plenty tree 0.45
plenty bush 1.3
plenty bare tree 2.5
plenty pine 0
end

define biome swamp
note sour greens, peat, water the colour of tea
world pine coast
sky 0.62 0.03 170  0.8 0.045 120
grass hue 123 spread 1.4 light times 2.07 minus 0.72 chroma times 0.95
moss hue 118 light plus 0.06 chroma times 1.4
leaf hue 132 spread 1.2 light minus 0.03 chroma times 1.05
water hue 160 spread 0.8 light minus 0.09 chroma times 0.6
white light minus 0.05 tint 0.03 toward 125
earth light minus 0.1 chroma times 0.8
sand hue 82 light minus 0.19 chroma times 0.75
stone light minus 0.05 chroma times 0.5 tint 0.03 toward 140
wood light minus 0.07 chroma times 0.85
straw hue 88 light minus 0.06 chroma times 0.9
brick light minus 0.04 chroma times 0.8
litter light minus 0.04 chroma times 0.8
gloom tint 0.015 toward 150
snow light minus 0.035 tint 0.012 toward 125
ice hue 165 light minus 0.07 chroma times 0.7
metal light minus 0.05 tint 0.012 toward 140
rust light minus 0.04 chroma times 0.85
plenty reeds 1.3
plenty lily pads 2.5
plenty mushrooms 3 100
plenty toadstools 2.5
plenty puddle 5
plenty tall grass 1.15
plenty flowers 0.5
plenty vine 1.6
plenty hanging moss 1.6
plenty creeper 1.3
plenty tree 1.2
plenty bare tree 4 100
plenty pine 0.5
plenty bush 1.2
end

define biome ashlands
note ash on dead grass, black sand, basalt; what has colour is hot
world temperate
sky 0.36 0.03 30  0.7 0.1 60
grass hue 90 spread 2 light times 1.5 minus 0.43 chroma times 0.15 contrast 0.85
moss hue 110 light minus 0.04 chroma times 0.45
leaf hue 95 spread 0.5 light times 0.9 minus 0.02 chroma times 0.22
water hue 215 light minus 0.2 chroma times 0.32
white light minus 0.06 chroma times 0.6
earth light times 0.75 minus 0.08 chroma times 0.35
sand light minus 0.4 chroma times 0.2 contrast 1.1
stone light times 0.62 chroma times 0.6 tint 0.008 toward 280
wood light times 0.8 minus 0.16 chroma times 0.4
straw light minus 0.22 chroma times 0.45
brick light minus 0.1 chroma times 0.7
bloom hue 30 spread 0.3 chroma times 1.15
gloom light minus 0.03 chroma times 0.5
snow light minus 0.09 chroma times 0.5 tint 0.006 toward 60
ice light minus 0.12 chroma times 0.45
metal light times 0.8 minus 0.04 chroma times 0.6
rust light minus 0.08 chroma times 0.9
plenty tall grass 0.35
plenty flowers 0.5
plenty mushrooms 0.5
plenty toadstools 0.5
plenty leaves 0
plenty lily pads 0
plenty reeds 0.3
plenty boulder 2
plenty stone 2
plenty dry grass 1.5
plenty tuft 0.4
plenty vine 0.3
plenty creeper 0.3
plenty hanging moss 0.3
plenty roots 1.3
plenty tree 0
plenty bush 0.15
plenty bare tree 7 140
plenty pine 0
end

define biome twilight
note a blue dusk that does not end; the small things give light
world pine coast
sky 0.28 0.07 285  0.62 0.11 340
grass hue 210 spread 2.6 light times 2.07 minus 0.813 chroma times 0.68
moss hue 172 light plus 0.1 chroma times 1.35
leaf hue 208 spread 2 light times 0.95 minus 0.01 chroma times 1
water hue 285 spread 1.5 light times 1.3 minus 0.308 chroma times 1.05
white light minus 0.01 tint 0.04 toward 200
earth hue 340 light minus 0.1 chroma times 0.85
sand hue 300 spread 0 light minus 0.14 chroma times 0.6
stone light minus 0.1 chroma times 0.7 tint 0.03 toward 280
wood hue 10 light minus 0.1 chroma times 0.7
straw light minus 0.12 chroma times 0.45 tint 0.02 toward 290
brick hue 350 light minus 0.08 chroma times 0.8
bloom hue 330 light plus 0.04 chroma times 1.1
litter light minus 0.08 chroma times 0.6 tint 0.02 toward 300
gloom light minus 0.02 tint 0.02 toward 280
snow light minus 0.035 tint 0.022 toward 285
ice hue 262 light minus 0.07 chroma times 1.15
metal light minus 0.06 tint 0.022 toward 285
rust light minus 0.06 tint 0.015 toward 320
plenty mushrooms 4 70
plenty toadstools 3
plenty flowers 1.5
plenty lily pads 1.5
plenty vine 1.4
plenty tree 1
plenty pine 2 40
plenty bush 1
lamps lit
end

define biome lagoon
note coral sand, clear water over it, everything in flower
world temperate
sky 0.72 0.1 235  0.92 0.04 200
grass hue 134 light plus 0.03 chroma times 1.06
leaf hue 144 light plus 0.02 chroma times 1.12
water hue 205 spread 1.2 light plus 0.07
earth hue 48 light plus 0.03 chroma times 1.15
sand hue 90 light plus 0.06 chroma times 0.6
stone light plus 0.04 tint 0.008 toward 90
wood light plus 0.03
bloom chroma times 1.15
metal light plus 0.03 tint 0.008 toward 200
rust light plus 0.02
plenty flowers 2
plenty lily pads 1.5
plenty leaves 0.3
plenty mushrooms 0.5
plenty vine 1.5
plenty creeper 1.3
plenty tree 1.2
plenty bush 1.3
plenty pine 0
end

define archetype lush
note deep, rich greens and dark earth, more of what grows (tufts, flowers, trees), long blades, larger and calmer masses of tone, fewer stones
greens.hue 2
greens.chroma 1.18
greens.light -0.03
soil.chroma 1.06
soil.light -0.03
water.hue -8
wood.light -0.015
stone.light -0.015
masses 0.45
tone_spread 1.08
blades 1
tufts 1.5
flowers 2
pebbles 0.6
grit 0.8
shells 0.9
twigs 1.4
trees 1.45
rocks 0.65
grasses 1.5
dry_grass 0.6
water_plants 1.5
bushes 1.4
clump 1.08
end

define archetype dry
note greens toward yellow and pale, redder earth, sun-bleached wood and stone, more stones, short blades, fewer tufts and flowers
greens.hue -15
greens.chroma 0.78
greens.light 0.035
soil.hue -10
soil.chroma 1.18
soil.light 0.02
stone.light 0.03
stone.tint 0.006
wood.light 0.03
wood.chroma 0.88
water.light 0.02
water.chroma 0.88
brick.hue 6
brick.light 0.02
tone_spread 0.92
blades -1
tufts 0.55
flowers 0.4
pebbles 1.9
grit 1.4
shells 1.4
twigs 0.75
trees 0.65
rocks 2
grasses 0.6
dry_grass 1.8
water_plants 0.6
clump 0.95
end

define archetype tidy
note calm, few small things, short blades, borders that wander little, larger cobbles with straighter joints, clipped bushes, large clumps
contrast 0.95
greens.contrast 0.97
masses 0.6
tone_spread 0.72
blades -0.6
tufts 0.6
flowers 0.85
pebbles 0.6
grit 0.65
shells 0.75
twigs 0.6
cobble_size 1.2
cobble_round 1
wander 0.6
trees 0.85
rocks 0.6
grasses 0.75
dry_grass 0.7
water_plants 0.85
bushes 1.3
clump 1.2
end

define archetype wild
note busy, long blades, borders that wander much, more boulders and trees, small clumps, a little more contrast
contrast 1.04
masses -0.7
tone_spread 1.32
blades 0.8
tufts 1.7
flowers 1.2
pebbles 1.5
grit 1.4
shells 1.2
twigs 1.5
cobble_size 0.82
cobble_round -1
wander 1.45
trees 1.35
rocks 1.7
grasses 1.35
dry_grass 1.3
water_plants 1.3
clump 0.82
end

define archetype cool
note every hue turned toward blue, bluish stone, less chroma, more pines
mood -6
greens.hue 10
greens.chroma 0.92
soil.hue 7
soil.chroma 0.86
stone.tint -0.014
wood.hue 6
wood.chroma 0.85
water.hue 8
water.chroma 0.95
brick.hue 8
brick.chroma 0.88
metal.hue 14
metal.chroma 1.1
rust.chroma 0.88
chroma 0.92
light -0.015
conifers 1.8
end

define archetype warm
note every hue turned toward gold, sandy stone, redder wood, a little more chroma, fewer pines
mood 6
greens.hue -9
greens.chroma 1.06
soil.hue -7
soil.chroma 1.1
stone.tint 0.014
wood.hue -8
wood.chroma 1.12
water.hue -10
water.chroma 1.05
brick.hue -6
brick.chroma 1.08
metal.hue -14
rust.chroma 1.1
chroma 1.06
light 0.015
conifers 0.55
end

define archetype soft
note close tones, light and a little pale, light shadows, faint rims and bevels, calmer masses
contrast 0.8
light 0.03
chroma 0.94
shadow 0.65
relief -1
tone_spread 0.78
masses 0.3
end

define archetype bold
note tones far apart, deep shadows, strong rims, bevels and contours
contrast 1.25
light -0.02
shadow 1.45
relief 1
tone_spread 1.15
end

define archetype muted
note earthy, little chroma, greens toward olive
chroma 0.7
greens.hue -5
water.chroma 0.9
bloom.chroma 0.85
dye.chroma 0.85
mood 2
light -0.01
end

define archetype vivid
note much chroma
chroma 1.35
greens.hue 2
water.chroma 1.06
bloom.chroma 1.15
dye.chroma 1.12
light 0.01
end

define axis growth lush dry
define axis order tidy wild
define axis light cool warm
define axis values soft bold
define axis colour muted vivid
)builtin";
}

}  // namespace spritegen::tiles
