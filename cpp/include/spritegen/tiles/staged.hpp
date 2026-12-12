// Tile generator: staged layouts, for details that cross tile borders.
//
// Every corner of a map carries a small code besides its terrain. A layout
// is put together from three kinds of blocks, each a function of the codes
// around it and of nothing else:
//
//   patch      2b x 2b pixels around a corner            its own code
//   strip      along an edge, between two patches        the codes of its two corners
//   interior   the middle of a tile                      the codes of its four corners, and a variant
//
// (b is the band, 8 pixels for 32-pixel tiles: a tile is a 4 x 4 grid of
// 8-pixel squares, of which the outer ring belongs to patches and strips.)
//
// The blocks are made in that order, and each stage runs its automaton with
// the blocks before it held fixed: a strip grows between its two patches, an
// interior inside its frame. So the world within b pixels of a tile's border
// depends only on that tile's four corner codes, and the tile on either side
// of an edge sees the same strip. A tile can be drawn on a canvas that
// extends b pixels beyond it, from its codes alone, and the drawing agrees
// with that of the whole map as long as the drawing rules reach no further
// than the band allows (see Staging::smooth).
//
// Stones and the anchors of stamped elements (tufts, pebbles) are not made
// block by block. A later block would have to keep its distance from what the
// earlier ones hold, which thins out one side of every block border and
// crowds the other. They sit on lattices that repeat with the tile instead:
// every site holds one seed or one anchor, moved off its site by a random
// amount, and belongs to one owner (a corner, an edge or the inside of a
// tile), whose codes decide that amount.
//
// An anchor belongs to the owner of the block its site lies in. The elements
// of an edge are kept clear of the tiles beyond its two corners, and those of
// a tile clear of all other tiles, by the reach of the smoothing, and by two
// pixels at least (what is drawn around an element reaches that far): a tile
// knows every element that shows in it or near it.
//
// A stone is the set of cells that its seed reaches before any other seed
// does. For that to depend on a few codes only, seeds are confined: a seed
// may claim a cell only if every tile that needs to know the cell's stone
// knows the seed. The seeds of a corner claim cells within T - b pixels of
// it, those of an edge cells between its two patches, a tile's own seeds
// cells of its interior. A site whose stone would cross such a limit belongs
// to a corner, so the limits seldom show (Stones::confined counts where they
// do). What a stone looks like may depend on more codes than where it lies:
// its id comes from the owner of the block its site lies in, and the stone is
// confined to where only tiles that know this owner show it.
//
// A cell is a joint when the cell to its right or below belongs to another
// stone. In a tile's layout that cannot be told for the last column and row,
// so a drawing rule that reads stones may reach one pixel less far than the
// band allows otherwise.
//
// With one code the corners are all alike: the classic case, in which any
// two tiles of a set fit together.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "spritegen/tiles/layout.hpp"

namespace spritegen::tiles {

struct Staging {
    int T = 32;        // tile size in pixels
    int band = 8;      // b: a tile knows the world this far beyond its border
    // Reach of the anti-aliasing the tiles are finished with. What a drawing
    // rule reads to set the ink of a pixel must lie within band - smooth
    // pixels of it (within band for crisp details, which are not smoothed);
    // one pixel less where it reads stones.
    int smooth = 3;
    // Values a corner code can take. 1 gives the classic sets. With more, less
    // comes back: a patch at one corner in `codes`, a strip at one edge in
    // codes * codes. (Three is the least with which a map can make its borders
    // lean either way; see fit_codes in terrain.hpp.)
    int codes = 4;
    int variants = 4;  // interiors per combination of corner codes
};

// The tile sizes there are: 16, 24 and 32 pixels.
const std::vector<int>& tile_sizes();
bool is_tile_size(int T);
// The staging of tiles of T pixels (one of tile_sizes()): a band of a quarter
// of a tile. Tiles of 32 pixels are smoothed as before (reach 3); those of 24
// lightly (reach 2: runs of three pixels only); those of 16 not at all, as
// tiles that small are drawn by hand. The rules that draw them read as far as
// the band less the smoothing allows: 5, 4 and 4 pixels.
Staging staging_for(int T);

// The corner codes of a map of W x H tiles and the variant of each tile.
struct CodeMap {
    int W = 0, H = 0;
    bool wrap = false;             // the map repeats: corner column W is column 0 again
    std::vector<uint8_t> code;     // per corner: (W + 1) x (H + 1), or W x H with wrap
    std::vector<uint8_t> variant;  // per tile: W x H
    CodeMap() = default;
    CodeMap(int W_, int H_, bool wrap_);
    int cols() const { return wrap ? W : W + 1; }  // corners per row
    int rows() const { return wrap ? H : H + 1; }
    std::size_t corner(int i, int j) const;        // index into `code`
    std::size_t tile(int i, int j) const;          // index into `variant`
    uint8_t code_at(int i, int j) const { return code[corner(i, j)]; }
    uint8_t variant_at(int i, int j) const { return variant[tile(i, j)]; }
};

// Codes and variants from hashes of the positions. Corners that lie side by
// side get different codes where the number of codes allows it.
CodeMap hashed_codes(int W, int H, bool wrap, const Staging& g, uint64_t seed);
// The map of the single tile (i, j) of `m`.
CodeMap tile_codes(const CodeMap& m, int i, int j);

// Makes and keeps the blocks. One source serves all tiles of a set: a block
// is made once and reused wherever its codes come up again.
class StagedSource {
public:
    StagedSource(const Staging& g, uint64_t seed);
    ~StagedSource();
    StagedSource(const StagedSource&) = delete;
    StagedSource& operator=(const StagedSource&) = delete;
    const Staging& staging() const;
    uint64_t seed() const;

private:
    friend class StagedLayout;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The layout of a map, for one material. Without wrap it covers the map and
// a margin of one band around it, so that pixel (0, 0) lies at (-b, -b) in
// the world; with wrap it covers the map exactly.
class StagedLayout final : public Layout {
public:
    // `material` keeps the layouts of different materials apart.
    StagedLayout(StagedSource& source, uint64_t material, const CodeMap& map);
    Grid blobs(uint64_t key, const LifeRule& rule, double density, int steps) override;
    using Layout::pattern;
    Grid pattern(uint64_t key, const TuringParams& p, double density, int steps) override;
    // The seeds lie on a lattice with about as many of them as scattering at
    // the given distances would place: for 32-pixel tiles and stones some ten
    // pixels wide, three to a row and four rows to a tile, every other row
    // moved sideways by half a stone. RaceParams::reach is counted from the seed.
    Stones stones(uint64_t key, const SeedParams& s, const RaceParams& r) override;
    // Elements wider or higher than T - 2 * smooth can only sit on corners.
    std::vector<Spot> spots(uint64_t key, double min_dist, int fw, int fh) override;
    Grid noise(uint64_t key) override;
    // The box may be up to T - 2 * smooth pixels wide and high, and belongs to
    // the corner nearest to its centre.
    uint64_t box_id(uint64_t key, int x, int y, int w, int h) override;

private:
    template <class Field>
    Grid field(const Field& f);
    void put(Grid& out, const Grid& block, int wx, int wy) const;
    StagedSource& source_;
    uint64_t material_;
    CodeMap map_;
};

}  // namespace spritegen::tiles
