// Tile generator: biomes and archetypes as data (see archetypes.hpp): the
// text of records, read and written; the registry of biomes; styles mixed by
// hand.
#include "spritegen/tiles/archetypes.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <system_error>

#include "archetypes_internal.hpp"
#include "flora_read.hpp"
#include "architecture_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/details.hpp"

namespace spritegen::tiles {

namespace {

const char* const kStuffNames[kStuffs] = {"grass", "moss",   "water", "white", "earth", "sand", "stone", "wood", "straw", "brick",
                                          "bloom", "litter", "dye",   "glow",  "gloom", "leaf", "snow",  "ice",  "metal", "rust"};

// Where the middle of each stuff lies in each world (see stuff_hue). Where a
// built-in biome turns a stuff, it turns it from here; the rest is the hue of
// the main ramp of the material that is most of that stuff, without the
// seed's shift: foam for white, the cobbles' first stone, the main board of
// the planks, the first straw of the thatch, the red of the rugs, the glow of
// the lava, the wall in the background, snow, ice, tread plate, new copper;
// fallen leaves, which have no one material, at the middle of their ramps.
const double kStuffHue[2][kStuffs] = {
    //  grass moss water white earth sand stone wood straw brick bloom litter dye glow gloom leaf snow ice metal rust
    {136, 124, 240, 205, 55, 88, 255, 70, 82, 33, 350, 60, 25, 52, 285, 148, 245, 226, 245, 48},  // temperate
    {153, 146, 218, 205, 42, 78, 62, 46, 78, 25, 350, 59, 38, 58, 265, 162, 222, 208, 215, 40},   // pine coast
};

// ... and in lightness and chroma: the middle tone of the same ramps (fallen
// leaves: the middle of their three ramps, gold, rust and brown). See
// stuff_light; archetypes_generated checks the table against the materials.
const double kStuffLight[2][kStuffs] = {
    //  grass  moss  water white earth sand  stone  wood straw brick bloom litter dye  glow  gloom  leaf  snow  ice  metal rust
    {0.660, 0.570, 0.620, 0.930, 0.560, 0.840, 0.665, 0.640, 0.740, 0.560, 0.700, 0.627, 0.500, 0.700, 0.285, 0.510, 0.915, 0.800, 0.600, 0.640},  // temperate
    {0.610, 0.540, 0.560, 0.930, 0.500, 0.800, 0.640, 0.550, 0.660, 0.500, 0.700, 0.627, 0.560, 0.715, 0.260, 0.480, 0.905, 0.790, 0.600, 0.640},  // pine coast
};
const double kStuffChroma[2][kStuffs] = {
    {0.150, 0.125, 0.115, 0.030, 0.075, 0.075, 0.018, 0.095, 0.095, 0.120, 0.150, 0.123, 0.135, 0.185, 0.022, 0.130, 0.012, 0.052, 0.014, 0.115},  // temperate
    {0.115, 0.095, 0.100, 0.030, 0.060, 0.065, 0.030, 0.085, 0.060, 0.100, 0.150, 0.123, 0.110, 0.180, 0.022, 0.105, 0.014, 0.046, 0.014, 0.115},  // pine coast
};

const char* const kWorlds[2] = {"temperate", "pine coast"};

// ------------------------------------------------------------- numbers --

enum class Number { ok, bad, infinite };

// A number of the text: the whole of `token`, read without the locale.
Number read_double(std::string_view token, double& out) {
    std::string_view t = token;
    if (!t.empty() && t[0] == '+') t.remove_prefix(1);
    if (t.empty() || t[0] == '+') return Number::bad;
    double v = 0;
    const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), v);
    if (end != t.data() + t.size()) return Number::bad;
    if (ec == std::errc::result_out_of_range) return Number::infinite;
    if (ec != std::errc()) return Number::bad;
    if (!std::isfinite(v)) return Number::infinite;
    out = v == 0 ? 0.0 : v;  // (no minus zero)
    return Number::ok;
}

bool read_int(std::string_view token, int& out) {
    std::string_view t = token;
    if (!t.empty() && t[0] == '+') t.remove_prefix(1);
    if (t.empty() || t[0] == '+') return false;
    int v = 0;
    const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), v);
    if (ec != std::errc() || end != t.data() + t.size()) return false;
    out = v;
    return true;
}

