#pragma once
// Tile generator: things as records, and crafts.
//
// A thing (an object of a map that is not one of the hand-made kinds of
// objects.hpp) is a record in text: a stack of volumes with a dress. The code
// keeps a kit of volumes and dresses that are drawn well at every tile size;
// the record says which of them, in what order and in what proportions.
// Sizes are in metres (a tile is a metre across and two back), so a record
// means the same on tiles of 16, 24 and 32 pixels; a thing is built of solids
// in the view of what stands and drawn anew for each tile size.
//
//     define object urn
//     note a turned jar of clay on a low foot
//     role container
//     ground 1 1
//     paints black white
//     part drum wide 0.3 tall 0.06 of clay
//     part turned wide 0.66 tall 0.64 foot 0.4 belly 0.45 neck 0.45 lip 0.5 hollow 0.7 of clay
//     band at 0.28 tall 0.04 of paint
//     frieze at 0.6 tall 0.12 rule 90 of trim
//     lugs handle at 0.82 size 0.14 of clay
//     end
//
// The lines of a thing (thing_lines() lists every word, kind, form and key
// with its range):
//
//   note WORDS       what it is, in words
//   like NAME        starts from another thing (its first line): the lines
//                    after it change that thing and add to its stack
//   role R           container, light, marker or monument: where scenes put it
//   ground W H       the tiles it stands on: 1 1 or 2 1
//   paints A [B]     its paint and its trim: green, blue, red, ochre, white,
//                    black or straw (`of paint`, `of trim` and cloth take them)
//   lean X           the stack leans: X metres to the east for each metre up
//   group KIND count N spread S fall F
//                    N (1 to 7) of the stack in a row, a ring or a cluster,
//                    S metres apart, each smaller than the last by up to F
//   part KIND [FORM] KEY VALUE ... of MATERIAL
//                    the next part of the stack, from the foot up. Kinds:
//                    block, slab, drum, turned, taper, cap, post, legs, cage,
//                    frame, ring, board, banner. `aside X` steps it (and what
//                    stands on it) X metres to the east; `floats G` lets it
//                    hover G metres above what is below it
//   arm KIND [SIDE] long L drop D rise R at F along A thick T of MATERIAL
//                    an arm from the part before it: straight, a bracket with
//                    a strut, or a crook that bends over; to the east, the
//                    west or both
//   hangs KIND ...   a part that hangs from the arm (or from the beam of a
//                    frame) before it, each under the last
//   band, studs, frieze, panel, pattern, glow, lugs, mark
//                    dress the part (standing or hanging) before them: a band
//                    round it, a row of studs, a frieze of cells by an
//                    elementary automaton, panels on its front (panel,
//                    louvres, hatch, seam), a pattern of an automaton all
//                    over it, what glows (a slot, a band, a pane, the whole
//                    part, a fire on its top), lugs, handles or rings on its
//                    sides, a mark on its front (an arrow, bars, a glyph)
//
// Materials: boards, staves, wicker, clay, stone, masonry, iron, plates,
// copper, brass, glass, cloth; paint and trim (the thing's two paints); or a
// paint by its name. Lights: lamp, bulb, cyan, amber, lime, crimson.
//
// Nothing is refused for taste: any part may stand on any other, of any
// material, as wide and as tall as its keys allow. A record is refused for a
// word that does not exist, a value out of its range, a thing taller than the
// highest a map can place (kThingTallest), and for the hard limits of
// thing_faults(), which are measured on what is drawn. (The rule of
// objects.hpp that nothing looks back like a face is a rule of the hand-made
// kinds: it does not bind a thing of a record.)
//
// A craft is a second record: the way one world makes its things. A craft
// and a seed write the records of a catalogue (catalogue()): that world's
// containers, lights, markers and monuments.
//
//     define craft turned clay
//     note squat pots of clay with bands and friezes of paint; fires in bowls
//     materials clay 5 stone 1.5
//     parts drum 2 turned 6 taper 1
//     containers jar 4 pile 1 tub 2
//     lights fire 3 slot 1
//     curve foot 0.45 belly 0.45 neck 0.5 lip 0.4 waist 0 shoulder 0.5
//     slender 0.25
//     frieze 90 on container marker
//     ...
//     end
//
// Its lines are listed in craft_lines(); every one may be left out:
//
//   materials, parts, feet, caps, glows, arms, layouts, panels, lugs
//                    what it takes, each with how often it takes it
//   containers, lights, markers, monuments
//                    what its things of each role are (their builds), each
//                    with how often
//   curve            the curve of what it turns (the keys of a turned part)
//   slender, size    0 squat and broad to 1 thin as a needle; 0 small to 1 as
//                    large as a map can place
//   stack, bands, groups, lamps
//                    from so many to so many: the parts of a stack, the bands
//                    of a thing, how many of a stack stand together, the
//                    lights of a light
//   studs, hollow, pattern, lit
//                    how often a part has studs, a round part is open above,
//                    a part has a pattern all over, a thing that is no light
//                    glows as well
//   frieze           the automaton of its friezes, glyphs and patterns,
//                    `free` if not mirrored, and the roles that have a frieze
//   off              how far its stacks lean, how often a part steps aside,
//                    how often one floats
//   paints           its paint and its trim
//
// Records are read and written with those of archetypes.hpp (read_records,
// write_records, RecordReader, merge_records): Records carries them.

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "spritegen/image.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

