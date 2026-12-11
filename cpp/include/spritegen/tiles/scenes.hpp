// Tile generator: sample maps, and the two ways to render a map (assembled
// from tiles, and whole with real neighbours) that the seam check compares.
#pragma once

#include <cstdint>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/engine.hpp"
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
std::vector<LayerDef> side_stack();
std::vector<LayerDef> plat_stack();
std::vector<LayerDef> bg_stack();

}  // namespace spritegen::tiles
