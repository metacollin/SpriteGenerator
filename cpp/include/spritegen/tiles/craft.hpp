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
//   role R           container, light, marker, monument, machinery, vessel,
//                    instrument or cart: where scenes put it
//   ground W H       the tiles it stands on: 1 to 3 across, 1 to 3 back
//   paints A [B]     its paint and its trim: green, blue, red, ochre, white,
//                    black or straw (`of paint`, `of trim` and cloth take them)
//   lean X [Y]       the stack leans: X metres to the east and Y to the
//                    south (toward the viewer) for each metre up
//   takes LINE       a pipe, a conduit or both run on into it (see lines.hpp)
//   made KIND        it is one of the thirteen hand-made kinds of objects.hpp,
//                    opened: in the record's materials, paints and light
//   machine ...      the grammar of a made machine: its volumes, its tops,
//                    its shape, its faces, its lights, pipes and what turns
//   stack at X back Y
//                    a stack of its own, X metres east and Y south of the
//                    middle: the parts after it stand on it
//   group KIND count N spread S fall F turn T rule R
//                    N (1 to 12) of its stacks in a row, a ring, a cluster, a
//                    grid, a spiral, or where the cells of rule R live, S
//                    metres apart, each smaller than the last by up to F (the
//                    members take its stacks in turn)
//   part KIND [FORM] KEY VALUE ... of MATERIAL
//                    the next part of the stack, from the foot up. Kinds:
//                    block, slab, drum, turned, taper, cap, post, legs, cage,
//                    frame, ring, board, banner, wheel, basin, lying, horn,
//                    tusk, bone, shell, crystal, coil, net, sail, awning,
//                    plate, pile, flame, spark, orb, dish, desk. `aside X`
//                    steps it (and what stands on it) X metres to the east,
//                    `toward Y` so far south; `floats G` lets it hover G
//                    metres above what is below it
//   holds KIND ...   a part inside the part before it (seen through glass)
//   fork KIND count N spread S fall F
//                    the parts after it stand N times side by side (a row or
//                    a ring) on the part before it: a stack that branches
//   join KIND at A sag G thick T flags N of MATERIAL
//                    a beam, an arch, a chain, cloth, a rope, a net or a
//                    board from each stack (or member, or branch of a fork)
//                    to the next, at A of the lower one's height
//   arm KIND [SIDE] long L drop D rise R at F along A thick T turns C bend B
//                    an arm from the part before it: straight, a bracket
//                    with a strut, a crook that bends over, a bend (twice),
//                    a curl; to the east, the west, both, the south, the
//                    north or round
//   branch KIND ...  an arm from the arm before it, `at` along it
//   tip KIND size S of MATERIAL
//                    the arm before it ends in a hook, a fork, a ring, a
//                    knob or a claw
//   hangs KIND ... [along A]
//                    a part that hangs from the arm, the beam of a frame or
//                    the join before it, each under the last; `along` starts
//                    another hanging stack at A along it
//   moves KIND speed S amount A
//                    the part before it moves in the loop: it turns, bobs,
//                    swings, flickers, pulses, drips, pours, smokes, steams,
//                    waves, or throws arcs
//   band, studs, frieze, panel, pattern, glow, lugs, mark, liquid, gauge,
//   screen, keys, bank, ladder, rail, plant
//                    dress the part (standing or hanging) before them: a band
//                    round it, a row of studs, a frieze of cells by an
//                    elementary automaton, panels on its front (panel,
//                    louvres, hatch, seam, battens, straps), a pattern of an
//                    automaton (elementary, life-like or cyclic) all over it,
//                    what glows (a slot, a band, a pane, the whole part, a
//                    fire on its top), lugs, handles or rings on its sides, a
//                    mark on its front (an arrow, bars, a glyph); a liquid in
//                    it, a gauge, a screen, keys, a bank of lights, a ladder,
//                    a rail round its top, a plant in it (`plant NAME`, a
//                    plant of flora.hpp)
//
// Materials: boards, staves, wicker, clay, stone, masonry, iron, plates,
// copper, brass, glass, cloth; paint and trim (the thing's two paints); a
// paint by its name; or a colour of the biome by its name (plaster, brick,
// slate, thatch, leaf, bloom, moss, snow, ice, tin, rust, verdigris, soot,
// hull, hazard, sack, sky, steel, bone, water). Lights: lamp, bulb, cyan,
// amber, lime, crimson. Glass shows what it holds.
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
// containers, lights, markers and monuments, its machinery, the vessels and
// instruments of its yards, and its carts or stalls.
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
//   materials, parts, feet, caps, glows, arms, layouts, panels, lugs, tips,
//   forks, joins, motions, liquids, patterns, plants, volumes, tops
//                    what it takes, each with how often it takes it
//   containers, lights, markers, monuments, machinery, vessels,
//   instruments, carts
//                    what its things of each role are (their builds), each
//                    with how often; `made` is the hand-made kind, opened
//   catalogue        how many things of each role a catalogue holds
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
//   limbs            how often an arm carries an arm, a tip, or several
//                    things that hang along it
//   surface          how often its patterns stand out or are cut in, and
//                    cover every face that shows
//   machine          the grammar of its machines: mirrored, how tall, wide
//                    and deep, sides, a plinth, lights, pipes, what turns;
//                    `faces` the automaton of their faces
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
#include "spritegen/tiles/leanings.hpp"
#include "spritegen/tiles/materials.hpp"

