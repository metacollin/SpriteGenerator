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
#       over. height 0: it has no stem; what it bears stands on the ground
#       itself (at top: on the ground where the stem would be; around stem:
#       round it there), and its individuals are smaller and larger all the
#       same.                                                    [1.2]
#
#   stems N [M] [spread S]
#       stems from one foot, N to M of them, nine at most. They lean apart
#       as a fan: their tops stand up to S from the middle (0: they stand in
#       each other). The first is the tallest; the others are clearly
#       shorter, each by another measure. Arches from one foot run each in
#       its own direction around it.                             [1]
#
#   stem girth G [taper T] [swell AT BY] [joints N] [beads N [spindles]]
#        [drums N [by K]] [waist K] [club K]
#       the stem: its width at the foot, from a thread to more than a tile
#       (it may be thicker than it is tall); how much of it it has lost at
#       its top (0.3: it is 0.7 as thick there); a swelling AT that share of
#       its height, where it is 1 + BY times as thick (low: a bottle; near 1:
#       a club); joints, rings across the stem at N even steps. And how its
#       girth runs beyond that, one of: beads, a chain of N balls (spindles:
#       of N spindles), a swelling between every two joints; drums, a stack
#       of N drums, each K times as wide as the one below, their tops showing
#       [K 0.85]; a waist, K as wide in its middle (an hourglass); a club, K
#       times as thick at its top.                   [girth 0.14 taper 0.3]
#
#   section round | square | flat [thin K] [twist T] | ribbed N [deep D]
#         | hollow [K] [inside COLOUR] | pads N [fork] [thick K]
#       the cross-section of the stem. round: painted as a stroke (built as
#       a solid where its top or its run asks for it); square: a corner
#       toward the viewer; flat: a ribbon or a board K as thick as wide
#       [0.2], which twists T turns as it rises; ribbed: a star of N ribs,
#       its grooves D deep [0.3] (a column cactus, a fluted pillar); hollow:
#       a tube open at its top, K of its girth open [0.6], the dark inside
#       and a light rim showing (inside COLOUR: its inside of another colour,
#       a glow); pads: a chain of N flat pads K as thick as wide [0.3], each
#       grown from the upper edge of the one below, to one side and the
#       other in turn (fork: two from each, N levels). A thick, square,
#       ribbed, hollow or flat body is built as a solid, shaded face by face;
#       one thinner than three pixels is painted.                [round]
#
#   top point | round | flat | open
#       how the stem ends: as a stroke ends (a solid narrows to a point), a
#       dome, flat, or open (a cup; a hollow stem is always open).  [point]
#
#   foot plain | flared [K] | fins N [tall H] | stilts N [from F] | bulb [K]
#        | mound [K] | floats GAP  [of COLOUR]
#       how it stands: on roots; flared, 1 + K times as thick at the ground
#       [0.8]; on N fins, buttresses H tall (if not said, by the stem); on N
#       stilts, thin roots that arch from F of the way up the stem out and
#       down to the ground around, the stem below them gone [0.3]; on a bulb
#       K times as wide as the stem [2.4]; on a mound K tiles wide (if not
#       said, by the stem); or not at all: it floats GAP tiles over the
#       ground, its shadow below it. Of COLOUR: what the foot adds (fins, a
#       bulb, a mound) in a colour of its own.                   [plain]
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
#       Last, section S: the cross-section of the arms (as the stem's, but no
#       pads): square arms, flat ones, ribbed, hollow.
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
#   bears cap WHERE [N [M]] wide W [tall H] [deep D] [FORM] ... of COLOUR
#       the other kinds of part, each a solid: a cap (FORM dome, disc, bell,
#       cone, funnel open above, umbrella with a brim; its underside in
#       shade); a shelf (a half disc that stands out from where it is: FORM
#       alternate, side, spiral, how several round a stem stand); a plate (a
#       level disc: a table); a pod (FORM ball, egg, drop, spindle; `hangs`:
#       it hangs from its place); a tube (upright, open above; FORM straight
#       or trumpet, widening to its mouth; several in a cluster are of other
#       heights); a bell (a tube that hangs mouth down, flared); a spike (a
#       prism with a point, of `faces N` faces [4]; FORM single, fan: in one
#       plane, burst: all ways from a point, a star); an orb of threads
#       (thin rays from a point with a dot at the end of each, `rays N`, a
#       seed head as large as a crown). W and H are its width and its height
#       (a spike: `long L`), in tiles; H left out is by the kind: a cap half
#       as tall as wide, a tube three times. N [M]: so many at a top, at a
#       tip or under it (in a cluster), along each arm, up the stem, round
#       the foot. Any of them may say `shrink K`, `float G` (it floats G
#       tiles off what carries it, held by nothing) and `marks KIND [N] in
#       COLOUR` (a mark on it, as on the body). WHERE, beyond the four above:
#       at foot N (on the ground round the foot), under [N] (hanging under
#       every tip, and under what sits there; a plant without arms, under the
#       top of each stem). A cap or a plate around the stem stands on it, the
#       stem through its middle: a stack. Masses and tiers may sit at foot and
#       under too (a skirt of tiers round the foot; a mass hanging).
#   bears nothing
#       COLOUR, of anything (a body, a part, a mark, fruit): leaf, needle,
#       bark, pine bark, pale bark, fruit, white, yellow, pink, violet, red,
#       glow (lit from inside: brightest in its middle, brighter at dusk,
#       shaded by nothing), crystal (hard facets: each face one tone, a
#       highlight on the edges toward the light), flesh (of fungi), moss.
#       The biome paints them.
#       A plant bears six parts at most (the generator writes three), and it
#       may bear none. Any part may sit at any place on any skeleton: a plant
#       without arms bears what sits at tips on the tops of its stems, what
#       sits along arms along its stems, and what hangs under the tips under
#       the tops; a plant without a stem bears what sits up the stem round
#       its foot; wild limbs bear at the tips of their twigs and along them.
#       Nothing is refused for how it looks: closed rings, lone pairs, bare
#       skeletons, things that float and parts that hide each other are all
#       plants. A record is refused only for what cannot be read (an unknown
#       word, a number outside its range). A plant whose picture would be
#       more than 4 tiles wide or tall, or that would bear more than 400
#       parts, is set to the largest there may be as it is read: its counts
#       are lowered, then all its lengths by one factor, so that its
#       proportions stay.
#
#   fruit N [on K] of COLOUR
#       N fruit (on tiles of 32; fewer on smaller ones), on K of the eight
#       individuals: in its masses; on its tiers, if it has no masses; at the
#       ends of its limbs, if it bears nothing. Of any colour.   [none]
#
#   bark streaks | plain of COLOUR
#       the skin of its body (stems, arms, pads, stilts): with streaks
#       running along it, or plain; of any colour (a stem of leaf, of a
#       flower's colour, of crystal, glowing).           [streaks of bark]
#
#   marks KIND [N] in COLOUR | marks none
#       a mark on its body in a colour of its own: streaks, rings, scales,
#       spots, ribs, bands, thorns (short spikes on its outline), veins; N:
#       how many (rings, bands, ribs, thorns, veins), or how dense (streaks,
#       spots, scales); left out, by its size. Where a mark has a layout, an
#       automaton decides it: bands by an elementary rule, spots by a
#       majority rule run a few steps, veins by aggregation; on small tiles
#       its cells are larger.                                    [none]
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
# A record is written one setting (or one part) to a line, and every line
# reads on its own: the lines of two records may be crossed, and any mix of
# them reads and draws.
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

