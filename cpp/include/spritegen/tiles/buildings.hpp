// Tile generator: buildings, each designed whole from its footprint.
//
// Ground is made of tiles that fit together at their corners. A building is
// made the other way round: a map says where it stands, as a rectangle of
// tiles, and the building is designed for that rectangle as a whole, its
// front laid out about a door in the middle. It is drawn over the ground and
// cut into tiles with everything else when a map is baked (see sheets.hpp).
//
// The scale is that of the tiles. A tile is about a metre, whether it is 16,
// 24 or 32 pixels wide: a person would be a tile wide and one and a half
// high, a storey is two tiles of front, a door a tile wide and one and a half
// high. A building is drawn anew for the size of the tiles (the `tile` that
// the functions that draw or measure one take last, 32 unless told), not
// shrunk: what would not read at a smaller size is drawn simpler there; its
// choices are the same at every size. The rectangle holds
// all that is seen of a building from above and in front, its roof and below
// that its front; the ground under it is hidden. What it draws may reach up
// to building_reach(tile) pixels beyond its rectangle: its shadow on the
// ground to the right and below, the step before its door, its chimney and
// the smoke that rises from it.
//
// Every building is seen in one projection: a point z pixels above the
// ground at a depth gy (on the map, down the screen) is drawn z rows above
// gy. So a wall that faces the south is seen whole; what lies flat or slopes
// is seen from above and keeps its shape, a square a square and a circle a
// circle (the top of a chimney, of a tower, of a stack); a wall that faces
// east or west is not seen; and a line that runs straight back, on the
// ground or along a roof, runs straight up the screen. Roofs rise 0.9 of
// their run: a gable that faces the front stands 0.9 of half the front's
// width above its eaves, and its roof runs straight back from it to the top
// of the rectangle, which must leave it a tile and a half (else the house
// has its gable along the front); the pyramids of slate on towers are
// steeper, and their north faces are not seen.
//
// How a front is laid out: its places for windows are one to a tile, an odd
// number of them, the door in the middle one. Which of them have windows is
// a row of an elementary automaton that treats its left and its right
// neighbour alike (rule 90 or 150), run for a few steps from a start that is
// its own mirror image: so every front is symmetric about its door, and the
// fronts of a street differ. The braces of a timber frame are set the same
// way. Majority rules grow the masses of tone on roofs and walls, and the
// moss of old ones; the puffs of smoke from a chimney are the waves of a
// cyclic automaton that has settled, carried up in a loop of kSmokeFrames
// frames.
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
    int storeys = -1;  // 0 one storey, 1 two
    int wall = -1;     // 0 timber frame and plaster, 1 stone, 2 brick, 3 boards
    int roof = -1;     // 0 wooden shakes, 1 slate, 2 clay pantiles, 3 thatch
    int shape = -1;    // 0 the gable along the front, 1 hipped, 2 the gable facing the front (where its roof has room: see above)
    int paint = -1;    // of shutters and doors: 0 green, 1 blue, 2 red, 3 ochre
    int smoke = -1;    // 0 a cold chimney, 1 smoke rises from it
    // 0: the map's seed and the building's place choose
    uint64_t seed = 0;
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
// use. A house: "storeys" 1 or 2; "wall" timber, stone, brick, boards;
// "roof" shakes, slate, pantiles, thatch; "shape" gable, hip, facing; "paint"
// green, blue, red, ochre; "smoke" no, yes. The value of a choice is its
// place in the list (storeys: one less than the number). Empty for a kind
// that does not exist.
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
// asked for a gable facing the front where its roof has no room to run back
// is refused, the reason naming the height it needs; left to its seed, such
// a house has its gable along the front.)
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
// tiles of `tile` pixels: what the buildings stand on, with their shadows,
// steps and chimneys (the smoke may drift over things).
std::vector<Box> building_keep_out(const std::vector<Building>& list, uint64_t map_seed, int tile = kBuildingTile);

}  // namespace spritegen::tiles
