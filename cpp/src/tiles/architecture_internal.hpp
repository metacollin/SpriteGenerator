// Tile generator: reading an architecture record, and trying one on houses
// (private; see architecture.hpp).
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/architecture.hpp"
#include "spritegen/tiles/buildings.hpp"

namespace spritegen::tiles {

// Reads the lines of one `define architecture NAME ... end` (RecordReader
// gives it its lines: see archetypes.cpp). A reason it gives has no line
// number: the caller says the line.
struct ArchitectureReader {
    bool open = false;
    int start = 0;  // the line of its define
    ArchitectureRecord record;

    // `define architecture NAME`: false, and why, if NAME is not a name.
    bool begin(int line, std::string_view name, std::string& why);
    // A line of the record (not its `end`). `find` gives the record that a `like` names, or null.
    bool line(int line, std::string_view text, const std::vector<std::string_view>& words,
              const std::function<const ArchitectureRecord*(std::string_view)>& find, std::string& why);
    // Its `end`: false, and why, if it cannot be built (check_architecture); `line` is then the line that said the
    // number the reason names, if the record said it itself (else it stays as it was).
    bool end(std::string& why, int& line);

private:
    int numbers_ = 0;     // lines read that say numbers (`like` comes before them)
    bool noted_ = false;  // its own note has been said
    bool liked_ = false;
    std::map<std::string, int> said_;
    bool say(const std::string& what, int line, std::string& why);
};

// Records from a text that holds architectures alone (the built-in ones).
bool read_architectures(std::string_view text, std::vector<ArchitectureRecord>& out, std::string& error);

// The shortest text that reads back as the same double.
std::string architecture_number_text(double v);

// The generator with the trial given: what generate_architecture does, with
// `trial` in the place of try_architecture (it says what is wrong with a
// record, "" if nothing, and fills in the houses that fit). The tests reach
// the repairs through it: a record is repaired, or drawn again, when its
// trial fails, and never for another reason.
GeneratedArchitecture generate_architecture_tried(uint64_t seed, const std::function<std::string(const ArchitectureRecord&, ArchitectureTrial&)>& trial);

// ---------------------------------------------------------------- in maps --
// (what read_map, write_map and check_map of sheets.cpp use: see architecture_maps.cpp)

// A `building` line of a map names its architecture last: `building house 1 0
// 5 6 wall stone architecture tall narrow`. What the line says before that
// (all of it if it names none) ...
std::string_view building_line_architecture(std::string_view text);
// ... and the name ("" if it names none): false, and why, if the word stands
// there without a name.
bool building_line_architecture(std::string_view text, std::string& named, std::string& why);
// At the end of reading a map: gives every building the number of its
// architecture, the one its line named (named[k], "" for none) or else the
// map's, and puts into the map the records of `known` that they name. False,
// and why, if there is none of a name: `at` is then the building whose line
// named it, or -1 for the map's own.
bool name_map_architectures(MapSpec& spec, const Records* known, const std::vector<std::string>& named, int& at, std::string& why);
// What is wrong with the architectures of a map, if anything: "" if nothing.
std::string map_architecture_problem(const MapSpec& spec);
// The records a map is written with: those it carries, and the architectures
// of its buildings that are neither built in nor the generator's.
Records map_records(const MapSpec& spec);
// A building's line of a map (as write_building gives it), with its
// architecture if that is another than the map's (whose number is `of_map`).
std::string with_architecture(std::string line, const Building& b, int of_map);

}  // namespace spritegen::tiles
