// Tile generator: buildings, each designed whole from its footprint.
//
// Ground is made of tiles that fit together at their corners. A building is
// made the other way round: a map says where it stands, as a rectangle of
// tiles, and the building is designed for that rectangle as a whole: a few
// volumes on a plan that a grammar grows from its seed and its rectangle, each
// under a roof of its own. A house: a main block; wings toward the street, a
// tower, a wing behind, annexes, a porch, a turret. A hall of a works: a main
// hall under a gable, a lantern, a sawtooth of north lights or a gable to the
// street; an office, a lean-to, an entrance block, a loading canopy; its
// stack. A town wall: walls round a court with walks and battlements, towers
// at the corners and along long walls, a gatehouse. A module of a station: a
// main module and a lower wing, an airlock, a dome or a mast on its roof among
// vents and solar cells. It is drawn over the ground and cut into tiles with
// everything else when a map is baked (see sheets.hpp).
//
// The scale is that of the tiles. A tile is about a metre, whether it is 16,
// 24 or 32 pixels wide: a person would be a tile wide and one and a half
// high, a storey is two tiles of front, a door a tile wide and one and a half
// high. A building is drawn anew for the size of the tiles (the `tile` that
// the functions that draw or measure one take last, 32 unless told), not
// shrunk: what would not read at a smaller size is drawn simpler there; its
// choices are the same at every size. The rectangle holds all that is seen of
// a building from above and in front, its roofs and below them its fronts; of
// a house, what its volumes leave of it shows the ground: its garden. What it
// draws may reach up to building_reach(tile) pixels beyond its rectangle: its
// shadow on the ground to the right and below, the step before its door, its
// chimney and the smoke that rises from it.
//
// Every building is seen in one view, as everything that stands is (see
// Projection in solids.hpp): a height shows as tall as it is, a run straight
// back on the ground half as long (a tile of a building's rectangle holds a
// metre of ground across and two back). So a wall that faces the south is
// seen whole; what lies flat is seen from above, half as deep as it is, a
// level circle an ellipse twice as wide as it is deep (the top of a stack, a
// tower, a dome); a wall that faces east or west is not seen; and a line that
// runs straight back, on the ground or along a roof, runs straight up the
// screen. The roofs of houses rise 0.9 of their run, those of halls 0.5; a
// gable that faces the front stands as high above its eaves as its pitch
// makes half its width, and its roof runs straight back from it; the cones
// and pyramids of towers are steeper. Where the roofs of a building meet, the
// nearer surface is drawn, so that a lower roof runs into a higher one in a
// valley.
//
// How a front is laid out: its places for windows are one to a tile, laid
// about its middle or its door (an odd number of them about a door, the door
// in the middle one). Which of them have windows is a row of an elementary
// automaton that treats its left and its right neighbour alike (rule 90 or
// 150), run for a few steps from a start that is its own mirror image: so
// every front is symmetric about its middle or its door, and the fronts of a
// street differ. The braces of a timber frame are set the same way. Majority
// rules grow the masses of tone on roofs and walls, and the moss of old ones;
// the puffs of smoke from a chimney are the waves of a cyclic automaton that
// has settled, carried up in a loop of kSmokeFrames frames.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// The pixels to a tile that buildings are drawn for unless told otherwise.
constexpr int kBuildingTile = 32;
// How far beyond its rectangle a building may draw, on tiles of 32 pixels;
// on smaller tiles as far in proportion (building_reach).
constexpr int kBuildingReach = 64;
// ... on tiles of `tile` pixels: kBuildingReach scaled (32 at 16, 48 at 24).
int building_reach(int tile = kBuildingTile);
// The loop of the smoke, at every size.
constexpr int kSmokeFrames = 8;

struct Building {
    std::string kind = "house";
    int x = 0, y = 0;  // its top left tile
    int w = 0, h = 0;  // its size in tiles
    // How it looks: each a place in its list of building_choices(), and
    // each left at -1 made by the building's seed.
    int storeys = -1;  // 0 one storey, 1 two (a house: of its main block)
    int wall = -1;     // 0 timber frame and plaster, 1 stone, 2 brick, 3 boards
    int roof = -1;     // 0 wooden shakes, 1 slate, 2 clay pantiles, 3 thatch
    int shape = -1;    // of the main roof: 0 the gable along the front, 1 hipped, 2 the gable facing the front (where it has room)
    int paint = -1;    // of shutters and doors: 0 green, 1 blue, 2 red, 3 ochre
    int smoke = -1;    // 0 a cold chimney, 1 smoke rises from it
    int plan = -1;     // a house: 0 a block, 1 an L (a wing toward the street at one end), 2 a T (a wing in the middle, its
                       // gable to the street), 3 a U (wings at both ends), 4 a tower at a front corner
    int adds = -1;     // a house: how many more parts (0 to 3): a wing behind, an annex on a side, a porch, a turret
    // 0: the map's seed and the building's place choose
    uint64_t seed = 0;
    // An object that is a thing of a record (see craft.hpp): the number the
    // record is registered by (register_thing). -1: a hand-made kind. It is
    // made from the object's name where the object is used, and is no part of
    // what two objects are compared by.
    int thing = -1;
    // Its architecture, by its number (see architecture.hpp): 0 the classic one. It is not one of the choices: a seed
    // does not make it; a map says it (for all its buildings, or for one).
    int architecture = 0;
    bool operator==(const Building& o) const;
};

