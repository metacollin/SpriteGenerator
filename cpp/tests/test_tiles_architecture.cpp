// Tile generator checks for architectures as records (see architecture.hpp):
//  * architecture_records: the built-in text reads, and its first record is the classic; every built-in record, the
//    samples and some generated ones read back from the text they are written as, to the same record and the same text;
//    `like` starts a record as a copy; every key is refused below its least and above its most, and every list of
//    weights when it is given a weight out of range, none above 0, a name it has not or a name twice, each with the line
//    and the reason; what cannot be built is refused with its reason (a door taller than its storey, a window wider than
//    its bay, eaves that hide more than half of the door, a porch narrower than its door, a town wall whose shadow falls
//    out of reach); a name of the generator or of a built-in architecture is refused for another record; the registry
//    gives a record one number, by what it says
//  * architecture_classic: the classic record is today's numbers, written out here; a record that says the same under
//    another name plans the same houses and draws the same pictures of a house, a hall, a town wall and a module as no
//    architecture at all; a map that names the classic one is the map that names none (the golden rows do the rest)
//  * architecture_maps: a map names its architecture, and a building may name another; maps with `architecture` and
//    with `define architecture` read back from the text they are written as and draw the same; the baked map is the map
//    drawn whole; a written map carries the records it uses and no others; the JSON says the architecture of the map and
//    of a building in another; `generated` is the architecture of the map's seed; a name that is not known is refused
//    with its line, and a house that does not fit says in which architecture
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/architecture_internal.hpp"
#include "../src/tiles/buildings_internal.hpp"
#include "check.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

std::string text_of(double v) { return architecture_number_text(v); }

// Reads records of one's own from a text: what is refused, or "" if it reads.
std::string refusal(const std::string& text, Records* into = nullptr) {
    Records out;
    std::string error;
    const bool ok = read_records(text, out, error);
    if (into) *into = out;
    return ok ? std::string() : (error.empty() ? std::string("refused without a reason") : error);
}

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
bool starts(const std::string& s, const std::string& part) { return s.compare(0, part.size(), part) == 0; }

// A record of one's own in the lines given, under the name `mine`.
std::string mine(const std::string& lines) { return "define architecture mine\n" + lines + "end\n"; }

ArchitectureRecord renamed(ArchitectureRecord r, const std::string& name) {
    r.name = name;
    return r;
}

const ArchitectureRecord& builtin(const char* name) {
    for (const ArchitectureRecord& r : builtin_architectures())
        if (r.name == name) return r;
    CHECK(false, "there is no built-in architecture called '%s'", name);
    return builtin_architectures()[0];
}

Building a_building(const char* kind, int w, int h, uint64_t seed, int architecture) {
    Building b;
    b.kind = kind;
    b.x = 2, b.y = 3, b.w = w, b.h = h;
    b.seed = seed;
    b.architecture = architecture;
    return b;
}

// A street of houses on a strip of town, in a map of its own.
MapSpec a_street(uint64_t seed) {
    MapSpec spec;
    spec.W = 30;
    spec.H = 11;
    spec.seed = seed;
    spec.details = 0;
    spec.layers = {{"town", std::vector<uint8_t>(static_cast<std::size_t>(31 * 12), 2)}};
    for (int j = 9; j <= 10; ++j)
        for (int i = 0; i <= 30; ++i) spec.layers[0].ground[static_cast<std::size_t>(j * 31 + i)] = 3;
    const int lots[4][3] = {{1, 6, 6}, {8, 7, 6}, {16, 6, 7}, {23, 6, 6}};
    for (const auto& lot : lots) {
        Building b;
        b.x = lot[0], b.w = lot[1], b.h = lot[2];
        b.y = 9 - b.h;
        spec.buildings.push_back(b);
    }
    return spec;
}

// The text of a map with other lines in the place of its buildings' lines: `more` (a line that names an architecture,
// records, the lines of buildings). `first`, if given, is the number of the line on which `more` then starts.
std::string with_buildings(const std::string& text, const std::string& more, int* first = nullptr) {
    std::string out;
    bool put = false;
    int line = 0;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        const std::string one = text.substr(at, end - at);
        at = end + 1;
        if (one.compare(0, 9, "building ") != 0) {
            out += one + "\n", ++line;
            continue;
        }
        if (put) continue;
        if (first) *first = line + 1;
        out += more, put = true;
    }
    CHECK(put, "the map has no building whose line could be replaced");
    return out;
}

}  // namespace

