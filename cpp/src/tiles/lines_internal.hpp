// Tile generator: what the kinds of line share (private; see lines.hpp).
// Each kind lives in lines_standing.cpp (fence, railing, wall) or
// lines_flat.cpp (pipe, conduit, rails) and is listed in lines.cpp.
//
// A kind draws pieces with a pen. The pen works in the frame of one tile:
// (gx, gy) is a pixel of that tile's ground (0 to T - 1 inside it; a run
// reaches on into its neighbour to the east or south), z a height in
// pixels. Where a line runs lies on that ground, as the map has it: a row of
// the ground is a row of the screen. What stands is seen in the view of what
// stands (LineCtx::V, anchored at the tile's front edge: see Projection in
// solids.hpp), as houses and objects are: a height shows as tall as it is,
// and a part that is so many pixels deep from north to south (the top of a
// wall, a kerb, the casing of a conduit, the gauge of a track, a box) shows
// half as many rows (LineCtx::rows). What repeats along a line or across a
// top (posts, pickets, bars, sleepers, ribs, courses, joints, the rails of a
// track) is laid out in rows and columns of the screen, so that it stays as
// visible as it was. Everything that turns a point into a row goes through
// the view. Every point that stands casts its shadow on the ground by the
// view's light, 0.4 of its height to the east and 0.2 of it to the south on
// the screen; a piece's shadow is a core and a fringe along its far side
// (two steps, as the things of the detail layer have). The tones of the
// faces are those they were designed in (the light of the tones: see
// tone_light in solids.hpp), a face to the south a tone lighter than one to
// the east.
//
// Lengths are tuned for tiles of 32 pixels and scaled (S.px), or chosen for
// each size (S.pick): at 16 nothing is anti-aliased, and what would not
// read is drawn simpler.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "materials_internal.hpp"
#include "solids.hpp"
#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/layout.hpp"
#include "spritegen/tiles/lines.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles::line_detail {

using building_detail::Projection;
using building_detail::V3;

// Ramp 0 of every kind has no colour: nothing is drawn there.
constexpr uint8_t kClear = 0;
// Kinds of ink (see Ink::kind): the anti-aliasing smooths only edges between
// two kinds, and puts its in-between pixels on the lower one.
constexpr uint8_t kAirKind = 0, kBody = 1, kTop = 2;

// What a piece is drawn for.
struct LineCtx {
    Scale S;
    int T = 32;
    int R = 3;          // the reach of the anti-aliasing
    int frame = 0;      // 0 to kLineFrames - 1
    int weather = 0;    // 0 to 2
    int design = 0;
    bool snowy = false, dusk = false;
    uint64_t seed = 1;  // for patterns that every tile of the set shares
    int nx = 16, ny = 16;  // the node
    // The view the tile is seen in, in the frame of the tile: that of what
    // stands, anchored at the tile's front edge (standing_view(T)); or, to
    // compare, the first view, with the ground in full (hall_view()).
    Projection V = building_detail::standing_view(32);
    // The rows of the screen that a part so many pixels deep from north to
    // south shows (rounded; one at least, for a part a pixel deep or more).
    int rows(double deep) const {
        const int n = static_cast<int>(std::lround(V.rows_back(deep)));
        return deep >= 1.0 ? std::max(1, n) : n;
    }
};

// A random value for a place of a piece (in the frame of its tile): the
// same wherever the piece lies, as everything of a piece must be.
inline uint64_t spot(const LineCtx& c, uint64_t key, int a, int b) {
    return mix64(c.seed ^ mix64(key * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(a + 4096) * 0x10001ull + static_cast<uint64_t>(b + 4096)));
}

// Where the pieces are drawn: the ink, and the steps of the shadow.
struct Board {
    Canvas ink;
    Grid shade;  // 0 none, 1 the fringe, 2 the core
    Board(int w, int h) : ink(w, h, Ink{kClear, 0, kAirKind}, false), shade(w, h) {}
};

class Pen {
public:
    // The tile's ground pixel (0, 0) is pixel (ox, oy) of the board.
    Pen(Board& b, const LineCtx& c, int ox, int oy) : c(c), b_(&b), ox_(ox), oy_(oy) {}
    const LineCtx& c;

