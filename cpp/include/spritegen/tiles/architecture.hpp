// Tile generator: architectures as data.
//
// How the buildings of a town are proportioned is a record written as text,
// as a biome is (see archetypes.hpp): how steep the roofs of its houses are
// and how far their eaves reach, how tall a storey is, how large the windows
// and the doors are and how far apart, how deep a house is and how far its
// wings stand out, how its towers, chimneys and dormers are made, and what
// its houses lean toward: one storey or two, which plans, roof shapes,
// roofings and walls, how they are dressed. Then the main proportions of the
// halls of a works, of town walls and of the modules of a station.
//
// A building holds the number of its architecture (Building::architecture;
// 0 is the classic one, whose numbers are those every house had before
// architectures were records). A map names one for all its buildings
// (`architecture steep thatch`), and a building may name another. Lengths are
// in metres, as buildings are planned (a tile is a metre across and shows two
// metres of ground back), so a record means the same on tiles of 16, 24 and
// 32 pixels.
//
// The classic architecture and six more are built in:
// builtin_architecture_text() is the file they are read from, compiled into
// the library, and it begins with a note that explains every line. Records of
// one's own come from a file (`--archetypes FILE`) or from `define
// architecture NAME ... end` in a map. A seed makes one, too: `generated-N`
// (see generate_architecture below).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace spritegen::tiles {

struct Records;

// ---------------------------------------------------------------- record --

// Every member has the value of the classic architecture. A length is in
// metres, a share or a chance from 0 to 1, a pitch the rise of a roof over
// its run.
struct ArchitectureRecord {
    std::string name = "classic", note;