// The shortest text that reads back as the same double.
std::string number_text(double v) {
    char buf[64];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

// ---------------------------------------------------------------- words --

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

std::string joined(const std::vector<std::string_view>& words, std::size_t from, std::size_t to) {
    std::string s;
    for (std::size_t k = from; k < to && k < words.size(); ++k) s += (s.empty() ? "" : " ") + std::string(words[k]);
    return s;
}

std::string_view trimmed(std::string_view s) {
    const std::size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string_view::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

// A name: small letters, digits, - and _, from a letter on; a biome's may
// have single spaces between such words.
bool good_name(std::string_view name, bool spaces) {
    if (name.empty() || name.size() > 48 || name[0] < 'a' || name[0] > 'z') return false;
    for (std::size_t k = 0; k < name.size(); ++k) {
        const char c = name[k];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') continue;
        if (c == ' ' && spaces && k + 1 < name.size() && name[k + 1] != ' ') continue;
        return false;
    }
    return true;
}

// "an archetype", "a biome"
std::string an(const std::string& word) { return (word.empty() || std::string("aeiou").find(word[0]) == std::string::npos ? "a " : "an ") + word; }

std::string list_of(const std::vector<std::string>& names) {
    std::string s;
    for (const std::string& n : names) s += (s.empty() ? "" : ", ") + n;
    return s;
}

std::string stuff_list() {
    std::string s;
    for (const char* n : kStuffNames) s += (s.empty() ? "" : ", ") + std::string(n);
    return s;
}

std::string knob_list() {
    std::string s;
    for (const KnobInfo& k : knob_info()) s += (s.empty() ? "" : ", ") + std::string(k.name);
    return s;
}

int kind_index(std::string_view kind) {
    const std::vector<std::string>& all = detail_kinds();
    for (std::size_t k = 0; k < all.size(); ++k)
        if (all[k] == kind) return static_cast<int>(k);
    return -1;
}

// -------------------------------------------------------------- writing --

std::string part_text(const char* key, double times, double plus) {
    if (times == 1 && plus == 0) return "";
    std::string s = std::string(" ") + key;
    if (times != 1) s += " times " + number_text(times);
    if (plus > 0) s += " plus " + number_text(plus);
    else if (plus < 0) s += " minus " + number_text(-plus);
    return s;
}

std::string stuff_line(int stuff, const StuffShift& sh) {
    std::string s = kStuffNames[stuff];
    if (sh.turn) s += " hue " + number_text(sh.hue);
    if (sh.from_set) s += " from " + number_text(sh.from);
    if (sh.spread != 1) s += " spread " + number_text(sh.spread);
    s += part_text("light", sh.light_times, sh.light_plus);
    s += part_text("chroma", sh.chroma_times, sh.chroma_plus);
    if (sh.tint != 0) s += " tint " + number_text(sh.tint) + " toward " + number_text(sh.tint_hue);
    if (sh.contrast != 1) s += " contrast " + number_text(sh.contrast);
    return s;
}

std::string sky_text(const SkyColour& c) {
    if (c.lch) return number_text(c.L) + " " + number_text(c.C) + " " + number_text(c.H);
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%06X", static_cast<unsigned>(c.rgb & 0xFFFFFFu));
    return buf;
}

// A shift as it is kept: what does nothing is left out, so that two shifts
// that do the same are equal.
StuffShift settled(StuffShift sh) {
    if (!sh.turn) sh.hue = 0;
    if (!sh.turn && sh.spread == 1) {
        sh.from_set = false;
        sh.from = 0;
    }
    if (!sh.from_set) sh.from = 0;
    if (sh.tint == 0) sh.tint_hue = 0;
    return sh;
}

// ------------------------------------------------------- the registry ----

struct BiomeEntry {
    BiomeRecord record;
    Biome biome{};
    Look look;
};

Shift shift_of(const StuffShift& sh, int world, int stuff) {
    Shift s;
    if (sh.turn || sh.spread != 1) {
        const double middle = sh.from_set ? sh.from : stuff_hue(world, stuff);
        s.from = middle;
        s.to = sh.turn ? sh.hue : middle;
        s.spread = sh.spread;
    }
    s.kL = sh.light_times;
    s.dL = sh.light_plus;
    s.kC = sh.chroma_times;
    s.dC = sh.chroma_plus;
    s.tint = sh.tint;
    s.tint_hue = sh.tint_hue;
    s.contrast = sh.contrast;
    return s;
}

// Fills an entry from its own record (whose strings it points into).
void compile(BiomeEntry& e) {
    const BiomeRecord& r = e.record;
    e.biome = Biome{r.name.c_str(), r.note.c_str(), std::clamp(r.world, 0, 1), r.sky_high.rgba(), r.sky_low.rgba(), r.snow, r.lamps};
    e.look.biome = &e.biome;
    for (int k = 0; k < kStuffs; ++k) e.look.stuff[static_cast<std::size_t>(k)] = shift_of(r.shift[static_cast<std::size_t>(k)], e.biome.world, k);
    e.look.plenty.clear();
    for (const Habit& h : r.plenty) e.look.plenty.push_back(Plenty{h.kind.c_str(), h.times, h.wider});
}

struct Registry {
    // the built-in biomes: made once, never changed, read without the lock
    std::vector<std::unique_ptr<BiomeEntry>> builtin;
    std::vector<Biome> builtin_list;
    std::vector<Look> builtin_looks;
    // the others, numbered on from the built-in ones
    std::mutex lock;
    std::vector<std::unique_ptr<BiomeEntry>> custom;
    std::map<std::string, int> by_text;  // canonical text -> number

    Registry() {
        const Records& r = builtin_records();
        for (const BiomeRecord& b : r.biomes) {
            auto e = std::make_unique<BiomeEntry>();
            e->record = b;
            compile(*e);
            builtin.push_back(std::move(e));
        }
        // the list that builtin_biomes() gives, and the looks that point into it
        for (const auto& e : builtin) builtin_list.push_back(e->biome);
        for (std::size_t k = 0; k < builtin.size(); ++k) {
            builtin_looks.push_back(builtin[k]->look);
            builtin_looks.back().biome = &builtin_list[k];
            by_text[write_record(builtin[k]->record)] = static_cast<int>(k);
        }
    }
};

Registry& registry() {
    static Registry r;
    return r;
}

// ------------------------------------------------------------ the reader --

const char* const kBiomeKeys = "note, like, world, sky, plenty, grows, snowfall, lamps, end, or a stuff";

}  // namespace

// ---------------------------------------------------- stuffs and worlds --

const char* stuff_name(int stuff) { return stuff >= 0 && stuff < kStuffs ? kStuffNames[stuff] : nullptr; }

int find_stuff(std::string_view name) {
    for (int k = 0; k < kStuffs; ++k)
        if (name == kStuffNames[k]) return k;
    return -1;
}

const char* world_name(int world) { return kWorlds[std::clamp(world, 0, 1)]; }

int find_world(std::string_view name) {
    for (int k = 0; k < 2; ++k)
        if (name == kWorlds[k]) return k;
    return -1;
}

double stuff_hue(int world, int stuff) { return kStuffHue[std::clamp(world, 0, 1)][std::clamp(stuff, 0, kStuffs - 1)]; }
double stuff_light(int world, int stuff) { return kStuffLight[std::clamp(world, 0, 1)][std::clamp(stuff, 0, kStuffs - 1)]; }
double stuff_chroma(int world, int stuff) { return kStuffChroma[std::clamp(world, 0, 1)][std::clamp(stuff, 0, kStuffs - 1)]; }

uint32_t SkyColour::rgba() const {
    if (lch) return tiles::lch(L, C, H);
    return 0xFF000000u | ((rgb >> 16) & 0xFFu) | (rgb & 0xFF00u) | ((rgb & 0xFFu) << 16);
}

// ---------------------------------------------------------------- records --

const BiomeRecord* Records::biome(std::string_view name) const {
    for (const BiomeRecord& r : biomes)
        if (r.name == name) return &r;
    return nullptr;
}

const ArchetypeRecord* Records::archetype(std::string_view name) const {
    for (const ArchetypeRecord& r : archetypes)
        if (r.name == name) return &r;
    return nullptr;
}

const AxisRecord* Records::axis(std::string_view name) const {
    for (const AxisRecord& r : axes)
        if (r.name == name) return &r;
    return nullptr;
}

std::string write_record(const BiomeRecord& r) {
    std::string s = "define biome " + r.name + "\n";
    if (!r.note.empty()) s += "note " + r.note + "\n";
    s += std::string("world ") + world_name(r.world) + "\n";
    s += "sky " + sky_text(r.sky_high) + "  " + sky_text(r.sky_low) + "\n";
    for (int k = 0; k < kStuffs; ++k)
        if (!r.shift[static_cast<std::size_t>(k)].none()) s += stuff_line(k, r.shift[static_cast<std::size_t>(k)]) + "\n";
    // (in the order of the kinds, as the reader keeps them)
    std::vector<Habit> plenty = r.plenty;
    std::stable_sort(plenty.begin(), plenty.end(), [](const Habit& a, const Habit& b) { return kind_index(a.kind) < kind_index(b.kind); });
    for (const Habit& h : plenty) {
        s += "plenty " + h.kind + " " + number_text(h.times);
        if (h.wider != 0) s += " " + std::to_string(h.wider);
        s += "\n";
    }
    if (r.snow) s += "snowfall on\n";
    if (r.lamps) s += "lamps lit\n";
    // the plants it grows (their records are written before it: see write_records)
    for (const Grows& g : r.grows) s += "grows " + g.plant + (g.share != 1 ? " " + number_text(g.share) : "") + "\n";
    return s + "end\n";
}

std::string write_record(const ArchetypeRecord& r) {
    std::string s = "define archetype " + r.name + "\n";
    if (!r.note.empty()) s += "note " + r.note + "\n";
    // (in the order of the knobs, as the reader keeps them)
    std::vector<KnobTurn> turns = r.turns;
    std::stable_sort(turns.begin(), turns.end(), [](const KnobTurn& a, const KnobTurn& b) { return a.knob < b.knob; });
    for (const KnobTurn& t : turns)
        if (t.knob >= 0 && t.knob < kKnobs) s += std::string(knob_info()[static_cast<std::size_t>(t.knob)].name) + " " + number_text(t.value) + "\n";
    return s + "end\n";
}

std::string write_record(const AxisRecord& r) { return "define axis " + r.name + " " + r.first + " " + r.second + "\n"; }

std::string write_records(const Records& r) {
    std::string s;
    // the plants first: a biome that grows one of them reads it as defined; with those that only a biome carries
    {
        std::vector<const PlantRecord*> plants;
        const auto take = [&](const PlantRecord& p) {
            for (const PlantRecord* have : plants)
                if (have->name == p.name) return;
            plants.push_back(&p);
        };
        for (const PlantRecord& p : r.plants) take(p);
        for (const BiomeRecord& b : r.biomes)
            for (const PlantRecord& p : b.plants) take(p);
        for (const PlantRecord* p : plants) s += (s.empty() ? "" : "\n") + write_record(*p);
    }
    for (const BiomeRecord& b : r.biomes) s += (s.empty() ? "" : "\n") + write_record(b);
    for (const ArchetypeRecord& a : r.archetypes) s += (s.empty() ? "" : "\n") + write_record(a);
    if (!r.axes.empty()) s += s.empty() ? "" : "\n";
    for (const AxisRecord& x : r.axes) s += write_record(x);
    // things and crafts (see craft.hpp)
    for (const ObjectRecord& o : r.objects) s += (s.empty() ? "" : "\n") + write_record(o);
    for (const CraftRecord& c : r.crafts) s += (s.empty() ? "" : "\n") + write_record(c);
    // (the architectures: see architecture.cpp)
    for (const ArchitectureRecord& a : r.architectures) s += (s.empty() ? "" : "\n") + write_record(a);
    return s;
}

// ------------------------------------------------------------ the reader --

struct RecordReader::Impl {
    const Records* known = nullptr;
    bool builtin = false;  // reading the built-in records themselves: nothing else is known yet
    Records out;
    // the record being read
    enum Kind { kNone, kBiome, kArchetype } kind = kNone;
    int start = 0;     // the line of its define
    int own = 0;       // how many of its own lines have been read (`like` comes first)
    bool world_set = false, sky_set = false;
    std::map<std::string, int> said;  // what its own lines have said, and on which line
    BiomeRecord biome;
    ArchetypeRecord archetype;
    // where each record is defined, and the axes to check at the end
    std::map<std::string, int> biome_at, archetype_at, axis_at;
    // things and crafts: their lines are read by a reader of their own (see craft.hpp)
    CraftReader craft;
    // an architecture being read (its lines are read by ArchitectureReader: see architecture.cpp), and where each is defined
    ArchitectureReader architecture;
    std::map<std::string, int> architecture_at;

    bool fail(int line, const std::string& why, std::string& error) const {
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    }

    // ---- plants (see flora.hpp): a record of a plant is open apart from the others, and its lines are read by
    // flora.cpp
    bool plant_open = false;
    PlantRecord plant;
    flora_detail::PlantLines plant_said;
    std::map<std::string, int> plant_at;
    const PlantRecord* known_plant(std::string_view name) const {
        if (const PlantRecord* r = out.plant(name)) return r;
        if (known)
            if (const PlantRecord* r = known->plant(name)) return r;
        return find_plant_record(name);
    }
    bool plant_line(int line, std::string_view text, const std::vector<std::string_view>& w, std::string& error);
    bool grows_line(int line, const std::vector<std::string_view>& w, std::string& error);

    // A record that the text may refer to by name: its own, those known, the built-in ones, those of the generator.
    const BiomeRecord* known_biome(std::string_view name) const {
        if (const BiomeRecord* r = out.biome(name)) return r;
        if (known)
            if (const BiomeRecord* r = known->biome(name)) return r;
        return builtin ? nullptr : find_biome_record(name);
    }
    const ArchetypeRecord* known_archetype(std::string_view name) const {
        if (const ArchetypeRecord* r = out.archetype(name)) return r;
        if (known)
            if (const ArchetypeRecord* r = known->archetype(name)) return r;
        return builtin ? nullptr : find_archetype_record(name);
    }

    // A record that takes a name of the generator: false, and why, unless it is the generator's own record of
    // that name (as --print writes it), which adds nothing.
    template <class R>
    bool generators(const R& r, const R* own, const std::string& kind_name, bool& add, std::string& error) const {
        if (!generator_name(r.name)) return true;
        if (own && *own == r) {
            add = false;
            return true;
        }
        return fail(start, "'" + r.name + "' is a name of the generator (generated-N is the " + kind_name + " that seed N makes): " + an(kind_name) +
                               " of your own needs a name of its own",
                    error);
    }

    // Says (once) what a line of the record says; false if it has said so already.
    bool say(const std::string& what, int line, std::string& error) {
        const auto [it, fresh] = said.emplace(what, line);
        if (!fresh) return fail(line, "this " + std::string(kind == kBiome ? "biome" : "archetype") + " says " + what + " twice (lines " + std::to_string(it->second) + " and " + std::to_string(line) + ")", error);
        return true;
    }

    // Whether a finished record of a name may join the others: false, and why, if its name is taken by another record.
    template <class R>
    bool may_join(const R& r, const std::string& kind_name, const std::vector<R>& mine, const std::vector<R>* theirs, const std::vector<R>* builtins, std::map<std::string, int>& at, int line,
                  bool& add, std::string& error) {
        add = true;
        if (builtins)
            for (const R& b : *builtins)
                if (b.name == r.name) {
                    // (a copy of a built-in record, as --print writes it, is that record: nothing to add)
                    if (b == r) {
                        add = false;
                        return true;
                    }
                    return fail(line, "'" + r.name + "' is the name of a built-in " + kind_name + ": " + an(kind_name) + " of your own needs a name of its own", error);
                }
        for (const R& m : mine)
            if (m.name == r.name) {
                if (m == r) {
                    add = false;
                    return true;
                }
                return fail(line, "the " + kind_name + " '" + r.name + "' is defined twice, differently (lines " + std::to_string(at[r.name]) + " and " + std::to_string(line) + ")", error);
            }
        if (theirs)
            for (const R& m : *theirs)
                if (m.name == r.name && !(m == r))
                    return fail(line, an(kind_name) + " called '" + r.name + "' is known already, and it is another: two records of one name must be the same", error);
        at[r.name] = line;
        return true;
    }

    bool start_record(int line, const std::vector<std::string_view>& w, std::string& error) {
        if (w.size() >= 2 && w[1] == "architecture") {
            // (an architecture: see architecture_line below)
            std::string why;
            start = line;
            if (w.size() < 3) return fail(line, "an architecture starts with `define architecture NAME`", error);
            return architecture.begin(line, joined(w, 2, w.size()), why) || fail(line, why, error);
        }
        if (w.size() < 3) return fail(line, "a record starts with `define biome NAME`, `define archetype NAME` or `define axis NAME FIRST SECOND`", error);
        said.clear();
        own = 0;
        world_set = sky_set = false;
        start = line;
        if (w[1] == "biome") {
            const std::string name = joined(w, 2, w.size());
            if (!good_name(name, true)) return fail(line, "'" + name + "' is not a name for a biome: small letters, digits, - and _, single spaces between words", error);
            biome = BiomeRecord{};
            biome.name = name;
            kind = kBiome;
            return true;
        }
        if (w[1] == "archetype") {
            if (w.size() != 3 || !good_name(w[2], false))
                return fail(line, "'" + joined(w, 2, w.size()) + "' is not a name for an archetype: one word of small letters, digits, - and _", error);
            archetype = ArchetypeRecord{};
            archetype.name = std::string(w[2]);
            kind = kArchetype;
            return true;
        }
        if (w[1] == "axis") {
            if (w.size() != 5) return fail(line, "an axis is one line: `define axis NAME FIRST SECOND`, its name and its two archetypes", error);
            for (std::size_t k = 2; k < 5; ++k)
                if (!good_name(w[k], false)) return fail(line, "'" + std::string(w[k]) + "' is not a name: one word of small letters, digits, - and _", error);
            if (w[3] == w[4]) return fail(line, "the two ends of an axis are two archetypes, and '" + std::string(w[3]) + "' is one", error);
            AxisRecord x{std::string(w[2]), std::string(w[3]), std::string(w[4])};
            bool add = true;
            if (!may_join(x, "axis", out.axes, known ? &known->axes : nullptr, builtin ? nullptr : &builtin_records().axes, axis_at, line, add, error)) return false;
            if (add) out.axes.push_back(x);
            return true;
        }
        // things and crafts (see craft.hpp)
        if (w[1] == "object" || w[1] == "craft") return craft.start(line, w, error);
        return fail(line, "'" + std::string(w[1]) + "' is not a kind of record: define biome, define archetype, define axis, define plant, define architecture, define object or define craft", error);
    }

    bool number(int line, const std::vector<std::string_view>& w, std::size_t at, const std::string& what, double& v, std::string& error) const {
        if (at >= w.size()) return fail(line, what + " wants a number", error);
        const Number n = read_double(w[at], v);
        if (n == Number::bad) return fail(line, "'" + std::string(w[at]) + "' is not a number (" + what + ")", error);
        if (n == Number::infinite) return fail(line, "'" + std::string(w[at]) + "' is not a finite number (" + what + ")", error);
        return true;
    }

    // light or chroma: [times K] [plus D | minus D], one of them at least
    bool scale(int line, const std::vector<std::string_view>& w, std::size_t& at, const std::string& what, double& times, double& plus, std::string& error) const {
        bool any = false, has_times = false, has_plus = false;
        while (at < w.size()) {
            const std::string_view part = w[at];
            if (part == "times" && !has_times) {
                if (!number(line, w, at + 1, what + " times", times, error)) return false;
                if (times <= 0) return fail(line, what + " times " + number_text(times) + ": a factor is above 0", error);
                has_times = true;
            } else if ((part == "plus" || part == "minus") && !has_plus) {
                if (!number(line, w, at + 1, what + " " + std::string(part), plus, error)) return false;
                if (part == "minus") plus = plus == 0 ? 0.0 : -plus;
                has_plus = true;
            } else
                break;
            any = true;
            at += 2;
        }
        if (!any) return fail(line, what + " says `times K`, then `plus D` or `minus D`, or one of them: " + what + " times 1.2 minus 0.05", error);
        return true;
    }

    bool stuff_line(int line, int stuff, const std::vector<std::string_view>& w, std::string& error) {
        StuffShift sh;
        std::map<std::string_view, bool> seen;
        for (std::size_t at = 1; at < w.size();) {
            const std::string_view key = w[at];
            if (seen[key]) return fail(line, std::string(key) + " is said twice for the " + kStuffNames[stuff], error);
            seen[key] = true;
            if (key == "hue") {
                if (!number(line, w, at + 1, "hue", sh.hue, error)) return false;
                sh.turn = true;
                at += 2;
            } else if (key == "from") {
                if (!number(line, w, at + 1, "from", sh.from, error)) return false;
                sh.from_set = true;
                at += 2;
            } else if (key == "spread") {
                if (!number(line, w, at + 1, "spread", sh.spread, error)) return false;
                at += 2;
            } else if (key == "light" || key == "chroma") {
                ++at;
                if (!scale(line, w, at, std::string(key), key == "light" ? sh.light_times : sh.chroma_times, key == "light" ? sh.light_plus : sh.chroma_plus, error)) return false;
            } else if (key == "tint") {
                if (!number(line, w, at + 1, "tint", sh.tint, error)) return false;
                if (sh.tint < 0) return fail(line, "tint " + number_text(sh.tint) + ": a tint is so much chroma, 0 or more", error);
                if (at + 2 >= w.size() || w[at + 2] != "toward") return fail(line, "a tint says how much and toward which hue: tint 0.02 toward 250", error);
                if (!number(line, w, at + 3, "tint toward", sh.tint_hue, error)) return false;
                at += 4;
            } else if (key == "contrast") {
                if (!number(line, w, at + 1, "contrast", sh.contrast, error)) return false;
                if (sh.contrast <= 0) return fail(line, "contrast " + number_text(sh.contrast) + ": a factor is above 0", error);
                at += 2;
            } else {
                return fail(line, "'" + std::string(key) + "' is not something a line of a stuff says (hue, from, spread, light, chroma, tint, contrast)", error);
            }
        }
        biome.shift[static_cast<std::size_t>(stuff)] = settled(sh);
        return true;
    }

    bool sky(int line, const std::vector<std::string_view>& w, std::string& error) {
        SkyColour c[2];
        std::size_t at = 1;
        const std::string how = "the sky is two colours, high up and low down, each #RRGGBB or lightness, chroma and hue: sky #84B8E4 #BCDEF0, or sky 0.78 0.055 240  0.92 0.045 85";
        for (SkyColour& col : c) {
            if (at >= w.size()) return fail(line, how, error);
            if (w[at][0] == '#') {
                const std::string_view hex = w[at].substr(1);
                unsigned v = 0;
                const auto [end, ec] = std::from_chars(hex.data(), hex.data() + hex.size(), v, 16);
                if (hex.size() != 6 || ec != std::errc() || end != hex.data() + hex.size()) return fail(line, "'" + std::string(w[at]) + "' is not a colour #RRGGBB", error);
                col.lch = false;
                col.rgb = v;
                ++at;
            } else {
                col.lch = true;
                if (at + 3 > w.size()) return fail(line, how, error);
                if (!number(line, w, at, "the lightness of the sky", col.L, error) || !number(line, w, at + 1, "the chroma of the sky", col.C, error) ||
                    !number(line, w, at + 2, "the hue of the sky", col.H, error))
                    return false;
                if (col.L < 0 || col.L > 1 || col.C < 0 || col.C > 0.5) return fail(line, "a colour of the sky has a lightness of 0 to 1 and a chroma of 0 to 0.5", error);
                at += 3;
            }
        }
        if (at != w.size()) return fail(line, how, error);
        biome.sky_high = c[0];
        biome.sky_low = c[1];
        sky_set = true;
        return true;
    }

    bool plenty(int line, const std::vector<std::string_view>& w, std::string& error) {
        std::size_t first = 1;
        double scratch = 0;
        while (first < w.size() && read_double(w[first], scratch) == Number::bad) ++first;
        const std::string kind = joined(w, 1, first);
        if (kind.empty() || first >= w.size()) return fail(line, "plenty says a kind of thing and how many times as much of it: plenty mushrooms 2.5, or plenty leaves 4 450 with drifts 450 wider", error);
        if (kind_index(kind) < 0 && !known_plant(kind))
            return fail(line, "no kind of thing called '" + kind + "' (there are: " + list_of(detail_kinds()) + "; and the plants: " + flora_detail::plant_list() + ", generated-N, and your own)", error);
        Habit h;
        h.kind = kind;
        if (!number(line, w, first, "plenty of " + kind, h.times, error)) return false;
        if (h.times < 0) return fail(line, "plenty of " + kind + " " + number_text(h.times) + ": 0 or more times as much", error);
        if (first + 1 < w.size()) {
            if (!read_int(w[first + 1], h.wider) || h.wider < -1024 || h.wider > 1024)
                return fail(line, "'" + std::string(w[first + 1]) + "': how much wider the drifts are is a whole number from -1024 to 1024", error);
        }
        if (first + 2 < w.size()) return fail(line, "plenty says a kind, how many times as much, and how much wider its drifts are, and no more", error);
        if (!say("plenty of " + kind, line, error)) return false;
        std::vector<Habit>& all = biome.plenty;
        all.erase(std::remove_if(all.begin(), all.end(), [&](const Habit& o) { return o.kind == kind; }), all.end());
        all.push_back(h);
        std::stable_sort(all.begin(), all.end(), [](const Habit& a, const Habit& b) { return kind_index(a.kind) < kind_index(b.kind); });
        return true;
    }

    bool like(int line, std::string_view name, std::string& error) {
        if (own > 0) return fail(line, "`like` comes first in a record, right after its define: it starts the record as a copy, which the lines after it change", error);
        if (kind == kBiome) {
            const BiomeRecord* r = known_biome(name);
            if (!r) return fail(line, "like " + std::string(name) + ": there is no biome called '" + std::string(name) + "'", error);
            const std::string me = biome.name;
            biome = *r;
            biome.name = me;
            world_set = sky_set = true;
        } else {
            const ArchetypeRecord* r = known_archetype(name);
            if (!r) return fail(line, "like " + std::string(name) + ": there is no archetype called '" + std::string(name) + "'", error);
            const std::string me = archetype.name;
            archetype = *r;
            archetype.name = me;
        }
        return true;
    }

    bool biome_line(int line, std::string_view text, const std::vector<std::string_view>& w, std::string& error) {
        const std::string_view key = w[0];
        if (key == "like") {
            if (!like(line, trimmed(text.substr(text.find("like") + 4)), error)) return false;
        } else if (key == "note") {
            if (!say("its note", line, error)) return false;
            biome.note = std::string(trimmed(text.substr(text.find("note") + 4)));
        } else if (key == "world") {
            const std::string name = joined(w, 1, w.size());
            const int world = find_world(name);
            if (world < 0) return fail(line, "'" + name + "' is not a world (there are: temperate, pine coast)", error);
            if (!say("its world", line, error)) return false;
            biome.world = world;
            world_set = true;
        } else if (key == "sky") {
            if (!say("its sky", line, error) || !sky(line, w, error)) return false;
        } else if (key == "plenty") {
            if (!plenty(line, w, error)) return false;
        } else if (key == "snowfall") {
            if (w.size() != 2 || (w[1] != "on" && w[1] != "off")) return fail(line, "snowfall on, or snowfall off: whether snow lies on roofs, walls, objects and poles", error);
            if (!say("whether snow lies", line, error)) return false;
            biome.snow = w[1] == "on";
        } else if (key == "grows") {
            if (!grows_line(line, w, error)) return false;
        } else if (key == "lamps") {
            if (w.size() != 2 || (w[1] != "lit" && w[1] != "out")) return fail(line, "lamps lit, or lamps out: whether windows, lamps and screens are lit, as at dusk", error);
            if (!say("whether its lamps are lit", line, error)) return false;
            biome.lamps = w[1] == "lit";
        } else {
            const int stuff = find_stuff(key);
            if (stuff < 0) return fail(line, "'" + std::string(key) + "' is not something a biome says (" + kBiomeKeys + ": " + stuff_list() + ")", error);
            if (!say("what becomes of the " + std::string(key), line, error) || !stuff_line(line, stuff, w, error)) return false;
        }
        ++own;
        return true;
    }

    bool archetype_line(int line, std::string_view text, const std::vector<std::string_view>& w, std::string& error) {
        const std::string_view key = w[0];
        if (key == "like") {
            if (!like(line, trimmed(text.substr(text.find("like") + 4)), error)) return false;
        } else if (key == "note") {
            if (!say("its note", line, error)) return false;
            archetype.note = std::string(trimmed(text.substr(text.find("note") + 4)));
        } else {
            const int knob = find_knob(key);
            if (knob < 0) return fail(line, "'" + std::string(key) + "' is not something an archetype says (note, like, end, or a knob: " + knob_list() + ")", error);
            if (w.size() != 2) return fail(line, "a line of a knob says the knob and where the archetype turns it: " + std::string(key) + " 1.2", error);
            const KnobInfo& info = knob_info()[static_cast<std::size_t>(knob)];
            double v = 0;
            if (!number(line, w, 1, std::string(key), v, error)) return false;
            if (info.times && v <= 0) return fail(line, std::string(key) + " " + number_text(v) + ": this knob scales, and a factor is above 0", error);
            if (!say(std::string(key), line, error)) return false;
            std::vector<KnobTurn>& turns = archetype.turns;
            turns.erase(std::remove_if(turns.begin(), turns.end(), [&](const KnobTurn& t) { return t.knob == knob; }), turns.end());
            turns.push_back({knob, v});
            std::sort(turns.begin(), turns.end(), [](const KnobTurn& a, const KnobTurn& b) { return a.knob < b.knob; });
        }
        ++own;
        return true;
    }

    bool end_record(std::string& error) {
        bool add = true;
        uint64_t seed = 0;
        if (kind == kBiome) {
            if (!world_set) return fail(start, "the biome '" + biome.name + "' says no world: `world temperate` or `world pine coast`", error);
            if (!sky_set) {
                // the sky of its world
                const BiomeRecord* w = builtin ? out.biome(kWorlds[biome.world]) : &builtin_records().biomes[static_cast<std::size_t>(biome.world)];
                if (!w) return fail(start, "the biome '" + biome.name + "' says no sky", error);
                biome.sky_high = w->sky_high;
                biome.sky_low = w->sky_low;
            }
            const bool numbered = !builtin && biome.name != "generated" && generated_seed(biome.name, 0, seed);
            if (!builtin && !generators(biome, numbered ? &generated_biome(seed) : nullptr, "biome", add, error)) return false;
            if (add && !may_join(biome, "biome", out.biomes, known ? &known->biomes : nullptr, builtin ? nullptr : &builtin_records().biomes, biome_at, start, add, error))
                return false;
            if (add) out.biomes.push_back(biome);
        } else {
            const bool numbered = !builtin && archetype.name != "generated" && generated_seed(archetype.name, 0, seed);
            if (!builtin && !generators(archetype, numbered ? &generated_archetype(seed) : nullptr, "archetype", add, error)) return false;
            if (add && !may_join(archetype, "archetype", out.archetypes, known ? &known->archetypes : nullptr, builtin ? nullptr : &builtin_records().archetypes, archetype_at,
                                 start, add, error))
                return false;
            if (add) out.archetypes.push_back(archetype);
        }
        kind = kNone;
        return true;
    }

    // A line of an architecture that is open, to its `end`: then the record joins the others as a biome does.
    bool architecture_line(int number, std::string_view text, const std::vector<std::string_view>& w, std::string& error) {
        std::string why;
        if (w[0] == "define")
            return fail(number, "the architecture '" + architecture.record.name + "' (line " + std::to_string(architecture.start) + ") has no end: a record ends with a line that says `end`",
                        error);
        if (w[0] != "end") {
            const auto find = [&](std::string_view name) -> const ArchitectureRecord* {
                if (const ArchitectureRecord* r = out.architecture(name)) return r;
                if (known)
                    if (const ArchitectureRecord* r = known->architecture(name)) return r;
                return find_architecture_record(name);
            };
            return architecture.line(number, text, w, find, why) || fail(number, why, error);
        }
        if (w.size() != 1) return fail(number, "`end` stands alone on its line", error);
        int at = architecture.start;
        if (!architecture.end(why, at)) return fail(at, why, error);
        const ArchitectureRecord& r = architecture.record;
        bool add = true;
        uint64_t seed = 0;
        const bool numbered = r.name != "generated" && generated_seed(r.name, 0, seed);
        if (!generators(r, numbered ? &generated_architecture(seed) : nullptr, "architecture", add, error)) return false;
        if (add && !may_join(r, "architecture", out.architectures, known ? &known->architectures : nullptr, &builtin_architectures(), architecture_at, start, add, error)) return false;
        if (add) out.architectures.push_back(r);
        return true;
    }

    bool line(int number, std::string_view raw, std::string& error) {
        const std::string_view text = trimmed(raw);
        if (text.empty() || text[0] == '#') return true;
        const std::vector<std::string_view> w = words_of(text);
        // a thing or a craft that is open takes the line (see craft.hpp)
        if (craft.open()) return craft.line(number, text, out, known, builtin, error);
        if (architecture.open) return architecture_line(number, text, w, error);
        // (a plant: see flora.hpp)
        if (plant_open || (kind == kNone && w[0] == "define" && w.size() >= 2 && w[1] == "plant")) return plant_line(number, text, w, error);
        if (w[0] == "define") {
            if (kind != kNone)
                return fail(number, "the " + std::string(kind == kBiome ? "biome '" + biome.name : "archetype '" + archetype.name) + "' (line " + std::to_string(start) +
                                        ") has no end: a record ends with a line that says `end`",
                            error);
            return start_record(number, w, error);
        }
        if (kind == kNone) return fail(number, "'" + std::string(w[0]) + "' is outside a record: records start with `define`", error);
        if (w[0] == "end") {
            if (w.size() != 1) return fail(number, "`end` stands alone on its line", error);
            return end_record(error);
        }
        return kind == kBiome ? biome_line(number, text, w, error) : archetype_line(number, text, w, error);
    }

    bool finish(std::string& error) {
        if (plant_open) return fail(start, "the plant '" + plant.name + "' has no end: a record ends with a line that says `end`", error);
        if (craft.open()) {
            error = craft.unfinished();
            return false;
        }
        if (architecture.open)
            return fail(architecture.start, "the architecture '" + architecture.record.name + "' has no end: a record ends with a line that says `end`", error);
        if (kind != kNone)
            return fail(start, "the " + std::string(kind == kBiome ? "biome '" + biome.name : "archetype '" + archetype.name) + "' has no end: a record ends with a line that says `end`",
                        error);
        for (const AxisRecord& x : out.axes)
            for (const std::string& side : {x.first, x.second})
                if (!known_archetype(side)) return fail(axis_at[x.name], "the axis '" + x.name + "' says '" + side + "', and there is no archetype of that name", error);
        return true;
    }
};

// A line of a plant record: its define, its `like`, its `end`, or one of the lines that flora.cpp reads.
bool RecordReader::Impl::plant_line(int line, std::string_view text, const std::vector<std::string_view>& w, std::string& error) {
    if (w[0] == "define") {
        if (plant_open) return fail(line, "the plant '" + plant.name + "' (line " + std::to_string(start) + ") has no end: a record ends with a line that says `end`", error);
        const std::string name = joined(w, 2, w.size());
        if (!good_name(name, true)) return fail(line, "'" + name + "' is not a name for a plant: small letters, digits, - and _, single spaces between words", error);
        plant = PlantRecord{};
        plant.name = name;
        plant_said = {};
        plant_open = true;
        start = line;
        own = 0;
        return true;
    }
    if (w[0] == "end") {
        if (w.size() != 1) return fail(line, "`end` stands alone on its line", error);
        plant_open = false;
        const std::string fault = plant_fit(plant);  // (too large: set to the largest there may be)
        if (!fault.empty()) return fail(start, "the plant '" + plant.name + "': " + fault, error);
        bool add = true;
        uint64_t seed = 0;
        const bool numbered = plant.name != "generated" && generated_seed(plant.name, 0, seed);
        if (!generators(plant, numbered ? &generated_plant(seed) : nullptr, "plant", add, error)) return false;
        if (add && !may_join(plant, "plant", out.plants, known ? &known->plants : nullptr, &builtin_plants(), plant_at, start, add, error)) return false;
        if (add) out.plants.push_back(plant);
        return true;
    }
    if (w[0] == "like") {
        if (own > 0) return fail(line, "`like` comes first in a record, right after its define: it starts the record as a copy, which the lines after it change", error);
        const std::string_view name = trimmed(text.substr(text.find("like") + 4));
        const PlantRecord* r = known_plant(name);
        if (!r) return fail(line, "like " + std::string(name) + ": there is no plant called '" + std::string(name) + "'", error);
        const std::string me = plant.name;
        plant = *r;
        plant.name = me;
        ++own;
        return true;
    }
    std::string why;
    if (!flora_detail::plant_line(plant, plant_said, line, text, why)) return fail(line, why, error);
    ++own;
    return true;
}

// `grows NAME [SHARE]` in a biome: a plant that is known by now, and how many times as many of it as its record says.
bool RecordReader::Impl::grows_line(int line, const std::vector<std::string_view>& w, std::string& error) {
    std::size_t first = 1;
    double scratch = 0;
    while (first < w.size() && read_double(w[first], scratch) == Number::bad) ++first;
    const std::string name = joined(w, 1, first);
    if (name.empty() || first + 1 < w.size()) return fail(line, "grows says a plant, and its share if that is not 1: grows parasol, or grows spire 0.5 (grows NAME 0: none of it)", error);
    const PlantRecord* p = known_plant(name);
    if (!p)
        return fail(line, "grows " + name + ": there is no plant called '" + name + "' (a plant of your own is defined before the biome that grows it; the built-in ones: " +
                              flora_detail::plant_list() + "; and generated-N, the plant that seed N makes)",
                    error);
    Grows g{name, 1};
    if (first < w.size()) {
        if (!number(line, w, first, "the share of " + name, g.share, error)) return false;
        if (g.share < 0 || g.share > 16) return fail(line, "the share of " + name + " " + number_text(g.share) + ": from 0 (none of it) to 16", error);
    }
    if (!say("that it grows " + name, line, error)) return false;
    // (a line of its own takes the place of what `like` brought of that plant)
    biome.grows.erase(std::remove_if(biome.grows.begin(), biome.grows.end(), [&](const Grows& o) { return o.plant == name; }), biome.grows.end());
    biome.plants.erase(std::remove_if(biome.plants.begin(), biome.plants.end(), [&](const PlantRecord& o) { return o.name == name; }), biome.plants.end());
    if (g.share > 0) {
        biome.grows.push_back(g);
        if (flora_detail::carried(*p)) biome.plants.push_back(*p);
    }
    return true;
}

RecordReader::RecordReader(const Records* known) : impl_(new Impl) { impl_->known = known; }
RecordReader::~RecordReader() { delete impl_; }
bool RecordReader::line(int number, std::string_view text, std::string& error) { return impl_->line(number, text, error); }
bool RecordReader::open() const { return impl_->kind != Impl::kNone || impl_->plant_open || impl_->craft.open() || impl_->architecture.open; }
std::string RecordReader::open_record() const {
    if (impl_->plant_open) return "the plant '" + impl_->plant.name + "' (line " + std::to_string(impl_->start) + ")";
    if (impl_->craft.open()) return impl_->craft.open_record();
    if (impl_->architecture.open) return "the architecture '" + impl_->architecture.record.name + "' (line " + std::to_string(impl_->architecture.start) + ")";
    if (impl_->kind == Impl::kNone) return "";
    return (impl_->kind == Impl::kBiome ? "the biome '" + impl_->biome.name : "the archetype '" + impl_->archetype.name) + "' (line " + std::to_string(impl_->start) + ")";
}
bool RecordReader::finish(std::string& error) { return impl_->finish(error); }
const Records& RecordReader::records() const { return impl_->out; }

namespace {

bool read_with(RecordReader::Impl& reader, std::string_view text, std::string& error) {
    int number = 0;
    for (std::size_t pos = 0; pos <= text.size();) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        ++number;
        if (!reader.line(number, text.substr(pos, end - pos), error)) return false;
        pos = end + 1;
    }
    return reader.finish(error);
}

}  // namespace