TEST_SUITE(architecture_records) {
    const std::vector<ArchitectureRecord>& all = builtin_architectures();
    // ---- the built-in text: the classic first, five more at the least, each of a name and a note of its own
    CHECK(all.size() >= 6, "%zu architectures are built in: the classic and five more at the least", all.size());
    {
        ArchitectureRecord first = all[0];
        CHECK(first.name == "classic" && !first.note.empty(), "the first built-in architecture is '%s'", first.name.c_str());
        first.note.clear();
        CHECK(first == ArchitectureRecord{}, "the classic architecture of the built-in text is not the record that says nothing");
        std::set<std::string> names, notes;
        for (const ArchitectureRecord& r : all) {
            names.insert(r.name), notes.insert(r.note);
            CHECK(!r.note.empty(), "the architecture '%s' has no note", r.name.c_str());
            CHECK(check_architecture(r).empty(), "the built-in architecture '%s' cannot be built: %s", r.name.c_str(), check_architecture(r).c_str());
            CHECK(!generator_name(r.name), "'%s' is a name of the generator", r.name.c_str());
            if (&r != &all[0]) CHECK(!(renamed(r, "classic") == renamed(all[0], "classic")), "'%s' says what the classic says, but for its note", r.name.c_str());
        }
        CHECK(names.size() == all.size() && notes.size() == all.size(), "%zu names and %zu notes for %zu architectures", names.size(), notes.size(), all.size());
        // read with the records of a map or a file, the built-in text adds nothing: its records are known
        Records out;
        const std::string why = refusal(builtin_architecture_text(), &out);
        CHECK(why.empty() && out.architectures.empty(), "the built-in text read as records of one's own: %s (%zu records)", why.c_str(), out.architectures.size());
    }
    // ---- written and read back: the same record, the same text
    {
        std::vector<ArchitectureRecord> some;
        for (const ArchitectureRecord& r : all) some.push_back(renamed(r, "copy of " + r.name));
        for (const uint64_t seed : {1, 2, 3, 17, 60}) some.push_back(renamed(generated_architecture(seed), "kept " + std::to_string(seed)));
        Records samples;
        const std::string sample_why = refusal(architecture_sample_text(), &samples);
        CHECK(sample_why.empty() && samples.architectures.size() == 2, "the sample text: %s (%zu architectures)", sample_why.c_str(), samples.architectures.size());
        for (const ArchitectureRecord& r : samples.architectures) {
            some.push_back(r);
            CHECK(check_architecture(r).empty() && try_architecture(r).passes(), "the sample architecture '%s' cannot be built, or does not build well", r.name.c_str());
        }
        for (const ArchitectureRecord& r : some) {
            const std::string text = write_record(r);
            Records out;
            const std::string why = refusal(text, &out);
            CHECK(why.empty() && out.architectures.size() == 1 && out.architectures[0] == r, "'%s' does not read back from its text: %s", r.name.c_str(), why.c_str());
            CHECK(write_records(out) == text, "'%s' read back is written otherwise", r.name.c_str());
        }
        // a built-in record as it is printed is that record: nothing is added, nothing refused
        for (const ArchitectureRecord& r : all) {
            Records out;
            const std::string why = refusal(write_record(r), &out);
            CHECK(why.empty() && out.architectures.empty(), "the built-in '%s' as it is printed: %s", r.name.c_str(), why.c_str());
        }
    }
    // ---- every key: its number is kept, and it is refused below its least and above its most
    {
        const std::vector<ArchitectureKey>& keys = architecture_keys();
        CHECK(keys.size() >= 100, "an architecture has %zu keys", keys.size());
        std::set<std::string> said;
        for (std::size_t k = 0; k < keys.size(); ++k) {
            const ArchitectureKey& key = keys[k];
            const std::string what = std::string(key.line) + " " + key.key;
            CHECK(said.insert(what).second, "two keys are called '%s'", what.c_str());
            CHECK(key.min < key.max && (key.count == 1 || key.min2 < key.max2) && (key.count == 1 || key.count == 2), "the range of '%s' is empty", what.c_str());
            const ArchitectureRecord classic;
            for (int which = 0; which < key.count; ++which) {
                const double lo = which == 0 ? key.min : key.min2, hi = which == 0 ? key.max : key.max2;
                const double is = architecture_value(classic, k, which);
                CHECK(is >= lo && is <= hi, "the classic %s (%s) is outside its range", what.c_str(), text_of(is).c_str());
                // (the accessors reach the member the key names: no other key's)
                ArchitectureRecord changed = classic;
                const double other = is == lo ? hi : lo;
                set_architecture_value(changed, k, which, other);
                int differ = 0;
                for (std::size_t j = 0; j < keys.size(); ++j)
                    for (int w = 0; w < keys[j].count; ++w) differ += architecture_value(changed, j, w) != architecture_value(classic, j, w);
                CHECK(architecture_value(changed, k, which) == other && differ == 1 && !(changed == classic), "setting '%s' changes %d numbers", what.c_str(), differ);
                // out of its range, either way: refused with the line, the key and the range
                for (const double v : {lo - 0.0625, hi + 0.0625}) {
                    const double first = which == 0 ? v : architecture_value(classic, k, 0), second = which == 1 ? v : architecture_value(classic, k, 1);
                    const std::string said_as = what + " " + text_of(first) + (key.count == 2 ? " " + text_of(second) : std::string());
                    const std::string why = refusal(mine("note a record\n" + said_as + "\n"));
                    CHECK(starts(why, "line 3: " + said_as + ": ") && has(why, "from " + text_of(lo) + " to " + text_of(hi)), "'%s' is %s", said_as.c_str(),
                          why.empty() ? "read" : ("refused otherwise: " + why).c_str());
                }
                // at its least and at its most it is not refused for its range (something else may not fit it)
                for (const double v : {lo, hi}) {
                    const double first = which == 0 ? v : architecture_value(classic, k, 0), second = which == 1 ? v : architecture_value(classic, k, 1);
                    const std::string why = refusal(mine(what + " " + text_of(first) + (key.count == 2 ? " " + text_of(second) : std::string()) + "\n"));
                    CHECK(!has(why, " is from "), "'%s %s' is refused for its range: %s", what.c_str(), text_of(v).c_str(), why.c_str());
                }
            }
        }
    }
    // ---- the lists of weights
    {
        const std::vector<ArchitectureList>& lists = architecture_lists();
        CHECK(lists.size() == 10, "an architecture has %zu lists of weights", lists.size());
        for (std::size_t l = 0; l < lists.size(); ++l) {
            const ArchitectureList& list = lists[l];
            const std::string what = std::string("weight ") + list.list;
            const std::string a = list.names[0], b = list.names[1];
            // what a line names is kept, and what it does not name is 0
            Records out;
            std::string why = refusal(mine(what + " " + b + " 0.25\n"), &out);
            const double* w = out.architectures.empty() ? nullptr : architecture_weights(out.architectures[0], l);
            bool kept = w != nullptr;
            for (std::size_t k = 0; kept && k < list.names.size(); ++k) kept = w[k] == (k == 1 ? 0.25 : 0.0);
            CHECK(why.empty() && kept, "'%s %s 0.25' is not kept as it is said: %s", what.c_str(), b.c_str(), why.c_str());
            why = refusal(mine(what + " " + a + " -0.5 " + b + " 1\n"));
            CHECK(starts(why, "line 2: " + what + " " + a + " -0.5: a weight is from 0 to 100"), "a weight below 0: %s", why.c_str());
            why = refusal(mine(what + " " + a + " 1 " + b + " 100.5\n"));
            CHECK(starts(why, "line 2: " + what + " " + b + " 100.5: a weight is from 0 to 100"), "a weight above 100: %s", why.c_str());
            why = refusal(mine(what + " " + a + " 0 " + b + " 0\n"));
            CHECK(starts(why, "line 2: " + what + ": every weight is 0"), "weights that are all 0: %s", why.c_str());
            why = refusal(mine(what + " " + a + " 1 marble 1\n"));
            CHECK(starts(why, "line 2: 'marble' is not one of " + what + " (" + a + ", " + b), "a weight of a name the list has not: %s", why.c_str());
            why = refusal(mine(what + " " + a + " 1 " + a + " 2\n"));
            CHECK(starts(why, "line 2: " + what + " says " + a + " twice"), "a weight said twice: %s", why.c_str());
            why = refusal(mine(what + " " + a + " 1 " + b + "\n"));
            CHECK(starts(why, "line 2: " + what + " " + b + " wants a number"), "a weight without its number: %s", why.c_str());
            why = refusal(mine(what + " " + a + " 1\n" + what + " " + b + " 1\n"));
            CHECK(starts(why, "line 3: this architecture says " + what + " twice (lines 2 and 3)"), "a list said twice: %s", why.c_str());
        }
        std::string why = refusal(mine("weight windows large 1 small 0\n"));
        CHECK(starts(why, "line 2: 'windows' is not a list of weights (storeys, plan, shape, roof, wall, adds, front, door, stone-head, brick-head)"), "a list that there is not: %s", why.c_str());
        why = refusal(mine("weight\n"));
        CHECK(starts(why, "line 2: a weight line names a list and its weights"), "a weight line that says nothing: %s", why.c_str());
    }
    // ---- what cannot be built is refused when it is read, with the line that says it and the reason
    {
        struct Refused {
            const char* lines;  // of a record called `mine`, from its second line on
            const char* says;   // how the refusal starts
            const char* names;  // what else it names
        };
        const Refused refused[] = {
            // a door taller than its storey; windows that do not fit under their storeys, or lie in the plinth
            {"house storey 2\nhouse door 0.875 2\n", "line 3: house door 0.875 2: a door 2 high does not fit under a storey of 2", "the storey would have to be 2.25"},
            {"house window 0.55 1.25\n", "line 2: house window 0.55 1.25 sill 0.6875: a window whose head is 1.9375 above the ground does not fit under a storey of 2", "1.75 at the most"},
            {"note a note\nupper window 0.55 1.25\n", "line 3: upper window 0.55 1.25 sill 0.4375: a window whose head is 1.6875 above its floor does not fit under an upper storey of 1.6875", ""},
            {"house plinth 0.5\nhouse sill 0.5\n", "line 3: house sill 0.5: the sills lie 0.125 above the plinth at the least, and the plinth is 0.5 high", ""},
            // a window wider than its bay, or than the wall its place keeps clear
            {"house window 0.9 0.75\nhouse bay 1\n", "line 3: house bay 1: a window 0.9 wide does not fit a bay of 1", "the bay would have to be 1.15"},
            {"house window 0.9 0.75\n", "line 1: house bay 1: a window 0.9 wide does not fit a bay of 1", ""},
            {"house bay 1.5\nupper window 1 0.6875\nhouse clear 0.5\n", "line 4: house clear 0.5: a window 1 wide needs 0.625 of wall either side of its middle", ""},
            // a pitch outside its range
            {"house pitch 3.5\n", "line 2: house pitch 3.5: ", "is from 0.1 to 3"},
            {"tower pitch 0.125 rise 1\n", "line 2: tower pitch 0.125: ", "is from 0.25 to 6"},
            // eaves that hide more than half of the door (they may hide the top of it, and come down before the windows)
            {"house pitch 2\nhouse eaves 0.625\n", "line 3: house eaves 0.625: eaves that reach 0.625 under a roof of pitch 2 hide the top 1.5625 of a front, and the door is 1.5 high under a storey of 2",
             "less than half of it would show"},
            {"house eaves 0.75 pitch 3\nhouse storey 3 upper 2\n", "line 2: house eaves 0.75: eaves that reach 0.75 under a roof of pitch 3 hide the top 2.625 of a front, and the door is 1.5 high under a storey of 3",
             "(less eaves, a lower pitch, a taller storey or a lower door)"},
            // dormers that would stand in each other's eaves; chimneys and dormers by the whole number
            {"house eaves 0.5\n", "line 1: dormer gap 1.5: dormers 0.625 wide under eaves of 0.5 stand 1.75 apart at the least", ""},
            {"dormer size 1 0.5 gap 1.25\n", "line 2: dormer gap 1.25: dormers 1 wide under eaves of 0.125 stand 1.375 apart at the least", ""},
            {"chimney most 2.5\n", "line 2: chimney most 2.5: the most chimneys of a house is a whole number", ""},
            {"dormer most 3.5\n", "line 2: dormer most 3.5: the most dormers in a row is a whole number", ""},
            // the slits of a tower, the porch over its door, the depths of the main block
            {"tower slit 0.25 1.25 sill 0.75\n", "line 2: tower slit 0.25 1.25 sill 0.75: a slit whose head is 2 above the ground does not fit under a storey of 2", ""},
            {"tower slit 0.25 1.25 sill 0.625\n", "line 2: tower slit 0.25 1.25: an upper slit 1.25 high over a sill at 0.4375 does not fit under an upper storey of 1.6875", ""},
            {"house plinth 0.5 sill 0.75\ntower sill 0.5\n", "line 3: tower sill 0.5: the slits start 0.125 above the plinth at the least", ""},
            {"house door 1 1.5\nporch width 1.25\n", "line 3: porch width 1.25: a porch is 0.375 wider than its door at the least, and the door is 1 wide", ""},
            {"tower slit 0.5 0.8125\nturret radius 0.3125\n", "line 2: tower slit 0.5 0.8125: a slit 0.5 wide does not fit the front of a turret of radius 0.3125", ""},
            {"wing width 1.5\nhouse door 1.5 1.5\nporch width 2\n", "line 2: wing width 1.5: a wing holds the door of a T, and a door 1.5 wide needs a front of 1.625 at the least", ""},
            {"chimney size 0.5 1.25\nmain least 1 most 4.5 two 4\n", "line 2: chimney size 0.5 1.25: a chimney 1.25 deep does not stand on a main block 1 deep (main least)", ""},
            {"main least 3 most 2.5\n", "line 2: main least 3: the least depth of the main block is above its most, 2.5", ""},
            {"main least 3.5 most 4 two 3\n", "line 2: main least 3.5: the least depth of the main block is above its most with two storeys, 3", ""},
            // halls, town walls, modules
            {"hall storey 4 tall 3.5\n", "line 2: hall tall 3.5: the walls of a tall hall are no lower than those of a hall, 4", ""},
            {"hall sill 1 head 1\nhall storey 2.75\n", "line 2: hall sill 1 head 1: the windows of a hall are a metre high at the least, and its walls are 2.75 high", ""},
            {"hall door 1.5 2.5\n", "line 2: hall door 1.5 2.5: the door of a hall needs 0.75 of wall above it, and the walls are 3 high", ""},
            {"hall arch 1\n", "line 2: hall arch 1: a window 1 wide does not fit a bay of 1", ""},
            {"rampart height 4 tall 3.5\n", "line 2: rampart tall 3.5: a tall town wall is no lower than a town wall, 4", ""},
            // a town wall, or a tower on it, whose shadow falls beyond the reach east of its rectangle
            {"rampart height 3 tall 4.5\n", "line 2: rampart tall 4.5: a town wall 4.5 high under merlons of 0.3125 casts its shadow 1.925", "beyond the reach of 1.875 (a lower wall or lower merlons)"},
            {"rampart tower 2.5 rise 1.25\n", "line 2: rampart tower 2.5: a tower on the east wall, 2.125 from its middle to its side on a wall 2 thick and 4 high, casts its shadow 2.95",
             "beyond the reach of 1.875 (a thinner tower, a thicker wall or a lower one)"},
            {"rampart tower 1.375\nrampart thick 1 height 3 tall 4\n", "line 2: rampart tower 1.375: a tower on the east wall, 1 from its middle to its side on a wall 1 thick and 4 high", ""},
            {"rampart merlon 0.5 0.3125 step 0.5\n", "line 2: rampart step 0.5: from one merlon to the next is an eighth more than a merlon's width at the least", ""},
            {"rampart height 2.5\nrampart gate 1.5 2.75 above 0.75\n", "line 3: rampart gate 1.5 2.75: the gateway needs 0.625 of wall above it, and the gatehouse is 3.25 high", ""},
            {"module storey 2.5 tall 3\n", "line 2: module tall 3: the walls of a tall module are 0.75 higher than those of a module at the least, and those are 2.5 high", ""},
            // lines that do not read
            {"house pitch 1 pitch 1.2\n", "line 2: this architecture says house pitch twice (lines 2 and 2)", ""},
            {"house pitch 1\nnote a note\nhouse eaves 0.25 pitch 1.2\n", "line 4: this architecture says house pitch twice (lines 2 and 4)", ""},
            {"note one\nnote two\n", "line 3: this architecture says its note twice (lines 2 and 3)", ""},
            {"house roofs 1\n", "line 2: 'roofs' is not a key of a `house` line (pitch, eaves, thick, storey, upper, plinth, window, sill, door, bay, clear, full, pairs)", ""},
            {"castle keep 1\n", "line 2: 'castle' is not something an architecture says (note, like, weight, and the lines house, upper, main, wing, behind, annex, porch, tower, turret, chimney, dormer, dress, parts, hall, rampart, module)", ""},
            {"house\n", "line 2: a `house` line says keys with their numbers (pitch, ", ""},
            {"house pitch\n", "line 2: house pitch wants a number", ""},
            {"house pitch steep\n", "line 2: 'steep' is not a number (house pitch)", ""},
            {"house pitch 1e999\n", "line 2: '1e999' is not a finite number (house pitch)", ""},
            {"house pitch nan\n", "line 2: 'nan' is not a", ""},
            {"house window 0.5\n", "line 2: house window wants two numbers: how wide, then how high", ""},
            {"chimney size 0.5 rise 1\n", "line 2: 'rise' is not a number (chimney size)", ""},
            // `like`
            {"house pitch 1\nlike classic\n", "line 3: `like` comes before the lines that say numbers", ""},
            {"weight roof slate 1\nlike classic\n", "line 3: `like` comes before the lines that say numbers", ""},
            {"like classic\nlike classic\n", "line 3: this architecture says `like` twice", ""},
            {"like a house of cards\n", "line 2: like a house of cards: there is no architecture called 'a house of cards'", ""},
            {"like mine\n", "line 2: like mine: there is no architecture called 'mine'", ""},
        };
        for (const Refused& r : refused) {
            const std::string why = refusal(mine(r.lines));
            CHECK(starts(why, r.says) && has(why, r.names), "the lines\n%sare %s\n   and not: %s ... %s", r.lines, why.empty() ? "read" : ("refused: " + why).c_str(), r.says, r.names);
        }
        // records that do not start or end as they should, and names that are taken
        struct Whole {
            std::string text;
            const char* says;
        };
        const ArchitectureRecord& g3 = generated_architecture(3);
        const Whole wholes[] = {
            {"define architecture mine\nhouse pitch 1\n", "line 1: the architecture 'mine' has no end: a record ends with a line that says `end`"},
            {"define architecture mine\nhouse pitch 1\ndefine architecture other\nend\n", "line 3: the architecture 'mine' (line 1) has no end"},
            {"define architecture mine\nhouse pitch 1\nend of it\n", "line 3: `end` stands alone on its line"},
            {"define architecture\nend\n", "line 1: an architecture starts with `define architecture NAME`"},
            {"define architecture Steep Thatch\nend\n", "line 1: 'Steep Thatch' is not a name for an architecture: small letters, digits, - and _, single spaces between words"},
            {"define architecture 9 lives\nend\n", "line 1: '9 lives' is not a name for an architecture"},
            {"house pitch 1\n", "line 1: "},
            {"define architecture steep thatch\nhouse pitch 1\nend\n", "line 1: 'steep thatch' is the name of a built-in architecture: an architecture of your own needs a name of its own"},
            {"define architecture classic\nhouse pitch 1\nend\n", "line 1: 'classic' is the name of a built-in architecture"},
            {"define architecture generated-3\nhouse pitch 1.95\nend\n",
             "line 1: 'generated-3' is a name of the generator (generated-N is the architecture that seed N makes): an architecture of your own needs a name of its own"},
            {"define architecture generated\nend\n", "line 1: 'generated' is a name of the generator"},
            {"define architecture generated-towers\nend\n", "line 1: 'generated-towers' is a name of the generator"},
            {"define architecture mine\nhouse pitch 1\nend\n\ndefine architecture mine\nhouse pitch 1.2\nend\n", "line 5: the architecture 'mine' is defined twice, differently (lines 1 and 5)"},
        };
        for (const Whole& w : wholes) {
            const std::string why = refusal(w.text);
            CHECK(starts(why, w.says), "the text\n%sis %s\n   and not: %s", w.text.c_str(), why.empty() ? "read" : ("refused: " + why).c_str(), w.says);
        }
        // the generator's own record under its name is that record (nothing to add); a record said twice the same is one
        Records out;
        std::string why = refusal(write_record(g3), &out);
        CHECK(why.empty() && out.architectures.empty(), "generated-3 as it is printed: %s (%zu records)", why.c_str(), out.architectures.size());
        why = refusal("define architecture mine\nhouse pitch 1\nend\ndefine architecture mine\nhouse pitch 1\nend\n", &out);
        CHECK(why.empty() && out.architectures.size() == 1, "a record said twice the same: %s (%zu records)", why.c_str(), out.architectures.size());
        // a record that another file knows otherwise
        Records known, more;
        CHECK(refusal(mine("house pitch 1\n"), &known).empty(), "a record does not read");
        std::string error;
        CHECK(!read_records(mine("house pitch 1.2\n"), more, error, &known) && has(error, "an architecture called 'mine' is known already, and it is another"), "a record that is known otherwise: %s",
              error.c_str());
        Records again;
        CHECK(refusal(mine("house pitch 1.2\n"), &again).empty() && !merge_records(known, again, error) && has(error, "mine"), "two files with two records of one name are joined: %s", error.c_str());
    }
    // ---- `like`: a copy, which the lines after it change; without it a record starts as the classic
    {
        Records out;
        std::string why = refusal("define architecture mine\nlike steep thatch\nhouse pitch 1.2\nend\n"
                                  "define architecture second\nnote of its own\nlike mine\nweight roof slate 1\nend\n"
                                  "define architecture third\nlike classic\nend\n"
                                  "define architecture fourth\nlike generated-3\nhouse full 0.5\nend\n",
                                  &out);
        CHECK(why.empty() && out.architectures.size() == 4, "records with `like`: %s", why.c_str());
        if (out.architectures.size() == 4) {
            ArchitectureRecord a = builtin("steep thatch");
            a.name = "mine", a.house.pitch = 1.2;
            CHECK(out.architectures[0] == a, "`like steep thatch` and a pitch is not the steep thatch with that pitch");
            a.name = "second", a.note = "of its own", a.weight.roof = {0, 1, 0, 0};
            CHECK(out.architectures[1] == a, "`like` of a record of the same text, after a note, is not that record with the note");
            ArchitectureRecord c;
            c.name = "third", c.note = builtin("classic").note;
            CHECK(out.architectures[2] == c, "`like classic` is not the classic");
            ArchitectureRecord g = generated_architecture(3);
            g.name = "fourth", g.house.full = 0.5;
            CHECK(out.architectures[3] == g, "`like generated-3` is not what seed 3 makes");
        }
        // a record of a file that was read before (--archetypes FILE, then a map)
        Records known, later;
        std::string error;
        CHECK(refusal(mine("house pitch 1.3\n"), &known).empty() && read_records("define architecture after\nlike mine\nend\n", later, error, &known) && later.architectures.size() == 1 &&
                  later.architectures[0].house.pitch == 1.3,
              "`like` of a record that is known from a file: %s", error.c_str());
    }
    // ---- the example of the design reads as it stands
    {
        Records out;
        const std::string why = refusal("define architecture steep thatch example\n"
                                        "note low stone walls under steep thatch that comes far down; small deep-set windows; stout round towers\n"
                                        "like classic\n"
                                        "house pitch 1.4 eaves 0.25\n"
                                        "house storey 1.8 upper 1.5\n"
                                        "house window 0.4 0.55\n"
                                        "house bay 1.25\n"
                                        "tower pitch 2.2 rise 1.5 round 0.8\n"
                                        "weight roof shakes 0.1 slate 0.1 pantiles 0 thatch 0.8\n"
                                        "weight wall timber 0.2 stone 0.6 brick 0 boards 0.2\n"
                                        "weight shape gable 0.5 hip 0.1 facing 0.4\n"
                                        "end\n",
                                        &out);
        CHECK(why.empty() && out.architectures.size() == 1, "the example of the design: %s", why.c_str());
        if (out.architectures.size() == 1) {
            const ArchitectureRecord& r = out.architectures[0];
            CHECK(r.house.pitch == 1.4 && r.house.eaves == 0.25 && r.house.storey == 1.8 && r.house.upper == 1.5 && r.house.window_w == 0.4 && r.house.window_h == 0.55 && r.house.bay == 1.25 &&
                      r.tower.pitch == 2.2 && r.tower.rise == 1.5 && r.tower.round == 0.8 && r.weight.roof == (std::array<double, 4>{0.1, 0.1, 0, 0.8}) &&
                      r.weight.wall == (std::array<double, 4>{0.2, 0.6, 0, 0.2}) && r.weight.shape == (std::array<double, 3>{0.5, 0.1, 0.4}) && r.house.door_h == 1.5,
                  "the example of the design is not kept as it is said");
            // what it builds is sound, and what it does not build is refused with a reason: under its steep roofs a house
            // 2.5 deep needs five tiles of height, so the houses four tiles high (one in seven) are refused
            const ArchitectureTrial t = try_architecture(r);
            CHECK(t.broken.empty() && t.tried == 200 && t.fit + t.refused == t.tried && t.fit * 5 >= t.tried * 4, "the example of the design builds %d of %d houses; %s", t.fit, t.tried,
                  t.broken.c_str());
            const int number = register_architecture(r);
            std::string why4, why5;
            CHECK(number > 0 && !check_building(a_building("house", 6, 4, 3, number), 12, 12, why4) && has(why4, "in the architecture 'steep thatch example' needs 5 tiles of height at least") &&
                      check_building(a_building("house", 6, 5, 3, number), 12, 12, why5),
                  "a house of the example four tiles high: %s; five tiles high: %s", why4.c_str(), why5.c_str());
        }
    }
    // ---- the registry: a record has one number, by what it says; the built-in ones come first, the classic is 0
    {
        for (std::size_t k = 0; k < all.size(); ++k) {
            CHECK(register_architecture(all[k]) == static_cast<int>(k) && architecture_record(static_cast<int>(k)) == all[k], "the built-in '%s' is not number %zu", all[k].name.c_str(), k);
            int number = -1;
            std::string why;
            CHECK(architecture_number(all[k].name, nullptr, 1, number, why) && number == static_cast<int>(k), "'%s' by its name: %s", all[k].name.c_str(), why.c_str());
        }
        ArchitectureRecord a = renamed(builtin("broad hips"), "registered a"), b = a;
        b.house.pitch = 0.7;
        const int na = register_architecture(a), nb = register_architecture(b);
        CHECK(na >= static_cast<int>(all.size()) && nb >= static_cast<int>(all.size()) && na != nb && register_architecture(a) == na && register_architecture(b) == nb &&
                  architecture_record(na) == a && architecture_record(nb) == b && architecture_count() > std::max(na, nb),
              "two records of one's own are numbers %d and %d", na, nb);
        CHECK(register_architecture(renamed(b, "classic")) == -1 && register_architecture(ArchitectureRecord{}) == -1 && register_architecture(renamed(all[0], "steep thatch")) == -1,
              "a record that takes the name of a built-in one and is another (were it only in its note) is registered");
        CHECK(architecture_record(-1) == all[0] && architecture_record(1 << 30) == all[0], "a number that no architecture has does not give the classic");
        // by name: one of one's own, the generator's, and none
        Records own;
        own.architectures.push_back(a);
        int number = -1;
        std::string why;
        CHECK(architecture_number("registered a", &own, 1, number, why) && number == na, "a record of one's own by its name: %s", why.c_str());
        CHECK(!architecture_number("registered a", nullptr, 1, number, why) && has(why, "there is no architecture called 'registered a'") && has(why, "steep thatch") && has(why, "generated-N"),
              "a name that is not known: %s", why.c_str());
        int g7 = -1, g = -1, g8 = -1;
        CHECK(architecture_number("generated-7", nullptr, 1, g7, why) && architecture_number("generated", nullptr, 7, g, why) && architecture_number("generated", nullptr, 8, g8, why) && g7 == g &&
                  g8 != g && architecture_record(g7) == generated_architecture(7) && architecture_record(g7).name == "generated-7",
              "generated-7 is number %d, and `generated` with the seed 7 is %d", g7, g);
        CHECK(find_architecture_record("steep thatch") == &builtin("steep thatch") && find_architecture_record("registered a", &own) == &own.architectures[0] &&
                  find_architecture_record("generated-7") == &generated_architecture(7) && !find_architecture_record("nothing of the kind") && !find_architecture_record("generated-x"),
              "a record is not found by its name");
    }
}