struct Records;

// The tallest a thing may stand, in metres: what a map can place (its picture
// within the widest reach of an object, its shadow within building_reach).
constexpr double kThingTallest = 5.0;

// The roles, in their order: "container", "light", "marker", "monument".
constexpr int kThingRoles = 4;
const char* role_name(int role);
int find_role(std::string_view name);  // -1 if there is none of that name

// ---------------------------------------------------------------- a thing --

// One line of a thing that builds or dresses: `part drum wide 0.4 of clay`.
struct ThingLine {
    std::string word;  // part, hangs, arm, group, band, studs, frieze, panel, pattern, glow, lugs, mark
    std::string kind;  // which part, arm, group, panel, glow, lugs or mark ("" for a word that has no kinds)
    std::string form;  // the kind's form, if it has forms and the line names one
    // its keys with their values, in the order of the kind's keys; a key at its default is left out
    std::vector<std::pair<std::string, double>> numbers;
    bool free = false;  // an automaton's start is not its own mirror image
    std::string of;     // its material, or the colour of its light
    bool operator==(const ThingLine&) const = default;
    // The value of a key: the line's, or the key's default.
    double number(std::string_view key) const;
    bool has(std::string_view key) const;
    void set(std::string_view key, double value);  // (kept in the order of the keys; at its default: left out)
};

struct ObjectRecord {
    std::string name, note;
    std::string role = "monument";
    int w = 1, h = 1;  // its ground, in tiles
    std::string paint = "ochre", trim = "red";
    double lean = 0;
    std::vector<ThingLine> lines;
    bool operator==(const ObjectRecord&) const = default;
};

// What the lines of a thing may say.
struct ThingKey {
    const char* key;
    double lo, hi, def;
    bool whole;  // a whole number
};
struct ThingLineInfo {
    const char* word;
    const char* kind;                // "" for a word without kinds
    std::vector<const char*> forms;  // the first is what it is if the line names none
    std::vector<ThingKey> keys;
    bool free;  // may say `free`
    int of;     // 0: has no `of`; 1: a material; 2: the colour of a light
    const char* note;
};
const std::vector<ThingLineInfo>& thing_lines();
const ThingLineInfo* find_thing_line(std::string_view word, std::string_view kind);
// The materials, and the colours of lights, by their names in records.
const std::vector<const char*>& thing_materials();
const std::vector<const char*>& thing_paints();
const std::vector<const char*>& thing_lights();
// The kinds of part, in their order.
const std::vector<const char*>& part_kinds();

// ---------------------------------------------------------------- a craft --

// A choice of the craft, with how often it is taken.
using Weights = std::vector<std::pair<std::string, double>>;

struct CraftRecord {
    std::string name, note;
    Weights materials;  // of its parts
    Weights parts;      // the kinds of part of its bodies
    Weights feet;       // what a thing stands on: none, plinth, steps, legs, trestle, drum
    Weights caps;       // what closes it above: none, lid, dome, cone, pyramid, finial, vault
    Weights containers; // what its containers are: jar, stand, pile, hung, tub
    Weights lights;     // what its lights are: fire, cage, slot, band, glass, pane
    Weights markers;    // what its markers are: board, banner, glyph, frieze, bare
    Weights monuments;  // what its monuments are: spire, forms, ring, hover, henge, head, gate
    Weights glows;      // the colours of its lights
    Weights arms;       // none, straight, bracket, crook
    Weights layouts;    // of its groups: row, ring, cluster
    Weights panels;     // on the fronts of its blocks: none, panel, louvres, hatch, seam
    Weights lugs;       // none, lug, handle, ring
    // the curve of what it turns: the foot, the neck (parts of the widest), where the belly is, the lip, the waist, the shoulder
    double foot = 0.5, belly = 0.45, neck = 0.6, lip = 0.1, waist = 0, shoulder = 0.5;
    double slender = 0.4;  // 0 squat and broad, 1 thin as a needle
    double size = 0.5;     // 0 small, 1 as large as a map can place
    int stack_lo = 2, stack_hi = 4;    // the parts of a stack
    int bands_lo = 0, bands_hi = 2;    // the bands of a thing
    int groups_lo = 1, groups_hi = 1;  // how many of a stack stand together
    int lamps_lo = 1, lamps_hi = 1;    // the lights of a light
    double studs = 0.2;     // how often a part has a row of studs
    double hollow = 0.3;    // how often a round part is open above
    double pattern = 0.2;   // how often a part has a pattern all over
    double lit = 0;         // how often a thing that is no light glows as well
    int rule = 90;          // the automaton of its friezes, glyphs and patterns
    bool free = false;      // ... from a start that is not its own mirror image
    std::vector<std::string> frieze_on;  // the roles whose things have a frieze
    double lean = 0;        // how far its stacks may lean (metres to the metre)
    double aside = 0;       // how often a part steps aside
    double floats = 0;      // how often a part floats
    std::string paint = "ochre", trim = "red";
    bool operator==(const CraftRecord&) const = default;
};