namespace spritegen::tiles {

struct Records;

// The tallest a thing may stand, in metres: what a map can place (its picture
// within the widest reach of an object, its shadow within building_reach).
constexpr double kThingTallest = 5.0;

// The roles, in their order: "container", "light", "marker", "monument",
// "machinery", "vessel", "instrument", "cart".
constexpr int kThingRoles = 8;
const char* role_name(int role);
int find_role(std::string_view name);  // -1 if there is none of that name
// The role a hand-made kind of objects.hpp stands in (a crate, a barrel or goods
// are containers, a lamp a light, a sign a marker, an engine and a machine
// machinery, a boiler and a tank vessels, a console, a rack, an antenna and a
// coil instruments), and which thing of that role stands in for it in a
// catalogue (1 on); -1 for a name that is no hand-made kind.
int kind_role(std::string_view kind, int* k = nullptr);
// The thirteen hand-made kinds, in their order.
const std::vector<const char*>& made_kinds();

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
    double lean = 0, lean_y = 0;  // metres to the east, and to the south, for each metre up
    std::string takes;            // "", "pipe", "conduit" or "both": the lines that run on into it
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
    int of;     // 0: has no `of`; 1: a material; 2: the colour of a light; 3: a liquid (water, a colour, a light); 4: a plant's name, the rest of the line
    const char* note;
};
const std::vector<ThingLineInfo>& thing_lines();
const ThingLineInfo* find_thing_line(std::string_view word, std::string_view kind);
// The materials, and the colours of lights, by their names in records.
const std::vector<const char*>& thing_materials();
const std::vector<const char*>& thing_paints();
const std::vector<const char*>& thing_lights();
// The colours of the biome that a part may take as its material (`of leaf`).
const std::vector<const char*>& thing_colours();
// The kinds of part, in their order.
const std::vector<const char*>& part_kinds();
// The words of the lines that dress, the kinds of arm, of tip, of fork, of join, of motion, of group, of pattern.
const std::vector<const char*>& dress_words();
const std::vector<const char*>& arm_kinds();
const std::vector<const char*>& tip_kinds();
const std::vector<const char*>& join_kinds();
const std::vector<const char*>& motion_kinds();
const std::vector<const char*>& layout_kinds();

// ---------------------------------------------------------------- a craft --

// A choice of the craft, with how often it is taken.
using Weights = std::vector<std::pair<std::string, double>>;

