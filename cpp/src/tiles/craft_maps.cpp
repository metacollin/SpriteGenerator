// Things and crafts in maps and scenes (see craft.hpp): the `object` lines of
// a map that name a thing of a record or a role of the map's craft, the
// records a map carries for them, and a scene's map in a craft.
//
// A map keeps what its text says: an object whose kind is the name of a thing
// ("urn", "generated-7 light 2") or a role of the map's craft ("container",
// "light 2"). Where the map is checked, drawn or baked, map_objects() makes of
// each the object that is drawn: the thing of the record, registered.
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "spritegen/rng.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/buildings.hpp"
#include "spritegen/tiles/craft.hpp"
#include "spritegen/tiles/lines.hpp"
#include "spritegen/tiles/objects.hpp"
#include "spritegen/tiles/sheets.hpp"

namespace spritegen::tiles {

namespace {

std::vector<std::string_view> words_in(std::string_view s) {
    std::vector<std::string_view> out;
    for (std::size_t pos = 0; pos < s.size();) {
        const std::size_t a = s.find_first_not_of(" \t", pos);
        if (a == std::string_view::npos) break;
        const std::size_t e = s.find_first_of(" \t", a);
        out.push_back(s.substr(a, e == std::string_view::npos ? std::string_view::npos : e - a));
        pos = e == std::string_view::npos ? s.size() : e;
    }
    return out;
}

bool whole_number(std::string_view t, uint64_t& out) {
    if (t.empty()) return false;
    const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), out);
    return ec == std::errc() && end == t.data() + t.size();
}

// "light", "light 2": a role, and the number of a thing of the catalogue (0: the object's seed chooses).
bool role_words(std::string_view kind, int& role, int& k) {
    const std::vector<std::string_view> w = words_in(kind);
    if (w.empty() || w.size() > 2 || find_role(w[0]) < 0) return false;
    uint64_t n = 0;
    if (w.size() == 2 && (!whole_number(w[1], n) || n < 1 || n > 1000)) return false;
    role = find_role(w[0]);
    k = static_cast<int>(n);
    return true;
}

std::string craft_names(const Records& own) {
    std::string known;
    for (const CraftRecord& c : craft_builtin_records().crafts) known += (known.empty() ? "" : ", ") + c.name;
    for (const CraftRecord& c : own.crafts) known += ", " + c.name;
    return known;
}

}  // namespace

// ---------------------------------------------------------- object lines --

bool read_thing_object(std::string_view text, Building& b, std::string& error) {
    std::vector<std::string_view> w = words_in(text);
    uint64_t seed = 0, x = 0, y = 0;
    // (its seed, if it says one, ends the line)
    if (w.size() >= 2 && w[w.size() - 2] == "seed") {
        if (!whole_number(w.back(), seed) || seed == 0) {
            error = "an object's seed is a whole number above 0";
            return true;
        }
        w.resize(w.size() - 2);
    }
    // a name of one word or more, then the place: the last two numbers
    if (w.size() < 3 || !whole_number(w[w.size() - 2], x) || !whole_number(w.back(), y) || x > 4096 || y > 4096) return false;
    std::string name;
    for (std::size_t i = 0; i + 2 < w.size(); ++i) name += (i ? " " : "") + std::string(w[i]);
    b = Building{};
    b.kind = name;
    b.x = static_cast<int>(x), b.y = static_cast<int>(y), b.w = 1, b.h = 1;
    b.seed = seed;
    return true;
}

std::string write_thing_object(const Building& b) {
    return "object " + b.kind + " " + std::to_string(b.x) + " " + std::to_string(b.y) + (b.seed ? " seed " + std::to_string(b.seed) : "") + "\n";
}

// ------------------------------------------------------- the map's craft --

const CraftRecord* map_craft(const MapSpec& spec, uint64_t* seed) {
    if (spec.craft.empty()) return nullptr;
    // (`generated-N` has the catalogue of seed N, `generated` that of the map's seed; any other craft that of the map's seed)
    uint64_t s = spec.seed;
    if (seed) *seed = s;
    if (const CraftRecord* own = spec.records.craft(spec.craft)) return own;
    if (generated_seed(spec.craft, spec.seed, s)) {
        if (seed) *seed = s;
        return &generated_craft(s);
    }
    return craft_builtin_records().craft(spec.craft);
}