    // A point of what stands, z pixels above the ground at (gx, gy). It
    // casts its shadow if it stands above the ground and `shadow` is set.
    void put(int gx, int gy, int z, uint8_t ramp, int tone, bool shadow = true, uint8_t kind = kBody) {
        set(gx, row(gx, gy, z), Ink{ramp, Canvas::moved(tone, 0), kind});
        if (shadow && z > 0) cast(gx, gy, z);
    }
    // The point z pixels above the ground at (gx, gy), and the row of the
    // screen it shows on.
    V3 point(int gx, int gy, double z) const { return V3{static_cast<double>(gx), c.V.ground(gx, gy).y, z}; }
    int row(int gx, int gy, double z) const { return static_cast<int>(std::lround(c.V.row(point(gx, gy, z)))); }
    // A pixel on the screen (as it is seen, z already taken off), without a shadow.
    void screen(int sx, int sy, uint8_t ramp, int tone, uint8_t kind = kBody) { set(sx, sy, Ink{ramp, Canvas::moved(tone, 0), kind}); }
    // Takes a pixel of the screen away (back to no colour).
    void clear(int sx, int sy) { set(sx, sy, Ink{kClear, 0, kAirKind}); }
    // What is drawn on the screen there: ramp kClear where nothing is.
    Ink at(int sx, int sy) const {
        const int x = ox_ + sx, y = oy_ + sy;
        if (x < 0 || y < 0 || x >= b_->ink.w || y >= b_->ink.h) return Ink{kClear, 0, kAirKind};
        return b_->ink.px[static_cast<std::size_t>(y) * b_->ink.w + x];
    }
    // Moves a drawn pixel along its ramp.
    void tone(int sx, int sy, int delta) {
        const int x = ox_ + sx, y = oy_ + sy;
        if (x < 0 || y < 0 || x >= b_->ink.w || y >= b_->ink.h) return;
        Ink& i = b_->ink.px[static_cast<std::size_t>(y) * b_->ink.w + x];
        if (i.ramp != kClear) i.tone = Canvas::moved(i.tone, delta);
    }
    // The shadow of a point z pixels above the ground at (gx, gy): where the
    // view's light, from the upper left, puts it on the ground (to the pixel
    // whose middle lies within 0.6 of a pixel past it).
    void cast(int gx, int gy, int z) {
        const V3 p = point(gx, gy, z), s = c.V.shadow(p);
        const double dx = s.x - p.x, dy = c.V.row(s) - c.V.row(V3{p.x, p.y, 0});
        core_.push_back({gx + static_cast<int>(std::floor(dx + 0.4 + 1e-9)), gy + static_cast<int>(std::floor(dy + 0.4 + 1e-9))});
    }
    // A pixel of the ground in the core of the shadow (something low that is not drawn: the foot of a thing).
    void darken(int gx, int gy) { core_.push_back({gx, gy}); }
    // Lays the piece's shadow on the board: its core, and a fringe of a
    // pixel along its far side (to the right and below). Called once, when
    // the piece is drawn.
    void finish(bool fringe = true);

private:
    void set(int sx, int sy, Ink ink) {
        const int x = ox_ + sx, y = oy_ + sy;
        if (x < 0 || y < 0 || x >= b_->ink.w || y >= b_->ink.h) return;
        b_->ink.px[static_cast<std::size_t>(y) * b_->ink.w + x] = ink;
    }
    Board* b_;
    int ox_, oy_;
    struct P {
        int x, y;
        bool operator<(const P& o) const { return y != o.y ? y < o.y : x < o.x; }
        bool operator==(const P& o) const { return x == o.x && y == o.y; }
    };
    std::vector<P> core_;
};

// A kind of line: its colours, where its node lies, and how it draws a run
// and a node.
struct KindDef {
    LineKind info;
    // Its inks for a design. Ramp 0 must be without colour.
    Inks (*inks)(const Tint& t, int design);
    // Sets the node (c.nx, c.ny) for the size and design of c.
    void (*geometry)(LineCtx& c);
    // The run from the node of the pen's tile to that of its neighbour to
    // the east (vertical false) or to the south (vertical true).
    void (*run)(Pen& p, bool vertical);
    // The node of the pen's tile with that mask (not 0), variant (0 on a
    // tile that is not straight) and pattern (0 but on a straight tile
    // without a fitting, of a kind with patterns).
    void (*node)(Pen& p, uint8_t mask, int variant, int pattern);
};

const KindDef& fence_kind();
const KindDef& railing_kind();
const KindDef& wall_kind();
const KindDef& pipe_kind();
const KindDef& conduit_kind();
const KindDef& rails_kind();

// The weather of a ramp of wood: new, worn (greyer), old (grey).
Ramp wood_ramp(const Tint& t, int weather, double light = 0.0);
// The inks of a pipe and of a conduit of a design (ramp 0 without colour; a
// pipe: its body, its fittings, its body weathered and more weathered; a
// conduit: its casing, its dark, its light, its glass, its grime), for what
// is joined to them in their colours (the inlet of an object).
Inks pipe_line_inks(const Tint& t, int design);
Inks conduit_line_inks(const Tint& t, int design);
// Ramps that every kind may use.
Ramp snow_ramp(const Tint& t);

}  // namespace spritegen::tiles::line_detail
