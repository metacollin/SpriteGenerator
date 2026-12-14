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
paints white blue
end
)records";
}

}  // namespace spritegen::tiles
