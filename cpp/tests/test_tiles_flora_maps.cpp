// Tile generator checks for plants as records on maps (see flora.hpp, archetypes.hpp and sheets.hpp):
//  * flora_maps: a map in a biome that grows plants of its own (`grows`) carries the records it needs, reads back
//    from the text written of it and draws the same; so does a map that defines its plants itself (`define plant`);
//    the baked map is the map drawn whole; the plants of the biome stand on the map, and the four known kinds do
//    not; a species stands only on the grounds of its record, drawn for the ground it stands on, top-down and from
//    the side; nothing of the detail layer stands in the way of a building or an object; a set of things has the
//    same small things whatever its biome grows, and the kinds of its plants are its species
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "spritegen/tiles/archetypes.hpp"
#include "spritegen/tiles/flora.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

Records read_ok(const std::string& text, const Records* known = nullptr) {
    Records r;
    std::string why;
    CHECK(read_records(text, r, why, known), "these records do not read: %s", why.c_str());
    return r;
}

bool listed(std::string_view all, std::string_view name) {
    std::size_t at = 0;
    while (at <= all.size()) {
        std::size_t end = all.find(' ', at);
        if (end == std::string_view::npos) end = all.size();
        if (all.substr(at, end - at) == name) return true;
        at = end + 1;
    }
    return false;
}

// How many of each kind of thing a baked map holds.
std::map<std::string, int> kinds_on(const Baked& baked) {
    std::map<std::string, int> n;
    for (const BakedPlaced& p : baked.placed) ++n[baked.thing[static_cast<std::size_t>(p.thing)].kind];
    return n;
}

// A lawn with a wood in it, in a biome that the head of the map says. (Of the stack "woods", 3 is grass and 2 the
// floor of a forest.)
std::string lawn_map(const std::string& head) {
    std::string text = "view top\nseed 7\n" + head + "layer woods\n";
    for (int j = 0; j <= 14; ++j) {
        for (int i = 0; i <= 20; ++i) text += (i >= 3 && i <= 9 && j >= 3 && j <= 10) ? '2' : '3';
        text += '\n';
    }
    return text;
}

}  // namespace