bool check_map_craft(const MapSpec& spec, std::string& error) {
    if (spec.craft.empty() || map_craft(spec)) return true;
    error = "no craft called '" + spec.craft + "' (there are: " + craft_names(spec.records) + "; and generated-N, the craft that seed N makes, or generated, that of the map's seed)";
    return false;
}

bool map_object(const MapSpec& spec, const Building& said, Building& placed, std::string& why) {
    placed = said;
    if (said.thing >= 0 || find_object_kind(said.kind)) return true;
    int role = -1, k = 0;
    const ObjectRecord* record = nullptr;
    if (role_words(said.kind, role, k)) {
        const std::string name = role_name(role);
        uint64_t seed = 0;
        const CraftRecord* craft = map_craft(spec, &seed);
        if (spec.craft.empty()) {
            why = "`object " + said.kind + "` stands for a thing of the map's craft, and the map names none: say `craft NAME` (there are: " + craft_names(spec.records) + ", generated-N)";
            return false;
        }
        if (!craft) return check_map_craft(spec, why);
        if (plain_craft(*craft)) {
            // the plain craft: the hand-made crates and barrels, lamps and signs, machines, boilers and tanks, consoles, racks,
            // antennas and coils
            static const int kPlain[kThingRoles] = {2, 2, 1, 0, 2, 2, 4, 0};
            if (kPlain[role] == 0) {
                why = "the plain craft has no " + name + "s: `object " + said.kind + "` wants another craft";
                return false;
            }
            if (k == 0) k = 1 + static_cast<int>(mix64(settled_object(said, spec.seed).seed ^ salt("catalogue")) % static_cast<uint64_t>(kPlain[role]));
            static const char* const kKinds[kThingRoles][4] = {{"crate", "barrel"}, {"lamp", "lamp"}, {"sign"}, {}, {"machine", "engine"}, {"boiler", "tank"}, {"console", "rack", "antenna", "coil"}, {}};
            placed.kind = kKinds[role][(k - 1) % kPlain[role]];
            if (role == 1) placed.wall = (k - 1) % 2;  // (one make of lamp to a number)
            if (const ObjectKind* kind = find_object_kind(placed.kind)) placed.w = kind->w, placed.h = kind->h;
            return true;
        }
        const int count = catalogue_count(*craft, role);
        if (k > count || count == 0) {
            why = "the catalogue of " + craft->name + " has " + std::to_string(count) + " " + name + (count == 1 ? "" : "s") + ": there is no " + said.kind;
            return false;
        }
        // (without a number: the object's seed chooses, and that is its place's if it says none)
        if (k == 0) k = 1 + static_cast<int>(mix64(settled_object(said, spec.seed).seed ^ salt("catalogue")) % static_cast<uint64_t>(count));
        record = catalogue_thing(*craft, seed, role, k);
    } else {
        record = find_object_record(said.kind, &spec.records);
    }
    if (!record) {
        std::string known, things;
        for (const ObjectKind& kind : object_kinds()) known += (known.empty() ? "" : ", ") + std::string(kind.name);
        for (const ObjectRecord& r : craft_builtin_records().objects) things += (things.empty() ? "" : ", ") + r.name;
        for (const ObjectRecord& r : spec.records.objects) things += ", " + r.name;
        why = "no kind of object called '" + said.kind + "' (there are: " + known + "; the things of records: " + things +
              "; and container, light, marker and monument, with a number or without, for a thing of the map's craft)";
        return false;
    }
    placed = thing_object(*record, said.x, said.y);
    placed.seed = said.seed;
    return true;
}

std::vector<Building> map_objects(const MapSpec& spec) {
    std::vector<Building> out;
    out.reserve(spec.objects.size());
    for (const Building& said : spec.objects) {
        Building placed;
        std::string why;
        if (map_object(spec, said, placed, why)) out.push_back(placed);
    }
    return out;
}

