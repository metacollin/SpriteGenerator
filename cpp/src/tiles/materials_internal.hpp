// Tile generator: helpers shared by the material files (private).
#pragma once

#include <cstdint>

#include "spritegen/rng.hpp"
#include "spritegen/tiles/automata.hpp"
#include "spritegen/tiles/materials.hpp"
#include "spritegen/tiles/paint.hpp"

namespace spritegen::tiles {

// A shift of hue that belongs to a world: the same for every material that
// asks under the same name.
inline double hue_jitter(const Tint& t, const char* name, double degrees) {
    return FeatureRng(t.seed, salt(name)).range(-degrees, degrees);
}

// Reads a grid of a layout: around the torus, or 0 beyond the edge of an open one.
struct Read {
    bool wrap;
    uint8_t operator()(const Grid& g, int x, int y) const { return wrap ? g.get(x, y) : g.open(x, y); }
};

// Does the material show at (x, y)?
struct Cover {
    const Grid* grid;
    bool wrap;
    bool operator()(int x, int y) const { return !grid || (wrap ? grid->get(x, y) : grid->open(x, y)) != 0; }
};

// What a side-view material sees around a pixel: itself, open air, or
// something else.
struct Side {
    const Grid* cover;
    const Grid* air;
    bool wrap;
    bool mine(int x, int y) const { return !cover || (wrap ? cover->get(x, y) : cover->open(x, y)) != 0; }
    bool open(int x, int y) const { return air && (wrap ? air->get(x, y) : air->open(x, y)) != 0; }
    // How far the air is from (x, y), straight on in direction (dx, dy) and
    // through the material alone: 1 if the next pixel is air, 0 if there is
    // none within `cap` pixels.
    int to_air(int x, int y, int dx, int dy, int cap) const {
        for (int d = 1; d <= cap; ++d) {
            if (open(x + d * dx, y + d * dy)) return d;
            if (!mine(x + d * dx, y + d * dy)) return 0;
        }
        return 0;
    }
};

// one tone lighter or darker, on the same ramp
inline Ink toned(Ink ink, int delta) {
    ink.tone = Canvas::moved(ink.tone, delta);
    return ink;
}

inline int floor_div(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }

}  // namespace spritegen::tiles
