// Tile generator checks for things as records, and crafts, the second part
// (see craft.hpp and test_tiles_craft.cpp):
//  * craft_parts: the reference of the kit (craft_reference()) has every kind
//    of part in each of its forms, every limb, layout, motion, dress and
//    material; each of its records draws something of its own at 16, 24 and
//    32 pixels (a part, a material: other than the other forms and materials;
//    a limb, a layout, a dress: other than the thing without it); a motion
//    differs between the frames of its loop, and frame kSmokeFrames is frame
//    0; the same twice
//  * craft_kinds: with `plain` the thirteen hand-made kinds are as they were,
//    to the bit; with every other built-in craft and twenty generated ones
//    each kind is a thing that draws, keeps the hard limits and differs from
//    the plain one; the yards of the works and the station in a craft keep
//    their pipes and conduits running on into what they feed
//  * craft_leanings: at pull 0 the generator gives the crafts it gives
//    without leanings, to the bit; at pull 0.8 the crafts of one set of
//    leanings, and their catalogues, stand closer to each other than to those
//    of a set far from it (measured by craft_leanings: where a craft stands
//    on each axis, from its record and its catalogue); at pull 1 both ends of
//    every range of a craft still occur over some leanings
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/craft.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

long opaque(const Image& img) {
    long n = 0;
    for (std::size_t i = 3; i < img.rgba.size(); i += 4) n += img.rgba[i] != 0;
    return n;
}

Tint day() { return Tint{find_biome("temperate"), 5, 0}; }
Tint dusk() { return Tint{find_biome("twilight"), 5, 0}; }

const uint64_t kStart = 1469598103934665603ULL;
uint64_t add(uint64_t h, const Image& img) {
    const int32_t wh[2] = {img.width, img.height};
    h = sgtest::fnv64(wh, sizeof wh, h);
    return img.rgba.empty() ? h : sgtest::fnv64(img.rgba.data(), img.rgba.size(), h);
}

bool member(const std::vector<const char*>& list, const std::string& word) {
    for (const char* w : list)
        if (word == w) return true;
    return false;
}

// A record of the reference without what it shows: the thing it is shown on.
ObjectRecord without(const CraftReference& c) {
    ObjectRecord r = c.record;
    std::vector<ThingLine> kept;
    if (c.group == "limbs") {
        // the parts before its first arm
        for (const ThingLine& l : r.lines) {
            if (l.word == "arm") break;
            kept.push_back(l);
        }
    } else if (c.group == "layouts") {
        bool joins = false, holds = false;
        for (const ThingLine& l : r.lines) joins = joins || l.word == "join", holds = holds || l.word == "holds";
        // a join: the stacks without it; what is held: the holder alone; a group, a fork, stacks: the first part alone
        bool skip = false;
        for (const ThingLine& l : r.lines) {
            if (joins) {
                if (l.word != "join") kept.push_back(l);
            } else if (holds) {
                if (l.word == "holds") skip = true;
                else if (l.word == "part") skip = false;
                if (!skip) kept.push_back(l);
            } else if (l.word == "part") {
                kept.push_back(l);
                break;
            }
        }
    } else if (c.group == "dress") {
        for (const ThingLine& l : r.lines)
            if (!member(dress_words(), l.word)) kept.push_back(l);
    } else {
        kept = r.lines;
    }
    r.lines = kept;
    r.name += " without";
    return r;
}

}  // namespace

// ================================================================== parts ==

