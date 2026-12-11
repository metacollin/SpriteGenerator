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

#include <cstdint>
#include <vector>

#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles {

// Anchor of a stamped element: the top-left corner of its footprint.
struct Spot {
    int x = 0, y = 0;
    uint64_t id = 0;  // a random value that belongs to this spot
};

struct Stones {
    Labels labels;
    std::vector<uint64_t> id;  // per label: a random value that belongs to the stone
};

class Layout {
public:
    virtual ~Layout() = default;
    int w() const { return w_; }
    int h() const { return h_; }
    bool wrap() const { return wrap_; }

    // A two-state 2D rule run from noise of the given density.
    virtual Grid blobs(uint64_t key, const LifeRule& rule, double density, int steps) = 0;
    // Young's activator-inhibitor automaton run from noise (by default half
    // of the cells on, 40 steps).
    virtual Grid pattern(uint64_t key, const TuringParams& p, double density, int steps) = 0;
    Grid pattern(uint64_t key, const TuringParams& p) { return pattern(key, p, 0.5, 40); }
    // Stones from a growth race.
    virtual Stones stones(uint64_t key, const SeedParams& s, const RaceParams& r) = 0;
    // Anchors for elements with a footprint of fw x fh pixels, at least
    // min_dist apart (measured between anchors), in ascending order of id:
    // where two elements overlap, the order in which they are drawn must not
    // depend on which tile is being drawn.
    virtual std::vector<Spot> spots(uint64_t key, double min_dist, int fw, int fh) = 0;
    // One random byte per pixel.
    virtual Grid noise(uint64_t key) = 0;
    // A random value for an element that fills the box (x, y, w, h), such as
    // a brick or a board of a lattice.
    virtual uint64_t box_id(uint64_t key, int x, int y, int w, int h) = 0;

protected:
    int w_ = 0, h_ = 0;
    bool wrap_ = true;
};

// A layout on a torus: one piece of material that repeats in both directions.
class TorusLayout final : public Layout {
public:
    TorusLayout(int w, int h, uint64_t seed);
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