// What the lines of a craft may say: a word, what kind of line it is, and
// the names or the range it takes.
struct CraftLineInfo {
    const char* word;
    enum Kind : uint8_t { weights, numbers, range, rule, paints } kind;
    std::vector<const char*> names;  // weights: what may be weighed; numbers: its keys
    double lo, hi;                   // numbers and ranges: what a value may be
    const char* note;
};
const std::vector<CraftLineInfo>& craft_lines();

// ------------------------------------------------------------------- text --

// A record as text, in its canonical form (see write_record in archetypes.hpp).
std::string write_record(const ObjectRecord& r);
std::string write_record(const CraftRecord& r);

// The built-in things and crafts: the file, as it is in the source, and what
// it holds. `plain` is the craft of the hand-made crates, barrels, lamps and
// signs: it has no catalogue.
const char* craft_builtin_text();
const Records& craft_builtin_records();
// The sample records of docs/tiles/craft_sample.txt.
const char* craft_sample_text();

// A record by name, in `own` (if any) or else among the built-in ones, or one
// of the generator (a craft `generated-N`; a thing `generated-N ROLE K`, the
// K-th of that role in the catalogue of that craft for the seed N); null if
// there is none.
const ObjectRecord* find_object_record(std::string_view name, const Records* own = nullptr);
const CraftRecord* find_craft_record(std::string_view name, const Records* own = nullptr);

// Reads the lines of things and crafts for a RecordReader (see
// archetypes.cpp): a record that is open takes every line up to its `end`.
class CraftReader {
public:
    // `define object NAME` or `define craft NAME` on line `number`. False, and why, if it is wrong.
    bool start(int number, const std::vector<std::string_view>& words, std::string& error);
    // A line of the record that is open; its `end` adds it to `out`.
    bool line(int number, std::string_view text, Records& out, const Records* known, bool builtin, std::string& error);
    bool open() const { return kind_ != 0; }
    // "the object 'urn' (line 12)"
    std::string open_record() const;
    // What to say of a record that has no end.
    std::string unfinished() const;

private:
    bool thing_line(int number, const std::vector<std::string_view>& w, const Records& out, const Records* known, bool builtin, std::string& error);
    bool craft_line(int number, const std::vector<std::string_view>& w, const Records& out, const Records* known, bool builtin, std::string& error);
    bool end(Records& out, const Records* known, bool builtin, std::string& error);
    int kind_ = 0;  // 0 none, 1 an object, 2 a craft
    int start_ = 0, own_ = 0;
    std::vector<std::string> said_;
    ObjectRecord thing_;
    CraftRecord craft_;
};

// ------------------------------------------------------------ the registry --

// A thing becomes a kind of object when it is registered: the same record
// (by its text) has the same number. A Building whose `thing` is that number
// is drawn as the record says, by everything that draws objects.
int register_thing(const ObjectRecord& r);
const ObjectRecord& thing_record(int number);
// The object that places a thing: its kind the thing's name, its size the
// thing's ground.
Building thing_object(const ObjectRecord& r, int x = 0, int y = 0);
// How far beyond its ground a thing draws on tiles of `tile` pixels: its
// reach follows from its height (as object_reach for a hand-made kind).
int thing_reach(const ObjectRecord& r, int tile = kBuildingTile);
// How tall it stands, in metres.
double thing_height(const ObjectRecord& r);

// A thing alone, as draw_object draws an object.
Image draw_thing(const ObjectRecord& r, const Tint& tint, uint64_t seed, int weather = 0, int frame = 0, int tile = kBuildingTile);

// ---------------------------------------------------------- the hard limits --