bool read_records(std::string_view text, Records& out, std::string& error, const Records* known) {
    RecordReader::Impl reader;
    reader.known = known;
    if (!read_with(reader, text, error)) return false;
    out = reader.out;
    return true;
}

bool merge_records(Records& into, const Records& more, std::string& error) {
    const auto merge = [&](auto& mine, const auto& theirs, const char* kind) {
        for (const auto& r : theirs) {
            bool have = false;
            for (const auto& m : mine)
                if (m.name == r.name) {
                    if (!(m == r)) {
                        error = "two " + std::string(kind) + "s are called '" + r.name + "', and they differ";
                        return false;
                    }
                    have = true;
                }
            if (!have) mine.push_back(r);
        }
        return true;
    };
    if (!merge(into.plants, more.plants, "plant")) return false;
    if (!merge(into.architectures, more.architectures, "architecture")) return false;
    return merge(into.biomes, more.biomes, "biome") && merge(into.archetypes, more.archetypes, "archetype") && merge(into.axes, more.axes, "axis") &&
           merge(into.objects, more.objects, "object") && merge(into.crafts, more.crafts, "craft");
}

const Records& builtin_records() {
    static const Records all = [] {
        RecordReader::Impl reader;
        reader.builtin = true;
        std::string error;
        if (!read_with(reader, builtin_text(), error)) {
            std::fprintf(stderr, "spritegen: the built-in records do not read: %s\n", error.c_str());
            std::abort();
        }
        return reader.out;
    }();
    return all;
}

