// Tile generator: the sample records of docs/tiles/archetypes_sample.txt
// (see archetypes.hpp), which `tilegen gallery` writes there.
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

const char* sample_text() {
    return R"sample(# Biomes and an archetype of one's own: a sample of the records that
# `tilegen ... --archetypes FILE` reads, and a map may hold (see the README,
# "Biomes and archetypes of your own", and `tilegen archetypes --print` for
# every line a record may have). `tilegen archetypes --archetypes
# docs/tiles/archetypes_sample.txt --out DIR` draws each biome on the coast,
# the village and the town at 32 and 16 pixels; the gallery shows them in
# custom.png.
#
# Three biomes that have no equal on earth, each kept legible at 16 pixels:
# the grounds that meet stay apart in lightness or in hue (grass and earth,
# sand and water), the flowers are brighter and stronger in colour than the
# grass, and the crowns of trees stand off the lawn. Then autumn, later: a
# built-in biome with two lines changed. Then an archetype of one's own, to
# mix with the others: `--style "mix storybook:1 tidy:0.6"`.

define biome amethyst
note violet grass, teal earth, amber water, gold flowers, blue crowns
world temperate
sky 0.55 0.09 300  0.86 0.07 75
grass hue 300 light minus 0.02
moss hue 285 chroma times 0.9
leaf hue 268 light minus 0.06 chroma times 0.9
bloom hue 75 spread 0.4 light plus 0.06 chroma times 1.25
water hue 72 light plus 0.06 chroma times 1.1
earth hue 195 light minus 0.04 chroma times 1.1
sand hue 330 spread 0.5 light plus 0.02 chroma times 0.7
stone tint 0.01 toward 290
litter hue 20 chroma times 1.1
plenty flowers 1.5
end

define biome ember
note red grass, slate earth, mint water, golden crowns, lime flowers
world pine coast
sky 0.42 0.06 250  0.8 0.09 50
grass hue 20 spread 1.2 light minus 0.03 chroma times 1.35
moss hue 12 chroma times 1.2
leaf hue 80 light plus 0.12 chroma times 1.1
bloom hue 100 spread 0.2 light plus 0.06 chroma times 1.2
water hue 165 light plus 0.12 chroma times 0.9
earth hue 255 light minus 0.06 chroma times 0.7
sand hue 85 light plus 0.04 chroma times 1.1
end

define biome cyan heath
note cyan grass, rose earth, gold water, plum crowns, snowy roofs
world pine coast
sky 0.62 0.08 200  0.9 0.05 340
grass hue 190 chroma times 1.1
moss hue 175
leaf hue 330 light minus 0.04 chroma times 1.1
bloom hue 95 spread 0.3 light plus 0.08
water hue 95 light plus 0.06 chroma times 1.2
earth hue 355 light plus 0.06 chroma times 1.4
sand hue 160 spread 0.5 light plus 0.04 chroma times 0.6
snowfall on
end

define biome late autumn
like autumn
note autumn at its end: crimson leaves, more trees bare
leaf hue 20 spread -1.8 light minus 0.02 chroma times 1.2
plenty bare tree 5 120
end

define archetype storybook
note warm light, flowers everywhere, round cobbles, big soft crowns, calm grass, soft rims
mood 4
bloom.chroma 1.2
flowers 2.5
tufts 0.8
masses 0.7
relief -0.5
shadow 0.8
cobble_round 1
cobble_size 1.25
clump 1.3
bushes 1.6
trees 1.2
rocks 0.6
pebbles 0.5
end
)sample";
}

}  // namespace spritegen::tiles
