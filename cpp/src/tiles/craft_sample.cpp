// Tile generator: the sample records of docs/tiles/craft_sample.txt (see
// craft.hpp): two things and a craft of one's own, to start from.
#include <cstdio>
#include <cstdlib>

#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/craft.hpp"

namespace spritegen::tiles {

const char* craft_sample_text() {
    return R"records(# Two things and a craft of one's own.
#
#   tilegen craft --archetypes craft_sample.txt --out sheets
#   tilegen craft --check craft_sample.txt
#
# and in a map: `object signal mast 4 7` places the thing, `craft salt works`
# names the craft, and `object container 4 7`, `object light 2 5`,
# `object marker 3 3`, `object monument 6 6` place things of its catalogue.
# `tilegen craft --print urn` writes a built-in thing out to start from, and
# `tilegen craft --print generated-7` the craft of a seed with its catalogue.

define object signal mast
note a mast of iron on a drum of plates: two arms with lanterns that glow lime, a ring of brass at its head
role light
ground 1 1
part drum wide 0.5 tall 0.3 of plates
studs at 0.5 every 0.1 of brass
part post wide 0.1 tall 2.6 of iron
arm straight both long 0.4 drop 0.08 at 0.8 of iron
hangs cage wide 0.2 tall 0.26 bars 4 of iron
glow pane of lime
part ring wide 0.5 thick 0.08 deep 0.06 of brass
end

define object salt pan
note a shallow pan of copper on a trestle, a cone of salt heaped in it
role container
ground 2 1
paints white black
part legs trestle wide 1.5 top 0.5 tall 0.4 thick 0.07 of boards
part slab wide 1.6 deep 0.7 tall 0.12 of copper
band at 1 tall 0.04 of brass
part cap cone wide 0.6 tall 0.3 of paint
end

define craft salt works
note pans and hoppers of copper on trestles, cones of white salt; masts of iron with lime lanterns
materials boards 2 iron 2 copper 4
parts slab 2 drum 2 taper 3 post 2
feet legs 1 trestle 3
caps none 1 cone 3
containers stand 3 tub 2 pile 1
lights cage 3 band 1
markers board 2 bare 1
monuments spire 1 head 2
glows lime 1
arms none 1 straight 2
curve foot 0.6 belly 0.9 neck 0.8 lip 0.1 waist 0 shoulder 0.5
slender 0.45
size 0.5
stack 2 4
bands 0 2
lamps 1 2
studs 0.4
hollow 0.5
frieze 22 on marker
paints white black
end
)records";
}