const BiomeRecord* find_biome_record(std::string_view name, const Records* own) {
    if (own)
        if (const BiomeRecord* r = own->biome(name)) return r;
    uint64_t seed = 0;
    if (name != "generated" && generated_seed(name, 0, seed)) return &generated_biome(seed);
    return builtin_records().biome(name);
}

const ArchetypeRecord* find_archetype_record(std::string_view name, const Records* own) {
    if (own)
        if (const ArchetypeRecord* r = own->archetype(name)) return r;
    uint64_t seed = 0;
    if (name != "generated" && generated_seed(name, 0, seed)) return &generated_archetype(seed);
    return builtin_records().archetype(name);
}

std::string generated_name(uint64_t seed) { return "generated-" + std::to_string(seed); }

bool generator_name(std::string_view name) { return name == "generated" || name.substr(0, 10) == "generated-"; }

bool generated_seed(std::string_view name, uint64_t own, uint64_t& seed) {
    if (name == "generated") {
        seed = own;
        return true;
    }
    if (name.substr(0, 10) != "generated-") return false;
    const std::string_view digits = name.substr(10);
    // (a whole number as it is written: no sign, no zero in front)
    if (digits.empty() || digits.size() > 20 || digits.find_first_not_of("0123456789") != std::string_view::npos || (digits.size() > 1 && digits[0] == '0')) return false;
    uint64_t n = 0;
    const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), n);
    if (ec != std::errc() || end != digits.data() + digits.size()) return false;
    seed = n;
    return true;
}

