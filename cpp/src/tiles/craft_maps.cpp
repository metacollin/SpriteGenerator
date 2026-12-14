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
        if (k > kCatalogue[role]) {
            why = "a catalogue has " + std::to_string(kCatalogue[role]) + " " + name + (kCatalogue[role] == 1 ? "" : "s") + ": there is no " + said.kind;
            return false;
        }
        // (without a number: the object's seed chooses, and that is its place's if it says none)
        if (k == 0) k = 1 + static_cast<int>(mix64(settled_object(said, spec.seed).seed ^ salt("catalogue")) % static_cast<uint64_t>(kCatalogue[role]));
        if (plain_craft(*craft)) {
            // the plain craft: the hand-made crates and barrels, lamps and signs
            if (role == 3) {
                why = "the plain craft has no monuments: `object " + said.kind + "` wants another craft";
                return false;
            }
            placed.kind = role == 0 ? (k % 2 ? "crate" : "barrel") : role == 1 ? "lamp" : "sign";
            if (role == 1) placed.wall = (k - 1) % 2;  // (one make of lamp to a number)
            return true;
        }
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

// The tiles of a map that something stands or lies on, and those of its ground.
struct Tiles {
    const MapSpec& spec;
    std::vector<uint8_t> taken;
    explicit Tiles(const MapSpec& s) : spec(s), taken(static_cast<std::size_t>(s.W) * static_cast<std::size_t>(s.H), 0) {
        for (const Building& b : s.buildings)
            for (const Box& g : building_ground(b, s.seed, s.tile)) take(g.x0, g.y0, g.x1, g.y1);
        for (const Building& b : s.objects) take(b.x, b.y, b.x + b.w, b.y + b.h);
        for (const MapLines& l : s.lines)
            if (l.on.size() == taken.size())
                for (std::size_t i = 0; i < taken.size(); ++i) taken[i] = taken[i] || l.on[i];
        for (const PoleLine& p : s.poles)
            for (const auto& [i, j] : pole_sites(p, s.tile)) take(i, j, i + 1, j + 1);
    }
    void take(int x0, int y0, int x1, int y1) {
        for (int j = std::max(0, y0); j < std::min(spec.H, y1); ++j)
            for (int i = std::max(0, x0); i < std::min(spec.W, x1); ++i) taken[static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(i)] = 1;
    }
    bool inside(int i, int j) const { return i >= 0 && j >= 0 && i < spec.W && j < spec.H; }
    bool free(int i, int j) const { return inside(i, j) && !taken[static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(i)]; }
    // the ground of a tile, if its four corners have one ground; else -1
    int ground(int i, int j) const {
        if (!inside(i, j) || spec.layers.empty()) return -1;
        const std::vector<uint8_t>& g = spec.layers[0].ground;
        const std::size_t W1 = static_cast<std::size_t>(spec.W) + 1, at = static_cast<std::size_t>(j) * W1 + static_cast<std::size_t>(i);
        if (g.size() != W1 * (static_cast<std::size_t>(spec.H) + 1)) return -1;
        return g[at] == g[at + 1] && g[at] == g[at + W1] && g[at] == g[at + W1 + 1] ? g[at] : -1;
    }
    // a tile before a door: in the columns of the door of a building whose front is at most three rows north of it, or one
    // column either side (as the lamps of the town keep clear of doors)
    bool before_door(int i, int j) const {
        for (const Building& b : spec.buildings) {
            if (b.y + b.h > j || b.y + b.h < j - 3 || i < b.x - 1 || i > b.x + b.w) continue;
            const std::vector<BuildingOpening> openings = building_openings(b, spec.seed);
            if (openings.empty()) continue;
            if (i >= openings[0].x0 / 32 - 1 && i <= (openings[0].x1 - 1) / 32 + 1) return true;
        }
        return false;
    }
};

Building role_object(const std::string& kind, int x, int y) {
    Building b;
    b.kind = kind;
    b.x = x, b.y = y, b.w = 1, b.h = 1;
    return b;
}

