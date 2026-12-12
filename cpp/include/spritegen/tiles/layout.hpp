// Tile generator: layouts.
//
// A material is drawn in two steps. A layout says where things go: tone
// masses, stones, ripples, the anchors of stamped elements, and one random
// byte per pixel. Drawing rules then turn the layout into ink, and they are
// local: a pixel depends on the layout a few pixels around it and on nothing
// else. All randomness enters through the layout.
//
// That split is what lets details cross tile borders. A layout that agrees
// between neighbouring tiles near their shared border gives pictures that
// agree there too, because the drawing rules cannot tell the difference.
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles {

// How big things are drawn. Tiles are 16, 24 or 32 pixels wide; a tile is
// about a metre either way, so what is drawn shrinks with the tile. The
// drawing rules are tuned for 32-pixel tiles: a length of theirs is scaled to
// the size of the tile (and is the same number at 32), or a value is chosen
// for each size where a scaled one would not do (a motif, a lattice).
struct Scale {
    int T = 32;  // pixels per tile
    // a length of whole pixels, scaled and rounded, never below `least`
    int px(int at32, int least = 1) const {
        const int v = (at32 * T + 16) / 32;
        return v < least ? least : v;
    }
    // a distance
    double d(double at32) const { return at32 * T / 32.0; }
    // The spacing of small things (tufts, flowers, grit), which shrink less
    // than the tile does: fewer of them to a tile, more to a pixel.
    double sparse(double at32) const { return T == 32 ? at32 : at32 * std::sqrt(T / 32.0); }
    // a value chosen for each size
    template <class V>
    V pick(V at16, V at24, V at32) const {
        return T <= 16 ? at16 : (T <= 24 ? at24 : at32);
    }
    bool small() const { return T <= 16; }
};

// Anchor of a stamped element: the top-left corner of its footprint.
struct Spot {
    int x = 0, y = 0;
    uint64_t id = 0;  // a random value that belongs to this spot
    // How often the spot comes back in a staged map: 0 at every corner that
    // has its code, 1 at every edge that has its two codes, 2 hardly ever (it
    // belongs to one tile, or the layout is all of one piece). What catches
    // the eye should be kept for the higher ranks.
    int rank = 2;
};

struct Stones {
    Labels labels;
    std::vector<uint64_t> id;  // per label: a random value that belongs to the stone
    // Per label: the pixel whose ground decides what the stone belongs to (where
    // one material ends, its stones are whole: each lies on the ground under
    // this pixel). It need not be a pixel of the stone.
    std::vector<int> home_x, home_y;
    // Cells of stones that lie at the limit of what their seed may claim: a
    // staged layout confines seeds, and where a stone would have grown further
    // its outline follows the limit. Few is good; a torus has none.
    int confined = 0;
};

class Layout {
public:
    virtual ~Layout() = default;
    int w() const { return w_; }
    int h() const { return h_; }
    bool wrap() const { return wrap_; }
    // Where pixel (0, 0) lies in the world. Materials with a lattice (bricks,
    // boards) count from the world's origin, so that the lattice does not
    // depend on which piece of the world a layout shows.
    int ox() const { return ox_; }
    int oy() const { return oy_; }
    // The size of the tiles that the layout is drawn for, in pixels.
    int tile() const { return tile_; }
    Scale scale() const { return Scale{tile_}; }

    // A two-state 2D rule run from noise of the given density.
    virtual Grid blobs(uint64_t key, const LifeRule& rule, double density, int steps) = 0;
    // Young's activator-inhibitor automaton run from noise (by default half
    // of the cells on, 40 steps).
    virtual Grid pattern(uint64_t key, const TuringParams& p, double density, int steps) = 0;
    Grid pattern(uint64_t key, const TuringParams& p) { return pattern(key, p, 0.5, 40); }
    // Stones from a growth race.
    virtual Stones stones(uint64_t key, const SeedParams& s, const RaceParams& r) = 0;
    // Anchors for elements with a footprint of fw x fh pixels, about min_dist
    // apart (measured between anchors) and never closer than half of that, in
    // ascending order of id: where two elements overlap, the order in which
    // they are drawn must not depend on which tile is being drawn.
    virtual std::vector<Spot> spots(uint64_t key, double min_dist, int fw, int fh) = 0;
    // One random byte per pixel.
    virtual Grid noise(uint64_t key) = 0;
    // A random value for an element that fills the box (x, y, w, h), such as
    // a brick or a board of a lattice.
    virtual uint64_t box_id(uint64_t key, int x, int y, int w, int h) = 0;

protected:
    int w_ = 0, h_ = 0;
    int ox_ = 0, oy_ = 0;
    bool wrap_ = true;
    int tile_ = 32;
};

// A layout on a torus: one piece of material that repeats in both directions.
class TorusLayout final : public Layout {
public:
    // `tile`: the size of the tiles it is drawn for (see Scale).
    TorusLayout(int w, int h, uint64_t seed, int tile = 32);
    Grid blobs(uint64_t key, const LifeRule& rule, double density, int steps) override;
    using Layout::pattern;
    Grid pattern(uint64_t key, const TuringParams& p, double density, int steps) override;
    Stones stones(uint64_t key, const SeedParams& s, const RaceParams& r) override;
    std::vector<Spot> spots(uint64_t key, double min_dist, int fw, int fh) override;
    Grid noise(uint64_t key) override;
    uint64_t box_id(uint64_t key, int x, int y, int w, int h) override;

private:
    FeatureRng rng(uint64_t key) const;
    uint64_t seed_;
};

}  // namespace spritegen::tiles
