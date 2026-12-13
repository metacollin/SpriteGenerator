// Tile generator: lines across tiles. Fences, railings, low walls, pipes,
// conduits and rails, in a layer of their own over the ground; and poles
// with wires, which are drawn whole like buildings.
//
// A line runs through the tiles it is on. Each tile of a line has a mask of
// the sides that the line leaves it by,
//
//     N 1, E 2, S 4, W 8,
//
// so there are 16 shapes of every kind of line: 0 is no line, 1, 2, 4 and 8
// are ends (drawn as ends: a stout post, a cap, a buffer stop), 5 and 10
// run straight on, and the others turn or branch. On a map the tiles of a
// line are given, and the mask of each is the set of its four neighbours
// that are on the same line (the usual rule of autotiles).
//
// Inside a tile the runs meet at its node, which lies in the middle of the
// tile across and, for a line that stands up, low in it, low enough that a
// post standing on it stays in its own tile. A line runs on the ground of
// the map (a row of the ground is a row of the screen), and what stands
// along it is seen in the view of what stands, as houses and objects are
// (see Projection in solids.hpp), anchored at the front edge of its tile: a
// point z pixels above the ground at row gy is drawn on row gy - z, and a
// part so many pixels deep from north to south (the top of a wall, a kerb,
// the casing of a conduit, the gauge of a track) shows half as many rows.
// What repeats along a line or across a top (posts, pickets, sleepers,
// courses, joints, the rails of a track) is laid out in rows and columns of
// the screen. LineLook::first_view draws a line with the ground in full, to
// compare.
//
// A tile is drawn from what it may know: its own mask and fitting, and the
// four edges it shares. Its picture is put together from pieces:
//
//   * the node: what the tile draws by itself (a post, an elbow, a
//     junction box, the curve of a track, a fitting); it stays in the tile,
//     its anti-aliasing reaching no further than that of the ground tiles
//     (see Staging::smooth);
//   * the runs: what lies between the nodes of two neighbouring tiles (rails
//     between posts, a pipe on its brackets, the courses of a wall). A run
//     depends on nothing but the edge it crosses: the kind, the design, the
//     world (biome, style, weather, seed) and the size of the tiles. It
//     stays in its two tiles. What stands up in a run from north to south
//     shows in the tile above it, which knows the run: it is that tile's own
//     edge to the south.
//
// So two tiles that agree on an edge fit together there, and a map put
// together from tiles is the map drawn whole (LineDrawer::draw), pixel for
// pixel. Nothing in a run depends on where it lies: a run of a kind is the
// same at every edge, and the tiles of a static set (see sheets.hpp) are
// the tiles of a baked map.
//
// What varies along a line are its fittings, at the nodes of straight tiles
// (a flange, a valve, a lamp on a railing, a post with a cap): a tile's
// variant. On a baked map they come from an elementary automaton read along
// each straight run of a line (fit_fittings); in a static set they are cells
// of their own. A kind may also lay the middle of its straight tiles in
// patterns (the stones of a dry-stone wall): a tile's pattern, drawn by its
// node, which re-lays what the runs drew there between joints that the runs
// share, so that the seams stay as they are. On a baked map the pattern of a
// tile comes from the seed and the tile's place; in a static set each pattern
// is a cell of its own.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

// The sides of a tile that a line leaves it by.
enum : uint8_t { kLineN = 1, kLineE = 2, kLineS = 4, kLineW = 8 };
// The loop of what moves along a line (the pulses of a conduit): that of
// the decks of a station.
constexpr int kLineFrames = 8;

// A kind of line.
struct LineKind {
    const char* name;  // "fence", "railing", "wall", "pipe", "conduit", "rails"
    const char* note;  // what it is, in a line
    // Its designs, by the names that maps use: the first is what a map gets
    // when it names none.
    std::vector<const char*> designs;
    // What the fittings of straight tiles are: variant k (from 1) carries
    // fittings[k - 1]; variant 0 is plain.
    std::vector<const char*> fittings;
    int frames = 1;      // 1, or kLineFrames for a line that moves
    bool stands = true;  // it stands up (and its node lies low in the tile)
    // How many patterns the middle of a straight tile without a fitting comes
    // in (pattern 0 is what the runs lay there): 1 for most kinds.
    int patterns = 1;
};
const std::vector<LineKind>& line_kinds();
const LineKind* find_line_kind(std::string_view name);
// The number of a design of a kind by its name; -1 if it has none of that name.
int find_line_design(const LineKind& kind, std::string_view design);

