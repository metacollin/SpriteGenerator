// Tile generator: things as records, and crafts (see craft.hpp): what their
// lines may say, the reader and the writer of both records, and the records
// by their names. How a thing is drawn is in objects_things.cpp; how a craft
// writes its catalogue, in craft_generated.cpp.
#include "spritegen/tiles/craft.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>

#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/flora.hpp"
#include "spritegen/tiles/objects.hpp"

namespace spritegen::tiles {

namespace {

const char* const kRoles[kThingRoles] = {"container", "light", "marker", "monument", "machinery", "vessel", "instrument", "cart"};

// ------------------------------------------------------------ the tables --

// The keys that every standing part has besides its own.
const ThingKey kAside{"aside", -2, 2, 0, false}, kToward{"toward", -3, 3, 0, false}, kFloats{"floats", 0, 3, 0, false};

struct PartInfo {
    const char* kind;
    std::vector<const char*> forms;
    std::vector<ThingKey> keys;
    const char* note;
    int of = 1;
};

std::vector<PartInfo> make_parts() {
    const ThingKey wide{"wide", 0.02, 3, 0.4, false}, deep{"deep", 0, 6, 0, false}, tall{"tall", 0.02, 5, 0.4, false};
    const ThingKey hollow{"hollow", 0, 0.95, 0, false};
    const auto key = [](const char* k, double lo, double hi, double def, bool whole = false) { return ThingKey{k, lo, hi, def, whole}; };
    return {
        {"block", {}, {wide, deep, tall}, "a box; deep 0: as deep as it is wide"},
        {"slab", {"square", "round"}, {key("wide", 0.02, 3, 0.5), deep, key("tall", 0.02, 1, 0.06)}, "a thin wide box or disc: a lid, a brim, a step"},
        {"drum", {}, {wide, tall, hollow}, "an upright cylinder; hollow: open above, the part of its width that is its mouth"},
        {"turned",
         {},
         {key("wide", 0.02, 3, 0.5), key("tall", 0.02, 5, 0.6), key("foot", 0.05, 1, 0.5), key("belly", 0, 1, 0.45), key("neck", 0.05, 1, 0.6), key("lip", 0, 1, 0.1),
          key("waist", 0, 0.95, 0), key("shoulder", 0, 1, 0.5), hollow},
         "a solid of revolution: its foot and its neck (parts of its widest), how high its belly is, how far its lip flares out again, a waist, how sloping its shoulder is"},
        {"taper", {"cone", "pyramid"}, {key("wide", 0.02, 3, 0.5), deep, key("top", 0, 3, 0.2), key("tall", 0.02, 5, 0.6), hollow}, "the frustum of a cone or a pyramid: `top` is its width above (wider than below: a hopper)"},
        {"cap", {"dome", "cone", "pyramid", "finial", "vault"}, {wide, deep, key("tall", 0.02, 3, 0.2), key("beads", 1, 5, 2, true)}, "what closes a stack: a dome, a cone, a pyramid, a finial of turned beads, or a vault (the lid of a chest)"},
        {"post", {"round", "square"}, {key("wide", 0.02, 0.6, 0.08), key("tall", 0.02, 5, 2)}, "a thin rod or square post"},
        {"legs",
         {"splay", "trestle"},
         {key("count", 2, 6, 3, true), key("wide", 0.05, 3, 0.5), key("top", 0, 3, 0.2), key("tall", 0.02, 5, 0.5), key("thick", 0.02, 0.3, 0.05)},
         "rods that lean from `wide` apart at their feet to `top` apart above; or a trestle"},
        {"cage", {"round", "square"}, {key("wide", 0.04, 3, 0.3), key("tall", 0.04, 3, 0.35), key("bars", 0, 12, 6, true), key("thick", 0.02, 0.2, 0.03)}, "thin rods round a middle that is empty, or glows (glow pane)"},
        {"frame", {"beam", "arch"}, {key("wide", 0.1, 3, 0.8), key("tall", 0.1, 5, 1.6), key("thick", 0.02, 0.4, 0.08)}, "two posts and a beam or an arch across; what `hangs` after it hangs from its middle"},
        {"ring", {}, {key("wide", 0.1, 3, 0.8), key("thick", 0.02, 0.5, 0.12), key("deep", 0.02, 1, 0.12)}, "a ring that stands upright and faces the south"},
        {"board", {}, {key("wide", 0.04, 3, 0.6), key("tall", 0.04, 2, 0.4), key("deep", 0.02, 0.5, 0.04)}, "a flat panel that faces the south (see `mark`)"},
        {"banner", {"straight", "points", "waves"}, {key("wide", 0.04, 3, 0.4), key("tall", 0.04, 3, 0.8)}, "cloth that hangs; its lower edge straight, cut in points or in waves; with folds"},
        {"wheel",
         {"spoked", "solid", "vanes"},
         {key("wide", 0.1, 3, 0.8), key("thick", 0.02, 0.5, 0.08), key("deep", 0.02, 1, 0.1), key("spokes", 2, 12, 6, true), key("flat", 0, 1, 0, true), key("hub", 0, 0.5, 0.12)},
         "a wheel that stands facing the south (a cart's, a mill's), or lies (`flat 1`): spoked, solid, or of vanes; `moves turn` turns it"},
        {"basin", {"round", "square"}, {key("wide", 0.1, 3, 0.9), deep, key("tall", 0.04, 2, 0.3), key("rim", 0.02, 0.4, 0.06)}, "a wide open vessel with a rim: what `liquid` fills"},
        {"lying", {"drum", "barrel", "capsule"}, {key("wide", 0.1, 3, 1), key("tall", 0.04, 3, 0.5)}, "a drum that lies east and west, `tall` across: a boiler's, an engine's cylinder, a log"},
        {"horn", {"curve", "spiral"}, {key("wide", 0.02, 1.5, 0.2), key("tall", 0.1, 5, 0.8), key("bend", 0, 1, 0.3), key("way", -1, 1, 1)}, "a horn that tapers from its foot to a point as it curves (to the east, way 1, or the west) or coils"},
        {"tusk", {}, {key("wide", 0.02, 1, 0.12), key("tall", 0.1, 5, 0.9), key("bend", 0, 0.6, 0.2), key("way", -1, 1, 1)}, "a tusk: a slender bent cone"},
        {"bone", {"standing", "lying"}, {key("wide", 0.04, 1, 0.14), key("tall", 0.1, 4, 0.7)}, "a bone: a shaft with knobbed ends, standing or lying east and west"},
        {"shell", {"spiral", "fan", "cone"}, {key("wide", 0.1, 3, 0.5), key("tall", 0.1, 3, 0.4), key("turns", 1, 5, 2.5), key("ribs", 3, 16, 9, true)}, "a shell: a spiral that grows as it turns, a ribbed fan, a cone"},
        {"crystal", {"prism", "cluster", "shard"}, {key("wide", 0.04, 2, 0.3), key("tall", 0.1, 5, 0.8), key("facets", 3, 8, 6, true), key("lean", -0.5, 0.5, 0), key("count", 1, 7, 3, true)}, "a crystal of flat facets that comes to a point: one, a cluster, a shard; `glow whole` lights it"},
        {"coil", {"helix", "spiral"}, {key("wide", 0.04, 3, 0.4), key("tall", 0.04, 5, 0.6), key("turns", 1, 16, 6), key("thick", 0.01, 0.2, 0.03)}, "a coil of wire round an upright axis, or a flat spiral that faces the south"},
        {"net", {"grid", "web"}, {key("wide", 0.1, 3, 0.8), key("tall", 0.1, 5, 0.8), key("cell", 0.04, 0.5, 0.12), key("thick", 0.01, 0.1, 0.02)}, "a net of cords in a grid, or a web of threads, facing the south: open between its threads"},
        {"sail", {"square", "triangle"}, {key("wide", 0.1, 3, 0.7), key("tall", 0.1, 4, 1), key("belly", 0, 0.5, 0.15)}, "a sail of cloth that bellies; on a post, from an arm or a beam"},
        {"awning", {"flat", "peaked"}, {key("wide", 0.2, 3, 1), key("deep", 0, 6, 0), key("tall", 0.1, 4, 1.4), key("slope", 0, 1, 0.3)}, "a roof of cloth on four poles, `tall` high: a stall"},
        {"plate", {"round", "oval", "shield", "mask", "square"}, {key("wide", 0.04, 3, 0.5), key("tall", 0.04, 3, 0.5), key("deep", 0.02, 0.3, 0.04)}, "a plate that faces the south: round, oval, a shield, a mask (its eyes and its mouth cut through it) or square"},
        {"pile", {"balls", "bricks", "sacks", "logs", "stones", "crates"}, {key("wide", 0.1, 3, 0.8), deep, key("tall", 0.05, 3, 0.5), key("size", 0.04, 0.8, 0.16), key("lay", 0, 1, 0, true)}, "small things heaped, laid by a sandpile (lay 0) or by growth (lay 1)"},
        {"flame", {}, {key("wide", 0.02, 2, 0.2), key("tall", 0.04, 3, 0.3)}, "a flame that stands: a light; it flickers in the loop", 2},
        {"spark", {}, {key("wide", 0.02, 1, 0.16), key("points", 4, 8, 4, true)}, "a spark, a star of light that twinkles", 2},
        {"orb", {}, {key("wide", 0.04, 3, 0.3)}, "a ball: of stone, of metal, of glass that glows (glow whole)"},
        {"dish", {}, {key("wide", 0.1, 3, 0.8), key("deep", 0.02, 1, 0.15), key("tilt", 0, 1, 0.5)}, "a dish open to the sky, tilted toward the south (0 faces up)"},
        {"desk", {}, {wide, deep, key("tall", 0.04, 2, 0.5), key("back", 0.04, 3, 0.9)}, "a desk whose top slopes up to its back: a console"},
    };
}

std::vector<ThingLineInfo> make_thing_lines() {
    const auto key = [](const char* k, double lo, double hi, double def, bool whole = false) { return ThingKey{k, lo, hi, def, whole}; };
    std::vector<ThingLineInfo> all;
    // ---- the parts: `part` stands on the stack, `holds` stands inside the part before it, `hangs` hangs
    for (const char* word : {"part", "hangs", "holds"})
        for (const PartInfo& p : make_parts()) {
            ThingLineInfo info{word, p.kind, p.forms, p.keys, false, p.of, p.note};
            if (std::string_view(word) == "part") {
                info.keys.push_back(kAside);
                info.keys.push_back(kToward);
                info.keys.push_back(kFloats);
            }
            if (std::string_view(word) == "hangs") info.keys.push_back(ThingKey{"along", 0, 1, -1, false});
            all.push_back(info);
        }
    // ---- stacks, groups, forks, joins
    all.push_back({"stack", "", {}, {key("at", -1.5, 1.5, 0), key("back", -3, 3, 0), key("on", 0, 1, 0, true)}, false, 0,
                   "a stack of its own, so far east and south of the middle of its ground (`on 1`: of the top of the first stack, on which it stands): the parts after it stand on it"});
    for (const char* kind : {"row", "ring", "cluster", "grid", "spiral", "cells"})
        all.push_back({"group",
                       kind,
                       {},
                       {key("count", 1, 12, 3, true), key("spread", 0, 1.5, 0.3), key("fall", 0, 0.9, 0), key("turn", 0, 1, 0), key("rule", 0, 255, 90, true), key("start", 1, 65535, 1, true)},
                       false,
                       0,
                       "so many of its stacks, `spread` apart, each smaller than the first by up to `fall`; a spiral turns `turn`; cells stand where an automaton's cells live"});
    for (const char* kind : {"row", "ring"})
        all.push_back({"fork", kind, {}, {key("count", 2, 5, 2, true), key("spread", 0, 1.5, 0.3), key("fall", 0, 0.9, 0)}, false, 0, "the parts after it stand so many times side by side on the part before it"});
    for (const char* kind : {"beam", "arch", "chain", "cloth", "rope", "net", "board"})
        all.push_back({"join",
                       kind,
                       {},
                       {key("at", 0, 1, 1), key("sag", 0, 1, 0), key("thick", 0.01, 0.4, 0.06), key("flags", 0, 12, 0, true), key("tall", 0.02, 2, 0.3)},
                       false,
                       1,
                       "joins each stack (member of the group, branch of a fork) to the next, at `at` of the lower one's height; what `hangs` after it hangs from each span"});
    // ---- arms, branches, tips
    for (const char* word : {"arm", "branch"})
        for (const char* kind : {"straight", "bracket", "crook", "bend", "curl"})
            all.push_back({word,
                           kind,
                           {"east", "west", "both", "south", "north", "round"},
                           {key("long", 0.05, 2, 0.5), key("drop", 0, 2, 0.2), key("rise", 0, 1.5, 0.3), key("at", 0, 1, 1), key("along", 0, 1, 1), key("thick", 0.02, 0.2, 0.05),
                            key("turns", 0.25, 3, 1), key("bend", -1, 1, 0.5)},
                           false,
                           1,
                           std::string_view(word) == "arm"
                               ? "an arm from the part before it: `long` out from its side, `at` up it; a crook rises `rise` and bends over, a bend bends twice (`bend` up or down), a curl curls `turns` at its end; what hangs from it hangs `drop` below its end (or `along` it)"
                               : "an arm from the arm before it, `at` along it"});
    for (const char* kind : {"hook", "fork", "ring", "knob", "claw"})
        all.push_back({"tip", kind, {}, {key("size", 0.02, 0.6, 0.1)}, false, 1, "what the arm before it ends in"});
    // ---- what moves
    for (const char* kind : {"turn", "bob", "swing", "flicker", "pulse", "drip", "pour", "smoke", "steam", "wave", "arcs"})
        all.push_back({"moves", kind, {}, {key("speed", 1, 4, 1, true), key("amount", 0, 1, 0.1), key("way", -1, 1, 1, true)}, false, 0, "the part before it moves in the loop of eight frames"});
    // ---- the dress of the part before
    const ThingKey at{"at", 0, 1, 0.5, false}, rule{"rule", 0, 255, 90, true}, cell{"cell", 0.02, 0.5, 0.06, false}, start{"start", 1, 65535, 1, true};
    const ThingKey relief{"relief", -1, 1, 0, true}, faces{"faces", 0, 1, 0, true};
    all.push_back({"band", "", {}, {at, key("tall", 0.01, 1, 0.05)}, false, 1, "a band round the part, `at` up it"});
    all.push_back({"studs", "", {}, {at, key("every", 0.03, 1, 0.12)}, false, 1, "a row of studs"});
    all.push_back({"frieze", "", {}, {at, key("tall", 0.02, 2, 0.12), rule, cell, start, relief, faces}, true, 1,
                   "a band of cells, live or not by an elementary automaton from the start `start` (its bits, mirrored unless `free`); relief 1 stands out, -1 is cut in"});
    for (const char* kind : {"panel", "louvres", "hatch", "seam", "battens", "straps"})
        all.push_back({"panel", kind, {}, {key("rule", -1, 255, -1, true), key("cell", 0.05, 1, 0.25), start}, true, 0, "the front cut into cells of that kind; with a rule, only the cells that live by it"});
    all.push_back({"pattern", "", {}, {rule, cell, start, key("born", 0, 511, 0, true), key("survive", 0, 511, 0, true), key("states", 0, 8, 0, true), key("steps", 1, 16, 4, true), relief, faces},
                   true, 1,
                   "cells of an automaton all over the part: elementary by `rule`; life-like if `born` (the counts of neighbours, as bits, that bring a cell to life) and `survive` say so, "
                   "run `steps`; cyclic of `states` states; faces 1: on its top too"});
    for (const char* kind : {"slot", "band", "pane", "whole", "fire"})
        all.push_back({"glow", kind, {}, {at, key("tall", 0, 2, 0), key("wide", 0, 1, 0)}, false, 2, "what glows: a slot or a pane on the front, a band round the part, the whole part, a fire on its top"});
    for (const char* kind : {"lug", "handle", "ring"})
        all.push_back({"lugs", kind, {"both", "east", "west"}, {key("at", 0, 1, 0.7), key("size", 0.03, 0.6, 0.12)}, false, 1, "lugs, handles or rings on its sides"});
    const ThingKey mark_faces{"faces", 0, 2, 0, true};
    all.push_back({"mark", "arrow", {"east", "west"}, {mark_faces, relief}, false, 1, "an arrow on the front (faces 1: on its top; 2: on both)"});
    all.push_back({"mark", "bars", {}, {key("count", 1, 7, 3, true), mark_faces, relief}, false, 1, "bars across the front"});
    all.push_back({"mark", "glyph", {}, {rule, key("cells", 3, 9, 5, true), start, mark_faces, relief}, true, 1, "a glyph on the front: a small grid grown by an automaton"});
    for (const char* kind : {"still", "ripple"})
        all.push_back({"liquid", kind, {}, {key("level", 0, 1, 0.8)}, false, 3, "a liquid in the part, to `level` of its height: water, or a colour of the biome or a light; still, or rippling"});
    all.push_back({"gauge", "", {}, {at, key("size", 0.04, 0.6, 0.16)}, false, 1, "a round gauge on its front, its needle by the seed"});
    for (const char* kind : {"text", "trace", "grid"})
        all.push_back({"screen", kind, {}, {at, key("wide", 0, 1, 0.7), key("tall", 0, 1, 0.4)}, false, 2, "a screen on its front, or its slope: lines, a trace or a grid that rule 30 draws"});
    all.push_back({"keys", "", {}, {key("rows", 1, 4, 2, true), at}, false, 2, "rows of keys on its front or its slope, a few lit"});
    all.push_back({"bank", "", {}, {key("rows", 2, 16, 8, true), rule, at, key("wide", 0, 1, 0.6)}, false, 2, "a bank of small lights in rows, scrolled by an automaton in the loop"});
    all.push_back({"ladder", "", {}, {key("wide", 0.08, 0.8, 0.24)}, false, 1, "a ladder up its front"});
    all.push_back({"rail", "", {}, {key("tall", 0.04, 0.8, 0.2), key("posts", 3, 16, 8, true)}, false, 1, "a railing round its top"});
    all.push_back({"plant", "", {}, {key("individual", 0, 7, 0, true)}, false, 4, "a plant that grows in it: `plant NAME` (see flora.hpp: a built-in species, one of the files, generated-N); `individual` which of its eight"});
    // ---- a hand-made kind, opened; the grammar of a machine
    for (const char* kind : {"crate", "barrel", "lamp", "sign", "goods", "boiler", "tank", "engine", "machine", "console", "rack", "antenna", "coil"}) {
        // (its choices, by their place in the kind's list: 1 the first; 0 as each object's seed chooses; a machine's
        // grammar is its `machine` lines)
        std::vector<ThingKey> choices;
        if (std::string_view(kind) != "machine")
            for (const BuildingChoice& c : object_choices(kind)) choices.push_back(key(c.key, 0, static_cast<double>(c.values.size()), 0, true));
        all.push_back({"made", kind, {}, choices, false, 1,
                       "it is that hand-made kind of objects.hpp, in the record's material (`of`), its paints and the light of a `glow` line; its choices by their number in "
                       "the kind's list (1 the first), the rest as each object's seed chooses"});
    }
    all.push_back({"machine", "volumes", {}, {key("box", 0, 10, 1), key("upright", 0, 10, 1), key("lying", 0, 10, 1)}, false, 0, "how often a made machine's body is a box, an upright drum, a drum that lies"});
    all.push_back({"machine", "tops", {},
                   {key("none", 0, 10, 2), key("dome", 0, 10, 1), key("cone", 0, 10, 1), key("hopper", 0, 10, 1), key("housing", 0, 10, 1), key("stack", 0, 10, 1), key("dish", 0, 10, 0),
                    key("wheel", 0, 10, 0)},
                   false, 0, "how often what stands on it is nothing, a dome, a cone, a hopper, a housing, a stack, a dish, a wheel"});
    all.push_back({"machine", "shape", {}, {key("mirror", 0, 1, 1), key("tall", 0.5, 2, 1), key("wide", 0.4, 1, 0.75), key("deep", 0.4, 1, 0.8), key("sides", 0, 1, 0.5), key("plinth", 0, 1, 0.3)},
                   false, 0, "how often it is its own mirror image; how tall, wide and deep its body is; how often it has a pair of sides, a plinth"});
    all.push_back({"machine", "faces", {}, {key("rule", 0, 255, 90, true), key("cell", 0.125, 0.5, 0.25)}, true, 0, "the automaton of the cells of its faces (from a mirrored start unless `free`), and the size of a cell"});
    all.push_back({"machine", "lights", {}, {key("count", 0, 6, 0, true), key("core", 0, 1, 0)}, false, 2, "lights on its faces, and how often it has a core that glows"});
    all.push_back({"machine", "pipes", {}, {key("count", 0, 4, 1, true)}, false, 0, "pipes between its volumes"});
    all.push_back({"machine", "turns", {}, {key("wheel", 0, 1, 0), key("fan", 0, 1, 0)}, false, 0, "how often a wheel turns on it, a fan in its face"});
    return all;
}

const std::vector<const char*> kMaterials = {"boards", "staves", "wicker", "clay", "stone", "masonry", "iron", "plates", "copper", "brass", "glass", "cloth"};
const std::vector<const char*> kColours = {"plaster", "brick", "slate", "thatch", "leaf", "bloom", "moss", "snow", "ice", "tin", "rust", "verdigris", "soot", "hull", "hazard", "sack", "sky", "steel", "bone", "water"};
const std::vector<const char*> kPaints = {"green", "blue", "red", "ochre", "white", "black", "straw"};
const std::vector<const char*> kLights = {"lamp", "bulb", "cyan", "amber", "lime", "crimson"};
const std::vector<const char*> kPartKinds = {"block", "slab", "drum", "turned", "taper", "cap", "post", "legs", "cage", "frame", "ring", "board", "banner", "wheel", "basin", "lying",
                                             "horn", "tusk", "bone", "shell", "crystal", "coil", "net", "sail", "awning", "plate", "pile", "flame", "spark", "orb", "dish", "desk"};
const std::vector<const char*> kDress = {"band", "studs", "frieze", "panel", "pattern", "glow", "lugs", "mark", "liquid", "gauge", "screen", "keys", "bank", "ladder", "rail", "plant"};
const std::vector<const char*> kArms = {"straight", "bracket", "crook", "bend", "curl"};
const std::vector<const char*> kTips = {"hook", "fork", "ring", "knob", "claw"};
const std::vector<const char*> kJoins = {"beam", "arch", "chain", "cloth", "rope", "net", "board"};
const std::vector<const char*> kMotions = {"turn", "bob", "swing", "flicker", "pulse", "drip", "pour", "smoke", "steam", "wave", "arcs"};
const std::vector<const char*> kLayouts = {"row", "ring", "cluster", "grid", "spiral", "cells"};
const std::vector<const char*> kKinds = {"crate", "barrel", "lamp", "sign", "goods", "boiler", "tank", "engine", "machine", "console", "rack", "antenna", "coil"};

// The materials and colours a craft may weigh.
std::vector<const char*> craft_materials() {
    std::vector<const char*> out = kMaterials;
    for (const char* c : kColours) out.push_back(c);
    out.push_back("paint");
    out.push_back("trim");
    return out;
}

// What a liquid may be: water, a colour of the biome, a paint, the colour of a light.
std::vector<const char*> liquid_names() {
    std::vector<const char*> out = {"water"};
    for (const char* c : kColours)
        if (std::string_view(c) != "water") out.push_back(c);
    for (const char* c : kPaints) out.push_back(c);
    for (const char* c : kLights) out.push_back(c);
    return out;
}

std::vector<const char*> with_none(std::vector<const char*> names) {
    names.insert(names.begin(), "none");
    return names;
}

std::vector<CraftLineInfo> make_craft_lines() {
    using K = CraftLineInfo;
    return {
        {"materials", K::weights, craft_materials(), 0, 100, "what its things are made of, and how often of each: the twelve materials, and the colours of the biome"},
        {"parts", K::weights, kPartKinds, 0, 100, "the kinds of part of its stacks"},
        {"feet", K::weights, {"none", "plinth", "steps", "legs", "trestle", "drum", "wheels"}, 0, 100, "what its things stand on"},
        {"caps", K::weights, {"none", "lid", "dome", "cone", "pyramid", "finial", "vault", "crystal", "orb", "flame"}, 0, 100, "what closes them above"},
        {"containers", K::weights, {"jar", "stand", "pile", "hung", "tub", "crate", "barrel", "goods", "basin", "chest", "amphora", "cauldron", "rack", "pot", "nest", "shelf", "made"}, 0, 100,
         "what its containers are: a jar, a vessel on a stand of legs, vessels piled up, a vessel that hangs, a tub, a crate, a barrel, goods heaped, a basin, a chest, amphorae, a cauldron on "
         "legs, a rack of jars between posts, a pot with a plant, a nest of shells or horns, a shelf on two posts; made: the hand-made crate, barrel or goods in the craft's materials"},
        {"lights", K::weights, {"fire", "cage", "slot", "band", "glass", "pane", "orb", "crystal", "candles", "chandelier", "torch", "string", "lamp", "beacon", "made"}, 0, 100,
         "what its lights are: a fire in a bowl, a lantern, a pillar with slots, bands or panes of light, a form of glass that glows, an orb, a crystal, candles on a stand that forks, "
         "lanterns that hang in a ring, a torch, lights on a line between posts, a lamp on a post, a beacon with a turning light; made: the hand-made lamp"},
        {"markers", K::weights, {"board", "banner", "glyph", "frieze", "bare", "flags", "mask", "wheel", "signpost", "bones", "shrine", "horns", "sign", "made"}, 0, 100,
         "what its markers are: a board with a mark, a banner, a stele, a totem, bare stones, flags on a line between poles, a mask on a post, a wheel on a post, a signpost of many arms, "
         "bones or tusks, a shrine, horns on a post, a sign on two posts; made: the hand-made sign"},
        {"monuments", K::weights, {"spire", "forms", "ring", "hover", "henge", "head", "gate", "urn", "fountain", "kiln", "boulder", "colossus", "arch", "orrery", "tree"}, 0, 100,
         "what its monuments are: a spire on steps, forms on one another, a standing ring, a form that floats, stones that stand together, a great head on a thin post, a gate with what "
         "hangs in it, a great urn, a fountain that pours into its basin, a kiln, a boulder with a door, a colossus of many stacks, an arch between two piers, rings that turn round an "
         "orb, a tree of forks"},
        {"machinery", K::weights, {"grammar", "engine", "mill", "press", "pump", "crane", "loom", "drill", "made"}, 0, 100,
         "what its machines are: the grammar of its machines (see `machine`), an engine with a flywheel that turns, a mill with sails or a wheel, a press, a pump that pours, a crane, a loom, "
         "a drill; made: the hand-made machine, its grammar as the craft says it"},
        {"vessels", K::weights, {"boiler", "tank", "vat", "still", "cistern", "kettle", "made"}, 0, 100,
         "what the vessels of its yards are: a boiler that steams, a tank on legs, a vat, a still, a cistern, a kettle on a fire; made: the hand-made boiler and tank"},
        {"instruments", K::weights, {"console", "rack", "antenna", "coil", "orrery", "dial", "lens", "beacon", "made"}, 0, 100,
         "what its instruments are: a console with screens, a rack with banks of lights, an antenna with a dish, a coil that throws arcs, an orrery, a great dial, a lens on a stand, a beacon; "
         "made: the hand-made console, rack, antenna and coil"},
        {"carts", K::weights, {"cart", "stall", "barrow", "wagon", "sledge", "litter"}, 0, 100, "what its carts are: a cart on two wheels, a stall under an awning, a barrow, a wagon on four wheels, a sledge, a litter on poles"},
        {"glows", K::weights, kLights, 0, 100, "the colours of its lights"},
        {"arms", K::weights, with_none(kArms), 0, 100, "the arms its things hold out"},
        {"tips", K::weights, with_none(kTips), 0, 100, "what its arms end in"},
        {"layouts", K::weights, kLayouts, 0, 100, "how its groups stand"},
        {"forks", K::weights, {"none", "row", "ring"}, 0, 100, "how its stacks branch"},
        {"joins", K::weights, with_none(kJoins), 0, 100, "what joins its stacks to one another"},
        {"motions", K::weights, with_none(kMotions), 0, 100, "what of its things moves, and how"},
        {"liquids", K::weights, liquid_names(), 0, 100, "what its basins hold: water, a colour of the biome, a paint, the colour of a light"},
        {"patterns", K::weights, {"rule", "life", "cyclic"}, 0, 100, "the automata of its patterns: elementary, life-like, cyclic"},
        {"plants", K::named, {}, 0, 100, "the plants in its pots, each with how often: a built-in species (its spaces as _), one of the files, generated-N"},
        {"panels", K::weights, {"none", "panel", "louvres", "hatch", "seam", "battens", "straps"}, 0, 100, "the fronts of its blocks"},
        {"lugs", K::weights, {"none", "lug", "handle", "ring"}, 0, 100, "what its things are held by"},
        {"volumes", K::weights, {"box", "upright", "lying"}, 0, 100, "the bodies of its machines"},
        {"tops", K::weights, {"none", "dome", "cone", "hopper", "housing", "stack", "dish", "wheel"}, 0, 100, "what stands on its machines"},
        {"catalogue", K::counts, {"containers", "lights", "markers", "monuments", "machinery", "vessels", "instruments", "carts"}, 0, kCatalogueMost, "how many things of each role a catalogue holds"},
        {"curve", K::numbers, {"foot", "belly", "neck", "lip", "waist", "shoulder"}, 0, 1, "the curve of what it turns (the keys of a turned part)"},
        {"slender", K::numbers, {}, 0, 1, "0 squat and as broad as its ground, 1 thin as a needle"},
        {"size", K::numbers, {}, 0, 1, "0 small, 1 as large as a map can place (three tiles by three, four high)"},
        {"stack", K::range, {}, 1, 9, "the parts of a stack, from so many to so many"},
        {"bands", K::range, {}, 0, 6, "the bands of a thing"},
        {"groups", K::range, {}, 1, 12, "how many of a stack stand together"},
        {"lamps", K::range, {}, 1, 7, "the lights of a light"},
        {"studs", K::numbers, {}, 0, 1, "how often a part has a row of studs"},
        {"hollow", K::numbers, {}, 0, 1, "how often a round part is open above"},
        {"pattern", K::numbers, {}, 0, 1, "how often a part has a pattern all over it"},
        {"lit", K::numbers, {}, 0, 1, "how often a thing that is no light glows as well: a slot, a band or a pane of the craft's light, the whole of a part, a fire on its top"},
        {"frieze", K::rule, {}, 0, 255, "the automaton of its friezes, glyphs and patterns: `frieze 90 on container marker`, `frieze 30 free on light`"},
        {"off", K::numbers, {"lean", "aside", "floats"}, 0, 1, "how far its stacks lean, how often a part steps aside, how often one floats (either way, on both axes of the ground)"},
        {"limbs", K::numbers, {"branch", "tip", "along"}, 0, 1, "how often an arm carries an arm, ends in a tip, carries several things along it"},
        {"surface", K::numbers, {"relief", "faces"}, 0, 1, "how often a pattern, a frieze or a mark stands out or is cut in; how often dress covers every face"},
        {"habits", K::numbers, {"potted", "stacks", "moving"}, 0, 1, "how often a vessel holds a plant, a thing is of several stacks, a thing moves"},
        {"machine", K::numbers, {"mirror", "tall", "wide", "deep", "sides", "plinth", "lights", "pipes", "turns"}, 0, 6,
         "the grammar of its machines: how often mirrored, how tall (0.5 to 2), wide and deep (0.4 to 1), how often with sides and a plinth, lights on their faces (0 to 6), pipes (0 to "
         "4), how often a part turns"},
        {"faces", K::rule, {}, 0, 255, "the automaton of the faces of its machines: `faces 90`, `faces 30 free`"},
        {"paints", K::paints, kPaints, 0, 0, "its paint and its trim"},
    };
}

// --------------------------------------------------------------- numbers --

bool read_number(std::string_view token, double& out) {
    std::string_view t = token;
    if (!t.empty() && t[0] == '+') t.remove_prefix(1);
    if (t.empty() || t[0] == '+') return false;
    double v = 0;
    const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), v);
    if (ec != std::errc() || end != t.data() + t.size() || !std::isfinite(v)) return false;
    out = v == 0 ? 0.0 : v;
    return true;
}