void carry_things(const MapSpec& spec, const Records& known, Records& more) {
    // the records of the things its objects name, and of its craft, where they are not the map's own, built in or the generator's
    for (const Building& b : spec.objects) {
        const ObjectRecord* r = nullptr;
        int role = -1, k = 0;
        if (b.thing >= 0) r = &thing_record(b.thing);
        else if (!find_object_kind(b.kind) && !role_words(b.kind, role, k)) r = known.object(b.kind);
        if (!r || r->name.empty() || generator_name(r->name) || spec.records.object(r->name) || more.object(r->name) || craft_builtin_records().object(r->name)) continue;
        more.objects.push_back(*r);
    }
    if (!spec.craft.empty() && !generator_name(spec.craft) && !spec.records.craft(spec.craft) && !craft_builtin_records().craft(spec.craft))
        if (const CraftRecord* c = known.craft(spec.craft)) more.crafts.push_back(*c);
}

// ------------------------------------------------------ a scene in a craft --

namespace {

// What the grounds of a scene's stack are to its things: its ways (roads, streets, paths, walks, decks: nothing stands
// on them), where things may stand, and water (a quay is open ground beside it).
struct SceneGrounds {
    std::vector<int> ways, open, water;
};

SceneGrounds grounds_of(std::string_view stack) {
    if (stack == "top" || stack == "raised") return {{3}, {2, 4, 5, 6}, {0, 1}};
    if (stack == "village") return {{1}, {2, 3, 4}, {0}};
    if (stack == "badlands") return {{3}, {1, 2}, {0}};
    if (stack == "woods") return {{1}, {3, 4}, {0}};
    if (stack == "town") return {{3}, {2, 4, 5}, {0}};
    if (stack == "winter") return {{2, 5}, {3, 4}, {0, 1}};
    if (stack == "works") return {{3}, {1, 2}, {0}};
    if (stack == "station") return {{2, 3}, {1}, {}};
    return {{}, {}, {}};
}

bool among(const std::vector<int>& list, int v) { return std::find(list.begin(), list.end(), v) != list.end(); }

// Sets a sample map with a craft's things, by the scene's rules: its hand-made kinds become the craft's (in the yards
// of the works and the station too, the pipes and conduits running on into what they feed); then the craft's
// containers by doors, on quays and in yards, its lights along the ways, its markers at crossings and where a way comes
// in, a monument on the largest open place, a cart or a stall beside a way.
class Placer {
public:
    Placer(MapSpec& s, const CraftRecord& c, uint64_t catalogue_seed, std::string_view scene) : spec(s), craft(c), seed(catalogue_seed), scene_(scene) {
        g = grounds_of(spec.layers.empty() ? "" : spec.layers[0].stack);
        taken.assign(static_cast<std::size_t>(spec.W) * static_cast<std::size_t>(spec.H), 0);
        near = taken;
        for (const Building& b : spec.buildings)
            for (const Box& box : building_ground(b, spec.seed, spec.tile)) take(box.x0, box.y0, box.x1, box.y1);
        for (const Building& b : spec.objects) {
            Building placed;
            std::string why;
            if (map_object(spec, b, placed, why)) take(placed.x, placed.y, placed.x + placed.w, placed.y + placed.h);
        }
        for (const MapLines& l : spec.lines)
            if (l.on.size() == taken.size())
                for (std::size_t i = 0; i < taken.size(); ++i) taken[i] = taken[i] || l.on[i];
        for (const PoleLine& pl : spec.poles)
            for (const auto& [i, j] : pole_sites(pl, spec.tile)) take(i, j, i + 1, j + 1);
    }

