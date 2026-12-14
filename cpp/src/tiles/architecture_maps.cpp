// Tile generator: architectures in maps (see architecture.hpp and
// sheets.hpp): the architecture a map names and those its buildings name, as
// the numbers the buildings hold; the records a map carries for them; a
// sample scene in an architecture.
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "architecture_internal.hpp"
#include "spritegen/tiles/scenes.hpp"
#include "spritegen/tiles/sheets.hpp"

namespace spritegen::tiles {

namespace {

const char* const kSpace = " \t\r";

// Whether a map carries the record of an architecture it uses: it is neither built in nor the generator's.
bool carried(const ArchitectureRecord& r) {
    if (generator_name(r.name)) return false;
    for (const ArchitectureRecord& b : builtin_architectures())
        if (b.name == r.name) return false;
    return true;
}

// The number of the architecture a map means by a name: one of its own records or of `known` (which it then carries),
// a built-in one, or one of the generator.
bool number_of(MapSpec& spec, std::string_view name, const Records* known, int& number, std::string& why) {
    const ArchitectureRecord* r = spec.records.architecture(name);
    if (!r && known) r = known->architecture(name);
    if (!r) return architecture_number(name, &spec.records, spec.seed, number, why);
    const ArchitectureRecord record = *r;  // (a copy: carrying it may move the map's records)
    const int n = register_architecture(record);
    if (n < 0) {
        why = "'" + record.name + "' is the name of a built-in architecture: an architecture of your own needs a name of its own";
        return false;
    }
    if (carried(record)) {
        Records more;
        more.architectures.push_back(record);
        if (!merge_records(spec.records, more, why)) return false;
    }
    number = n;
    return true;
}

// Where the word `architecture` stands in a building line (as a word of its own), or npos.
std::size_t word_at(std::string_view text) {
    static const std::string_view kWord = "architecture";
    for (std::size_t at = text.find(kWord); at != std::string_view::npos; at = text.find(kWord, at + 1)) {
        const bool starts = at == 0 || text[at - 1] == ' ' || text[at - 1] == '\t';
        const std::size_t after = at + kWord.size();
        const bool ends = after == text.size() || text[after] == ' ' || text[after] == '\t' || text[after] == '\r';
        if (starts && ends) return at;
    }
    return std::string_view::npos;
}

}  // namespace

std::string_view building_line_architecture(std::string_view text) { return text.substr(0, std::min(word_at(text), text.size())); }

bool building_line_architecture(std::string_view text, std::string& named, std::string& why) {
    named.clear();
    const std::size_t at = word_at(text);
    if (at == std::string_view::npos) return true;
    std::string_view name = text.substr(at + 12);
    const std::size_t a = name.find_first_not_of(kSpace);
    if (a == std::string_view::npos) {
        why = "a building names its architecture last on its line: `architecture NAME`";
        return false;
    }
    name = name.substr(a, name.find_last_not_of(kSpace) - a + 1);
    named = std::string(name);
    return true;
}

bool name_map_architectures(MapSpec& spec, const Records* known, const std::vector<std::string>& named, int& at, std::string& why) {
    int of_map = 0;
    at = -1;
    if (!number_of(spec, spec.architecture, known, of_map, why)) return false;
    for (std::size_t k = 0; k < spec.buildings.size(); ++k) {
        int own = of_map;
        at = static_cast<int>(k);
        if (k < named.size() && !named[k].empty() && !number_of(spec, named[k], known, own, why)) return false;
        spec.buildings[k].architecture = own;
    }
    return true;
}

int map_architecture(const MapSpec& spec) {
    int number = -1;
    std::string why;
    return architecture_number(spec.architecture, &spec.records, spec.seed, number, why) ? number : -1;
}

std::string map_architecture_problem(const MapSpec& spec) {
    int number = -1;
    std::string why;
    if (!architecture_number(spec.architecture, &spec.records, spec.seed, number, why)) return why;
    const int count = architecture_count();
    for (const Building& b : spec.buildings) {
        const std::string name = "the " + b.kind + " at " + std::to_string(b.x) + ", " + std::to_string(b.y);
        if (b.architecture < 0 || b.architecture >= count)
            return name + " has the number of an architecture that there is not (" + std::to_string(b.architecture) + "): see register_architecture";
        // (the map is written with the record of an architecture of one's own: one of a name, then)
        const ArchitectureRecord& r = architecture_record(b.architecture);
        if (!carried(r)) continue;
        if (const ArchitectureRecord* mine = spec.records.architecture(r.name))
            if (!(*mine == r)) return name + " is in an architecture called '" + r.name + "', and the map's record of that name is another";
        for (const Building& o : spec.buildings) {
            if (&o == &b) break;
            const ArchitectureRecord& q = architecture_record(o.architecture);
            if (o.architecture != b.architecture && q.name == r.name) return name + " is in an architecture called '" + r.name + "', and so is another building, in another one of that name";
        }
    }
    return "";
}

Records map_records(const MapSpec& spec) {
    Records all = spec.records;
    for (const Building& b : spec.buildings) {
        const ArchitectureRecord& r = architecture_record(b.architecture);
        if (carried(r) && !all.architecture(r.name)) all.architectures.push_back(r);
    }
    return all;
}

std::string with_architecture(std::string line, const Building& b, int of_map) {
    if (b.architecture == of_map) return line;
    const bool newline = !line.empty() && line.back() == '\n';
    if (newline) line.pop_back();
    line += " architecture " + architecture_record(b.architecture).name;
    return newline ? line + "\n" : line;
}

bool set_architecture(MapSpec& spec, std::string_view name, const Records* known, std::string& error) {
    const int before = std::max(0, map_architecture(spec));
    int number = 0;
    if (!number_of(spec, name, known, number, error)) return false;
    for (Building& b : spec.buildings)
        if (b.architecture == before) b.architecture = number;
    spec.architecture = std::string(name);
    return true;
}

void set_map_seed(MapSpec& spec, uint64_t seed) {
    const int before = map_architecture(spec);
    spec.seed = seed;
    const int after = map_architecture(spec);
    if (before < 0 || after < 0 || before == after) return;
    for (Building& b : spec.buildings)
        if (b.architecture == before) b.architecture = after;
}

bool sample_map_in(std::string_view name, uint64_t seed, std::string_view architecture, const Records* known, MapSpec& spec, std::string& error) {
    if (!sample_map(name, seed, spec)) {
        std::string all;
        for (const std::string& n : sample_names()) all += (all.empty() ? "" : ", ") + n;
        error = "no sample map called '" + std::string(name) + "' (there are: " + all + ")";
        return false;
    }
    if (!set_architecture(spec, architecture, known, error)) return false;
    const int number = map_architecture(spec);
    if (number > 0) {
        // (its buildings first: what stands by the doors asks every house for its door)
        for (const Building& b : spec.buildings)
            if (!check_building(b, spec.W, spec.H, error, spec.tile)) return false;
        // what stands by the doors, for the doors of this architecture
        const Staging g = staging_of(spec);
        if (name == "town") spec.objects = town_objects(seed, g, number);
        if (name == "works") spec.objects = works_objects(seed, g, number);
    }
    return true;
}

}  // namespace spritegen::tiles