std::string number_text(double v) {
    char buf[64];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

std::string joined(const std::vector<std::string_view>& words, std::size_t from) {
    std::string s;
    for (std::size_t k = from; k < words.size(); ++k) s += (s.empty() ? "" : " ") + std::string(words[k]);
    return s;
}

std::vector<std::string_view> words_of(std::string_view s) {
    std::vector<std::string_view> out;
    for (std::size_t pos = 0; pos < s.size();) {
        const std::size_t a = s.find_first_not_of(" \t\r", pos);
        if (a == std::string_view::npos) break;
        const std::size_t e = s.find_first_of(" \t\r", a);
        out.push_back(s.substr(a, e == std::string_view::npos ? std::string_view::npos : e - a));
        pos = e == std::string_view::npos ? s.size() : e;
    }
    return out;
}

// A name: small letters, digits, - and _, from a letter on, single spaces between such words.
bool good_name(std::string_view name) {
    if (name.empty() || name.size() > 48 || name[0] < 'a' || name[0] > 'z') return false;
    for (std::size_t k = 0; k < name.size(); ++k) {
        const char c = name[k];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') continue;
        if (c == ' ' && k + 1 < name.size() && name[k + 1] != ' ') continue;
        return false;
    }
    return true;
}

template <class L>
std::string list_of(const L& names) {
    std::string s;
    for (const auto& n : names) s += (s.empty() ? "" : ", ") + std::string(n);
    return s;
}

template <class L>
bool one_of(const L& names, std::string_view name) {
    for (const auto& n : names)
        if (name == n) return true;
    return false;
}

std::string fail(int line, const std::string& why) { return "line " + std::to_string(line) + ": " + why; }

bool is_material(std::string_view m) { return one_of(kMaterials, m) || one_of(kColours, m) || one_of(kPaints, m) || m == "paint" || m == "trim"; }
bool is_liquid(std::string_view m) { return one_of(liquid_names(), m) || m == "paint" || m == "trim"; }

Weights CraftRecord::* weights_of(std::string_view word) {
    static const std::pair<const char*, Weights CraftRecord::*> kAll[] = {
        {"materials", &CraftRecord::materials}, {"parts", &CraftRecord::parts},       {"feet", &CraftRecord::feet},           {"caps", &CraftRecord::caps},
        {"lights", &CraftRecord::lights},       {"glows", &CraftRecord::glows},       {"arms", &CraftRecord::arms},           {"layouts", &CraftRecord::layouts},
        {"containers", &CraftRecord::containers}, {"markers", &CraftRecord::markers}, {"monuments", &CraftRecord::monuments}, {"machinery", &CraftRecord::machinery},
        {"vessels", &CraftRecord::vessels},     {"instruments", &CraftRecord::instruments}, {"carts", &CraftRecord::carts},   {"tips", &CraftRecord::tips},
        {"forks", &CraftRecord::forks},         {"joins", &CraftRecord::joins},       {"motions", &CraftRecord::motions},     {"liquids", &CraftRecord::liquids},
        {"patterns", &CraftRecord::patterns},   {"plants", &CraftRecord::plants},     {"panels", &CraftRecord::panels},       {"volumes", &CraftRecord::volumes},
        {"tops", &CraftRecord::tops},
    };
    for (const auto& [w, member] : kAll)
        if (word == w) return member;
    return &CraftRecord::lugs;
}

double CraftRecord::* number_of(std::string_view word, std::string_view key) {
    if (word == "curve") {
        if (key == "foot") return &CraftRecord::foot;
        if (key == "belly") return &CraftRecord::belly;
        if (key == "neck") return &CraftRecord::neck;
        if (key == "lip") return &CraftRecord::lip;
        if (key == "waist") return &CraftRecord::waist;
        return &CraftRecord::shoulder;
    }
    if (word == "off") return key == "lean" ? &CraftRecord::lean : key == "aside" ? &CraftRecord::aside : &CraftRecord::floats;
    if (word == "limbs") return key == "branch" ? &CraftRecord::branch : key == "tip" ? &CraftRecord::tipped : &CraftRecord::along;
    if (word == "surface") return key == "relief" ? &CraftRecord::relief : &CraftRecord::faces;
    if (word == "habits") return key == "potted" ? &CraftRecord::potted : key == "stacks" ? &CraftRecord::stacks : &CraftRecord::moving;
    if (word == "machine") {
        if (key == "mirror") return &CraftRecord::mirror;
        if (key == "tall") return &CraftRecord::tall;
        if (key == "wide") return &CraftRecord::wide;
        if (key == "deep") return &CraftRecord::deep;
        if (key == "sides") return &CraftRecord::sides;
        if (key == "plinth") return &CraftRecord::plinth;
        return &CraftRecord::turns;  // (lights and pipes are whole numbers: see whole_of)
    }
    if (word == "slender") return &CraftRecord::slender;
    if (word == "size") return &CraftRecord::size;
    if (word == "studs") return &CraftRecord::studs;
    if (word == "hollow") return &CraftRecord::hollow;
    if (word == "lit") return &CraftRecord::lit;
    return &CraftRecord::pattern;
}

// The keys of a line of numbers that are whole numbers of the record, with their ranges.
int CraftRecord::* whole_of(std::string_view word, std::string_view key) {
    if (word == "machine" && key == "lights") return &CraftRecord::mlights;
    if (word == "machine" && key == "pipes") return &CraftRecord::pipes;
    return nullptr;
}

// The range of a key of a line of numbers.
std::pair<double, double> key_range(const CraftLineInfo& info, std::string_view key) {
    if (std::string_view(info.word) == "machine") {
        if (key == "tall") return {0.5, 2};
        if (key == "wide" || key == "deep") return {0.4, 1};
        if (key == "lights") return {0, 6};
        if (key == "pipes") return {0, 4};
        return {0, 1};
    }
    return {info.lo, info.hi};
}

std::pair<int CraftRecord::*, int CraftRecord::*> range_of(std::string_view word) {
    if (word == "stack") return {&CraftRecord::stack_lo, &CraftRecord::stack_hi};
    if (word == "bands") return {&CraftRecord::bands_lo, &CraftRecord::bands_hi};
    if (word == "groups") return {&CraftRecord::groups_lo, &CraftRecord::groups_hi};
    return {&CraftRecord::lamps_lo, &CraftRecord::lamps_hi};
}

}  // namespace

