// Tile generator: a biome as the palettes read it (private; see
// archetypes.hpp and palettes.cpp).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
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

// A biome tried before it is registered (by the generator and the loose
// mode, which measure the rules of legibility on its inks): while a
// TrialBiome lives, on its own thread, the biome number kTrialBiome is its
// record. Elsewhere that number counts as the first biome, as every number
// below 0 does. Trials may nest: the inner one holds until it ends.
constexpr int kTrialBiome = -0x40000000;
// The repair of a biome by the rules of legibility (see legibility.hpp), as
// the generator and the loose mode make it: the rules are measured on its
// inks in the classic style and in `style` (as Tint::style has it), for
// tints of `seed`; what fails is repaired, round by round, by moving
// lightness apart (and chroma, for the accents and the masses). True if it
// passes every rule within kRepairRounds rounds; `rounds` says how many it
// took, `least` the least margin of the rules at the end. A draw that cannot
// be repaired is drawn again, kDraws times at most.
constexpr int kRepairRounds = 8;
constexpr int kDraws = 12;
bool repair_by_rules(BiomeRecord& r, uint64_t seed, int64_t style, int& rounds, double& least);
// Puddles only where the water is light enough: a biome made by rules whose
// water lies darker than 0.45 has none (a dark puddle with its glint reads as
// an eye).
void no_dark_puddles(BiomeRecord& r);
// The colours of a biome as they are drawn in the classic style (for tints
// of `seed`), in words: "violet grass, teal earth, amber water, gold
// flowers, blue crowns", and ", snow on the roofs", ", lamps lit".
std::string generated_note(const BiomeRecord& r, uint64_t seed);

class TrialBiome {
public:
    explicit TrialBiome(const BiomeRecord& r);
    ~TrialBiome();
    TrialBiome(const TrialBiome&) = delete;
    TrialBiome& operator=(const TrialBiome&) = delete;
    int number() const { return kTrialBiome; }
    struct Impl;

private:
    Impl* impl_;
};

}  // namespace spritegen::tiles
