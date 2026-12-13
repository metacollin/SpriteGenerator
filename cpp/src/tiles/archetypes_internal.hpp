// Tile generator: a biome as the palettes read it (private; see
// archetypes.hpp and palettes.cpp).
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "materials_internal.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

static_assert(kStuffs == static_cast<int>(Stuff::count), "a stuff has a name");

// What becomes of the colour of a stuff, worked out from its StuffShift for
// the biome's world. Hue: `to + spread * (hue - from)`, the difference taken
// the short way round (a stuff that does not turn has from = to = 0 and
// spread 1: its hue stays, to the bit). Lightness: kL * L + dL. Chroma:
// kC * C + dC, then so much chroma of hue `tint_hue` mixed in. `contrast`
// scales the steps of its ramp.
struct Shift {
    double from = 0, to = 0, spread = 1;
    double kL = 1, dL = 0;
    double kC = 1, dC = 0;
    double tint = 0, tint_hue = 0;
    double contrast = 1;
    // nothing becomes of it: the stuff keeps the colours of its world, bit for bit
    bool none() const { return from == to && spread == 1 && kL == 1 && dL == 0 && kC == 1 && dC == 0 && tint == 0 && contrast == 1; }
};

// A biome: what becomes of every stuff of its world (of a world itself,
// nothing), and the kinds of things that it has more or less of.
struct Look {
    const Biome* biome = nullptr;
    std::array<Shift, kStuffs> stuff{};
    std::vector<Plenty> plenty;  // (the kinds point into the record, which lives as long as the program)
    const Shift& operator[](Stuff s) const { return stuff[static_cast<std::size_t>(s)]; }
};

// The look of a biome by its number (see register_biome): a number beyond
// them counts as the nearest. The reference stays good.
const Look& look_of_number(int number);

}  // namespace spritegen::tiles