TEST_SUITE(craft_parts) {
    const std::vector<CraftReference>& ref = craft_reference();
    CHECK(ref.size() >= 150, "the reference has %zu records", ref.size());
    // it has every kind of line (but the hand-made kinds and the grammar of machines, which craft_kinds shows), every
    // form of every part, and every material and colour
    std::set<std::string> used;
    std::map<std::string, int> groups;
    for (const CraftReference& c : ref) {
        ++groups[c.group];
        for (const ThingLine& l : c.record.lines) {
            const std::string word = l.word == "hangs" || l.word == "holds" ? "part" : l.word;
            used.insert(word + " " + l.kind);
            std::string form = l.form;
            for (const ThingLineInfo& info : thing_lines())
                if (form.empty() && info.word == l.word && info.kind == l.kind && !info.forms.empty()) form = info.forms[0];
            if (!form.empty()) used.insert(word + " " + l.kind + " " + form);
            if (!l.of.empty()) used.insert("of " + l.of);
        }
    }
    for (const ThingLineInfo& info : thing_lines()) {
        const std::string w = info.word;
        if (w == "made" || w == "machine") continue;
        const std::string key = (w == "hangs" || w == "holds" ? std::string("part") : w) + " " + info.kind;
        CHECK(used.count(key), "the reference has no line `%s`", key.c_str());
        if (w == "part")
            for (const char* f : info.forms) CHECK(used.count(key + " " + f), "the reference has no `%s %s`", key.c_str(), f);
    }
    for (const char* m : thing_materials()) CHECK(used.count(std::string("of ") + m), "the reference has nothing of %s", m);
    for (const char* m : thing_colours()) CHECK(used.count(std::string("of ") + m), "the reference has nothing of %s", m);
    for (const char* g : {"parts", "limbs", "layouts", "motions", "dress", "materials"}) CHECK(groups[g] >= 6, "the reference has %d records of %s", groups[g], g);

    // each draws, the same twice, and something of its own
    std::map<std::string, std::vector<const CraftReference*>> forms;  // the parts by their kind, the materials together
    for (const CraftReference& c : ref) {
        const ObjectRecord& r = c.record;
        CHECK(thing_faults(r).empty(), "the reference %s breaks a hard limit: %s", r.name.c_str(), thing_faults(r).empty() ? "" : thing_faults(r)[0].why.c_str());
        if (c.group == "parts") forms[r.lines.front().kind].push_back(&c);
        if (c.group == "materials") forms["materials"].push_back(&c);
        const bool motion = c.group == "motions";
        const ObjectRecord base = without(c);
        for (const int T : {16, 24, 32}) {
            const Image a = draw_thing(r, motion ? dusk() : day(), 5, 0, 0, T), d = draw_thing(r, dusk(), 5, 1, 0, T);
            CHECK(opaque(a) >= 4, "the reference %s draws nothing at %d", r.name.c_str(), T);
            CHECK(differing(a, draw_thing(r, motion ? dusk() : day(), 5, 0, 0, T)) == 0, "the reference %s draws differently twice at %d", r.name.c_str(), T);
            if (motion) {
                // it moves in its loop, and the loop closes
                bool moves = false;
                for (int f = 1; f < kSmokeFrames && !moves; ++f) moves = differing(a, draw_thing(r, dusk(), 5, 0, f, T)) > 0;
                CHECK(moves, "the motion %s does not move at %d", r.name.c_str(), T);
                CHECK(differing(a, draw_thing(r, dusk(), 5, 0, kSmokeFrames, T)) == 0, "the motion %s: frame %d is not frame 0 at %d", r.name.c_str(), kSmokeFrames, T);
            } else if (base.lines.size() < r.lines.size() && !base.lines.empty()) {
                // a limb, a layout, a dress: the thing without it draws otherwise, by day or at dusk
                const long by_day = differing(a, draw_thing(base, day(), 5, 0, 0, T)), at_dusk = differing(d, draw_thing(base, dusk(), 5, 1, 0, T));
                CHECK(by_day != 0 || at_dusk != 0, "the %s of the reference draws nothing of its own at %d", c.name.c_str(), T);
            }
        }
    }
    // a part in each of its forms, and each material, draws otherwise than the others of its kind
    for (const auto& [kind, all] : forms)
        for (std::size_t i = 0; i < all.size(); ++i)
            for (std::size_t j = i + 1; j < all.size(); ++j)
                for (const int T : {16, 32}) {
                    const long diff = differing(draw_thing(all[i]->record, day(), 5, 0, 0, T), draw_thing(all[j]->record, day(), 5, 0, 0, T));
                    CHECK(diff != 0, "the %s and the %s of the reference draw alike at %d", all[i]->name.c_str(), all[j]->name.c_str(), T);
                }
}

