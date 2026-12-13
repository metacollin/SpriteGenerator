// Tile generator: objects that stand on a map among the buildings: crates,
// barrels, street lamps, signs, goods; boilers, tanks, engines, and machines
// generated whole from a seed; consoles, racks, antennas and coils of a
// station, and machines in its look.
//
// An object is designed whole for its rectangle of tiles, as a building is
// (see buildings.hpp), and at the same scale: a metre is a tile's width, so a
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
// pyramids, domes, discs and rings, seen in the view of what stands, as
// houses are: from the south and above with their tops at a half, so that a
// tile of an object's ground is a metre across and two back. A height shows
// as tall as it is and a run straight back on the ground half as long: the
// top of a crate shows half as deep as its front is high, a level circle (the
// head of a barrel, the top of a tank, a ring rail) is an ellipse twice as
// wide as it is deep, the bands round a barrel or a tank are the front halves
// of such ellipses, and a wheel that stands in a plane facing the south is a
// circle. The view is anchored at the front edge of the rectangle, and the
// kinds stand on one row of tiles (a tank three metres across or a deep
// machine on two), at its front where they are less than two metres deep.
// They are lit by the one light, from the north-west above. Their skins
// (boards and battens, staves and hoops, plates and rows of rivets, courses
// of brick, the panes of a lantern) follow their surfaces; a line of a pixel
// that lies across a top is a row of the screen. Their tones lie in bands by
// the angle to the light as they were designed (a front a tone lighter than
// a face to the east), metal catches a hard highlight, an outline holds them
// against the ground, and their shadows fall on it as the poles' do, 0.4 of
// the height to the east and 0.2 of it to the south on the screen, in two
// steps. Each is drawn anew for the size of the tiles (16, 24 or 32 pixels),
// simpler where a detail would not read; its choices are the same at every
// size.
//
// Nothing of an object looks back like a face: a meter is a rectangle, a
// wheel and a valve have spokes and no hub, a bank of lights shows one light
// or three and more, and round things (wheels, valves, hatches, lamps, the
// ends of drums) never stand as a mirrored pair: they stand on the middle,
// or in rows of three or more. Screens stand alone or three and more in a
// row; an antenna has one light; the ring of a coil shows no dark middle; a
// glowing core is a slot or a band, never a disc.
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
//   goods   1 x 1 to 3 x 1 (its own size 3 x 1): crates, barrels and sacks
//           on cells a metre square, two rows of them to a tile (a tile is
//           two metres back). They are laid out by Eden growth from a cell on
//           the back row: the cells taken first have the highest stacks,
//           crates stand three high only on the back row with something
//           before them (two high on the front row), and a stack in front of
//           another is lower than what stands there (a barrel counts as a
//           crate; a single crate may stand before anything), so that the
//           pile falls toward the front and hides nothing behind it: high
//           1|2|3 (the highest stack)
//   boiler  2 x 1 to 4 x 1 (its own size 3 x 1), lying east and west: a
//           drum on a firebox of brick, a stack at one end, a panel of
//           meters, a valve with a hand wheel on its front, a safety valve
//           on its top that lets off steam in the loop of kSmokeFrames
//           frames, and the door of the fire, which glows at dusk:
//           make riveted|lagged (the drum: plates of iron, or boards with
//           bands of brass), stack iron|brick, fire west|east (the end of the
//           door; the stack stands at the other), size small|large (a drum
//           0.75 m across on a firebox 0.8 m deep, or 1.5 m on one 1.6 m deep)
//   tank    1 x 1 to 3 x 2 (its own size 2 x 1): an upright tank on four
//           legs with cross-braces, as many metres across as the smaller
//           side of its ground (its width, or twice its tiles back), banded
//           and riveted, a ladder up its south face and a railing round its
//           top: high 2|3|4 (metres, to the top of the railing), roof
//           flat|cone|dome, paint green|blue|red|ochre
//   engine  2 x 1 to 3 x 1 (its own size 3 x 1): a steam engine on a bed
//           1.25 m deep: a cylinder lying east and west, its piston rod,
//           crosshead and connecting rod, and a flywheel standing in a plane
//           that faces the south, three spokes and no hub, which turns once
//           round in the loop of kSmokeFrames frames (so frame kSmokeFrames
//           is frame 0) with everything it drives: bed stone|iron, wheel
//           east|west, paint green|blue|red|ochre
//   machine 1 x 1 to 4 x 2 (its own size 2 x 1): a machine that is no
//           particular machine, generated whole on the ground of its
//           rectangle (two metres back to a tile): a body (a box, an upright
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
//           green|blue|red|ochre, make works|station (not left to the seed:
//           works unless the map says station). One of the station is
//           plated, its lights lime, cyan, crimson or amber for its paint, and
//           on the middle of its body's face stands a core, a slot or a band,
//           that glows by a cyclic automaton of kSmokeFrames states which has
//           settled so that every cell moves on a state at every step: frame f
//           shows each cell's state plus f
//   console 1 x 1 to 3 x 1 (its own size 2 x 1): a desk whose top slopes up
//           to a back that holds its screens, one wide one or three and more
//           in a row, showing what rule 30 draws (lines of text as bars, a
//           trace, a grid); keys in rows on the slope, a few lit, never two
//           in a row: screens wide|row, shows text|trace|grid, light
//           cyan|amber|lime, make light|dark, size small|large (its back
//           1.75 m high and 0.9 m deep in all, or 2.2 m and 1.7 m)
//   rack    1 x 1 to 4 x 1 (its own size 2 x 1): a row of cabinets 2 m high,
//           one or three and more, each with a bank of lights in eight rows:
//           rule 30 or 110 run on a ring as wide as the bank, from a start
//           (tried in an order the seed gives) whose orbit comes back in 8,
//           4 or 2 generations and never shows none or two lit lights in a
//           row; row k of a bank in frame f shows generation f + k, so the
//           bank scrolls and frame kSmokeFrames is frame 0: rule 30|110,
//           light cyan|amber|lime, doors solid|mesh, make light|dark
//   antenna 1 x 1 or 2 x 1: a lattice mast (4.7 m on two tiles, so that its
//           shadow from its reach falls within building_reach), a whip, or
//           an array of rods on a frame, with one light at its top that
//           blinks in the loop: make mast|whip|array, light red|amber, paint
//           plain|bands
//   coil    1 x 1 or 2 x 1: a coil wound with fine turns of wire on a base,
//           a ring on top whose hole is capped; arcs grown from the ring by
//           diffusion-limited aggregation, of which the four longest
//           streamers are kept, those of frame f from a seed of f mod
//           kSmokeFrames: base box|drum, wire copper|brass, arcs
//           cyan|white
//
// What glows (screens, keys, lights, arcs, a core) is brightest at dusk (in
// the biome twilight) and dimmer by day, and casts no shadow.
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
// The same object drawn as everything that stood was seen at first, with its
// ground in full (a run straight back as long as it is), to compare with the
// view of what stands: on a picture with h tiles more of room around it (it
// stands higher on the screen).
Image draw_object_first_view(const Building& b, const Tint& tint, uint64_t map_seed, int weather = 0, int frame = 0, int tile = kBuildingTile);
// The tiles of the map an object stands on: its rectangle.
std::vector<Box> object_ground(const Building& b);
// Does a line of that kind (see lines.hpp) that ends beside an object of
// that kind run on into it (see line_grid in sheets.hpp)? A pipe runs into a
// boiler, a tank, an engine or a machine; a conduit into a console, a rack, a
// coil or a machine.
bool object_takes_line(std::string_view kind, std::string_view line);
// ... a pipe: object_takes_line(kind, "pipe").
bool object_takes_pipes(std::string_view kind);
// Where a line runs on into an object: the line's end at tile (x, y) of the
// map, the side of that tile by which it runs on (kLineN, kLineE, kLineS or
// kLineW of lines.hpp), and the kind and design of the line (see
// map_inlets in sheets.hpp). The object it runs into draws an inlet there,
// the line carried on from the edge of its rectangle to its face (or in under
// it), so that the line meets it with no ground between.
struct ObjectInlet {
    int x = 0, y = 0;
    uint8_t side = 0;
    std::string line;
    int design = 0;
    bool operator==(const ObjectInlet& o) const { return x == o.x && y == o.y && side == o.side && line == o.line && design == o.design; }
};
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
                                     int tile = kBuildingTile, const std::vector<ObjectInlet>& inlets = {});

// What stands on a map: its buildings and its objects, drawn together from
// north to south by the foot of their fronts (the last row of a building's
// rectangle, of an object's ground), each over what stands behind it; the far
// sides of town walls before everything else. So a lamp in the street stands
// in front of the house behind it. The objects draw the inlets of the lines
// that run on into them. Transparent where nothing stands.
Image draw_standing(const std::vector<Building>& buildings, const std::vector<Building>& objects, int W, int H, const Tint& tint, uint64_t map_seed,
                    int weather = 0, int frame = 0, int tile = kBuildingTile, const std::vector<ObjectInlet>& inlets = {});
// How many frames what stands on a map has: kSmokeFrames if anything of it
// moves (smoke, steam, the lights of a module, a lit lamp, an engine), else 1.
int standing_frames(const std::vector<Building>& buildings, const std::vector<Building>& objects, const Tint& tint, uint64_t map_seed);

}  // namespace spritegen::tiles