    // the hand-made kinds become the craft's things
    void replace_kinds() {
        std::vector<Building> objects;
        const std::vector<Building> before = spec.objects;
        spec.objects.clear();
        // (the tiles of the old objects are free again for what takes their place)
        taken.assign(taken.size(), 0);
        for (const Building& b : spec.buildings)
            for (const Box& box : building_ground(b, spec.seed, spec.tile)) take(box.x0, box.y0, box.x1, box.y1);
        for (const MapLines& l : spec.lines)
            if (l.on.size() == taken.size())
                for (std::size_t i = 0; i < taken.size(); ++i) taken[i] = taken[i] || l.on[i];
        for (const PoleLine& pl : spec.poles)
            for (const auto& [i, j] : pole_sites(pl, spec.tile)) take(i, j, i + 1, j + 1);
        // the hand-made kinds that are not replaced keep their tiles first
        for (const Building& b : before)
            if (kind_role(b.kind) < 0) take(b.x, b.y, b.x + b.w, b.y + b.h);
        for (const Building& b : before) {
            int k = 1;
            const int role = kind_role(b.kind, &k);
            if (role < 0) {
                spec.objects.push_back(b);
                continue;
            }
            if (b.kind == "crate" || b.kind == "barrel" || b.kind == "goods") {
                // containers where crates, barrels and goods stood, on each tile of goods (where none fits, the kind opened
                // to the craft)
                for (int i = 0; i < b.w; ++i)
                    if (!place_at(0, 0, b.x + i, b.y + b.h - 1, b.seed, false)) opened(b, b.x + i, b.y + b.h - 1);
                continue;
            }
            if (b.kind == "lamp") lamps_.push_back(b);
            if (b.kind == "lamp" || b.kind == "sign") {
                // (the lamps of one make are one light of the catalogue: a street keeps its kind)
                const int want = b.kind == "lamp" && b.wall >= 0 ? 1 + b.wall % std::max(1, catalogue_count(craft, 1)) : 0;
                if (!place_at(role, want, b.x, b.y, b.seed, false) && !place_at(role, 0, b.x, b.y, b.seed, false)) opened(b, b.x, b.y);
                continue;
            }
            // the yards: the craft's machinery, vessels and instruments where the kinds stood, their fronts on the same
            // row and their middles over the same column, so that the pipe or the conduit that fed the kind runs on into
            // them; a thing that does not fit there gives way to another of its role, and if none fits, to the hand-made
            // kind opened to the craft, on the kind's own ground
            const int col = b.x + (b.w - 1) / 2, front = b.y + b.h - 1;
            const int count = catalogue_count(craft, role);
            bool done = false;
            for (int t = 0; t < count && !done; ++t) {
                const int kk = (k - 1 + t) % count + 1;
                const ObjectRecord* r = catalogue_thing(craft, seed, role, kk);
                if (!r) continue;
                done = place_record_at(role, kk, *r, col - (r->w - 1) / 2, front - (r->h - 1), b.seed, b.kind);
            }
            if (!done) {
                // (a thing stands on at most three tiles by three: a boiler or a rack of four is opened on three of them)
                const ObjectRecord made = made_thing(craft, b.kind, std::min(b.w, 3), std::min(b.h, 3));
                carry(made);
                Building o;
                o.kind = made.name, o.x = b.x + (b.w - made.w) / 2, o.y = b.y + (b.h - made.h), o.w = 1, o.h = 1, o.seed = b.seed;
                spec.objects.push_back(o);
                take(b.x, b.y, b.x + b.w, b.y + b.h);
            }
        }
    }

    // the record of a hand-made kind opened to the craft goes with the map, unless the generator makes it by its name (a
    // generated craft's: `generated-4 lamp 1 by 1`)
    void carry(const ObjectRecord& made) {
        if (!generator_name(made.name) && !spec.records.object(made.name)) spec.records.objects.push_back(made);
    }

    // the hand-made kind opened to the craft, on a tile of its own (where no thing of its role fits)
    void opened(const Building& b, int x, int y) {
        if (!free(x, y)) return;
        const ObjectRecord made = made_thing(craft, b.kind, 1, 1);
        carry(made);
        Building o;
        o.kind = made.name, o.x = x, o.y = y, o.w = 1, o.h = 1, o.seed = b.seed;
        spec.objects.push_back(o);
        mark(x, y, 1, 1);
    }