    // A house's roofs, storeys and fronts.
    struct House {
        double pitch = 0.9;       // of its roofs
        double eaves = 0.125;     // how far they reach beyond the walls
        double thick = 0.09375;   // how thick a roof is
        double storey = 2;        // the ground floor: the top of the walls of a house of one storey
        double upper = 1.6875;    // the upper floor of a house of two
        double plinth = 0.25;     // the plinth at the foot of a front
        double window_w = 0.55, window_h = 0.75;  // a window of the ground floor
        double sill = 0.6875;     // ... and how far above the ground it starts
        double door_w = 0.875, door_h = 1.5;
        double bay = 1;           // from the middle of one place for a window to the next
        double clear = 0.5;       // the wall a place needs either side of its middle within its front
        double full = 0;          // how often a place that the seed's rule leaves blank has a window all the same
        // How often a house lets two of a kind stand alone as a pair: two dormers, two chimneys that are mirror images
        // about the middle of their ridge, two lit windows that are mirror images about the door (0: never, as in the
        // classic architecture, whose houses have one dormer or three and more, and light a third window).
        double pairs = 0;
        bool operator==(const House&) const = default;
    } house;
    // The windows of the upper floor: their size, and how far above the floor they start.
    struct Upper {
        double window_w = 0.55, window_h = 0.6875;
        double sill = 0.4375;
        bool operator==(const Upper&) const = default;
    } upper;
    // The main block: its least width, how much of the room across it the seed may leave as garden; its depth at the
    // least, at the most with one storey, at the most with two.
    struct Main {
        double width = 2.5, garden = 1;
        double least = 2.5, most = 4.5, two = 4;
        bool operator==(const Main&) const = default;
    } main;
    // The wings toward the street: their least width and how much wider the seed may make them; how far they stand out
    // before the main block at the least, and how much further; how often the door of an L is on its wing; how often
    // the wings of a house of two storeys have one.
    struct Wing {
        double width = 1.75, wider = 1.25, out = 2, more = 2.5;
        double door = 0.35, lower = 0.4;
        bool operator==(const Wing&) const = default;
    } wing;
    // The wing behind: its width and how much wider; how far back it reaches at the least, and how much further; how far
    // a lower one may have to reach to show above the main roof before it is made as high as the main block; how often
    // it is lower. And, as for each of the four kinds of addition (a wing behind, an annex, a porch, a turret): how
    // often a house that takes additions would take this kind before the others (1: as the seed orders them; less: that
    // often, and after the others the rest of the time; 0: never).
    struct Behind {
        double width = 1.75, wider = 1, back = 1.5, more = 1.5, far = 5;
        double lower = 0.6, often = 1;
        bool operator==(const Behind&) const = default;
    } behind;
    // An annex against a side: its width and how much wider; its least depth; how far it may stand back from the front;
    // how often it is a lean-to where one fits; how often a house would take one first.
    struct Annex {
        double width = 1.25, wider = 0.5, depth = 2.5, back = 0.5;
        double lean = 0.75, often = 1;
        bool operator==(const Annex&) const = default;
    } annex;
    // A porch: its width, how far it stands out; how often a house would take one first.
    struct Porch {
        double width = 1.25, out = 1.5;
        double often = 1;
        bool operator==(const Porch&) const = default;
    } porch;
    // A tower at a front corner (the plan `tower`): the pitch of its cone or pyramid; its radius and how much wider;
    // how far its walls rise above the main block's, and how much further; how often it is round. The slits of towers
    // and turrets: their size, and how far above the ground the lower one starts.
    struct Tower {
        double pitch = 1.75;
        double radius = 0.75, wider = 0.25, rise = 1.25, more = 0.5;
        double round = 0.6;
        double slit_w = 0.25, slit_h = 0.8125, slit_sill = 0.75;
        bool operator==(const Tower&) const = default;
    } tower;
    // A turret (an addition): its radius and how much wider, its rise and how much further; how often a house would
    // take one first.
    struct Turret {
        double radius = 0.5, wider = 0.125, rise = 0.75, more = 0.5;
        double often = 1;
        bool operator==(const Turret&) const = default;
    } turret;
    // A chimney: its width and depth, how far it rises above the ridge; the most chimneys a house has (a whole number);
    // how often a large house has a second (and then a third, and so on, where they have room on its ridges); how often
    // smoke rises.
    struct Chimney {
        double w = 0.375, d = 0.5, rise = 0.4375;
        double most = 2;
        double second = 0.7, smoke = 0.65;
        bool operator==(const Chimney&) const = default;
    } chimney;
    // A dormer: the width of its front and how high it stands on the slope; how far apart dormers stand in a row; the
    // most in a row (a whole number); how often a roof that has room for them has them.
    struct Dormer {
        double w = 0.625, h = 0.5, gap = 1.5;
        double most = 5;
        double often = 0.7;
        bool operator==(const Dormer&) const = default;
    } dormer;
    // The dress of fronts, each as a chance: quoins on stone, quoins of stone on brick, a string course between the
    // storeys of stone and brick, a plinth of stone that stands out under timber and boards, sills under the windows,
    // shutters, boxes of flowers.
    struct Dress {
        double quoins = 1, brick_quoins = 0.45, courses = 1, plinths = 1, sills = 1, shutters = 0.6, boxes = 0.5;
        bool operator==(const Dress&) const = default;
    } dress;
    // The materials of the parts, each as a chance: a wing of stone on a house of timber or boards; an annex of boards;
    // an annex under shakes; a tower of stone (else of brick) on such a house; a tower under slate.
    struct Parts {
        double wing_stone = 0.25, annex_boards = 0.45, annex_shakes = 0.4, tower_stone = 0.7, tower_slate = 0.6;
        bool operator==(const Parts&) const = default;
    } parts;
    // What the seed of a house leans toward, as weights (0: never; the weights of a list need not add up to 1).
    struct Weights {
        std::array<double, 2> storeys{0.5, 0.5};            // one, two (where a rectangle is high enough: see the README)
        std::array<double, 5> plan{0.2, 0.3, 0.15, 0.15, 0.2};  // block, ell, tee, you, tower
        std::array<double, 3> shape{0.4, 0.3, 0.3};         // gable, hip, facing
        std::array<double, 4> roof{0.3, 0.25, 0.3, 0.15};   // shakes, slate, pantiles, thatch
        std::array<double, 4> wall{0.25, 0.25, 0.25, 0.25}; // timber, stone, brick, boards
        std::array<double, 4> adds{0.2, 0.4, 0.3, 0.1};     // none, one, two, three
        // the front with the door: its own mirror image about the door, or the door set to one side of it (a house
        // that is its own mirror image, a T or a U, keeps its door in the middle)
        std::array<double, 2> front{1, 0};                  // mirrored, aside
        std::array<double, 3> door{0.34, 0.34, 0.32};       // plain, hood, canopy
        std::array<double, 2> stone_head{0.5, 0.5};         // over the windows of stone: lintel, arch
        std::array<double, 3> brick_head{0.45, 0.35, 0.2};  // ... of brick: soldiers, arch, lintel
        bool operator==(const Weights&) const = default;
    } weight;
    // A hall of a works: the pitches of its main roof, of a tooth of a sawtooth, of an office, a lean-to and an entrance
    // block; the walls of one storey and of a tall one; its bays; its arched windows (their width, their sills up from
    // the ground, their heads down from the top of the wall); its door.
    struct Hall {
        double pitch = 0.5, tooth = 0.8, office = 0.8, lean = 0.45, entrance = 0.75;
        double storey = 3, tall = 4, bay = 1;
        double arch_w = 0.6875, arch_sill = 0.5625, arch_head = 0.5625;
        double door_w = 1.5, door_h = 2.1875;
        bool operator==(const Hall&) const = default;
    } hall;
    // A town wall: how thick its walls are, how high (and a tall one); its merlons (their width and height, and from
    // one to the next); its corner towers (their half width, how far they rise above the walls); the gateway (its
    // width and height) and how far the gatehouse rises above the walls.
    struct Rampart {
        double thick = 2, height = 3, tall = 4;
        double merlon_w = 0.25, merlon_h = 0.3125, step = 0.5;
        double tower = 1.375, rise = 1.25;
        double pitch = 1.75;  // of the roofs of its towers
        double gate_w = 1.5, gate_h = 2.125, above = 1.25;
        bool operator==(const Rampart&) const = default;
    } rampart;
    // A module of a station: its walls, and those of a tall one.
    struct Module {
        double storey = 2, tall = 3;
        bool operator==(const Module&) const = default;
    } mod;