# ... and those that are no trees at all: bodies that are not trunks, parts
# that are not leaves, any colour on anything, what stands without a stem and
# what floats.

define plant giant fungus
note a thick waisted stalk of flesh on a bulb, under one huge cap with a brim, red with white spots
habit tree
height 0.8 1.1
stem girth 0.34 taper 0.1 waist 0.7
section round
top round
foot bulb 1.5 of flesh
bears cap at top wide 1.5 tall 0.55 umbrella marks spots in white of red
bark plain of flesh
on grass forest
thick forest
plenty 60
end

define plant cap stack
note a thin stem threaded through five flat caps, each smaller than the one above it is wide: a stack
habit tree
height 1.2 1.6
stem girth 0.08 taper 0.3
bears cap around stem 5 from 0.2 wide 0.85 tall 0.22 disc shrink 0.8 of flesh
bark plain of pale bark
on grass forest
thick forest
plenty 60
end

define plant shelf tower
note a ribbed column of moss, open at its top, with half discs of flesh standing out from it in a spiral
habit tree
height 1.3 1.7
stem girth 0.28 taper 0.3
section ribbed 9 deep 0.25
top open
bears shelf around stem 7 from 0.15 wide 0.5 tall 0.08 spiral shrink 0.9 of flesh
bark plain of moss
on grass forest
thick forest
plenty 50
end

