// Tile generator: objects that stand on a map among the buildings: crates,
// barrels, street lamps, signs, goods; boilers, tanks, engines, and machines
// generated whole from a seed.
//
// An object is designed whole for its rectangle of tiles, as a building is
// (see buildings.hpp), and at the same scale: a tile is about a metre, so a
// person would be a tile wide and one and a half high, a crate is 0.8 m, a
// street lamp 2.8 m and a tank up to 4 m. Its rectangle is the ground it
// stands on: no building and no other object may stand on those tiles, and
// the things of the detail layer keep off every pixel it draws. What stands
// up is drawn above its rectangle, up to its kind's reach
// (object_reach(kind, tile) pixels); its shadow falls within
// building_reach(tile) of it.
//
// Objects are built of the solids that the buildings use too: boxes,
// cylinders that stand or lie, round bars in any direction, cones and
// pyramids, domes, discs and rings, seen in the one projection (a point z
// pixels up is drawn z rows higher, so a level circle stays a circle, the
// bands round a barrel or a tank are the front halves of circles, and a
// wheel that stands in a plane facing the south is a circle too) and lit by
// the one light, from the north-west above. Their skins (boards and battens,
// staves and hoops, plates and rows of rivets, courses of brick, the panes of
// a lantern) follow their surfaces; their tones lie in bands by the angle to
// the light, metal catches a hard highlight, an outline holds them against
// the ground, and their shadows fall on it as the poles' do, 0.4 of the
// height to the east and 0.2 of it to the south, in two steps. Each is drawn
// anew for the size of the tiles (16, 24 or 32 pixels), simpler where a
// detail would not read; its choices are the same at every size.
//
// Nothing of an object looks back like a face: a meter is a rectangle, a
// wheel and a valve have spokes and no hub, a bank of lights shows one light
// or three and more, and round things (wheels, valves, hatches, lamps, the
// ends of drums) never stand as a mirrored pair: they stand on the middle,
// or in rows of three or more.
//
// A map lists its objects after its keys (see sheets.hpp):
//
//     object KIND X Y [W H] [choices]
//
// the kind, the top left tile, the width and height in tiles (left out: the
// kind's own size), then any of the kind's choices and `seed`; what a map
// leaves out, the object's seed chooses. The kinds:
//
//   crate   1 x 1: a crate of 0.8 m, of boards with battens or bound with
//           iron, one to three stacked: make boards|iron, stack 1|2|3
//   barrel  1 x 1: barrels 0.6 m across and 0.9 m high, of staves with
//           hoops or an iron drum, one or two to a tile: make staves|drum,
//           count 1|2, paint (of a drum) green|blue|red|ochre
//   lamp    1 x 1: a street lamp: a lantern on an iron post, or an electric
//           lamp with its head on an arm. By day the glass of the lantern
//           shows the sky; lit at dusk (in the biome twilight), when its
//           light flickers a little in the loop of kSmokeFrames frames:
//           make lantern|electric
//   sign    1 x 1 on one post, 2 x 1 on two: a board that shows an arrow,
//           bars or nothing, never letters: shows arrow|bars|blank, points
//           east|west (where the arrow points), paint green|blue|red|ochre
//   goods   1 x 1 to 3 x 2 (its own size 3 x 2): crates, barrels and sacks.
//           They are laid out by Eden growth from a cell on the back row of
//           the rectangle: the cells taken first have the highest stacks,
//           crates stand three high only on the back row of a pile two rows
//           deep with something before them (two high elsewhere), and a
//           stack in front of another is lower than what stands there (a barrel
//           counts as a crate; a single crate may stand before anything), so
//           that the pile falls toward the front and hides nothing behind
//           it: high 1|2|3 (the highest stack)
//   boiler  2 x 1 to 4 x 2 (its own size 3 x 1), lying east and west: a
//           drum on a firebox of brick, a stack at one end, a panel of
//           meters, a valve with a hand wheel on its front, a safety valve
//           on its top that lets off steam in the loop of kSmokeFrames
//           frames, and the door of the fire, which glows at dusk:
//           make riveted|lagged (the drum: plates of iron, or boards with
//           bands of brass), stack iron|brick, fire west|east (the end of the
//           door; the stack stands at the other)
//   tank    1 x 1 to 3 x 3 (its own size 2 x 2): an upright tank on four
//           legs with cross-braces, banded and riveted, a ladder up its
//           south face and a railing round its top: high 2|3|4 (metres, to
//           the top of the railing), roof flat|cone|dome, paint
//           green|blue|red|ochre
//   engine  2 x 1 to 3 x 2 (its own size 3 x 1): a steam engine on a bed: a
//           cylinder lying east and west, its piston rod, crosshead and
//           connecting rod, and a flywheel standing in a plane that faces
//           the south, three spokes and no hub, which turns once round in
//           the loop of kSmokeFrames frames (so frame kSmokeFrames is frame
//           0) with everything it drives: bed stone|iron, wheel east|west,
//           paint green|blue|red|ochre
//   machine 1 x 1 to 4 x 3 (its own size 2 x 2): a machine that is no
//           particular machine, generated whole: a body (a box, an upright
//           drum or a drum lying east and west) and up to two more volumes
//           (a pair of side boxes, a dome, a cone, a hopper, a housing, a
//           plinth, a lean pipe stack), all mirrored about the line from
//           north to south through its middle. The faces it shows are cut
//           into cells a quarter of a tile wide, in rows, and what each cell
//           holds (a plain panel, louvres, a meter, a hatch, a seam of
//           rivets, a pipe to the next volume, or, in the middle column only,
//           a valve) is a row of an automaton that treats its left and its
//           right neighbour alike (rule 90 or 150), run down the rows from a
//           start that is its own mirror image: so every machine is its own
//           mirror image but for the light, and no two seeds make the same
//           one: body box|upright|lying, metal iron|copper|brass, paint
//           green|blue|red|ochre
//
// Weather (0 new, 1 worn, 2 old) greys wood, flakes paint, rusts iron,
// browns copper and greens it along its top, and lays grime at the foot of
// what stands, as on buildings; in frost snow lies on what faces up.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// An object is kept in a Building whose kind is the name of an object kind:
// x, y its top left tile, w, h the tiles it stands on, its choices in the
// fields that object_choice() names, and its seed.
struct ObjectKind {
    const char* name;
    int w, h;                        // its own size, in tiles
    int min_w, min_h, max_w, max_h;  // the sizes it may have
    // How far beyond its rectangle it may draw, on tiles of 32 pixels: up
    // the screen, the most that it stands (with its steam) above the top of
    // its rectangle; its shadow falls within building_reach.
    int reach;
    const char* note;
};
const std::vector<ObjectKind>& object_kinds();
const ObjectKind* find_object_kind(std::string_view name);
// How far beyond its rectangle an object of a kind may draw on tiles of
// `tile` pixels: the kind's reach, in proportion to the tile; the most that
// any kind reaches for a kind that does not exist.
int object_reach(std::string_view kind, int tile = kBuildingTile);
// The choices of a kind of object, by the names that maps use (see above);
// the value of a choice is its place in the list. Empty for a kind that does
// not exist.
const std::vector<BuildingChoice>& object_choices(std::string_view kind);
// The choice of that key on an object, to read or set; null (or -1) if its
// kind has none of that name.
int* object_choice(Building& b, std::string_view key);
int object_choice(const Building& b, std::string_view key);