// What kinds of building there are, and how large each may be.
struct BuildingKind {
    const char* name;
    int min_w, min_h, max_w, max_h;  // tiles
    const char* note;
};
const std::vector<BuildingKind>& building_kinds();
const BuildingKind* find_building_kind(std::string_view name);

// The choices a kind of building has, by the names that maps written as text
// use. A house: "storeys" 1 or 2 (of its main block); "wall" timber, stone,
// brick, boards; "roof" shakes, slate, pantiles, thatch (its main block's:
// other parts may differ); "shape" gable, hip, facing (of its main roof);
// "paint" green, blue, red, ochre; "smoke" no, yes; "plan" block, ell, tee,
// you, tower; "adds" 0 to 3 (more parts). The value of a choice is its place
// in the list (storeys: one less than the number). Empty for a kind that does
// not exist.
struct BuildingChoice {
    const char* key;
    std::vector<const char*> values;
};
const std::vector<BuildingChoice>& building_choices(std::string_view kind);
// The choice of that key on a building, to read or set; null if there is none.
int* building_choice(Building& b, std::string_view key);
int building_choice(const Building& b, std::string_view key);

// Says what is wrong with a building on a map of W x H tiles of `tile`
// pixels, if anything is. (A town wall needs room for its court, which is
// measured in pixels; the walls are of the same size in tiles at every size
// of tile, so what is refused at one size is refused at the others. A house
// asked for what its rectangle has no room for, a plan, two storeys, a gable
// facing the front, more parts, is refused, the reason naming the size it
// needs; what is left to its seed, the seed chooses so that it fits.)
bool check_building(const Building& b, int W, int H, std::string& error, int tile = kBuildingTile);
// The building with every choice made: those left to the seed decided by it,
// and the seed itself set. The choices do not depend on the size of the tiles.
Building settled(const Building& b, uint64_t map_seed);

// A building alone, drawn for tiles of `tile` pixels, on a transparent
// picture of its rectangle with building_reach(tile) pixels around it, in a
// frame of the smoke's loop; `weather` as for built grounds (0 new, 1 worn,
// 2 old).
Image draw_building(const Building& b, const Tint& tint, uint64_t map_seed, int weather = 0, int frame = 0, int tile = kBuildingTile);
// All buildings of a map of W x H tiles of `tile` pixels, drawn from north to
// south (by the foot of their fronts), each over those behind it. Transparent
// where none stands.
Image draw_buildings(const std::vector<Building>& list, int W, int H, const Tint& tint, uint64_t map_seed, int weather = 0, int frame = 0,
                     int tile = kBuildingTile);
// Where a building's door and windows are, in pixels of the map of tiles of
// `tile` pixels (a game puts the way in at the door): the door first.
struct BuildingOpening {
    bool door = false;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // [x0, x1) x [y0, y1)
};
std::vector<BuildingOpening> building_openings(const Building& b, uint64_t map_seed, int tile = kBuildingTile);
// The parts of a building besides its main volume, as its plan lays them out:
// of a house "wing" (each wing toward the street), "wing behind", "annex",
// "porch", "tower" (of a house of plan tower), "turret"; of a hall "office",
// "lean-to", "entrance", "canopy"; of a module "wing", "airlock", "dome",
// "mast"; of a rampart its gatehouse ("gatehouse", "gatehouse with towers")
// and a "wall tower" for each tower between its corners.
std::vector<std::string> building_parts(const Building& b, uint64_t map_seed);
// Where the details of a house show, in pixels of the map of tiles of `tile`
// pixels (for sheets that show them close): "door", "window" (the first of
// its main front), "dormer", "chimney", "ridge" (the middle of the main
// ridge), "valley" (where a wing's roof runs into the main roof), "gutter"
// (the middle of the main gutter), each where the house has one.
struct HouseDetail {
    std::string name;
    int x = 0, y = 0;
};
std::vector<HouseDetail> house_details(const Building& b, uint64_t map_seed, int tile = kBuildingTile);
// How many frames the buildings of a map have: kSmokeFrames if smoke rises
// from any of them, else 1.
int building_frames(const std::vector<Building>& list, uint64_t map_seed);
// A rectangle: [x0, x1) x [y0, y1).
struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};
// The tiles of the map that a building stands on: its rectangle, or for a
// building with a court (a town wall) the parts of it that are not the court,
// which may depend on its choices (as the seed makes them) and is worked out
// in pixels of tiles of `tile` pixels (it comes to the same tiles at every
// size). Two buildings of a map may not stand on one tile.
std::vector<Box> building_ground(const Building& b, uint64_t map_seed, int tile = kBuildingTile);
// Where a thing of the detail layer may not stand, in pixels of the map of
// tiles of `tile` pixels: every pixel a building draws but its smoke (which
// may drift over things), its shadow and its step among them, as runs along
// the rows, so that a garden or a court takes things.
std::vector<Box> building_keep_out(const std::vector<Building>& list, uint64_t map_seed, int tile = kBuildingTile);

}  // namespace spritegen::tiles
