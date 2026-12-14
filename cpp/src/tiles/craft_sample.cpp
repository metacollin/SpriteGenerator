// Tile generator: the sample records of docs/tiles/craft_sample.txt (see
// craft.hpp): two things and a craft of one's own, to start from.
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

}  // namespace spritegen::tiles
