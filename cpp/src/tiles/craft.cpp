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
#include <string>
#include <system_error>

#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/objects.hpp"

namespace spritegen::tiles {

namespace {

const char* const kRoles[kThingRoles] = {"container", "light", "marker", "monument"};

// ------------------------------------------------------------ the tables --

// The keys that every standing part has besides its own.
const ThingKey kAside{"aside", -2, 2, 0, false}, kFloats{"floats", 0, 3, 0, false};

std::vector<ThingLineInfo> make_thing_lines() {
    const ThingKey wide{"wide", 0.02, 2, 0.4, false}, deep{"deep", 0, 2, 0, false}, tall{"tall", 0.02, 5, 0.4, false};
    const ThingKey hollow{"hollow", 0, 0.95, 0, false};
    const auto key = [](const char* k, double lo, double hi, double def, bool whole = false) { return ThingKey{k, lo, hi, def, whole}; };
    std::vector<ThingLineInfo> all;
    // ---- the parts: `part` stands on the stack, `hangs` hangs from an arm or a beam
    struct PartInfo {
        const char* kind;
        std::vector<const char*> forms;
        std::vector<ThingKey> keys;
        const char* note;
    };
    const std::vector<PartInfo> parts = {
        {"block", {}, {wide, deep, tall}, "a box; deep 0: as deep as it is wide"},
        {"slab", {"square", "round"}, {key("wide", 0.02, 2, 0.5), deep, key("tall", 0.02, 1, 0.06)}, "a thin wide box or disc: a lid, a brim, a step"},
        {"drum", {}, {wide, tall, hollow}, "an upright cylinder; hollow: open above, the part of its width that is its mouth"},
        {"turned",
         {},
         {key("wide", 0.02, 2, 0.5), key("tall", 0.02, 5, 0.6), key("foot", 0.05, 1, 0.5), key("belly", 0, 1, 0.45), key("neck", 0.05, 1, 0.6), key("lip", 0, 1, 0.1),
          key("waist", 0, 0.95, 0), key("shoulder", 0, 1, 0.5), hollow},
         "a solid of revolution: its foot and its neck (parts of its widest), how high its belly is, how far its lip flares out again, a waist, how sloping its shoulder is"},
        {"taper", {"cone", "pyramid"}, {key("wide", 0.02, 2, 0.5), deep, key("top", 0, 2, 0.2), key("tall", 0.02, 5, 0.6), hollow}, "the frustum of a cone or a pyramid: `top` is its width above (wider than below: a hopper)"},
        {"cap", {"dome", "cone", "pyramid", "finial", "vault"}, {wide, deep, key("tall", 0.02, 3, 0.2), key("beads", 1, 5, 2, true)}, "what closes a stack: a dome, a cone, a pyramid, a finial of turned beads, or a vault (the lid of a chest)"},
        {"post", {"round", "square"}, {key("wide", 0.02, 0.6, 0.08), key("tall", 0.02, 5, 2)}, "a thin rod or square post"},
        {"legs",
         {"splay", "trestle"},
         {key("count", 2, 6, 3, true), key("wide", 0.05, 2, 0.5), key("top", 0, 2, 0.2), key("tall", 0.02, 5, 0.5), key("thick", 0.02, 0.3, 0.05)},
         "rods that lean from `wide` apart at their feet to `top` apart above; or a trestle"},
        {"cage", {"round", "square"}, {key("wide", 0.04, 2, 0.3), key("tall", 0.04, 3, 0.35), key("bars", 0, 12, 6, true), key("thick", 0.02, 0.2, 0.03)}, "thin rods round a middle that is empty, or glows (glow pane)"},
        {"frame", {"beam", "arch"}, {key("wide", 0.1, 2, 0.8), key("tall", 0.1, 5, 1.6), key("thick", 0.02, 0.4, 0.08)}, "two posts and a beam or an arch across; what `hangs` after it hangs from its middle"},
        {"ring", {}, {key("wide", 0.1, 2, 0.8), key("thick", 0.02, 0.5, 0.12), key("deep", 0.02, 1, 0.12)}, "a ring that stands upright and faces the south"},
        {"board", {}, {key("wide", 0.04, 2, 0.6), key("tall", 0.04, 2, 0.4), key("deep", 0.02, 0.5, 0.04)}, "a flat panel that faces the south (see `mark`)"},
        {"banner", {"straight", "points", "waves"}, {key("wide", 0.04, 2, 0.4), key("tall", 0.04, 3, 0.8)}, "cloth that hangs; its lower edge straight, cut in points or in waves"},
    };
    for (const char* word : {"part", "hangs"})
        for (const PartInfo& p : parts) {
            ThingLineInfo info{word, p.kind, p.forms, p.keys, false, 1, p.note};
            if (std::string_view(word) == "part") {
                info.keys.push_back(kAside);
                info.keys.push_back(kFloats);
            }
            all.push_back(info);
        }
    // ---- arms and groups
    for (const char* kind : {"straight", "bracket", "crook"})
        all.push_back({"arm",
                       kind,
                       {"east", "west", "both"},
                       {key("long", 0.05, 2, 0.5), key("drop", 0, 2, 0.2), key("rise", 0, 1.5, 0.3), key("at", 0, 1, 1), key("along", 0, 1, 1), key("thick", 0.02, 0.2, 0.05)},
                       false,
                       1,
                       "an arm from the part before it: `long` out from its side, `at` up it (0 its foot, 1 its top); a crook rises `rise` above it and bends over; "
                       "what hangs from it hangs `drop` below its end (or `along` it: 0 at the part, 1 at its end)"});
    for (const char* kind : {"row", "ring", "cluster"})
        all.push_back({"group", kind, {}, {key("count", 1, 7, 3, true), key("spread", 0, 1, 0.3), key("fall", 0, 0.9, 0)}, false, 0, "so many of the stack, `spread` apart; each smaller than the first by up to `fall`"});
    // ---- the dress of the part before
    const ThingKey at{"at", 0, 1, 0.5, false}, rule{"rule", 0, 255, 90, true}, cell{"cell", 0.02, 0.5, 0.06, false}, start{"start", 1, 65535, 1, true};
    all.push_back({"band", "", {}, {at, key("tall", 0.01, 1, 0.05)}, false, 1, "a band round the part, `at` up it"});
    all.push_back({"studs", "", {}, {at, key("every", 0.03, 1, 0.12)}, false, 1, "a row of studs"});
    all.push_back({"frieze", "", {}, {at, key("tall", 0.02, 2, 0.12), rule, cell, start}, true, 1, "a band of cells, live or not by an elementary automaton from the start `start` (its bits, mirrored unless `free`)"});
    for (const char* kind : {"panel", "louvres", "hatch", "seam"})
        all.push_back({"panel", kind, {}, {key("rule", -1, 255, -1, true), key("cell", 0.05, 1, 0.25), start}, true, 0, "the front cut into cells of that kind; with a rule, only the cells that live by it"});
    all.push_back({"pattern", "", {}, {rule, cell, start}, true, 1, "cells of an automaton all over the part: a weave, a print, a carving"});
    for (const char* kind : {"slot", "band", "pane", "whole", "fire"})
        all.push_back({"glow", kind, {}, {at, key("tall", 0, 2, 0), key("wide", 0, 1, 0)}, false, 2, "what glows: a slot or a pane on the front, a band round the part, the whole part, a fire on its top"});
    for (const char* kind : {"lug", "handle", "ring"})
        all.push_back({"lugs", kind, {"both", "east", "west"}, {key("at", 0, 1, 0.7), key("size", 0.03, 0.6, 0.12)}, false, 1, "lugs, handles or rings on its sides"});
    all.push_back({"mark", "arrow", {"east", "west"}, {}, false, 1, "an arrow on the front"});
    all.push_back({"mark", "bars", {}, {key("count", 1, 7, 3, true)}, false, 1, "bars across the front"});
    all.push_back({"mark", "glyph", {}, {rule, key("cells", 3, 9, 5, true), start}, true, 1, "a glyph on the front: a small grid grown by an automaton"});
    return all;
}

const std::vector<const char*> kMaterials = {"boards", "staves", "wicker", "clay", "stone", "masonry", "iron", "plates", "copper", "brass", "glass", "cloth"};
const std::vector<const char*> kPaints = {"green", "blue", "red", "ochre", "white", "black", "straw"};
const std::vector<const char*> kLights = {"lamp", "bulb", "cyan", "amber", "lime", "crimson"};
const std::vector<const char*> kPartKinds = {"block", "slab", "drum", "turned", "taper", "cap", "post", "legs", "cage", "frame", "ring", "board", "banner"};

std::vector<CraftLineInfo> make_craft_lines() {
    using K = CraftLineInfo;
    return {
        {"materials", K::weights, kMaterials, 0, 100, "what its things are made of, and how often of each"},
        {"parts", K::weights, kPartKinds, 0, 100, "the kinds of part of its stacks"},
        {"feet", K::weights, {"none", "plinth", "steps", "legs", "trestle", "drum"}, 0, 100, "what its things stand on"},
        {"caps", K::weights, {"none", "lid", "dome", "cone", "pyramid", "finial", "vault"}, 0, 100, "what closes them above"},
        {"containers", K::weights, {"jar", "stand", "pile", "hung", "tub"}, 0, 100,
         "what its containers are: a jar (a body on a foot under a lid), a vessel on a stand of legs, a pile of vessels, a vessel that hangs, a tub"},
        {"lights", K::weights, {"fire", "cage", "slot", "band", "glass", "pane"}, 0, 100,
         "what its lights are: a fire in a bowl, a lantern (a cage) that stands or hangs, a pillar with slots, bands or panes of light, a form of glass that glows"},
        {"markers", K::weights, {"board", "banner", "glyph", "frieze", "bare"}, 0, 100,
         "what its markers are: a board with a mark, a banner, a stele with a glyph, a totem with friezes, bare stones (a cairn, a pile, a standing stone)"},
        {"monuments", K::weights, {"spire", "forms", "ring", "hover", "henge", "head", "gate"}, 0, 100,
         "what its monuments are: a spire on steps, forms on one another, a standing ring or an arch, a form that floats over its pedestal, stones that stand together, a great head on a thin post, a gate with what hangs in it"},
        {"glows", K::weights, kLights, 0, 100, "the colours of its lights"},
        {"arms", K::weights, {"none", "straight", "bracket", "crook"}, 0, 100, "the arms its things hold out"},
        {"layouts", K::weights, {"row", "ring", "cluster"}, 0, 100, "how its groups stand"},
        {"panels", K::weights, {"none", "panel", "louvres", "hatch", "seam"}, 0, 100, "the fronts of its blocks"},
        {"lugs", K::weights, {"none", "lug", "handle", "ring"}, 0, 100, "what its things are held by"},
        {"curve", K::numbers, {"foot", "belly", "neck", "lip", "waist", "shoulder"}, 0, 1, "the curve of what it turns (the keys of a turned part)"},
        {"slender", K::numbers, {}, 0, 1, "0 squat and as broad as its ground, 1 thin as a needle"},
        {"size", K::numbers, {}, 0, 1, "0 small, 1 as large as a map can place"},
        {"stack", K::range, {}, 1, 9, "the parts of a stack, from so many to so many"},
        {"bands", K::range, {}, 0, 6, "the bands of a thing"},
        {"groups", K::range, {}, 1, 7, "how many of a stack stand together"},
        {"lamps", K::range, {}, 1, 7, "the lights of a light"},
        {"studs", K::numbers, {}, 0, 1, "how often a part has a row of studs"},
        {"hollow", K::numbers, {}, 0, 1, "how often a round part is open above"},
        {"pattern", K::numbers, {}, 0, 1, "how often a part has a pattern all over it"},
        {"lit", K::numbers, {}, 0, 1, "how often a thing that is no light glows as well: a slot, a band or a pane of the craft's light, the whole of a part, a fire on its top"},
        {"frieze", K::rule, {}, 0, 255, "the automaton of its friezes, glyphs and patterns: `frieze 90 on container marker`, `frieze 30 free on light`"},
        {"off", K::numbers, {"lean", "aside", "floats"}, 0, 1, "how far its stacks lean, how often a part steps aside, how often one floats"},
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

bool is_material(std::string_view m) { return one_of(kMaterials, m) || one_of(kPaints, m) || m == "paint" || m == "trim"; }

Weights CraftRecord::* weights_of(std::string_view word) {
    if (word == "materials") return &CraftRecord::materials;
    if (word == "parts") return &CraftRecord::parts;
    if (word == "feet") return &CraftRecord::feet;
    if (word == "caps") return &CraftRecord::caps;
    if (word == "lights") return &CraftRecord::lights;
    if (word == "glows") return &CraftRecord::glows;
    if (word == "arms") return &CraftRecord::arms;
    if (word == "layouts") return &CraftRecord::layouts;
    if (word == "containers") return &CraftRecord::containers;
    if (word == "markers") return &CraftRecord::markers;
    if (word == "monuments") return &CraftRecord::monuments;
    if (word == "panels") return &CraftRecord::panels;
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
    if (word == "slender") return &CraftRecord::slender;
    if (word == "size") return &CraftRecord::size;
    if (word == "studs") return &CraftRecord::studs;
    if (word == "hollow") return &CraftRecord::hollow;
    if (word == "lit") return &CraftRecord::lit;
    return &CraftRecord::pattern;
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
const std::vector<const char*>& part_kinds() { return kPartKinds; }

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
    if (r.lean != 0) s += "lean " + number_text(r.lean) + "\n";
    for (const ThingLine& l : r.lines) {
        s += l.word;
        if (!l.kind.empty()) s += " " + l.kind;
        if (!l.form.empty()) s += " " + l.form;
        for (const auto& [k, v] : l.numbers) s += " " + k + " " + number_text(v);
        if (l.free) s += " free";
        if (!l.of.empty()) s += " of " + l.of;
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
            case CraftLineInfo::weights: {
                const Weights& w = r.*weights_of(word);
                if (w.empty()) break;
                s += word;
                for (const auto& [name, weight] : w) s += " " + name + " " + number_text(weight);
                s += "\n";
                break;
            }
            case CraftLineInfo::numbers:
                s += word;
                if (info.names.empty()) s += " " + number_text(r.*number_of(word, ""));
                for (const char* key : info.names) s += " " + std::string(key) + " " + number_text(r.*number_of(word, key));
                s += "\n";
                break;
            case CraftLineInfo::range: {
                const auto [lo, hi] = range_of(word);
                s += word + " " + std::to_string(r.*lo) + " " + std::to_string(r.*hi) + "\n";
                break;
            }
            case CraftLineInfo::rule:
                s += word + " " + std::to_string(r.rule) + (r.free ? " free" : "");
                if (!r.frieze_on.empty()) {
                    s += " on";
                    for (const std::string& role : r.frieze_on) s += " " + role;
                }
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

// `generated-N ROLE K`: the thing of the generator of that name; null if it is not such a name.
const ObjectRecord* generated_thing(std::string_view name) {
    const std::vector<std::string_view> w = words_of(name);
    uint64_t seed = 0;
    if (w.size() != 3 || w[0] == "generated" || !generated_seed(w[0], 0, seed)) return nullptr;
    const int role = find_role(w[1]);
    double k = 0;
    if (role < 0 || !read_number(w[2], k) || k != std::floor(k) || k < 1 || k > kCatalogue[role]) return nullptr;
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

double thing_height(const ObjectRecord& r) {
    double total = 0, rise = 0;
    for (const ThingLine& l : r.lines) {
        if (l.word == "part") {
            total += l.number("floats") + (l.kind == "ring" ? l.number("wide") : l.number("tall"));
            rise = 0;
        } else if (l.word == "arm" && l.kind == "crook") {
            rise = std::max(rise, l.number("rise"));
        }
    }
    return total + rise;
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
        if (w.size() != 2 || find_role(w[1]) < 0) return bad("'" + joined(w, 1) + "' is not a role: container, light, marker or monument");
        thing_.role = std::string(w[1]);
        return true;
    }
    if (word == "ground") {
        if (!once()) return false;
        double gw = 0, gh = 0;
        if (w.size() != 3 || !read_number(w[1], gw) || !read_number(w[2], gh)) return bad("the ground is two numbers, the tiles across and back: `ground 1 1` or `ground 2 1`");
        if (!((gw == 1 || gw == 2) && gh == 1)) return bad("a ground of " + number_text(gw) + " x " + number_text(gh) + " tiles is out of its range: a thing stands on 1 x 1 or on 2 x 1 tiles");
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
        double v = 0;
        if (w.size() != 2 || !read_number(w[1], v)) return bad("`lean` wants a number: the metres a stack leans to the east for each metre up");
        if (v < -0.6 || v > 0.6) return bad("lean " + number_text(v) + " is out of its range (-0.6 to 0.6)");
        thing_.lean = v;
        return true;
    }
    // ---- a line that builds or dresses
    std::vector<const char*> kinds;
    for (const ThingLineInfo& i : thing_lines())
        if (word == i.word) kinds.push_back(i.kind);
    if (kinds.empty())
        return bad("'" + word + "' is not a line of an object: note, like, role, ground, paints, lean, group, part, arm, hangs, band, studs, frieze, panel, pattern, glow, lugs, mark");
    ThingLine l;
    l.word = word;
    std::size_t at = 1;
    if (kinds[0][0] != '\0') {
        if (at >= w.size() || !one_of(kinds, w[at]))
            return bad((at < w.size() ? "'" + std::string(w[at]) + "' is not a kind of " + word : "`" + word + "` wants its kind") + ": " + list_of(kinds));
        l.kind = std::string(w[at++]);
    }
    const ThingLineInfo& info = *find_thing_line(word, l.kind);
    const std::string what = l.kind.empty() ? word : (word == "part" || word == "hangs" ? l.kind : l.kind + " " + word);
    if (at < w.size() && one_of(info.forms, w[at])) {
        if (w[at] != info.forms[0]) l.form = std::string(w[at]);
        ++at;
    }
    std::vector<std::string_view> seen;
    bool has_of = false;
    while (at < w.size()) {
        const std::string_view key = w[at];
        if (key == "of") {
            if (info.of == 0) return bad("a " + what + " has no material");
            if (at + 2 != w.size()) return bad("`of` and its " + std::string(info.of == 2 ? "light" : "material") + " (one word) end the line");
            const std::string m(w[at + 1]);
            if (info.of == 1 && !is_material(m)) return bad("'" + m + "' is not a material: " + list_of(kMaterials) + ", paint, trim, " + list_of(kPaints));
            if (info.of == 2 && !one_of(kLights, m)) return bad("'" + m + "' is not the colour of a light: " + list_of(kLights));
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
    // (in the order of the keys, those at their defaults left out)
    {
        std::vector<std::pair<std::string, double>> sorted;
        for (const ThingKey& c : info.keys)
            for (const auto& [k, v] : l.numbers)
                if (k == c.key && v != c.def) sorted.push_back({k, v});
        l.numbers = std::move(sorted);
    }
    // ---- where it stands in the record
    const ThingLine* before = nullptr;  // the part (standing or hanging) before it; the arm, if that is nearer
    bool part_before = false, hook = false;
    for (const ThingLine& p : thing_.lines) {
        if (p.word == "part") part_before = true, hook = p.kind == "frame";
        if (p.word == "arm") hook = true;
        if (p.word == "part" || p.word == "hangs" || p.word == "arm") before = &p;
    }
    if (word == "group") {
        for (const ThingLine& p : thing_.lines)
            if (p.word == "group") return bad("the object '" + thing_.name + "' says its group twice");
    } else if (word == "part") {
        if (!part_before && l.number("floats") > 0) return bad("the first part stands on the ground: it cannot float");
    } else if (word == "arm") {
        if (!part_before) return bad("an arm is held out by the part before it, and there is none");
    } else if (word == "hangs") {
        if (!hook) return bad("there is nothing to hang from: `hangs` follows an `arm`, or a `part frame`");
    } else {
        if (!before || before->word == "arm") return bad("a " + what + " dresses the part before it, and there is " + (before ? "an arm" : "none"));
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
        case CraftLineInfo::weights: {
            if (w.size() < 3 || w.size() % 2 == 0) return bad("`" + word + "` says names, each with how often: `" + word + " " + info->names[0] + " 2 " + info->names[1] + " 1`");
            Weights given;
            for (std::size_t at = 1; at + 1 < w.size(); at += 2) {
                if (!one_of(info->names, w[at])) return bad("'" + std::string(w[at]) + "' is not one of the " + word + ": " + list_of(info->names));
                for (const auto& g : given)
                    if (g.first == w[at]) return bad(std::string(w[at]) + " is said twice");
                double v = 0;
                if (!read_number(w[at + 1], v)) return bad(std::string(w[at]) + " wants a number, and '" + std::string(w[at + 1]) + "' is none");
                if (!in_range(std::string(w[at]), v, false)) return false;
                given.push_back({std::string(w[at]), v});
            }
            // (in the order of the names; what is never taken is left out)
            Weights& mine = craft_.*weights_of(word);
            mine.clear();
            for (const char* name : info->names)
                for (const auto& g : given)
                    if (g.first == name && g.second > 0) mine.push_back(g);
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
                if (!in_range(std::string(w[at]), v, false)) return false;
                craft_.*number_of(word, w[at]) = v;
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
            if (w.size() < 2 || !read_number(w[1], v)) return bad("`frieze` wants the number of an elementary automaton: `frieze 90 on container marker`");
            if (!in_range("rule", v, true)) return false;
            std::size_t at = 2;
            craft_.rule = static_cast<int>(v);
            craft_.free = at < w.size() && w[at] == "free";
            if (craft_.free) ++at;
            craft_.frieze_on.clear();
            if (at < w.size()) {
                if (w[at] != "on" || at + 1 >= w.size()) return bad("after its rule (and `free`) a frieze says `on` and the roles that have it");
                std::vector<std::string> on;
                for (std::size_t k = at + 1; k < w.size(); ++k) {
                    if (find_role(w[k]) < 0) return bad("'" + std::string(w[k]) + "' is not a role: container, light, marker or monument");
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
        bool part = false;
        for (const ThingLine& l : thing_.lines) part = part || l.word == "part";
        if (!part) return bad("the object '" + name + "' says no part: a thing is a stack of parts, `part block wide 0.4 tall 0.4 of stone`");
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