// ---------------------------------------------------------- the registry --

int register_biome(const BiomeRecord& r) {
    Registry& reg = registry();
    std::string text = write_record(r);
    for (const PlantRecord& p : r.plants) text += write_record(p);  // (a biome is its plants too)
    const std::lock_guard<std::mutex> hold(reg.lock);
    const auto it = reg.by_text.find(text);
    if (it != reg.by_text.end()) return it->second;
    for (const auto& b : reg.builtin)
        if (b->record.name == r.name) return -1;
    auto e = std::make_unique<BiomeEntry>();
    e->record = r;
    compile(*e);
    reg.custom.push_back(std::move(e));
    const int number = static_cast<int>(reg.builtin.size() + reg.custom.size()) - 1;
    reg.by_text.emplace(text, number);
    return number;
}

int biome_count() {
    Registry& reg = registry();
    const std::lock_guard<std::mutex> hold(reg.lock);
    return static_cast<int>(reg.builtin.size() + reg.custom.size());
}

namespace {

// The biome on trial on this thread, if any (see TrialBiome).
thread_local const BiomeEntry* t_trial = nullptr;

// The entry of a number beyond the built-in ones (or on trial), or null; and the built-in number a number counts as otherwise.
const BiomeEntry* custom_entry(int number, int& builtin) {
    if (number == kTrialBiome && t_trial) return t_trial;
    Registry& reg = registry();
    const int count = static_cast<int>(reg.builtin.size());
    if (number < count) {
        builtin = std::max(0, number);
        return nullptr;
    }
    const std::lock_guard<std::mutex> hold(reg.lock);
    if (reg.custom.empty()) {
        builtin = count - 1;
        return nullptr;
    }
    const std::size_t k = std::min(static_cast<std::size_t>(number - count), reg.custom.size() - 1);
    return reg.custom[k].get();
}

}  // namespace