// ================================================================== kinds ==

namespace {

// The thirteen hand-made kinds drawn as fd36bd3 drew them: at their own size, for three seeds, by day at 32 pixels and at
// dusk at 16 in a frame of the loop.
const uint64_t kPlainKinds = 0x8383f2aa5ba630d1ULL;

Building kind_object(const char* kind, uint64_t seed) {
    const ObjectKind* info = find_object_kind(kind);
    Building b;
    b.kind = kind, b.w = info ? info->w : 1, b.h = info ? info->h : 1, b.seed = seed;
    return b;
}

// The tiles where an end of a line runs on into what stands beside it, and by which side: of every line of a map.
std::vector<std::pair<std::size_t, uint8_t>> inlets_of(const MapSpec& spec) {
    std::vector<std::pair<std::size_t, uint8_t>> out;
    for (std::size_t k = 0; k < spec.lines.size(); ++k) {
        const LineGrid g = line_grid(spec, k);
        for (std::size_t i = 0; i < g.into.size(); ++i)
            if (g.into[i]) out.push_back({k * 100000 + i, g.into[i]});
    }
    return out;
}

}  // namespace

TEST_SUITE(craft_kinds) {
    // plain: as they were, to the bit
    {
        uint64_t all = kStart;
        for (const char* k : made_kinds()) {
            uint64_t h = kStart;
            for (const uint64_t seed : {1, 7, 23}) {
                h = add(h, draw_object(kind_object(k, seed), day(), 3, 0, 0, 32));
                h = add(h, draw_object(kind_object(k, seed), dusk(), 3, 1, 2, 16));
            }
            all = sgtest::fnv64(&h, sizeof h, all);
        }
        CHECK(all == kPlainKinds, "the thirteen hand-made kinds draw otherwise than before: their hash is 0x%016llx", static_cast<unsigned long long>(all));
        const CraftRecord* plain = find_craft_record("plain", nullptr);
        for (const char* k : made_kinds()) CHECK(plain && kind_thing(*plain, 1, k) == nullptr, "the plain craft makes the %s otherwise than by hand", k);
    }
    // every other built-in craft, and twenty generated ones: each kind is a thing of the craft that draws, keeps the hard
    // limits, and is not the plain kind
    std::vector<CraftRecord> crafts;
    for (const CraftRecord& c : craft_builtin_records().crafts)
        if (!plain_craft(c)) crafts.push_back(c);
    for (uint64_t seed = 1; seed <= 20; ++seed) crafts.push_back(generated_craft(seed * 7));
    int made = 0, catalogued = 0;
    for (const CraftRecord& c : crafts)
        for (const char* k : made_kinds()) {
            const ObjectRecord* r = kind_thing(c, 1, k);
            CHECK(r != nullptr, "the craft %s makes no %s", c.name.c_str(), k);
            if (!r) continue;
            bool opened = false;
            for (const ThingLine& l : r->lines) opened = opened || (l.word == "made" && l.kind == k);
            (opened ? made : catalogued)++;
            const std::vector<ThingFault> faults = thing_faults(*r);
            CHECK(faults.empty(), "the %s of %s (%s) breaks a hard limit: %s", k, c.name.c_str(), r->name.c_str(), faults.empty() ? "" : faults[0].why.c_str());
            const Building thing = thing_object(*r);
            for (const int T : {16, 32}) {
                const Image mine = draw_object(thing, day(), 3, 0, 0, T), theirs = draw_object(kind_object(k, 1), day(), 3, 0, 0, T);
                CHECK(opaque(mine) >= 4, "the %s of %s draws nothing at %d", k, c.name.c_str(), T);
                CHECK(differing(mine, theirs) != 0, "the %s of %s draws as the plain %s at %d", k, c.name.c_str(), k, T);
            }
            // a kind of the yards takes the lines the kind takes
            for (const char* line : {"pipe", "conduit"})
                if (object_takes_line(k, line)) CHECK(object_takes(thing, line), "the %s of %s takes no %s", k, c.name.c_str(), line);
        }
    CHECK(made > 0 && catalogued > 0, "of the kinds in crafts %d are made by hand in the craft's way and %d are things of a catalogue", made, catalogued);

    // the yards: in a craft their pipes and conduits run on into what they feed, as they do with the hand-made kinds
    for (const char* scene : {"works", "station"}) {
        MapSpec plain;
        std::string error;
        CHECK(sample_map(scene, 1, plain), "no sample map called %s", scene);
        const auto before = inlets_of(plain);
        CHECK(!before.empty(), "the lines of the %s run into nothing", scene);
        for (const char* craft : {"copper and domes", "brass engines", "turned clay", "generated-3", "generated-12"}) {
            MapSpec m = plain;
            const bool used = use_craft(m, scene, craft, nullptr, error);
            CHECK(used && check_map(m, error), "the %s in %s: %s", scene, craft, error.c_str());
            if (!used) continue;
            const auto after = inlets_of(m);
            CHECK(after == before, "the %s in %s: %zu ends of its lines run on into what they feed, and %zu did", scene, craft, after.size(), before.size());
            // and each thing a line runs into is a thing of the craft
            int things = 0;
            for (const Building& b : map_objects(m)) things += b.thing >= 0;
            CHECK(things == static_cast<int>(m.objects.size()), "the %s in %s: %d of its %zu objects are things of the craft", scene, craft, things, m.objects.size());
        }
    }
}

