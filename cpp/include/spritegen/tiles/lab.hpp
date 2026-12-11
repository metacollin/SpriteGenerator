// Tile generator: the automata lab. Every candidate automaton rendered at
// tile scale, raw and (where a use has been found) finished by the drawing
// rules, on labelled sheets. This is where rules are chosen for materials.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/automata.hpp"

namespace spritegen::tiles {

// a grid as a picture: state s gets colours[s] (the last colour for larger states)
Image picture(const Grid& g, const std::vector<uint32_t>& colours);
// regions in muted tints, walls dark, free cells black
Image picture(const Labels& l);

struct LabSheet {
    std::string name;  // file name without extension
    Image image;
};

std::vector<LabSheet> automata_lab(uint64_t seed);

// The lava study in motion: successive steps of a cyclic automaton with eight
// states. Frame 8 is frame 0 again, so eight frames loop exactly.
std::vector<Image> lab_lava_frames(uint64_t seed, int size = 64, int count = 8);

}  // namespace spritegen::tiles