struct TrialBiome::Impl {
    BiomeEntry entry;
    const BiomeEntry* before = nullptr;
};

TrialBiome::TrialBiome(const BiomeRecord& r) : impl_(new Impl) {
    impl_->entry.record = r;
    compile(impl_->entry);
    impl_->before = t_trial;
    t_trial = &impl_->entry;
}

TrialBiome::~TrialBiome() {
    t_trial = impl_->before;
    delete impl_;
}

const BiomeRecord& biome_record(int number) {
    int builtin = 0;
    if (const BiomeEntry* e = custom_entry(number, builtin)) return e->record;
    return registry().builtin[static_cast<std::size_t>(builtin)]->record;
}

const Look& look_of_number(int number) {
    int builtin = 0;
    if (const BiomeEntry* e = custom_entry(number, builtin)) return e->look;
    return registry().builtin_looks[static_cast<std::size_t>(builtin)];
}

const std::vector<Biome>& builtin_biomes() { return registry().builtin_list; }

int find_biome(std::string_view name) {
    const std::vector<Biome>& all = builtin_biomes();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (name == all[i].name) return static_cast<int>(i);
    return -1;
}

const Biome& biome_of(const Tint& t) { return *look_of_number(t.biome).biome; }

// ------------------------------------------------------ styles by hand ----