// The tile in the middle of the tiles of one ground (of its largest box, by its corners): an open place. False if the
// map has no such tile that is free.
bool middle_of(const Tiles& t, int ground, int& x, int& y) {
    int x0 = t.spec.W, y0 = t.spec.H, x1 = -1, y1 = -1;
    for (int j = 0; j < t.spec.H; ++j)
        for (int i = 0; i < t.spec.W; ++i)
            if (t.ground(i, j) == ground) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
    if (x1 < 0) return false;
    const int cx = (x0 + x1) / 2, cy = (y0 + y1 + 1) / 2;
    // the middle, or the free tile of that ground nearest to it (west before east, north before south)
    int best = -1;
    for (int j = y0; j <= y1; ++j)
        for (int i = x0; i <= x1; ++i) {
            if (t.ground(i, j) != ground || !t.free(i, j)) continue;
            const int d = (i - cx) * (i - cx) + (j - cy) * (j - cy);
            if (best < 0 || d < best) best = d, x = i, y = j;
        }
    return best >= 0;
}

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
    // its containers where crates, barrels and goods stand, its lights where lamps stand, its markers where signs stand
    std::vector<Building> objects;
    for (const Building& b : spec.objects) {
        if (b.kind == "crate" || b.kind == "barrel") {
            objects.push_back(role_object("container", b.x, b.y));
        } else if (b.kind == "goods") {
            for (int i = 0; i < b.w; ++i) objects.push_back(role_object("container", b.x + i, b.y));
        } else if (b.kind == "lamp") {
            // (the lamps of one make are one light of the catalogue: a street keeps its kind)
            objects.push_back(role_object(b.wall >= 0 ? "light " + std::to_string(1 + b.wall % kCatalogue[1]) : "light", b.x, b.y));
        } else if (b.kind == "sign") {
            objects.push_back(role_object("marker", b.x, b.y));
        } else {
            objects.push_back(b);
            continue;
        }
        objects.back().seed = b.seed;
    }
    spec.objects = objects;
    Tiles t(spec);
    const auto place = [&](const std::string& kind, int i, int j) {
        spec.objects.push_back(role_object(kind, i, j));
        t.take(i, j, i + 1, j + 1);
    };
    if (scene == "town") {
        enum : int { kWater, kDirt, kGrass, kCobble, kMosaic, kGlazed };
        // goods landed on the quay: containers between the lights that stand in a column, one behind another, a tile clear
        // of each light
        std::vector<Building> lights;
        for (const Building& b : spec.objects)
            if (b.kind.substr(0, 5) == "light") lights.push_back(b);
        for (const Building& a : lights)
            for (const Building& b : lights) {
                if (b.x != a.x || b.y <= a.y || b.y - a.y > 6) continue;
                bool between = false;  // (no other light between the two)
                for (const Building& c : lights) between = between || (c.x == a.x && c.y > a.y && c.y < b.y);
                if (between) continue;
                const uint64_t h = mix64(spec.seed ^ mix64(salt("quay goods") + static_cast<uint64_t>(a.x) * 0x10001ull + static_cast<uint64_t>(a.y) * 0x1000193ull));
                const int room = b.y - a.y - 3, count = room < 1 ? 0 : 1 + static_cast<int>(h % static_cast<uint64_t>(std::min(room, 2)));
                const int first = a.y + 2 + (room > count ? static_cast<int>((h >> 8) % static_cast<uint64_t>(room - count + 1)) : 0);
                for (int j = first; j < first + count; ++j)
                    if (t.free(a.x, j) && t.ground(a.x, j) == kCobble && !t.before_door(a.x, j)) place("container", a.x, j);
            }
        // one monument on the court of glazed tiles in the square
        int x = 0, y = 0;
        if (middle_of(t, kGlazed, x, y)) place("monument", x, y);
    } else if (scene == "village") {
        enum : int { kWater, kDirt, kGrass, kCobble, kPlanks, kRug, kRug2, kRoof };
        // one monument in the middle of the cobbled square, and a light at two of its corners
        int x = 0, y = 0;
        if (middle_of(t, kCobble, x, y)) {
            int x0 = spec.W, y0 = spec.H, x1 = -1, y1 = -1;
            for (int j = 0; j < spec.H; ++j)
                for (int i = 0; i < spec.W; ++i)
                    if (t.ground(i, j) == kCobble) x0 = std::min(x0, i), y0 = std::min(y0, j), x1 = std::max(x1, i), y1 = std::max(y1, j);
            place("monument", x, y);
            if (t.free(x1, y0) && t.ground(x1, y0) == kCobble) place("light 1", x1, y0);
            if (t.free(x0, y1) && t.ground(x0, y1) == kCobble) place("light 2", x0, y1);
        }
        // containers by its huts: on the grass a tile clear of a hut's south side, from its east end on, else of its east
        // or its west side; at some huts two
        std::vector<uint8_t> seen(static_cast<std::size_t>(spec.W) * static_cast<std::size_t>(spec.H), 0);
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                if (t.ground(i, j) != kRoof || seen[static_cast<std::size_t>(j) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(i)]) continue;
                // (a hut is a box of roof: from its north-west tile east and south)
                int x1 = i, y1 = j;
                while (t.ground(x1 + 1, j) == kRoof) ++x1;
                while (t.ground(i, y1 + 1) == kRoof) ++y1;
                for (int v = j; v <= y1; ++v)
                    for (int u = i; u <= x1; ++u) seen[static_cast<std::size_t>(v) * static_cast<std::size_t>(spec.W) + static_cast<std::size_t>(u)] = 1;
                const uint64_t h = mix64(spec.seed ^ mix64(salt("hut goods") + static_cast<uint64_t>(i) * 0x10001ull + static_cast<uint64_t>(j) * 0x1000193ull));
                std::vector<std::pair<int, int>> where;
                for (int u = x1 + 1; u >= i - 1; --u) where.push_back({u, y1 + 2});
                for (int v = y1 + 1; v >= j; --v) where.push_back({x1 + 2, v});
                for (int v = y1 + 1; v >= j; --v) where.push_back({i - 2, v});
                int count = 1 + static_cast<int>(h % 2);
                for (const auto& [u, v] : where)
                    if (count > 0 && t.free(u, v) && t.ground(u, v) == kGrass) place("container", u, v), --count;
            }
        // a marker by the road where it comes in from the west: on the grass north of it
        for (int i = 2; i < std::min(spec.W, 6); ++i) {
            int road = -1;
            for (int j = 0; j < spec.H && road < 0; ++j)
                if (t.ground(i, j) == kDirt) road = j;
            bool placed = false;
            for (int j = road - 1; road > 0 && j >= std::max(0, road - 3) && !placed; --j)
                if (t.free(i, j) && t.ground(i, j) == kGrass) place("marker", i, j), placed = true;
            if (placed) break;
        }
    }
    // (what the files hold besides is not in the map yet: a biome of one's own or the archetypes of a mix; the map is
    // checked as it will be with them carried)
    if (known) {
        MapSpec whole = spec;
        return carry_records(whole, *known, error) && check_map(whole, error);
    }
    return check_map(spec, error);
}

}  // namespace spritegen::tiles