TEST_SUITE(architecture_classic) {
    // ---- the classic record is today's numbers: the text of the record that says nothing, written out
    const char* const kClassic =
        "define architecture classic\n"
        "house pitch 0.9 eaves 0.125 thick 0.09375\n"
        "house storey 2 upper 1.6875 plinth 0.25\n"
        "house window 0.55 0.75 sill 0.6875\n"
        "house door 0.875 1.5\n"
        "house bay 1 clear 0.5 full 0 pairs 0\n"
        "upper window 0.55 0.6875 sill 0.4375\n"
        "main width 2.5 garden 1 least 2.5 most 4.5 two 4\n"
        "wing width 1.75 wider 1.25 out 2 more 2.5 door 0.35 lower 0.4\n"
        "behind width 1.75 wider 1 back 1.5 more 1.5 far 5 lower 0.6 often 1\n"
        "annex width 1.25 wider 0.5 depth 2.5 back 0.5 lean 0.75 often 1\n"
        "porch width 1.25 out 1.5 often 1\n"
        "tower pitch 1.75 radius 0.75 wider 0.25 rise 1.25 more 0.5 round 0.6\n"
        "tower slit 0.25 0.8125 sill 0.75\n"
        "turret radius 0.5 wider 0.125 rise 0.75 more 0.5 often 1\n"
        "chimney size 0.375 0.5 rise 0.4375 most 2 second 0.7 smoke 0.65\n"
        "dormer size 0.625 0.5 gap 1.5 most 5 often 0.7\n"
        "dress quoins 1 brick-quoins 0.45 courses 1 plinths 1 sills 1 shutters 0.6 boxes 0.5\n"
        "parts wing-stone 0.25 annex-boards 0.45 annex-shakes 0.4 tower-stone 0.7 tower-slate 0.6\n"
        "weight storeys one 0.5 two 0.5\n"
        "weight plan block 0.2 ell 0.3 tee 0.15 you 0.15 tower 0.2\n"
        "weight shape gable 0.4 hip 0.3 facing 0.3\n"
        "weight roof shakes 0.3 slate 0.25 pantiles 0.3 thatch 0.15\n"
        "weight wall timber 0.25 stone 0.25 brick 0.25 boards 0.25\n"
        "weight adds none 0.2 one 0.4 two 0.3 three 0.1\n"
        "weight front mirrored 1 aside 0\n"
        "weight door plain 0.34 hood 0.34 canopy 0.32\n"
        "weight stone-head lintel 0.5 arch 0.5\n"
        "weight brick-head soldiers 0.45 arch 0.35 lintel 0.2\n"
        "hall pitch 0.5 tooth 0.8 office 0.8 lean 0.45 entrance 0.75\n"
        "hall storey 3 tall 4 bay 1\n"
        "hall arch 0.6875 sill 0.5625 head 0.5625\n"
        "hall door 1.5 2.1875\n"
        "rampart thick 2 height 3 tall 4\n"
        "rampart merlon 0.25 0.3125 step 0.5\n"
        "rampart tower 1.375 rise 1.25 pitch 1.75\n"
        "rampart gate 1.5 2.125 above 1.25\n"
        "module storey 2 tall 3\n"
        "end\n";
    const ArchitectureRecord none;
    CHECK(write_record(none) == kClassic, "the record that says nothing is not today's numbers; it is written:\n%s", write_record(none).c_str());
    CHECK(renamed(builtin_architectures()[0], "classic").house == none.house && register_architecture(builtin_architectures()[0]) == 0 && Building{}.architecture == 0 &&
              MapSpec{}.architecture == "classic",
          "a building or a map that says nothing is not in the classic architecture");
    // (the numbers that the checks of houses, of volumes and of roofs still call by their old names)
    CHECK(building_detail::kHousePitch == none.house.pitch && building_detail::kHouseOver == none.house.eaves && building_detail::kHouseThick == none.house.thick &&
              building_detail::kOneStorey == none.house.storey && building_detail::kTwoStoreys == none.house.storey + none.house.upper,
          "the constants of houses are not the classic record's numbers");
    // ---- a record that says the same under another name is another architecture to the code (another number, other
    // entries where plans are kept): it plans the same houses and draws the same pictures as no architecture at all
    ArchitectureRecord twin_record = none;
    twin_record.name = "classic twin";
    const int twin = register_architecture(twin_record);
    CHECK(twin >= static_cast<int>(builtin_architectures().size()), "a twin of the classic is number %d", twin);
    const Tint tint;
    int houses = 0, plans = 0;
    for (uint64_t seed = 1; seed <= 150; ++seed) {
        const int w = 3 + static_cast<int>(seed % 10), h = 4 + static_cast<int>((seed / 10) % 7);
        Building a = a_building("house", w, h, seed * 7919, 0), b = a_building("house", w, h, seed * 7919, twin);
        std::string why_a, why_b;
        const bool fits_a = check_building(a, w + 4, h + 4, why_a), fits_b = check_building(b, w + 4, h + 4, why_b);
        // (a refusal names the architecture when it is not the classic)
        const std::string named = " in the architecture 'classic twin'";
        std::string why_b_plain = why_b;
        if (const std::size_t at = why_b_plain.find(named); at != std::string::npos) why_b_plain.erase(at, named.size());
        CHECK(fits_a == fits_b && why_a == why_b_plain, "a house %d x %d of seed %d: %s; in the twin of the classic: %s", w, h, static_cast<int>(seed), fits_a ? "fits" : why_a.c_str(),
              fits_b ? "fits" : why_b.c_str());
        if (!fits_a || !fits_b) continue;
        ++houses;
        Building sa = settled(a, 4), sb = settled(b, 4);
        CHECK(sb.architecture == twin, "settling a house loses its architecture");
        sb.architecture = 0;
        CHECK(sa == sb, "a house %d x %d of seed %d settles otherwise in the twin of the classic", w, h, static_cast<int>(seed));
        CHECK(building_parts(a, 4) == building_parts(b, 4), "a house %d x %d of seed %d has other parts in the twin of the classic", w, h, static_cast<int>(seed));
        const std::vector<BuildingOpening> oa = building_openings(a, 4), ob = building_openings(b, 4);
        bool same = oa.size() == ob.size();
        for (std::size_t i = 0; same && i < oa.size(); ++i) same = oa[i].door == ob[i].door && oa[i].x0 == ob[i].x0 && oa[i].y0 == ob[i].y0 && oa[i].x1 == ob[i].x1 && oa[i].y1 == ob[i].y1;
        CHECK(same, "a house %d x %d of seed %d has other openings in the twin of the classic", w, h, static_cast<int>(seed));
        plans += 1;
        if (seed % 5 != 0) continue;
        for (const int T : {16, 24, 32})
            CHECK(differing_pixels(draw_building(a, tint, 4, 0, 0, T), draw_building(b, tint, 4, 0, 0, T)) == 0, "a house %d x %d of seed %d at %d pixels is drawn otherwise in the twin of the classic", w,
                  h, static_cast<int>(seed), T);
    }
    CHECK(houses >= 120 && plans == houses, "%d houses were compared", houses);
    // every plan, shape and number of storeys said outright; and the other kinds of building
    for (int plan = 0; plan < 5; ++plan)
        for (int shape = 0; shape < 3; ++shape)
            for (int storeys = 0; storeys < 2; ++storeys) {
                Building a = a_building("house", 8, 8, 77 + plan, 0);
                a.plan = plan, a.shape = shape, a.storeys = storeys, a.adds = 2;
                Building b = a;
                b.architecture = twin;
                std::string why;
                if (!check_building(a, 12, 12, why)) continue;
                CHECK(check_building(b, 12, 12, why), "a house of plan %d that fits does not fit the twin of the classic: %s", plan, why.c_str());
                CHECK(differing_pixels(draw_building(a, tint, 4, 0, 0, 32), draw_building(b, tint, 4, 0, 0, 32)) == 0 &&
                          differing_pixels(draw_building(a, tint, 4, 1, 0, 16), draw_building(b, tint, 4, 1, 0, 16)) == 0,
                      "a house of plan %d, shape %d, %d storeys is drawn otherwise in the twin of the classic", plan, shape, storeys + 1);
            }
    struct Other {
        const char* kind;
        int w, h;
    };
    for (const Other& o : {Other{"hall", 8, 8}, Other{"hall", 6, 6}, Other{"hall", 9, 7}, Other{"rampart", 13, 14}, Other{"rampart", 28, 23}, Other{"module", 7, 6}, Other{"module", 4, 4}})
        for (const uint64_t seed : {1, 2, 3, 4, 5}) {
            const Building a = a_building(o.kind, o.w, o.h, seed, 0), b = a_building(o.kind, o.w, o.h, seed, twin);
            std::string why;
            CHECK(check_building(a, o.w + 4, o.h + 4, why) && check_building(b, o.w + 4, o.h + 4, why), "a %s %d x %d does not fit: %s", o.kind, o.w, o.h, why.c_str());
            Building sb = settled(b, 4);
            sb.architecture = 0;
            CHECK(settled(a, 4) == sb && building_parts(a, 4) == building_parts(b, 4), "a %s %d x %d of seed %d settles otherwise in the twin of the classic", o.kind, o.w, o.h,
                  static_cast<int>(seed));
            for (const int T : {16, 32})
                if (T == 16 || seed <= 2)
                    CHECK(differing_pixels(draw_building(a, tint, 4, 0, 0, T), draw_building(b, tint, 4, 0, 0, T)) == 0, "a %s %d x %d of seed %d at %d pixels is drawn otherwise in the twin of the classic",
                          o.kind, o.w, o.h, static_cast<int>(seed), T);
        }
    // ---- a map that names the classic architecture is the map that names none
    for (const char* scene : {"town", "walled", "works", "station"}) {
        MapSpec plain, named;
        std::string why;
        CHECK(sample_map(scene, 2, plain) && sample_map_in(scene, 2, "classic", nullptr, named, why), "no sample %s: %s", scene, why.c_str());
        const std::string text = write_map(plain);
        CHECK(text == write_map(named) && !has(text, "architecture"), "the sample %s in the classic architecture is written otherwise, or says its architecture", scene);
        // read with a line that names the classic, it is the same map
        MapSpec back;
        std::string said = text;
        const std::size_t at = said.find("\nseed ");
        CHECK(at != std::string::npos, "the map of the sample %s says no seed", scene);
        if (at == std::string::npos) continue;
        said.insert(at, "\narchitecture classic");
        CHECK(read_map(said, back, why) && back.architecture == "classic" && back.buildings == plain.buildings && write_map(back) == text, "the sample %s with `architecture classic`: %s",
              scene, why.c_str());
        for (const Building& b : back.buildings) CHECK(b.architecture == 0, "a building of a map in the classic architecture has the number %d", b.architecture);
    }
    {
        MapSpec town;
        CHECK(sample_map("town", 3, town), "no sample town");
        town.tile = 16;
        const Baked baked = bake(town);
        const std::string json = baked_json(baked, "town");
        CHECK(baked.architecture == "classic" && baked.architecture_number == 0 && !has(json, "architecture"), "the JSON of a map in the classic architecture says its architecture");
    }
}