const char* role_name(int role) { return role >= 0 && role < kThingRoles ? kRoles[role] : ""; }

int find_role(std::string_view name) {
    for (int r = 0; r < kThingRoles; ++r)
        if (name == kRoles[r]) return r;
    return -1;
}

const std::vector<ThingLineInfo>& thing_lines() {
    static const std::vector<ThingLineInfo> all = make_thing_lines();
    return all;
}

const ThingLineInfo* find_thing_line(std::string_view word, std::string_view kind) {
    for (const ThingLineInfo& i : thing_lines())
        if (word == i.word && kind == i.kind) return &i;
    return nullptr;
}

const std::vector<const char*>& thing_materials() { return kMaterials; }
const std::vector<const char*>& thing_paints() { return kPaints; }
const std::vector<const char*>& thing_lights() { return kLights; }
const std::vector<const char*>& thing_colours() { return kColours; }
const std::vector<const char*>& part_kinds() { return kPartKinds; }
const std::vector<const char*>& dress_words() { return kDress; }
const std::vector<const char*>& arm_kinds() { return kArms; }
const std::vector<const char*>& tip_kinds() { return kTips; }
const std::vector<const char*>& join_kinds() { return kJoins; }
const std::vector<const char*>& motion_kinds() { return kMotions; }
const std::vector<const char*>& layout_kinds() { return kLayouts; }
const std::vector<const char*>& made_kinds() { return kKinds; }