struct CraftRecord {
    std::string name, note;
    Weights materials;  // of its parts: materials and colours of the biome
    Weights parts;      // the kinds of part of its bodies
    Weights feet;       // what a thing stands on: none, plinth, steps, legs, trestle, drum, wheels
    Weights caps;       // what closes it above: none, lid, dome, cone, pyramid, finial, vault, crystal, orb, flame
    Weights containers; // what its containers are (see craft_lines())
    Weights lights;     // what its lights are
    Weights markers;    // what its markers are
    Weights monuments;  // what its monuments are
    Weights machinery;  // what its machines are
    Weights vessels;    // what the vessels of its yards are
    Weights instruments;  // what its instruments are
    Weights carts;      // what its carts and stalls are
    Weights glows;      // the colours of its lights
    Weights arms;       // none, straight, bracket, crook, bend, curl
    Weights tips;       // what its arms end in: none, hook, fork, ring, knob, claw
    Weights layouts;    // of its groups: row, ring, cluster, grid, spiral, cells
    Weights forks;      // how its stacks branch: none, row, ring
    Weights joins;      // what joins its stacks: none, beam, arch, chain, cloth, rope, net, board
    Weights motions;    // what of its things moves and how: none, turn, bob, swing, flicker, pulse, drip, pour, smoke, steam, wave, arcs
    Weights liquids;    // what its basins hold: water, or a colour of the biome or a light
    Weights patterns;   // the automata of its patterns: rule (elementary), life, cyclic
    Weights plants;     // the plants it grows in its pots (by their names; generated-N too)
    Weights panels;     // on the fronts of its blocks: none, panel, louvres, hatch, seam, battens, straps
    Weights lugs;       // none, lug, handle, ring
    Weights volumes;    // the bodies of its machines: box, upright, lying
    Weights tops;       // what stands on its machines: none, dome, cone, hopper, housing, stack, dish, wheel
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
    double branch = 0;      // how often an arm carries an arm
    double tipped = 0;      // how often an arm ends in a tip
    double along = 0;       // how often an arm carries several things that hang along it
    double relief = 0;      // how often a pattern, a frieze or a mark stands out or is cut in
    double faces = 0;       // how often the dress of a part covers every face that shows
    double potted = 0;      // how often a vessel holds a plant
    double stacks = 0;      // how often a thing is of several stacks on one base
    double moving = 0;      // how often a thing moves
    // the catalogue: how many things of each role (in the order of the roles)
    int catalogue[kThingRoles] = {3, 2, 2, 1, 3, 2, 4, 1};
    // the grammar of its machines
    double mirror = 1;      // how often a machine is its own mirror image
    double tall = 1, wide = 1, deep = 1;  // their proportions (0.5 to 2, 0.4 to 1, 0.4 to 1)
    double sides = 0.5, plinth = 0.3;     // how often they have a pair of sides, a plinth
    int mlights = 0;        // lights on their faces (0 to 6)
    int pipes = 1;          // pipes between their volumes (0 to 4)
    double turns = 0;       // how often a part of a machine turns
    int face_rule = 90;     // the automaton of the cells of their faces
    bool face_free = false;
    std::string paint = "ochre", trim = "red";
    bool operator==(const CraftRecord&) const = default;
};