define plant plate tree
note a stem that forks twice in square arms, a level plate on every tip: tables at four heights
habit tree
height 0.9 1.2
stem girth 0.14 taper 0.3
arms fork 2 long 0.45 angle 35 shrink 0.8 section square
bears plate at tips wide 0.55 tall 0.05 of moss
bark plain of pale bark
on grass forest
thick nowhere
plenty 50
end

define plant lantern stalk
note a bowed stalk with rings; a wheel of drooping arms, a glowing drop hanging under every tip
habit tree
height 1.6 2.1
stem girth 0.11 taper 0.45
course bow 0.12
arms top 6 long 0.5 droop 0.35 crest 0.3
bears pod under wide 0.14 tall 0.2 drop of glow
bark plain of pine bark
marks rings 8 in pale bark
on grass forest
thick forest
plenty 60
end

define plant organ tubes
note no stem: nine to twelve upright tubes of other heights, open above and banded: organ pipes
habit shrub
height 0
bears tube at top 9 12 wide 0.14 tall 0.9 marks bands in white of pink
on grass forest sand
thick nowhere
plenty 60
end

define plant crystal cluster
note no stem: a fan of crystals in the middle and a ring of smaller ones round it, standing out of the ground
habit shrub
height 0
bears spike at top 5 wide 0.2 long 0.85 fan faces 6 of crystal
bears spike at foot 8 wide 0.12 long 0.4 faces 5 of crystal
on grass dirt sand cracked snow
thick nowhere
plenty 50
end

define plant crystal tree
note a square trunk of crystal that narrows to a point, spikes for arms all up it, one spike on its top
habit tree
height 1.2 1.6
stem girth 0.22 taper 0.5
section square
bears spike around stem 10 from 0.25 wide 0.08 long 0.45 faces 4 shrink 0.94 of crystal
bears spike at top wide 0.12 long 0.5 of crystal
bark plain of crystal
on grass dirt cracked snow
thick nowhere
plenty 40
end

define plant star stalk
note a bare stalk with a burst of three-sided spikes on its top: a star
habit tree
height 1.0 1.4
stem girth 0.06 taper 0.3
bears spike at top 14 wide 0.07 long 0.32 burst faces 3 of yellow
bark plain of pale bark
on grass forest dirt
thick nowhere
plenty 50
end

define plant bead column
note a column of eight balls of moss, each smaller than the one below, a ring of pale bark where two meet
habit tree
height 1.2 1.6
stem girth 0.36 taper 0.5 beads 8
section round
top round
bark plain of moss
marks rings 7 in pale bark
on grass forest
thick nowhere
plenty 50
end

define plant ribbed column
note a fluted column of leaf with three square arms that turn straight up, round-topped and thorny
habit tree
height 1.3 1.7
stem girth 0.3 taper 0.1
section ribbed 10 deep 0.2
top round
arms whorls 1 of 3 long 0.38 from 0.35 square up 0.5 section square
bark plain of leaf
marks thorns 30 in pale bark
on grass dirt sand cracked
thick nowhere
plenty 50
end

define plant pad chain
note flat pads of leaf, each grown from the edge of the one below, forking twice; spotted, a red egg on the rim of the last
habit shrub
height 1.0 1.3
stem girth 0.36 taper 0.2
section pads 3 fork thick 0.28
bears pod at tips wide 0.1 tall 0.14 egg of red
bark plain of leaf
marks spots in pale bark
on grass dirt sand cracked
thick nowhere
plenty 60
end

define plant glow stump
note a short hollow stump that glows inside, on five fins, half discs of flesh standing out from it in turn
habit shrub
height 0.45 0.6
stem girth 0.6 taper 0.15
section hollow 0.7 inside glow
foot fins 5
bears shelf around stem 3 from 0.25 wide 0.26 tall 0.06 alternate of flesh
bark streaks of bark
on grass forest
thick forest
plenty 50
end

define plant stilt crown
note a short stem on eight stilts high over the ground, its crown floating over its top
habit tree
height 1.3 1.7
stem girth 0.14 taper 0.2
foot stilts 8 from 0.65
bears mass at top wide 1.0 tall 0.5 flat below 0.2 float 0.12 of leaf
bark plain of pine bark
on grass forest
thick nowhere
plenty 50
end