int kind_role(std::string_view kind, int* k) {
    static const struct {
        const char* kind;
        int role, k;
    } kMap[] = {{"crate", 0, 1},   {"barrel", 0, 2}, {"goods", 0, 3},   {"lamp", 1, 1},    {"sign", 2, 1},    {"machine", 4, 1},  {"engine", 4, 2},
                {"boiler", 5, 1},  {"tank", 5, 2},   {"console", 6, 1}, {"rack", 6, 2},    {"antenna", 6, 3}, {"coil", 6, 4}};
    for (const auto& m : kMap)
        if (kind == m.kind) {
            if (k) *k = m.k;
            return m.role;
        }
    return -1;
}

int catalogue_count(const CraftRecord& craft, int role) {
    if (plain_craft(craft) || role < 0 || role >= kThingRoles) return 0;
    return std::clamp(craft.catalogue[role], 0, kCatalogueMost);
}

int catalogue_size(const CraftRecord& craft) {
    int n = 0;
    for (int role = 0; role < kThingRoles; ++role) n += catalogue_count(craft, role);
    return n;
}

const std::vector<CraftLineInfo>& craft_lines() {
    static const std::vector<CraftLineInfo> all = make_craft_lines();
    return all;
}

double ThingLine::number(std::string_view key) const {
    for (const auto& [k, v] : numbers)
        if (key == k) return v;
    if (const ThingLineInfo* info = find_thing_line(word, kind))
        for (const ThingKey& k : info->keys)
            if (key == k.key) return k.def;
    return 0;
}