bool read_mix(std::string_view text, StyleMix& out, std::string& error) {
    const std::vector<std::string_view> w = words_of(text);
    const std::string how = "a mix is written `mix NAME:WEIGHT ...`, such as mix lush:0.6 tidy:0.4, each weight above 0 and at most 2";
    if (w.empty() || w[0] != "mix") {
        error = how;
        return false;
    }
    if (w.size() < 2) {
        error = "a mix has one part at least: " + how;
        return false;
    }
    StyleMix m;
    for (std::size_t k = 1; k < w.size(); ++k) {
        const std::size_t colon = w[k].find(':');
        if (colon == std::string_view::npos || colon == 0) {
            error = "'" + std::string(w[k]) + "' is not a part of a mix: " + how;
            return false;
        }
        MixPart p;
        p.archetype = std::string(w[k].substr(0, colon));
        const Number n = read_double(w[k].substr(colon + 1), p.weight);
        if (n != Number::ok || !(p.weight > 0 && p.weight <= 2)) {
            error = "'" + std::string(w[k]) + "': a weight is a number above 0 and at most 2";
            return false;
        }
        for (const MixPart& q : m.parts)
            if (q.archetype == p.archetype) {
                error = "'" + p.archetype + "' comes twice in the mix";
                return false;
            }
        m.parts.push_back(p);
    }
    out = m;
    return true;
}