    // places for the things of every role, by the scene's rules
    void lay_out() {
        if (scene_ == "town") town();
        if (scene_ == "village") village();
        containers_by_doors();
        quays();
        lights_along_ways();
        markers_at_crossings();
        monument();
        carts();
    }

private:
    MapSpec& spec;
    const CraftRecord& craft;
    uint64_t seed;
    std::string scene_;
    SceneGrounds g;
    std::vector<uint8_t> taken, near;
    std::vector<Building> lamps_;  // where the lamps of the scene stood
    int next_[kThingRoles] = {0, 0, 0, 0, 0, 0, 0, 0};

    std::size_t at(int i, int j) const { return static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(i); }
    bool inside(int i, int j) const { return i >= 0 && j >= 0 && i < spec.W && j < spec.H; }
    void take(int x0, int y0, int x1, int y1) {
        for (int j = std::max(0, y0); j < std::min(spec.H, y1); ++j)
            for (int i = std::max(0, x0); i < std::min(spec.W, x1); ++i) taken[at(i, j)] = 1;
    }
    // the ground of a tile, if its four corners have one ground; else -1
    int ground(int i, int j) const {
        if (!inside(i, j) || spec.layers.empty()) return -1;
        const std::vector<uint8_t>& gr = spec.layers[0].ground;
        const std::size_t W1 = static_cast<std::size_t>(spec.W) + 1, a = static_cast<std::size_t>(j) * W1 + static_cast<std::size_t>(i);
        if (gr.size() != W1 * (static_cast<std::size_t>(spec.H) + 1)) return -1;
        return gr[a] == gr[a + 1] && gr[a] == gr[a + W1] && gr[a] == gr[a + W1 + 1] ? gr[a] : -1;
    }
    // any corner of a tile on a ground of the list
    bool touches(int i, int j, const std::vector<int>& list) const {
        if (!inside(i, j) || spec.layers.empty()) return false;
        const std::vector<uint8_t>& gr = spec.layers[0].ground;
        const std::size_t W1 = static_cast<std::size_t>(spec.W) + 1, a = static_cast<std::size_t>(j) * W1 + static_cast<std::size_t>(i);
        if (gr.size() != W1 * (static_cast<std::size_t>(spec.H) + 1)) return false;
        for (const std::size_t q : {a, a + 1, a + W1, a + W1 + 1})
            if (among(list, gr[q])) return true;
        return false;
    }
    bool way(int i, int j) const { return inside(i, j) && touches(i, j, g.ways); }
    bool open(int i, int j) const { return inside(i, j) && among(g.open, ground(i, j)) && !touches(i, j, g.ways) && !touches(i, j, g.water); }
    bool free(int i, int j) const { return inside(i, j) && !taken[at(i, j)]; }
    // a tile before a door: in the columns of the door of a building whose front is at most three rows north of it, or one
    // column either side
    bool before_door(int i, int j) const {
        for (const Building& b : spec.buildings) {
            if (b.y + b.h > j || b.y + b.h < j - 3 || i < b.x - 1 || i > b.x + b.w) continue;
            const std::vector<BuildingOpening> openings = building_openings(b, spec.seed);
            if (openings.empty()) continue;
            if (i >= openings[0].x0 / 32 - 1 && i <= (openings[0].x1 - 1) / 32 + 1) return true;
        }
        return false;
    }
    // a thing of a record fits at (x, y): its ground inside, free and open, before no door, clear of what was placed
    bool fits(const ObjectRecord& r, int x, int y, bool spaced, bool any_ground = false) const {
        for (int j = y; j < y + r.h; ++j)
            for (int i = x; i < x + r.w; ++i) {
                if (!free(i, j) || (!any_ground && !open(i, j)) || before_door(i, j)) return false;
                if (spaced && near[at(i, j)]) return false;
            }
        return true;
    }
    void mark(int x, int y, int w, int h) {
        take(x, y, x + w, y + h);
        for (int j = y - 1; j <= y + h; ++j)
            for (int i = x - 1; i <= x + w; ++i)
                if (inside(i, j)) near[at(i, j)] = 1;
    }
    // the next thing of a role, by turns (a number: that one)
    const ObjectRecord* thing_of(int role, int& k) {
        const int count = catalogue_count(craft, role);
        if (count == 0) return nullptr;
        if (k <= 0) k = next_[role] % count + 1, ++next_[role];
        return catalogue_thing(craft, seed, role, k);
    }
    bool place_record_at(int role, int k, const ObjectRecord& r, int x, int y, uint64_t obj_seed, const std::string& yard_kind) {
        for (int j = y; j < y + r.h; ++j)
            for (int i = x; i < x + r.w; ++i)
                if (!free(i, j)) return false;
        if (!yard_kind.empty() && (x < 0 || y < 0 || x + r.w > spec.W || y + r.h > spec.H)) return false;
        Building o;
        o.kind = std::string(role_name(role)) + " " + std::to_string(k);
        o.x = x, o.y = y, o.w = 1, o.h = 1, o.seed = obj_seed;
        spec.objects.push_back(o);
        mark(x, y, r.w, r.h);
        return true;
    }
    // a thing of a role at (x, y) (its foot's row: y the last row of its ground), if it fits; tried at the tiles about it
    bool place_at(int role, int k, int x, int y, uint64_t obj_seed, bool spaced) {
        // the thing asked for, or the one whose turn it is; if it does not fit there, the next of the role that does
        const int count = catalogue_count(craft, role);
        if (count == 0) return false;
        const int first = k > 0 ? k : next_[role] % count + 1;
        for (int t = 0; t < count; ++t) {
            const int kk = (first - 1 + t) % count + 1;
            const ObjectRecord* r = catalogue_thing(craft, seed, role, kk);
            if (!r) continue;
            const int y0 = y - (r->h - 1);
            for (int dx = 0; dx >= -(r->w - 1); --dx)
                if (fits(*r, x + dx, y0, spaced, !spaced) && place_record_at(role, kk, *r, x + dx, y0, obj_seed, "")) {
                    if (k <= 0) ++next_[role];
                    return true;
                }
        }
        return false;
    }
    bool place(int role, int x, int y) { return place_at(role, 0, x, y, 0, true); }