bool ThingLine::has(std::string_view key) const {
    for (const auto& kv : numbers)
        if (key == kv.first) return true;
    return false;
}

void ThingLine::set(std::string_view key, double value) {
    const ThingLineInfo* info = find_thing_line(word, kind);
    if (!info) return;
    std::vector<std::pair<std::string, double>> next;
    for (const ThingKey& k : info->keys) {
        double v = k.def;
        bool have = false;
        for (const auto& [mine, mv] : numbers)
            if (mine == k.key) v = mv, have = true;
        if (key == k.key) {
            v = std::clamp(k.whole ? std::round(value) : value, k.lo, k.hi);
            have = true;
        }
        if (have && v != k.def) next.push_back({k.key, v == 0 ? 0.0 : v});
    }
    numbers = std::move(next);
}

// ----------------------------------------------------------------- write --

std::string write_record(const ObjectRecord& r) {
    std::string s = "define object " + r.name + "\n";
    if (!r.note.empty()) s += "note " + r.note + "\n";
    s += "role " + r.role + "\n";
    s += "ground " + std::to_string(r.w) + " " + std::to_string(r.h) + "\n";
    s += "paints " + r.paint + " " + r.trim + "\n";
    if (r.lean != 0 || r.lean_y != 0) s += "lean " + number_text(r.lean) + (r.lean_y != 0 ? " " + number_text(r.lean_y) : "") + "\n";
    if (!r.takes.empty()) s += "takes " + r.takes + "\n";
    for (const ThingLine& l : r.lines) {
        s += l.word;
        if (!l.kind.empty()) s += " " + l.kind;
        if (!l.form.empty()) s += " " + l.form;
        for (const auto& [k, v] : l.numbers) s += " " + k + " " + number_text(v);
        if (l.free) s += " free";
        if (!l.of.empty()) s += (l.word == "plant" ? " " : " of ") + l.of;
        s += "\n";
    }
    return s + "end\n";
}

std::string write_record(const CraftRecord& r) {
    std::string s = "define craft " + r.name + "\n";
    if (!r.note.empty()) s += "note " + r.note + "\n";
    if (r.name == "plain") return s + "end\n";
    for (const CraftLineInfo& info : craft_lines()) {
        const std::string word = info.word;
        switch (info.kind) {
            case CraftLineInfo::weights:
            case CraftLineInfo::named: {
                const Weights& w = r.*weights_of(word);
                if (w.empty()) break;
                s += word;
                for (const auto& [name, weight] : w) {
                    std::string shown = name;
                    std::replace(shown.begin(), shown.end(), ' ', '_');
                    s += " " + shown + " " + number_text(weight);
                }
                s += "\n";
                break;
            }
            case CraftLineInfo::numbers:
                s += word;
                if (info.names.empty()) s += " " + number_text(r.*number_of(word, ""));
                for (const char* key : info.names) {
                    const int CraftRecord::* whole = whole_of(word, key);
                    s += " " + std::string(key) + " " + (whole ? std::to_string(r.*whole) : number_text(r.*number_of(word, key)));
                }
                s += "\n";
                break;
            case CraftLineInfo::range: {
                const auto [lo, hi] = range_of(word);
                s += word + " " + std::to_string(r.*lo) + " " + std::to_string(r.*hi) + "\n";
                break;
            }
            case CraftLineInfo::rule:
                if (word == "faces") {
                    s += word + " " + std::to_string(r.face_rule) + (r.face_free ? " free" : "") + "\n";
                    break;
                }
                s += word + " " + std::to_string(r.rule) + (r.free ? " free" : "");
                if (!r.frieze_on.empty()) {
                    s += " on";
                    for (const std::string& role : r.frieze_on) s += " " + role;
                }
                s += "\n";
                break;
            case CraftLineInfo::counts:
                s += word;
                for (int role = 0; role < kThingRoles; ++role) s += " " + std::string(info.names[static_cast<std::size_t>(role)]) + " " + std::to_string(r.catalogue[role]);
                s += "\n";
                break;
            case CraftLineInfo::paints:
                s += word + " " + r.paint + " " + r.trim + "\n";
                break;
        }
    }
    return s + "end\n";
}

// ---------------------------------------------------------------- lookup --

const ObjectRecord* Records::object(std::string_view name) const {
    for (const ObjectRecord& r : objects)
        if (r.name == name) return &r;
    return nullptr;
}

const CraftRecord* Records::craft(std::string_view name) const {
    for (const CraftRecord& r : crafts)
        if (r.name == name) return &r;
    return nullptr;
}

namespace {

// `generated-N ROLE K`: the thing of the generator of that name; `generated-N KIND` and `generated-N KIND W by H`: a
// hand-made kind opened to the craft of seed N (made_thing), as a scene in that craft places it where no thing of its
// catalogue fits; null if it is not such a name.
const ObjectRecord* generated_thing(std::string_view name) {
    const std::vector<std::string_view> w = words_of(name);
    uint64_t seed = 0;
    if (w.size() < 2 || w[0] == "generated" || !generated_seed(w[0], 0, seed)) return nullptr;
    if (kind_role(w[1]) >= 0 && (w.size() == 2 || (w.size() == 5 && w[3] == "by"))) {
        double gw = 0, gh = 0;
        if (w.size() == 5 && (!read_number(w[2], gw) || !read_number(w[4], gh) || gw != std::floor(gw) || gh != std::floor(gh) || gw < 1 || gw > 3 || gh < 1 || gh > 3))
            return nullptr;
        static std::mutex lock;
        static std::map<std::string, std::unique_ptr<ObjectRecord>, std::less<>> all;
        const std::lock_guard<std::mutex> hold(lock);
        auto& slot = all[std::string(name)];
        if (!slot) slot = std::make_unique<ObjectRecord>(made_thing(generated_craft(seed), w[1], static_cast<int>(gw), static_cast<int>(gh)));
        // (only the name the generator gives it: `generated-4 lamp 01 by 1` is no name of its)
        return slot->name == name ? slot.get() : nullptr;
    }
    if (w.size() != 3) return nullptr;
    const int role = find_role(w[1]);
    double k = 0;
    if (role < 0 || !read_number(w[2], k) || k != std::floor(k) || k < 1 || k > kCatalogueMost) return nullptr;
    return catalogue_thing(generated_craft(seed), seed, role, static_cast<int>(k));
}

}  // namespace

const ObjectRecord* find_object_record(std::string_view name, const Records* own) {
    if (own)
        if (const ObjectRecord* r = own->object(name)) return r;
    if (const ObjectRecord* r = craft_builtin_records().object(name)) return r;
    return generated_thing(name);
}