TEST_SUITE(flora_maps) {
    std::string why;
    const Records sample = read_ok(flora_sample_text());
    const std::vector<std::string> known = known_plants();

    // ---- the woods, the village and the town in the biome of the sample, which grows plants of its own, built-in
    // ones and generated ones: the map carries the records it needs, reads back from its text and draws the same;
    // baked, it is the map drawn whole; its plants stand on it
    // (the town, which is slow to bake, on small tiles alone)
    for (const char* name : {"woods", "village", "town"})
        for (const int tile : {32, 16}) {
            if (std::string_view(name) == "town" && tile == 32) continue;
            const std::string what = std::string(name) + " in strange on tiles of " + std::to_string(tile);
            const char* const w = what.c_str();
            MapSpec spec;
            CHECK(sample_map(name, 3, spec), "no sample map called %s", name);
            spec.biome = "strange";
            spec.tile = tile;
            spec.style = 0;
            const bool carried = carry_records(spec, sample, why) && check_map(spec, why);
            CHECK(carried, "%s: %s", w, why.c_str());
            if (!carried) continue;
            CHECK(spec.records.biomes.size() == 1 && spec.records.biomes[0].plants.size() == 3, "%s: the map carries %zu biomes", w, spec.records.biomes.size());
            const std::string text = write_map(spec);
            // (it carries the plants of one's own; the built-in ones and the generated ones are known everywhere)
            for (const char* line : {"define plant coral\n", "define plant lantern\n", "define plant diamond bush\n", "define biome strange\n", "grows coral 0.5\n", "grows lantern 0.35\n", "grows generated-8 0.3\n"})
                CHECK(text.find(line) != std::string::npos, "%s: the text of the map does not say '%s'", w, line);
            CHECK(text.find("define plant parasol") == std::string::npos && text.find("define plant generated") == std::string::npos, "%s: the map defines a plant that is known everywhere", w);
            CHECK(text.find("define plant coral") < text.find("define biome strange"), "%s: the biome is written before its plants", w);
            MapSpec back;
            const bool read = read_map(text, back, why);
            CHECK(read && back.records == spec.records && write_map(back) == text, "%s does not read back: %s", w, why.c_str());
            const Image whole = render_map(spec);
            if (read) CHECK(differing_pixels(render_map(back), whole) == 0, "%s read back draws differently", w);
            const Baked baked = bake(spec);
            CHECK(differing_pixels(baked.picture(0), whole) == 0, "%s: the baked map is not the map drawn whole (%ld pixels)", w, differing_pixels(baked.picture(0), whole));
            // its plants: those the biome grows, and none of the known kinds, which it does not grow
            const std::map<std::string, int> kinds = kinds_on(baked);
            int species = 0, plants = 0, strangers = 0;
            for (const auto& [kind, count] : kinds) {
                bool grown = false;
                for (const Grows& g : spec.records.biomes[0].grows) grown = grown || g.plant == kind;
                species += grown, plants += grown ? count : 0;
                strangers += std::find(known.begin(), known.end(), kind) != known.end() ? count : 0;
            }
            // (many kinds in a wood, a dozen on the green of a village, a few between the houses of a town)
            const bool woods = std::string_view(name) == "woods", town = std::string_view(name) == "town";
            CHECK(species >= (woods ? 14 : town ? 4 : 10) && plants >= (woods ? 55 : town ? 6 : 25) && strangers == 0, "%s: %d plants of %d species of the biome, and %d of the known kinds", w, plants,
                  species, strangers);
            if (sgtest::print_mode()) std::printf("flora_maps: %s: %d plants of %d species\n", w, plants, species);
            // ... in other colours than the same map in temperate, where the known kinds stand
            if (woods) {
                MapSpec plain = spec;
                plain.biome = "temperate";
                plain.records = Records{};
                const std::map<std::string, int> usual = kinds_on(bake(plain));
                CHECK(usual.count("tree") == 1 && usual.count("coral") == 0 && usual.count("parasol") == 0, "%s: the same map in temperate holds other plants than the known kinds", w);
            }

            // ---- nothing of the detail layer stands in the way of a building or an object: no pixel of a thing, nor
            // of its shadow, lies where a building draws (its shadow and its step among that; not its smoke, which may
            // drift over things), nor on a pixel that an object draws in any frame
            if (town) {
                const Image things = baked.things_layer();
                const std::vector<Box> houses = building_keep_out(spec.buildings, spec.seed, spec.tile);
                const std::vector<uint8_t> objects = object_keep_out(spec.objects, spec.W, spec.H, tint_of(spec), spec.seed, spec.weather, spec.tile, map_inlets(spec));
                long kept = 0, in_the_way = 0, drawn = 0;
                for (const Box& r : houses)
                    for (int y = std::max(0, r.y0); y < std::min(things.height, r.y1); ++y)
                        for (int x = std::max(0, r.x0); x < std::min(things.width, r.x1); ++x) ++kept, in_the_way += (things.get(x, y) >> 24) != 0;
                for (int y = 0; y < things.height; ++y)
                    for (int x = 0; x < things.width; ++x) {
                        drawn += (things.get(x, y) >> 24) != 0;
                        if (!objects[static_cast<std::size_t>(y) * static_cast<std::size_t>(things.width) + static_cast<std::size_t>(x)]) continue;
                        ++kept;
                        in_the_way += (things.get(x, y) >> 24) != 0;
                    }
                CHECK(!spec.buildings.empty() && !spec.objects.empty() && kept > 4000 / (32 / tile) && drawn > 1000 / (32 / tile), "%s: %zu buildings and %zu objects keep %ld pixels clear; the things draw %ld", w,
                      spec.buildings.size(), spec.objects.size(), kept, drawn);
                CHECK(in_the_way == 0, "%s: things of the detail layer lie on %ld pixels of buildings and objects", w, in_the_way);
            }
        }

    // ---- a map that defines its plants itself: it reads, reads back and draws the same; its plants stand on it. With
    // the same records known from a file it is the same map; with others of the same name it is refused.
    {
        const std::string records = "define plant puff\nnote a white ball on a short stem\nheight 0.3 0.45\nstem girth 0.08\nbears mass at top wide 0.7 tall 0.7 of white\non grass forest\nplenty 300\nend\n"
                                    "define plant stilt\nlike cane\nheight 1.2 1.6\nplenty 300\nend\n"
                                    "define biome ball wood\nlike temperate\ngrows puff 2\ngrows stilt\ngrows twin\nend\n";
        MapSpec spec;
        const bool read = read_map(lawn_map(records + "biome ball wood\n"), spec, why);
        CHECK(read && check_map(spec, why), "a map with plants of its own: %s", why.c_str());
        if (read) {
            CHECK(spec.records.plants.size() == 2 && spec.records.biomes.size() == 1 && spec.records.biomes[0].plants.size() == 2, "the map holds %zu plants, and its biome carries %zu",
                  spec.records.plants.size(), spec.records.biomes.empty() ? std::size_t{0} : spec.records.biomes[0].plants.size());
            const std::string text = write_map(spec);
            MapSpec back;
            CHECK(read_map(text, back, why) && back.records == spec.records && write_map(back) == text, "the map with plants of its own does not read back: %s", why.c_str());
            const Image whole = render_map(spec);
            CHECK(differing_pixels(render_map(back), whole) == 0, "the map with plants of its own draws differently when read back");
            const Baked baked = bake(spec);
            CHECK(differing_pixels(baked.picture(0), whole) == 0, "the map with plants of its own: the baked map is not the map drawn whole");
            const std::map<std::string, int> kinds = kinds_on(baked);
            const auto of = [&](const char* kind) { return kinds.count(kind) ? kinds.at(kind) : 0; };
            CHECK(of("puff") >= 5 && of("stilt") >= 3 && of("twin") >= 1 && of("tree") + of("pine") + of("bush") + of("bare tree") == 0, "on the map stand %d puffs, %d stilts, %d twins and %d of the known kinds",
                  of("puff"), of("stilt"), of("twin"), of("tree") + of("pine") + of("bush") + of("bare tree"));
            // the share of a species says how much of it grows: with a tenth of the share, fewer of it
            {
                std::string less = records;
                less.replace(less.find("grows puff 2"), 12, "grows puff 0.2");
                MapSpec thin;
                const bool thin_read = read_map(lawn_map(less + "biome ball wood\n"), thin, why);
                CHECK(thin_read, "the map with a smaller share: %s", why.c_str());
                if (thin_read) {
                    const std::map<std::string, int> fewer = kinds_on(bake(thin));
                    const int puffs = fewer.count("puff") ? fewer.at("puff") : 0;
                    CHECK(puffs * 2 < of("puff"), "with a share of 2 there are %d puffs, with a share of 0.2 there are %d", of("puff"), puffs);
                    if (sgtest::print_mode()) std::printf("flora_maps: %d puffs with a share of 2, %d with a share of 0.2; %d stilts, %d twins\n", of("puff"), puffs, of("stilt"), of("twin"));
                }
            }
            // the same records from a file: the same map
            const Records file = read_ok(records);
            MapSpec named;
            CHECK(read_map(lawn_map("biome ball wood\n"), named, why, &file) && named.records.biomes == spec.records.biomes && differing_pixels(render_map(named), whole) == 0,
                  "the map with its plants from a file is another map: %s", why.c_str());
            // a plant of that name which is another: refused, on the line of its define
            MapSpec other;
            CHECK(!read_map(lawn_map("define plant puff\nheight 2\nend\nbiome temperate\n"), other, why, &file) && why.find("line 3: ") == 0 && why.find("known already") != std::string::npos,
                  "a map may define a plant of a file otherwise: %s", why.c_str());
            CHECK(!read_map(lawn_map("define plant puff\nheight 9\nend\nbiome temperate\n"), other, why) && why.find("line 4: the height of a stem") == 0, "a map with a plant that does not read: %s", why.c_str());
        }
    }

    // ---- a species stands only on the grounds of its record, and is drawn for the ground it stands on. In a biome
    // that grows every built-in species, on maps with grass, forest, dirt, sand, cracked earth and snow.
    {
        std::string text = "define biome all plants\nlike temperate\n";
        for (const PlantRecord& p : builtin_plants()) text += "grows " + p.name + "\n";
        const Records all = read_ok(text + "end\n");
        Tint tint{0, 1, 0};
        if (!all.biomes.empty()) tint.biome = register_biome(all.biomes[0]);
        CHECK(flora_of(tint).size() == builtin_plants().size(), "the biome of all plants grows %zu", flora_of(tint).size());
        struct Case {
            const char* name;
            std::vector<Ground> stack;
            TileMap (*map)(uint64_t, const Staging&);
        };
        const std::vector<Case> cases = {{"top", top_grounds(), top_map}, {"woods", woods_grounds(), woods_map}, {"badlands", badlands_grounds(), badlands_map}, {"winter", winter_grounds(), winter_map}};
        const Staging g;
        std::map<std::string, int> stood;
        std::set<std::string> grounds_met;
        long off_ground = 0, undressed = 0, plants = 0;
        // (the small things are the same whatever the biome grows: the species come after them in a set)
        {
            const DetailSet mine(View::top, tint, 1), usual(View::top, Tint{0, 1, 0}, 1);
            std::size_t small = 0;
            while (small < usual.details().size() && usual.details()[small].kind != "tree") ++small;
            bool same = small > 0 && small < mine.details().size();
            for (std::size_t k = 0; same && k < small; ++k) same = mine.details()[k].kind == usual.details()[k].kind && mine.details()[k].image.rgba == usual.details()[k].image.rgba;
            CHECK(same, "the %zu small things of a set are others in a biome that grows other plants", small);
            std::set<std::string> kinds;
            for (const Detail& d : mine.details()) kinds.insert(d.kind);
            for (const PlantRecord& p : builtin_plants()) CHECK(kinds.count(p.name) == 1, "the set of the biome of all plants holds no %s", p.name.c_str());
        }
        // (in a biome that grows everything, each species has a small share of the room. The few that did not stand
        // there are looked at in a biome that grows them alone.)
        const auto stand = [&](Tint in) {
            for (const Case& sc : cases)
                for (uint64_t seed = 1; seed <= 2; ++seed) {
                    in.seed = seed;
                    Tiler tiler(sc.stack, g, in, seed);
                    const Grid grounds = tiler.grounds(sc.map(seed, g));
                    const DetailSet set(View::top, in, seed);
                    for (const Placed& p : set.scatter(grounds, sc.stack, seed)) {
                        const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
                        const PlantRecord* plant = find_plant_record(d.kind);
                        if (!plant) continue;
                        ++plants;
                        ++stood[d.kind];
                        const Ground& on = sc.stack[grounds.v[static_cast<std::size_t>(p.y) * grounds.w + p.x]];
                        const std::string material = on.material ? on.material->name : "";
                        grounds_met.insert(material);
                        off_ground += !listed(plant->on, material);
                        undressed += !(d.suits & (material == "grass" ? kOnGrass : (material == "snow" ? kOnSnow : kOnBare)));
                    }
                }
        };
        stand(tint);
        const std::size_t together = stood.size();
        std::string missing;
        for (const PlantRecord& p : builtin_plants())
            if (!stood.count(p.name)) missing += p.name + ", ";
        // (a stand is shared by the shares of what it may hold: in a biome of seventy-odd species each has so small a
        // share that a few of those with the least plenty may not stand on these few maps; they stand where they are
        // grown alone, below)
        CHECK(together * 5 >= builtin_plants().size() * 4, "%zu of %zu species stand on the maps of a biome that grows them all", together, builtin_plants().size());
        if (together < builtin_plants().size()) {
            std::string rest = "define biome the rest\nlike temperate\n";
            for (const PlantRecord& p : builtin_plants())
                if (!stood.count(p.name)) rest += "grows " + p.name + "\n";
            const Records few = read_ok(rest + "end\n");
            Tint other{0, 1, 0};
            if (!few.biomes.empty()) other.biome = register_biome(few.biomes[0]);
            stand(other);
        }
        if (sgtest::print_mode()) {
            std::printf("flora_maps: %zu of %zu species stand in a biome that grows them all (not: %s); %ld plants on the maps in all\n", together, builtin_plants().size(), missing.c_str(), plants);
        }
        CHECK(plants >= 400 && off_ground == 0, "%ld plants on the maps, %ld of them on ground that is not theirs", plants, off_ground);
        CHECK(undressed == 0, "%ld plants are not drawn for the ground they stand on", undressed);
        for (const PlantRecord& p : builtin_plants()) CHECK(stood.count(p.name) == 1, "no %s stands on any of the maps, even in a biome that grows little else", p.name.c_str());
        for (const char* ground : {"grass", "forest", "dirt", "sand", "cracked", "snow"}) CHECK(grounds_met.count(ground) == 1, "no plant stands on %s", ground);

        // ... and from the side: on the turf; on bare earth those alone that stand on dirt, sand or cracked earth
        Staging gs;
        gs.codes = 6;
        const std::vector<Ground> stack = side_grounds();
        long side_plants = 0, side_off = 0, deep = 0;
        for (uint64_t seed = 1; seed <= 3; ++seed) {
            tint.seed = seed;
            Tiler tiler(stack, gs, tint, seed);
            const Grid grounds = tiler.grounds(side_maps(seed, gs).terrain);
            const DetailSet set(View::side, tint, seed);
            for (const Placed& p : set.scatter(grounds, stack, seed)) {
                const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
                const PlantRecord* plant = find_plant_record(d.kind);
                if (!plant) continue;
                ++side_plants;
                const Ground& on = stack[grounds.v[static_cast<std::size_t>(p.y) * grounds.w + p.x]];
                const std::string material = on.material ? on.material->name : "";
                const bool bare_earth = listed(plant->on, "dirt") || listed(plant->on, "sand") || listed(plant->on, "cracked");
                deep += material == "deep";
                side_off += !(material == "soil" || (material == "deep" && bare_earth));
            }
        }
        if (sgtest::print_mode()) std::printf("flora_maps: from the side %ld plants, %ld of them on bare earth\n", side_plants, deep);
        CHECK(side_plants >= 30 && side_off == 0, "from the side: %ld plants, %ld of them on ground that is not theirs (%ld on bare earth)", side_plants, side_off, deep);
    }
}

