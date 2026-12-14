// Tile generator: architectures as records (see architecture.hpp): the table
// of their numbers, the text, what cannot be built, and the registry.
#include "spritegen/tiles/architecture.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <system_error>

#include "architecture_internal.hpp"
#include "spritegen/tiles/archetypes.hpp"

namespace spritegen::tiles {

namespace {

using Rec = ArchitectureRecord;

// A number of a record: what the text calls it, the row of its line in the
// canonical text, where it is in the record (and its second number, of a
// size), and what its second number measures.
struct Field {
    ArchitectureKey info;
    int row;
    double& (*at)(Rec&);
    double& (*at2)(Rec&);
    const char* second;
};

#define SG_AT(path) [](Rec& r) -> double& { return r.path; }
#define SG_ONE(line, key, min, max, what, row, path) \
    Field { ArchitectureKey{line, key, 1, min, max, 0, 0, what}, row, SG_AT(path), nullptr, "" }
#define SG_TWO(line, key, min, max, min2, max2, what, row, path, path2, second) \
    Field { ArchitectureKey{line, key, 2, min, max, min2, max2, what}, row, SG_AT(path), SG_AT(path2), second }

const std::vector<Field>& fields() {
    static const std::vector<Field> all = {
        SG_ONE("house", "pitch", 0.1, 3, "the pitch of a house's roofs", 0, house.pitch),
        SG_ONE("house", "eaves", 0, 1, "the reach of the eaves beyond the walls", 0, house.eaves),
        SG_ONE("house", "thick", 0.0625, 0.375, "the thickness of a roof", 0, house.thick),
        SG_ONE("house", "storey", 1.5, 4, "the height of the ground floor", 1, house.storey),
        SG_ONE("house", "upper", 1.25, 3.5, "the height of the upper floor", 1, house.upper),
        SG_ONE("house", "plinth", 0, 0.75, "the height of the plinth", 1, house.plinth),
        SG_TWO("house", "window", 0.1875, 2, 0.25, 3, "a window of the ground floor", 2, house.window_w, house.window_h, "high"),
        SG_ONE("house", "sill", 0.125, 2.5, "the height of the sills of the ground floor above the ground", 2, house.sill),
        SG_TWO("house", "door", 0.5, 2, 1, 3, "a door", 3, house.door_w, house.door_h, "high"),
        SG_ONE("house", "bay", 0.5, 3, "the spacing of the places for windows", 4, house.bay),
        SG_ONE("house", "clear", 0.25, 1.5, "the wall a place for a window needs either side of its middle", 4, house.clear),
        SG_ONE("house", "full", 0, 1, "how often a place for a window that the seed's rule leaves blank has one all the same", 4, house.full),
        SG_ONE("house", "pairs", 0, 1, "how often a house lets two dormers, two chimneys or two lit windows stand alone as a pair", 4, house.pairs),
        SG_TWO("upper", "window", 0.1875, 2, 0.25, 3, "a window of the upper floor", 5, upper.window_w, upper.window_h, "high"),
        SG_ONE("upper", "sill", 0.125, 2, "the height of the sills of the upper floor above its floor", 5, upper.sill),
        SG_ONE("main", "width", 1.5, 6, "the least width of the main block", 6, main.width),
        SG_ONE("main", "garden", 0, 8, "the most of the room across that the main block may leave as garden", 6, main.garden),
        SG_ONE("main", "least", 1, 5, "the least depth of the main block", 6, main.least),
        SG_ONE("main", "most", 1, 8, "the most depth of a main block of one storey", 6, main.most),
        SG_ONE("main", "two", 1, 8, "the most depth of a main block of two storeys", 6, main.two),
        SG_ONE("wing", "width", 1, 4, "the least width of a wing toward the street", 7, wing.width),
        SG_ONE("wing", "wider", 0, 3, "how much wider a wing may be", 7, wing.wider),
        SG_ONE("wing", "out", 0.5, 4, "how far wings stand out at the least", 7, wing.out),
        SG_ONE("wing", "more", 0, 5, "how much further wings may stand out", 7, wing.more),
        SG_ONE("wing", "door", 0, 1, "how often the door of an L is on its wing", 7, wing.door),
        SG_ONE("wing", "lower", 0, 1, "how often the wings of a house of two storeys have one", 7, wing.lower),
        SG_ONE("behind", "width", 1, 4, "the width of a wing behind", 8, behind.width),
        SG_ONE("behind", "wider", 0, 3, "how much wider a wing behind may be", 8, behind.wider),
        SG_ONE("behind", "back", 0.5, 4, "how far a wing behind reaches back at the least", 8, behind.back),
        SG_ONE("behind", "more", 0, 4, "how much further a wing behind may reach back", 8, behind.more),
        SG_ONE("behind", "far", 2, 10, "how far a lower wing behind may have to reach to show", 8, behind.far),
        SG_ONE("behind", "lower", 0, 1, "how often the wing behind a house of two storeys has one", 8, behind.lower),
        SG_ONE("behind", "often", 0, 1, "how often a house would take a wing behind before its other additions (0: never)", 8, behind.often),
        SG_ONE("annex", "width", 0.75, 3, "the width of an annex", 9, annex.width),
        SG_ONE("annex", "wider", 0, 2, "how much wider an annex may be", 9, annex.wider),
        SG_ONE("annex", "depth", 1, 5, "the least depth of an annex", 9, annex.depth),
        SG_ONE("annex", "back", 0, 2, "how far an annex may stand back from the front", 9, annex.back),
        SG_ONE("annex", "lean", 0, 1, "how often an annex is a lean-to where one fits", 9, annex.lean),
        SG_ONE("annex", "often", 0, 1, "how often a house would take an annex before its other additions (0: never)", 9, annex.often),
        SG_ONE("porch", "width", 0.75, 3, "the width of a porch", 10, porch.width),
        SG_ONE("porch", "out", 0.5, 3, "how far a porch stands out", 10, porch.out),
        SG_ONE("porch", "often", 0, 1, "how often a house would take a porch before its other additions (0: never)", 10, porch.often),
        SG_ONE("tower", "pitch", 0.25, 6, "the pitch of the cone or pyramid of a tower", 11, tower.pitch),
        SG_ONE("tower", "radius", 0.5, 2, "the least radius of a tower", 11, tower.radius),
        SG_ONE("tower", "wider", 0, 1, "how much wider the radius of a tower may be", 11, tower.wider),
        SG_ONE("tower", "rise", 0, 5, "how far the walls of a tower rise above the main block's", 11, tower.rise),
        SG_ONE("tower", "more", 0, 3, "how much further a tower may rise", 11, tower.more),
        SG_ONE("tower", "round", 0, 1, "how often a tower or a turret is round", 11, tower.round),
        SG_TWO("tower", "slit", 0.125, 0.5, 0.25, 2, "a slit of a tower", 12, tower.slit_w, tower.slit_h, "high"),
        SG_ONE("tower", "sill", 0.25, 2, "the height of the lower slit above the ground", 12, tower.slit_sill),
        SG_ONE("turret", "radius", 0.3125, 1, "the least radius of a turret", 13, turret.radius),
        SG_ONE("turret", "wider", 0, 0.5, "how much wider the radius of a turret may be", 13, turret.wider),
        SG_ONE("turret", "rise", 0, 3, "how far the walls of a turret rise above the main block's", 13, turret.rise),
        SG_ONE("turret", "more", 0, 2, "how much further a turret may rise", 13, turret.more),
        SG_ONE("turret", "often", 0, 1, "how often a house would take a turret before its other additions (0: never)", 13, turret.often),
        SG_TWO("chimney", "size", 0.1875, 1.25, 0.25, 1.25, "a chimney", 14, chimney.w, chimney.d, "deep"),
        SG_ONE("chimney", "rise", 0.125, 3, "how far a chimney rises above the ridge", 14, chimney.rise),
        SG_ONE("chimney", "most", 1, 6, "the most chimneys of a house (a whole number)", 14, chimney.most),
        SG_ONE("chimney", "second", 0, 1, "how often a large house has a second chimney", 14, chimney.second),
        SG_ONE("chimney", "smoke", 0, 1, "how often smoke rises from a chimney", 14, chimney.smoke),
        SG_TWO("dormer", "size", 0.375, 1.5, 0.25, 1.25, "the front of a dormer", 15, dormer.w, dormer.h, "high"),
        SG_ONE("dormer", "gap", 0.75, 4, "how far apart dormers stand", 15, dormer.gap),
        SG_ONE("dormer", "most", 1, 12, "the most dormers in a row (a whole number)", 15, dormer.most),
        SG_ONE("dormer", "often", 0, 1, "how often a roof with room for dormers has them", 15, dormer.often),
        SG_ONE("dress", "quoins", 0, 1, "how often a front of stone has quoins", 16, dress.quoins),
        SG_ONE("dress", "brick-quoins", 0, 1, "how often a front of brick has quoins of stone", 16, dress.brick_quoins),
        SG_ONE("dress", "courses", 0, 1, "how often a front of stone or brick of two storeys has a string course", 16, dress.courses),
        SG_ONE("dress", "plinths", 0, 1, "how often a front of timber or boards has a plinth of stone", 16, dress.plinths),
        SG_ONE("dress", "sills", 0, 1, "how often the windows of a house have sills", 16, dress.sills),
        SG_ONE("dress", "shutters", 0, 1, "how often a front has shutters", 16, dress.shutters),
        SG_ONE("dress", "boxes", 0, 1, "how often a front has boxes of flowers", 16, dress.boxes),
        SG_ONE("parts", "wing-stone", 0, 1, "how often a wing of a house of timber or boards is of stone", 17, parts.wing_stone),
        SG_ONE("parts", "annex-boards", 0, 1, "how often an annex is of boards", 17, parts.annex_boards),
        SG_ONE("parts", "annex-shakes", 0, 1, "how often an annex is under shakes", 17, parts.annex_shakes),
        SG_ONE("parts", "tower-stone", 0, 1, "how often a tower of a house of timber or boards is of stone, not of brick", 17, parts.tower_stone),
        SG_ONE("parts", "tower-slate", 0, 1, "how often a tower is under slate", 17, parts.tower_slate),
        SG_ONE("hall", "pitch", 0.2, 2, "the pitch of the main roof of a hall", 18, hall.pitch),
        SG_ONE("hall", "tooth", 0.4, 2, "the pitch of a tooth of a sawtooth roof", 18, hall.tooth),
        SG_ONE("hall", "office", 0.2, 2, "the pitch of the roof of an office", 18, hall.office),
        SG_ONE("hall", "lean", 0.2, 1, "the pitch of a lean-to of a hall", 18, hall.lean),
        SG_ONE("hall", "entrance", 0.3, 2, "the pitch of the gable of an entrance block", 18, hall.entrance),
        SG_ONE("hall", "storey", 2.5, 5, "the height of the walls of a hall", 19, hall.storey),
        SG_ONE("hall", "tall", 3, 6, "the height of the walls of a tall hall", 19, hall.tall),
        SG_ONE("hall", "bay", 0.75, 2, "the spacing of the bays of a hall", 19, hall.bay),
        SG_ONE("hall", "arch", 0.375, 1.5, "the width of an arched window of a hall", 20, hall.arch_w),
        SG_ONE("hall", "sill", 0.25, 1.5, "the height of the sills of a hall's windows above the ground", 20, hall.arch_sill),
        SG_ONE("hall", "head", 0.25, 1.5, "how far the heads of a hall's windows stay under the top of its walls", 20, hall.arch_head),
        SG_TWO("hall", "door", 1, 3, 1.5, 3.5, "the door of a hall", 21, hall.door_w, hall.door_h, "high"),
        SG_ONE("rampart", "thick", 1, 2, "the thickness of a town wall", 22, rampart.thick),
        SG_ONE("rampart", "height", 1.5, 4.5, "the height of a town wall", 22, rampart.height),
        SG_ONE("rampart", "tall", 2, 4.5, "the height of a tall town wall", 22, rampart.tall),
        SG_TWO("rampart", "merlon", 0.125, 0.75, 0.125, 0.75, "a merlon", 23, rampart.merlon_w, rampart.merlon_h, "high"),
        SG_ONE("rampart", "step", 0.25, 1.5, "from one merlon to the next", 23, rampart.step),
        SG_ONE("rampart", "tower", 1, 2.5, "half the width of a corner tower", 24, rampart.tower),
        SG_ONE("rampart", "rise", 0.5, 3, "how far a corner tower rises above the walls", 24, rampart.rise),
        SG_ONE("rampart", "pitch", 0.25, 6, "the pitch of the roofs of its towers", 24, rampart.pitch),
        SG_TWO("rampart", "gate", 1, 3, 1.5, 3.5, "the gateway", 25, rampart.gate_w, rampart.gate_h, "high"),
        SG_ONE("rampart", "above", 0.5, 3, "how far the gatehouse rises above the walls", 25, rampart.above),
        SG_ONE("module", "storey", 1.75, 3.5, "the height of the walls of a module", 26, mod.storey),
        SG_ONE("module", "tall", 2.5, 5, "the height of the walls of a tall module", 26, mod.tall),
    };
    return all;
}

#undef SG_AT
#undef SG_ONE
#undef SG_TWO

struct List {
    ArchitectureList info;
    double* (*at)(Rec&);
    std::size_t n;
};

const std::vector<List>& lists() {
    static const std::vector<List> all = {
        {{"storeys", {"one", "two"}, "one storey or two"}, [](Rec& r) { return r.weight.storeys.data(); }, 2},
        {{"plan", {"block", "ell", "tee", "you", "tower"}, "the plan of a house"}, [](Rec& r) { return r.weight.plan.data(); }, 5},
        {{"shape", {"gable", "hip", "facing"}, "the shape of the main roof"}, [](Rec& r) { return r.weight.shape.data(); }, 3},
        {{"roof", {"shakes", "slate", "pantiles", "thatch"}, "the roofing"}, [](Rec& r) { return r.weight.roof.data(); }, 4},
        {{"wall", {"timber", "stone", "brick", "boards"}, "the walls"}, [](Rec& r) { return r.weight.wall.data(); }, 4},
        {{"adds", {"none", "one", "two", "three"}, "how many more parts a house has"}, [](Rec& r) { return r.weight.adds.data(); }, 4},
        {{"front", {"mirrored", "aside"}, "the front with the door: its own mirror image, or the door set to one side"}, [](Rec& r) { return r.weight.front.data(); }, 2},
        {{"door", {"plain", "hood", "canopy"}, "what is over the door"}, [](Rec& r) { return r.weight.door.data(); }, 3},
        {{"stone-head", {"lintel", "arch"}, "what is over the windows of a front of stone"}, [](Rec& r) { return r.weight.stone_head.data(); }, 2},
        {{"brick-head", {"soldiers", "arch", "lintel"}, "what is over the windows of a front of brick"}, [](Rec& r) { return r.weight.brick_head.data(); }, 3},
    };
    return all;
}

constexpr double kWeightMost = 100;

enum class Number { ok, bad, infinite };

// A number of the text: the whole of `token`, read without the locale.
Number read_number(std::string_view token, double& out) {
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

std::string text_of(double v) { return architecture_number_text(v); }

std::string_view trimmed(std::string_view s) {
    const std::size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string_view::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

// A name: words of small letters, digits, - and _, each from a letter or a digit on, the first from a letter, with
// single spaces between them.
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

// Why a number of a key is out of its range; empty if it is not.
std::string out_of_range(const Field& f, int which, double v, double other) {
    const double lo = which == 0 ? f.info.min : f.info.min2, hi = which == 0 ? f.info.max : f.info.max2;
    if (v >= lo && v <= hi) return "";
    std::string said = std::string(f.info.line) + " " + f.info.key + " ";
    if (f.info.count == 2) said += which == 0 ? text_of(v) + " " + text_of(other) : text_of(other) + " " + text_of(v);
    else said += text_of(v);
    std::string s = said + ": " + f.info.what + " is ";
    s += "from " + text_of(lo) + " to " + text_of(hi);
    if (f.info.count == 2) s += std::string(" ") + (which == 0 ? "wide" : f.second);
    return s;
}

std::string names_of(const std::vector<const char*>& names) {
    std::string s;
    for (const char* n : names) s += (s.empty() ? "" : ", ") + std::string(n);
    return s;
}

std::string groups() {
    std::string s;
    const char* last = "";
    for (const Field& f : fields())
        if (std::string_view(f.info.line) != last) s += (s.empty() ? "" : ", ") + std::string(f.info.line), last = f.info.line;
    return s;
}

std::string keys_of(std::string_view line) {
    std::string s;
    for (const Field& f : fields())
        if (line == f.info.line) s += (s.empty() ? "" : ", ") + std::string(f.info.key);
    return s;
}

std::string list_names() {
    std::string s;
    for (const List& l : lists()) s += (s.empty() ? "" : ", ") + std::string(l.info.list);
    return s;
}

}  // namespace

std::string architecture_number_text(double v) {
    char buf[64];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

// ------------------------------------------------------------- the table --

const std::vector<ArchitectureKey>& architecture_keys() {
    static const std::vector<ArchitectureKey> all = [] {
        std::vector<ArchitectureKey> out;
        for (const Field& f : fields()) out.push_back(f.info);
        return out;
    }();
    return all;
}

double architecture_value(const ArchitectureRecord& r, std::size_t key, int which) {
    const Field& f = fields()[std::min(key, fields().size() - 1)];
    Rec& m = const_cast<Rec&>(r);
    return which == 1 && f.at2 ? f.at2(m) : f.at(m);
}

void set_architecture_value(ArchitectureRecord& r, std::size_t key, int which, double v) {
    const Field& f = fields()[std::min(key, fields().size() - 1)];
    if (which == 1 && f.at2) f.at2(r) = v;
    else f.at(r) = v;
}

const std::vector<ArchitectureList>& architecture_lists() {
    static const std::vector<ArchitectureList> all = [] {
        std::vector<ArchitectureList> out;
        for (const List& l : lists()) out.push_back(l.info);
        return out;
    }();
    return all;
}

const double* architecture_weights(const ArchitectureRecord& r, std::size_t list) { return lists()[std::min(list, lists().size() - 1)].at(const_cast<Rec&>(r)); }
double* architecture_weights(ArchitectureRecord& r, std::size_t list) { return lists()[std::min(list, lists().size() - 1)].at(r); }

// -------------------------------------------------------------- writing --

std::string write_record(const ArchitectureRecord& r) {
    std::string s = "define architecture " + r.name + "\n";
    if (!r.note.empty()) s += "note " + r.note + "\n";
    Rec& m = const_cast<Rec&>(r);
    const auto numbers = [&](int from_row, int to_row) {
        int row = -1;
        for (const Field& f : fields()) {
            if (f.row < from_row || f.row >= to_row) continue;
            if (f.row != row) s += (row < 0 ? "" : "\n") + std::string(f.info.line), row = f.row;
            s += std::string(" ") + f.info.key + " " + text_of(f.at(m));
            if (f.at2) s += " " + text_of(f.at2(m));
        }
        if (row >= 0) s += "\n";
    };
    // (the houses, then what they lean toward, then the other kinds of building)
    numbers(0, 18);
    for (const List& l : lists()) {
        s += std::string("weight ") + l.info.list;
        const double* w = l.at(m);
        for (std::size_t k = 0; k < l.n; ++k) s += std::string(" ") + l.info.names[k] + " " + text_of(w[k]);
        s += "\n";
    }
    numbers(18, 1000);
    s += "end\n";
    return s;
}

// ------------------------------------------------- what cannot be built --

std::string check_architecture(const ArchitectureRecord& r) {
    Rec& m = const_cast<Rec&>(r);
    for (const Field& f : fields()) {
        const double a = f.at(m), b = f.at2 ? f.at2(m) : 0.0;
        if (!std::isfinite(a) || !std::isfinite(b)) return std::string(f.info.line) + " " + f.info.key + ": " + f.info.what + " is not a finite number";
        std::string why = out_of_range(f, 0, a, b);
        if (why.empty() && f.at2) why = out_of_range(f, 1, b, a);
        if (!why.empty()) return why;
    }
    for (const List& l : lists()) {
        const double* w = l.at(m);
        double total = 0;
        for (std::size_t k = 0; k < l.n; ++k) {
            if (!(w[k] >= 0 && w[k] <= kWeightMost)) return std::string("weight ") + l.info.list + " " + l.info.names[k] + " " + text_of(w[k]) + ": a weight is from 0 to " + text_of(kWeightMost);
            total += w[k];
        }
        if (!(total > 0)) return std::string("weight ") + l.info.list + ": every weight is 0, and one of " + names_of(l.info.names) + " must be above 0";
    }
    const Rec::House& h = r.house;
    const auto t = [](double v) { return text_of(v); };
    // a door under the top of the ground floor, with a quarter of wall over it for its frame and its hood
    if (h.door_h + 0.25 > h.storey + 1e-9)
        return "house door " + t(h.door_w) + " " + t(h.door_h) + ": a door " + t(h.door_h) + " high does not fit under a storey of " + t(h.storey) +
               " (it needs 0.25 of wall above it; the storey would have to be " + t(h.door_h + 0.25) + ")";
    // the windows under the tops of their storeys, with a quarter of wall over them for their heads; over the plinth
    if (h.sill + h.window_h + 0.25 > h.storey + 1e-9)
        return "house window " + t(h.window_w) + " " + t(h.window_h) + " sill " + t(h.sill) + ": a window whose head is " + t(h.sill + h.window_h) +
               " above the ground does not fit under a storey of " + t(h.storey) + " (its head stays 0.25 under the top of the storey, " + t(h.storey - 0.25) + " at the most)";
    if (r.upper.sill + r.upper.window_h + 0.25 > h.upper + 1e-9)
        return "upper window " + t(r.upper.window_w) + " " + t(r.upper.window_h) + " sill " + t(r.upper.sill) + ": a window whose head is " + t(r.upper.sill + r.upper.window_h) +
               " above its floor does not fit under an upper storey of " + t(h.upper) + " (its head stays 0.25 under the top of the storey, " + t(h.upper - 0.25) + " at the most)";
    if (h.plinth + 0.125 > h.sill + 1e-9) return "house sill " + t(h.sill) + ": the sills lie 0.125 above the plinth at the least, and the plinth is " + t(h.plinth) + " high";
    // the eaves fall as they reach out, and seen from above they hide the top of the front under them: half a metre
    // for each metre they reach out, and what they fall. The door must be found: half of it shows under them (they may
    // come down before the windows, which then look out from under them)
    {
        const double hidden = (0.5 + h.pitch) * h.eaves;
        if (hidden + h.door_h / 2 > h.storey + 1e-9)
            return "house eaves " + t(h.eaves) + ": eaves that reach " + t(h.eaves) + " under a roof of pitch " + t(h.pitch) + " hide the top " + t(hidden) + " of a front, and the door is " +
                   t(h.door_h) + " high under a storey of " + t(h.storey) + ": less than half of it would show (less eaves, a lower pitch, a taller storey or a lower door)";
    }
    // the windows between their neighbours, and within the wall their places keep clear
    const double widest = std::max(h.window_w, r.upper.window_w);
    if (widest + 0.25 > h.bay + 1e-9)
        return "house bay " + t(h.bay) + ": a window " + t(widest) + " wide does not fit a bay of " + t(h.bay) + " (a quarter of wall stays between two windows; the bay would have to be " +
               t(widest + 0.25) + ")";
    if (widest / 2 + 0.125 > h.clear + 1e-9)
        return "house clear " + t(h.clear) + ": a window " + t(widest) + " wide needs " + t(widest / 2 + 0.125) + " of wall either side of its middle";
    // the slits of a tower under the tops of its storeys
    if (r.tower.slit_sill + r.tower.slit_h + 0.125 > h.storey + 1e-9)
        return "tower slit " + t(r.tower.slit_w) + " " + t(r.tower.slit_h) + " sill " + t(r.tower.slit_sill) + ": a slit whose head is " + t(r.tower.slit_sill + r.tower.slit_h) +
               " above the ground does not fit under a storey of " + t(h.storey) + " (its head stays 0.125 under the top of the storey)";
    if (r.upper.sill + r.tower.slit_h + 0.125 > h.upper + 1e-9)
        return "tower slit " + t(r.tower.slit_w) + " " + t(r.tower.slit_h) + ": an upper slit " + t(r.tower.slit_h) + " high over a sill at " + t(r.upper.sill) +
               " does not fit under an upper storey of " + t(h.upper);
    if (h.plinth + 0.125 > r.tower.slit_sill + 1e-9) return "tower sill " + t(r.tower.slit_sill) + ": the slits start 0.125 above the plinth at the least, and the plinth is " + t(h.plinth) + " high";
    if (r.tower.slit_w / 2 + 0.125 > r.turret.radius + 1e-9)
        return "tower slit " + t(r.tower.slit_w) + " " + t(r.tower.slit_h) + ": a slit " + t(r.tower.slit_w) + " wide does not fit the front of a turret of radius " + t(r.turret.radius) +
               " (an eighth of wall stays either side of it)";
    // the door of a T or of an L within the front of its wing
    if (h.door_w + 0.125 > r.wing.width + 1e-9)
        return "wing width " + t(r.wing.width) + ": a wing holds the door of a T, and a door " + t(h.door_w) + " wide needs a front of " + t(h.door_w + 0.125) + " at the least";
    // the porch over its door
    if (h.door_w + 0.375 > r.porch.width + 1e-9)
        return "porch width " + t(r.porch.width) + ": a porch is 0.375 wider than its door at the least, and the door is " + t(h.door_w) + " wide";
    // the depths of the main block
    if (r.main.least > r.main.most + 1e-9) return "main least " + t(r.main.least) + ": the least depth of the main block is above its most, " + t(r.main.most);
    if (r.main.least > r.main.two + 1e-9) return "main least " + t(r.main.least) + ": the least depth of the main block is above its most with two storeys, " + t(r.main.two);
    // a chimney within the roof it stands on; chimneys and dormers by the whole number; dormers clear of each other
    if (r.chimney.d > r.main.least + 1e-9)
        return "chimney size " + t(r.chimney.w) + " " + t(r.chimney.d) + ": a chimney " + t(r.chimney.d) + " deep does not stand on a main block " + t(r.main.least) + " deep (main least)";
    if (r.chimney.most != std::floor(r.chimney.most)) return "chimney most " + t(r.chimney.most) + ": the most chimneys of a house is a whole number";
    if (r.dormer.most != std::floor(r.dormer.most)) return "dormer most " + t(r.dormer.most) + ": the most dormers in a row is a whole number";
    if (r.dormer.w + 2 * h.eaves + 0.125 > r.dormer.gap + 1e-9)
        return "dormer gap " + t(r.dormer.gap) + ": dormers " + t(r.dormer.w) + " wide under eaves of " + t(h.eaves) + " stand " + t(r.dormer.w + 2 * h.eaves + 0.125) +
               " apart at the least (their width, their eaves and an eighth between them)";
    // halls, town walls, modules
    if (r.hall.storey > r.hall.tall + 1e-9) return "hall tall " + t(r.hall.tall) + ": the walls of a tall hall are no lower than those of a hall, " + t(r.hall.storey);
    if (r.hall.arch_sill + r.hall.arch_head + 1 > r.hall.storey + 1e-9)
        return "hall sill " + t(r.hall.arch_sill) + " head " + t(r.hall.arch_head) + ": the windows of a hall are a metre high at the least, and its walls are " + t(r.hall.storey) + " high";
    if (r.hall.door_h + 0.75 > r.hall.storey + 1e-9)
        return "hall door " + t(r.hall.door_w) + " " + t(r.hall.door_h) + ": the door of a hall needs 0.75 of wall above it, and the walls are " + t(r.hall.storey) + " high";
    if (r.hall.arch_w + 0.25 > r.hall.bay + 1e-9)
        return "hall arch " + t(r.hall.arch_w) + ": a window " + t(r.hall.arch_w) + " wide does not fit a bay of " + t(r.hall.bay) + " (a quarter of wall stays between two windows)";
    if (r.rampart.height > r.rampart.tall + 1e-9) return "rampart tall " + t(r.rampart.tall) + ": a tall town wall is no lower than a town wall, " + t(r.rampart.height);
    // (a town wall stands on the east edge of its rectangle, and what stands z up casts its shadow 0.4 z east: within
    // the reach of 1.875 beyond the rectangle)
    if (0.4 * (r.rampart.tall + r.rampart.merlon_h) > 1.875 + 1e-9)
        return "rampart tall " + t(r.rampart.tall) + ": a town wall " + t(r.rampart.tall) + " high under merlons of " + t(r.rampart.merlon_h) + " casts its shadow " +
               t(0.4 * (r.rampart.tall + r.rampart.merlon_h)) + " east of its rectangle, beyond the reach of 1.875 (a lower wall or lower merlons)";
    {
        // (a tower between the corners stands on the middle of the east wall, 0.375 narrower each way than a corner
        // tower, a quarter above the wall at the least, under merlons or under eaves that cast as far as merlons of a quarter)
        const double beyond = r.rampart.tower - 0.375 - r.rampart.thick / 2 + 0.4 * (r.rampart.tall + 0.25 + std::max(r.rampart.merlon_h, 0.25));
        if (beyond > 1.875 + 1e-9)
            return "rampart tower " + t(r.rampart.tower) + ": a tower on the east wall, " + t(r.rampart.tower - 0.375) + " from its middle to its side on a wall " + t(r.rampart.thick) +
                   " thick and " + t(r.rampart.tall) + " high, casts its shadow " + t(beyond) + " east of the rectangle, beyond the reach of 1.875 (a thinner tower, a thicker wall or a lower one)";
    }
    if (r.rampart.merlon_w + 0.125 > r.rampart.step + 1e-9)
        return "rampart step " + t(r.rampart.step) + ": from one merlon to the next is an eighth more than a merlon's width at the least, and a merlon is " + t(r.rampart.merlon_w) + " wide";
    if (r.rampart.gate_h + 0.625 > r.rampart.height + r.rampart.above + 1e-9)
        return "rampart gate " + t(r.rampart.gate_w) + " " + t(r.rampart.gate_h) + ": the gateway needs 0.625 of wall above it, and the gatehouse is " + t(r.rampart.height + r.rampart.above) +
               " high";
    if (r.mod.storey + 0.75 > r.mod.tall + 1e-9)
        return "module tall " + t(r.mod.tall) + ": the walls of a tall module are 0.75 higher than those of a module at the least, and those are " + t(r.mod.storey) + " high";
    return "";
}

// ------------------------------------------------------------ the reader --

bool ArchitectureReader::say(const std::string& what, int line, std::string& why) {
    const auto [it, fresh] = said_.emplace(what, line);
    if (!fresh) {
        why = "this architecture says " + what + " twice (lines " + std::to_string(it->second) + " and " + std::to_string(line) + ")";
        return false;
    }
    return true;
}

bool ArchitectureReader::begin(int line, std::string_view name, std::string& why) {
    if (!good_name(name)) {
        why = "'" + std::string(name) + "' is not a name for an architecture: small letters, digits, - and _, single spaces between words";
        return false;
    }
    record = ArchitectureRecord{};
    record.name = std::string(name);
    record.note.clear();
    start = line;
    numbers_ = 0;
    noted_ = liked_ = false;
    said_.clear();
    open = true;
    return true;
}

bool ArchitectureReader::line(int line, std::string_view text, const std::vector<std::string_view>& w, const std::function<const ArchitectureRecord*(std::string_view)>& find,
                              std::string& why) {
    const std::string_view key = w[0];
    if (key == "like") {
        const std::string name(trimmed(text.substr(text.find("like") + 4)));
        if (liked_ || numbers_ > 0) {
            why = liked_ ? "this architecture says `like` twice" : "`like` comes before the lines that say numbers: it starts the record as a copy, which the lines after it change";
            return false;
        }
        const ArchitectureRecord* r = find(name);
        if (!r) {
            why = "like " + name + ": there is no architecture called '" + name + "'";
            return false;
        }
        const std::string me = record.name, note = record.note;
        record = *r;
        record.name = me;
        if (noted_) record.note = note;
        liked_ = true;
        return true;
    }
    if (key == "note") {
        if (!say("its note", line, why)) return false;
        record.note = std::string(trimmed(text.substr(text.find("note") + 4)));
        noted_ = true;
        return true;
    }
    const auto number = [&](std::size_t at, const std::string& what, double& v) {
        if (at >= w.size()) {
            why = what + " wants a number";
            return false;
        }
        const Number n = read_number(w[at], v);
        if (n == Number::bad) why = "'" + std::string(w[at]) + "' is not a number (" + what + ")";
        if (n == Number::infinite) why = "'" + std::string(w[at]) + "' is not a finite number (" + what + ")";
        return n == Number::ok;
    };
    if (key == "weight") {
        const List* list = nullptr;
        if (w.size() >= 2)
            for (const List& l : lists())
                if (w[1] == l.info.list) list = &l;
        if (w.size() < 2) {
            why = "a weight line names a list and its weights: weight roof shakes 0.3 slate 0.25 pantiles 0.3 thatch 0.15";
            return false;
        }
        if (!list) {
            why = "'" + std::string(w[1]) + "' is not a list of weights (" + list_names() + ")";
            return false;
        }
        const std::string what = std::string("weight ") + list->info.list;
        if (w.size() < 4) {
            why = what + " names its weights, each with a number: " + names_of(list->info.names);
            return false;
        }
        if (!say(what, line, why)) return false;
        std::vector<double> v(list->n, 0.0);
        std::vector<bool> seen(list->n, false);
        double total = 0;
        for (std::size_t at = 2; at < w.size(); at += 2) {
            std::size_t k = 0;
            while (k < list->n && w[at] != list->info.names[k]) ++k;
            if (k == list->n) {
                why = "'" + std::string(w[at]) + "' is not one of " + what + " (" + names_of(list->info.names) + ")";
                return false;
            }
            if (seen[k]) {
                why = what + " says " + std::string(w[at]) + " twice";
                return false;
            }
            seen[k] = true;
            if (!number(at + 1, what + " " + std::string(w[at]), v[k])) return false;
            if (!(v[k] >= 0 && v[k] <= kWeightMost)) {
                why = what + " " + std::string(w[at]) + " " + text_of(v[k]) + ": a weight is from 0 to " + text_of(kWeightMost);
                return false;
            }
            total += v[k];
        }
        if (!(total > 0)) {
            why = what + ": every weight is 0, and one of " + names_of(list->info.names) + " must be above 0";
            return false;
        }
        double* into = list->at(record);
        for (std::size_t k = 0; k < list->n; ++k) into[k] = v[k];
        ++numbers_;
        return true;
    }
    bool group = false;
    for (const Field& f : fields()) group = group || key == f.info.line;
    if (!group) {
        why = "'" + std::string(key) + "' is not something an architecture says (note, like, weight, and the lines " + groups() + ")";
        return false;
    }
    if (w.size() < 2) {
        why = "a `" + std::string(key) + "` line says keys with their numbers (" + keys_of(key) + ")";
        return false;
    }
    for (std::size_t at = 1; at < w.size();) {
        const Field* f = nullptr;
        for (const Field& c : fields())
            if (key == c.info.line && w[at] == c.info.key) f = &c;
        if (!f) {
            why = "'" + std::string(w[at]) + "' is not a key of a `" + std::string(key) + "` line (" + keys_of(key) + ")";
            return false;
        }
        const std::string what = std::string(key) + " " + f->info.key;
        if (!say(what, line, why)) return false;
        double a = 0, b = 0;
        if (f->info.count == 2 && at + 2 >= w.size()) {
            why = what + " wants two numbers: how wide, then how " + f->second;
            return false;
        }
        if (!number(at + 1, what, a)) return false;
        if (f->info.count == 2 && !number(at + 2, what, b)) return false;
        why = out_of_range(*f, 0, a, b);
        if (why.empty() && f->info.count == 2) why = out_of_range(*f, 1, b, a);
        if (!why.empty()) return false;
        f->at(record) = a;
        if (f->at2) f->at2(record) = b;
        at += 1 + static_cast<std::size_t>(f->info.count);
    }
    ++numbers_;
    return true;
}

bool ArchitectureReader::end(std::string& why, int& line) {
    open = false;
    why = check_architecture(record);
    // (a reason starts with the line and the key it is about: "house door 0.875 2.5: ...")
    std::size_t longest = 0;
    for (const auto& [what, at] : said_)
        if (what.size() > longest && why.size() > what.size() && why.compare(0, what.size(), what) == 0 && why[what.size()] == ' ') longest = what.size(), line = at;
    return why.empty();
}

bool read_architectures(std::string_view text, std::vector<ArchitectureRecord>& out, std::string& error) {
    ArchitectureReader reader;
    int number = 0;
    const auto fail = [&](int line, const std::string& why) {
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    };
    for (std::size_t pos = 0; pos <= text.size();) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        ++number;
        const std::string_view raw = trimmed(text.substr(pos, end - pos));
        pos = end + 1;
        if (raw.empty() || raw[0] == '#') continue;
        std::vector<std::string_view> w;
        for (std::size_t p = 0; p < raw.size();) {
            const std::size_t a = raw.find_first_not_of(" \t\r", p);
            if (a == std::string_view::npos) break;
            const std::size_t e = raw.find_first_of(" \t\r", a);
            w.push_back(raw.substr(a, e == std::string_view::npos ? std::string_view::npos : e - a));
            p = e == std::string_view::npos ? raw.size() : e;
        }
        std::string why;
        if (w[0] == "define") {
            if (reader.open) return fail(number, "the architecture '" + reader.record.name + "' (line " + std::to_string(reader.start) + ") has no end");
            if (w.size() < 3 || w[1] != "architecture") return fail(number, "a record starts with `define architecture NAME`");
            if (!reader.begin(number, trimmed(raw.substr(raw.find("architecture") + 12)), why)) return fail(number, why);
            continue;
        }
        if (!reader.open) return fail(number, "'" + std::string(w[0]) + "' is outside a record: records start with `define`");
        if (w[0] == "end") {
            if (w.size() != 1) return fail(number, "`end` stands alone on its line");
            int at = reader.start;
            if (!reader.end(why, at)) return fail(at, why);
            for (const ArchitectureRecord& o : out)
                if (o.name == reader.record.name) return fail(reader.start, "the architecture '" + o.name + "' is defined twice");
            out.push_back(reader.record);
            continue;
        }
        const auto find = [&](std::string_view name) -> const ArchitectureRecord* {
            for (const ArchitectureRecord& o : out)
                if (o.name == name) return &o;
            return nullptr;
        };
        if (!reader.line(number, raw, w, find, why)) return fail(number, why);
    }
    if (reader.open) return fail(reader.start, "the architecture '" + reader.record.name + "' has no end: a record ends with a line that says `end`");
    return true;
}

// ---------------------------------------------------------- the built-in --

const std::vector<ArchitectureRecord>& builtin_architectures() {
    static const std::vector<ArchitectureRecord> all = [] {
        std::vector<ArchitectureRecord> out;
        std::string error;
        bool classic = read_architectures(builtin_architecture_text(), out, error) && !out.empty();
        if (classic) {
            // (the first is the classic: the numbers every member has by default, under its own note)
            ArchitectureRecord first = out[0];
            first.note.clear();
            classic = first == ArchitectureRecord{};
        }
        if (!classic) {
            std::fprintf(stderr, "spritegen: the built-in architectures do not read: %s\n", error.empty() ? "the first is not the classic" : error.c_str());
            std::abort();
        }
        return out;
    }();
    return all;
}

const ArchitectureRecord* Records::architecture(std::string_view name) const {
    for (const ArchitectureRecord& r : architectures)
        if (r.name == name) return &r;
    return nullptr;
}

const ArchitectureRecord* find_architecture_record(std::string_view name, const Records* own) {
    if (own)
        if (const ArchitectureRecord* r = own->architecture(name)) return r;
    uint64_t seed = 0;
    if (name != "generated" && generated_seed(name, 0, seed)) return &generated_architecture(seed);
    for (const ArchitectureRecord& r : builtin_architectures())
        if (r.name == name) return &r;
    return nullptr;
}

// ---------------------------------------------------------- the registry --

namespace {

struct Registry {
    std::mutex lock;
    std::vector<std::unique_ptr<ArchitectureRecord>> custom;  // those beyond the built-in ones, in the order they came
    std::map<std::string, int> by_text;                       // canonical text -> number
    Registry() {
        int number = 0;
        for (const ArchitectureRecord& r : builtin_architectures()) by_text.emplace(write_record(r), number++);
    }
};

Registry& registry() {
    static Registry reg;
    return reg;
}

}  // namespace

int register_architecture(const ArchitectureRecord& r) {
    Registry& reg = registry();
    const std::vector<ArchitectureRecord>& builtin = builtin_architectures();
    const std::string text = write_record(r);
    const std::lock_guard<std::mutex> hold(reg.lock);
    const auto it = reg.by_text.find(text);
    if (it != reg.by_text.end()) return it->second;
    for (const ArchitectureRecord& b : builtin)
        if (b.name == r.name) return -1;
    reg.custom.push_back(std::make_unique<ArchitectureRecord>(r));
    const int number = static_cast<int>(builtin.size() + reg.custom.size()) - 1;
    reg.by_text.emplace(text, number);
    return number;
}

const ArchitectureRecord& architecture_record(int number) {
    const std::vector<ArchitectureRecord>& builtin = builtin_architectures();
    if (number < 0) return builtin[0];
    if (static_cast<std::size_t>(number) < builtin.size()) return builtin[static_cast<std::size_t>(number)];
    Registry& reg = registry();
    const std::lock_guard<std::mutex> hold(reg.lock);
    const std::size_t k = static_cast<std::size_t>(number) - builtin.size();
    return k < reg.custom.size() ? *reg.custom[k] : builtin[0];
}

int architecture_count() {
    Registry& reg = registry();
    const std::lock_guard<std::mutex> hold(reg.lock);
    return static_cast<int>(builtin_architectures().size() + reg.custom.size());
}

bool architecture_number(std::string_view name, const Records* own, uint64_t seed, int& number, std::string& error) {
    const ArchitectureRecord* r = name == "generated" ? &generated_architecture(seed) : find_architecture_record(name, own);
    if (!r) {
        std::string known, mine;
        for (const ArchitectureRecord& b : builtin_architectures()) known += (known.empty() ? "" : ", ") + b.name;
        if (own)
            for (const ArchitectureRecord& a : own->architectures) mine += (mine.empty() ? "" : ", ") + a.name;
        error = "there is no architecture called '" + std::string(name) + "' (built in: " + known + "; " + (mine.empty() ? "" : "of your own: " + mine + "; ") +
                "generated-N is the one that seed N makes, generated the one of the map's seed; or one of your own: define architecture NAME ... end)";
        return false;
    }
    const int n = register_architecture(*r);
    if (n < 0) {
        error = "'" + std::string(name) + "' is the name of a built-in architecture: an architecture of your own needs a name of its own";
        return false;
    }
    number = n;
    return true;
}

}  // namespace spritegen::tiles
