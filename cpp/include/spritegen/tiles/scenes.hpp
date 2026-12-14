// Tile generator: sample maps, and the two ways to render a map (assembled
// from tiles, and whole with real neighbours) that the seam check compares.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/engine.hpp"
#include "spritegen/tiles/lines.hpp"
#include "spritegen/tiles/terrain.hpp"

namespace spritegen::tiles {

// A map of layer indices at the corners of W x H tiles.
struct Scene {
    int W = 0, H = 0;
    std::vector<uint8_t> s;  // (W + 1) x (H + 1)
    uint8_t& at(int i, int j) { return s[static_cast<std::size_t>(j) * (W + 1) + i]; }
    uint8_t get(int i, int j) const { return s[static_cast<std::size_t>(j) * (W + 1) + i]; }
};

// the tile at map cell (i, j): its corner layers and a hashed variant
TileKey key_at(const Scene& sc, int i, int j, uint64_t seed, int frame);

// The scene assembled from tiles, exactly as a game would place them.
Image assemble(TileSet& ts, const Scene& sc, int frame);

// The same scene with the rims computed across the whole map (real
// neighbours instead of each tile's canonical guess). Must equal assemble().
Image render_whole(TileSet& ts, const Scene& sc, int frame);

// Draws `src` over `dst`, pixel by pixel: where `src` is opaque it replaces
// `dst`, where it is partly transparent the two are mixed (alpha is straight,
// not premultiplied). Both pictures have the same size.
void over(Image& dst, const Image& src);

// Top-down sample map: a pond with a sandy shore, a dirt path, a cobbled
// square and a plank floor on grass. Layers: 0 water, 1 sand, 2 dirt,
// 3 grass, 4 cobble, 5 planks.
Scene top_scene(uint64_t seed);
std::vector<LayerDef> top_stack();
// The same map for the terrain tiles (see terrain.hpp), with the grounds of
// top_grounds() (the middle of the pond is deep water) and codes fitted to
// its borders.
TileMap top_map(uint64_t seed, const Staging& g);
// The same scene with two more rows of tiles at the top, for raised ground:
// a plateau (ground 7 of raised_grounds()) runs along the top, and a mound of
// it stands in the lawn. The codes are fitted for raised_grounds(). Without
// `raised` the plateau is plain grass and the codes are fitted for
// top_grounds(): the same map as it looks without raised ground.
TileMap raised_map(uint64_t seed, const Staging& g, bool raised = true);

// A village for village_grounds(): huts under thatch, a dirt road to a
// cobbled square, a pond, and a floor of boards with two rugs on it.
TileMap village_map(uint64_t seed, const Staging& g);
// Badlands for badlands_grounds(): a lake of lava and the stream that feeds
// it, the earth cracked around them; a mesa along the top and a butte; what
// is left of a paved road.
TileMap badlands_map(uint64_t seed, const Staging& g);

// Woods for woods_grounds(): forest on three sides of a glade with a pond in
// it, and a path that comes up through the glade and goes on under the trees.
TileMap woods_map(uint64_t seed, const Staging& g);
// A garden for the same grounds: a hedge maze on a lawn. The maze rule
// (Mazectric, B3/S1234) grows its walls from noise, one cell to a corner of
// the map; a hedge is put around it, a way is cut from the gate to a paved
// court with a pool in the middle, and a path leads to the gate.
TileMap maze_map(uint64_t seed, const Staging& g);
// A town for town_grounds(), at the scale of its buildings: three rows of
// houses, each with a street of cobbles before it, the fronts of the houses
// on its north side; a street from north to south across them all; a square
// of mosaic with a court of glazed tiles in it, on the lowest row; a canal
// along the east side, which the streets cross. town_buildings() gives the
// houses (see buildings.hpp): they stand on the grass between the streets,
// their doors on a street.
TileMap town_map(uint64_t seed, const Staging& g);
std::vector<Building> town_buildings(uint64_t seed, const Staging& g);
// The town's objects (see objects.hpp): lanterns along the quay by the canal
// (one in every four tiles at most) and lamps along the south side of the two
// upper streets (one in every three), one kind to a street, in a rhythm of
// rule 90 that is symmetric along each run, none within two tiles of
// another, none in the columns of the door of the house just north of it nor
// a column either side (such a lamp takes a dead cell of the rhythm next to
// it, or is left out); signs where the street from the north crosses them.
// They keep off the houses and the lines. (`architecture`: that of the
// houses, for where their doors are; see architecture.hpp.)
std::vector<Building> town_objects(uint64_t seed, const Staging& g, int architecture = 0);
// Winter for winter_grounds(): a pond frozen over, with open water in its
// middle, in a field of snow; a patch where the grass shows through, a path
// and a little paving.
TileMap winter_map(uint64_t seed, const Staging& g);
// Works for works_grounds(), at the scale of their buildings: a yard of
// concrete with halls along its top (works_buildings()), their fronts on an
// apron of tread plate; a pit under a grating; room in the yard for plant; a
// canal along the bottom with a quay of riveted iron, and a walk of tread
// plate down the yard and over the canal. 30 x 26 tiles.
TileMap works_map(uint64_t seed, const Staging& g);
std::vector<Building> works_buildings(uint64_t seed, const Staging& g);
// Goods (see objects.hpp) on the apron of most halls, beside the door: the
// way in and a tile on either side of it stay clear, and so do the pipes and
// the walk. And the plant of the yard: a boiler, a tank, an engine and three
// machines in a row south of the main pipe, their fronts on one line, a tile
// apart, off the walk and the pit; each is met by a copper branch from a
// second main in front of them (see works_lines()). (`architecture`: that of
// the halls, for where their doors are.)
std::vector<Building> works_objects(uint64_t seed, const Staging& g, int architecture = 0);
// A station for station_grounds(): plating with two rows of modules
// (station_buildings()), their fronts on decks with loops of light in them,
// a deck from north to south across both rows and down through a yard below
// them, and a pit under a grating with a walk of tread plate round it, among
// the lower row. 28 x 26 tiles.
TileMap station_map(uint64_t seed, const Staging& g);
std::vector<Building> station_buildings(uint64_t seed, const Staging& g);
// The station's yard (see objects.hpp): consoles, racks, a lattice mast and
// a smaller antenna, a coil and machines of the station in a row, their
// fronts on one line, a tile apart (the coil two), off the deck; each but the
// antennas met by a conduit (see station_lines()).
std::vector<Building> station_objects(uint64_t seed, const Staging& g);
// A walled town for town_grounds(): a rampart round a court (see
// walled_buildings()), a moat round the rampart and a causeway over it to the
// gate; in the court a street with a row of houses on it, a square of mosaic
// and glazed tiles before the gate.
TileMap walled_map(uint64_t seed, const Staging& g);
std::vector<Building> walled_buildings(uint64_t seed, const Staging& g);

// The lines of the sample maps (see lines.hpp), laid out with their grounds
// and buildings: they keep to the ground they belong on (a fence to grass,
// a railing to the edge of a quay or a pit, a pipe to the concrete of a
// yard), and where a stretch would be cut short by what lies in its way, it
// ends there. The village: a field in a fence of rails, a garden in white
// pickets, a pen of dry stone by the road. The town: railings along a quay
// by the canal, and pickets across the gardens between the houses of a
// row. The works: a railing round the pit, one along the far bank of the
// canal, copper pipes across the yard (a main under the apron with branches
// into two halls; a second main along the front of the plant, joined to the
// first at the edge of the yard, with a branch of a tile up to the middle of
// each machine's front, where it ends and runs on into it), and poles with
// wires along the far bank. The
// station: conduits across the plating, and in its yard a main along the
// front of its objects with a branch of a tile up into each that takes one.
// The mine (for badlands_grounds()): a
// mesa along the top with two adits, tracks from them down to a loading yard
// of cobbles, with a siding and buffer stops; poles beside the tracks, and a
// line of them from north to south over the siding by the east edge.
std::vector<MapLines> village_lines(uint64_t seed, const Staging& g);
std::vector<MapLines> town_lines(uint64_t seed, const Staging& g);
std::vector<MapLines> works_lines(uint64_t seed, const Staging& g);
std::vector<PoleLine> works_poles(uint64_t seed, const Staging& g);
std::vector<MapLines> station_lines(uint64_t seed, const Staging& g);
TileMap mine_map(uint64_t seed, const Staging& g);
std::vector<MapLines> mine_lines(uint64_t seed, const Staging& g);
std::vector<PoleLine> mine_poles(uint64_t seed, const Staging& g);

// Side-view sample map: rolling ground with a chasm, rock below and an
// outcrop, a floating island, a brick ruin with a doorway in front of a
// background wall, and thin wooden platforms. Main layers: 0 air, 1 soil,
// 2 deep soil, 3 rock, 4 brick.
struct SideScene {
    Scene main, bg, plat;
};

SideScene side_scene(uint64_t seed);
// The same maps for the terrain tiles (see terrain.hpp), drawn in this order:
// the wall in the background (wall_grounds()), the terrain (side_grounds()),
// the platforms (platform_grounds()). The codes are fitted to the borders.
struct SideMaps {
    TileMap wall, terrain, platform;
};
SideMaps side_maps(uint64_t seed, const Staging& g);
// A cave, for the same three stacks: a hill with room for trees on it, and
// under it a cavern in the rock, with a dome, a ledge, and a curtain of rock
// that hangs down to a corner above the floor: all of the cavern can be
// walked. A shaft leads down to it; around the shaft the earth reaches down
// to the roof of the cavern (roots come through there). One platform. Behind
// the cavern and the shaft stands the rock at the back of the cave (ground 2
// of the wall's stack), a corner further than they are open, all around.
SideMaps cave_maps(uint64_t seed, const Staging& g);
std::vector<LayerDef> side_stack();
std::vector<LayerDef> plat_stack();
std::vector<LayerDef> bg_stack();

}  // namespace spritegen::tiles