// flora_stand: a wood shows all its species. A biome that grows twenty species of every breadth and habit (the
// four known kinds among them, named first or last), each of which wants as much of the ground as the others (the
// same plenty, on the same grounds: each a copy of a built-in species with those lines its own), has each of them
// on the woods about as often as its share says: no species fewer than a third of its share of the plants that
// stand, none more than three times; the order in which the biome names them hardly matters; and one with a share
// of three stands about three times as often as it would with a share of one.
TEST_SUITE(flora_stand) {
    const std::vector<std::string> names = {"tree",       "pine",   "bare tree", "bush",          "star tree",  "table tree", "giant fungus", "cap stack", "crystal cluster", "organ tubes",
                                            "pad chain",  "reed",   "seed orb",  "stilt crown",   "drum tower", "glow stump", "tangle",       "spire",     "bulb bell",       "carousel"};
    std::string plants;
    for (const std::string& n : names) plants += "define plant s-" + n + "\nlike " + n + "\non grass forest\nthick forest\nplenty 100\ndrifts 700\nend\n";
    const auto stand = [&](const std::vector<std::string>& order, const std::string& more) {
        std::string text = plants + "define biome twenty\nlike temperate\n";
        for (const std::string& n : order) text += "grows s-" + n + (n == more ? " 3" : "") + "\n";
        const Records r = read_ok(text + "end\n");
        std::map<std::string, int> count;
        for (uint64_t seed = 1; seed <= 3; ++seed) {
            MapSpec spec;
            if (!sample_map("woods", seed, spec)) continue;
            spec.biome = "twenty";
            spec.style = 0;
            spec.tile = 16;
            std::string why;
            if (!carry_records(spec, r, why) || !check_map(spec, why)) {
                CHECK(false, "the woods in a biome of twenty species: %s", why.c_str());
                continue;
            }
            for (const auto& [kind, n] : kinds_on(bake(spec))) count[kind.substr(0, 2) == "s-" ? kind.substr(2) : kind] += n;
        }
        return count;
    };
    const std::map<std::string, int> first = stand(names, "");
    std::vector<std::string> reversed(names.rbegin(), names.rend());
    const std::map<std::string, int> last = stand(reversed, "");
    long all = 0;
    for (const std::string& n : names) all += first.count(n) ? first.at(n) : 0;
    const double fair = static_cast<double>(all) / static_cast<double>(names.size());
    std::string table;
    for (const std::string& n : names) {
        const int a = first.count(n) ? first.at(n) : 0, b = last.count(n) ? last.at(n) : 0;
        table += n + " " + std::to_string(a) + "/" + std::to_string(b) + ", ";
        CHECK(a >= fair / 3 && a <= fair * 3, "%s: %d of %ld plants stand in the woods of a biome of twenty species (its share: %.0f)", n.c_str(), a, all, fair);
        CHECK(b >= fair / 3 && b <= fair * 3, "%s, named in the other order: %d (its share: %.0f)", n.c_str(), b, fair);
    }
    CHECK(all >= 200, "%ld plants in the woods of a biome of twenty species", all);
    // a share of three: about three times as many (between twice and five times)
    const std::map<std::string, int> more = stand(names, "spire");
    const int spires = more.count("spire") ? more.at("spire") : 0, usual = first.count("spire") ? first.at("spire") : 0;
    CHECK(spires >= 2 * usual && spires <= 5 * std::max(1, usual), "with a share of three there are %d spires, with a share of one %d", spires, usual);
    if (sgtest::print_mode()) std::printf("flora_stand: %ld plants, %.0f to a species: %s; spires with a share of three: %d (of one: %d)\n", all, fair, table.c_str(), spires, usual);
}