// What a line is drawn as.
struct LineLook {
    std::string kind = "fence";
    int design = 0;  // counts around the kind's designs
    Tint tint;
    int weather = 0;  // as for built grounds: 0 new, 1 worn, 2 old
    int tile = 32;    // pixels to a tile: 16, 24 or 32
    uint64_t seed = 1;
    // Drawn in the first view, with the ground in full (a part as many rows
    // deep as it is pixels deep), to compare with the view of what stands.
    bool first_view = false;
};

// A tile of a line: its mask, the fitting at its node (0: none; a fitting on
// a tile that is not straight counts as none), and the pattern of its middle
// (0: as the runs lay it; a pattern counts only on a straight tile without a
// fitting, of a kind that has patterns).
struct LineTile {
    uint8_t mask = 0;
    uint8_t variant = 0;
    uint8_t pattern = 0;
    bool operator==(const LineTile& o) const { return mask == o.mask && variant == o.variant && pattern == o.pattern; }
};
inline bool straight_mask(uint8_t mask) { return mask == (kLineN | kLineS) || mask == (kLineE | kLineW); }

// A line on a map of W x H tiles: where it is, and the fitting of each tile.
struct LineGrid {
    int W = 0, H = 0;
    std::vector<uint8_t> on;       // W x H, row by row: 1 where the line is
    std::vector<uint8_t> variant;  // W x H: the fitting of each tile (0 none)
    std::vector<uint8_t> pattern;  // W x H: the pattern of the middle of each tile (0 as the runs lay it)
    // W x H: the side by which an end of the line runs on into what stands
    // beside it, drawn as if the line went on there (a pipe into a machine:
    // see line_grid in sheets.hpp); 0 elsewhere
    std::vector<uint8_t> into;
    LineGrid() = default;
    LineGrid(int W_, int H_)
        : W(W_), H(H_), on(static_cast<std::size_t>(W_) * H_, 0), variant(on.size(), 0), pattern(on.size(), 0), into(on.size(), 0) {}
    bool at(int i, int j) const { return i >= 0 && j >= 0 && i < W && j < H && on[static_cast<std::size_t>(j) * W + i] != 0; }
    // The sides by which the line leaves the tile: its neighbours on the line,
    // and the side it runs on into what stands beside it; 0 off the line.
    uint8_t mask(int i, int j) const;
    LineTile tile(int i, int j) const;
};

// A line over the ground of a map (see sheets.hpp): its kind, its design
// (a place in the kind's list), and the tiles it is on, W x H of them, row
// by row (1 where it is). A tile of a line must have a neighbour on it: the
// shape of every tile is its neighbours on the line.
struct MapLines {
    std::string kind;
    int design = 0;
    std::vector<uint8_t> on;
};

// Chooses the fittings of a line: every straight run of it (tiles of mask 5
// one under the other, or of mask 10 side by side, between two tiles that
// are not straight) is a row of cells of rule 90 run for a few steps from a
// start that is its own mirror image, as the windows of a front are; a tile
// whose cell is alive and stands alone gets a fitting, the same at both ends
// of the run. So most of a line is plain, and its fittings lie symmetric
// along each straight stretch. Then, for a kind with patterns, the pattern of
// every straight tile without a fitting: a hash of the seed, the salt and the
// tile's place, not the automaton, so that the stones of a wall keep no
// rhythm. `salt` keeps the lines of a map apart.
void fit_fittings(LineGrid& grid, const LineKind& kind, uint64_t seed, uint64_t salt = 0);

