// Tile generator: plants as records (see flora.hpp): the built-in species,
// as the text that the reader reads.
#include "spritegen/tiles/flora.hpp"

namespace spritegen::tiles {

const char* flora_text() {
    return R"FLORA(# The built-in plants of the tile generator.
#
# A plant is a skeleton that bears parts. The lines of a record say how the
# skeleton is grown and what it bears; an individual is grown from the record
# and a seed. All sizes are in tiles (a tile is a metre across), so a record
# means the same on tiles of 16, 24 and 32 pixels. A record is
#
#   define plant NAME      small letters, digits, - and _, single spaces
#   ...                    its lines, in any order, each at most once (but
#                          `bears`, up to three times)
#   end
#
# What a record does not say is as in the defaults below. The lines:
#
#   note TEXT
#       what it is, in a sentence. Shown in lists; it changes nothing.
#
#   like NAME
#       first in the record: it starts as a copy of that plant, and the lines
#       after it change the copy.
#
#   habit tree | shrub
#       whether it stands among the trees (nothing small is put behind it,
#       and in the side view it wants the open sky) or among the bushes. A
#       style that wants more bushes has more of the shrubs.     [tree]
#
#   height LO [HI]
#       how tall a stem is, from foot to top. The eight individuals of a set
#       spread over the range: two small ones, four in the middle, two large.
#       Every other size of the record is that of an individual in the middle
#       of the range, and goes with the height: a small one is small all
#       over.                                                    [1.2]
#
#   stems N [M] [spread S]
#       stems from one foot, N to M of them, nine at most. They lean apart
#       as a fan: their tops stand up to S from the middle (0: they stand in
#       each other). The first is the tallest; the others are clearly
#       shorter, each by another measure. Arches from one foot run each in
#       its own direction around it.                             [1]
#
#   stem girth G [taper T] [swell AT BY] [joints N]
#       the stem: its width at the foot, from a thread to a trunk as thick as
#       the plant; how much of it it has lost at its top (0.3: it is 0.7 as
#       thick there); a swelling AT that share of its height, where it is
#       1 + BY times as thick (low: a bottle; near 1: a club); joints, rings
#       across the stem at N even steps.             [girth 0.14 taper 0.3]
#
#   course straight | lean BY | bow BY | wavy BY [bends N]
#          | zigzag BY [bends N] | spiral BY [turns N] | arch SPAN
#       how the stem runs. BY is how far it goes aside, in shares of its
#       height. lean: its top stands so far aside. bow: its middle does, and
#       the top comes back over the foot. wavy: it swings from side to side
#       in N bends. zigzag: the same with corners. spiral: it winds around
#       its axis in N turns, passing before and behind it: a corkscrew, a
#       spring. arch: it comes back to the ground SPAN tiles away (its height
#       is that of its crest; what would sit on its top sits on its crest).
#                                                                [straight]
#
#   arms none
#   arms top N [M] long L [HOW]
#       a wheel of N to M arms from the top of the stem, at even angles
#       around it, each L long.
#   arms whorls W [W2] of N [M] long L [from F] [shrink K] [HOW]
#       W whorls up the stem at even steps, from the share F of its height to
#       its top, each a wheel of N arms; a whorl stands half a step around
#       from the one below. Each next whorl has arms K times as long.
#   arms alternate N [M] long L [from F] [shrink K] [HOW]
#       N arms up the stem at even steps, to the left and to the right in
#       turn.
#   arms fork LEVELS long L angle A [shrink K]
#       the stem forks in two at its top, each arm A degrees to its side of
#       the way the stem runs, and each arm forks again, LEVELS times; the
#       arms of each next level are K times as long.
#   arms wild long L wide W
#       limbs grown by diffusion-limited aggregation in a field L tall and W
#       to each side, as the known bare tree has them: no two alike, and
#       other limbs on tiles of another size.
#       HOW an arm leaves the stem: rise DEGREES (above level; below 0 it
#       runs down and out, and lies on the ground where it reaches it),
#       level, droop D [crest C] (it rises to a crest C of its length high,
#       then hangs D of its length below where it starts)      [crest 0.4]
#       or square [up U] (out level, then straight up U tiles).
#       An arm is as thick as what it carries: the arms of a wheel share the
#       cross-section of the stem, the two arms of a fork that of their
#       parent. No limb is drawn thinner than a pixel.           [none]
#
#   order K
#       how strict the growth is. 1: whorls at even steps, arms at even
#       angles, forks by one angle, all of one length; the seed of an
#       individual moves only its size, the phase of its arms around the
#       stem, small bends, and which arm is a little longer. Lower, the seed
#       moves the steps, the angles, the lengths and how each arm leaves the
#       stem as well, the more the lower. 0: a tangle.           [1]
#
#   bears mass WHERE wide W tall H [deep D] [shape S] [flat below B]
#         [flat above A] [hollow K [open SIDE [G]]] [shrink K] of COLOUR
#       a mass of leaf clumps: a body W wide, H tall and D deep (as deep as
#       wide if it does not say). shape: its outline, the exponent of a
#       superellipse: below 1 a star of four points, 1 a diamond, 2 round, 4
#       and more a square with round corners. flat below B: cut off B of half
#       its height below its middle (0: at its middle; negative: above it);
#       flat above A: the same above. hollow K: open in its middle, K of its
#       width: a closed ring. open SIDE [G]: the ring is open to one side
#       (below, above, left or right) over G of its round: a horseshoe, a
#       crescent. Open below, the stem comes in through the gap and carries
#       it from inside.                                          [G 0.3]
#       shrink K: of several up a stem or out an arm, each K times the size
#       of the one before. WHERE: at top (one on each stem, over the arms
#       that rise from its top), at tips (one on every arm that ends free; on
#       shorter arms smaller ones), along arms N (N on every arm, at even
#       steps of its outer part; on a drooping arm from its crest down to its
#       tip, the arm running through them: a fountain of leaf), around stem N
#       [from F] (N up the stem from the share F of its height, the stem
#       through their middles; on an arch, along its back).
#   bears tiers WHERE wide W [tall H] [profile P] [spaced G] [plates]
#         of COLOUR
#       tiers of boughs, the widest W wide. WHERE: around stem N [M] [from F]
#       (N to M tiers around the stem, the larger individuals have more, from
#       the share F of its height to its top; on an arch, one after another
#       along its back), at top [N [M]] (a stack of N around a spike that
#       stands H tall on the top of each stem), at tips [N [M]] (such a stack
#       on every arm that ends free), along arms N [M] (N single tiers along
#       every arm, each H tall).              [N 3; H by the width]
#       profile: how their widths run from the top down: cone (wider and
#       wider), column, lens (widest in the middle), funnel (widest at the
#       top), hourglass. spaced G: G of each step up the stem is bare between
#       two tiers; without it they lie close, each over the one below.
#       plates: flat plates of leaf, not boughs that end in points.
#   bears nothing
#       COLOUR: leaf, needle, or a flower's (white, yellow, pink, violet,
#       red) for a plant in bloom. The biome paints them.
#       A plant bears three parts at most, and it may bear none. Any part
#       may sit at any place on any skeleton: a plant without arms bears what
#       sits at tips on the tops of its stems, and what sits along arms along
#       its stems; wild limbs bear at the tips of their twigs and along them.
#       Nothing is refused for how it looks: closed rings, lone pairs, bare
#       skeletons and parts that hide each other are all plants. A record is
#       refused only for what cannot be read (an unknown word, a number
#       outside its range) or drawn: a plant whose picture would be more than
#       4 tiles wide or tall, or that would bear more than 400 parts.
#
#   fruit N [on K] of COLOUR
#       N fruit (on tiles of 32; fewer on smaller ones), on K of the eight
#       individuals: in its masses; on its tiers, if it has no masses; at the
#       ends of its limbs, if it bears nothing. COLOUR: fruit, or a
#       flower's.                                                [none]
#
#   bark streaks | plain of COLOUR
#       the bark of its limbs: with streaks running along them, or plain; of
#       bark, pine bark or pale bark.                    [streaks of bark]
#
#   on GROUNDS
#       the grounds its foot may stand on, top-down: grass, forest, dirt,
#       sand, cracked, snow. A plant that stands on snow is drawn snowy for
#       it: snow on its tiers and on the tops of its masses. In the side view
#       it grows from the turf, and from bare earth too if it stands on dirt,
#       sand or cracked earth.                           [grass forest]
#   thick GROUNDS | thick nowhere
#       where it stands thick: three times as many, and nearly everywhere,
#       not in its drifts alone.                                 [forest]
#   plenty TOP [SIDE]
#       how many of a thousand candidates on its ground become one of it
#       where its drift is full, top-down and in the side view.  [100 140]
#   drifts TOP [SIDE]
#       plants stand in drifts: where a field that wanders over the map is
#       high. Below this value of its field (of 1024) there is none of it:
#       the lower, the wider its groves. Every species has a field of its
#       own, by its name.                                        [800 680]
#
# A biome grows plants by `grows NAME [SHARE]` (see the built-in biomes); one
# that says none grows the four known kinds, which come first here.

define plant tree
note a broadleaved tree: one round crown of leaf clumps on a trunk with roots; one in eight bears fruit
habit tree
height 0.4 0.72
stem girth 0.16 taper 0
bears mass at top wide 1.12 tall 0.68 deep 0.5 of leaf
fruit 6 on 1 of fruit
bark streaks of bark
on grass forest
thick forest
plenty 260 340
drifts 780 520
end

define plant pine
note a conifer: three to five tiers of boughs around a straight stem, each wider than the one above
habit tree
height 1.08 1.78
stem girth 0.125 taper 0.2
bears tiers around stem 3 5 from 0.16 wide 0.84 of needle
bark streaks of pine bark
on grass forest snow
thick forest
plenty 60 90
drifts 820 680
end

define plant bare tree
note a tree without leaves: wild limbs on a pale trunk, each as thick as what it carries
habit tree
height 0.24 0.4
stem girth 0.16 taper 0
arms wild long 1.0 wide 0.53
bark streaks of pale bark
on grass cracked forest snow
thick forest
plenty 25 30
drifts 840 780
end

define plant bush
note a bush: a low mass of leaves that stands on the ground; some bear berries
habit shrub
height 0.06 0.12
stem girth 0.06 taper 0
bears mass at top wide 0.6 tall 0.5 deep 0.3 flat below 0.25 of leaf
fruit 5 on 2 of fruit
bark plain of bark
on grass forest
thick forest
plenty 90 160
drifts 780 660
end

# ... and those that are no known trees.

define plant parasol
note a tall bowed stem; a wheel of rising arms carries one broad crown, flat below
habit tree
height 1.15 1.6
stem girth 0.13 taper 0.35
course bow 0.1
arms top 6 8 long 0.5 rise 32
bears mass at top wide 1.5 tall 0.44 flat below 0.1 of leaf
bark plain of bark
on grass forest
thick forest
plenty 110
end

define plant weeper
note arms that rise from the top of a leaning stem and droop nearly to the ground, a narrow mass hanging from every tip: a low ring of leaf under a cage of bare arcs
habit tree
height 1.1 1.5
stem girth 0.15 taper 0.4
course lean 0.12
arms top 5 7 long 0.62 droop 1.05 crest 0.22
bears mass at tips wide 0.3 tall 0.62 of leaf
bark streaks of bark
on grass forest
thick forest
plenty 90
end

define plant fountain
note a fountain of leaf: arms rise from the top of a leaning stem and droop, and the leaf hangs along each from its crest down
habit tree
height 1.2 1.6
stem girth 0.15 taper 0.4
course lean 0.1
arms top 4 5 long 0.95 droop 1.0
bears mass along arms 3 wide 0.24 tall 0.44 of leaf
bark streaks of bark
on grass forest
thick forest
plenty 90
end

define plant spire
note one mass four times as tall as wide on a short stem
habit tree
height 0.3 0.42
stem girth 0.1 taper 0.1
bears mass at top wide 0.52 tall 2.0 deep 0.5 of leaf
bark plain of bark
on grass forest snow
thick forest
plenty 90
end

define plant cloud tree
note a zigzag stem with level arms to the left and the right in turn, a round mass on every tip, smaller toward the top
habit tree
height 1.3 1.8
stem girth 0.13 taper 0.5
course zigzag 0.07 bends 5
arms alternate 5 long 0.46 from 0.3 shrink 0.86 level
bears mass at tips wide 0.52 tall 0.36 of leaf
bears mass at top wide 0.42 tall 0.32 of leaf
bark plain of pale bark
on grass forest
thick forest
plenty 90
end

define plant candelabra
note a whorl of four stout square arms with long uprights, a small round mass on every upright tip and on the stem, each apart from the others
habit tree
height 0.95 1.3
stem girth 0.2 taper 0.2
arms whorls 1 of 4 long 0.62 from 0.4 square up 0.7
bears mass at tips wide 0.28 tall 0.26 of leaf
bears mass at top wide 0.3 tall 0.28 of leaf
bark plain of bark
on grass forest dirt
thick forest
plenty 80
end

define plant bottle tree
note a trunk swollen to a bottle with a narrow neck, and a small flat crown
habit tree
height 0.9 1.25
stem girth 0.3 taper 0.7 swell 0.3 0.9
arms top 4 5 long 0.2 rise 40
bears mass at top wide 0.8 tall 0.3 flat below 0 of leaf
bark plain of pale bark
on grass dirt sand cracked
thick nowhere
plenty 70
end

define plant pagoda
note spaced flat plates of leaf around a straight stem, each smaller than the one below, the stem showing between
habit tree
height 1.4 2.0
stem girth 0.1 taper 0.3
bears tiers around stem 3 4 from 0.25 wide 0.9 spaced 0.5 plates of leaf
bark plain of pine bark
on grass forest snow
thick forest
plenty 80
end

define plant funnel
note three flat plates on a wavy stem, the widest on top and open to the sky, each below it smaller
habit tree
height 1.0 1.4
stem girth 0.12 taper 0.2
course wavy 0.07 bends 2
bears tiers around stem 3 from 0.45 wide 1.0 profile funnel spaced 0.3 plates of needle
bark streaks of pine bark
on grass forest snow
thick forest
plenty 70
end

define plant corkscrew
note a stem that winds as a corkscrew, with one round mass on top
habit tree
height 1.1 1.5
stem girth 0.11 taper 0.3
course spiral 0.14 turns 2
bears mass at top wide 0.62 tall 0.5 of leaf
bark plain of bark
on grass forest
thick forest
plenty 80
end

define plant arch
note a stem that comes back to the ground a tile and a half away, small masses along its back
habit tree
height 0.7 0.95
stem girth 0.11 taper 0.3
course arch 1.5
bears mass around stem 5 from 0.16 wide 0.36 tall 0.28 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 60
end

define plant block tree
note a crown that is a cube with round corners, flat above and below
habit tree
height 0.6 0.85
stem girth 0.15 taper 0.1
bears mass at top wide 0.96 tall 0.96 deep 0.7 shape 6 flat below 0.85 flat above 0.85 of leaf
bark streaks of bark
on grass forest
thick forest
plenty 90
end

define plant fork tree
note a perfect fork of three levels, a small round mass on every tip
habit tree
height 0.55 0.75
stem girth 0.17 taper 0.2
arms fork 3 long 0.4 angle 27 shrink 0.78
bears mass at tips wide 0.34 tall 0.28 of leaf
bark plain of pale bark
on grass forest dirt
thick forest
plenty 80
end

define plant cane
note a cluster of thin jointed stems that lean apart, a small mass on the top of each
habit tree
height 1.0 1.5
stems 3 5 spread 0.34
stem girth 0.055 taper 0.2 joints 6
bears mass at top wide 0.36 tall 0.26 of leaf
bark plain of bark
on grass forest sand
thick forest
plenty 100
end

define plant wreath
note a hollow crown: a closed ring of leaf on a stem
habit tree
height 0.6 0.85
stem girth 0.1 taper 0.2
bears mass at top wide 1.2 tall 1.1 deep 0.25 hollow 0.6 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 60
end

define plant crescent
note a hollow crown that is open to one side: a crescent of leaf on a stem
habit tree
height 0.6 0.85
stem girth 0.1 taper 0.2
bears mass at top wide 1.2 tall 1.1 deep 0.25 hollow 0.6 open right 0.3 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 60
end

define plant antler
note a zigzag stem with a flat skirt of leaf around it, and bare wild limbs above the skirt
habit tree
height 0.9 1.2
stem girth 0.16 taper 0.2
course zigzag 0.08 bends 3
arms wild long 0.85 wide 0.5
bears mass around stem 1 from 0.55 wide 0.9 tall 0.3 flat below 0 of leaf
bark streaks of pale bark
on grass forest
thick nowhere
plenty 60
end

# ... and those that stand at the ends of what a record can say.

define plant spring
note a bare stem wound as a tight spring, five turns of it, that bears nothing
habit tree
height 1.3 1.8
stem girth 0.1 taper 0.5
course spiral 0.2 turns 5
bark plain of pale bark
on grass forest dirt cracked
thick nowhere
plenty 50
end

define plant bare fork
note a perfect fork of four levels in strict order that bears no leaf; on some, red fruit on the ends of the limbs
habit tree
height 0.5 0.7
stem girth 0.18 taper 0.2
arms fork 4 long 0.42 angle 24 shrink 0.8
fruit 7 on 3 of red
bark plain of bark
on grass forest dirt cracked snow
thick nowhere
plenty 50
end

define plant tangle
note a wavy stem with a dozen arms and no order at all: where each leaves the stem, which way and how long is the seed's; a tuft on every tip
habit tree
height 0.9 1.3
stem girth 0.12 taper 0.5
course wavy 0.08 bends 3
arms alternate 9 12 long 0.5 from 0.15 rise 15
order 0
bears mass at tips wide 0.2 tall 0.18 of leaf
bark streaks of bark
on grass forest
thick forest
plenty 70
end

define plant puffball
note a huge round crown on a thread of a stem
habit tree
height 0.9 1.2
stem girth 0.03 taper 0
bears mass at top wide 1.7 tall 1.5 of leaf
bark plain of pale bark
on grass forest
thick nowhere
plenty 50
end

define plant barrel
note a trunk as thick as the plant, with a small tuft of leaf on its top
habit tree
height 0.6 0.85
stem girth 0.8 taper 0.25
bears mass at top wide 0.5 tall 0.3 flat below 0.2 of leaf
bark streaks of bark
on grass dirt sand cracked
thick nowhere
plenty 50
end

define plant reed
note seven to nine thin jointed stems that bow apart from one foot, and bear nothing
habit shrub
height 0.7 1.1
stems 7 9 spread 0.4
stem girth 0.035 taper 0.3 joints 5
course bow 0.12
bark plain of pale bark
on grass sand dirt
thick nowhere
plenty 90
end

define plant sun wheel
note a wheel of sixteen level arms on a tall stem, bare
habit tree
height 1.3 1.7
stem girth 0.12 taper 0.3
arms top 16 long 0.8 level
bark plain of bark
on grass forest dirt
thick nowhere
plenty 50
end

define plant fan tree
note a fork of six levels at a narrow angle: sixty-four tips, each with a tuft
habit tree
height 0.5 0.7
stem girth 0.2 taper 0.2
arms fork 6 long 0.34 angle 16 shrink 0.86
bears mass at tips wide 0.14 tall 0.12 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 50
end

define plant bridge
note a wide low arch with plates of leaf standing along its back
habit tree
height 0.6 0.8
stem girth 0.12 taper 0.3
course arch 2.8
bears tiers around stem 5 from 0.15 wide 0.5 tall 0.2 plates of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 40
end

define plant twin
note a stem that forks once, a round mass on each of the two tips: a pair, side by side at one height
habit tree
height 0.7 1.0
stem girth 0.13 taper 0.2
arms fork 1 long 0.5 angle 50
bears mass at tips wide 0.52 tall 0.46 of leaf
bark plain of bark
on grass forest
thick forest
plenty 70
end

define plant chandelier
note a whorl of four square arms, a small conifer of three tiers standing on every upright tip and on the stem
habit tree
height 0.9 1.2
stem girth 0.18 taper 0.2
arms whorls 1 of 4 long 0.6 from 0.5 square up 0.3
bears tiers at tips 3 wide 0.42 tall 0.5 of needle
bears tiers at top 3 wide 0.42 tall 0.5 of needle
bark plain of pine bark
on grass forest snow
thick forest
plenty 60
end

define plant shelf tree
note level arms to the left and the right in turn, three plates of leaf threaded along each
habit tree
height 1.3 1.8
stem girth 0.13 taper 0.4
arms alternate 4 long 0.75 from 0.3 shrink 0.9 level
bears tiers along arms 3 wide 0.34 tall 0.14 plates of leaf
bark plain of bark
on grass forest
thick forest
plenty 60
end

define plant hoop tree
note a stem that forks twice, a closed ring of leaf on every tip
habit tree
height 0.6 0.8
stem girth 0.14 taper 0.2
arms fork 2 long 0.5 angle 32 shrink 0.8
bears mass at tips wide 0.5 tall 0.5 deep 0.15 hollow 0.55 of leaf
bark plain of pale bark
on grass forest
thick nowhere
plenty 50
end

define plant tent
note ten long arms that run straight down and out from the top of a tall stem to the ground, bare
habit tree
height 1.5 1.9
stem girth 0.1 taper 0.3
arms top 10 long 2.0 rise -62
bark plain of pine bark
on grass forest dirt
thick nowhere
plenty 40
end

define plant star tree
note a crown that is a star of four points
habit tree
height 0.6 0.85
stem girth 0.12 taper 0.2
bears mass at top wide 1.3 tall 1.3 deep 0.3 shape 0.7 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 50
end

define plant tuft tree
note wild limbs with a tuft of pink bloom on every twig
habit tree
height 0.24 0.4
stem girth 0.16 taper 0
arms wild long 1.0 wide 0.53
bears mass at tips wide 0.2 tall 0.17 of pink
bark streaks of bark
on grass forest
thick nowhere
plenty 50
end

define plant club
note a stem that swells to a club at its top, and bears nothing
habit tree
height 0.9 1.3
stem girth 0.1 taper 0 swell 0.92 2.2
bark streaks of pale bark
on grass dirt sand cracked
thick nowhere
plenty 40
end

define plant totem
note a column of six close tiers, all of one width
habit tree
height 1.3 1.8
stem girth 0.14 taper 0.1
bears tiers around stem 6 from 0.2 wide 0.6 profile column of needle
bark streaks of pine bark
on grass forest snow
thick forest
plenty 60
end

define plant hourglass
note tiers that are wide at the top and at the foot and narrow between
habit tree
height 1.2 1.7
stem girth 0.12 taper 0.2
bears tiers around stem 5 from 0.14 wide 0.9 profile hourglass of needle
bark streaks of pine bark
on grass forest snow
thick forest
plenty 60
end

define plant spindle
note seven close tiers, the widest in the middle: a spindle
habit tree
height 1.2 1.7
stem girth 0.12 taper 0.2
bears tiers around stem 7 from 0.12 wide 0.8 profile lens of needle
bark streaks of pine bark
on grass forest snow
thick forest
plenty 60
end

define plant horseshoe
note a hollow crown, open below: the stem comes in through the gap, and carries a horseshoe of leaf from inside
habit tree
height 0.9 1.2
stem girth 0.1 taper 0.2
bears mass at top wide 1.3 tall 1.2 deep 0.25 hollow 0.6 open below 0.3 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 50
end

define plant dome
note six to eight arches from one foot, each in its own direction: a bare cage
habit tree
height 0.7 1.0
stems 6 8
stem girth 0.06 taper 0.3
course arch 1.1
bark plain of pale bark
on grass forest dirt cracked
thick nowhere
plenty 40
end

define plant mast
note very tall and thin: a pole three tiles high and a hand thick, with a diamond of leaf on its top
habit tree
height 2.4 2.9
stem girth 0.07 taper 0.3
bears mass at top wide 0.42 tall 0.5 deep 0.3 shape 1 of leaf
bark plain of pale bark
on grass forest dirt
thick nowhere
plenty 40
end

define plant table tree
note squat and broad: a table of leaf two tiles wide on a short thick trunk
habit tree
height 0.28 0.38
stem girth 0.24 taper 0.1
bears mass at top wide 2.0 tall 0.34 deep 1.3 shape 4 flat below 0.3 flat above 0.3 of leaf
bark streaks of bark
on grass forest
thick nowhere
plenty 40
end

define plant fishbone
note a pole with twelve level arms to the left and the right in turn, shorter toward the top, and no leaf: a fishbone
habit tree
height 1.5 1.9
stem girth 0.09 taper 0.5
arms alternate 12 long 0.5 from 0.15 shrink 0.93 level
bark plain of pale bark
on grass forest dirt cracked snow
thick nowhere
plenty 40
end

define plant helix
note a stem wound in three wide turns, with a ball of leaf at every quarter turn: a helix of leaf
habit tree
height 1.3 1.7
stem girth 0.07 taper 0.3
course spiral 0.3 turns 3
bears mass around stem 12 from 0.08 wide 0.26 tall 0.24 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 40
end

define plant carousel
note three kinds of parts on one pole: plates up the stem, a red ball on its top, and six arms that run down and out, each with a yellow ball at its end
habit tree
height 1.3 1.6
stem girth 0.09 taper 0.3
arms top 6 long 1.0 rise -55
bears mass at top wide 0.4 tall 0.4 of red
bears mass at tips wide 0.28 tall 0.26 of yellow
bears tiers around stem 3 from 0.3 wide 0.5 spaced 0.6 plates of leaf
bark plain of pale bark
on grass forest
thick nowhere
plenty 30
end

define plant spider
note five arches from one foot, each in its own direction, with a ball of leaf on its back: a canopy on legs
habit tree
height 0.5 0.7
stems 5
stem girth 0.06 taper 0.3
course arch 0.95
bears mass around stem 1 from 0.72 wide 0.34 tall 0.3 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 40
end

define plant lyre
note a hollow crown that is open above: two horns of leaf around an empty middle, a lyre
habit tree
height 0.7 0.95
stem girth 0.1 taper 0.2
bears mass at top wide 1.2 tall 1.1 deep 0.25 hollow 0.6 open above 0.35 of leaf
bark plain of bark
on grass forest
thick nowhere
plenty 50
end
)FLORA";
}

}  // namespace spritegen::tiles
