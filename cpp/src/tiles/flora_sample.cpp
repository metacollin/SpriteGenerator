// Tile generator: plants as records (see flora.hpp): a sample of species of
// one's own and a biome that grows them (docs/tiles/flora_sample.txt).
#include "spritegen/tiles/flora.hpp"

namespace spritegen::tiles {

const char* flora_sample_text() {
    return R"FLORA(# Plants of one's own, and a biome that grows them.
#
# A file like this one is given to tilegen with --archetypes FILE; the same
# records may stand in a map (see tilegen flora, and "Plants as records" in
# the README). The lines of a plant are explained in the note that stands
# before the built-in species: tilegen flora --print.
#
#   tilegen flora --archetypes docs/tiles/flora_sample.txt --biome strange
#   tilegen woods --archetypes docs/tiles/flora_sample.txt --biome strange

# A plant in bloom: like the built-in fork tree, with pink masses.
define plant coral
like fork tree
note a fork of four levels in bloom
height 0.5 0.7
arms fork 4 long 0.36 angle 24 shrink 0.76
bears mass at tips wide 0.26 tall 0.22 of pink
end

# Written from nothing: a club of a stem with a square crown on a wheel of
# square arms.
define plant lantern
note a club of a stem; square arms carry a square crown, flat above
habit tree
height 0.9 1.2
stem girth 0.12 taper 0.1 swell 0.95 0.7
arms top 4 long 0.3 square up 0.25
bears mass at top wide 0.8 tall 0.6 deep 0.6 shape 6 flat above 0.7 of leaf
fruit 5 on 4 of yellow
bark plain of pale bark
on grass forest
thick forest
plenty 100
end

# A shrub: three stems, a diamond of leaves on each.
define plant diamond bush
note three short stems, a diamond of leaves on each
habit shrub
height 0.3 0.42
stems 3 spread 0.22
stem girth 0.05 taper 0
bears mass at top wide 0.34 tall 0.4 deep 0.3 shape 1 of leaf
bark plain of bark
on grass forest
thick forest
plenty 140
end

# The biome: the colours of the temperate world, and a flora of its own. It
# grows the three above, many of the built-in ones (trees of every build, and
# plants that are no trees: a giant fungus, organ tubes, crystals, a pad chain,
# a stump that glows inside, a drifter that floats), and three species from
# seeds (generated-N is the plant that the seed N makes: tilegen flora
# --print generated-N writes its record). The number after a name is its
# share: how much of it grows, against what its record says. Where a wood is
# full, each species has its share of it, whatever its place in the list.
define biome strange
like temperate
note a wood of plants that are no known trees
grows coral 0.5
grows lantern 0.35
grows diamond bush 0.5
grows parasol 0.3
grows weeper 0.3
grows cloud tree 0.3
grows spire 0.3
grows giant fungus 0.6
grows cap stack 0.5
grows shelf tower 0.5
grows lantern stalk 0.5
grows organ tubes 0.7
grows crystal cluster 0.6
grows bead column 0.5
grows ribbed column 0.5
grows pad chain 0.7
grows glow stump 0.6
grows seed orb 0.5
grows stilt crown 0.4
grows drifter 0.5
grows cap patch 0.7
grows generated-8 0.3
grows generated-15 0.4
grows generated-21 0.4
end
)FLORA";
}

}  // namespace spritegen::tiles