TEST_SUITE(architecture_maps) {
    const int steep = register_architecture(builtin("steep thatch")), brick = register_architecture(builtin("brick rows"));
    // ---- a map names its architecture; a building may name another
    MapSpec street = a_street(6);
    std::string why;
    CHECK(set_architecture(street, "steep thatch", nullptr, why) && street.architecture == "steep thatch" && map_architecture(street) == steep, "the street in steep thatch: %s", why.c_str());
    for (const Building& b : street.buildings) CHECK(b.architecture == steep, "a house of the street has the number %d", b.architecture);
    street.buildings[2].architecture = brick;
    CHECK(check_map(street, why), "the street is refused: %s", why.c_str());
    const std::string text = write_map(street);
    CHECK(has(text, "\narchitecture steep thatch\nseed 6\n") && has(text, "building house 16 2 6 7 architecture brick rows\n") && has(text, "building house 1 3 6 6\n") &&
              !has(text, "define architecture"),
          "the street is written as\n%s", text.c_str());
    {
        MapSpec back;
        std::string error;
        CHECK(read_map(text, back, error) && back.architecture == "steep thatch" && back.buildings == street.buildings && write_map(back) == text, "the street does not read back: %s",
              error.c_str());
        CHECK(back.buildings.size() == 4 && back.buildings[2].architecture == brick && back.buildings[0].architecture == steep, "the houses of the street read back in other architectures");
        for (const int f : {0, 2}) CHECK(differing_pixels(render_map(street, f), render_map(back, f)) == 0, "frame %d: the street read back is drawn otherwise", f);
        // the baked map is the map drawn whole; the JSON says the architecture of the map, and of the house in another
        const Baked baked = bake(street);
        CHECK(baked.architecture == "steep thatch" && baked.architecture_number == steep, "the baked street is in '%s'", baked.architecture.c_str());
        for (const int f : {0, 3}) CHECK(differing_pixels(render_map(street, f), baked.picture(f)) == 0, "frame %d: the street drawn whole is not the street baked", f);
        const std::string json = baked_json(baked, "street");
        std::size_t count = 0;
        for (std::size_t at = json.find("\"architecture\""); at != std::string::npos; at = json.find("\"architecture\"", at + 1)) ++count;
        CHECK(has(json, "  \"architecture\": \"steep thatch\",\n") && has(json, ", \"architecture\": \"brick rows\"") && count == 2, "the JSON of the street says its architectures %zu times",
              count);
        // in another architecture it is another picture, and the classic one is another again
        MapSpec classic = a_street(6), other = a_street(6);
        CHECK(set_architecture(other, "tall pantiles", nullptr, error), "the street in tall pantiles: %s", error.c_str());
        const Image a = render_map(street, 0), b = render_map(classic, 0), c = render_map(other, 0);
        CHECK(differing_pixels(a, b) > 2000 && differing_pixels(a, c) > 2000 && differing_pixels(b, c) > 2000, "the street in three architectures differs in %ld, %ld and %ld pixels",
              differing_pixels(a, b), differing_pixels(a, c), differing_pixels(b, c));
    }
    // ---- architectures of the map's own: defined in it, used by it and by one of its buildings; carried when it is written
    {
        const std::string defined = with_buildings(write_map(a_street(4)),
                                                   "architecture low eaves\n"
                                                   "define architecture low eaves\nnote broad eaves over low walls\nlike broad hips\nhouse eaves 0.4375\nend\n"
                                                   "define architecture thin towers\nlike slate spires\ntower radius 0.625 wider 0\nend\n"
                                                   "define architecture not used\nhouse pitch 1.1\nend\n"
                                                   "building house 1 3 6 6\n"
                                                   "building house 8 3 7 6 plan tower architecture thin towers\n"
                                                   "building house 16 2 6 7 wall stone architecture classic\n"
                                                   "building house 23 3 6 6 architecture generated-5\n");
        MapSpec map;
        std::string error;
        CHECK(read_map(defined, map, error) && check_map(map, error), "a map with architectures of its own: %s", error.c_str());
        CHECK(map.architecture == "low eaves" && map.records.architectures.size() == 3 && map.buildings.size() == 4, "the map has %zu architectures of its own and %zu buildings",
              map.records.architectures.size(), map.buildings.size());
        if (map.buildings.size() == 4 && map.records.architectures.size() == 3) {
            const ArchitectureRecord& low = architecture_record(map.buildings[0].architecture);
            const ArchitectureRecord& thin = architecture_record(map.buildings[1].architecture);
            CHECK(low.name == "low eaves" && low.house.eaves == 0.4375 && low.house.pitch == builtin("broad hips").house.pitch && low.note == "broad eaves over low walls" &&
                      map_architecture(map) == map.buildings[0].architecture,
                  "the map's architecture is '%s'", low.name.c_str());
            CHECK(thin.name == "thin towers" && thin.tower.wider == 0 && thin.tower.pitch == builtin("slate spires").tower.pitch && map.buildings[1].plan == 4, "the second house is in '%s'",
                  thin.name.c_str());
            CHECK(map.buildings[2].architecture == 0 && map.buildings[2].wall == 1 && architecture_record(map.buildings[3].architecture) == generated_architecture(5),
                  "the third house is not in the classic architecture, or the fourth not in that of seed 5");
            // written, it carries its records (the one it does not use too: it said it), and reads back to the same
            const std::string written = write_map(map);
            CHECK(has(written, "define architecture low eaves\n") && has(written, "define architecture thin towers\n") && has(written, "define architecture not used\n") &&
                      !has(written, "define architecture generated-5") && !has(written, "define architecture classic") && !has(written, "define architecture broad hips") &&
                      has(written, "plan tower architecture thin towers\n") && has(written, "wall stone architecture classic\n") && has(written, " architecture generated-5\n"),
                  "the map is written as\n%s", written.c_str());
            MapSpec back;
            CHECK(read_map(written, back, error) && back.buildings == map.buildings && write_map(back) == written, "the map does not read back from its text: %s", error.c_str());
            for (const int f : {0, 1}) CHECK(differing_pixels(render_map(map, f), render_map(back, f)) == 0, "frame %d: the map read back is drawn otherwise", f);
            MapSpec small = map;
            small.tile = 16;
            const Baked baked = bake(small);
            CHECK(differing_pixels(render_map(small, 0), baked.picture(0)) == 0, "the map drawn whole is not the map baked");
            const std::string json = baked_json(baked, "map");
            CHECK(has(json, "  \"architecture\": \"low eaves\",\n") && has(json, "\"architecture\": \"thin towers\"") && has(json, "\"architecture\": \"classic\"") &&
                      has(json, "\"architecture\": \"generated-5\""),
                  "the JSON of the map does not say its architectures");
        }
    }
    // ---- a record left open ends at the map's `architecture` line, as at its other lines (not read as a line of the record)
    {
        MapSpec open;
        std::string error;
        const std::string text = with_buildings(write_map(a_street(4)), "define biome left open\nworld temperate\narchitecture steep thatch\nend\nbuilding house 1 3 6 6\n");
        CHECK(!read_map(text, open, error) && has(error, "the biome 'left open'") && has(error, "has no end"), "a record left open takes the map's architecture line: %s", error.c_str());
    }
    // ---- architectures of a file read before the map (--archetypes FILE): the map carries what it uses of them
    {
        Records file;
        std::string error;
        CHECK(read_records("define architecture from a file\nlike boards and porches\nporch out 1.75\nend\ndefine architecture also there\nhouse pitch 1\nend\n", file, error), "a file of records: %s",
              error.c_str());
        const std::string named = with_buildings(write_map(a_street(4)), "architecture from a file\nbuilding house 1 3 6 6\nbuilding house 8 3 7 6 architecture also there\n");
        MapSpec map, alone;
        CHECK(!read_map(named, alone, error) && starts(error, "line ") && has(error, "there is no architecture called 'from a file'"), "a map that names an architecture that it has not: %s",
              error.c_str());
        CHECK(read_map(named, map, error, &file) && check_map(map, error), "a map that names an architecture of a file: %s", error.c_str());
        CHECK(map.records.architectures.size() == 2 && architecture_record(map.buildings[0].architecture).porch.out == 1.75, "the map carries %zu architectures", map.records.architectures.size());
        const std::string written = write_map(map);
        MapSpec back;
        CHECK(has(written, "define architecture from a file\n") && has(written, "define architecture also there\n") && read_map(written, back, error) && back.buildings == map.buildings,
              "the map written with the records of a file does not read back alone: %s", error.c_str());
        CHECK(differing_pixels(render_map(map, 0), render_map(back, 0)) == 0, "the map read back alone is drawn otherwise");
        // set by hand (as the tool's --architecture does), with the file's records
        MapSpec set = a_street(4);
        CHECK(set_architecture(set, "also there", &file, error) && set.records.architectures.size() == 1 && has(write_map(set), "define architecture also there\n") &&
                  !has(write_map(set), "from a file"),
              "a map set to an architecture of a file: %s", error.c_str());
        CHECK(!set_architecture(set, "from nowhere", &file, error) && has(error, "there is no architecture called 'from nowhere'") && set.architecture == "also there",
              "a map set to an architecture that there is not: %s", error.c_str());
        // a building given the number of a record that the map has not: written, the map carries it
        MapSpec by_number = a_street(4);
        by_number.buildings[1].architecture = register_architecture(file.architectures[0]);
        const std::string carried = write_map(by_number);
        CHECK(check_map(by_number, error) && has(carried, "define architecture from a file\n") && has(carried, " architecture from a file\n") && read_map(carried, back, error) &&
                  back.buildings == by_number.buildings,
              "a building in an architecture by its number: %s", error.c_str());
    }
    // ---- generated: the architecture of the map's own seed, or of a seed that is named
    {
        const std::string said = with_buildings(write_map(a_street(11)), "architecture generated\nbuilding house 1 3 6 6\nbuilding house 8 3 7 6 architecture generated-12\n");
        MapSpec map;
        std::string error;
        CHECK(read_map(said, map, error) && check_map(map, error), "a map in the architecture of its seed: %s", error.c_str());
        CHECK(map.architecture == "generated" && map.buildings.size() == 2 && architecture_record(map.buildings[0].architecture) == generated_architecture(11) &&
                  architecture_record(map.buildings[1].architecture) == generated_architecture(12) && map.records.architectures.empty(),
              "`architecture generated` in a map of seed 11 is not the architecture that seed 11 makes");
        const std::string written = write_map(map);
        MapSpec back;
        CHECK(has(written, "\narchitecture generated\n") && has(written, " architecture generated-12\n") && !has(written, "define architecture") && read_map(written, back, error) &&
                  back.buildings == map.buildings,
              "a map in a generated architecture is written as\n%s", written.c_str());
        // another seed: the buildings of the map's architecture follow, the others stay
        const int twelve = map.buildings[1].architecture;
        set_map_seed(map, 13);
        CHECK(map.seed == 13 && architecture_record(map.buildings[0].architecture) == generated_architecture(13) && map.buildings[1].architecture == twelve && check_map(map, error),
              "a map in the architecture of its seed, given another seed: %s", error.c_str());
        const Baked baked = bake(map);
        CHECK(baked.architecture == "generated" && architecture_record(baked.architecture_number).name == "generated-13" && has(baked_json(baked, "map"), "  \"architecture\": \"generated\",\n"),
              "the baked map is in '%s'", baked.architecture.c_str());
    }
    // ---- what is refused, with its line and its reason
    {
        const std::string street_text = write_map(a_street(4));
        struct Refused {
            std::string more;
            int line;  // of `more`, from 1
            const char* says;
        };
        const Refused refused[] = {
            {"architecture nowhere\nbuilding house 1 3 6 6\n", 1, "there is no architecture called 'nowhere' (built in: classic, steep thatch, "},
            {"building house 1 3 6 6\nbuilding house 8 3 7 6 architecture nowhere\n", 2, "there is no architecture called 'nowhere'"},
            {"building house 1 3 6 6 architecture\n", 1, "a building names its architecture last on its line: `architecture NAME`"},
            {"building house 1 3 6 6 architecture steep thatch wall stone\n", 1, "there is no architecture called 'steep thatch wall stone'"},
            {"define architecture mine\nhouse pitch 3.5\nend\n", 2, "house pitch 3.5: "},
            {"define architecture steep thatch\nhouse pitch 1\nend\n", 1, "'steep thatch' is the name of a built-in architecture"},
            {"define architecture generated-2\nhouse pitch 1\nend\n", 1, "'generated-2' is a name of the generator"},
            {"architecture tall pantiles\nbuilding house 1 5 6 4 storeys 2\n", 2, "a house 6 x 4 in the architecture 'tall pantiles', of two storeys, needs 6 tiles of height at least, and this one has 4"},
        };
        for (const Refused& r : refused) {
            MapSpec map;
            std::string error;
            int first = 0;
            const std::string text_of_it = with_buildings(street_text, r.more, &first);
            const bool ok = read_map(text_of_it, map, error) && check_map(map, error);
            const std::string at = "line " + std::to_string(first + r.line - 1) + ": ";
            CHECK(!ok && has(error, r.says) && (starts(error, at) || !starts(error, "line ")), "the lines\n%sare %s\n   and not: %s%s", r.more.c_str(),
                  ok ? "read" : ("refused: " + error).c_str(), at.c_str(), r.says);
        }
        // a name that is not known, in a map with records of its own: the refusal lists them too
        {
            MapSpec map;
            std::string error;
            const std::string text_of_it = with_buildings(street_text, "define architecture mine\nhouse pitch 1\nend\ndefine architecture ours\nhouse pitch 1.1\nend\n"
                                                                       "building house 1 3 6 6 architecture yours\n");
            CHECK(!read_map(text_of_it, map, error) && has(error, "there is no architecture called 'yours' (built in: classic, ") && has(error, "; of your own: mine, ours; generated-N is "),
                  "a name that is not known in a map with records of its own: %s", error.c_str());
        }
        // a building with the number of no architecture; two records of one name in one map
        MapSpec map = a_street(4);
        map.buildings[0].architecture = 1 << 20;
        std::string error;
        CHECK(!check_map(map, error) && has(error, "has the number of an architecture that there is not"), "a building with the number of no architecture: %s", error.c_str());
        map = a_street(4);
        ArchitectureRecord one = renamed(builtin("broad hips"), "one name"), other = one;
        other.house.pitch = 0.75;
        map.buildings[0].architecture = register_architecture(one), map.buildings[1].architecture = register_architecture(other);
        CHECK(!check_map(map, error) && has(error, "is in an architecture called 'one name', and so is another building, in another one of that name"),
              "two architectures of one name in a map: %s", error.c_str());
        map.buildings[1].architecture = 0;
        map.records.architectures.push_back(other);
        CHECK(!check_map(map, error) && has(error, "and the map's record of that name is another"), "a building in another architecture than the map's record of its name: %s", error.c_str());
    }
    // ---- the sample scenes in an architecture: every one can be built, and the town is another town
    {
        MapSpec plain, thatch;
        std::string error;
        CHECK(sample_map("town", 2, plain) && sample_map_in("town", 2, "steep thatch", nullptr, thatch, error) && check_map(thatch, error), "the town in steep thatch: %s", error.c_str());
        CHECK(thatch.architecture == "steep thatch" && thatch.buildings.size() == plain.buildings.size() && !thatch.buildings.empty(), "the town in steep thatch has %zu buildings",
              thatch.buildings.size());
        for (std::size_t k = 0; k < thatch.buildings.size() && k < plain.buildings.size(); ++k) {
            Building b = thatch.buildings[k];
            CHECK(b.architecture == steep, "a building of the town in steep thatch has the number %d", b.architecture);
            b.architecture = 0;
            CHECK(b == plain.buildings[k], "the town in steep thatch has other rectangles or choices than the town");
        }
        plain.tile = thatch.tile = 16;
        CHECK(differing_pixels(render_map(plain, 0), render_map(thatch, 0)) > 3000, "the town in steep thatch differs from the town in %ld pixels at 16",
              differing_pixels(render_map(plain, 0), render_map(thatch, 0)));
        const std::string written = write_map(thatch);
        MapSpec back;
        CHECK(read_map(written, back, error) && back.buildings == thatch.buildings && differing_pixels(render_map(back, 0), render_map(thatch, 0)) == 0,
              "the town in steep thatch does not read back from its text: %s", error.c_str());
        MapSpec none;
        CHECK(!sample_map_in("nowhere", 2, "steep thatch", nullptr, none, error) && has(error, "no sample map called 'nowhere'") &&
                  !sample_map_in("town", 2, "nowhere", nullptr, none, error) && has(error, "there is no architecture called 'nowhere'"),
              "a sample that there is not, or an architecture that there is not: %s", error.c_str());
    }
}