    // ---- the rules of the scenes
    void town() {
        // goods landed on the quay: containers between the lamps that stood in a column, a tile clear of each
        const std::vector<Building>& lights = lamps_;
        for (const Building& a : lights)
            for (const Building& b : lights) {
                if (b.x != a.x || b.y <= a.y || b.y - a.y > 6) continue;
                bool between = false;
                for (const Building& c : lights) between = between || (c.x == a.x && c.y > a.y && c.y < b.y);
                if (between) continue;
                const uint64_t h = mix64(spec.seed ^ mix64(salt("quay goods") + static_cast<uint64_t>(a.x) * 0x10001ull + static_cast<uint64_t>(a.y) * 0x1000193ull));
                const int room = b.y - a.y - 3, count = room < 1 ? 0 : 1 + static_cast<int>(h % static_cast<uint64_t>(std::min(room, 2)));
                const int first = a.y + 2 + (room > count ? static_cast<int>((h >> 8) % static_cast<uint64_t>(room - count + 1)) : 0);
                for (int j = first; j < first + count; ++j)
                    if (free(a.x, j) && ground(a.x, j) == 3 && !before_door(a.x, j)) place_at(0, 0, a.x, j, 0, false);
            }
    }
    void village() {
        // a light at two corners of the cobbled square; containers by the huts
        int x0 = spec.W, y0 = spec.H, x1 = -1, y1 = -1;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i)
                if (ground(i, j) == 3) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
        if (x1 >= 0) {
            if (free(x1, y0)) place_at(1, 1, x1, y0, 0, false);
            if (free(x0, y1)) place_at(1, 2 <= catalogue_count(craft, 1) ? 2 : 1, x0, y1, 0, false);
        }
        std::vector<uint8_t> seen(taken.size(), 0);
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                if (ground(i, j) != 7 || seen[at(i, j)]) continue;
                int xe = i, ye = j;
                while (ground(xe + 1, j) == 7) ++xe;
                while (ground(i, ye + 1) == 7) ++ye;
                for (int v = j; v <= ye; ++v)
                    for (int u = i; u <= xe; ++u) seen[at(u, v)] = 1;
                const uint64_t h = mix64(spec.seed ^ mix64(salt("hut goods") + static_cast<uint64_t>(i) * 0x10001ull + static_cast<uint64_t>(j) * 0x1000193ull));
                std::vector<std::pair<int, int>> where;
                for (int u = xe + 1; u >= i - 1; --u) where.push_back({u, ye + 2});
                for (int v = ye + 1; v >= j; --v) where.push_back({xe + 2, v});
                for (int v = ye + 1; v >= j; --v) where.push_back({i - 2, v});
                int count = 1 + static_cast<int>(h % 2);
                for (const auto& [u, v] : where)
                    if (count > 0 && free(u, v) && open(u, v) && place(0, u, v)) --count;
            }
    }
    // containers by the doors of buildings: beside the way in, on the row before the front
    void containers_by_doors() {
        int placed = 0;
        for (const Building& b : spec.buildings) {
            if (placed >= 4) break;
            const std::vector<BuildingOpening> openings = building_openings(b, spec.seed);
            if (openings.empty()) continue;
            const int d0 = openings[0].x0 / 32 - 2, d1 = (openings[0].x1 - 1) / 32 + 2, row = b.y + b.h;
            for (const int i : {d1, d0})
                if (inside(i, row) && free(i, row) && open(i, row) && place(0, i, row)) {
                    ++placed;
                    break;
                }
        }
    }
    // containers on the quays: open ground beside water, a few spread along it
    void quays() {
        if (g.water.empty()) return;
        std::vector<std::pair<int, int>> spots;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                if (!open(i, j) || !free(i, j)) continue;
                bool shore = false;
                for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) shore = shore || touches(i + dx, j + dy, g.water);
                if (shore) spots.push_back({i, j});
            }
        if (spots.empty()) return;
        const int want = std::clamp(static_cast<int>(spots.size()) / 8, 1, 3);
        for (int k = 0; k < want; ++k) {
            const auto& [i, j] = spots[(spots.size() * (2 * k + 1)) / (2 * want)];
            place(0, i, j);
        }
    }
    // lights along the ways: on open ground beside them, every few tiles along
    void lights_along_ways() {
        if (g.ways.empty()) return;
        const int most = std::max(2, spec.W * spec.H / 90), every = 7;
        int placed = 0, run = every / 2;
        for (int j = 0; j < spec.H && placed < most; ++j)
            for (int i = 0; i < spec.W && placed < most; ++i) {
                if (!way(i, j) || touches(i, j, g.water)) continue;
                if (++run < every) continue;
                for (const auto& [dx, dy] : {std::pair<int, int>{0, -1}, {0, 1}, {-1, 0}, {1, 0}})
                    if (open(i + dx, j + dy) && free(i + dx, j + dy) && place(1, i + dx, j + dy)) {
                        ++placed, run = 0;
                        break;
                    }
            }
    }
    // markers where ways cross, and where a way comes in from the edge of the map
    void markers_at_crossings() {
        if (g.ways.empty()) return;
        int placed = 0;
        const auto beside = [&](int i, int j) {
            for (const auto& [dx, dy] : {std::pair<int, int>{1, -1}, {-1, -1}, {1, 1}, {-1, 1}, {0, -1}, {0, 1}})
                if (open(i + dx, j + dy) && free(i + dx, j + dy) && place(2, i + dx, j + dy)) return true;
            return false;
        };
        for (int j = 1; j + 1 < spec.H && placed < 2; ++j)
            for (int i = 1; i + 1 < spec.W && placed < 2; ++i) {
                if (!way(i, j)) continue;
                const int n = way(i + 1, j) + way(i - 1, j) + way(i, j + 1) + way(i, j - 1);
                if (n >= 3 && !way(i + 1, j + 1) && beside(i, j)) ++placed;
            }
        for (int i = 0; i < spec.W && placed < 3; ++i)
            for (const int j : {0, spec.H - 1})
                if (way(i, j) && placed < 3 && beside(i, j)) ++placed;
        for (int j = 0; j < spec.H && placed < 3; ++j)
            for (const int i : {0, spec.W - 1})
                if (way(i, j) && placed < 3 && beside(i, j)) ++placed;
    }
    // a monument on the largest open place, as near its middle as it fits
    void monument() {
        std::vector<int> label(taken.size(), -1);
        int best = -1, best_size = 0;
        std::vector<std::pair<int, int>> sums;
        int labels = 0;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                if (label[at(i, j)] >= 0 || !open(i, j) || !free(i, j)) continue;
                std::vector<std::pair<int, int>> stack = {{i, j}}, cells;
                label[at(i, j)] = labels;
                while (!stack.empty()) {
                    const auto [u, v] = stack.back();
                    stack.pop_back();
                    cells.push_back({u, v});
                    for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                        const int a = u + dx, b = v + dy;
                        if (inside(a, b) && label[at(a, b)] < 0 && open(a, b) && free(a, b)) label[at(a, b)] = labels, stack.push_back({a, b});
                    }
                }
                if (static_cast<int>(cells.size()) > best_size) {
                    best_size = static_cast<int>(cells.size()), best = labels;
                    long sx = 0, sy = 0;
                    for (const auto& [u, v] : cells) sx += u, sy += v;
                    sums = {{static_cast<int>(sx / static_cast<long>(cells.size())), static_cast<int>(sy / static_cast<long>(cells.size()))}};
                }
                ++labels;
            }
        if (best < 0 || sums.empty()) return;
        const auto [cx, cy] = sums.front();
        // the free tile of that place nearest its middle where the monument fits
        int k = 0;
        const ObjectRecord* r = thing_of(3, k);
        if (!r) return;
        std::vector<std::pair<int, std::pair<int, int>>> order;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i)
                if (label[at(i, j)] == best) order.push_back({(i - cx) * (i - cx) + (j - cy) * (j - cy), {i, j}});
        std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [d, ij] : order)
            if (fits(*r, ij.first, ij.second, true) && place_record_at(3, k, *r, ij.first, ij.second, 0, "")) return;
    }
    // a cart or a stall beside a way, near the middle of the map
    void carts() {
        if (catalogue_count(craft, 7) == 0) return;
        std::vector<std::pair<int, std::pair<int, int>>> order;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                if (!open(i, j) || !free(i, j)) continue;
                bool beside = g.ways.empty();
                for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) beside = beside || way(i + dx, j + dy);
                if (beside) order.push_back({(2 * i - spec.W) * (2 * i - spec.W) + (2 * j - spec.H) * (2 * j - spec.H), {i, j}});
            }
        std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        int placed = 0;
        for (const auto& [d, ij] : order) {
            if (placed >= 1 + (spec.W * spec.H > 500 ? 1 : 0)) break;
            int k = 0;
            const ObjectRecord* r = thing_of(7, k);
            if (r && fits(*r, ij.first, ij.second - (r->h - 1), true) && place_record_at(7, k, *r, ij.first, ij.second - (r->h - 1), 0, "")) ++placed;
            else if (r) --next_[7];
        }
    }
};

}  // namespace

bool use_craft(MapSpec& spec, std::string_view scene, const std::string& craft, const Records* known, std::string& error) {
    if (craft.empty()) return true;
    MapSpec named = spec;
    named.craft = craft;
    if (known) {
        Records more;
        carry_things(named, *known, more);
        if (!merge_records(named.records, more, error)) return false;
    }
    const CraftRecord* record = map_craft(named);
    if (!record) return check_map_craft(named, error);
    // (the plain craft is the hand-made kinds: the scene stays as it is, to the bit)
    if (plain_craft(*record)) return true;
    spec = named;
    if (scene.empty()) return true;
    uint64_t cseed = spec.seed;
    map_craft(spec, &cseed);
    Placer p(spec, *record, cseed, scene);
    p.replace_kinds();
    p.lay_out();
    // (what the files hold besides is not in the map yet: a biome of one's own or the archetypes of a mix; the map is
    // checked as it will be with them carried)
    if (known) {
        MapSpec whole = spec;
        return carry_records(whole, *known, error) && check_map(whole, error);
    }
    return check_map(spec, error);
}

}  // namespace spritegen::tiles