const CraftRecord* find_craft_record(std::string_view name, const Records* own) {
    if (own)
        if (const CraftRecord* r = own->craft(name)) return r;
    uint64_t seed = 0;
    if (name != "generated" && generated_seed(name, 0, seed)) return &generated_craft(seed);
    return craft_builtin_records().craft(name);
}

bool plain_craft(const CraftRecord& craft) { return craft.name == "plain"; }

double part_height(const ThingLine& l) {
    const std::string& k = l.kind;
    const double wide = l.number("wide"), tall = l.number("tall");
    if (k == "ring" || k == "orb" || k == "spark") return wide;
    if (k == "wheel") return l.number("flat") > 0 ? l.number("deep") : wide;
    if (k == "bone") return l.form == "lying" ? 2 * wide : tall;
    if (k == "lying") return tall;
    if (k == "desk") return std::max(tall, l.number("back"));
    if (k == "dish") return wide * (0.12 + 0.45 * l.number("tilt")) + l.number("deep");
    if (k == "awning") return tall + l.number("slope") * std::max(0.2, l.number("deep") > 0 ? l.number("deep") : wide) * 0.5 + 0.06;
    return tall;
}

namespace {

// The heights of the hand-made kinds at their tallest, in metres.
double made_height(std::string_view kind) {
    static const std::pair<const char*, double> kHigh[] = {{"crate", 2.5}, {"barrel", 0.95}, {"lamp", 2.9}, {"sign", 1.7}, {"goods", 2.6}, {"boiler", 3.5}, {"tank", 4.1},
                                                           {"engine", 2.0}, {"machine", 3.4}, {"console", 2.3}, {"rack", 2.2}, {"antenna", 4.8}, {"coil", 2.6}};
    for (const auto& [k, h] : kHigh)
        if (kind == k) return h;
    return 3.0;
}

}  // namespace

double thing_height(const ObjectRecord& r) {
    double total = 0, rise = 0, tallest = 0;
    for (const ThingLine& l : r.lines) {
        if (l.word == "made") tallest = std::max(tallest, made_height(l.kind));
        if (l.word == "stack") {
            tallest = std::max(tallest, total + rise);
            total = rise = 0;
        } else if (l.word == "part") {
            total += l.number("floats") + part_height(l);
            rise = 0;
        } else if ((l.word == "arm" || l.word == "branch") && (l.kind == "crook" || l.kind == "curl" || l.kind == "bend")) {
            rise = std::max(rise, l.number("rise") + (l.kind == "bend" ? std::max(0.0, l.number("bend")) * l.number("long") : 0.0));
        }
    }
    return std::max(tallest, total + rise);
}

// ---------------------------------------------------------------- reader --

bool CraftReader::start(int number, const std::vector<std::string_view>& w, std::string& error) {
    const bool thing = w.size() > 1 && w[1] == "object";
    const std::string name = joined(w, 2);
    if (!good_name(name)) {
        error = fail(number, "'" + name + "' is not a name for " + (thing ? "an object" : "a craft") + ": small letters, digits, - and _, single spaces between words");
        return false;
    }
    if (thing && (find_object_kind(name) || find_role(name) >= 0)) {
        error = fail(number, "'" + name + "' is " + (find_role(name) >= 0 ? "a role" : "a hand-made kind of object") + ", and cannot be the name of an object of one's own");
        return false;
    }
    said_.clear();
    own_ = 0;
    start_ = number;
    if (thing) {
        thing_ = ObjectRecord{};
        thing_.name = name;
        kind_ = 1;
    } else {
        craft_ = CraftRecord{};
        craft_.name = name;
        kind_ = 2;
    }
    return true;
}

std::string CraftReader::open_record() const {
    if (kind_ == 0) return "";
    return (kind_ == 1 ? "the object '" + thing_.name : "the craft '" + craft_.name) + "' (line " + std::to_string(start_) + ")";
}

std::string CraftReader::unfinished() const {
    return fail(start_, (kind_ == 1 ? "the object '" + thing_.name : "the craft '" + craft_.name) + "' has no end: a record ends with a line that says `end`");
}

bool CraftReader::line(int number, std::string_view text, Records& out, const Records* known, bool builtin, std::string& error) {
    const std::vector<std::string_view> w = words_of(text);
    if (w.empty() || w[0][0] == '#') return true;
    if (w[0] == "define") {
        error = fail(number, open_record() + " has no end: a record ends with a line that says `end`");
        return false;
    }
    if (w[0] == "end") {
        if (w.size() != 1) {
            error = fail(number, "`end` stands alone on its line");
            return false;
        }
        return end(out, known, builtin, error);
    }
    const bool ok = kind_ == 1 ? thing_line(number, w, out, known, builtin, error) : craft_line(number, w, out, known, builtin, error);
    if (ok) ++own_;
    return ok;
}