// Where a line that lies low (a pipe, a conduit) lies across its tile on
// tiles of `tile` pixels, in the view of what stands, for what is joined to
// it (the inlet of an object that it runs on into): a run from north to
// south has its middle at column nx of its tile, one from west to east lies
// along ground row ny; a pipe is round, of radius `half`, its axis `height`
// pixels up, over the middle of row ny from west to east; a conduit a casing
// 2 half pixels wide and `height` high, its channel of light along its top,
// whose sides lie on the edges of pixels: across a run from north to south
// from column nx + west to nx + east, across one from west to east from the
// ground row ny + north to ny + south (it covers the rows before that one).
// For another kind, half is 0.
struct LineSection {
    int nx = 16, ny = 16;
    double half = 0, height = 0;
    bool round = true;
    int west = 0, east = 0, north = 0, south = 0;
};
LineSection line_section(std::string_view kind, int tile);

// Draws the tiles of a kind of line, and maps of it.
class LineDrawer {
public:
    explicit LineDrawer(const LineLook& look);
    ~LineDrawer();
    LineDrawer(const LineDrawer&) = delete;
    LineDrawer& operator=(const LineDrawer&) = delete;

    const LineKind& kind() const;
    const LineLook& look() const;
    int tile_size() const;
    int frames() const;    // of its loop: 1 if nothing moves
    int fittings() const;  // variants beyond 0 that a straight tile can have
    int patterns() const;  // patterns of the middle of a straight tile, 0 included
    // A tile in a frame of the loop (a frame counts around it); made when
    // first asked for, then kept. Transparent where there is nothing.
    const Image& tile(LineTile t, int frame = 0);
    // The line drawn whole over a transparent picture of the map. The same
    // picture as assemble().
    Image draw(const LineGrid& grid, int frame = 0) const;
    // The line put together from its tiles, as a game does it.
    Image assemble(const LineGrid& grid, int frame = 0);

    // For checks of the rule above: what one piece draws alone, on a
    // picture of 5 x 5 tiles whose middle tile is the tile the piece
    // belongs to. A node (of that tile, with its mask, variant and pattern), or the
    // run that leaves it to the east (`run` 1) or to the south (`run` 2).
    // `ink` is 1 where the piece draws or takes away what is drawn, `shade`
    // where its shadow falls (as drawn, before the anti-aliasing and the
    // picture).
    struct Piece {
        int w = 0, h = 0;
        std::vector<uint8_t> ink, shade;
    };
    Piece piece(int run, LineTile node, int frame = 0) const;
    // How far the anti-aliasing reaches: what a piece draws must lie this
    // far inside the tiles that know it.
    int reach() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ------------------------------------------------------- poles and wires --
//
// Wooden poles with wires between them, which span many tiles: drawn whole,
// like buildings, and cut into tiles of their own layer when a map is baked.
// A line of poles follows a path of tile coordinates: a pole stands at
// every point of it and every few tiles along it, about seven tiles high on
// the screen, with a cross-arm and insulators; between two poles three
// wires hang in a catenary, and their shadow and the poles' falls on the
// ground in two steps. They are seen in the view of what stands: a pole as
// tall as it is, a cross-arm that lies from north to south half as deep as
// it is long; a span and its sag go by its length on the screen.
struct PoleLine {
    std::vector<std::pair<int, int>> points;  // tiles: (column, row), two at least
    bool operator==(const PoleLine& o) const { return points == o.points; }
};
// Where the poles of a line stand (tiles), in order along it.
std::vector<std::pair<int, int>> pole_sites(const PoleLine& line, int tile = 32);
// Says what is wrong with a line of poles on a map of W x H tiles, if anything is.
bool check_poles(const PoleLine& line, int W, int H, std::string& error);
// All lines of poles of a map, drawn over a transparent picture of W x H tiles of `tile` pixels (in the first view,
// with the ground in full, to compare: see LineLook::first_view).
Image draw_poles(const std::vector<PoleLine>& lines, int W, int H, const Tint& tint, uint64_t map_seed, int weather = 0, int tile = 32, bool first_view = false);
// Where things of the detail layer may not stand: the foot of every pole and its shadow (pixels of the map).
std::vector<Box> pole_keep_out(const std::vector<PoleLine>& lines, int tile = 32);

}  // namespace spritegen::tiles