const char* craft_reference_text() {
    return R"records(# The reference of what a thing may be: every part (in each of its forms),
# limb, layout, motion, dress and material, alone or on what shows it.
# `tilegen craft --parts` draws them; each note says its group and its name.

define object ref block
note parts: block
role monument
ground 1 1
paints red white
part block wide 0.5 tall 0.5 of stone
end
define object ref slab square
note parts: slab square
role monument
ground 1 1
paints red white
part slab wide 0.7 tall 0.12 of masonry
end
define object ref slab round
note parts: slab round
role monument
ground 1 1
paints red white
part slab round wide 0.7 tall 0.12 of masonry
end
define object ref drum
note parts: drum
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.5 of copper
end
define object ref drum hollow
note parts: drum hollow
role monument
ground 1 1
paints red white
part drum wide 0.6 tall 0.4 hollow 0.8 of staves
end
define object ref turned
note parts: turned
role monument
ground 1 1
paints red white
part turned wide 0.6 tall 0.7 foot 0.4 belly 0.45 neck 0.45 lip 0.5 of clay
end
define object ref taper cone
note parts: taper cone
role monument
ground 1 1
paints red white
part taper wide 0.6 top 0.2 tall 0.8 of stone
end
define object ref taper pyramid
note parts: taper pyramid
role monument
ground 1 1
paints red white
part taper pyramid wide 0.6 top 0.2 tall 0.8 of stone
end
define object ref cap dome
note parts: cap dome
role monument
ground 1 1
paints red white
part cap wide 0.6 tall 0.3 of copper
end
define object ref cap cone
note parts: cap cone
role monument
ground 1 1
paints red white
part cap cone wide 0.5 tall 0.6 of slate
end
define object ref cap pyramid
note parts: cap pyramid
role monument
ground 1 1
paints red white
part cap pyramid wide 0.5 tall 0.5 of brick
end
define object ref cap finial
note parts: cap finial
role monument
ground 1 1
paints red white
part cap finial wide 0.3 tall 0.6 beads 3 of brass
end
define object ref cap vault
note parts: cap vault
role monument
ground 1 1
paints red white
part cap vault wide 0.7 deep 0.4 tall 0.2 of boards
end
define object ref post round
note parts: post round
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
end
define object ref post square
note parts: post square
role monument
ground 1 1
paints red white
part post square wide 0.12 tall 1.4 of boards
end
define object ref legs splay
note parts: legs splay
role monument
ground 1 1
paints red white
part legs count 3 wide 0.6 top 0.2 tall 0.8 of iron
end
define object ref legs trestle
note parts: legs trestle
role monument
ground 1 1
paints red white
part legs trestle wide 0.6 top 0.4 tall 0.5 of boards
end
define object ref cage round
note parts: cage round
role monument
ground 1 1
paints red white
part cage wide 0.4 tall 0.5 bars 8 of iron
end
define object ref cage square
note parts: cage square
role monument
ground 1 1
paints red white
part cage square wide 0.4 tall 0.5 bars 8 of brass
end
define object ref frame beam
note parts: frame beam
role monument
ground 1 1
paints red white
part frame wide 0.8 tall 1.2 of boards
end
define object ref frame arch
note parts: frame arch
role monument
ground 1 1
paints red white
part frame arch wide 0.8 tall 1.3 thick 0.12 of stone
end
define object ref ring
note parts: ring
role monument
ground 1 1
paints red white
part ring wide 0.9 thick 0.14 of stone
end
define object ref board
note parts: board
role monument
ground 1 1
paints red white
part board wide 0.6 tall 0.4 of boards
end
define object ref banner straight
note parts: banner straight
role monument
ground 1 1
paints red white
part banner wide 0.4 tall 0.9 of cloth
end
define object ref banner points
note parts: banner points
role monument
ground 1 1
paints red white
part banner points wide 0.4 tall 0.9 of cloth
end
define object ref banner waves
note parts: banner waves
role monument
ground 1 1
paints red white
part banner waves wide 0.4 tall 0.9 of cloth
end
define object ref wheel spoked
note parts: wheel spoked
role monument
ground 1 1
paints red white
part wheel wide 0.9 spokes 6 of boards
end
define object ref wheel solid
note parts: wheel solid
role monument
ground 1 1
paints red white
part wheel solid wide 0.8 deep 0.14 hub 0.2 of stone
end
define object ref wheel vanes
note parts: wheel vanes
role monument
ground 1 1
paints red white
part wheel vanes wide 0.9 spokes 4 deep 0.04 of cloth
end
define object ref wheel flat
note parts: wheel flat
role monument
ground 1 1
paints red white
part wheel wide 0.9 flat 1 deep 0.08 spokes 5 of iron
end
define object ref basin round
note parts: basin round
role monument
ground 1 1
paints red white
part basin wide 0.9 tall 0.3 of stone
end
define object ref basin square
note parts: basin square
role monument
ground 1 1
paints red white
part basin square wide 0.9 tall 0.3 of plates
end
define object ref lying drum
note parts: lying drum
role monument
ground 1 1
paints red white
part lying wide 0.9 tall 0.5 of plates
end
define object ref lying barrel
note parts: lying barrel
role monument
ground 1 1
paints red white
part lying barrel wide 0.8 tall 0.5 of staves
end
define object ref lying capsule
note parts: lying capsule
role monument
ground 1 1
paints red white
part lying capsule wide 0.9 tall 0.4 of copper
end
define object ref horn curve
note parts: horn curve
role monument
ground 1 1
paints red white
part horn wide 0.24 tall 1.1 bend 0.5 of bone
end
define object ref horn spiral
note parts: horn spiral
role monument
ground 1 1
paints red white
part horn spiral wide 0.2 tall 1.6 bend 0.6 of bone
end
define object ref tusk
note parts: tusk
role monument
ground 1 1
paints red white
part tusk wide 0.16 tall 1.2 bend 0.4 of bone
end
define object ref bone standing
note parts: bone standing
role monument
ground 1 1
paints red white
part bone wide 0.2 tall 0.9 of bone
end
define object ref bone lying
note parts: bone lying
role monument
ground 1 1
paints red white
part bone lying wide 0.2 tall 0.8 of bone
end
define object ref shell spiral
note parts: shell spiral
role monument
ground 1 1
paints red white
part shell wide 0.7 tall 0.7 turns 3 of plaster
end
define object ref shell fan
note parts: shell fan
role monument
ground 1 1
paints red white
part shell fan wide 0.8 tall 0.5 ribs 9 of bloom
end
define object ref shell cone
note parts: shell cone
role monument
ground 1 1
paints red white
part shell cone wide 0.4 tall 0.6 turns 3 of plaster
end
define object ref crystal prism
note parts: crystal prism
role monument
ground 1 1
paints red white
part crystal wide 0.3 tall 1 facets 6 of ice
end
define object ref crystal cluster
note parts: crystal cluster
role monument
ground 1 1
paints red white
part crystal cluster wide 0.3 tall 0.9 count 5 facets 5 of ice
end
define object ref crystal shard
note parts: crystal shard
role monument
ground 1 1
paints red white
part crystal shard wide 0.24 tall 1 facets 4 of glass
end
define object ref coil helix
note parts: coil helix
role monument
ground 1 1
paints red white
part coil wide 0.4 tall 0.8 turns 8 thick 0.04 of copper
end
define object ref coil spiral
note parts: coil spiral
role monument
ground 1 1
paints red white
part coil spiral wide 0.6 tall 0.6 turns 3 thick 0.04 of brass
end
define object ref net grid
note parts: net grid
role monument
ground 1 1
paints red white
part net wide 0.8 tall 0.9 cell 0.12 of sack
end
define object ref net web
note parts: net web
role monument
ground 1 1
paints red white
part net web wide 0.8 tall 0.9 cell 0.12 of white
end
define object ref sail square
note parts: sail square
role monument
ground 1 1
paints red white
part sail wide 0.6 tall 1 belly 0.3 of cloth
end
define object ref sail triangle
note parts: sail triangle
role monument
ground 1 1
paints red white
part sail triangle wide 0.6 tall 1 belly 0.3 of cloth
end
define object ref awning flat
note parts: awning flat
role monument
ground 1 1
paints red white
part awning wide 0.9 deep 1.2 tall 1.2 slope 0.4 of cloth
end
define object ref awning peaked
note parts: awning peaked
role monument
ground 1 1
paints red white
part awning peaked wide 0.9 deep 1.2 tall 1.1 slope 0.6 of cloth
end
define object ref plate round
note parts: plate round
role monument
ground 1 1
paints red white
part plate wide 0.6 tall 0.6 of brass
end
define object ref plate oval
note parts: plate oval
role monument
ground 1 1
paints red white
part plate oval wide 0.5 tall 0.8 of brass
end
define object ref plate shield
note parts: plate shield
role monument
ground 1 1
paints red white
part plate shield wide 0.6 tall 0.7 of paint
end
define object ref plate mask
note parts: plate mask
role monument
ground 1 1
paints red white
part plate mask wide 0.6 tall 0.7 of paint
pattern born 8 survive 12 steps 3 cell 0.07 of trim
end
define object ref plate square
note parts: plate square
role monument
ground 1 1
paints red white
part plate square wide 0.6 tall 0.6 of slate
end
define object ref pile balls
note parts: pile balls
role monument
ground 1 1
paints red white
part pile wide 0.8 tall 0.5 size 0.14 of stone
end
define object ref pile bricks
note parts: pile bricks
role monument
ground 1 1
paints red white
part pile bricks wide 0.8 tall 0.4 size 0.16 of brick
end
define object ref pile sacks
note parts: pile sacks
role monument
ground 1 1
paints red white
part pile sacks wide 0.8 tall 0.4 size 0.2 of sack
end
define object ref pile logs
note parts: pile logs
role monument
ground 1 1
paints red white
part pile logs wide 0.8 tall 0.5 size 0.18 lay 1 of boards
end
define object ref pile stones
note parts: pile stones
role monument
ground 1 1
paints red white
part pile stones wide 0.8 tall 0.5 size 0.16 of stone
end
define object ref pile crates
note parts: pile crates
role monument
ground 1 1
paints red white
part pile crates wide 0.8 tall 0.5 size 0.24 of boards
end
define object ref flame
note parts: flame
role monument
ground 1 1
paints red white
part flame wide 0.3 tall 0.5 of lamp
end
define object ref spark
note parts: spark
role monument
ground 1 1
paints red white
part spark wide 0.3 points 8 of cyan
end
define object ref orb
note parts: orb
role monument
ground 1 1
paints red white
part orb wide 0.5 of steel
end
define object ref dish
note parts: dish
role monument
ground 1 1
paints red white
part dish wide 0.8 deep 0.12 tilt 0.6 of plates
end
define object ref desk
note parts: desk
role monument
ground 1 1
paints red white
part desk wide 0.8 deep 0.6 tall 0.5 back 0.9 of hull
end
define object ref arm straight
note limbs: arm straight
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.5 at 0.9 drop 0.1 of iron
hangs cage wide 0.2 tall 0.24 of brass
end
define object ref arm bracket
note limbs: arm bracket
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm bracket long 0.5 at 0.9 drop 0.06 of iron
hangs board wide 0.4 tall 0.24 of boards
end
define object ref arm crook
note limbs: arm crook
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm crook long 0.5 rise 0.3 drop 0.1 of iron
hangs cage wide 0.2 tall 0.24 of brass
end
define object ref arm bend
note limbs: arm bend
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm bend long 0.6 bend 0.4 at 0.8 of iron
end
define object ref arm curl
note limbs: arm curl
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm curl long 0.5 turns 1.5 at 0.8 of iron
end
define object ref arm west
note limbs: arm west
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight west long 0.5 at 0.9 of iron
end
define object ref arm both
note limbs: arm both
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm crook both long 0.4 rise 0.2 of iron
end
define object ref arm south
note limbs: arm south
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight south long 0.5 at 0.9 drop 0.1 of iron
hangs orb wide 0.14 of brass
end
define object ref arm north
note limbs: arm north
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight north long 0.5 at 0.9 drop 0.1 of iron
hangs orb wide 0.14 of brass
end
define object ref arm round
note limbs: arm round
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight round long 0.3 at 0.8 of iron
end
define object ref branch straight
note limbs: branch straight
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.6 at 0.8 of iron
branch straight north long 0.3 at 0.5 of iron
hangs orb wide 0.12 of brass
end
define object ref branch bracket
note limbs: branch bracket
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.6 at 0.8 of iron
branch bracket south long 0.3 at 0.6 drop 0.04 of iron
hangs board wide 0.2 tall 0.12 of boards
end
define object ref branch crook
note limbs: branch crook
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.6 at 0.8 of iron
branch crook long 0.3 rise 0.2 at 0.5 of iron
hangs orb wide 0.14 of brass
end
define object ref branch bend
note limbs: branch bend
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.6 at 0.8 of iron
branch bend north long 0.35 bend 0.6 at 0.5 of iron
end
define object ref branch curl
note limbs: branch curl
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.6 at 0.8 of iron
branch curl south long 0.3 turns 1.2 at 0.6 of iron
end
define object ref tip hook
note limbs: tip hook
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.5 at 0.9 of iron
tip hook size 0.14 of iron
end
define object ref tip fork
note limbs: tip fork
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.5 at 0.9 of iron
tip fork size 0.14 of iron
end
define object ref tip ring
note limbs: tip ring
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.5 at 0.9 of iron
tip ring size 0.16 of brass
end
define object ref tip knob
note limbs: tip knob
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.5 at 0.9 of iron
tip knob size 0.14 of brass
end
define object ref tip claw
note limbs: tip claw
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.4 of iron
arm straight long 0.5 at 0.9 of iron
tip claw size 0.14 of iron
end
define object ref hangs along
note limbs: hangs along
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.6 of iron
arm straight long 0.7 at 0.9 of iron
hangs cage wide 0.14 tall 0.18 along 0.3 of brass
hangs cage wide 0.14 tall 0.18 along 0.65 of brass
hangs cage wide 0.14 tall 0.18 along 1 of brass
end
define object ref group row
note layouts: group row
role monument
ground 1 1
paints red white
group row count 3 spread 0.3
part turned wide 0.26 tall 0.5 of clay
end
define object ref group ring
note layouts: group ring
role monument
ground 2 1
paints red white
group ring count 6 spread 0.6 fall 0.3
part turned wide 0.24 tall 0.8 foot 0.7 lip 0 of stone
end
define object ref group cluster
note layouts: group cluster
role monument
ground 1 1
paints red white
group cluster count 5 spread 0.3 fall 0.5
part turned wide 0.36 tall 0.3 foot 0.75 lip 0 shoulder 0.2 of stone
end
define object ref group grid
note layouts: group grid
role monument
ground 2 2
paints red white
group grid count 9 spread 0.6
part block wide 0.2 tall 0.6 of stone
end
define object ref group spiral
note layouts: group spiral
role monument
ground 2 2
paints red white
group spiral count 8 spread 0.8 fall 0.5 turn 0.6
part turned wide 0.22 tall 0.4 foot 0.7 lip 0 of stone
end
define object ref group cells
note layouts: group cells
role monument
ground 2 1
paints red white
group cells count 6 spread 0.3 rule 90 start 5
part post square wide 0.08 tall 0.7 of boards
end
define object ref stacks
note layouts: stacks
role monument
ground 1 1
paints red white
stack at -0.3
part drum wide 0.4 tall 0.8 of masonry
stack at 0.35 back 0.1
part turned wide 0.4 tall 0.5 of clay
end
define object ref stack on a base
note layouts: stack on a base
role monument
ground 1 1
paints red white
part slab wide 0.9 deep 0.5 tall 0.1 of stone
stack at -0.2 on 1
part drum wide 0.3 tall 0.5 of copper
stack at 0.22 back 0.05 on 1
part cap cone wide 0.3 tall 0.4 of brass
end
define object ref fork row
note layouts: fork row
role monument
ground 1 1
paints red white
part post wide 0.1 tall 0.8 of brass
fork row count 3 spread 0.22
part post wide 0.05 tall 0.3 of brass
part orb wide 0.12 of glass
end
define object ref fork ring
note layouts: fork ring
role monument
ground 1 1
paints red white
part slab round wide 0.6 tall 0.06 of stone
fork ring count 4 spread 0.2
part taper wide 0.14 top 0.02 tall 0.6 of stone
end
define object ref holds
note layouts: holds
role monument
ground 1 1
paints red white
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.45 of glass
holds orb wide 0.22 of brass
end
define object ref join beam
note layouts: join beam
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join beam at 0.95 sag 0.4 thick 0.06 tall 0.4 of boards
end
define object ref join arch
note layouts: join arch
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join arch at 0.95 sag 0.4 thick 0.06 tall 0.4 of boards
end
define object ref join chain
note layouts: join chain
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join chain at 0.95 sag 0.4 thick 0.06 tall 0.4 of iron
end
define object ref join cloth
note layouts: join cloth
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join cloth at 0.95 sag 0.4 thick 0.06 tall 0.4 flags 6 of cloth
end
define object ref join rope
note layouts: join rope
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join rope at 0.95 sag 0.4 thick 0.06 tall 0.4 flags 6 of sack
end
define object ref join net
note layouts: join net
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join net at 0.95 sag 0.4 thick 0.06 tall 0.4 of sack
end
define object ref join board
note layouts: join board
role monument
ground 2 1
paints red white
group row count 2 spread 1.2
part post wide 0.08 tall 1.2 of boards
join board at 0.95 sag 0.4 thick 0.06 tall 0.4 of boards
end
define object ref turn
note motions: turn
role monument
ground 1 1
paints red white
part post wide 0.1 tall 0.8 of iron
part wheel wide 0.8 spokes 5 of boards
moves turn
end
define object ref bob
note motions: bob
role monument
ground 1 1
paints red white
part taper wide 0.4 top 0.3 tall 0.4 of stone
part orb wide 0.4 floats 0.1 of stone
moves bob amount 0.06
end
define object ref swing
note motions: swing
role monument
ground 1 1
paints red white
part frame wide 0.8 tall 1.2 of boards
hangs turned wide 0.3 tall 0.3 foot 1 belly 0.1 neck 0.3 lip 0 of brass
moves swing amount 0.08
end
define object ref flicker
note motions: flicker
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1 of iron
part cage wide 0.3 tall 0.4 of iron
glow pane of crimson
moves flicker
end
define object ref pulse
note motions: pulse
role monument
ground 1 1
paints red white
part block wide 0.4 tall 0.2 of stone
part orb wide 0.4 of glass
glow whole of cyan
moves pulse
end
define object ref drip
note motions: drip
role monument
ground 1 1
paints red white
part post wide 0.1 tall 1.1 of copper
part basin wide 0.5 tall 0.2 of copper
liquid still of water
moves drip
end
define object ref pour
note motions: pour
role monument
ground 1 1
paints red white
part basin wide 0.9 tall 0.2 of stone
liquid ripple of water
part drum wide 0.14 tall 0.6 of stone
part turned wide 0.4 tall 0.12 belly 1 hollow 0.8 of stone
moves pour
end
define object ref smoke
note motions: smoke
role monument
ground 1 1
paints red white
part block wide 0.6 tall 0.4 of brick
part drum wide 0.2 tall 0.8 of iron
moves smoke
end
define object ref steam
note motions: steam
role monument
ground 1 1
paints red white
part lying wide 0.8 tall 0.5 of copper
part drum wide 0.1 tall 0.16 of brass
moves steam
end
define object ref wave
note motions: wave
role monument
ground 1 1
paints red white
part post wide 0.08 tall 1.6 of boards
arm straight long 0.5 at 0.95 along 0.5 drop 0 of boards
hangs banner waves wide 0.44 tall 0.9 of cloth
moves wave
end
define object ref arcs
note motions: arcs
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.3 of hull
part coil wide 0.4 tall 0.6 turns 8 of copper
part orb wide 0.3 of steel
moves arcs
end
define object ref band
note dress: band
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.6 of staves
band at 0.2 tall 0.06 of iron
band at 0.8 tall 0.06 of iron
end
define object ref studs
note dress: studs
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.6 of plates
studs at 0.5 every 0.1 of brass
end
define object ref frieze
note dress: frieze
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.6 of clay
frieze at 0.5 tall 0.2 rule 90 of paint
end
define object ref frieze relief
note dress: frieze relief
role monument
ground 1 1
paints red white
part block wide 0.5 tall 0.6 of stone
frieze at 0.5 tall 0.24 rule 150 cell 0.08 relief 1 of stone
end
define object ref pattern rule
note dress: pattern rule
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.6 of wicker
pattern rule 60 cell 0.06 free of trim
end
define object ref pattern life
note dress: pattern life
role monument
ground 1 1
paints red white
part block wide 0.5 tall 0.6 of plaster
pattern born 8 survive 12 steps 4 cell 0.06 faces 1 of paint
end
define object ref pattern cyclic
note dress: pattern cyclic
role monument
ground 1 1
paints red white
part block wide 0.5 tall 0.6 of plaster
pattern states 4 steps 8 cell 0.06 faces 1 of trim
end
define object ref pattern cut in
note dress: pattern cut in
role monument
ground 1 1
paints red white
part block wide 0.5 tall 0.6 of stone
pattern rule 30 cell 0.08 relief -1 of stone
end
define object ref glow slot
note dress: glow slot
role monument
ground 1 1
paints red white
part block wide 0.4 tall 0.8 of masonry
glow slot at 0.6 tall 0.4 of amber
end
define object ref glow band
note dress: glow band
role monument
ground 1 1
paints red white
part drum wide 0.5 tall 0.6 of plates
glow band at 0.7 of lime
end
define object ref glow pane
note dress: glow pane
role monument
ground 1 1
paints red white
part cage wide 0.4 tall 0.5 of brass
glow pane of lamp
end
define object ref glow whole
note dress: glow whole
role monument
ground 1 1
paints red white
part taper pyramid wide 0.4 top 0.08 tall 0.9 of glass
glow whole of cyan
end
define object ref glow fire
note dress: glow fire
role monument
ground 1 1
paints red white
part turned wide 0.6 tall 0.24 foot 0.4 belly 1 hollow 0.85 of copper
glow fire of lamp
end
define object ref lugs lug
note dress: lugs lug
role monument
ground 1 1
paints red white
part drum wide 0.6 tall 0.4 of staves
lugs lug at 0.8 size 0.1 of staves
end
define object ref lugs handle
note dress: lugs handle
role monument
ground 1 1
paints red white
part turned wide 0.5 tall 0.6 of clay
lugs handle at 0.75 size 0.16 of clay
end
define object ref lugs ring
note dress: lugs ring
role monument
ground 1 1
paints red white
part block wide 0.6 tall 0.4 of boards
lugs ring at 0.7 size 0.14 of iron
end
define object ref mark arrow
note dress: mark arrow
role monument
ground 1 1
paints red white
part board wide 0.6 tall 0.36 of boards
mark arrow of black
end
define object ref mark bars
note dress: mark bars
role monument
ground 1 1
paints red white
part block wide 0.5 deep 0.24 tall 0.6 of stone
mark bars of black
end
define object ref mark glyph
note dress: mark glyph
role monument
ground 1 1
paints red white
part block wide 0.5 deep 0.4 tall 0.6 of stone
mark glyph rule 150 cells 7 faces 2 of red
end
define object ref liquid still
note dress: liquid still
role monument
ground 1 1
paints red white
part basin wide 0.8 tall 0.3 of stone
liquid still of leaf
end
define object ref liquid ripple
note dress: liquid ripple
role monument
ground 1 1
paints red white
part basin wide 0.8 tall 0.3 of stone
liquid ripple of water
end
define object ref gauge
note dress: gauge
role monument
ground 1 1
paints red white
part drum wide 0.6 tall 0.6 of copper
gauge at 0.6 size 0.24 of brass
end
define object ref screen text
note dress: screen text
role monument
ground 1 1
paints red white
part block wide 0.7 deep 0.4 tall 0.6 of hull
screen text at 0.6 wide 0.8 tall 0.6 of cyan
end
define object ref screen trace
note dress: screen trace
role monument
ground 1 1
paints red white
part block wide 0.7 deep 0.4 tall 0.6 of hull
screen trace at 0.6 wide 0.8 tall 0.6 of lime
end
define object ref screen grid
note dress: screen grid
role monument
ground 1 1
paints red white
part block wide 0.7 deep 0.4 tall 0.6 of hull
screen grid at 0.6 wide 0.8 tall 0.6 of amber
end
define object ref keys
note dress: keys
role monument
ground 1 1
paints red white
part block wide 0.7 deep 0.4 tall 0.5 of hull
keys rows 3 at 0.5 of amber
end
define object ref bank
note dress: bank
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 1.2 of hull
bank rows 10 rule 30 at 0.6 wide 0.7 of lime
end
define object ref ladder
note dress: ladder
role monument
ground 1 1
paints red white
part drum wide 0.6 tall 1 of plates
ladder of iron
end
define object ref rail
note dress: rail
role monument
ground 1 1
paints red white
part drum wide 0.7 tall 0.6 of plates
rail tall 0.18 posts 10 of iron
end
define object ref plant
note dress: plant
role monument
ground 1 1
paints red white
part turned wide 0.5 tall 0.4 foot 0.6 belly 0.5 neck 0.7 lip 0.2 hollow 0.8 of clay
plant puffball
end
define object ref panel panel
note dress: panel panel
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 0.6 of boards
panel panel cell 0.3
end
define object ref panel louvres
note dress: panel louvres
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 0.6 of boards
panel louvres cell 0.3
end
define object ref panel hatch
note dress: panel hatch
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 0.6 of boards
panel hatch cell 0.3
end
define object ref panel seam
note dress: panel seam
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 0.6 of boards
panel seam cell 0.3
end
define object ref panel battens
note dress: panel battens
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 0.6 of boards
panel battens cell 0.3
end
define object ref panel straps
note dress: panel straps
role monument
ground 1 1
paints red white
part block wide 0.6 deep 0.4 tall 0.6 of boards
panel straps cell 0.3
end
define object ref boards
note materials: boards
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of boards
end
define object ref staves
note materials: staves
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of staves
end
define object ref wicker
note materials: wicker
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of wicker
end
define object ref clay
note materials: clay
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of clay
end
define object ref stone
note materials: stone
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of stone
end
define object ref masonry
note materials: masonry
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of masonry
end
define object ref iron
note materials: iron
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of iron
end
define object ref plates
note materials: plates
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of plates
end
define object ref copper
note materials: copper
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of copper
end
define object ref brass
note materials: brass
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of brass
end
define object ref glass
note materials: glass
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of glass
end
define object ref cloth
note materials: cloth
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of cloth
end
define object ref plaster
note materials: plaster
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of plaster
end
define object ref brick
note materials: brick
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of brick
end
define object ref slate
note materials: slate
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of slate
end
define object ref thatch
note materials: thatch
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of thatch
end
define object ref leaf
note materials: leaf
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of leaf
end
define object ref bloom
note materials: bloom
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of bloom
end
define object ref moss
note materials: moss
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of moss
end
define object ref snow
note materials: snow
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of snow
end
define object ref ice
note materials: ice
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of ice
end
define object ref tin
note materials: tin
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of tin
end
define object ref rust
note materials: rust
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of rust
end
define object ref verdigris
note materials: verdigris
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of verdigris
end
define object ref soot
note materials: soot
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of soot
end
define object ref hull
note materials: hull
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of hull
end
define object ref hazard
note materials: hazard
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of hazard
end
define object ref sack
note materials: sack
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of sack
end
define object ref sky
note materials: sky
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of sky
end
define object ref steel
note materials: steel
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of steel
end
define object ref bone
note materials: bone
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of bone
end
define object ref water
note materials: water
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of water
end
define object ref paint
note materials: paint
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of paint
end
define object ref trim
note materials: trim
role monument
ground 1 1
paints green ochre
part turned wide 0.5 tall 0.6 foot 0.6 belly 0.5 neck 0.6 lip 0.1 of trim
end
)records";
}

const std::vector<CraftReference>& craft_reference() {
    static const std::vector<CraftReference> all = [] {
        std::vector<CraftReference> out;
        Records records;
        std::string why;
        if (!read_records(craft_reference_text(), records, why)) {
            std::fprintf(stderr, "spritegen: the reference of things does not read: %s\n", why.c_str());
            std::abort();
        }
        for (const ObjectRecord& r : records.objects) {
            const std::size_t colon = r.note.find(": ");
            out.push_back({r.note.substr(0, colon), r.note.substr(colon + 2), r});
        }
        return out;
    }();
    return all;
}

}  // namespace spritegen::tiles