bool CraftReader::thing_line(int number, const std::vector<std::string_view>& w, const Records& out, const Records* known, bool builtin, std::string& error) {
    const std::string word(w[0]);
    const auto bad = [&](const std::string& why) {
        error = fail(number, why);
        return false;
    };
    const auto once = [&]() {
        if (one_of(said_, word)) return bad("the object '" + thing_.name + "' says its " + word + " twice");
        said_.push_back(word);
        return true;
    };
    if (word == "like") {
        if (own_ != 0) return bad("`like` is the first line of a record: it starts from another, and the lines after it change that");
        const std::string name = joined(w, 1);
        const ObjectRecord* from = out.object(name);
        if (!from && known) from = known->object(name);
        if (!from && !builtin) from = find_object_record(name);
        if (!from) return bad("there is no object called '" + name + "' to be like");
        const std::string mine = thing_.name;
        thing_ = *from;
        thing_.name = mine;
        return true;
    }
    if (word == "note") {
        if (!once()) return false;
        thing_.note = joined(w, 1);
        return true;
    }
    if (word == "role") {
        if (!once()) return false;
        if (w.size() != 2 || find_role(w[1]) < 0) return bad("'" + joined(w, 1) + "' is not a role: " + list_of(kRoles));
        thing_.role = std::string(w[1]);
        return true;
    }
    if (word == "ground") {
        if (!once()) return false;
        double gw = 0, gh = 0;
        if (w.size() != 3 || !read_number(w[1], gw) || !read_number(w[2], gh)) return bad("the ground is two numbers, the tiles across and back: `ground 1 1`, `ground 3 2`");
        if (gw != std::floor(gw) || gh != std::floor(gh) || gw < 1 || gw > 3 || gh < 1 || gh > 3)
            return bad("a ground of " + number_text(gw) + " x " + number_text(gh) + " tiles is out of its range: a thing stands on 1 to 3 tiles across and 1 to 3 back");
        thing_.w = static_cast<int>(gw);
        thing_.h = static_cast<int>(gh);
        return true;
    }
    if (word == "paints") {
        if (!once()) return false;
        if (w.size() < 2 || w.size() > 3) return bad("`paints` names the paint, and the trim if it is another: `paints ochre red`");
        for (std::size_t k = 1; k < w.size(); ++k)
            if (!one_of(kPaints, w[k])) return bad("'" + std::string(w[k]) + "' is not a paint: " + list_of(kPaints));
        thing_.paint = std::string(w[1]);
        thing_.trim = std::string(w[w.size() - 1]);
        return true;
    }
    if (word == "lean") {
        if (!once()) return false;
        double v = 0, v2 = 0;
        if (w.size() < 2 || w.size() > 3 || !read_number(w[1], v) || (w.size() == 3 && !read_number(w[2], v2)))
            return bad("`lean` wants one or two numbers: the metres a stack leans to the east, and to the south, for each metre up");
        if (v < -0.6 || v > 0.6 || v2 < -0.6 || v2 > 0.6) return bad("lean " + number_text(v < -0.6 || v > 0.6 ? v : v2) + " is out of its range (-0.6 to 0.6)");
        thing_.lean = v;
        thing_.lean_y = v2;
        return true;
    }
    if (word == "takes") {
        if (!once()) return false;
        if (w.size() != 2 || !(w[1] == "pipe" || w[1] == "conduit" || w[1] == "both")) return bad("`takes` says what runs on into it: pipe, conduit or both");
        thing_.takes = std::string(w[1]);
        return true;
    }
    // ---- a line that builds or dresses
    std::vector<const char*> kinds;
    for (const ThingLineInfo& i : thing_lines())
        if (word == i.word) kinds.push_back(i.kind);
    if (kinds.empty())
        return bad("'" + word +
                   "' is not a line of an object: note, like, role, ground, paints, lean, takes, made, machine, stack, group, part, holds, fork, join, arm, branch, tip, hangs, moves, " +
                   list_of(kDress));
    ThingLine l;
    l.word = word;
    std::size_t at = 1;
    if (kinds[0][0] != '\0') {
        if (at >= w.size() || !one_of(kinds, w[at]))
            return bad((at < w.size() ? "'" + std::string(w[at]) + "' is not a kind of " + word : "`" + word + "` wants its kind") + ": " + list_of(kinds));
        l.kind = std::string(w[at++]);
    }
    const ThingLineInfo& info = *find_thing_line(word, l.kind);
    const bool part_word = word == "part" || word == "hangs" || word == "holds";
    const std::string what = l.kind.empty() ? word : (part_word ? l.kind : l.kind + " " + word);
    if (at < w.size() && one_of(info.forms, w[at])) {
        if (w[at] != info.forms[0]) l.form = std::string(w[at]);
        ++at;
    }
    std::vector<std::string_view> seen;
    bool has_of = false;
    while (at < w.size()) {
        const std::string_view key = w[at];
        if (key == "of" && info.of != 4) {
            if (info.of == 0) return bad("a " + what + " has no material");
            if (at + 2 != w.size()) return bad("`of` and its " + std::string(info.of == 2 ? "light" : info.of == 3 ? "liquid" : "material") + " (one word) end the line");
            const std::string m(w[at + 1]);
            if (info.of == 1 && !is_material(m)) return bad("'" + m + "' is not a material: " + list_of(kMaterials) + ", paint, trim, " + list_of(kPaints) + ", " + list_of(kColours));
            if (info.of == 2 && !one_of(kLights, m)) return bad("'" + m + "' is not the colour of a light: " + list_of(kLights));
            if (info.of == 3 && !is_liquid(m)) return bad("'" + m + "' is not a liquid: " + list_of(liquid_names()));
            l.of = m;
            has_of = true;
            break;
        }
        if (key == "free") {
            if (!info.free) return bad("a " + what + " has no automaton to set free");
            l.free = true;
            ++at;
            continue;
        }
        const ThingKey* k = nullptr;
        for (const ThingKey& c : info.keys)
            if (key == c.key) k = &c;
        if (!k && info.of == 4) {
            // a plant: its name is the rest of the line
            l.of = joined(w, at);
            has_of = true;
            break;
        }
        if (!k) {
            std::string keys;
            for (const ThingKey& c : info.keys) keys += (keys.empty() ? "" : ", ") + std::string(c.key);
            return bad("a " + what + " has no '" + std::string(key) + "'" + (keys.empty() ? "" : ": it has " + keys) + (info.forms.empty() ? "" : "; its forms are " + list_of(info.forms)));
        }
        if (one_of(seen, key)) return bad(std::string(key) + " is said twice");
        seen.push_back(key);
        double v = 0;
        if (at + 1 >= w.size() || !read_number(w[at + 1], v)) return bad(std::string(key) + " wants a number" + (at + 1 < w.size() ? ", and '" + std::string(w[at + 1]) + "' is none" : ""));
        if (v < k->lo || v > k->hi) return bad(std::string(key) + " " + number_text(v) + " is out of its range (" + number_text(k->lo) + " to " + number_text(k->hi) + ")");
        if (k->whole && v != std::floor(v)) return bad(std::string(key) + " " + number_text(v) + " is not a whole number");
        l.numbers.push_back({std::string(key), v});
        at += 2;
    }
    if (info.of == 1 && !has_of) return bad("the " + what + " says no material: `of clay`, `of iron`, `of paint` ...");
    if (info.of == 4 && !has_of) return bad("a plant names its species: `plant parasol`, `plant generated-12`");
    if (info.of == 4 && !find_plant_record(l.of, known) && !find_plant_record(l.of, &out))
        return bad("there is no plant called '" + l.of + "' (a built-in species, one of the files given, or generated-N)");
    // (in the order of the keys, those at their defaults left out)
    {
        std::vector<std::pair<std::string, double>> sorted;
        for (const ThingKey& c : info.keys)
            for (const auto& [k, v] : l.numbers)
                if (k == c.key && v != c.def) sorted.push_back({k, v});
        l.numbers = std::move(sorted);
    }
    // ---- where it stands in the record
    const ThingLine* before = nullptr;  // the part (standing, held or hanging) before it; the arm, join or fork, if that is nearer
    bool part_before = false, hook = false, arm_before = false;
    for (const ThingLine& p : thing_.lines) {
        if (p.word == "stack") part_before = false, hook = false, arm_before = false;
        if (p.word == "part") part_before = true, hook = p.kind == "frame", arm_before = false;
        if (p.word == "arm" || p.word == "branch" || p.word == "join") hook = true;
        if (p.word == "arm" || p.word == "branch") arm_before = true;
        if (p.word == "join") arm_before = false;
        if (p.word == "part" || p.word == "hangs" || p.word == "holds" || p.word == "arm" || p.word == "branch" || p.word == "join" || p.word == "fork" || p.word == "stack" ||
            p.word == "made")
            before = &p;
    }
    // (a made kind takes the light of a glow line)
    const bool dresses = before && (before->word == "part" || before->word == "hangs" || before->word == "holds" || (before->word == "made" && word == "glow"));
    if (word == "group") {
        for (const ThingLine& p : thing_.lines)
            if (p.word == "group") return bad("the object '" + thing_.name + "' says its group twice");
    } else if (word == "made") {
        for (const ThingLine& p : thing_.lines)
            if (p.word == "made") return bad("the object '" + thing_.name + "' says what it is made as twice");
    } else if (word == "machine") {
        bool machine = false;
        for (const ThingLine& p : thing_.lines) machine = machine || (p.word == "made" && p.kind == "machine");
        if (!machine) return bad("the grammar of a machine follows `made machine`");
    } else if (word == "part") {
        if (!part_before && l.number("floats") > 0) return bad("the first part of a stack stands on the ground: it cannot float");
    } else if (word == "holds") {
        if (!dresses) return bad("a part is held by the part before it, and there is none");
    } else if (word == "fork" || word == "join") {
        if (!before || before->word != "part") return bad("a " + what + " stands on the part before it, and there is none");
    } else if (word == "arm") {
        if (!part_before) return bad("an arm is held out by the part before it, and there is none");
    } else if (word == "branch" || word == "tip") {
        if (!arm_before) return bad(std::string(word == "tip" ? "a tip ends" : "a branch is held out by") + " the arm before it, and there is none");
    } else if (word == "hangs") {
        if (!hook) return bad("there is nothing to hang from: `hangs` follows an `arm`, a `branch`, a `join` or a `part frame`");
    } else if (word != "stack") {
        if (!dresses) return bad("a " + what + " dresses the part before it, and there is " + (before ? "a " + before->word : "none"));
    }
    thing_.lines.push_back(std::move(l));
    return true;
}

