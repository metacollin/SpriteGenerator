// Tile generator: the built-in architectures, as the text they are read from
// (see architecture.hpp). This is the one source of them: the library reads
// the text below when it first needs an architecture, and `tilegen
// architecture --print` writes it as it is.
#include "spritegen/tiles/architecture.hpp"

namespace spritegen::tiles {

const char* builtin_architecture_text() {
    return R"SG(# The architectures that are built in, as data.
#
# `tilegen architecture --print` writes this file as it is. A file of your
# own in the same form adds architectures of your own (`tilegen ...
# --archetypes FILE`), and so do the same lines in a map (see the README:
# "Architectures"). `tilegen architecture --print NAME` writes one record in
# its canonical form, every line of it, ready to paste.
#
# An architecture is how the buildings of a town are proportioned and what
# they lean toward. A map names one (`architecture steep thatch`), and a
# building may name another. A line that starts with # is a note to the
# reader; blank lines are skipped.
#
#   define architecture NAME
#   ...
#   end
#
# A name is small letters, digits, - and _, with single spaces between its
# words. A record of your own may not take the name of one of these. A name
# that starts with `generated` is the generator's: generated-N is the
# architecture that seed N makes (`tilegen architecture --print generated-N`).
#
#   note TEXT       a line about it
#   like NAME       the record starts as a copy of that one, and the lines
#                   after it change what they name; without it a record
#                   starts as the classic. It comes before every line that
#                   says a number
#
# A line of numbers is the word of its group, then keys with their numbers;
# a group may have several lines, and a key is said once. Lengths are in
# metres: a tile is a metre across, and a metre up is a tile's height on the
# screen. A pitch is the rise of a roof over its run. `often` and the other
# shares are from 0 to 1. Each key below is given with the least and the most
# it may be.
#
# house: the roofs, storeys and fronts of houses
#   pitch 0.1 to 3      of its roofs: nearly flat to very steep
#   eaves 0 to 1        how far they reach beyond the walls
#   thick 0.0625 to 0.375  how thick a roof is
#   storey 1.5 to 4     the height of the ground floor
#   upper 1.25 to 3.5   the height of the upper floor
#   plinth 0 to 0.75    the plinth at the foot of a front
#   window W H          a window of the ground floor: 0.1875 to 2 wide, 0.25
#                       to 3 high (a slit, a large pane)
#   sill 0.125 to 2.5   how far above the ground its windows start
#   door W H            0.5 to 2 wide, 1 to 3 high
#   bay 0.5 to 3        from the middle of one place for a window to the next
#   clear 0.25 to 1.5   the wall a place needs either side of its middle
#   full 0 to 1         how often a place that the seed's rule leaves blank
#                       has a window all the same (1: a window in every place)
#   pairs 0 to 1        how often a house lets two of a kind stand alone as a
#                       pair: two dormers, two chimneys that are mirror
#                       images about the middle of their ridge, two lit
#                       windows that are mirror images about the door (0:
#                       never, as in the classic)
# upper: the windows of the upper floor
#   window W H          as the ground floor's
#   sill 0.125 to 2     how far above their floor they start
# main: the main block
#   width 1.5 to 6      its least width
#   garden 0 to 8       how much of the room across it may leave as garden
#   least 1 to 5        its least depth
#   most 1 to 8         its most depth, of one storey
#   two 1 to 8          its most depth, of two storeys
# wing: the wings toward the street (of an L, a T, a U)
#   width 1 to 4        their least width
#   wider 0 to 3        how much wider the seed may make them
#   out 0.5 to 4        how far they stand out before the main block
#   more 0 to 5         how much further they may stand out
#   door 0 to 1         how often the door of an L is on its wing
#   lower 0 to 1        how often the wings of a house of two storeys have one
# behind: the wing behind
#   width 1 to 4, wider 0 to 3
#   back 0.5 to 4       how far back it reaches at the least
#   more 0 to 4         how much further
#   far 2 to 10         how far a lower one may have to reach to show above
#                       the main roof before it is made as high as the house
#   lower 0 to 1        how often the wing behind two storeys has one
#   often 0 to 1        how often a house would take it before its other
#                       additions (1: as the seed orders them; 0: never)
# annex: an annex against a side
#   width 0.75 to 3, wider 0 to 2
#   depth 1 to 5        its least depth
#   back 0 to 2         how far it may stand back from the front
#   lean 0 to 1         how often it is a lean-to where one fits
#   often 0 to 1        as of the wing behind
# porch: a porch before the door
#   width 0.75 to 3     (0.375 wider than the door at the least)
#   out 0.5 to 3        how far it stands out
#   often 0 to 1        as of the wing behind
# tower: a tower at a front corner (the plan `tower`)
#   pitch 0.25 to 6     of its cone or pyramid: a low cap to a tall spire
#   radius 0.5 to 2, wider 0 to 1
#   rise 0 to 5         how far its walls rise above the main block's (a
#                       tower stands as high as its rectangle has room for)
#   more 0 to 3         how much further
#   round 0 to 1        how often a tower or a turret is round
#   slit W H            its slits: 0.125 to 0.5 wide, 0.25 to 2 high
#   sill 0.25 to 2      how far above the ground the lower slit starts
# turret: a turret at a front corner (an addition)
#   radius 0.3125 to 1, wider 0 to 0.5
#   rise 0 to 3, more 0 to 2
#   often 0 to 1        as of the wing behind
# chimney:
#   size W D            0.1875 to 1.25 wide, 0.25 to 1.25 deep
#   rise 0.125 to 3     how far it rises above the ridge
#   most 1 to 6         the most chimneys of a house, a whole number
#   second 0 to 1       how often a large house has a second (and each one
#                       after it, up to the most)
#   smoke 0 to 1        how often smoke rises
# dormer:
#   size W H            its front: 0.375 to 1.5 wide, 0.25 to 1.25 high
#   gap 0.75 to 4       how far apart dormers stand in a row
#   most 1 to 12        the most dormers in a row, a whole number
#   often 0 to 1        how often a roof with room for dormers has them
# dress: the dress of fronts, each a share from 0 to 1
#   quoins              on stone
#   brick-quoins        quoins of stone on brick
#   courses             a string course between two storeys of stone or brick
#   plinths             a plinth of stone under timber and boards
#   sills               sills under the windows
#   shutters, boxes     shutters, and boxes of flowers
# parts: the materials of the parts, each a share from 0 to 1
#   wing-stone          a wing of stone on a house of timber or boards
#   annex-boards        an annex of boards
#   annex-shakes        an annex under shakes
#   tower-stone         a tower of stone (else of brick) on such a house
#   tower-slate         a tower under slate
# weight LIST NAME NUMBER ...: what the seed of a house leans toward. A line
# says the whole list; a name it leaves out weighs 0, one at least is above
# 0, none above 100, and they need not add up to 1.
#   storeys             one, two (two only where the rectangle is high enough)
#   plan                block, ell, tee, you, tower
#   shape               gable (along the street), hip, facing (the street)
#   roof                shakes, slate, pantiles, thatch
#   wall                timber, stone, brick, boards
#   adds                none, one, two, three: how many additions
#   front               mirrored (a front that is its own mirror image about
#                       its door), aside (the door a few bays to one side)
#   door                plain, hood, canopy: what is over the door
#   stone-head          lintel, arch: over the windows of stone
#   brick-head          soldiers, arch, lintel: over the windows of brick
# hall: a hall of a works
#   pitch 0.2 to 2      of its main roof
#   tooth 0.4 to 2      of a tooth of a sawtooth roof
#   office 0.2 to 2, lean 0.2 to 1, entrance 0.3 to 2
#                       of an office, a lean-to and an entrance block
#   storey 2.5 to 5     its walls; tall 3 to 6, those of a tall one
#   bay 0.75 to 2       from one bay to the next
#   arch 0.375 to 1.5   the width of its arched windows
#   sill 0.25 to 1.5    their sills above the ground
#   head 0.25 to 1.5    their heads under the top of the wall
#   door W H            1 to 3 wide, 1.5 to 3.5 high
# rampart: a town wall
#   thick 1 to 2        its walls
#   height 1.5 to 4.5   how high they are; tall 2 to 4.5, a tall one's
#   merlon W H          0.125 to 0.75 wide, 0.125 to 0.75 high
#   step 0.25 to 1.5    from one merlon to the next
#   tower 1 to 2.5      half the width of a corner tower
#   rise 0.5 to 3       how far a corner tower rises above the walls
#   pitch 0.25 to 6     of the roofs of its towers
#   gate W H            the gateway: 1 to 3 wide, 1.5 to 3.5 high
#   above 0.5 to 3      how far the gatehouse rises above the walls
# module: a module of a station
#   storey 1.75 to 3.5  its walls; tall 2.5 to 5, those of a tall one
#
# What cannot be built is refused, with its line. A door needs a quarter of
# wall above it under its storey, and so does a window's head; half of the
# door shows under the eaves, which seen from above hide the top of a front:
# their reach times half a metre and the pitch; a window is a quarter
# narrower than its bay, and has an eighth of clear wall beside it; the
# sills lie above the plinth; a slit fits its tower and its turret; a wing
# holds the door, and a porch is wider than it; the least depth of the main
# block is no more than its most, and no less than a chimney is deep;
# dormers stand clear of each other's eaves. A hall's windows and its door
# fit under its walls. A town wall stands on the east edge of its rectangle,
# and what stands z up casts its shadow 0.4 z to the east, where 1.875 is
# its reach: so a tall wall with its merlons is no higher than 4.6875, and a
# tower on that wall no wider than its shadow has room for.
#
# What a record says is not all a building gets: a house is laid out in its
# rectangle, and where that has no room a tower stands lower, a gable to the
# street is narrower, a house has fewer chimneys or dormers, or is refused
# with the size it needs; the towers of a town wall have lower roofs, and
# then stand lower, where their shadows would fall out of reach.
# `tilegen architecture --check FILE` reads a file and tries each
# architecture on two hundred houses and on the sample scenes.

# The classic architecture: the numbers every house had before architectures
# were records. Every line a record can say, in the canonical order.
define architecture classic
note the houses as they always were: roofs of pitch 0.9, storeys of two metres, a window to a metre of front
house pitch 0.9 eaves 0.125 thick 0.09375
house storey 2 upper 1.6875 plinth 0.25
house window 0.55 0.75 sill 0.6875
house door 0.875 1.5
house bay 1 clear 0.5 full 0 pairs 0
upper window 0.55 0.6875 sill 0.4375
main width 2.5 garden 1 least 2.5 most 4.5 two 4
wing width 1.75 wider 1.25 out 2 more 2.5 door 0.35 lower 0.4
behind width 1.75 wider 1 back 1.5 more 1.5 far 5 lower 0.6 often 1
annex width 1.25 wider 0.5 depth 2.5 back 0.5 lean 0.75 often 1
porch width 1.25 out 1.5 often 1
tower pitch 1.75 radius 0.75 wider 0.25 rise 1.25 more 0.5 round 0.6
tower slit 0.25 0.8125 sill 0.75
turret radius 0.5 wider 0.125 rise 0.75 more 0.5 often 1
chimney size 0.375 0.5 rise 0.4375 most 2 second 0.7 smoke 0.65
dormer size 0.625 0.5 gap 1.5 most 5 often 0.7
dress quoins 1 brick-quoins 0.45 courses 1 plinths 1 sills 1 shutters 0.6 boxes 0.5
parts wing-stone 0.25 annex-boards 0.45 annex-shakes 0.4 tower-stone 0.7 tower-slate 0.6
weight storeys one 0.5 two 0.5
weight plan block 0.2 ell 0.3 tee 0.15 you 0.15 tower 0.2
weight shape gable 0.4 hip 0.3 facing 0.3
weight roof shakes 0.3 slate 0.25 pantiles 0.3 thatch 0.15
weight wall timber 0.25 stone 0.25 brick 0.25 boards 0.25
weight adds none 0.2 one 0.4 two 0.3 three 0.1
weight front mirrored 1
weight door plain 0.34 hood 0.34 canopy 0.32
weight stone-head lintel 0.5 arch 0.5
weight brick-head soldiers 0.45 arch 0.35 lintel 0.2
hall pitch 0.5 tooth 0.8 office 0.8 lean 0.45 entrance 0.75
hall storey 3 tall 4 bay 1
hall arch 0.6875 sill 0.5625 head 0.5625
hall door 1.5 2.1875
rampart thick 2 height 3 tall 4
rampart merlon 0.25 0.3125 step 0.5
rampart tower 1.375 rise 1.25 pitch 1.75
rampart gate 1.5 2.125 above 1.25
module storey 2 tall 3
end

# The others say what they change of the classic.

define architecture steep thatch
note low walls of stone under steep thatch that comes far down; small windows set wide apart; stout round towers
house pitch 1.4 eaves 0.25 thick 0.1875
house storey 1.875 upper 1.5
house window 0.4 0.5 sill 0.75
house door 0.75 1.375
house bay 1.25 pairs 1
upper window 0.4 0.5 sill 0.375
main least 2 most 4 two 3.5
tower pitch 1.5 radius 1 rise 0.75 more 0.25 round 0.9
tower slit 0.25 0.625
turret radius 0.625 rise 0.5 more 0.25
chimney size 0.5 0.5 rise 0.375 second 0.3 smoke 0.8
dress quoins 0.4 brick-quoins 0 courses 0 sills 0.3 shutters 0.3 boxes 0.2
parts wing-stone 0.5 annex-boards 0.3 annex-shakes 0 tower-stone 1 tower-slate 0
weight storeys one 0.85 two 0.15
weight plan block 0.4 ell 0.35 tee 0.05 you 0.05 tower 0.15
weight shape gable 0.6 hip 0.3 facing 0.1
weight roof shakes 0.1 thatch 0.9
weight wall timber 0.25 stone 0.6 boards 0.15
weight adds none 0.3 one 0.45 two 0.2 three 0.05
weight front mirrored 0.6 aside 0.4
weight door plain 0.6 hood 0.4
weight stone-head lintel 0.9 arch 0.1
hall pitch 0.8 tooth 1 office 1 lean 0.6 entrance 1.2
hall storey 2.75 tall 3.5
hall door 1.5 2
rampart height 2.5 tall 3
rampart merlon 0.375 0.3125 step 0.75
rampart tower 1.5 rise 1 pitch 1.5
rampart gate 1.5 1.875 above 1
module tall 2.75
end

define architecture tall pantiles
note tall narrow fronts of two high storeys with large windows, under shallow roofs of pantiles with hardly any eaves; thin chimneys
house pitch 0.6 eaves 0.0625
house storey 2.25 upper 2.125 plinth 0.375
house window 0.7 1.0625 sill 0.6875
house door 0.875 1.75
house bay 1.125 full 0.5 pairs 1
upper window 0.7 1.125 sill 0.5
main width 2 garden 2.5 least 2 most 4 two 3.5
wing width 1.5 wider 0.75 out 1.5 more 1.5 lower 0.2
tower pitch 1.25 radius 0.625 wider 0.125 rise 1.5 more 0.75 round 0.2
chimney size 0.3125 0.4375 rise 0.75 most 3 second 0.8 smoke 0.5
dormer often 0.15
dress quoins 0.8 brick-quoins 0.8 shutters 0 boxes 0.6
weight storeys one 0.05 two 0.95
weight plan block 0.55 ell 0.2 tee 0.1 you 0.05 tower 0.1
weight shape gable 0.3 hip 0.45 facing 0.25
weight roof slate 0.1 pantiles 0.9
weight wall timber 0.15 stone 0.35 brick 0.5
weight adds none 0.45 one 0.4 two 0.15
weight door plain 0.2 hood 0.3 canopy 0.5
weight stone-head lintel 0.3 arch 0.7
weight brick-head soldiers 0.2 arch 0.7 lintel 0.1
hall pitch 0.4 tooth 0.6 office 0.6 lean 0.35 entrance 0.6
hall storey 3.5 tall 4.5 bay 1.25
hall arch 0.875 sill 0.625 head 0.5
hall door 1.5 2.5
rampart height 3.5 tall 4.25
rampart tower 1.25 rise 1.5 pitch 1.25
rampart gate 1.5 2.5 above 1.5
module storey 2.5 tall 3.5
end

define architecture boards and porches
note houses of boards with their gables to the street and a porch before the door, under shakes; tall windows with shutters
house pitch 1 eaves 0.1875
house upper 1.75
house window 0.5 0.875 sill 0.625
house full 0.3 pairs 1
upper window 0.5 0.8125
main garden 1.5 least 2.25
behind often 0.3
annex often 0.3
porch width 1.5 out 1.25
turret often 0
dress shutters 0.85 boxes 0.3
weight plan block 0.45 ell 0.3 tee 0.2 you 0.05
weight shape gable 0.2 hip 0.05 facing 0.75
weight roof shakes 0.8 slate 0.2
weight wall timber 0.1 boards 0.9
weight adds none 0.05 one 0.55 two 0.35 three 0.05
weight front mirrored 0.5 aside 0.5
weight door plain 0.5 hood 0.5
hall pitch 0.75 tooth 0.9 office 1 lean 0.5 entrance 1
end

define architecture slate spires
note very steep roofs of slate, towers and turrets under tall thin cones, dormers in rows; narrow windows close together in walls of stone
house pitch 1.6 eaves 0.0625
house upper 1.75
house window 0.4 0.875 sill 0.625
house door 0.75 1.5
house bay 0.875 clear 0.4375 full 0.4 pairs 1
upper window 0.4 0.875 sill 0.375
main least 1.5 most 3.5 two 3
behind often 0.5
annex often 0.3
porch often 0.2
tower pitch 3 radius 0.625 wider 0.125 rise 1.25 more 0.75 round 0.85
tower slit 0.1875 0.875
turret radius 0.4375 wider 0.0625 rise 1
chimney size 0.3125 0.4375 rise 0.625 second 0.6 smoke 0.6
dormer size 0.5 0.5 gap 1.25 most 8 often 1
dress brick-quoins 0.6 courses 0.5 sills 0.6 shutters 0.1 boxes 0.1
parts wing-stone 0.5 annex-boards 0.1 annex-shakes 0 tower-stone 0.9 tower-slate 1
weight storeys one 0.35 two 0.65
weight plan block 0.15 ell 0.2 tee 0.1 you 0.05 tower 0.5
weight shape gable 0.55 hip 0.35 facing 0.1
weight roof slate 1
weight wall timber 0.15 stone 0.6 brick 0.25
weight adds none 0.1 one 0.4 two 0.35 three 0.15
weight door plain 0.4 hood 0.3 canopy 0.3
weight stone-head lintel 0.3 arch 0.7
hall pitch 1 tooth 1.2 office 1.4 lean 0.7 entrance 1.4
rampart thick 1.75 height 3.5 tall 4.25
rampart merlon 0.1875 0.375 step 0.375
rampart tower 1.125 rise 2 pitch 3
rampart gate 1.25 2.25 above 1.75
end

define architecture broad hips
note low wide houses under broad hipped roofs of shallow pitch whose eaves reach far out; wide low windows set far apart; broad low chimneys
house pitch 0.65 eaves 0.375 thick 0.125
house upper 1.5 plinth 0.1875
house window 0.9 0.625
house door 0.9375 1.5
house bay 1.5 clear 0.625 full 0.2 pairs 1
upper window 0.9 0.5625 sill 0.3125
main width 2.25 garden 0 least 3 most 5.5 two 4.5
wing width 2 wider 1.5 out 1.5 more 2 door 0.3 lower 0.7
behind often 0.6
annex often 0.6
porch width 1.5 often 0.9
turret often 0
chimney size 0.625 0.625 rise 0.3125 second 0.5 smoke 0.6
dormer size 0.75 0.4375 gap 2 often 0.1
dress quoins 0.5 brick-quoins 0.2 courses 0.3 shutters 0.5 boxes 0.4
weight storeys one 0.9 two 0.1
weight plan block 0.4 ell 0.3 tee 0.1 you 0.2
weight shape gable 0.1 hip 0.9
weight roof shakes 0.45 slate 0.2 pantiles 0.35
weight wall timber 0.45 stone 0.1 brick 0.2 boards 0.25
weight adds none 0.3 one 0.4 two 0.25 three 0.05
weight door plain 0.5 hood 0.3 canopy 0.2
hall pitch 0.4 tooth 0.6 office 0.5 lean 0.3 entrance 0.5
hall storey 2.75 tall 3.5 bay 1.5
hall arch 1
hall door 2 2
rampart height 2.5 tall 3
rampart merlon 0.5 0.25 step 1
rampart tower 1.75 rise 0.75
rampart gate 2 1.75 above 0.75
module tall 2.75
end

define architecture brick rows
note plain houses of brick, two storeys under slate, their windows close together in even rows; dormers in rows and tall chimneys
house pitch 0.8 eaves 0.0625
house storey 2.125 upper 1.875
house window 0.5 0.9375
house door 0.8125 1.625
house bay 0.875 clear 0.4375 full 0.9 pairs 1
upper window 0.5 0.875 sill 0.5
main garden 0 least 1.75 most 4 two 3.5
annex often 0.6
porch often 0.1
turret often 0
chimney size 0.4375 0.5 rise 0.875 most 4 second 1 smoke 0.8
dormer gap 1.75 most 9 often 0.9
dress quoins 0.2 brick-quoins 0.2 shutters 0 boxes 0.15
weight storeys one 0.1 two 0.9
weight plan block 0.75 ell 0.2 tee 0.05
weight shape gable 0.9 hip 0.1
weight roof slate 0.85 pantiles 0.15
weight wall stone 0.1 brick 0.9
weight adds none 0.6 one 0.35 two 0.05
weight door plain 0.3 hood 0.2 canopy 0.5
weight brick-head soldiers 0.3 arch 0.6 lintel 0.1
end
)SG";
}

}  // namespace spritegen::tiles