// What keeps a thing from being drawn and placed, measured on what is drawn
// for tiles of 16, 24 and 32 pixels; empty if nothing does. The limits: it
// draws something; it stands on its ground; it stays within the reach a map
// allows, and its shadow within building_reach; a part that neither floats
// nor hangs touches what carries it. (Nothing is too thin: what is thinner
// than a pixel is drawn a pixel wide.) Each fault says what, and at which
// tile size.
struct ThingFault {
    enum What : uint8_t { empty, ground, reach, shadow, touch } what;
    int tile;
    std::string why;
    int part = -1;  // ground and touch: the line of the part that is at fault
};
std::vector<ThingFault> thing_faults(const ObjectRecord& r);
// How a thing is built, in a word for each part: "legs drum turned cap+arm crook". Two things of one build differ in
// their sizes and their dress only.
std::string thing_build(const ObjectRecord& r);
// How many lights it has (the lines that glow, in every stack of its group).
int thing_lights(const ObjectRecord& r);

// ----------------------------------------------------------- the catalogue --

// How many things of each role a catalogue has.
constexpr int kCatalogue[kThingRoles] = {3, 2, 2, 1};
constexpr int kCatalogueThings = 8;

// The things a craft makes for a seed: kCatalogue[role] of each role, in the
// order of the roles, each a record with a name (`CRAFT container 1`) and a
// note. They are drawn from the craft and hold the hard limits. Empty for
// `plain`, whose things are the hand-made kinds.
const std::vector<ObjectRecord>& catalogue(const CraftRecord& craft, uint64_t seed);
// The K-th (from 1) thing of a role in it; null if there is none.
const ObjectRecord* catalogue_thing(const CraftRecord& craft, uint64_t seed, int role, int k);
// How the catalogue came about: how many of its things were repaired (made
// smaller, or a part set back on its axis) and how many were drawn again,
// and for which limit.
struct CatalogueInfo {
    int repaired = 0, redrawn = 0;
    std::vector<std::string> why;
};
const CatalogueInfo& catalogue_info(const CraftRecord& craft, uint64_t seed);

// The craft of a seed, drawn from the whole space of the model:
// `generated-N` is the craft of seed N.
CraftRecord generate_craft(uint64_t seed);
const CraftRecord& generated_craft(uint64_t seed);
bool plain_craft(const CraftRecord& craft);

// ------------------------------------------------------ in maps and scenes --

// A map (see sheets.hpp) names its craft in a line `craft NAME`, and places
// things in its `object` lines:
//
//   object urn 4 7                 a thing of a record, by its name (a built-in one, one of the map's own records or of
//   object generated-7 light 2 9 3 the files given, or a thing of a generated craft by the name its catalogue gives it)
//   object container 4 7           a thing of that role from the catalogue of the map's craft: which one, the
//   object light 2 9 3             object's seed chooses, or the number says (containers 1 to 3, lights and markers
//   object monument 12 9 seed 5    1 and 2, monument 1)
//
// The place is the last two numbers; `seed N` may follow it. A thing stands on the ground its record says. The
// catalogue is that of the map's seed (of seed N for `craft generated-N`). With `craft plain` a container is a crate
// or a barrel, a light a lamp and a marker a sign, and there is no monument.
struct MapSpec;
// The words after `object` of a line that names no hand-made kind: false if they do not end in a place (it is no
// such line); true if they do, with `error` set if its seed is wrong.
bool read_thing_object(std::string_view text, Building& b, std::string& error);
std::string write_thing_object(const Building& b);
// The craft of a map, and the seed of its catalogue; null if it names none, or one that there is not.
const CraftRecord* map_craft(const MapSpec& spec, uint64_t* seed = nullptr);
bool check_map_craft(const MapSpec& spec, std::string& error);
// The object that is drawn for an object of a map: itself if it is of a hand-made kind; the thing of the record that
// its kind names, or of the craft's catalogue, registered. False, and why, if there is none.
bool map_object(const MapSpec& spec, const Building& said, Building& placed, std::string& why);
// All of a map's objects so (what cannot be placed is left out; check_map refuses such a map).
std::vector<Building> map_objects(const MapSpec& spec);
// The records, among `known`, that a map's objects and its craft name and that it does not hold yet: added to `more`.
void carry_things(const MapSpec& spec, const Records& known, Records& more);
// A map in a craft. A map of one's own (`scene` empty) is given the craft. A sample map (`scene` its name) is also
// set with the craft's things: its containers stand where crates, barrels and goods stood, its lights where lamps
// stood, its markers where signs stood; the town has containers on its quay between the lights and a monument on the
// court of its square; the village a monument on its square with a light at two corners, containers by its huts and
// a marker by the road. Nothing stands on a road, a line or before a door. With no craft, or `plain`, the map is
// left as it is. False, and why, if there is no such craft.
bool use_craft(MapSpec& spec, std::string_view scene, const std::string& craft, const Records* known, std::string& error);

}  // namespace spritegen::tiles