// Says what is wrong with an object on a map of W x H tiles, if anything is:
// a kind that does not exist, a size the kind does not have, a place off the
// map, a choice out of its list.
bool check_object(const Building& b, int W, int H, std::string& error);
// The object with every choice made: those left at -1 chosen by its seed
// (made from the map's seed and its place if it has none), drawn in a fixed
// order. They do not depend on the size of the tiles.
Building settled_object(const Building& b, uint64_t map_seed);

// An object alone, drawn for tiles of `tile` pixels on a transparent picture
// of its rectangle with object_reach(kind, tile) pixels around it, in a frame
// of the loop; `weather` 0 new, 1 worn, 2 old.
Image draw_object(const Building& b, const Tint& tint, uint64_t map_seed, int weather = 0, int frame = 0, int tile = kBuildingTile);
// The tiles of the map an object stands on: its rectangle.
std::vector<Box> object_ground(const Building& b);
// Does a pipe that ends beside it run on into it (a boiler, a tank, an
// engine, a machine; see line_grid in sheets.hpp)?
bool object_takes_pipes(std::string_view kind);
// Does it move in that world (a lamp lit at dusk flickers, a boiler lets off
// steam, an engine turns)?
bool object_moves(const Building& b, const Tint& tint, uint64_t map_seed);
// How many frames the objects of a map have in a world: kSmokeFrames if one
// of them moves, else 1.
int object_frames(const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed);
// Where a thing of the detail layer may not stand on a map of W x H tiles of
// `tile` pixels: every pixel that its objects draw in any frame of their
// loop, with their shadows and their steam (1 there, 0 elsewhere, row by row,
// W * tile pixels to a row). A thing whose picture lies on one of them is
// left out, so that a thing never stands on an object nor covers it, and a
// thin object (a lamp, a sign) keeps no more than its own pixels clear.
std::vector<uint8_t> object_keep_out(const std::vector<Building>& objects, int W, int H, const Tint& tint, uint64_t map_seed, int weather = 0,
                                     int tile = kBuildingTile);

// What stands on a map: its buildings and its objects, drawn together from
// north to south by the foot of their fronts (the last row of a building's
// rectangle, of an object's ground), each over what stands behind it; the far
// sides of town walls before everything else. So a lamp in the street stands
// in front of the house behind it. Transparent where nothing stands.
Image draw_standing(const std::vector<Building>& buildings, const std::vector<Building>& objects, int W, int H, const Tint& tint, uint64_t map_seed,
                    int weather = 0, int frame = 0, int tile = kBuildingTile);
// How many frames what stands on a map has: kSmokeFrames if anything of it
// moves (smoke, steam, the lights of a module, a lit lamp, an engine), else 1.
int standing_frames(const std::vector<Building>& buildings, const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed);

}  // namespace spritegen::tiles