define plant ribbon
note a flat ribbon of a stem that twists two turns as it rises, violet with white veins, a yellow pod on its top
habit tree
height 1.3 1.8
stem girth 0.22 taper 0.3
section flat thin 0.15 twist 2
course wavy 0.06 bends 2
bears pod at top wide 0.12 tall 0.12 ball of yellow
bark plain of violet
marks veins in white
on grass forest
thick nowhere
plenty 50
end

define plant seed orb
note a thin stalk with an orb of threads on its top as large as a crown, a dot at the end of each: a seed head
habit tree
height 0.9 1.2
stem girth 0.05 taper 0.2
bears orb at top wide 0.9 rays 28 of white
bark plain of pale bark
on grass forest dirt
thick nowhere
plenty 50
end

define plant bulb bell
note a bulb of moss on the ground, a thin bowed stalk of leaf, and one violet bell hanging from its top
habit shrub
height 0.6 0.8
stem girth 0.05 taper 0.3
course bow 0.4
foot bulb 3.5 of moss
bears bell at top wide 0.34 tall 0.36 of violet
bark plain of leaf
on grass forest
thick nowhere
plenty 70
end

define plant drum tower
note a stack of five square drums, each narrower than the one below, scaled, a plate of moss on its flat top
habit tree
height 1.0 1.4
stem girth 0.5 taper 0 drums 5 by 0.82
section square
top flat
bears plate at top wide 0.42 tall 0.06 of moss
bark plain of pale bark
marks scales in pine bark
on grass dirt sand cracked
thick nowhere
plenty 40
end

define plant funnel cup
note a club of a stem, ribbed, with an open banded funnel on its top and spindles of fruit round its foot
habit shrub
height 0.7 0.9
stem girth 0.12 taper 0 club 1.8
section round
top flat
bears cap at top wide 0.7 tall 0.45 funnel marks bands in white of pink
bears pod at foot 5 wide 0.1 tall 0.18 spindle of fruit
bark plain of leaf
marks ribs in moss
on grass forest
thick forest
plenty 60
end

define plant drifter
note a round body of flesh that floats over the ground, veined with glow; a wheel of arms hangs from it like tentacles, a glowing bead at every tip
habit tree
height 0.35 0.45
stem girth 0.45 taper 0.2
section round
top round
foot floats 0.5
arms top 7 long 0.45 droop 1.4 crest 0.15
bears pod at tips wide 0.07 tall 0.07 ball of glow
bark plain of flesh
marks veins in glow
on grass forest
thick nowhere
plenty 40
end

define plant cap patch
note no stem: a mound of moss with six small caps standing round it, a glowing spindle floating over it
habit shrub
height 0
foot mound 0.7 of moss
bears cap at foot 6 wide 0.2 tall 0.14 dome of flesh
bears pod at top wide 0.12 tall 0.25 spindle float 0.3 of glow
on grass forest
thick forest
plenty 80
end

define plant thorn whip
note four whip-thin thorny stems that bow apart, a red drop on the top of each
habit shrub
height 0.6 0.8
stems 4 spread 0.3
stem girth 0.05 taper 0.4
course bow 0.2
bears pod at top wide 0.09 tall 0.12 drop of red
bark plain of pale bark
marks thorns in red
on grass dirt sand
thick nowhere
plenty 70
end

define plant trumpet tree
note a flared trunk with level arms to the left and the right in turn, streaked, two yellow trumpets standing on each arm
habit tree
height 1.1 1.4
stem girth 0.2 taper 0.4
foot flared 1.4
arms alternate 4 long 0.45 from 0.4 shrink 0.85 level
bears tube along arms 2 wide 0.1 tall 0.3 trumpet of yellow
bark plain of bark
marks streaks in pale bark
on grass forest
thick forest
plenty 50
end

define plant cone hat
note a jointed stem with a tall cone of a cap on its top, and three level arms with a bell-shaped cap on every tip
habit tree
height 1.1 1.4
stem girth 0.1 taper 0.3 joints 5
arms top 3 long 0.35 level
bears cap at top wide 0.42 tall 0.5 cone of violet
bears cap at tips wide 0.2 tall 0.18 bell of white
bark plain of pine bark
on grass forest
thick forest
plenty 50
end
)FLORA";
}

}  // namespace spritegen::tiles