// What the lines of a craft may say: a word, what kind of line it is, and
// the names or the range it takes.
struct CraftLineInfo {
    const char* word;
    enum Kind : uint8_t { weights, numbers, range, rule, paints, counts, named } kind;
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
// The reference of what a thing may be: a record for every part (in each of its forms), limb, layout, motion, dress
// and material, alone or on what shows it; its group ("parts", "limbs", "layouts", "motions", "dress",
// "materials") and its name. `tilegen craft --parts` draws them, and the tests draw every one.
struct CraftReference {
    std::string group, name;
    ObjectRecord record;
};
const char* craft_reference_text();
const std::vector<CraftReference>& craft_reference();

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
// How tall it stands, in metres; how tall a part is (a ring, a wheel or an orb as tall as it is wide).
double thing_height(const ObjectRecord& r);
double part_height(const ThingLine& l);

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
// Does it move in the loop (a fire, a light that flickers or pulses, a part that turns, bobs or swings, water that
// drips or pours, smoke, steam, cloth that waves, arcs)?
bool thing_moves(const ObjectRecord& r);

// ----------------------------------------------------------- the catalogue --

// How many things of each role a catalogue has, if its craft does not say.
constexpr int kCatalogue[kThingRoles] = {3, 2, 2, 1, 3, 2, 4, 1};
constexpr int kCatalogueThings = 18;
// The most of one role a craft may ask for.
constexpr int kCatalogueMost = 8;
// How many things of that role the catalogue of a craft holds, and in all.
int catalogue_count(const CraftRecord& craft, int role);
int catalogue_size(const CraftRecord& craft);

// The things a craft makes for a seed: catalogue_count() of each role, in the
// order of the roles, each a record with a name (`CRAFT container 1`) and a
// note. They are drawn from the craft and hold the hard limits. Empty for
// `plain`, whose things are the hand-made kinds.
const std::vector<ObjectRecord>& catalogue(const CraftRecord& craft, uint64_t seed);
// The K-th (from 1) thing of a role in it; null if there is none.
const ObjectRecord* catalogue_thing(const CraftRecord& craft, uint64_t seed, int role, int k);
// What a craft makes of a hand-made kind (see kind_role): the thing of its
// catalogue that stands in for it, or, where the catalogue has none of that
// role, the hand-made kind opened to the craft (a record that says `made`).
// Null for `plain`, whose kinds are as they are.
const ObjectRecord* kind_thing(const CraftRecord& craft, uint64_t seed, std::string_view kind);
// The hand-made kind opened to a craft: its materials, paints and light.
ObjectRecord made_thing(const CraftRecord& craft, std::string_view kind, int w = 0, int h = 0);
// How the catalogue came about: how many of its things were repaired (made
// smaller, or a part set back on its axis) and how many were drawn again,
// and for which limit.
struct CatalogueInfo {
    int repaired = 0, redrawn = 0;
    std::vector<std::string> why;
};
const CatalogueInfo& catalogue_info(const CraftRecord& craft, uint64_t seed);

// The craft of a seed, drawn from the whole space of the model:
// `generated-N` is the craft of seed N. With leanings (see leanings.hpp) its
// draws lean toward them: every option of every choice has a place on the
// axes it belongs to, its weight is multiplied by exp(4 pull (closeness -
// 0.5)), and numbers are pushed toward the leaning by 0.8 pull; nothing is
// ruled out, and at pull 0 the craft is the one without leanings, to the bit.
CraftRecord generate_craft(uint64_t seed, const Leanings& lean = Leanings{});
const CraftRecord& generated_craft(uint64_t seed);
bool plain_craft(const CraftRecord& craft);
// Where a craft stands on each axis of the leanings, measured on its record and
// on its catalogue (0 to 1 each: round, tall, heavy, ornate, order, glow): what
// the tests of the leanings compare.
Leanings craft_leanings(const CraftRecord& craft, uint64_t seed);

// ------------------------------------------------------ in maps and scenes --

// A map (see sheets.hpp) names its craft in a line `craft NAME`, and places
// things in its `object` lines:
//
//   object urn 4 7                 a thing of a record, by its name (a built-in one, one of the map's own records or of
//   object generated-7 light 2 9 3 the files given, or a thing of a generated craft by the name its catalogue gives it)
//   object container 4 7           a thing of that role from the catalogue of the map's craft: which one, the
//   object light 2 9 3             object's seed chooses, or the number says (containers 1 to 3, lights and markers
//   object monument 12 9 seed 5    1 and 2, monument 1; as many as the craft's catalogue holds)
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