std::string write_mix(const StyleMix& m) {
    std::string s = "mix";
    for (const MixPart& p : m.parts) s += " " + p.archetype + ":" + number_text(p.weight);
    return s;
}

bool mix_knobs(const StyleMix& m, const Records* own, Knobs& out, std::string& error) {
    if (m.empty()) {
        error = "a mix has one part at least";
        return false;
    }
    const std::array<KnobInfo, kKnobs>& info = knob_info();
    std::vector<std::pair<const ArchetypeRecord*, double>> parts;
    for (const MixPart& p : m.parts) {
        const ArchetypeRecord* a = find_archetype_record(p.archetype, own);
        if (!a) {
            std::vector<std::string> names;
            for (const ArchetypeRecord& b : builtin_records().archetypes) names.push_back(b.name);
            if (own)
                for (const ArchetypeRecord& b : own->archetypes) names.push_back(b.name);
            error = "no archetype called '" + p.archetype + "' (there are: " + list_of(names) + ")";
            return false;
        }
        if (!(p.weight > 0 && p.weight <= 2)) {
            error = "the weight of " + p.archetype + " is " + number_text(p.weight) + "; a weight is above 0 and at most 2";
            return false;
        }
        parts.push_back({a, p.weight});
    }
    // (summed in an order of their own, so that the order they are written in does not matter, to the bit)
    std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.first->name != b.first->name ? a.first->name < b.first->name : a.second < b.second; });
    Knobs sum{};
    std::array<int, kKnobs> turned{};       // how many parts turn each knob
    std::array<double, kKnobs> alone{};     // the turn of the one part that turns it, at weight 1
    for (const auto& [a, weight] : parts)
        for (const KnobTurn& t : a->turns) {
            if (t.knob < 0 || t.knob >= kKnobs) continue;
            const std::size_t n = static_cast<std::size_t>(t.knob);
            const KnobInfo& k = info[n];
            sum[n] += weight * (k.times ? detmath::log2(t.value) : t.value);
            ++turned[n];
            alone[n] = weight == 1 ? t.value : 0;
        }
    for (int n = 0; n < kKnobs; ++n) {
        const std::size_t i = static_cast<std::size_t>(n);
        const KnobInfo& k = info[i];
        // (a turn of one part at weight 1 is that turn, to the bit: the logarithm and back may lose the last one)
        const double v = turned[i] == 1 && alone[i] != 0 ? alone[i] : (k.times ? detmath::exp2(sum[i]) : sum[i]);
        out[i] = std::clamp(v, k.lo, k.hi);
    }
    return true;
}

bool make_mix(const StyleMix& m, const Records* own, Style& out, std::string& error) {
    Knobs k{};
    if (!mix_knobs(m, own, k, error)) return false;
    out = style_from_knobs(k);
    out.made = write_mix(m);
    // how far it leans on each built-in axis: the weight of its second end less that of its first
    const Records& builtin = builtin_records();
    for (std::size_t a = 0; a < builtin.axes.size() && a < static_cast<std::size_t>(kAxes); ++a) {
        double lean = 0;
        for (const MixPart& p : m.parts) {
            if (p.archetype == builtin.axes[a].first) lean -= p.weight;
            if (p.archetype == builtin.axes[a].second) lean += p.weight;
        }
        out.lean[a] = lean;
    }
    return true;
}

bool mix_style(const StyleMix& m, const Records* own, int64_t& style, std::string& error) {
    Style s;
    if (!make_mix(m, own, s, error)) return false;
    style = register_style(s);
    return true;
}

}  // namespace spritegen::tiles