    bool operator==(const ArchitectureRecord&) const = default;
};

// ------------------------------------------------------------ the text ----
//
//   define architecture NAME
//   note TEXT
//   like NAME
//   house pitch 1.4 eaves 0.25
//   house window 0.4 0.55 sill 0.75
//   tower pitch 2.2 rise 1.5 round 0.8
//   weight roof shakes 0.1 slate 0.1 pantiles 0 thatch 0.8
//   end
//
// A name is small letters, digits, `-` and `_`, with single spaces between
// words. `like NAME` starts the record as a copy of another (built in, of
// one's own, or `generated-N`); without it a record starts as the classic.
// `like` comes before every line that says a number. A line of numbers is the
// word of its group (house, upper, main, wing, behind, annex, porch, tower,
// turret, chimney, dormer, dress, parts, hall, rampart, module), then keys
// with their numbers: one number, or two for a size (across, then up). A
// group may have several lines; a key is said once. A `weight LIST` line
// says the whole list: a name it leaves out weighs 0. Every number has a
// range (architecture_keys()), and what cannot be built is refused at the
// `end` of the record (see check_architecture).

// A number of a record: the word of its line and its key; how many numbers
// follow the key (2: a size, across and up); their ranges; what it is.
struct ArchitectureKey {
    const char* line;
    const char* key;
    int count;
    double min, max;    // of the first number
    double min2, max2;  // of the second, if there are two
    const char* what;
};
const std::vector<ArchitectureKey>& architecture_keys();
// The numbers of a key (by its place in architecture_keys()) in a record.
double architecture_value(const ArchitectureRecord& r, std::size_t key, int which = 0);
void set_architecture_value(ArchitectureRecord& r, std::size_t key, int which, double v);
// A list of weights: its name, the names of its weights, what it is.
struct ArchitectureList {
    const char* list;
    std::vector<const char*> names;
    const char* what;
};
const std::vector<ArchitectureList>& architecture_lists();
// The weights of a list (by its place in architecture_lists()) in a record.
const double* architecture_weights(const ArchitectureRecord& r, std::size_t list);
double* architecture_weights(ArchitectureRecord& r, std::size_t list);