bool CraftReader::craft_line(int number, const std::vector<std::string_view>& w, const Records& out, const Records* known, bool builtin, std::string& error) {
    const std::string word(w[0]);
    const auto bad = [&](const std::string& why) {
        error = fail(number, why);
        return false;
    };
    if (word == "like") {
        if (own_ != 0) return bad("`like` is the first line of a record: it starts from another, and the lines after it change that");
        const std::string name = joined(w, 1);
        const CraftRecord* from = out.craft(name);
        if (!from && known) from = known->craft(name);
        if (!from && !builtin) from = find_craft_record(name);
        if (!from) return bad("there is no craft called '" + name + "' to be like");
        const std::string mine = craft_.name;
        craft_ = *from;
        craft_.name = mine;
        return true;
    }
    if (one_of(said_, word)) return bad("the craft '" + craft_.name + "' says its " + word + " twice");
    said_.push_back(word);
    if (word == "note") {
        craft_.note = joined(w, 1);
        return true;
    }
    const CraftLineInfo* info = nullptr;
    for (const CraftLineInfo& i : craft_lines())
        if (word == i.word) info = &i;
    if (!info) {
        std::string words;
        for (const CraftLineInfo& i : craft_lines()) words += ", " + std::string(i.word);
        return bad("'" + word + "' is not a line of a craft: note, like" + words);
    }
    const auto in_range = [&](const std::string& what, double v, bool whole) {
        if (v < info->lo || v > info->hi) return bad(what + " " + number_text(v) + " is out of its range (" + number_text(info->lo) + " to " + number_text(info->hi) + ")");
        if (whole && v != std::floor(v)) return bad(what + " " + number_text(v) + " is not a whole number");
        return true;
    };
    switch (info->kind) {
        case CraftLineInfo::weights:
        case CraftLineInfo::named: {
            const bool named = info->kind == CraftLineInfo::named;
            if (w.size() < 3 || w.size() % 2 == 0)
                return bad("`" + word + "` says names, each with how often: `" + word + " " + (named ? std::string("parasol 2 bare_tree 1") : std::string(info->names[0]) + " 2 " + info->names[1] + " 1") + "`");
            Weights given;
            for (std::size_t at = 1; at + 1 < w.size(); at += 2) {
                std::string name(w[at]);
                if (named) {
                    std::replace(name.begin(), name.end(), '_', ' ');
                    if (!find_plant_record(name, known) && !find_plant_record(name, &out))
                        return bad("there is no plant called '" + name + "' (a built-in species with its spaces as _, one of the files given, or generated-N)");
                } else if (!one_of(info->names, w[at])) {
                    return bad("'" + std::string(w[at]) + "' is not one of the " + word + ": " + list_of(info->names));
                }
                for (const auto& g : given)
                    if (g.first == name) return bad(std::string(w[at]) + " is said twice");
                double v = 0;
                if (!read_number(w[at + 1], v)) return bad(std::string(w[at]) + " wants a number, and '" + std::string(w[at + 1]) + "' is none");
                if (!in_range(std::string(w[at]), v, false)) return false;
                given.push_back({name, v});
            }
            // (in the order of the names; what is never taken is left out)
            Weights& mine = craft_.*weights_of(word);
            mine.clear();
            if (named) {
                for (const auto& g : given)
                    if (g.second > 0) mine.push_back(g);
            } else {
                for (const char* name : info->names)
                    for (const auto& g : given)
                        if (g.first == name && g.second > 0) mine.push_back(g);
            }
            if (mine.empty()) return bad("`" + word + "` weighs nothing above 0");
            return true;
        }
        case CraftLineInfo::numbers: {
            if (info->names.empty()) {
                double v = 0;
                if (w.size() != 2 || !read_number(w[1], v)) return bad("`" + word + "` wants one number");
                if (!in_range(word, v, false)) return false;
                craft_.*number_of(word, "") = v;
                return true;
            }
            std::vector<std::string_view> seen;
            if (w.size() < 3 || w.size() % 2 == 0) return bad("`" + word + "` says keys, each with its number: " + list_of(info->names));
            for (std::size_t at = 1; at + 1 < w.size(); at += 2) {
                if (!one_of(info->names, w[at])) return bad("`" + word + "` has no '" + std::string(w[at]) + "': it has " + list_of(info->names));
                if (one_of(seen, w[at])) return bad(std::string(w[at]) + " is said twice");
                seen.push_back(w[at]);
                double v = 0;
                if (!read_number(w[at + 1], v)) return bad(std::string(w[at]) + " wants a number, and '" + std::string(w[at + 1]) + "' is none");
                const auto [lo, hi] = key_range(*info, w[at]);
                int CraftRecord::* whole = whole_of(word, w[at]);
                if (v < lo || v > hi) return bad(std::string(w[at]) + " " + number_text(v) + " is out of its range (" + number_text(lo) + " to " + number_text(hi) + ")");
                if (whole && v != std::floor(v)) return bad(std::string(w[at]) + " " + number_text(v) + " is not a whole number");
                if (whole) craft_.*whole = static_cast<int>(v);
                else craft_.*number_of(word, w[at]) = v;
            }
            return true;
        }
        case CraftLineInfo::counts: {
            if (w.size() < 3 || w.size() % 2 == 0) return bad("`" + word + "` says roles, each with how many: `catalogue containers 3 lights 2 markers 2 monuments 1`");
            std::vector<std::string_view> seen;
            for (std::size_t at = 1; at + 1 < w.size(); at += 2) {
                int role = -1;
                for (std::size_t k = 0; k < info->names.size(); ++k)
                    if (w[at] == info->names[k]) role = static_cast<int>(k);
                if (role < 0) return bad("`" + word + "` has no '" + std::string(w[at]) + "': it has " + list_of(info->names));
                if (one_of(seen, w[at])) return bad(std::string(w[at]) + " is said twice");
                seen.push_back(w[at]);
                double v = 0;
                if (!read_number(w[at + 1], v)) return bad(std::string(w[at]) + " wants a number, and '" + std::string(w[at + 1]) + "' is none");
                if (!in_range(std::string(w[at]), v, true)) return false;
                craft_.catalogue[role] = static_cast<int>(v);
            }
            return true;
        }
        case CraftLineInfo::range: {
            double lo = 0, hi = 0;
            if (w.size() != 3 || !read_number(w[1], lo) || !read_number(w[2], hi)) return bad("`" + word + "` wants two whole numbers, from so many to so many");
            if (!in_range(word, lo, true) || !in_range(word, hi, true)) return false;
            if (hi < lo) return bad(word + " " + number_text(lo) + " " + number_text(hi) + ": the second number is below the first");
            const auto [a, b] = range_of(word);
            craft_.*a = static_cast<int>(lo);
            craft_.*b = static_cast<int>(hi);
            return true;
        }
        case CraftLineInfo::rule: {
            double v = 0;
            const bool faces = word == "faces";
            if (w.size() < 2 || !read_number(w[1], v))
                return bad(faces ? "`faces` wants the number of an elementary automaton: `faces 90`, `faces 30 free`" : "`frieze` wants the number of an elementary automaton: `frieze 90 on container marker`");
            if (!in_range("rule", v, true)) return false;
            std::size_t at = 2;
            const bool free = at < w.size() && w[at] == "free";
            if (free) ++at;
            if (faces) {
                if (at < w.size()) return bad("`faces` says its rule, and `free` if its start is not mirrored");
                craft_.face_rule = static_cast<int>(v);
                craft_.face_free = free;
                return true;
            }
            craft_.rule = static_cast<int>(v);
            craft_.free = free;
            craft_.frieze_on.clear();
            if (at < w.size()) {
                if (w[at] != "on" || at + 1 >= w.size()) return bad("after its rule (and `free`) a frieze says `on` and the roles that have it");
                std::vector<std::string> on;
                for (std::size_t k = at + 1; k < w.size(); ++k) {
                    if (find_role(w[k]) < 0) return bad("'" + std::string(w[k]) + "' is not a role: " + list_of(kRoles));
                    if (one_of(on, w[k])) return bad(std::string(w[k]) + " is said twice");
                    on.push_back(std::string(w[k]));
                }
                for (const char* role : kRoles)
                    if (one_of(on, role)) craft_.frieze_on.push_back(role);
            }
            return true;
        }
        case CraftLineInfo::paints: {
            if (w.size() < 2 || w.size() > 3) return bad("`paints` names the paint, and the trim if it is another: `paints ochre red`");
            for (std::size_t k = 1; k < w.size(); ++k)
                if (!one_of(kPaints, w[k])) return bad("'" + std::string(w[k]) + "' is not a paint: " + list_of(kPaints));
            craft_.paint = std::string(w[1]);
            craft_.trim = std::string(w[w.size() - 1]);
            return true;
        }
    }
    return true;
}

bool CraftReader::end(Records& out, const Records* known, bool builtin, std::string& error) {
    const bool thing = kind_ == 1;
    const std::string name = thing ? thing_.name : craft_.name;
    const std::string what = thing ? "object" : "craft";
    const auto bad = [&](const std::string& why) {
        error = fail(start_, why);
        return false;
    };
    kind_ = 0;
    if (thing) {
        bool part = false, made = false;
        for (const ThingLine& l : thing_.lines) part = part || l.word == "part", made = made || l.word == "made";
        if (!part && !made) return bad("the object '" + name + "' says no part: a thing is a stack of parts, `part block wide 0.4 tall 0.4 of stone`");
        if (part && made) return bad("the object '" + name + "' is made as a hand-made kind, and says parts too: it is one or the other");
        // a join joins stacks, members of a group or branches of a fork: there must be two of them
        {
            int stacks = 1, members = 1;
            bool forked = false, parts_yet = false;
            for (const ThingLine& l : thing_.lines) {
                if (l.word == "group") members = static_cast<int>(l.number("count"));
                if (l.word == "stack" && parts_yet) ++stacks, forked = false;
                if (l.word == "part") parts_yet = true;
                if (l.word == "fork") forked = true;
                if (l.word == "join" && !forked) {
                    // (a group may be said after it)
                    int count = members;
                    for (const ThingLine& g : thing_.lines)
                        if (g.word == "group") count = static_cast<int>(g.number("count"));
                    int all = stacks;
                    for (const ThingLine& g : thing_.lines) all += g.word == "stack" && &g > &l ? 1 : 0;
                    if (count < 2 && all < 2) return bad("the object '" + name + "' has a `join` and nothing to join: it joins stacks, the members of a group or the branches of a fork");
                }
            }
        }
        const double tall = thing_height(thing_);
        if (tall > kThingTallest)
            return bad("the object '" + name + "' is " + number_text(std::round(tall * 100) / 100) + " m tall, and the highest that a map can place is " + number_text(kThingTallest) + " m");
    }
    // a name of the generator: only the generator's own record, which adds nothing
    if (!builtin && generator_name(name)) {
        bool same = false;
        if (thing) {
            const ObjectRecord* own = find_object_record(name);
            same = own && *own == thing_;
        } else {
            uint64_t seed = 0;
            same = name != "generated" && generated_seed(name, 0, seed) && generated_craft(seed) == craft_;
        }
        if (!same) return bad("'" + name + "' is a name of the generator: give the " + what + " a name of its own");
        return true;
    }
    // a name that is taken: the same record adds nothing, another is refused
    const auto taken = [&](const Records* in, const char* where, bool& add) {
        if (!in) return true;
        if (thing) {
            if (const ObjectRecord* r = in->object(name)) {
                if (!(*r == thing_)) return bad("the object '" + name + "' is " + where + ", and this one differs from it");
                add = false;
            }
        } else if (const CraftRecord* r = in->craft(name)) {
            if (!(*r == craft_)) return bad("the craft '" + name + "' is " + where + ", and this one differs from it");
            add = false;
        }
        return true;
    };
    bool add = true;
    if (thing ? out.object(name) != nullptr : out.craft(name) != nullptr) return bad("the " + what + " '" + name + "' is defined twice");
    if (!taken(known, "defined already", add)) return false;
    if (!builtin && !taken(&craft_builtin_records(), "a built-in one", add)) return false;
    if (thing) {
        // the hard limits, on what is drawn
        const std::vector<ThingFault> faults = thing_faults(thing_);
        if (!faults.empty()) return bad("the object '" + name + "' cannot be drawn and placed: " + faults[0].why + " (on tiles of " + std::to_string(faults[0].tile) + " pixels)");
        if (add) out.objects.push_back(thing_);
    } else if (add) {
        out.crafts.push_back(craft_);
    }
    return true;
}

// -------------------------------------------------------------- built-in --

const Records& craft_builtin_records() {
    static const Records all = [] {
        Records out;
        CraftReader reader;
        std::string error;
        const std::string_view text = craft_builtin_text();
        int number = 0;
        bool ok = true;
        for (std::size_t pos = 0; ok && pos <= text.size();) {
            std::size_t end = text.find('\n', pos);
            if (end == std::string_view::npos) end = text.size();
            ++number;
            const std::string_view raw = text.substr(pos, end - pos);
            const std::vector<std::string_view> w = words_of(raw);
            if (reader.open()) ok = reader.line(number, raw, out, nullptr, true, error);
            else if (!w.empty() && w[0] == "define" && w.size() > 1 && (w[1] == "object" || w[1] == "craft")) ok = reader.start(number, w, error);
            else if (!w.empty() && w[0][0] != '#') ok = false, error = fail(number, "'" + std::string(w[0]) + "' is outside a record");
            pos = end + 1;
        }
        if (ok && reader.open()) ok = false, error = reader.unfinished();
        if (!ok) {
            std::fprintf(stderr, "spritegen: the built-in things and crafts do not read: %s\n", error.c_str());
            std::abort();
        }
        return out;
    }();
    return all;
}

}  // namespace spritegen::tiles
