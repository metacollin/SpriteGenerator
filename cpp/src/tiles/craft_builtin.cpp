// Tile generator: the built-in things and crafts (see craft.hpp), as the
// text they are read from. `tilegen craft --print NAME` writes any of them
// out, ready to change and to keep in a file of one's own.
#include "spritegen/tiles/craft.hpp"

namespace spritegen::tiles {

const char* craft_builtin_text() {
    return R"records(# Things and crafts: the built-in records.
#
# A thing is a stack of parts with a dress. Sizes are metres: a tile is a
# metre across and two back. A line that dresses (band, studs, frieze, panel,
# pattern, glow, lugs, mark) dresses the part before it; an arm is held out by
# the part before it, and what `hangs` after it hangs from its end.
#
#   role      container, light, marker or monument: where scenes put it
#   ground    the tiles it stands on, across and back
#   paints    its paint and its trim: what `of paint`, `of trim` and cloth take
#   lean      metres to the east for each metre up
#   group     so many of the stack: in a row, a ring or a cluster
#   part      block, slab, drum, turned, taper, cap, post, legs, cage, frame,
#             ring, board or banner, with its form, its sizes and its material;
#             `aside` so far to the east of the part below, `floats` so far
#             above it
#   at        where up a part: 0 its foot, 1 its top
#   rule      an elementary automaton (0 to 255): the cells of a frieze, a
#             pattern, a glyph or a panel live or not by it, from a start that
#             is its own mirror image unless the line says `free`

# ------------------------------------------------------------ containers --

define object urn
note a turned jar of clay on a low foot: a round belly, a narrow neck and a lip; a band and a frieze of paint, two ears
role container
ground 1 1
paints black white
part drum wide 0.3 tall 0.06 of clay
part turned wide 0.66 tall 0.64 foot 0.4 belly 0.45 neck 0.45 lip 0.5 hollow 0.7 of clay
band at 0.28 tall 0.04 of paint
frieze at 0.6 tall 0.12 rule 90 of trim
lugs handle at 0.82 size 0.14 of clay
end

define object tall jar
note a slender jar of clay with sloping shoulders, a lid and a knob; bands of paint
role container
ground 1 1
paints blue white
part turned wide 0.46 tall 1 foot 0.45 belly 0.62 neck 0.5 lip 0.2 shoulder 0.3 of clay
band at 0.2 tall 0.05 of paint
band at 0.75 tall 0.05 of paint
band at 0.84 tall 0.03 of trim
part slab round wide 0.3 tall 0.04 of clay
part cap finial wide 0.12 tall 0.12 beads 1 of clay
end

define object chest
note a chest of boards bound with iron under a vaulted lid: two sunk panels, studs of brass, rings to carry it by
role container
ground 1 1
paints green ochre
part block wide 0.86 deep 0.5 tall 0.42 of boards
panel panel cell 0.42
band at 0 tall 0.05 of iron
band at 1 tall 0.05 of iron
studs at 0.5 every 0.14 of brass
lugs ring at 0.7 size 0.14 of iron
part cap vault wide 0.86 deep 0.5 tall 0.16 of boards
studs at 0.2 every 0.14 of brass
end

define object basket
note a basket of wicker, wider above and open; its weave by rule 60, its rim and foot bound, two handles
role container
ground 1 1
paints ochre straw
part taper cone wide 0.44 top 0.7 tall 0.5 hollow 0.8 of wicker
pattern rule 60 cell 0.06 free of paint
band at 1 tall 0.06 of trim
band at 0 tall 0.05 of trim
lugs handle at 0.9 size 0.18 of wicker
end

define object tub
note a tub of staves in two iron hoops, open above, a lug on each side
role container
ground 1 1
part drum wide 0.84 tall 0.46 hollow 0.84 of staves
band at 0.15 tall 0.05 of iron
band at 0.8 tall 0.05 of iron
lugs lug at 0.9 size 0.08 of staves
end

define object jar stand
note three jars of clay in a row, each smaller than the last, a band of paint round each
role container
ground 1 1
paints white black
group row count 3 spread 0.31 fall 0.3
part turned wide 0.28 tall 0.5 foot 0.5 belly 0.4 neck 0.4 lip 0.4 hollow 0.6 of clay
band at 0.55 tall 0.04 of paint
end

define object cupboard
note a crate of boards on a trestle: two hatches in its front, a lid on it
role container
ground 1 1
part legs trestle wide 0.66 tall 0.3 thick 0.06 of boards
part block wide 0.7 deep 0.5 tall 0.5 of boards
panel hatch cell 0.35
part slab wide 0.78 deep 0.56 tall 0.05 of boards
end

# ---------------------------------------------------------------- lights --

define object brazier
note a bowl of copper on three legs of iron; a fire burns in it
role light
ground 1 1
part legs count 3 wide 0.6 top 0.3 tall 0.7 of iron
part turned wide 0.6 tall 0.22 foot 0.4 belly 1 hollow 0.85 of copper
glow fire of lamp
end

define object crook lamp
note an iron post on a block of stone that bends over at its top; a lantern hangs from its end under a hood
role light
ground 1 1
part block wide 0.3 tall 0.16 of stone
part post wide 0.08 tall 2.3 of iron
arm crook long 0.5 drop 0.1 rise 0.3 of iron
hangs cap cone wide 0.36 tall 0.12 of iron
hangs cage wide 0.24 tall 0.3 bars 4 of iron
glow pane of lamp
end

define object lantern gate
note two posts and a beam of boards; a lantern of brass hangs from the beam
role light
ground 1 1
part frame wide 0.9 tall 2 thick 0.1 of boards
hangs cap pyramid wide 0.34 tall 0.1 of brass
hangs cage square wide 0.28 tall 0.34 bars 4 of brass
glow pane of lamp
end

define object glow stone
note a shard of glass that glows cyan, on a pedestal of stone
role light
ground 1 1
part block wide 0.5 tall 0.2 of stone
part taper pyramid wide 0.36 top 0.08 tall 0.9 of glass
glow whole of cyan
end

define object light pillar
note a pillar of masonry with a slot of light, under a pyramid
role light
ground 1 1
part slab wide 0.6 tall 0.08 of stone
part block wide 0.44 tall 1.5 of masonry
glow slot at 0.75 tall 0.5 wide 0.1 of amber
part slab wide 0.56 tall 0.06 of stone
part cap pyramid wide 0.5 tall 0.24 of stone
end

define object beacon
note a drum of riveted plates on a base of masonry, under a dome of copper; a band of light round it, louvres below
role light
ground 1 1
part drum wide 0.6 tall 0.24 of masonry
part drum wide 0.5 tall 0.9 of plates
panel louvres rule 150 cell 0.25
studs at 0.08 every 0.1 of brass
glow band at 0.85 tall 0.1 of lime
part cap dome wide 0.56 tall 0.26 of copper
part cap finial wide 0.08 tall 0.2 of brass
end

# --------------------------------------------------------------- markers --

define object milestone
note a stone with a rounded head, three bars cut in its face
role marker
ground 1 1
part block wide 0.44 deep 0.24 tall 0.56 of stone
mark bars of black
part cap vault wide 0.44 deep 0.24 tall 0.12 of stone
end

define object stele
note a slab of stone that tapers, on a base; a glyph of rule 150 on its face, a frieze at its foot
role marker
ground 1 1
part slab wide 0.7 deep 0.4 tall 0.1 of masonry
part taper pyramid wide 0.56 deep 0.2 top 0.44 tall 1.5 of stone
mark glyph rule 150 cells 7 of red
frieze at 0.06 tall 0.12 of black
end

define object totem
note blocks and drums of boards piled up, each with a frieze of paint; a cone on top
role marker
ground 1 1
paints red blue
part block wide 0.4 tall 0.5 of boards
frieze at 0.5 tall 0.2 cell 0.07 of paint
part drum wide 0.46 tall 0.4 of boards
frieze at 0.5 tall 0.14 rule 150 cell 0.07 of trim
part block wide 0.36 tall 0.44 of boards
frieze at 0.5 tall 0.2 cell 0.07 of paint
part drum wide 0.5 tall 0.12 of boards
part cap cone wide 0.4 tall 0.36 of boards
band at 0.1 tall 0.05 of trim
end

define object cairn
note five boulders heaped in a cluster, a smaller stone on each
role marker
ground 1 1
group cluster count 5 spread 0.26 fall 0.55
part turned wide 0.42 tall 0.3 foot 0.75 belly 0.4 neck 0.5 lip 0 shoulder 0.2 of stone
part turned wide 0.26 tall 0.18 foot 0.7 neck 0.4 lip 0 of stone
end

define object banner pole
note a pole with a finial of brass; a banner of cloth hangs along its arm, cut in points, a pattern of rule 90 on it
role marker
ground 1 1
paints red white
part post wide 0.07 tall 2.5 of boards
arm straight long 0.5 drop 0 at 0.95 along 0.5 thick 0.04 of boards
hangs banner points wide 0.44 tall 1 of cloth
pattern cell 0.07 of trim
part cap finial wide 0.14 tall 0.2 of brass
end

define object hanging sign
note a post on a block with a bracket of iron; a board hangs from it, an arrow on the board
role marker
ground 1 1
part block wide 0.24 tall 0.12 of stone
part post square wide 0.1 tall 2 of boards
arm bracket long 0.6 drop 0.06 at 0.95 along 0.55 of iron
hangs board wide 0.5 tall 0.3 of boards
mark arrow of black
end

# ------------------------------------------------------------- monuments --

define object obelisk
note an obelisk of stone on two steps and a pedestal with a sunk panel; its point of brass
role monument
ground 1 1
part slab wide 0.96 tall 0.1 of masonry
part slab wide 0.76 tall 0.1 of masonry
part block wide 0.5 tall 0.4 of stone
panel panel cell 0.4
part taper pyramid wide 0.38 top 0.2 tall 2.4 of stone
part cap pyramid wide 0.2 tall 0.2 of brass
end

define object forms
note a stack of forms on a pedestal: a turned bead of copper, a block and a cone of brass
role monument
ground 1 1
part block wide 0.56 tall 0.5 of masonry
part turned wide 0.5 tall 0.44 foot 0.3 belly 0.5 neck 0.3 lip 0 of copper
part block wide 0.3 tall 0.3 of stone
part cap cone wide 0.4 tall 0.5 of brass
end

define object standing ring
note a ring of stone that stands upright on a plinth of three stones
role monument
ground 1 1
part block wide 0.7 deep 0.4 tall 0.24 of stone
panel seam cell 0.23
part ring wide 1.3 thick 0.2 deep 0.16 of stone
end

define object hover stone
note a boulder that floats over its pedestal; a band of light round the pedestal's head
role monument
ground 1 1
part taper cone wide 0.6 top 0.4 tall 0.5 of stone
glow band at 0.9 tall 0.06 of cyan
part turned wide 0.7 tall 0.56 foot 0.4 belly 0.5 neck 0.3 lip 0 shoulder 0.2 floats 0.3 of stone
end

define object leaning stack
note blocks and drums of stone piled askew, each a step aside from the one below: the stack leans to the east
role monument
ground 1 1
lean 0.22
part block wide 0.6 tall 0.4 of masonry
part drum wide 0.5 tall 0.36 aside 0.05 of stone
part block wide 0.46 tall 0.36 aside -0.06 of masonry
part drum wide 0.4 tall 0.3 aside 0.05 of stone
part block wide 0.3 tall 0.3 aside -0.04 of masonry
end

define object well
note a well: a ring of masonry, open above; a frame of boards over it, a bucket on its rope
role monument
ground 1 1
part drum wide 0.9 tall 0.45 hollow 0.8 of masonry
part frame wide 0.9 tall 1 of boards
hangs drum wide 0.2 tall 0.2 hollow 0.7 of staves
end

define object bell arch
note an arch of stone on a step; a bell of brass hangs in it
role monument
ground 1 1
part slab wide 0.96 deep 0.4 tall 0.1 of masonry
part frame arch wide 0.8 tall 1.7 thick 0.14 of stone
hangs turned wide 0.34 tall 0.36 foot 1 belly 0.1 neck 0.3 lip 0 shoulder 0.3 of brass
end

define object stone circle
note seven stones that stand in a ring on two tiles, each of another height
role monument
ground 2 1
group ring count 7 spread 0.72 fall 0.35
part turned wide 0.3 tall 1 foot 0.7 belly 0.4 neck 0.5 lip 0 shoulder 0.3 of stone
end

# ------------------------------------------------------ more things --
#
# Things that are not one small stack: broad and massive, of several stacks
# on one base, that fork and are joined, with limbs that bend and curl and end
# in tips, that move in the loop; of the parts that are not boxes, drums and
# turnings: wheels, basins, drums that lie, horns, tusks, bones, shells,
# crystals, coils, nets, sails, awnings, plates and masks, piles, flames,
# sparks, orbs, dishes and desks.
#
#   stack     a stack of its own, so far east (at) and south (back) of the
#             middle of the ground: the parts after it stand on it
#   holds     a part inside the part before it (glass shows it)
#   fork      the parts after it stand two to five times side by side on the
#             part before it (the western ones mirrored)
#   join      a beam, an arch, a chain, cloth, a rope, a net or a board from
#             each stack, member or branch to the next; what hangs after it
#             hangs from each span
#   branch    an arm from the arm before it; tip: what the arm before ends in
#   moves     turn, bob, swing, flicker, pulse, drip, pour, smoke, steam,
#             wave or arcs: the part before it in the loop of eight frames

define object nautilus
note a spiral shell of plaster on a low slab of stone, a band of paint where it turns
role container
paints ochre black
part slab round wide 0.6 tall 0.06 of stone
part shell spiral wide 0.7 tall 0.62 turns 3 of plaster
band at 0.3 tall 0.04 of paint
end

define object scallop pair
note two fan shells of bloom on a slab, side by side: two stacks on one base
role container
part slab wide 0.9 deep 0.5 tall 0.06 of stone
stack at -0.2 back 0 on 1
part shell fan wide 0.36 tall 0.34 ribs 9 of bloom
stack at 0.22 back 0.05 on 1
part shell cone wide 0.24 tall 0.32 turns 3 of plaster
end

define object cauldron
note a cauldron of iron on three legs over a fire; a green brew in it that steams
role container
paints green black
stack at 0 back 0
part flame wide 0.24 tall 0.18 of lamp
stack at 0 back 0
part legs count 3 wide 0.7 top 0.5 tall 0.34 thick 0.04 of iron
part turned wide 0.6 tall 0.42 foot 0.5 belly 0.7 neck 0.75 lip 0.1 hollow 0.85 of iron
liquid ripple level 0.9 of leaf
moves steam
lugs ring at 0.8 size 0.12 of iron
end

define object goods heap
note goods heaped by a sandpile: balls of clay, a barrel that lies on a trestle beside them, and a crate of boards strapped with iron
role container
ground 2 1
stack at -0.5 back 0.1
part pile balls wide 0.7 tall 0.36 size 0.12 of clay
stack at 0.1 back -0.1
part legs trestle wide 0.5 top 0.5 tall 0.16 thick 0.04 of boards
part lying barrel wide 0.5 tall 0.34 of staves
band at 0.18 tall 0.05 of iron
band at 0.82 tall 0.05 of iron
stack at 0.6 back 0.15
part block wide 0.4 tall 0.4 of boards
panel straps cell 0.3
end

define object amphora rack
note two posts and a beam, three amphorae that hang along it on ropes; the beam's ends turned
role container
ground 2 1
group row count 2 spread 1.3
part block wide 0.2 tall 0.1 of stone
part post wide 0.08 tall 1.3 of boards
join beam at 1 thick 0.06 of boards
hangs turned wide 0.2 tall 0.42 foot 0.2 belly 0.45 neck 0.25 lip 0.4 along 0.25 of clay
hangs turned wide 0.2 tall 0.42 foot 0.2 belly 0.45 neck 0.25 lip 0.4 along 0.5 of clay
band at 0.6 tall 0.04 of paint
hangs turned wide 0.2 tall 0.42 foot 0.2 belly 0.45 neck 0.25 lip 0.4 along 0.75 of clay
moves swing amount 0.04
end

define object strange pot
note a squat pot of clay with handles; a corkscrew grows in it
role container
paints blue white
part turned wide 0.5 tall 0.34 foot 0.6 belly 0.5 neck 0.7 lip 0.2 hollow 0.8 of clay
pattern rule 0 cell 0.05 states 4 steps 6 start 7 faces 1 of paint
lugs handle at 0.7 size 0.12 of clay
plant corkscrew
end

define object specimen jar
note a jar of glass on a brass foot: it holds an orb that glows, in water to its shoulder
role light
part drum wide 0.36 tall 0.08 of brass
part turned wide 0.44 tall 0.6 foot 0.6 belly 0.5 neck 0.45 lip 0.1 of glass
liquid still level 0.55 of water
holds orb wide 0.18 of brass
glow whole of crimson
part cap finial wide 0.16 tall 0.14 beads 2 of brass
end

define object crystal cage
note a square cage of iron on a plinth: a crystal grows in it and glows, pulsing in the loop
role light
part block wide 0.4 tall 0.2 of masonry
part cage square wide 0.36 tall 0.6 bars 8 of iron
holds crystal cluster wide 0.16 tall 0.42 count 4 facets 6 of ice
glow whole of cyan
moves pulse
part cap pyramid wide 0.42 tall 0.14 of iron
end

define object candelabrum
note a stand of brass that forks into three, a candle on each; the outer ones lower
role light
part slab round wide 0.4 tall 0.06 of brass
part post wide 0.06 tall 0.9 of brass
part slab round wide 0.16 tall 0.04 of brass
fork row count 3 spread 0.2 fall 0.3
part post wide 0.05 tall 0.3 of brass
part drum wide 0.12 tall 0.05 hollow 0.6 of brass
part drum wide 0.06 tall 0.16 of white
part flame wide 0.08 tall 0.12 of lamp
moves flicker
end

define object lantern string
note lanterns on a rope between two poles, each on its own drop along it
role light
ground 2 1
group row count 2 spread 1.5
part post wide 0.07 tall 2 of boards
part cap finial wide 0.12 tall 0.12 of brass
join rope at 0.95 sag 0.35 thick 0.03 of sack
hangs cage wide 0.14 tall 0.18 along 0.25 of brass
glow pane of amber
hangs cage wide 0.14 tall 0.18 along 0.5 of brass
glow pane of lamp
hangs orb wide 0.14 along 0.75 of glass
glow whole of lime
end

define object torch post
note a bone driven into the ground with a curled iron arm; a hook at its end, and a flame on the bone
role light
part bone wide 0.14 tall 1.3 of bone
arm curl east long 0.4 turns 1.2 at 0.8 thick 0.03 of iron
tip hook size 0.1 of iron
part flame wide 0.14 tall 0.24 of lamp
end

define object ram skull
note a block of stone, and on it two horns that curl apart: a fork whose western branch is its mirror image
role marker
part block wide 0.5 deep 0.3 tall 0.3 of stone
mark glyph rule 30 cells 5 faces 2 relief 1 of black
fork row count 2 spread 0.2
part horn spiral wide 0.12 tall 0.9 bend 0.5 of bone
end

define object mask post
note a mask on a post: cut where a life-like automaton lives, its rim in relief
role marker
paints red black
part post square wide 0.1 tall 1.2 of boards
part plate mask wide 0.6 tall 0.7 deep 0.05 of paint
pattern born 8 survive 12 steps 3 cell 0.07 relief 1 of trim
end

define object prayer flags
note three poles in a row and flags on cloth that sags between them, waving in the loop
role marker
ground 3 1
paints red blue
group row count 3 spread 1.2
part post wide 0.06 tall 1.8 of boards
join cloth at 0.95 sag 0.5 thick 0.02 flags 6 tall 0.08 of sack
end

define object signpost
note a post with four arms, to every side, a board at the end of each with an arrow
role marker
part block wide 0.24 tall 0.12 of stone
part post square wide 0.1 tall 1.9 of boards
arm straight east long 0.35 drop 0 at 0.95 along 0.6 thick 0.04 of boards
hangs board wide 0.3 tall 0.12 of boards
mark arrow east of black
arm straight west long 0.35 drop 0 at 0.8 along 0.6 thick 0.04 of boards
hangs board wide 0.3 tall 0.12 of boards
mark arrow west of black
arm straight south long 0.3 drop 0 at 0.65 along 0.6 thick 0.04 of boards
hangs board wide 0.26 tall 0.12 of boards
mark bars count 2 of black
arm straight north long 0.3 drop 0 at 0.5 along 0.6 thick 0.04 of boards
hangs board wide 0.26 tall 0.12 of boards
end

define object web gate
note two tusks that lean over, a web between them; a spark caught in it
role marker
ground 2 1
stack at -0.45
part tusk wide 0.16 tall 1.6 bend 0.4 way 1 of bone
stack at 0.45
part tusk wide 0.16 tall 1.6 bend 0.4 way -1 of bone
join net at 0.7 sag 0.2 thick 0.02 tall 0.8 of white
hangs spark wide 0.12 points 8 of cyan
end

define object wind wheel
note a pole, and a wheel of four cloth vanes on it that turns in the wind
role marker
paints white red
part block wide 0.3 tall 0.14 of stone
part post wide 0.08 tall 1.5 of iron
part wheel vanes wide 0.8 deep 0.04 spokes 4 hub 0.1 of cloth
moves turn speed 1
end

define object fountain
note a basin of stone with a column in it; water pours from the bowl on the column into the basin, and rings run across it
role monument
ground 2 2
part basin wide 1.6 deep 1.6 tall 0.3 rim 0.1 of stone
liquid ripple level 0.85 of water
part drum wide 0.2 tall 0.9 of stone
part turned wide 0.6 tall 0.14 foot 0.3 belly 1 hollow 0.8 of stone
liquid still of water
moves pour
end

define object kiln
note a kiln of brick: a drum under a dome, its door aglow, smoke from its chimney
role monument
ground 2 1
part drum wide 1.2 tall 0.6 of brick
glow slot at 0 tall 0.36 wide 0.3 of lamp
part cap dome wide 1.2 tall 0.6 of brick
part drum wide 0.2 tall 0.4 of brick
moves smoke
end

define object boulder door
note a great boulder with a door in it, and a light in the door's window
role monument
ground 3 2
part turned wide 2.6 tall 1.5 foot 0.85 belly 0.4 neck 0.5 lip 0 shoulder 0.15 of stone
panel hatch cell 0.6
glow pane at 0.3 tall 0.2 wide 0.15 of amber
end

define object great wheel
note a great spoked wheel on a stone plinth, that turns once round in the loop
role monument
ground 2 1
part block wide 1.4 deep 0.5 tall 0.3 of masonry
panel seam cell 0.35
part wheel wide 2 thick 0.1 deep 0.16 spokes 8 hub 0.2 of boards
moves turn
end

define object orrery
note an orb of glass on a post of brass, a ring that lies round it and turns, three small orbs on the ring's arms
role monument
part drum wide 0.6 tall 0.14 of brass
part post wide 0.08 tall 1 of brass
arm straight both long 0.45 drop 0.04 at 0.7 thick 0.03 of brass
tip knob size 0.12 of copper
part wheel spoked wide 1 flat 1 deep 0.04 spokes 3 thick 0.04 of brass
moves turn speed 2
part orb wide 0.4 floats 0.06 of glass
glow whole of amber
end

define object crystal spire
note crystals that grow from a cluster on three steps, the tallest a shard that leans; they glow
role monument
part slab wide 0.96 tall 0.08 of masonry
part slab wide 0.8 tall 0.08 of masonry
part slab wide 0.64 tall 0.08 of masonry
part crystal cluster wide 0.3 tall 1.8 facets 5 count 5 of ice
glow whole of cyan
end

define object tree of lights
note a trunk of iron that forks in two, then in two again: an orb at the end of each branch
role monument
part block wide 0.5 tall 0.16 of stone
part post wide 0.12 tall 0.9 of iron
fork ring count 3 spread 0.3
part post wide 0.07 tall 0.5 of iron
fork row count 2 spread 0.14
part post wide 0.05 tall 0.3 of iron
part orb wide 0.12 of glass
glow whole of lime
end

define object brass engine
note a bed of stone, a cylinder of brass that lies on it and steams, and a flywheel that turns: two stacks on one base
role machinery
ground 2 1
takes pipe
stack at -0.4 back 0
part block wide 0.9 deep 0.5 tall 0.24 of stone
part lying wide 0.8 tall 0.36 of brass
band at 0.1 tall 0.05 of copper
band at 0.9 tall 0.05 of copper
gauge at 0.5 size 0.14 of copper
part drum wide 0.06 tall 0.1 of brass
moves steam
stack at 0.55 back 0.1
part wheel wide 0.9 thick 0.07 deep 0.1 spokes 5 of brass
moves turn
end

define object windmill
note a tower of boards under a cap, and four sails of cloth on its front that turn
role machinery
paints white red
part block wide 0.6 tall 0.4 of masonry
part taper cone wide 0.5 top 0.3 tall 1.4 of boards
part cap cone wide 0.4 tall 0.3 of slate
part wheel vanes wide 1.5 deep 0.04 spokes 4 hub 0.12 floats 0.02 toward 0.2 of cloth
moves turn speed 1 way -1
end

define object copper still
note a pot of copper under a dome, a crook of pipe from it to a coil: two stacks; the coil drips into a basin
role vessel
ground 2 1
takes pipe
stack at -0.4
part turned wide 0.6 tall 0.6 foot 0.5 belly 0.5 neck 0.4 lip 0 of copper
part cap dome wide 0.3 tall 0.16 of copper
arm crook east long 0.7 rise 0.25 thick 0.04 of copper
stack at 0.45 back 0.1
part basin wide 0.4 tall 0.1 of stone
liquid still of water
part coil wide 0.3 tall 0.5 turns 6 thick 0.03 of copper
moves drip
end

define object steam boiler
note a firebox of brick, a drum of plates that lies on it with a gauge, a valve that lets off steam; a chimney that smokes
role vessel
ground 3 1
takes pipe
stack at -0.3
part block wide 1.6 deep 0.8 tall 0.5 of brick
glow pane at 0.3 tall 0.2 wide 0.24 of lamp
part lying wide 1.6 tall 0.8 of plates
band at 0.1 tall 0.06 of iron
band at 0.9 tall 0.06 of iron
gauge at 0.6 size 0.2 of brass
part drum wide 0.08 tall 0.12 of brass
moves steam
stack at 1.15 back -0.1
part drum wide 0.24 tall 2.6 of iron
moves smoke
end

define object dish mast
note a lattice of four legs, a dish on it tilted to the south, a light at its top that pulses
role instrument
part legs count 4 wide 0.7 top 0.1 tall 2 thick 0.03 of iron
part dish wide 0.9 deep 0.12 tilt 0.6 of plates
part spark wide 0.12 points 4 of crimson
moves pulse
end

define object arc coil
note a drum, a coil of copper wire on it, and on that a ball: arcs leap from it in the loop
role instrument
takes conduit
part drum wide 0.6 tall 0.3 of hull
part coil wide 0.4 tall 0.8 turns 10 thick 0.03 of copper
part orb wide 0.4 of steel
moves arcs
glow band at 0.5 of cyan
end

define object console desk
note a desk whose slope holds a screen of lines and two rows of keys; a bank of lights beside it
role instrument
ground 2 1
takes conduit
stack at -0.25
part desk wide 1.2 deep 0.8 tall 0.6 back 1.2 of hull
screen text at 0.75 wide 0.8 tall 0.5 of cyan
keys rows 2 at 0.05 of amber
stack at 0.75 back -0.1
part block wide 0.4 deep 0.4 tall 1.6 of hull
bank rows 10 rule 110 at 0.6 wide 0.7 of lime
end

define object hand cart
note a box of boards on two wheels, its shafts held out to the south, goods heaped in it
role cart
ground 2 1
stack at -0.55 back 0.2
part wheel wide 0.6 thick 0.06 deep 0.06 spokes 8 of boards
stack at 0.55 back 0.2
part wheel wide 0.6 thick 0.06 deep 0.06 spokes 8 of boards
stack at 0 back 0
part post square wide 0.06 tall 0.3 of boards
part block wide 1.3 deep 0.6 tall 0.36 of boards
panel battens cell 0.36
arm straight south long 0.5 at 0.2 thick 0.04 of boards
part pile sacks wide 1 deep 0.4 tall 0.3 size 0.2 of sack
end

define object market stall
note a counter under an awning of two paints in stripes, crates heaped on it; the awning sways
role cart
ground 2 2
paints red white
stack at 0 back 0
part block wide 1.4 deep 0.6 tall 0.5 of boards
part pile crates wide 1 deep 0.4 tall 0.3 size 0.22 of boards
stack at 0 back 0
part awning wide 1.7 deep 1.4 tall 1.3 slope 0.4 of cloth
moves wave
end

define object sledge
note a sledge on two runners that lie, a load of logs heaped by growth, a sail on a mast
role cart
ground 2 1
stack at 0 back -0.2
part lying capsule wide 1.6 tall 0.06 of boards
stack at 0 back 0.2
part lying capsule wide 1.6 tall 0.06 of boards
stack at 0 back 0
part slab wide 1.4 deep 0.5 tall 0.08 of boards
part pile logs wide 1.1 deep 0.4 tall 0.36 size 0.16 lay 1 of boards
stack at 0.6 back 0
part post wide 0.06 tall 1.6 of boards
arm straight west long 0.05 drop 0 at 1 thick 0.03 of boards
hangs sail square wide 0.6 tall 0.9 belly 0.3 of cloth
end

define object bone arch
note two piers of stacked bones, an arch between them, a mask of shell hanging in it
role monument
ground 2 1
group row count 2 spread 1.2
part bone lying wide 0.16 tall 0.5 of bone
part bone lying wide 0.16 tall 0.44 of bone
part bone lying wide 0.16 tall 0.38 of bone
part block wide 0.2 tall 0.8 of plaster
join arch at 1 thick 0.08 of bone
hangs plate mask wide 0.3 tall 0.34 of plaster
pattern born 8 survive 12 steps 2 cell 0.05 of black
end

define object pillar grid
note nine pillars in a grid on a ground of three tiles by two, each a little smaller than the last; chains between them
role monument
ground 3 2
group grid count 9 spread 0.8 fall 0.4
part block wide 0.24 tall 1 of stone
part cap pyramid wide 0.28 tall 0.16 of stone
end

define object spiral of stones
note stones laid on an open spiral, and the cells of rule 90 in a second group nearby: two ways to lay a group
role marker
ground 2 2
group spiral count 8 spread 0.8 fall 0.5 turn 0.6
part turned wide 0.24 tall 0.4 foot 0.7 belly 0.4 neck 0.5 lip 0 shoulder 0.2 of stone
end

define object cell posts
note posts where the cells of an elementary automaton live: an automaton lays out the group
role marker
ground 2 1
group cells count 6 spread 0.3 rule 90 start 5
part post square wide 0.08 tall 0.8 of boards
part cap finial wide 0.1 tall 0.1 of brass
end

define object bell frame
note a frame with a bell that swings, a rope that hangs from it; its posts lean
role monument
lean -0.04 -0.04
part slab wide 1 tall 0.08 of stone
part frame wide 0.9 tall 1.6 thick 0.08 of boards
hangs turned wide 0.34 tall 0.36 foot 1 belly 0.1 neck 0.3 lip 0 shoulder 0.3 of brass
moves swing amount 0.06
end

define object shield wall
note shields on three posts, painted by a cyclic automaton, a branch on one with a fork at its end
role marker
ground 2 1
paints red ochre
stack at -0.6
part post wide 0.06 tall 1.1 of boards
part plate shield wide 0.36 tall 0.42 of paint
pattern states 5 steps 8 start 11 cell 0.05 of trim
stack at 0
part post wide 0.06 tall 1.2 of boards
part plate round wide 0.4 tall 0.4 of brass
pattern rule 54 cell 0.06 relief -1 of trim
arm bracket west long 0.3 at 0.6 of iron
tip claw size 0.08 of iron
branch bend north long 0.2 at 0.6 bend 0.3 of iron
tip fork size 0.1 of iron
stack at 0.6
part post wide 0.06 tall 1 of boards
part plate oval wide 0.34 tall 0.46 of paint
mark glyph rule 150 cells 5 faces 0 of trim
end

define object cistern
note a square basin on a plinth, filled with oil of amber light; it drips from its lip into a square pan, and has a ladder and a rail
role vessel
takes pipe
part block wide 0.8 tall 0.2 of masonry
part basin square wide 0.76 tall 0.7 rim 0.06 of plates
liquid still level 0.9 of amber
ladder of iron
rail tall 0.14 posts 8 of iron
moves drip
end

define object marker stone
note a standing stone with a glyph on its top and on its front, cut in, and a ring that hangs from its side; it bobs on the air
role marker
part slab wide 0.5 tall 0.06 of stone
part block wide 0.36 deep 0.3 tall 0.9 floats 0.08 of stone
mark glyph rule 105 cells 5 faces 2 relief -1 of black
lugs ring east at 0.5 size 0.14 of iron
moves bob amount 0.04
end

define object sun disc
note a disc of brass on a forked stand of three, square; a screen that traces, under it
role instrument
part legs count 3 wide 0.5 top 0.2 tall 0.5 of iron
part plate square wide 0.5 tall 0.5 deep 0.06 of brass
screen trace at 0.5 wide 0.9 tall 0.8 of lime
end

define object waterwheel
note a wheel of boards on a trough of water, solid, turning; a pipe of copper over it pours into the trough
role machinery
ground 2 1
stack at 0 back 0
part basin square wide 1.4 deep 0.5 tall 0.2 rim 0.04 of boards
liquid ripple of water
stack at 0 back 0
part wheel solid wide 1 deep 0.2 hub 0.2 of boards
moves turn way -1
stack at 0.7 back -0.1
part post wide 0.08 tall 1.2 of copper
arm straight west long 0.3 at 1 thick 0.05 of copper
part turned wide 0.12 tall 0.06 belly 1 hollow 0.6 of copper
moves pour
end

define object made boiler
note the hand-made boiler, made in copper, its paints green and white, its fire lime
role vessel
ground 3 1
paints green white
made boiler of copper
glow whole of lime
end

define object made machine
note the hand-made machine in a grammar of its own: upright drums, dishes and wheels on top, not mirrored, three lights and a core
role machinery
ground 2 1
paints blue red
made machine of plates
machine volumes box 1 upright 3 lying 0
machine tops none 0 dome 1 dish 2 wheel 2
machine shape mirror 0 tall 1.3 sides 0.8
machine faces rule 30 cell 0.25 free
machine lights count 3 core 1 of crimson
machine pipes count 2
machine turns wheel 1 fan 1
glow whole of crimson
end

define object net rack
note two posts with a board between them, a net hung from it to dry
role container
ground 2 1
paints blue white
stack at -0.6
part post square wide 0.1 tall 1.3 of boards
stack at 0.6
part post square wide 0.1 tall 1.3 of boards
join board at 0.96 thick 0.06 tall 0.08 of boards
hangs net wide 0.9 tall 0.8 cell 0.1 of sack
end

define object chain posts
note a row of three bollards with chains between them, sagging
role marker
ground 2 1
paints red white
group row count 3 spread 0.75
part drum wide 0.16 tall 0.7 of iron
band at 0.85 tall 0.06 of paint
part cap dome wide 0.18 tall 0.08 of iron
join chain at 0.8 sag 0.5 thick 0.04 of iron
end

define object hall tree
note a post with an arm bent twice and branches of every kind off it, rings and lanterns at their ends
role light
ground 1 1
paints green black
part slab round wide 0.5 tall 0.06 of stone
part post wide 0.08 tall 1.9 of iron
arm bend east long 0.45 rise 0.25 at 0.92 of iron
hangs cage wide 0.14 tall 0.2 of brass
glow pane of lamp
moves flicker speed 2
branch straight west long 0.2 at 0.4 of iron
tip ring size 0.12 of brass
branch bracket north long 0.25 at 0.6 of iron
branch crook east long 0.2 rise 0.1 at 0.3 of iron
hangs orb wide 0.1 of glass
glow whole of lamp
branch curl south long 0.2 turns 0.75 at 0.8 of iron
tip knob size 0.08 of brass
end

define object signal desk
note a desk of hull plate whose screens show a grid and a trace, its keys before them
role instrument
ground 1 1
paints blue white
part desk wide 0.8 deep 0.5 tall 0.75 back 0.3 of hull
screen grid at 0.6 wide 0.7 tall 0.5 of lime
keys at 0.2 rows 2 of amber
end

# ---------------------------------------------------------------- crafts --
#
# A craft is the way one world makes its things. Each line may be left out.
#
#   materials, parts, feet, caps, glows, arms, layouts, panels, lugs
#             what it takes, each with how often it takes it
#   containers, lights, markers, monuments
#             what its things of each role are, each with how often:
#             containers  jar, stand, pile, hung, tub
#             lights      fire, cage, slot, band, glass, pane
#             markers     board, banner, glyph, frieze, bare
#             monuments   spire, forms, ring, hover, henge, head, gate
#   curve     the curve of what it turns (the keys of a turned part)
#   slender   0 squat and as broad as its ground, 1 thin as a needle
#   size      0 small, 1 as large as a map can place
#   stack     the parts of a stack, from so many to so many
#   bands, groups, lamps
#             the bands of a thing, how many of a stack stand together, the
#             lights of a light: from so many to so many
#   studs, hollow, pattern, lit
#             how often (0 never, 1 always) a part has studs, a round part is
#             open above, a part has a pattern all over, a thing that is no
#             light glows as well
#   frieze    the automaton of its friezes, glyphs and patterns, `free` if
#             they do not start from a mirror image, and the roles whose
#             things have a frieze
#   off       how far its stacks lean, how often a part steps aside, how
#             often one floats
#   paints    its paint and its trim

define craft plain
note the hand-made crates, barrels, lamps and signs, as they are
end

define craft turned clay
note squat pots of clay with bands and friezes of paint, in stands of two and three; fires in bowls; steles and totems
materials clay 5 stone 1.5
parts drum 2 turned 6 taper 1
feet none 2 plinth 1 drum 2
caps none 3 lid 2 finial 1
containers jar 4 pile 1 tub 2
lights fire 3 slot 1
markers glyph 2 frieze 2 bare 1
monuments spire 1 forms 2 head 1
glows lamp 1
arms none 1
layouts row 2 cluster 1
lugs none 2 handle 3
curve foot 0.45 belly 0.45 neck 0.5 lip 0.4 waist 0 shoulder 0.5
slender 0.25
size 0.5
stack 1 3
bands 1 3
groups 1 3
lamps 1 1
studs 0
hollow 0.6
pattern 0
frieze 90 on container marker
off lean 0 aside 0 floats 0
machinery mill 2 press 1
vessels vat 2 kettle 2
instruments dial 2 lens 1
carts barrow 2 stall 1
tips none 2 knob 1
joins none 2 chain 1
motions none 3 pour 1 drip 1
liquids water 2 leaf 1
habits potted 0.2 stacks 0.2 moving 0.3
paints ochre red
end

define craft cut stone
note blocks, tapers and pyramids of stone on steps; slots of amber light; steles with glyphs of rule 150; spires
materials stone 4 masonry 3
parts block 4 slab 1.5 taper 4
feet plinth 2 steps 3
caps none 1 pyramid 3
containers jar 2 pile 1 tub 1
lights slot 3 pane 1
markers glyph 3 frieze 1 bare 1
monuments spire 3 forms 2 henge 1
glows amber 1
arms none 1
layouts row 1 ring 1
panels none 2 panel 2 seam 1
lugs none 1
curve foot 0.8 belly 0.3 neck 0.7 lip 0 waist 0 shoulder 0.8
slender 0.45
size 0.65
stack 2 5
bands 0 1
groups 1 1
lamps 1 2
studs 0
hollow 0
pattern 0
frieze 150 on marker monument
off lean 0 aside 0 floats 0
machinery press 2 grammar 1
vessels cistern 2 boiler 1
instruments dial 2 console 1
carts sledge 2
joins none 2 beam 1 arch 1
motions none 4 smoke 1
habits stacks 0.3 moving 0.2
volumes box 3
tops housing 2 none 1
machine mirror 1 tall 0.8 wide 0.9 deep 0.9 sides 0.8 plinth 1 lights 0 pipes 0 turns 0
paints black white
end

define craft wicker and poles
note baskets of wicker on legs and on brackets, poles and frames of boards, banners of cloth; lanterns that hang
materials boards 2.5 staves 1 wicker 4 cloth 1
parts drum 2 taper 3 post 3 frame 1.5 board 0.5 banner 1
feet none 1 legs 2 trestle 1
caps none 3 lid 1 cone 1
containers jar 1 stand 3 hung 2
lights fire 1 cage 3
markers board 1 banner 3
monuments head 1 gate 3
glows lamp 1
arms none 1 straight 2 bracket 2
layouts row 1 cluster 1
panels none 1
lugs none 1 handle 2
curve foot 0.6 belly 0.8 neck 0.8 lip 0.2 waist 0 shoulder 0.3
slender 0.55
size 0.5
stack 2 4
bands 0 2
groups 1 2
lamps 1 2
studs 0
hollow 0.8
pattern 0.6
frieze 60 free on container
off lean 0.06 aside 0 floats 0
machinery loom 2 crane 2
vessels vat 1 kettle 2
instruments antenna 2 lens 1
carts barrow 2 litter 1
tips none 1 hook 2
joins rope 2 none 1
motions swing 2 wave 2 none 1
limbs branch 0.2 tip 0.5 along 0.6
habits stacks 0.3 moving 0.5
paints green straw
end

define craft iron and glass
note thin posts of wrought iron with crooks and finials; cages, and globes of glass that glow; rings on posts
materials iron 5 brass 1 glass 2
parts turned 1 post 4 legs 1 cage 3 ring 1
feet plinth 1 legs 2
caps none 1 cone 1 finial 3
containers jar 1 stand 2 hung 2
lights cage 3 glass 2
markers board 2 glyph 1 bare 1
monuments spire 1 ring 2 head 2
glows lamp 2 bulb 1
arms none 1 bracket 1 crook 3
layouts ring 1
panels none 1
lugs none 2 ring 1
curve foot 0.2 belly 0.5 neck 0.15 lip 0.6 waist 0 shoulder 0.4
slender 0.8
size 0.6
stack 2 5
bands 0 2
groups 1 1
lamps 1 3
studs 0.2
hollow 0.2
pattern 0
frieze 54 on marker
off lean 0 aside 0 floats 0
machinery grammar 2 crane 1
vessels tank 2 still 1
instruments antenna 2 lens 2 beacon 1
carts cart 1
tips ring 2 hook 1
forks none 2 ring 1
joins chain 2 none 1
motions flicker 2 pulse 1 none 1
liquids amber 1
limbs branch 0.3 tip 0.7 along 0.4
habits stacks 0.2 moving 0.5
volumes upright 2 box 1
tops dish 2 cone 1
machine mirror 1 tall 1.4 wide 0.6 deep 0.7 sides 0.4 plinth 0.3 lights 2 pipes 1 turns 0
paints black white
end

define craft copper and domes
note drums of riveted plates and copper under domes; studs and seams; bands of cold light; totems
materials plates 3 copper 4 brass 1
parts slab 1 drum 5 turned 1
feet plinth 1 drum 2
caps none 1 dome 5
containers jar 3 pile 1 tub 1
lights slot 1 band 3 pane 1
markers glyph 1 frieze 2 bare 1
monuments spire 1 forms 2 head 1
glows cyan 2 lime 1
arms none 1
layouts row 1 ring 1
panels none 1 louvres 2 hatch 1 seam 2
lugs none 2 lug 1
curve foot 0.7 belly 0.5 neck 0.6 lip 0.1 waist 0.3 shoulder 0.5
slender 0.35
size 0.55
stack 2 4
bands 1 3
groups 1 1
lamps 1 3
studs 0.7
hollow 0.1
pattern 0
frieze 110 free on container light
off lean 0 aside 0 floats 0
machinery grammar 3 engine 1
vessels boiler 2 tank 2
instruments coil 2 console 1 rack 1
carts wagon 1
joins none 2 beam 1
motions steam 2 turn 1 none 1
habits stacks 0.3 moving 0.5
volumes upright 2 lying 1
tops dome 3 stack 1
machine mirror 1 tall 1 wide 0.8 deep 0.8 sides 0.6 plinth 0.5 lights 1 pipes 2 turns 0.2
paints blue white
end

define craft cloth and beads
note banners and hangings of dyed cloth on poles of beads turned with a waist; gates; nothing stands quite upright
materials boards 2 clay 1 brass 1 cloth 3
parts turned 3 post 2 frame 1 banner 3
feet none 2 plinth 1
caps none 1 finial 3
containers jar 2 pile 1 hung 2
lights fire 1 cage 1 glass 2
markers banner 3 glyph 1
monuments forms 2 head 1 gate 2
glows lamp 1 crimson 1
arms none 1 straight 3
layouts row 2 ring 1
panels none 1
lugs none 1 ring 1
curve foot 0.5 belly 0.5 neck 0.4 lip 0.5 waist 0.6 shoulder 0.5
slender 0.6
size 0.7
stack 2 6
bands 1 4
groups 1 2
lamps 1 2
studs 0.3
hollow 0.2
pattern 0.5
frieze 105 free on container light marker monument
off lean 0.12 aside 0.25 floats 0
machinery loom 3 mill 1
vessels kettle 2 vat 1
instruments orrery 2 dial 1
carts stall 3 litter 2
tips none 1 knob 2
forks row 1 none 2
joins cloth 3 rope 1
motions wave 3 swing 1 none 1
limbs branch 0.2 tip 0.4 along 0.5
habits potted 0.3 stacks 0.3 moving 0.6
paints red blue
end

define craft hover stones
note boulders and rings of stone that float over their pedestals and lean; stones that stand together; bands of cold light
materials stone 5 masonry 1 glass 1
parts block 1 turned 4 taper 2 ring 2
feet none 1 plinth 2 steps 1
caps none 3 cone 1
containers jar 2 pile 1 tub 1
lights band 3 glass 2
markers glyph 1 frieze 1 bare 2
monuments ring 2 hover 4 henge 2
glows cyan 2 lime 1
arms none 1
layouts ring 1 cluster 2
panels none 3 seam 1
lugs none 1
curve foot 0.4 belly 0.5 neck 0.3 lip 0 waist 0 shoulder 0.2
slender 0.4
size 0.6
stack 2 5
bands 0 1
groups 1 4
lamps 1 3
studs 0
hollow 0
pattern 0.15
lit 0.5
frieze 30 free on monument
off lean 0.14 aside 0.4 floats 0.6
machinery grammar 2 drill 1
vessels cistern 2
instruments lens 2 orrery 1
carts sledge 2
tips none 2
joins none 3 arch 1
motions bob 4 pulse 1
habits stacks 0.4 moving 0.7
volumes box 1 upright 1
tops dish 1 none 1
machine mirror 0.6 tall 1.2 wide 0.7 deep 0.7 sides 0.2 plinth 0.8 lights 2 pipes 0 turns 0
paints white blue
end

define craft shell and horn
note things of bone and plaster: spiral shells, horns that curl apart, tusks for posts; friezes cut in and standing out, curls and hooks
materials bone 5 plaster 3 clay 1
parts turned 2 horn 5 tusk 3 bone 3 shell 6 orb 1
feet none 3 plinth 1
caps none 2 orb 1 finial 1
containers nest 3 pot 1 amphora 2 jar 1
lights torch 3 orb 2 candles 1
markers horns 4 bones 3 mask 1
monuments arch 2 head 2 tree 1
machinery mill 1 made 1
vessels kettle 2 still 1
instruments orrery 2 dial 1
carts sledge 2 litter 1
glows amber 2 lamp 1
arms none 2 curl 4 crook 2
tips none 1 hook 3 claw 2 knob 1
layouts ring 2 spiral 3
forks none 1 row 3
joins arch 3 chain 1
motions none 3 swing 1 flicker 1
patterns cyclic 2 rule 1
panels none 1
lugs handle 2 ring 1
curve foot 0.4 belly 0.5 neck 0.35 lip 0.3 waist 0.2 shoulder 0.4
slender 0.55
size 0.55
stack 1 3
bands 1 4
groups 1 5
lamps 1 3
studs 0.3
pattern 0.5
frieze 105 on container marker monument
off lean 0.1 aside 0.2 floats 0
limbs branch 0.3 tip 0.8 along 0.2
surface relief 0.7 faces 0.4
habits potted 0.3 stacks 0.3 moving 0.4
paints ochre black
end

define craft wheels and carts
note things of boards and iron on wheels: carts and barrows and wagons, wheels on posts and lying wheels for tables, mills whose wheels turn
materials boards 5 iron 2 staves 2
parts wheel 6 block 3 lying 3 post 2 slab 1
feet wheels 4 trestle 2 none 1
caps none 3 lid 2
containers barrel 3 crate 3 goods 2
lights lamp 2 cage 2
markers wheel 4 sign 2 signpost 1
monuments forms 1 colossus 1 orrery 2
machinery engine 3 mill 3
vessels tank 2 vat 1
instruments dial 2 rack 1
carts cart 3 wagon 3 barrow 2
glows lamp 1
arms none 2 straight 2 bracket 1
tips none 2 ring 1
layouts row 3 grid 1
forks none 1
joins none 1 beam 3
motions turn 5 none 1
panels battens 3 straps 2
lugs ring 2 lug 1
curve foot 0.85 belly 0.5 neck 0.85 lip 0 waist 0 shoulder 0.2
slender 0.3
size 0.75
stack 2 4
bands 1 3
groups 1 3
lamps 1 2
studs 0.6
hollow 0.3
pattern 0
frieze 90
off lean 0 aside 0 floats 0
limbs branch 0 tip 0.3 along 0.3
surface relief 0 faces 0
habits potted 0 stacks 0.6 moving 0.8
machine mirror 1 tall 0.8 wide 0.9 deep 0.9 sides 0.7 plinth 0.6 lights 0 pipes 2 turns 1
tops wheel 3 none 1
volumes lying 2 box 1
paints red ochre
end

define craft water and spouts
note basins of stone and copper, fountains that pour, spouts that drip, rings that run on still water; green brews and amber oils in glass
materials stone 4 copper 3 glass 1
parts basin 6 turned 3 drum 2 taper 1
feet plinth 2 steps 2 none 1
caps none 3 dome 1
containers basin 4 cauldron 2 jar 1
lights glass 3 fire 1
markers frieze 2 glyph 2
monuments fountain 5 urn 2
machinery pump 4 press 1
vessels vat 3 cistern 3
instruments lens 2 dial 1
carts barrow 1 cart 1
glows amber 2 cyan 1
arms none 3 bracket 1
layouts ring 2 row 1
joins none 2
motions pour 4 drip 3 none 1
liquids water 5 leaf 1 amber 1
patterns rule 1
panels none 2 seam 1
lugs none 1 handle 1
curve foot 0.6 belly 0.8 neck 0.6 lip 0.5 waist 0 shoulder 0.6
slender 0.2
size 0.7
stack 1 3
bands 1 2
groups 1 2
lamps 1 2
studs 0
hollow 0.9
pattern 0.1
frieze 150 on monument
off lean 0 aside 0 floats 0
habits potted 0.2 stacks 0.3 moving 0.9
paints blue white
end

define craft crystal cages
note crystals that grow in cages and glow, shards on steps, orbs of glass; cold light that pulses; ice and iron
materials ice 4 iron 3 glass 2
parts crystal 6 cage 4 orb 2 taper 2 slab 1
feet steps 3 plinth 2
caps crystal 3 pyramid 2 orb 1
containers nest 2 crate 1 jar 1
lights crystal 5 orb 2 cage 2
markers glyph 2 shrine 2
monuments spire 3 forms 2 hover 2
machinery grammar 2 drill 1
vessels tank 1 still 1
instruments coil 3 lens 2 antenna 1
carts sledge 2
glows cyan 3 lime 1 crimson 1
arms none 3 straight 1
layouts cluster 3 ring 1
forks ring 1 none 2
joins none 2 chain 1
motions pulse 4 arcs 2 none 1
liquids cyan 2 water 1
patterns rule 1
panels none 2 louvres 1
lugs none 1
curve foot 0.3 belly 0.3 neck 0.3 lip 0 waist 0 shoulder 0.9
slender 0.75
size 0.5
stack 2 4
bands 0 1
groups 1 4
lamps 1 4
studs 0
hollow 0
pattern 0
lit 0.8
frieze 30 free on marker
off lean 0.08 aside 0.1 floats 0.3
habits potted 0 stacks 0.2 moving 0.7
machine mirror 0.5 tall 1.6 wide 0.5 deep 0.6 sides 0.3 plinth 0.5 lights 4 pipes 0 turns 0
tops cone 2 dish 1
volumes upright 3 box 1
faces 30 free
paints white blue
end

define craft nets and sails
note poles and nets, sails on masts and awnings on four poles, flags on ropes between poles: cloth everywhere, and it waves
materials cloth 5 boards 3 sack 2
parts post 4 net 4 sail 4 awning 3 banner 2 frame 2
feet none 3 legs 1
caps none 3 finial 2
containers rack 3 hung 2 shelf 1
lights string 4 cage 2
markers flags 5 banner 3
monuments gate 3 arch 1
machinery loom 3 mill 2 crane 1
vessels vat 1 kettle 1
instruments antenna 2 lens 1
carts stall 5 litter 2
glows lamp 2 amber 1
arms none 1 straight 3 bend 1
tips none 1 hook 2
layouts row 4
forks none 1
joins rope 3 cloth 3 net 2
motions wave 5 swing 2 none 1
panels none 1
lugs none 1
curve foot 0.5 belly 0.5 neck 0.5 lip 0.2 waist 0 shoulder 0.5
slender 0.75
size 0.6
stack 1 3
bands 0 1
groups 2 4
lamps 2 5
studs 0
hollow 0.2
pattern 0.4
frieze 54 free on marker
off lean 0.05 aside 0 floats 0
limbs branch 0.2 tip 0.4 along 0.7
habits potted 0 stacks 0.5 moving 0.9
paints red white
end

define craft masks and plates
note masks and shields on posts, plates of brass, each patterned by an automaton that lives on it, cut in or standing out; plates on all faces
materials brass 4 boards 2 bloom 1 paint 2
parts plate 6 post 3 block 2 board 2
feet plinth 2 none 1
caps none 2 finial 2
containers chest 3 crate 2
lights pane 2 band 2
markers mask 5 board 2 glyph 2
monuments head 3 gate 2
machinery made 2 press 1
vessels cistern 1 made 1
instruments dial 3 console 2
carts litter 2
glows crimson 2 amber 1
arms none 2 bracket 2
tips none 1 knob 1
layouts row 2 grid 2
joins none 2 board 1
motions none 3 pulse 1 turn 1
patterns life 4 cyclic 3 rule 1
panels panel 2 straps 1
lugs ring 2
curve foot 0.5 belly 0.5 neck 0.5 lip 0 waist 0.3 shoulder 0.5
slender 0.45
size 0.55
stack 2 4
bands 1 3
groups 1 3
lamps 1 2
studs 0.6
hollow 0.1
pattern 0.9
frieze 105 free on container light marker monument machinery vessel instrument cart
off lean 0 aside 0.1 floats 0
limbs tip 0.5
surface relief 1 faces 1
habits moving 0.3
paints red black
end

define craft kilns and boulders
note heavy and broad: kilns of brick that smoke, great boulders with doors, heaps laid by a sandpile, squat things on three tiles by three
materials brick 4 stone 4 masonry 1
parts drum 3 turned 3 pile 4 block 2 cap 2
feet none 3 plinth 1
caps dome 4 none 1
containers goods 3 tub 2 pile 2
lights fire 4 slot 1
markers bare 4 glyph 1
monuments kiln 4 boulder 4 henge 1
machinery press 2 grammar 1
vessels boiler 3 cistern 1
instruments dial 1
carts sledge 2 wagon 1
glows lamp 3 crimson 1
arms none 4
layouts cluster 3 grid 1
joins none 3
motions smoke 4 flicker 2 none 1
panels none 1 hatch 2
lugs none 1
curve foot 0.85 belly 0.4 neck 0.5 lip 0 waist 0 shoulder 0.15
slender 0
size 1
stack 1 3
bands 0 1
groups 1 6
lamps 1 3
studs 0
hollow 0.4
pattern 0
lit 0.4
frieze 90
off lean 0 aside 0 floats 0
habits stacks 0.4 moving 0.6
machine mirror 1 tall 0.6 wide 1 deep 1 sides 0.6 plinth 1 lights 0 pipes 1 turns 0
tops stack 3 hopper 2
volumes box 2 lying 1
paints ochre red
end

define craft glass lights
note glass that holds lights: orbs in jars, crystals in cages, lights on lines between posts, chandeliers that hang, all of it glowing
materials glass 5 brass 3 iron 1
parts orb 4 turned 3 cage 3 post 2 spark 1
feet legs 2 plinth 1 none 1
caps finial 3 orb 2 dome 1
containers jar 3 nest 2 pot 1
lights glass 3 chandelier 3 string 2 orb 2
markers shrine 2 glyph 1
monuments orrery 3 hover 2 tree 2
machinery grammar 2
vessels still 2 tank 1
instruments lens 3 coil 1 beacon 1
carts litter 1 stall 1
glows amber 2 lime 1 cyan 1 crimson 1
arms none 1 crook 3 curl 1
tips none 1 ring 1
layouts ring 2
forks ring 2 row 1 none 1
joins rope 2 chain 1 none 1
motions pulse 3 flicker 2 none 1
liquids amber 2 lime 1 water 1
panels none 1
lugs none 1 ring 1
curve foot 0.5 belly 0.5 neck 0.35 lip 0.2 waist 0 shoulder 0.6
slender 0.5
size 0.5
stack 2 4
bands 0 2
groups 1 3
lamps 2 7
studs 0.2
hollow 0.3
pattern 0.1
lit 1
frieze 60 on light
off lean 0 aside 0 floats 0.2
limbs branch 0.4 tip 0.4 along 0.6
habits potted 0.1 stacks 0.3 moving 0.7
machine mirror 1 tall 1.2 wide 0.6 deep 0.7 sides 0.5 plinth 0.4 lights 6 pipes 1 turns 0.3
tops dome 2 dish 1
volumes upright 2 box 1
paints white black
end

define craft potted strange plants
note pots of clay with plants that seeds make in them, on stands and in racks; trees of forks; the pots dressed in cyclic patterns
materials clay 5 boards 2 leaf 1
parts turned 4 drum 3 post 2 basin 2
feet none 2 legs 2 plinth 1
caps none 4
containers pot 6 stand 2 rack 1
lights torch 2 fire 1
markers frieze 2 board 1
monuments tree 4 urn 2
machinery made 1 mill 1
vessels vat 2
instruments lens 1
carts stall 2 barrow 1
glows lamp 1
arms none 3 bracket 1
layouts row 2 cluster 2
forks row 2 none 1
joins none 2
motions none 3 bob 1
patterns cyclic 3 rule 1
plants generated-14 2 generated-33 2 puffball 1 corkscrew 1 spring 1
panels none 1
lugs handle 2 none 1
curve foot 0.5 belly 0.5 neck 0.7 lip 0.4 waist 0 shoulder 0.3
slender 0.4
size 0.45
stack 1 3
bands 1 2
groups 1 3
lamps 1 1
studs 0
hollow 0.8
pattern 0.5
frieze 22 on container
off lean 0 aside 0 floats 0
habits potted 1 stacks 0.3 moving 0.2
paints green ochre
end

define craft brass engines
note engines of brass and copper whose flywheels turn, gauges and coils that throw arcs, boilers that steam; machines with wheels on top, not mirrored
materials brass 5 copper 3 plates 2
parts lying 5 wheel 4 coil 2 drum 2 desk 1
feet plinth 3 trestle 1
caps dome 3 none 1
containers barrel 2 crate 1
lights beacon 2 cage 2
markers wheel 3 board 1
monuments orrery 3 forms 1
machinery engine 4 grammar 3 drill 1
vessels boiler 4 still 2
instruments coil 3 console 2 rack 1
carts wagon 2 cart 1
glows lime 2 amber 1
arms none 1 bracket 2 bend 1
tips none 1 knob 1
layouts row 2
joins beam 2 none 1
motions turn 4 steam 3 arcs 2
panels louvres 2 straps 2 seam 1
lugs lug 1 none 1
curve foot 0.6 belly 0.5 neck 0.5 lip 0 waist 0 shoulder 0.5
slender 0.35
size 0.65
stack 2 4
bands 2 4
groups 1 2
lamps 1 3
studs 0.8
hollow 0.1
pattern 0
lit 0.3
frieze 110 on machinery vessel
off lean 0 aside 0 floats 0
limbs branch 0.1 tip 0.3 along 0.2
habits stacks 0.6 moving 0.9
machine mirror 0 tall 1.1 wide 0.8 deep 0.8 sides 0.8 plinth 0.5 lights 2 pipes 4 turns 1
tops wheel 3 stack 2 dome 1
volumes lying 3 upright 1
faces 30 free
paints green red
end
)records";
}

}  // namespace spritegen::tiles