// A record as text, in its canonical form: every line, in a set order, with
// the shortest numbers that read back as the same doubles.
std::string write_record(const ArchitectureRecord& r);
// What of a record cannot be built, if anything: a number out of its range, a
// list of weights that are all 0, a door taller than its storey leaves room
// for, a window that does not fit under its storey or between its
// neighbours, a main block whose least depth is above its most ... Empty if
// it is sound. (A record that is read is checked so at its `end`.)
std::string check_architecture(const ArchitectureRecord& r);

// The built-in architectures: the file, as it is in the source, and what it
// holds (the classic first).
const char* builtin_architecture_text();
const std::vector<ArchitectureRecord>& builtin_architectures();
// The sample records of docs/tiles/architecture_sample.txt.
const char* architecture_sample_text();

// A record by name: in `own` (if any), or else of the generator
// (`generated-N`), or else built in; null if there is none.
const ArchitectureRecord* find_architecture_record(std::string_view name, const Records* own = nullptr);

// ---------------------------------------------------------- the registry --

// The number of an architecture for Building::architecture: the built-in
// ones keep theirs (0 the classic, then in their order); another one is
// registered, and numbered on from there in the order they come. The same
// record always gets the same number; registering is safe from any thread.
// -1 (and nothing is registered) if the record takes the name of a built-in
// architecture but is another one.
int register_architecture(const ArchitectureRecord& r);
// The record of a number; a number that none has counts as the classic. The
// reference stays good.
const ArchitectureRecord& architecture_record(int number);
int architecture_count();
// The number of the architecture that a map of seed `seed` means by a name:
// a record of `own`, a built-in one, `generated-N`, or `generated` (that of
// the seed). False, and why, if there is none of that name.
bool architecture_number(std::string_view name, const Records* own, uint64_t seed, int& number, std::string& error);

// ----------------------------------------------------------- in maps ----
//
// A map names the architecture of its buildings (MapSpec::architecture; see
// sheets.hpp), and each building holds the number of its own.

struct MapSpec;
// The number of the architecture that a map names; -1 if there is none of
// that name.
int map_architecture(const MapSpec& spec);
// Gives a map another architecture: a built-in one, `generated-N`,
// `generated` (that of the map's seed), one of the map's own records or one
// of `known` (which the map then carries). Every building that was in the
// map's architecture is then in the new one; one that named another keeps
// it. False, and why, if there is none of that name.
bool set_architecture(MapSpec& spec, std::string_view name, const Records* known, std::string& error);
// Gives a map another seed: as `spec.seed = seed`, and the buildings that
// were in the architecture `generated` of the old seed are in that of the
// new one.
void set_map_seed(MapSpec& spec, uint64_t seed);
// A sample map (see sample_map in sheets.hpp) in an architecture: its
// buildings are in it, and what a scene puts by their doors (the lamps of
// the town, the goods of the works) is placed for the doors they have in it.
// False, and why, if there is no such sample or no such architecture.
bool sample_map_in(std::string_view name, uint64_t seed, std::string_view architecture, const Records* known, MapSpec& spec, std::string& error);

