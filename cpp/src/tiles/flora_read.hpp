// Tile generator: plants as records (see flora.hpp): what the reader of
// records (archetypes.cpp) needs of the reader of plants (private).
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/tiles/flora.hpp"

namespace spritegen::tiles::flora_detail {

// What the lines of the plant being read have said, and on which line.
struct PlantLines {
    std::map<std::string, int> said;
    bool bears = false;  // a `bears` line of its own has been read (the first one puts away what `like` brought)
};

// One line of a plant record between its `define` (and `like`) and its `end`. False, and why, if it is refused.
bool plant_line(PlantRecord& r, PlantLines& state, int line, std::string_view text, std::string& why);

// "tree, pine, ...": the built-in species, for a refusal.
std::string plant_list();

// Whether a species travels with the records that name it: one of one's own does; a built-in one and a
// generated one are known everywhere.
bool carried(const PlantRecord& r);

}  // namespace spritegen::tiles::flora_detail
