// Tile generator: the automata toolbox.
//
// Cellular automata and related lattice processes that lay out tile art:
// where tone masses, stones, cracks, ripples and ornaments go. They never
// draw pixels themselves; the drawing rules do that.
//
// Everything is deterministic: integer state, explicit random streams, and
// floating point limited to single IEEE operations.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "spritegen/rng.hpp"

namespace spritegen::tiles {

// A w x h grid of small integers. get / at wrap around both ways.
struct Grid {
    int w = 0, h = 0;
    std::vector<uint8_t> v;
    Grid() = default;
    Grid(int w_, int h_, uint8_t fill = 0) : w(w_), h(h_), v(static_cast<std::size_t>(w_) * h_, fill) {}
    std::size_t idx(int x, int y) const {
        x %= w;
        y %= h;
        return static_cast<std::size_t>(y < 0 ? y + h : y) * w + (x < 0 ? x + w : x);
    }
    uint8_t& at(int x, int y) { return v[idx(x, y)]; }
    uint8_t get(int x, int y) const { return v[idx(x, y)]; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    // the cell, or `outside` when (x, y) is off the grid
    uint8_t open(int x, int y, uint8_t outside = 0) const {
        return inside(x, y) ? v[static_cast<std::size_t>(y) * w + x] : outside;
    }
    bool operator==(const Grid& o) const { return w == o.w && h == o.h && v == o.v; }
};

// cells set to 1 with probability `density`
Grid random_grid(int w, int h, double density, FeatureRng rng);
// cells drawn evenly from 0 .. states - 1
Grid random_states(int w, int h, int states, FeatureRng rng);
// the grid moved by (dx, dy), wrapping around
Grid shifted(const Grid& g, int dx, int dy);
Grid transposed(const Grid& g);
// how many cells are nonzero
int count_on(const Grid& g);

// ------------------------------------------------------- one dimension --
//
// Wolfram's elementary rules (two colours, nearest neighbours): bit
// 4 * left + 2 * centre + right of `rule` is the new colour. The row is a ring.
std::vector<uint8_t> elementary_step(const std::vector<uint8_t>& row, int rule);
// Space-time diagram: row 0 is `first`, every next row one step later.
Grid elementary(int rule, const std::vector<uint8_t>& first, int rows);
// Totalistic rule with `colours` colours and nearest neighbours: digit
// (left + centre + right) of `code`, written in base `colours`, is the new colour.
Grid totalistic1d(int colours, int code, const std::vector<uint8_t>& first, int rows);

// Probabilistic streaks, time running down the rows: lines that mostly carry
// on straight, now and then step sideways, fork, end or begin.
struct StreakParams {
    double start = 0.25;   // density of the first row
    double keep = 0.94;    // a streak carries on into the next row
    double wander = 0.08;  // ... one cell to the side
    double split = 0.02;   // ... and a second streak starts beside it
    double birth = 0.004;  // a streak starts on an empty cell
};
Grid streaks(int w, int rows, const StreakParams& p, FeatureRng rng, bool wrap = true);

// ------------------------------------------------------ two dimensions --
//
// Outer-totalistic rules in birth / survival notation ("B3/S23" is Life).
struct LifeRule {
    uint16_t born = 0, survive = 0;  // bit n: applies with n live neighbours
    bool von_neumann = false;        // 4 neighbours instead of 8
};
// Parses "B3/S23". A trailing "V" selects the 4-cell neighbourhood ("B1/S01234V").
LifeRule life_rule(const char* text);
// Wolfram's outer-totalistic code of the rule (Life is 224).
uint32_t wolfram_code(const LifeRule& r);
// Runs `steps` generations. wrap: the grid is a torus; otherwise cells beyond
// the edge are dead. Cells that are nonzero in `fixed` never change.
Grid life_like(Grid g, const LifeRule& r, int steps, bool wrap = true, const Grid* fixed = nullptr);

// "Generations" rules: 0 dead, 1 alive, 2 .. states - 1 dying. Only live cells
// count as neighbours; a live cell that does not survive starts dying.
Grid generations(Grid g, const LifeRule& r, int states, int steps, bool wrap = true);

// Cyclic automaton: a cell in state s moves to s + 1 (mod states) when at
// least `threshold` neighbours are already there.
Grid cyclic(Grid g, int states, int threshold, bool moore, int steps);
// Greenberg-Hastings excitable medium: 0 resting, 1 excited, 2 .. states - 1
// recovering. A resting cell fires when at least `threshold` neighbours are excited.
Grid greenberg_hastings(Grid g, int states, int threshold, bool moore, int steps);

// Young's activator-inhibitor automaton (1984). Every "on" cell activates
// the cells within r1 and inhibits those between r1 and r2. A cell turns on
// when activation outweighs inhibition, off when it is outweighed, and keeps
// its state when they balance. The pattern settles into spots, stripes or
// labyrinths whose spacing follows r2.
struct TuringParams {
    double r1 = 2.4, r2 = 5.2;  // radii in cells
    // Weight of inhibition. At 1 a field that is half on is in balance:
    // labyrinths and stripes. Above 1 the pattern thins into spots, below 1
    // it fills up and leaves holes.
    double ratio = 1.0;
    // reach of both fields along each axis: the whole pattern stretches
    double stretch_x = 1.0, stretch_y = 1.0;
    // extra reach of the inhibitor alone, which gives stripes a direction
    double inhibit_x = 1.0, inhibit_y = 1.0;
};
// Stops early once nothing changes.
Grid activator_inhibitor(Grid g, const TuringParams& p, int steps, bool wrap = true, const Grid* fixed = nullptr);

// --------------------------------------------------------------- growth --
//
// A grid of region labels: 0 free, kWall a joint or barrier, anything else a region.
struct Labels {
    static constexpr uint16_t kWall = 0xFFFF;
    int w = 0, h = 0;
    std::vector<uint16_t> v;
    Labels() = default;
    Labels(int w_, int h_) : w(w_), h(h_), v(static_cast<std::size_t>(w_) * h_, 0) {}
    std::size_t idx(int x, int y) const {
        x %= w;
        y %= h;
        return static_cast<std::size_t>(y < 0 ? y + h : y) * w + (x < 0 ? x + w : x);
    }
    uint16_t& at(int x, int y) { return v[idx(x, y)]; }
    uint16_t get(int x, int y) const { return v[idx(x, y)]; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    uint16_t open(int x, int y) const { return inside(x, y) ? v[static_cast<std::size_t>(y) * w + x] : 0; }
    static bool region(uint16_t l) { return l != 0 && l != kWall; }
    bool operator==(const Labels& o) const { return w == o.w && h == o.h && v == o.v; }
};

// Puts seeds on free cells, in random order, as many as fit: each keeps its
// own distance, drawn between min_dist and max_dist, from the seeds before it
// (the mean of the two when they differ) and `clear` from every cell that is
// already taken. Seeds are numbered from `first`; returns the next unused
// number. stretch_x above 1 spaces the seeds wider apart sideways.
struct SeedParams {
    double min_dist = 6.0, max_dist = 6.0;
    double clear = 3.0;
    double stretch_x = 1.0;
};
int scatter_seeds(Labels& l, const SeedParams& p, int first, FeatureRng rng, bool wrap = true);

// Growth race: every free cell goes to the region that reaches it first.
// Regions advance at uneven speed, so the joints between them wobble. Cells
// that are taken on entry never change, and walls are never entered.
//
// The race itself does not depend on the order in which cells are processed:
// a cell's arrival cost is that of the cheapest path to it, and equal costs go
// to the smaller label. Paths step to all eight neighbours.
struct RaceParams {
    int jitter = 400;    // random extra cost of entering a cell, in 1/1024 of a step: 0 straight joints, 1000 wobbly
    int step_x = 1024;   // cost of a step sideways: below 1024 makes regions wider than tall
    int step_y = 1024;
    int reach = 0;       // above 0: cells further than this many steps from their region stay free
    // Turn one cell between different regions into a wall, and with it any
    // piece that this cuts off from the cells its region started from.
    bool joints = true;
};
// `cost`, when given: on entry (if it has one value per cell) the arrival
// costs of the taken cells, so that an earlier race can be carried on; on
// return the arrival cost of every cell.
Labels growth_race(Labels seeds, const RaceParams& p, FeatureRng rng, bool wrap = true,
                   std::vector<int32_t>* cost = nullptr);

// The connected pieces of the nonzero cells (4 neighbours), numbered from 1 in
// reading order of their first cell; zero cells become walls.
Labels label_pieces(const Grid& g, bool wrap = true);

// Eden growth: `count` times, a random free cell beside the cluster (the
// nonzero cells) joins it. `allowed`, when given, limits where it may grow.
Grid eden(Grid g, int count, FeatureRng rng, bool wrap = true, const Grid* allowed = nullptr);

// Diffusion-limited aggregation: walkers start on random free cells and stick
// where they first touch the cluster. drift (per mille) biases their steps.
Grid dla(Grid g, int count, FeatureRng rng, bool wrap = true, int drift_x = 0, int drift_y = 0);

// ------------------------------------------------------------ ornaments --
//
// Abelian sandpile with open edges (grains that leave the grid are lost):
// topples until every cell holds fewer than four grains.
std::vector<int> sandpile_stabilise(std::vector<int> grains, int w, int h);
// The identity of the sandpile group on a w x h grid (cells 0..3).
Grid sandpile_identity(int w, int h);
// `grains` grains dropped on the centre of an empty grid, then stabilised.
Grid sandpile_drop(int w, int h, int grains);

// Rotor-router aggregation: particles leave the centre one at a time; each
// follows the rotors, turning every rotor it leaves, to the first empty cell
// and stays there. Returns 0 empty, 1..4 the rotor's direction.
Grid rotor_router(int w, int h, int particles);

// Generalised Langton's ant on a torus. On a cell of colour c the ant turns
// right or left as rule[c] says ('R' or 'L'), adds one to the colour (mod the
// rule's length) and steps forward. With 4 ants they start in a pinwheel
// around the centre and move together, which keeps the picture symmetric
// under quarter turns (on a square grid of even size).
Grid ant(int w, int h, const char* rule, int steps, int ants = 1);

// ------------------------------------------------------------- circuits --
//
// Wireworld (Brian Silverman's automaton of circuits): 0 empty, 1 the head of
// an electron, 2 its tail, 3 conductor. A head becomes a tail, a tail
// conductor, and conductor becomes a head if one or two of its eight
// neighbours are heads. `steps` generations; open edges unless `wrap`.
enum : uint8_t { kWireEmpty = 0, kWireHead = 1, kWireTail = 2, kWireConductor = 3 };
Grid wireworld(Grid g, int steps = 1, bool wrap = false);
// A loop of conductor around a square of `side` cells (an even number, 4 or
// more) with its corners cut off, so that every cell of it touches exactly
// two others: (side - 2) * 4 cells, in a grid of side x side. Electrons run
// round it clockwise, one every eight cells, so that it looks the same again
// every eight generations; `phase` moves them on by that many generations.
// (At a square corner an electron cuts across, a step early, and with
// several electrons on such a loop the circuit soon runs wild.)
Grid wire_loop(int side, int phase = 0);

}  // namespace spritegen::tiles