// ------------------------------------------------------- from a seed ----
//
// A seed makes an architecture by leaning: its roofs nearly flat or very
// steep, its storeys low or very tall, its eaves none or far out, its windows
// slits or large panes and close together or wide apart, its houses thin or
// broad, its towers stubs or tall spires, stout or thin, one chimney or
// many, dormers in long rows or none, its doors in the middle of their
// fronts or to one side; and its weights toward one or two plans, roof
// shapes, roofings and walls, so that a town built in it hangs together.
// Every number is drawn from the whole range that a record may use
// (architecture_keys()). Nothing is held back for its looks: a number gives
// way only where what is built would not be sound.
//
//  * A rectangle four tiles high takes a house of one storey with its roof
//    on the screen and its chimney no more than half a tile above it. The
//    pitch, the height of the storey and the rise of the chimney share that
//    room: the seed draws which of them goes first and takes what it wants,
//    and the others what is left; the least depth of a house then follows.
//  * A rectangle three tiles wide takes a house under its eaves, with a
//    front wide enough for its door: the eaves, and the widths of the door
//    and the windows, share that room the same way.
//  * A door fits under its storey, and half of it shows under the eaves;
//    windows and slits fit under their storeys and within their bays;
//    dormers stand clear of each other; a chimney stands within the roof
//    under it.
//  * The halls of a works, the walls of a town and the modules of a station
//    follow the houses (their storeys, their pitches, their bays, the
//    stoutness of their towers) as far as the rectangles that the sample
//    scenes give them have room, and as far as the shadow of a town wall
//    stays in its reach.
//
// It is then tried on what it builds: 200 houses (from 3 x 4 to 12 x 10
// tiles) are settled and planned in it. Each must fit or be refused with a
// reason, at least nine in ten must fit, every rectangle that the sample
// scenes give a house must take one, and every house that fits must be sound
// (inside its rectangle on the screen, its shadow in reach, one door on the
// street with nothing before it, its fronts and its dormers laid out as its
// plan says); the halls and the modules of the sample scenes must fit their
// rectangles, and the sample scenes must build. Nothing else is asked: no
// record is turned down for being odd, plain or busy. What fails is
// repaired, round by round, by calming what takes room (the pitch, the
// storeys, the eaves, the chimney, the depth, the towers) a quarter of the
// way toward the classic numbers and working the record out again; if four
// rounds are not enough it is drawn again from a fork of the seed. All of it
// is deterministic. `generated-N` is the generator's name: a
// record of one's own may not take it (unless it is that very record, as
// `--print` writes it).

struct GeneratedArchitecture {
    ArchitectureRecord record;
    int draws = 1;     // draws made (1: the first one was kept)
    int repairs = 0;   // rounds of repair the draw that was kept needed (0 to 4)
    int fit = 0;       // how many of the houses it was tried on fit
    int tried = 0;
    bool sound = true; // false if no draw passed the trial (then the classic proportions are kept, with the seed's weights)
    std::string why;   // what the trial found wrong with the first draw as it was drawn ("" if it was kept so)
};
// The architecture of a seed, made anew each time.
GeneratedArchitecture generate_architecture(uint64_t seed);
// The record of `generated-N`, made once and kept: the reference stays good.
const ArchitectureRecord& generated_architecture(uint64_t seed);
// ... with how it was made.
const GeneratedArchitecture& generated_architecture_info(uint64_t seed);

// What a trial of an architecture on what it builds found (see above): how
// many of the `tried` settled houses fit, how many of the rectangles that the
// sample scenes give a house took none (4 x 4 to 6 x 6 tiles in the walled
// town, 5 x 5 to 8 x 7 in the town), the first house that is not sound ("" if
// all are), and the first of the other buildings or of the sample scenes that
// cannot be built in it (a hall from 6 x 6 to 9 x 8 tiles, a module from
// 3 x 4 to 7 x 6; the town, the walled town, the works and the station of
// seeds 1 to 3).
struct ArchitectureTrial {
    int tried = 0, fit = 0, refused = 0;
    int barren = 0;        // rectangles of the sample scenes that take no house
    std::string broken;    // the first house that is not sound, and what is wrong with it
    std::string other;     // the first hall, module or sample scene that cannot be built, and why
    bool passes() const { return broken.empty() && other.empty() && barren == 0 && fit * 10 >= tried * 9; }
    // Why it does not pass, in words ("" if it does).
    std::string why() const;
};
ArchitectureTrial try_architecture(const ArchitectureRecord& r, int houses = 200);

}  // namespace spritegen::tiles