// =============================================================== leanings ==

namespace {

double apart(const Leanings& a, const Leanings& b) {
    const double d[6] = {a.round - b.round, a.tall - b.tall, a.heavy - b.heavy, a.ornate - b.ornate, a.order - b.order, a.glow - b.glow};
    double s = 0;
    for (const double x : d) s += x * x;
    return std::sqrt(s);
}

}  // namespace

TEST_SUITE(craft_leanings) {
    // pull 0: the crafts without leanings, to the bit, whatever the leanings say; and so their catalogues
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        const Leanings far{0.95, 0.05, 0.9, 0.1, 0.95, 0.05, 0.0};
        const CraftRecord a = generate_craft(seed), b = generate_craft(seed, far);
        CHECK(write_record(a) == write_record(b), "at pull 0 the craft of seed %llu is another than without leanings", static_cast<unsigned long long>(seed));
        CHECK(write_record(a) == write_record(generated_craft(seed)), "the craft of seed %llu is not generated-%llu", static_cast<unsigned long long>(seed), static_cast<unsigned long long>(seed));
    }
    // pull 0.8: two sets of leanings far apart (on every axis); the crafts of each, measured on their records and their
    // catalogues, stand closer to their own than to the other's
    {
        const Leanings A{0.95, 0.1, 0.9, 0.9, 0.9, 0.1, 0.8}, B{0.05, 0.95, 0.1, 0.1, 0.1, 0.95, 0.8};
        std::vector<Leanings> a, b;
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            a.push_back(craft_leanings(generate_craft(seed, A), seed));
            b.push_back(craft_leanings(generate_craft(seed, B), seed));
        }
        double within = 0, across = 0;
        int nw = 0, na = 0;
        for (std::size_t i = 0; i < a.size(); ++i)
            for (std::size_t j = 0; j < a.size(); ++j) {
                if (i < j) within += apart(a[i], a[j]) + apart(b[i], b[j]), nw += 2;
                across += apart(a[i], b[j]), ++na;
            }
        within /= nw, across /= na;
        CHECK(within * 1.5 < across, "at pull 0.8 the crafts of one set of leanings stand %.3f apart, and %.3f from those of the other", within, across);
        // each stands nearer the middle of its own than of the other's
        Leanings ma{0, 0, 0, 0, 0, 0, 0}, mb{0, 0, 0, 0, 0, 0, 0};
        for (std::size_t i = 0; i < a.size(); ++i) {
            ma.round += a[i].round / a.size(), ma.tall += a[i].tall / a.size(), ma.heavy += a[i].heavy / a.size(), ma.ornate += a[i].ornate / a.size(), ma.order += a[i].order / a.size(),
                ma.glow += a[i].glow / a.size();
            mb.round += b[i].round / b.size(), mb.tall += b[i].tall / b.size(), mb.heavy += b[i].heavy / b.size(), mb.ornate += b[i].ornate / b.size(), mb.order += b[i].order / b.size(),
                mb.glow += b[i].glow / b.size();
        }
        int nearer = 0;
        for (std::size_t i = 0; i < a.size(); ++i) nearer += (apart(a[i], ma) < apart(a[i], mb)) + (apart(b[i], mb) < apart(b[i], ma));
        CHECK(nearer == static_cast<int>(a.size() + b.size()), "at pull 0.8 only %d of the %zu crafts stand nearer the middle of their own set", nearer, a.size() + b.size());
        // without leanings they stand nowhere in particular: the two sets are as near as any two
        CHECK(apart(ma, mb) > 0.25, "the middles of the two sets stand only %.3f apart", apart(ma, mb));
    }
    // pull 1: both ends of every range still occur, over leanings toward either end of each axis
    {
        std::map<std::string, std::pair<double, double>> seen;
        const auto note = [&](const char* name, double v) {
            auto [it, fresh] = seen.insert({name, {v, v}});
            if (!fresh) it->second = {std::min(it->second.first, v), std::max(it->second.second, v)};
        };
        for (int corner = 0; corner < 64; ++corner)
            for (uint64_t seed = 1; seed <= 6; ++seed) {
                const auto at = [&](int bit) { return (corner >> bit) & 1 ? 1.0 : 0.0; };
                const CraftRecord c = generate_craft(seed + 100 * static_cast<uint64_t>(corner), Leanings{at(0), at(1), at(2), at(3), at(4), at(5), 1.0});
                note("slender", c.slender), note("size", c.size), note("bands", c.bands_hi), note("studs", c.studs), note("hollow", c.hollow), note("pattern", c.pattern);
                note("lit", c.lit), note("lean", c.lean), note("aside", c.aside), note("floats", c.floats), note("branch", c.branch), note("tipped", c.tipped);
                note("along", c.along), note("relief", c.relief), note("faces", c.faces), note("potted", c.potted), note("stacks", c.stacks), note("moving", c.moving);
                note("machine mirror", c.mirror), note("machine tall", c.tall), note("machine wide", c.wide), note("machine deep", c.deep), note("machine sides", c.sides);
                note("machine plinth", c.plinth), note("machine lights", c.mlights), note("machine pipes", c.pipes), note("machine turns", c.turns);
            }
        const struct {
            const char* name;
            double lo, hi;
        } kRanges[] = {{"slender", 0, 1},     {"size", 0, 1},         {"bands", 0, 6},          {"studs", 0, 1},          {"hollow", 0, 1},        {"pattern", 0, 1},
                       {"lit", 0, 1},         {"lean", 0, 1},         {"aside", 0, 1},          {"floats", 0, 1},         {"branch", 0, 1},        {"tipped", 0, 1},
                       {"along", 0, 1},       {"relief", 0, 1},       {"faces", 0, 1},          {"potted", 0, 1},         {"stacks", 0, 1},        {"moving", 0, 1},
                       {"machine mirror", 0, 1}, {"machine tall", 0.5, 2}, {"machine wide", 0.4, 1}, {"machine deep", 0.4, 1}, {"machine sides", 0, 1}, {"machine plinth", 0, 1},
                       {"machine lights", 0, 6}, {"machine pipes", 0, 4}, {"machine turns", 0, 1}};
        for (const auto& r : kRanges) {
            const auto& [lo, hi] = seen[r.name];
            CHECK(lo == r.lo && hi == r.hi, "at pull 1 the %s of the crafts runs from %.2f to %.2f, not over its range %.2f to %.2f", r.name, lo, hi, r.lo, r.hi);
        }
    }
}
