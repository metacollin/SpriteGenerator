// Tile generator checks for things as records, and crafts (see craft.hpp):
//  * craft_records: every built-in thing and craft reads back from its text
//    and draws the same; between them the built-in things use every kind of
//    line (part, limb, layout, motion and dress) and every material; `like`;
//    each kind of refusal names its line and its reason; `generated-...` is
//    refused as a name of one's own
//  * craft_whole: every built-in thing, and the catalogue of every built-in
//    craft, at 16, 24 and 32 pixels, by day and at dusk, new and old: the
//    hard limits hold; the same twice; frame kSmokeFrames is frame 0, and a
//    fire moves; the same size in tiles at every tile size within a quarter
//    of a tile (and a pixel for each part)
//  * craft_limits: the hard limits catch what they must (a part that touches
//    nothing and does not float, a thing beyond the reach, a foot beyond its
//    ground, an empty picture), and nothing else is refused: two lights, a
//    closed ring, a lone pair of round parts, a lopsided stack, a post
//    thinner than a pixel all read and draw
//  * craft_generated: for the seeds 1 to 200 the hard limits hold; the same
//    seed gives the same craft and catalogue, the same from every compiler; a
//    catalogue printed and read back draws the same; hardly a thing is drawn
//    again; the space is covered: every kind of part (in each of its forms),
//    limb, layout, motion, material and dress with every role, grounds from
//    1 x 1 to 3 x 3 tiles, stacks of one to nine, one light and seven,
//    groups of one to twelve, needles and things as broad as their ground,
//    no build more than a twentieth of a role
//  (the parts, limbs, layouts, motions and dress one by one, the thirteen
//  hand-made kinds in crafts, and the leanings: test_tiles_craft_parts.cpp)
//  * craft_maps: maps with `craft`, `define object`, `define craft` and the
//    role lines read back from their text and draw the same; the baked map
//    is the map drawn whole; the detail layer keeps off the things; the files
//    carry them; without a craft and with `plain` every scene is as it was;
//    with a craft no light stands before a door and nothing on a road or a
//    line; a hand-made kind opened to a generated craft is the generator's
//    by its name, and the map reads back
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

// The rows of the golden table for things and crafts (see test_tiles_golden.cpp).
std::vector<std::pair<std::string, uint64_t>> craft_golden_rows();

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string replaced(std::string s, const std::string& from, const std::string& to) {
    for (std::size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
    return s;
}

// The box of what a picture shows: false if it shows nothing.
struct Shown {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    long pixels = 0;
};
Shown shown(const Image& img) {
    Shown s{img.width, img.height, -1, -1, 0};
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (img.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width) + static_cast<std::size_t>(x)) * 4 + 3]) {
                s.x0 = std::min(s.x0, x), s.y0 = std::min(s.y0, y), s.x1 = std::max(s.x1, x), s.y1 = std::max(s.y1, y);
                ++s.pixels;
            }
    return s;
}

Tint day() { return Tint{find_biome("temperate"), 5, 0}; }
Tint dusk() { return Tint{find_biome("twilight"), 5, 0}; }

// Reads records, or says why not.
Records read(const std::string& text, std::string& why, const Records* known = nullptr) {
    Records out;
    why.clear();
    if (!read_records(text, out, why, known) && why.empty()) why = "refused without a reason";
    return out;
}

// The reason a text of records is refused for ("" if it reads).
std::string refusal(const std::string& text) {
    std::string why;
    read(text, why);
    return why;
}

std::vector<CraftRecord> builtin_crafts() {
    std::vector<CraftRecord> out;
    for (const CraftRecord& c : craft_builtin_records().crafts)
        if (!plain_craft(c)) out.push_back(c);
    return out;
}

const uint64_t kStart = 1469598103934665603ULL;
uint64_t add(uint64_t h, const Image& img) {
    const int32_t wh[2] = {img.width, img.height};
    h = sgtest::fnv64(wh, sizeof wh, h);
    return img.rgba.empty() ? h : sgtest::fnv64(img.rgba.data(), img.rgba.size(), h);
}

// What a catalogue is, as text: the craft and its things.
std::string catalogue_text(const CraftRecord& c, uint64_t seed) {
    std::string s = write_record(c);
    for (const ObjectRecord& r : catalogue(c, seed)) s += write_record(r);
    return s;
}

}  // namespace

// ================================================================ records ==

TEST_SUITE(craft_records) {
    const Records& built = craft_builtin_records();
    CHECK(built.objects.size() >= 14, "%zu built-in things; at least fourteen are wanted", built.objects.size());
    CHECK(builtin_crafts().size() >= 5 && built.craft("plain"), "%zu built-in crafts besides plain", builtin_crafts().size());
    // each role has its things
    std::map<std::string, int> by_role;
    for (const ObjectRecord& r : built.objects) ++by_role[r.role];
    for (int role = 0; role < kThingRoles; ++role) CHECK(by_role[role_name(role)] >= 3, "%d built-in %ss", by_role[role_name(role)], role_name(role));

    // between them the built-in things use every kind of part, arm and dress, and the forms named below
    // (a part is of its kind whether it stands or hangs; a line without a form has the first of its forms)
    std::set<std::string> used;
    bool two_tiles = false, three_tiles = false, deep = false;
    for (const ObjectRecord& r : built.objects) {
        if (r.lean != 0) used.insert("lean");
        if (r.lean < 0) used.insert("lean west");
        if (r.lean_y != 0) used.insert("lean back");
        two_tiles = two_tiles || r.w == 2;
        three_tiles = three_tiles || r.w == 3;
        deep = deep || r.h >= 2;
        for (const ThingLine& l : r.lines) {
            const std::string word = l.word == "hangs" || l.word == "holds" ? "part" : l.word;
            used.insert(l.word + " " + l.kind);
            used.insert(word + " " + l.kind);
            std::string form = l.form;
            for (const ThingLineInfo& info : thing_lines())
                if (form.empty() && info.word == l.word && info.kind == l.kind && !info.forms.empty()) form = info.forms[0];
            if (!form.empty()) used.insert(word + " " + l.kind + " " + form);
            if (l.number("floats") > 0) used.insert("floats");
            if (l.number("aside") != 0) used.insert("aside");
            if (l.number("aside") < 0) used.insert("aside west");
            if (l.number("toward") != 0) used.insert("toward");
            if (l.number("hollow") > 0) used.insert("hollow");
            if (l.word == "hangs" && l.number("along") >= 0) used.insert("hangs along");
            if (!l.of.empty()) used.insert("of " + l.of);
        }
    }
    // (the hand-made kinds opened to a craft, `made`, are made by the crafts: see craft_kinds)
    for (const ThingLineInfo& info : thing_lines()) {
        const std::string w = info.word;
        if (w == "made") continue;
        const std::string key = (w == "hangs" || w == "holds" ? std::string("part") : w) + " " + info.kind;
        CHECK(used.count(key), "no built-in thing has a line `%s`", key.c_str());
    }
    CHECK(used.count("hangs cage") && used.count("hangs board") && used.count("hangs banner") && used.count("hangs turned"), "nothing hangs from the arms and beams of the built-in things");
    CHECK(two_tiles && three_tiles && deep, "no built-in thing stands on two tiles, on three, or on more than one row");
    for (const char* want : {"lean", "lean west", "lean back", "floats", "aside", "aside west", "toward", "hollow", "hangs along", "part cap dome", "part cap cone", "part cap pyramid",
                             "part cap finial", "part cap vault", "part taper pyramid", "part frame arch", "part legs trestle", "arm straight", "arm bracket", "arm crook", "arm bend",
                             "arm curl", "glow slot", "glow band", "glow pane", "glow whole", "glow fire", "mark arrow", "mark bars", "mark glyph", "group row", "group ring",
                             "group cluster", "group grid", "group spiral", "group cells", "lugs lug", "lugs handle", "lugs ring", "part wheel spoked", "part wheel solid",
                             "part wheel vanes", "part basin round", "part lying drum", "part horn spiral", "part shell spiral", "part shell fan", "part crystal cluster",
                             "part plate mask", "part pile logs", "fork row", "fork ring", "join beam", "join arch", "join chain", "join cloth", "join rope", "join net",
                             "join board", "tip hook", "tip fork", "tip ring", "tip knob", "tip claw", "moves turn", "moves bob", "moves swing", "moves flicker", "moves pulse",
                             "moves drip", "moves pour", "moves smoke", "moves steam", "moves wave", "moves arcs", "made boiler", "made machine", "of water", "of leaf"})
        CHECK(used.count(want), "no built-in thing has `%s`", want);
    for (const char* m : thing_materials()) CHECK(used.count(std::string("of ") + m), "no built-in thing has a part of %s", m);

    // every thing reads back from its text, and draws the same
    for (const ObjectRecord& r : built.objects) {
        const std::string text = replaced(write_record(r), "define object " + r.name + "\n", "define object my " + r.name + "\n");
        std::string why;
        const Records back = read(text, why);
        CHECK(why.empty() && back.objects.size() == 1, "the %s does not read back: %s", r.name.c_str(), why.c_str());
        if (back.objects.size() != 1) continue;
        CHECK(write_record(back.objects[0]) == text, "the %s reads back as another record:\n%s", r.name.c_str(), write_record(back.objects[0]).c_str());
        // (and as the same record, line by line and key by key: nothing of it is left out of its text)
        ObjectRecord same = back.objects[0];
        same.name = r.name;
        CHECK(same == r, "the %s read back from its text is another record: its text leaves something out", r.name.c_str());
        for (const int T : {32, 16}) {
            const long diff = differing_pixels(draw_thing(r, day(), 7, 1, 0, T), draw_thing(back.objects[0], day(), 7, 1, 0, T));
            CHECK(diff == 0, "the %s read back draws differently at %d: %ld pixels", r.name.c_str(), T, diff);
        }
        CHECK(thing_faults(r).empty(), "the built-in %s breaks a hard limit: %s", r.name.c_str(), thing_faults(r).empty() ? "" : thing_faults(r)[0].why.c_str());
        CHECK(!r.note.empty() && find_role(r.role) >= 0, "the %s has no note or no role", r.name.c_str());
    }
    // every craft reads back, and makes the same catalogue under its name
    for (const CraftRecord& c : built.crafts) {
        const std::string text = write_record(c);
        std::string why;
        const Records back = read(replaced(text, "define craft " + c.name + "\n", "define craft my " + c.name + "\n"), why);
        CHECK(why.empty() && back.crafts.size() == 1, "the craft %s does not read back: %s", c.name.c_str(), why.c_str());
        if (back.crafts.size() != 1) continue;
        CraftRecord again = back.crafts[0];
        again.name = c.name;
        CHECK(write_record(again) == text, "the craft %s reads back as another record:\n%s", c.name.c_str(), write_record(again).c_str());
        CHECK(again == c, "the craft %s read back from its text is another record: its text leaves something out", c.name.c_str());
        if (plain_craft(c)) {
            CHECK(catalogue(c, 1).empty(), "the plain craft has a catalogue");
            continue;
        }
        CHECK(catalogue_text(again, 3) == catalogue_text(c, 3), "the craft %s read back makes another catalogue", c.name.c_str());
        CHECK(!c.note.empty(), "the craft %s has no note", c.name.c_str());
    }
    // like: a record that starts from another
    {
        std::string why;
        const Records r = read("define object blue urn\nlike urn\npaints blue white\nend\n"
                               "define craft thin clay\nlike turned clay\nslender 0.9\nend\n",
                               why);
        CHECK(why.empty() && r.objects.size() == 1 && r.crafts.size() == 1, "records that are like others do not read: %s", why.c_str());
        if (r.objects.size() == 1 && r.crafts.size() == 1) {
            const ObjectRecord& urn = *built.object("urn");
            CHECK(r.objects[0].paint == "blue" && r.objects[0].trim == "white" && r.objects[0].lines.size() == urn.lines.size() && r.objects[0].role == urn.role && r.objects[0].note == urn.note,
                  "an object like the urn is not the urn with other paints");
            CHECK(differing_pixels(draw_thing(r.objects[0], day(), 7), draw_thing(urn, day(), 7)) > 0, "the urn in other paints draws as the urn");
            const CraftRecord& clay = *built.craft("turned clay");
            CHECK(r.crafts[0].slender == 0.9 && r.crafts[0].materials == clay.materials && r.crafts[0].rule == clay.rule, "a craft like turned clay is not turned clay but for what it says");
        }
        // a record of the same text can be like one before it; a record of one's own is known to the next file
        const Records own = read("define object pot\nrole container\npart drum wide 0.4 tall 0.3 of clay\nend\n", why);
        const Records next = read("define object big pot\nlike pot\npart drum wide 0.5 tall 0.2 of clay\nend\n", why, &own);
        CHECK(why.empty() && next.objects.size() == 1 && next.objects[0].lines.size() == 2, "an object like one of another file does not read: %s", why.c_str());
    }

    // refusals: each names its line and its reason
    const struct {
        const char* text;
        const char* line;
        const char* reason;
    } kRefused[] = {
        {"define object thing\nrole marker\nwobble 3\nend\n", "line 3:", "'wobble' is not a line of an object"},
        {"define object thing\nrole marker\npart blob wide 1 of stone\nend\n", "line 3:", "'blob' is not a kind of part"},
        {"define object thing\nrole marker\npart drum girth 1 of stone\nend\n", "line 3:", "has no 'girth'"},
        {"define object thing\nrole marker\npart drum wide 9 tall 1 of stone\nend\n", "line 3:", "wide 9 is out of its range (0.02 to 3)"},
        {"define object thing\nrole marker\npart drum wide 0.3 tall 1 of mud\nend\n", "line 3:", "'mud' is not a material"},
        {"define object thing\nrole king\npart drum wide 0.3 tall 1 of stone\nend\n", "line 2:", "is not a role"},
        {"define object thing\nrole marker\nground 4 1\npart drum wide 0.3 tall 1 of stone\nend\n", "line 3:", "a thing stands on 1 to 3 tiles across and 1 to 3 back"},
        {"define object thing\nrole marker\npart drum wide 0.3 tall 3 of stone\npart drum wide 0.3 tall 3 of stone\nend\n", "line 1:", "is 6 m tall, and the highest that a map can place is 5 m"},
        {"define object thing\nrole marker\npart drum wide 0.3 tall 1 floats 0.2 of stone\nend\n", "line 3:", "the first part of a stack stands on the ground"},
        {"define object thing\nrole marker\npart drum wide 0.3 tall 1 of stone\nhangs drum wide 0.2 tall 0.2 of clay\nend\n", "line 4:", "there is nothing to hang from"},
        {"define object thing\nrole marker\nband at 0.5 of paint\nend\n", "line 3:", "dresses the part before it"},
        {"define object thing\nrole marker\nrole light\npart drum wide 0.3 tall 1 of stone\nend\n", "line 3:", "says its role twice"},
        {"define object thing\nrole marker\nend\n", "line 1:", "says no part"},
        {"define object thing\nrole marker\npart drum wide 0.3 tall 1 of stone\n", "line 1", "has no end"},
        {"define object thing\nrole marker\npart drum wide 0.3 tall 1 of stone\nlike urn\nend\n", "line 4:", "`like` is the first line of a record"},
        {"define object thing\nlike nothing\nend\n", "line 2:", "there is no object called 'nothing' to be like"},
        {"define object generated-5\nrole marker\npart block wide 0.3 tall 0.5 of stone\nend\n", "line 1:", "'generated-5' is a name of the generator"},
        {"define object generated-5 light 1\nrole light\npart block wide 0.3 tall 0.5 of stone\nend\n", "line 1:", "is a name of the generator"},
        {"define craft generated-5\nend\n", "line 1:", "'generated-5' is a name of the generator"},
        {"define object crate\nrole container\npart block wide 0.3 tall 0.5 of stone\nend\n", "line 1:", "'crate' is a hand-made kind of object"},
        {"define object light\nrole light\npart block wide 0.3 tall 0.5 of stone\nend\n", "line 1:", "'light' is a role"},
        {"define object Thing\nrole marker\npart block wide 0.3 tall 0.5 of stone\nend\n", "line 1:", "is not a name for an object"},
        {"define craft mine\nmaterials clay 2 mud 1\nend\n", "line 2:", "'mud' is not one of the materials"},
        {"define craft mine\nstack 5 2\nend\n", "line 2:", "the second number is below the first"},
        {"define craft mine\nstack 0 12\nend\n", "line 2:", "out of its range"},
        {"define craft mine\nslender 3\nend\n", "line 2:", "out of its range (0 to 1)"},
        {"define craft mine\nmonuments spire 1 tower 2\nend\n", "line 2:", "'tower' is not one of the monuments"},
        {"define craft mine\nfrieze 300\nend\n", "line 2:", "out of its range"},
        {"define craft mine\nwobble 3\nend\n", "line 2:", "'wobble' is not a line of a craft"},
        {"define craft mine\nlike no craft\nend\n", "line 2:", "there is no craft called 'no craft' to be like"},
        {"define craft mine\nslender 0.2\nslender 0.4\nend\n", "line 3:", "says its slender twice"},
        // the lines of the second part of the round
        {"define object thing\nrole marker\npart post wide 0.1 tall 1 of iron\njoin beam at 0.9 of iron\nend\n", "line 1:", "has a `join` and nothing to join"},
        {"define object thing\nrole container\npart drum wide 0.4 tall 0.3 hollow 0.8 of clay\nplant no such plant\nend\n", "line 4:", "there is no plant called 'no such plant'"},
        {"define object thing\nrole vessel\ntakes steam\npart drum wide 0.4 tall 0.3 of clay\nend\n", "line 3:", "pipe, conduit or both"},
        {"define object thing\nrole marker\nlean 0.7\npart drum wide 0.3 tall 1 of stone\nend\n", "line 3:", "lean 0.7 is out of its range (-0.6 to 0.6)"},
        {"define object thing\nrole machinery\npart drum wide 0.3 tall 1 of stone\nmachine lights count 2\nend\n", "line 4:", "the grammar of a machine follows `made machine`"},
        {"define object thing\nrole machinery\nmade machine of iron\npart drum wide 0.3 tall 1 of stone\nend\n", "line 1:", "is made as a hand-made kind, and says parts too"},
        {"define object thing\nrole marker\npart post wide 0.1 tall 1 of iron\ntip hook size 0.1 of iron\nend\n", "line 4:", "a tip ends the arm before it, and there is none"},
        {"define object thing\nrole marker\npart post wide 0.1 tall 1 of iron\nbranch straight long 0.3 of iron\nend\n", "line 4:", "a branch is held out by the arm before it"},
        {"define object thing\nrole marker\npart post wide 0.1 tall 1 of iron\nmoves spin\nend\n", "line 4:", "'spin' is not a kind of moves"},
        {"define object thing\nrole marker\npart post wide 0.1 tall 1 of iron\nstack at 2\npart post wide 0.1 tall 1 of iron\nend\n", "line 4:", "at 2 is out of its range (-1.5 to 1.5)"},
        {"define object thing\nrole marker\npart wheel spoked wide 0.6 spokes 20 of iron\nend\n", "line 3:", "spokes 20 is out of its range (2 to 12)"},
        {"define craft mine\ncatalogue containers 9\nend\n", "line 2:", "containers 9 is out of its range (0 to 8)"},
        {"define craft mine\nmachine lights 7\nend\n", "line 2:", "lights 7 is out of its range (0 to 6)"},
        {"define craft mine\nplants nowhere 1\nend\n", "line 2:", "there is no plant called 'nowhere'"},
        {"define craft mine\nmotions spin 1\nend\n", "line 2:", "'spin' is not one of the motions"},
    };
    for (const auto& k : kRefused) {
        const std::string why = refusal(k.text);
        CHECK(has(why, k.line) && has(why, k.reason), "refused wrongly, or not at all:\n%s -> '%s' (wanted '%s ... %s')", k.text, why.c_str(), k.line, k.reason);
    }
    // two records of one name are refused; a name of a built-in thing too
    CHECK(has(refusal("define object pot\nrole container\npart drum wide 0.4 tall 0.3 of clay\nend\ndefine object pot\nrole container\npart drum wide 0.4 tall 0.3 of clay\nend\n"), "line 5:"),
          "two objects of one name are not refused at the second");
    CHECK(!refusal("define object urn\nrole container\npart drum wide 0.4 tall 0.3 of clay\nend\n").empty(), "an object of one's own may take the name of a built-in thing");

    // the sample file: two things and a craft of one's own, which read with what they are like
    {
        std::string why;
        const Records sample = read(craft_sample_text(), why);
        CHECK(why.empty() && sample.objects.size() == 2 && sample.crafts.size() == 1, "the sample file does not read as two things and a craft: %s", why.c_str());
        for (const ObjectRecord& r : sample.objects) CHECK(shown(draw_thing(r, day(), 3)).pixels > 40, "the sample thing %s draws nothing", r.name.c_str());
        for (const CraftRecord& c : sample.crafts)
            CHECK(catalogue(c, 1).size() == static_cast<std::size_t>(catalogue_size(c)) && catalogue_size(c) > 0, "the sample craft has a catalogue of %zu things", catalogue(c, 1).size());
        // records of the round before and of this one in one file, written out and read back
        Records all;
        std::string error;
        CHECK(read_records(std::string(sample_text()) + craft_sample_text(), all, error) && !all.biomes.empty() && all.objects.size() == 2, "the two sample files do not read as one: %s",
              error.c_str());
        Records again;
        CHECK(read_records(write_records(all), again, error) && write_records(again) == write_records(all), "records of both rounds do not read back as written: %s", error.c_str());
    }
}

// ================================================================== whole ==

namespace {

// A thing drawn whole at every tile size, by day and at dusk, new and old: what must hold of it.
void check_whole(const ObjectRecord& r) {
    const std::vector<ThingFault> faults = thing_faults(r);
    CHECK(faults.empty(), "%s breaks a hard limit: %s (on tiles of %d pixels)", r.name.c_str(), faults.empty() ? "" : faults[0].why.c_str(), faults.empty() ? 0 : faults[0].tile);
    bool fire = false;
    for (const ThingLine& l : r.lines) fire = fire || (l.word == "glow" && l.kind == "fire");
    double high[3] = {0, 0, 0}, wide[3] = {0, 0, 0};
    int at = 0;
    for (const int T : {16, 24, 32}) {
        const struct {
            Tint tint;
            int weather;
        } kWorlds[] = {{day(), 0}, {day(), 2}, {dusk(), 1}};
        for (const auto& w : kWorlds) {
            const Image a = draw_thing(r, w.tint, 9, w.weather, 0, T);
            const Shown s = shown(a);
            CHECK(s.pixels > 0, "%s draws nothing at %d (weather %d)", r.name.c_str(), T, w.weather);
            CHECK(differing_pixels(a, draw_thing(r, w.tint, 9, w.weather, 0, T)) == 0, "%s draws differently twice at %d", r.name.c_str(), T);
            CHECK(differing_pixels(a, draw_thing(r, w.tint, 9, w.weather, kSmokeFrames, T)) == 0, "%s: frame %d is not frame 0 at %d", r.name.c_str(), kSmokeFrames, T);
            // it stays inside the reach a map allows: the picture has that margin, and nothing of it lies on the picture's edge
            CHECK(s.pixels == 0 || (s.x0 > 0 && s.y0 > 0 && s.x1 < a.width - 1), "%s is drawn up to the edge of its picture at %d", r.name.c_str(), T);
        }
        const Image d = draw_thing(r, dusk(), 9, 1, 0, T);
        if (fire) {
            bool moves = false;
            for (int f = 1; f < kSmokeFrames; ++f) moves = moves || differing_pixels(d, draw_thing(r, dusk(), 9, 1, f, T)) > 0;
            CHECK(moves, "the fire of %s does not move at %d", r.name.c_str(), T);
            // (by day its embers lie still: what moves then is its flames)
            const Image noon = draw_thing(r, day(), 9, 0, 0, T);
            bool flames = false;
            for (int f = 1; f < kSmokeFrames; ++f) flames = flames || differing_pixels(noon, draw_thing(r, day(), 9, 0, f, T)) > 0;
            CHECK(flames, "the flames of %s do not move by day at %d", r.name.c_str(), T);
        }
        // its size in tiles: of what it draws by day, without its shadow (the shadow's reach is rounded by its own rule), and
        // without what rises from it or falls from it (smoke, steam, arcs, drops: drawn anew for each size, as plumes are)
        ObjectRecord body = r;
        body.lines.erase(std::remove_if(body.lines.begin(), body.lines.end(),
                                        [](const ThingLine& l) {
                                            return l.word == "moves" && (l.kind == "smoke" || l.kind == "steam" || l.kind == "arcs" || l.kind == "drip" || l.kind == "pour");
                                        }),
                         body.lines.end());
        const Shown s = shown(draw_thing(body, day(), 9, 0, 0, T));
        high[at] = static_cast<double>(s.y1 - s.y0 + 1) / T, wide[at] = static_cast<double>(s.x1 - s.x0 + 1) / T;
        ++at;
    }
    // (within a quarter of a tile; and as each part, each member of a group, is at least a pixel and lies on whole
    // pixels, a pixel more at 16 and 24 for each of them)
    int pieces = 0, members = 1;
    for (const ThingLine& l : r.lines) {
        pieces += l.word == "part" || l.word == "hangs" || l.word == "holds";
        if (l.word == "group") members = std::max(1, static_cast<int>(l.number("count")));
    }
    for (int k = 0; k < 2; ++k) {
        const double slack = 0.25 + static_cast<double>(pieces * members) / (k == 0 ? 32.0 : 64.0);
        CHECK(std::fabs(high[k] - high[2]) <= slack, "%s is %.2f tiles high at %d pixels and %.2f at 32", r.name.c_str(), high[k], k == 0 ? 16 : 24, high[2]);
        CHECK(std::fabs(wide[k] - wide[2]) <= slack, "%s is %.2f tiles wide at %d pixels and %.2f at 32", r.name.c_str(), wide[k], k == 0 ? 16 : 24, wide[2]);
    }
}

}  // namespace

TEST_SUITE(craft_whole) {
    for (const ObjectRecord& r : craft_builtin_records().objects) check_whole(r);
    for (const CraftRecord& c : builtin_crafts()) {
        const std::vector<ObjectRecord>& things = catalogue(c, 1);
        CHECK(things.size() == static_cast<std::size_t>(catalogue_size(c)), "the catalogue of %s has %zu things", c.name.c_str(), things.size());
        std::set<std::string> builds, names;
        int at = 0;
        for (int role = 0; role < kThingRoles; ++role)
            for (int k = 1; k <= catalogue_count(c, role); ++k, ++at) {
                if (at >= static_cast<int>(things.size())) break;
                const ObjectRecord& r = things[static_cast<std::size_t>(at)];
                CHECK(r.role == role_name(role) && r.name == c.name + " " + role_name(role) + " " + std::to_string(k) && catalogue_thing(c, 1, role, k) == &r,
                      "the catalogue of %s: its %d. thing is '%s', a %s", c.name.c_str(), at + 1, r.name.c_str(), r.role.c_str());
                CHECK(!r.note.empty() && r.w >= 1 && r.w <= 3 && r.h >= 1 && r.h <= 3, "%s has no note, or a ground beyond 3 x 3 tiles", r.name.c_str());
                CHECK(role != 1 || thing_lights(r) > 0, "the light %s has no light", r.name.c_str());
                builds.insert(thing_build(r));
                names.insert(r.name);
                check_whole(r);
            }
        // its things differ from each other in build, not only in size: four in five of them at the least
        CHECK(builds.size() * 5 >= things.size() * 4 && names.size() == things.size(), "the catalogue of %s has %zu builds in %zu things", c.name.c_str(), builds.size(), things.size());
        // another seed, another catalogue; the same seed, the same
        CHECK(catalogue_text(c, 2) != catalogue_text(c, 1) && catalogue_text(c, 1) == catalogue_text(c, 1), "the catalogue of %s does not follow its seed", c.name.c_str());
        CHECK(catalogue_info(c, 1).redrawn == 0, "the catalogue of %s for seed 1 has %d things drawn again", c.name.c_str(), catalogue_info(c, 1).redrawn);
    }
    // the crafts are told apart by what they make: no two catalogues share more than two things of a build and a material
    const std::vector<CraftRecord> crafts = builtin_crafts();
    for (std::size_t a = 0; a < crafts.size(); ++a)
        for (std::size_t b = a + 1; b < crafts.size(); ++b) {
            int shared = 0;
            for (const ObjectRecord& x : catalogue(crafts[a], 1))
                for (const ObjectRecord& y : catalogue(crafts[b], 1)) shared += thing_build(x) == thing_build(y) && x.lines[0].of == y.lines[0].of;
            CHECK(shared <= 2, "the crafts %s and %s share %d things of one build and material", crafts[a].name.c_str(), crafts[b].name.c_str(), shared);
        }
}

// ================================================================= limits ==

namespace {

ObjectRecord record_of(const std::string& body) {
    std::string why;
    const Records r = read("define object probe\n" + body + "end\n", why);
    CHECK(why.empty() && r.objects.size() == 1, "a record that should read does not: %s\n%s", why.c_str(), body.c_str());
    return r.objects.empty() ? ObjectRecord{} : r.objects[0];
}

// A record as code builds it, unchecked: its lines from text that the reader would refuse for a hard limit.
ObjectRecord unchecked(const std::string& sound, const std::vector<std::pair<std::size_t, std::pair<const char*, double>>>& changes) {
    ObjectRecord r = record_of(sound);
    for (const auto& [line, change] : changes)
        if (line < r.lines.size()) r.lines[line].set(change.first, change.second);
    return r;
}

bool has_fault(const ObjectRecord& r, ThingFault::What what) {
    for (const ThingFault& f : thing_faults(r))
        if (f.what == what) return true;
    return false;
}

}  // namespace

TEST_SUITE(craft_limits) {
    const std::string two = "role marker\npart block wide 0.3 tall 0.5 of stone\npart block wide 0.2 tall 0.2 of stone\n";
    // a part that touches nothing of what carries it, and does not float: caught, at reading too; if it floats it is kept
    {
        const ObjectRecord loose = unchecked(two, {{1, {"aside", 0.6}}});
        CHECK(has_fault(loose, ThingFault::touch), "a block set 0.6 m aside of the block under it touches it, by the limits");
        const std::string why = refusal("define object loose\n" + write_record(loose).substr(write_record(loose).find('\n') + 1));
        CHECK(has(why, "line 1:") && has(why, "touches nothing of the block that carries it") && has(why, "floats"), "a loose part is refused with: %s", why.c_str());
        ObjectRecord floating = loose;
        floating.lines[1].set("floats", 0.1);
        CHECK(thing_faults(floating).empty(), "a part that floats aside of what is below it breaks a limit");
        CHECK(thing_faults(record_of(two)).empty(), "a block on a block breaks a limit");
        // a part that overhangs, but stands on what carries it, is kept
        CHECK(thing_faults(unchecked(two, {{1, {"aside", 0.2}}})).empty(), "a block that overhangs the block under it breaks a limit");
    }
    // a thing beyond the reach a map allows
    {
        const std::string far = "role monument\npart block wide 0.3 tall 0.5 of stone\npart block wide 0.2 tall 0.2 floats 0.1 of stone\npart block wide 0.2 tall 0.2 floats 0.1 of stone\n"
                                "part block wide 0.2 tall 0.2 floats 0.1 of stone\n";
        const ObjectRecord r = unchecked(far, {{1, {"aside", 2.0}}, {2, {"aside", 2.0}}, {3, {"aside", 2.0}}});
        CHECK(has_fault(r, ThingFault::reach), "a thing whose parts float six metres aside stays inside the reach, by the limits");
        const std::string why = refusal("define object far\n" + write_record(r).substr(write_record(r).find('\n') + 1));
        CHECK(has(why, "line 1:") && has(why, "beyond its ground, and a map allows"), "a thing beyond the reach is refused with: %s", why.c_str());
        // two metres aside it is inside
        CHECK(thing_faults(unchecked(far, {{1, {"aside", 1.0}}})).empty(), "a part that floats a metre aside breaks a limit");
    }
    // a foot beyond its ground
    {
        const ObjectRecord r = unchecked("role container\npart legs wide 0.8 top 0.3 tall 0.5 of iron\npart drum wide 0.3 tall 0.3 of clay\n", {{0, {"wide", 1.3}}});
        CHECK(has_fault(r, ThingFault::ground), "legs 1.3 m apart stand on a ground of one tile, by the limits");
        CHECK(has(refusal("define object wide\n" + write_record(r).substr(write_record(r).find('\n') + 1)), "stands beyond its ground of 1 x 1 tiles"), "legs beyond the ground are not refused for it");
        ObjectRecord two_tiles = r;
        two_tiles.w = 2;
        CHECK(thing_faults(two_tiles).empty(), "legs 1.3 m apart do not stand on a ground of two tiles");
    }
    // an empty picture
    {
        ObjectRecord none;
        none.name = "none", none.role = "marker";
        CHECK(has_fault(none, ThingFault::empty), "a thing without parts draws something, by the limits");
        CHECK(has(refusal("define object none\nrole marker\nend\n"), "says no part"), "a thing without parts reads");
    }
    // nothing else is refused: what follows reads, holds the limits and draws
    const struct {
        const char* what;
        const char* body;
        int lights;
    } kKept[] = {
        {"two lights", "role light\npart block wide 0.5 tall 0.6 of stone\nglow slot at 0.5 wide 0.08 tall 0.2 of lamp\npart block wide 0.5 tall 0.6 of stone\nglow slot at 0.5 wide 0.08 tall 0.2 of lamp\n", 2},
        {"a pair of lights side by side", "role light\ngroup row count 2 spread 0.5\npart drum wide 0.3 tall 0.5 of stone\npart cap dome wide 0.3 tall 0.15 of glass\nglow whole of cyan\n", 2},
        {"a closed ring", "role monument\npart block wide 0.5 tall 0.2 of stone\npart ring wide 0.9 thick 0.1 of stone\n", 0},
        {"a ring with a middle", "role monument\npart block wide 0.5 tall 0.2 of stone\npart ring wide 0.9 thick 0.1 of stone\nglow whole of amber\n", 1},
        {"a lone pair of round parts", "role marker\ngroup row count 2 spread 0.4\npart drum wide 0.3 tall 0.3 of stone\npart cap dome wide 0.3 tall 0.15 of stone\n", 0},
        {"a lopsided stack", "role monument\nlean 0.2\npart block wide 0.6 tall 0.4 of stone\npart block wide 0.5 tall 0.4 aside 0.3 of stone\npart drum wide 0.4 tall 0.5 aside -0.25 of clay\n"
                             "arm bracket west long 0.4 of iron\nhangs drum wide 0.2 tall 0.2 of copper\n", 0},
        {"a huge head on a thin post", "role monument\npart post wide 0.04 tall 2.2 of iron\npart turned wide 1 tall 1.2 of copper\n", 0},
        {"a needle", "role marker\npart post wide 0.02 tall 4.5 of iron\n", 0},
        {"a stack of nine", "role monument\npart slab wide 0.9 tall 0.1 of stone\npart block wide 0.7 tall 0.3 of stone\npart drum wide 0.6 tall 0.3 of clay\npart turned wide 0.6 tall 0.5 of clay\n"
                            "part taper wide 0.5 top 0.3 tall 0.4 of stone\npart cage wide 0.4 tall 0.4 of iron\npart slab round wide 0.5 tall 0.05 of copper\n"
                            "part ring wide 0.5 thick 0.08 of brass\npart cap finial wide 0.2 tall 0.3 of brass\n", 0},
        {"seven lights", "role light\ngroup ring count 7 spread 0.34\npart post wide 0.05 tall 1.2 of iron\npart cage wide 0.16 tall 0.2 of glass\nglow pane of lime\n", 7},
        {"a frieze of rule 30, not mirrored", "role container\npart drum wide 0.7 tall 0.7 of clay\nfrieze at 0.5 tall 0.3 rule 30 cell 0.05 start 9 free of paint\n", 0},
        {"a part on a cap", "role monument\npart block wide 0.5 tall 0.4 of stone\npart cap pyramid wide 0.5 tall 0.3 of stone\npart block wide 0.3 tall 0.3 of stone\n", 0},
        {"a thing as broad as two tiles", "role container\nground 2 1\npart block wide 1.9 tall 0.6 of boards\n", 0},
        {"a thing on three by three tiles", "role monument\nground 3 3\npart slab wide 2.8 deep 2.8 tall 0.2 of stone\npart drum wide 1.5 tall 2 of stone\n", 0},
        {"two different stacks on one base", "role monument\nground 2 1\nstack at -0.5\npart drum wide 0.3 tall 0.5 of stone\nstack at 0.5\npart block wide 0.3 tall 0.8 of stone\n", 0},
        {"an arm with three lanterns along it", "role light\npart post wide 0.1 tall 1.6 of iron\narm straight long 0.7 at 0.9 of iron\nhangs cage wide 0.14 tall 0.18 along 0.3 of brass\n"
                                                "glow pane of lamp\nhangs cage wide 0.14 tall 0.18 along 0.65 of brass\nglow pane of lamp\nhangs cage wide 0.14 tall 0.18 along 1 of brass\nglow pane of lamp\n", 3},
        {"a thing that leans west and back", "role marker\nlean -0.3 0.3\npart post wide 0.1 tall 1.5 of iron\n", 0},
        {"a part set toward the viewer", "role monument\npart slab wide 0.8 deep 0.8 tall 0.1 of stone\npart drum wide 0.2 tall 0.4 toward -0.25 of clay\n", 0},
        {"a fork of three, joined by an arch", "role monument\nground 2 1\npart slab wide 1.6 deep 0.4 tall 0.1 of stone\nfork row count 3 spread 0.6\npart post wide 0.1 tall 1.2 of stone\n"
                                               "join arch at 1 of stone\n", 0},
    };
    for (const auto& k : kKept) {
        const ObjectRecord r = record_of(k.body);
        if (r.lines.empty()) continue;
        CHECK(thing_faults(r).empty(), "%s breaks a hard limit: %s", k.what, thing_faults(r).empty() ? "" : thing_faults(r)[0].why.c_str());
        CHECK(thing_lights(r) == k.lights, "%s has %d lights", k.what, thing_lights(r));
        for (const int T : {16, 32}) CHECK(shown(draw_thing(r, day(), 3, 1, 0, T)).pixels >= 4, "%s draws nothing at %d", k.what, T);
    }
    // nothing is thinner than a pixel: a post of two centimetres is drawn a pixel wide, from its foot to its top
    {
        const ObjectRecord needle = record_of("role marker\npart post wide 0.02 tall 2 of iron\n");
        for (const int T : {16, 24, 32}) {
            const Image img = draw_thing(needle, day(), 3, 0, 0, T);
            const Shown s = shown(img);
            // (its column: the one with the most of it)
            int most = 0;
            for (int x = s.x0; x <= s.x1; ++x) {
                int n = 0;
                for (int y = s.y0; y <= s.y1; ++y) n += img.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(img.width) + static_cast<std::size_t>(x)) * 4 + 3] == 255;
                most = std::max(most, n);
            }
            CHECK(most >= 2 * T - 2, "a post of 2 cm and 2 m is drawn %d pixels high at %d", most, T);
        }
    }
    // the reach of a thing follows from its height, between the least and the widest of the hand-made kinds
    {
        const ObjectRecord low = record_of("role container\npart drum wide 0.5 tall 0.4 of clay\n"), tall = record_of("role marker\npart post wide 0.1 tall 4.6 of iron\n");
        CHECK(thing_reach(low, 32) == 96 && thing_reach(tall, 32) > thing_reach(low, 32) && thing_reach(tall, 32) <= 160 && thing_reach(tall, 16) == thing_reach(tall, 32) / 2,
              "the reach of a low thing is %d and of a tall one %d (at 16: %d)", thing_reach(low, 32), thing_reach(tall, 32), thing_reach(tall, 16));
        CHECK(std::fabs(thing_height(tall) - 4.6) < 1e-9, "a post of 4.6 m is %.2f m tall", thing_height(tall));
    }
}

// ============================================================== generated ==

namespace {

// The hash of the text of the crafts and catalogues of the seeds 1 to 12, as gcc and clang make them.
const uint64_t kCataloguesHash = 0x566135b2a28bddd4ULL;

}  // namespace

TEST_SUITE(craft_generated) {
    const int kSeeds = 200;
    // what occurs, by role
    std::map<std::string, int> seen[kThingRoles], builds[kThingRoles];
    std::set<int> stacks, lights, groups;
    std::set<std::pair<int, int>> grounds;
    int things[kThingRoles] = {}, repaired = 0, redrawn = 0, needles = 0, broad = 0, heads = 0, mirrored = 0, lopsided = 0, all_things = 0;
    std::string why_redrawn;
    std::set<std::string> crafts;
    std::string previous_builds;
    int alike = 0;
    for (int seed = 1; seed <= kSeeds; ++seed) {
        const CraftRecord& c = generated_craft(static_cast<uint64_t>(seed));
        CHECK(c.name == generated_name(static_cast<uint64_t>(seed)) && !c.note.empty(), "the craft of seed %d is called '%s'", seed, c.name.c_str());
        const std::vector<ObjectRecord>& all = catalogue(c, static_cast<uint64_t>(seed));
        CHECK(all.size() == static_cast<std::size_t>(catalogue_size(c)), "the catalogue of seed %d has %zu things", seed, all.size());
        const CatalogueInfo& info = catalogue_info(c, static_cast<uint64_t>(seed));
        repaired += info.repaired, redrawn += info.redrawn;
        for (const std::string& w : info.why)
            if (w.find("drawn again") == 0 && why_redrawn.size() < 400) why_redrawn += w + "; ";
        // (the craft itself, without its name and its note, is one of a kind)
        CraftRecord bare = c;
        bare.name = "x", bare.note.clear();
        crafts.insert(write_record(bare));
        std::string its_builds;
        int at = 0;
        for (int role = 0; role < kThingRoles; ++role)
            for (int k = 1; k <= catalogue_count(c, role); ++k, ++at) {
                if (at >= static_cast<int>(all.size())) break;
                const ObjectRecord& r = all[static_cast<std::size_t>(at)];
                CHECK(r.role == role_name(role) && r.name == c.name + " " + role_name(role) + " " + std::to_string(k), "seed %d: its %d. thing is '%s', a %s", seed, at + 1, r.name.c_str(),
                      r.role.c_str());
                // the hard limits, measured on what is drawn at 16, 24 and 32 pixels
                const std::vector<ThingFault> faults = thing_faults(r);
                CHECK(faults.empty(), "%s breaks a hard limit: %s (on tiles of %d pixels)", r.name.c_str(), faults.empty() ? "" : faults[0].why.c_str(), faults.empty() ? 0 : faults[0].tile);
                CHECK(thing_height(r) <= kThingTallest, "%s is %.2f m tall", r.name.c_str(), thing_height(r));
                CHECK(role != 1 || thing_lights(r) >= 1, "the light %s has no light", r.name.c_str());
                ++things[role], ++all_things;
                ++builds[role][thing_build(r)];
                its_builds += thing_build(r) + ";";
                grounds.insert({r.w, r.h});
                std::map<std::string, int>& s = seen[role];
                int parts = 0, members = 1;
                double widest = 0, post = 0, head = 0;
                bool off = r.lean != 0 || r.lean_y != 0;
                for (const ThingLine& l : r.lines) {
                    if (l.word == "part" || l.word == "hangs" || l.word == "holds") {
                        ++s["part " + l.kind];
                        if (!l.form.empty()) ++s["part " + l.kind + " " + l.form];
                        ++s["of " + l.of];
                        parts += l.word == "part";
                        widest = std::max(widest, std::max(l.number("wide"), l.number("top")) / std::max(1, r.w));
                        if (l.word == "part" && l.kind == "post") post = l.number("wide");
                        else if (l.word == "part" && post > 0) head = std::max(head, l.number("wide") / post);
                        if (l.word == "holds") ++s["holds"];
                        if (l.word == "hangs" && l.number("along") >= 0) ++s["hangs along"];
                        if (l.number("floats") > 0) ++s["floats"];
                        if (l.number("aside") > 0) ++s["aside east"], off = true;
                        if (l.number("aside") < 0) ++s["aside west"], off = true;
                        if (l.number("toward") != 0) ++s["toward"], off = true;
                        if (l.number("hollow") > 0) ++s["hollow"];
                    } else if (l.word == "arm" || l.word == "branch" || l.word == "tip" || l.word == "group" || l.word == "fork" || l.word == "join" || l.word == "moves" ||
                               l.word == "glow" || l.word == "mark" || l.word == "lugs" || l.word == "panel" || l.word == "screen" || l.word == "liquid") {
                        ++s[l.word + " " + l.kind];
                        ++s[l.word];
                        if (l.word == "arm") off = off || (l.form != "both" && l.form != "round");
                        if (l.word == "group") members = static_cast<int>(l.number("count"));
                        if (l.word == "lugs" && l.form != "both") off = true;
                    } else {
                        ++s[l.word];
                    }
                }
                if (r.lean != 0) ++s["lean"];
                if (r.lean_y != 0) ++s["lean back"];
                stacks.insert(parts);
                groups.insert(members);
                if (role == 1) lights.insert(thing_lights(r));
                needles += thing_height(r) >= 3.0 && widest <= 0.2;
                broad += widest >= 0.95;
                heads += head >= 4;
                (off ? lopsided : mirrored)++;
            }
        alike += its_builds == previous_builds;
        previous_builds = its_builds;
    }
    // few things are mended, and close to none is drawn again
    CHECK(redrawn * 100 <= all_things, "%d of %d things were drawn again: %s", redrawn, all_things, why_redrawn.c_str());
    CHECK(repaired * 8 <= all_things, "%d of %d things were mended", repaired, all_things);
    // the space is covered: with every role, every kind of part, limb, layout, motion, material and dress (and every part
    // in each of its forms over all roles)
    std::vector<std::string> want;
    for (const char* k : part_kinds()) want.push_back(std::string("part ") + k);
    for (const char* m : thing_materials()) want.push_back(std::string("of ") + m);
    for (const char* m : thing_colours()) want.push_back(std::string("of ") + m);
    for (const char* k : arm_kinds()) want.push_back(std::string("arm ") + k);
    for (const char* k : tip_kinds()) want.push_back(std::string("tip ") + k);
    for (const char* k : layout_kinds()) want.push_back(std::string("group ") + k);
    for (const char* k : join_kinds()) want.push_back(std::string("join ") + k);
    for (const char* k : motion_kinds()) want.push_back(std::string("moves ") + k);
    for (const char* k : dress_words()) want.push_back(k);
    for (const char* w : {"branch", "fork row", "fork ring", "stack", "holds", "hangs along", "panel panel", "panel louvres", "panel hatch", "panel seam", "panel battens",
                          "panel straps", "lugs lug", "lugs handle", "lugs ring", "mark arrow", "mark bars", "mark glyph", "glow slot", "glow band", "glow pane", "glow whole",
                          "glow fire", "floats", "aside east", "aside west", "toward", "lean", "lean back", "hollow"})
        want.push_back(w);
    for (int role = 0; role < kThingRoles; ++role) {
        std::map<std::string, int>& s = seen[role];
        std::string missing;
        for (const std::string& w : want)
            if (s[w] == 0) missing += (missing.empty() ? "" : ", ") + w;
        CHECK(missing.empty(), "over %d seeds no %s has: %s", kSeeds, role_name(role), missing.c_str());
        // no single build takes as much as a twentieth of a role
        int most = 0;
        std::string which;
        for (const auto& [build, n] : builds[role])
            if (n > most) most = n, which = build;
        CHECK(most * 20 < things[role], "the build '%s' is %d of the %d %ss", which.c_str(), most, things[role], role_name(role));
        CHECK(builds[role].size() * 2 >= static_cast<std::size_t>(things[role]), "the %d %ss have %zu builds", things[role], role_name(role), builds[role].size());
    }
    std::vector<std::string> over_all;
    for (const ThingLineInfo& info : thing_lines())
        if (std::string(info.word) == "part")
            for (std::size_t f = 1; f < info.forms.size(); ++f) over_all.push_back(std::string("part ") + info.kind + " " + info.forms[f]);
    for (const char* k : {"screen text", "screen trace", "screen grid", "liquid still", "liquid ripple"}) over_all.push_back(k);
    for (const std::string& form : over_all) {
        int n = 0;
        for (int role = 0; role < kThingRoles; ++role) n += seen[role][form];
        CHECK(n > 0, "over %d seeds no thing has `%s`", kSeeds, form.c_str());
    }
    // grounds from one tile to three by three
    for (int w = 1; w <= 3; ++w)
        for (int h = 1; h <= 3; ++h) CHECK(grounds.count({w, h}), "over %d seeds no thing stands on %d x %d tiles", kSeeds, w, h);
    // the extremes: stacks of one to nine parts; one light and seven; groups of one to twelve; needles, things as broad as
    // their ground, great heads on thin posts; mirrored things and lopsided ones
    for (const int n : {1, 2, 3, 4, 5, 6, 9}) CHECK(stacks.count(n) || (n == 9 && *stacks.rbegin() >= 9), "no stack of %d parts over %d seeds", n, kSeeds);
    for (int n = 1; n <= 7; ++n) CHECK(lights.count(n), "no light of %d lights over %d seeds", n, kSeeds);
    for (int n = 1; n <= 12; ++n) CHECK(groups.count(n), "no group of %d over %d seeds", n, kSeeds);
    CHECK(needles >= 5 && broad >= 5 && heads >= 5, "%d needles of three metres, %d things as broad as their ground, %d heads four times as wide as their post", needles, broad, heads);
    CHECK(mirrored * 5 >= all_things && lopsided * 5 >= all_things, "%d things are their own mirror image, %d are lopsided", mirrored, lopsided);
    // two seeds, two crafts
    CHECK(crafts.size() == static_cast<std::size_t>(kSeeds), "%zu different crafts over %d seeds", crafts.size(), kSeeds);
    CHECK(alike == 0, "%d catalogues have the builds of the catalogue of the seed before", alike);

    // the same seed gives the same craft and catalogue: twice, and from every compiler
    std::string text;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        const CraftRecord again = generate_craft(seed);
        CHECK(write_record(again) == write_record(generated_craft(seed)), "the craft of seed %llu is another the second time", static_cast<unsigned long long>(seed));
        text += catalogue_text(generated_craft(seed), seed);
    }
    if (sgtest::print_mode()) std::printf("craft_generated: the hash of the catalogues of the seeds 1 to 12 is 0x%016llxULL\n", static_cast<unsigned long long>(sgtest::fnv64(text)));
    else CHECK(sgtest::fnv64(text) == kCataloguesHash, "the crafts and catalogues of the seeds 1 to 12 changed: their hash is 0x%016llx", static_cast<unsigned long long>(sgtest::fnv64(text)));

    // a catalogue printed and read back (under a name of one's own: generated-... is the generator's) draws the same
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        const CraftRecord& c = generated_craft(seed);
        const std::string printed = catalogue_text(c, seed);
        std::string why;
        // (under the generator's names its own records read, and add nothing; anything else under them is refused)
        const Records own = read(printed, why);
        CHECK(why.empty() && own.empty(), "the catalogue of seed %llu, as the generator wrote it, does not read as nothing new: %s", static_cast<unsigned long long>(seed), why.c_str());
        const std::size_t first_thing = printed.find("define object ");
        const std::string its_craft = printed.substr(0, first_thing), its_things = printed.substr(first_thing);
        CHECK(has(refusal(replaced(its_craft, "\nnote ", "\nnote changed: ") + its_things), "is a name of the generator") &&
                  has(refusal(its_craft + replaced(its_things, "\nnote ", "\nnote changed: ")), "is a name of the generator"),
              "the catalogue of seed %llu, changed, reads under the generator's name", static_cast<unsigned long long>(seed));
        // (the names of the craft and of its things, and nothing else: a plant generated-N may start as the craft's name)
        const std::string kept = "kept " + std::to_string(seed);
        const Records back = read(replaced(replaced(printed, "define craft " + c.name + "\n", "define craft " + kept + "\n"), "define object " + c.name + " ", "define object " + kept + " "),
                                  why);
        const std::size_t size = static_cast<std::size_t>(catalogue_size(c));
        CHECK(why.empty() && back.crafts.size() == 1 && back.objects.size() == size, "the catalogue of seed %llu does not read back: %s", static_cast<unsigned long long>(seed), why.c_str());
        if (back.crafts.size() != 1 || back.objects.size() != size) continue;
        std::string again = write_record(back.crafts[0]);
        for (const ObjectRecord& r : back.objects) again += write_record(r);
        CHECK(replaced(replaced(again, "define craft " + kept + "\n", "define craft " + c.name + "\n"), "define object " + kept + " ", "define object " + c.name + " ") == printed,
              "the catalogue of seed %llu reads back as other records", static_cast<unsigned long long>(seed));
        const std::vector<ObjectRecord>& things_of = catalogue(c, seed);
        for (std::size_t k = 0; k < things_of.size(); ++k)
            for (const int T : {32, 16}) {
                const long diff = differing_pixels(draw_thing(things_of[k], dusk(), seed, 1, 2, T), draw_thing(back.objects[k], dusk(), seed, 1, 2, T));
                CHECK(diff == 0, "%s read back draws differently at %d: %ld pixels", things_of[k].name.c_str(), T, diff);
            }
    }
    // `generated` is the craft of the seed at hand; a thing of a generated catalogue is found by its name
    {
        const int n = catalogue_count(generated_craft(7), 1);
        const ObjectRecord* light = find_object_record("generated-7 light " + std::to_string(n), nullptr);
        CHECK(n > 0 && light && light == catalogue_thing(generated_craft(7), 7, 1, n), "generated-7 light %d is not found by its name", n);
        CHECK(!find_object_record("generated-7 light " + std::to_string(n + 1), nullptr) && !find_object_record("generated light 1", nullptr), "a thing that no catalogue has is found");
        CHECK(find_craft_record("generated-7", nullptr) == &generated_craft(7), "generated-7 is not the craft of seed 7");
    }
}

// =================================================================== maps ==

namespace {

// A yard with a craft, a thing and a craft of its own, things by their names and by their roles.
const char* const kCraftYard =
    "view top\n"
    "seed 11\n"
    "craft river clay\n"
    "define object salt jar\n"
    "note a jar of one's own\n"
    "role container\n"
    "part drum wide 0.5 tall 0.1 of stone\n"
    "part turned wide 0.6 tall 0.6 of clay\n"
    "band at 0.5 of paint\n"
    "end\n"
    "define craft river clay\n"
    "like turned clay\n"
    "slender 0.5\n"
    "end\n"
    "object salt jar 1 3\n"
    "object urn 3 3 seed 5\n"
    "object container 5 3\n"
    "object container 2 7 3\n"
    "object light 9 3\n"
    "object light 2 11 3\n"
    "object marker 13 3\n"
    "object monument 6 6\n"
    "object generated-7 light 2 9 6\n"
    "object crate 11 6\n"
    "object stone circle 13 6\n"
    "layer town\n"
    "2222222222222222\n"
    "2222222222222222\n"
    "2222222222222222\n"
    "2223333333333322\n"
    "2223333333333322\n"
    "2223333333333322\n"
    "2223333333333322\n"
    "2222222222222222\n"
    "2222222222222222\n";

std::string map_error(const std::string& text, const Records* known = nullptr) {
    MapSpec spec;
    std::string error;
    return read_map(text, spec, error, known) ? std::string() : error;
}

std::string yard_with(const std::string& lines) { return std::string("view top\nseed 3\n") + lines + "layer town\n22222\n22222\n22222\n22222\n"; }

uint64_t baked_hash(const Baked& b) {
    uint64_t h = sgtest::fnv64(baked_json(b, "map"), kStart);
    h = sgtest::fnv64(baked_tmx(b, "map"), h);
    for (std::size_t l = 0; l < b.layers.size(); ++l) h = add(sgtest::fnv64(baked_tsx(b, l, "map"), h), b.layers[l].sheet);
    return add(h, b.things);
}

}  // namespace

TEST_SUITE(craft_maps) {
    MapSpec spec;
    std::string error;
    const bool ok = read_map(kCraftYard, spec, error);
    CHECK(ok, "the yard does not read: %s", error.c_str());
    if (!ok) return;
    CHECK(spec.craft == "river clay" && spec.objects.size() == 11 && spec.records.objects.size() == 1 && spec.records.crafts.size() == 1, "the yard reads with the craft '%s', %zu objects",
          spec.craft.c_str(), spec.objects.size());
    // the map keeps what its text says; what is drawn is the thing of the record
    const std::vector<Building> placed = map_objects(spec);
    CHECK(placed.size() == spec.objects.size(), "%zu of the %zu objects are placed", placed.size(), spec.objects.size());
    if (placed.size() != 11) return;
    CHECK(spec.objects[2].kind == "container" && spec.objects[3].kind == "container 2" && spec.objects[8].kind == "generated-7 light 2" && spec.objects[1].seed == 5 && spec.objects[10].w == 2,
          "the objects of the yard are read wrongly");
    CHECK(placed[0].kind == "salt jar" && placed[1].kind == "urn" && placed[3].kind == "river clay container 2" && placed[5].kind == "river clay light 2" && placed[7].kind == "river clay monument 1" &&
              placed[8].kind == "generated-7 light 2" && placed[9].kind == "crate" && placed[9].thing < 0 && placed[10].kind == "stone circle",
          "the objects of the yard are placed wrongly: %s, %s, %s", placed[3].kind.c_str(), placed[5].kind.c_str(), placed[8].kind.c_str());
    for (std::size_t k = 0; k < placed.size(); ++k) CHECK((placed[k].thing >= 0) == (k != 9), "object %zu is %s thing of a record", k, placed[k].thing >= 0 ? "a" : "no");
    // a role without a number: the object's seed chooses, the same each time
    CHECK(placed[2].kind.substr(0, 21) == "river clay container " && map_objects(spec)[2].kind == placed[2].kind && placed[4].kind.substr(0, 17) == "river clay light ",
          "a container of the craft is '%s'", placed[2].kind.c_str());
    // the catalogue is that of the map's seed, of the map's own craft
    CHECK(write_record(thing_record(placed[3].thing)) == write_record(*catalogue_thing(*spec.records.craft("river clay"), 11, 0, 2)),
          "container 2 is not the second container of the craft's catalogue for the map's seed");

    // written and read back: the same text, the same picture
    const std::string text = write_map(spec);
    MapSpec back;
    CHECK(read_map(text, back, error) && write_map(back) == text && back.objects == spec.objects && back.craft == spec.craft, "the yard does not read back as the same map: %s", error.c_str());
    CHECK(has(text, "craft river clay\n") && has(text, "define object salt jar\n") && has(text, "define craft river clay\n") && has(text, "object salt jar 1 3\n") &&
              has(text, "object urn 3 3 seed 5\n") && has(text, "object container 2 7 3\n") && has(text, "object generated-7 light 2 9 6\n") && has(text, "object stone circle 13 6\n") &&
              has(text, "object crate 11 6\n"),
          "the yard as text:\n%s", text.c_str());
    for (const int T : {32, 16}) {
        spec.tile = back.tile = T;
        for (const int f : {0, 3}) CHECK(differing_pixels(render_map(spec, f), render_map(back, f)) == 0, "at %d, frame %d: the yard read back draws differently", T, f);
        // baked: every frame of the map baked is the map drawn whole; the files carry the things
        const Baked b = bake(spec);
        CHECK(b.objects.size() == 11 && b.objects[3].kind == "river clay container 2" && b.objects[3].thing >= 0, "at %d: the objects of the baked yard", T);
        for (int f = 0; f < b.frames; ++f) {
            const long diff = differing_pixels(b.picture(f), render_map(spec, f));
            CHECK(diff == 0, "at %d, frame %d: the yard baked differs from the yard drawn whole in %ld pixels", T, f, diff);
        }
        const std::string json = baked_json(b, "yard"), tmx = baked_tmx(b, "yard");
        CHECK(has(json, "{\"kind\": \"salt jar\", \"x\": 1, \"y\": 3, \"w\": 1, \"h\": 1, \"role\": \"container\", \"seed\": ") && has(json, "\"kind\": \"river clay monument 1\"") &&
                  has(json, "{\"kind\": \"stone circle\", \"x\": 13, \"y\": 6, \"w\": 2, \"h\": 1, \"role\": \"monument\"") && has(json, "{\"kind\": \"crate\", \"x\": 11, \"y\": 6, \"w\": 1, \"h\": 1, \"make\": "),
              "at %d: the JSON does not list the things", T);
        CHECK(has(tmx, "name=\"river clay light 2\" type=\"river clay light 2\" x=\"" + std::to_string(11 * T) + "\"") && has(tmx, "<property name=\"role\" value=\"light\"/>") &&
                  has(tmx, "nextobjectid=\"12\""),
              "at %d: the map for Tiled does not list the things", T);
    }
    spec.tile = 32;
    // the things move with the loop where they have a fire or a lamp at dusk: frame kSmokeFrames is frame 0
    CHECK(differing_pixels(render_map(spec, kSmokeFrames), render_map(spec, 0)) == 0, "frame %d of the yard is not frame 0", kSmokeFrames);

    // no thing of the detail layer stands on what an object draws
    {
        MapSpec dressed = spec;
        dressed.details = 4;
        const Baked d = bake(dressed);
        const Image objects = draw_standing({}, map_objects(dressed), dressed.W, dressed.H, tint_of(dressed), dressed.seed, dressed.weather, 0);
        int on = 0;
        for (const BakedPlaced& p : d.placed) {
            const BakedThing& t = d.thing[static_cast<std::size_t>(p.thing)];
            const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y;
            bool hit = false;
            for (int y = std::max(0, y0); y < std::min(objects.height, y0 + t.h) && !hit; ++y)
                for (int x = std::max(0, x0); x < std::min(objects.width, x0 + t.w) && !hit; ++x)
                    hit = objects.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(objects.width) + static_cast<std::size_t>(x)) * 4 + 3] != 0;
            on += hit;
        }
        CHECK(d.placed.size() > 20 && on == 0, "%d of the %zu things of the detail layer lie on what the objects draw", on, d.placed.size());
    }

    // a thing by its name is the thing of the craft's catalogue: drawn the same
    {
        MapSpec a, b;
        const bool both = read_map(yard_with("craft generated-7\nobject light 2 2 2\n"), a, error) && read_map(yard_with("object generated-7 light 2 2 2\n"), b, error);
        CHECK(both && differing_pixels(render_map(a, 0), render_map(b, 0)) == 0, "`craft generated-7` with `object light 2` is not `object generated-7 light 2`: %s", error.c_str());
        // `craft generated`: the craft of the map's seed
        MapSpec c, d;
        const bool own = read_map(yard_with("craft generated\nobject monument 2 2\n"), c, error) && read_map(yard_with("craft generated-3\nobject monument 2 2\n"), d, error);
        CHECK(own && differing_pixels(render_map(c, 0), render_map(d, 0)) == 0, "`craft generated` is not the craft of the map's seed: %s", error.c_str());
        // the plain craft: the hand-made kinds
        MapSpec p;
        const bool plain = read_map(yard_with("craft plain\nobject container 1 1 2\nobject container 2 2 2\nobject light 3 2\nobject marker 3 1\n"), p, error);
        CHECK(plain, "a map of the plain craft does not read: %s", error.c_str());
        if (plain) {
            const std::vector<Building> o = map_objects(p);
            CHECK(o.size() == 4 && o[0].kind == "crate" && o[1].kind == "barrel" && o[2].kind == "lamp" && o[3].kind == "sign" && o[0].thing < 0, "the plain craft places other than hand-made kinds");
        }
    }

    // refusals: each at its line, with its reason
    const struct {
        std::string text;
        const char* line;
        const char* reason;
    } kRefused[] = {
        {yard_with("object anvil 1 1\n"), "line 3:", "no kind of object called 'anvil' (there are: crate, barrel"},
        {yard_with("object container 1 1\n"), "line 3:", "stands for a thing of the map's craft, and the map names none"},
        {yard_with("craft bronze\nobject container 1 1\n"), "line 3:", "no craft called 'bronze' (there are: plain, turned clay"},
        {yard_with("craft turned clay\nobject light 3 1 1\n"), "line 4:", "the catalogue of turned clay has 2 lights: there is no light 3"},
        {yard_with("craft plain\nobject monument 1 1\n"), "line 4:", "the plain craft has no monuments"},
        {yard_with("object urn 9 1\n"), "line 3:", "does not lie inside the map"},
        {yard_with("object stone circle 4 1\n"), "line 3:", "(2 x 1 tiles) does not lie inside the map"},
        {yard_with("object urn 1 1\nobject tall jar 1 1\n"), "", "stands on a tile of the urn at 1, 1"},
        {yard_with("object urn 1 1 seed 0\n"), "line 3:", "an object's seed is a whole number above 0"},
        {yard_with("define object pot\nrole container\npart drum wide 9 tall 0.3 of clay\nend\nobject pot 1 1\n"), "line 5:", "wide 9 is out of its range"},
        {yard_with("define object pot\nrole container\npart drum wide 0.4 tall 0.3 of clay\nobject pot 1 1\n"), "line 6:", "has no end"},
    };
    for (const auto& k : kRefused) {
        const std::string why = map_error(k.text);
        CHECK(has(why, k.line) && has(why, k.reason), "a map is refused wrongly, or not at all: '%s' (wanted '%s ... %s')", why.c_str(), k.line, k.reason);
    }

    // records of a file: a map that names them carries them when it is written out, and no others
    {
        std::string why;
        const Records known = read(craft_sample_text(), why);
        MapSpec m;
        const bool read_it = read_map(yard_with("craft salt works\nobject signal mast 0 2\nobject container 1 0\n"), m, error, &known);
        CHECK(read_it && m.records.objects.size() == 1 && m.records.objects[0].name == "signal mast" && m.records.crafts.size() == 1, "a map does not carry the records it names: %s",
              error.c_str());
        if (read_it) {
            MapSpec alone;
            CHECK(read_map(write_map(m), alone, error) && differing_pixels(render_map(alone, 0), render_map(m, 0)) == 0, "a map written with its records does not read alone: %s", error.c_str());
        }
        CHECK(has(map_error(yard_with("object signal mast 1 2\n")), "no kind of object called 'signal mast'"), "a thing of a file is known without the file");
    }

    // a scene in a craft and in a biome of one's own that a file holds: the craft is taken before the biome's record is
    // carried into the map; a biome that nothing holds is still refused
    {
        Records files;
        const bool read_them = read_records("define biome dusk\nworld temperate\ngrass hue 3\nend\n", files, error);
        CHECK(read_them && files.biomes.size() == 1, "the biome of this test does not read: %s", error.c_str());
        for (const char* scene : {"town", "village"}) {
            MapSpec m;
            CHECK(sample_map(scene, 1, m), "no sample map called %s", scene);
            m.biome = "dusk";
            const bool used = use_craft(m, scene, "cut stone", &files, error);
            CHECK(used && m.craft == "cut stone", "the %s in a biome of a file does not take a craft: %s", scene, error.c_str());
            CHECK(used && carry_records(m, files, error) && check_map(m, error) && m.records.biomes.size() == 1, "the %s in a biome of a file and a craft is no map: %s", scene, error.c_str());
            MapSpec none;
            CHECK(sample_map(scene, 1, none), "no sample map called %s", scene);
            none.biome = "nowhere";
            CHECK(!use_craft(none, scene, "cut stone", &files, error) && has(error, "no biome called 'nowhere'"), "the %s in a biome that nothing holds takes a craft: %s", scene, error.c_str());
        }
    }

    // the scenes: without a craft, and with `plain`, each is as it was; with a craft its things stand where the rules allow
    for (const char* scene : {"town", "village", "works", "station"}) {
        MapSpec plain;
        CHECK(sample_map(scene, 1, plain), "no sample map called %s", scene);
        const std::string before = write_map(plain);
        MapSpec same = plain;
        CHECK(use_craft(same, scene, "", nullptr, error) && write_map(same) == before && same.objects == plain.objects, "the %s without a craft is another map", scene);
        CHECK(use_craft(same, scene, "plain", nullptr, error) && write_map(same) == before && same.craft.empty(), "the %s in the plain craft is another map", scene);
        CHECK(!has(before, "craft ") && !has(before, "define object"), "the %s names a craft or a thing without being asked", scene);
        MapSpec none = plain;
        CHECK(!use_craft(none, scene, "bronze", nullptr, error) && has(error, "no craft called 'bronze'") && write_map(none) == before, "a craft that there is not is taken: %s", error.c_str());
        for (const char* craft : {"cut stone", "generated-5"}) {
            MapSpec m = plain;
            const bool used = use_craft(m, scene, craft, nullptr, error);
            CHECK(used && m.craft == craft && check_map(m, error), "the %s in the craft %s: %s", scene, craft, error.c_str());
            if (!used) continue;
            const CraftRecord& record = *find_craft_record(craft, nullptr);
            int roles[kThingRoles] = {}, old = 0;
            const std::vector<Building> o = map_objects(m);
            CHECK(o.size() == m.objects.size(), "the %s in %s: %zu of its %zu objects are placed", scene, craft, o.size(), m.objects.size());
            for (std::size_t k = 0; k < o.size(); ++k) {
                if (o[k].thing >= 0) roles[std::max(0, find_role(thing_record(o[k].thing).role))] += 1;
                for (const char* kind : made_kinds()) old += m.objects[k].kind == kind;
            }
            // (every hand-made kind stands in the craft's way: a thing of its catalogue, or the kind opened to it)
            CHECK(old == 0, "the %s in %s still has %d hand-made objects", scene, craft, old);
            const auto has_role = [&](int role) { return catalogue_count(record, role) > 0 ? 1 : 0; };
            const std::string name = scene;
            if (name == "town")
                CHECK(roles[0] >= has_role(0) && roles[1] >= 6 * has_role(1) && roles[2] >= 2 * has_role(2) && roles[3] >= has_role(3), "the town in %s has %d containers, %d lights, %d markers, %d monuments",
                      craft, roles[0], roles[1], roles[2], roles[3]);
            if (name == "village")
                CHECK(roles[0] >= 2 * has_role(0) && roles[1] >= 2 * has_role(1) && roles[2] >= has_role(2) && roles[3] >= has_role(3), "the village in %s has %d containers, %d lights, %d markers, %d monuments",
                      craft, roles[0], roles[1], roles[2], roles[3]);
            // the containers by the huts are not all one thing of the catalogue
            if (name == "village") {
                std::set<std::string> chosen;
                for (const Building& b : o)
                    if (b.thing >= 0 && thing_record(b.thing).role == "container") chosen.insert(b.kind);
                CHECK(static_cast<int>(chosen.size()) >= std::min(2, catalogue_count(record, 0)), "the village in %s: its containers are %zu thing(s) of the catalogue", craft, chosen.size());
            }
            // the yards: the craft's machinery, vessels and instruments where the machines, boilers, tanks, consoles, racks,
            // antennas and coils stood
            if (name == "works") CHECK(roles[4] + roles[5] >= 6, "the works in %s have %d things of machinery and %d vessels in their yard", craft, roles[4], roles[5]);
            if (name == "station") CHECK(roles[4] + roles[6] >= 7, "the station in %s has %d things of machinery and %d instruments in its yard", craft, roles[4], roles[6]);
            // nothing on a line; no light before a door (in the columns of a door at most three rows north of it); nothing on a road of bare earth
            for (std::size_t k = 0; k < o.size(); ++k) {
                const Building& b = o[k];
                const int role = b.thing >= 0 ? find_role(thing_record(b.thing).role) : -1;
                if (role < 0) continue;
                for (const MapLines& l : m.lines)
                    for (int y = b.y; y < b.y + b.h; ++y)
                        for (int x = b.x; x < b.x + b.w; ++x)
                            CHECK(!l.on[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.W) + static_cast<std::size_t>(x)], "the %s in %s: a %s stands on a %s at %d, %d", scene, craft,
                                  b.kind.c_str(), l.kind.c_str(), x, y);
                if (role == 1 || role == 0)
                    for (const Building& house : m.buildings) {
                        if (house.kind != "house" || house.y + house.h > b.y || house.y + house.h < b.y - 3) continue;
                        const BuildingOpening door = building_openings(house, m.seed)[0];
                        CHECK(!(b.x >= door.x0 / 32 - 1 && b.x <= (door.x1 - 1) / 32 + 1), "the %s in %s: a %s stands before a door at %d, %d", scene, craft, b.kind.c_str(), b.x, b.y);
                    }
                if (name == "village") {
                    const std::vector<uint8_t>& g = m.layers[0].ground;
                    const std::size_t W1 = static_cast<std::size_t>(m.W) + 1, at = static_cast<std::size_t>(b.y) * W1 + static_cast<std::size_t>(b.x);
                    const bool road = g[at] == 1 || g[at + 1] == 1 || g[at + W1] == 1 || g[at + W1 + 1] == 1;
                    CHECK(!road, "the village in %s: a %s stands on the road at %d, %d", craft, b.kind.c_str(), b.x, b.y);
                }
            }
            // written and read back, it draws the same; a street keeps one kind of light
            if (name == "town" || name == "village") {
                MapSpec again;
                m.tile = 16;
                CHECK(read_map(write_map(m), again, error) && write_map(again) == write_map(m) && differing_pixels(render_map(again, 0), render_map(m, 0)) == 0,
                      "the %s in %s does not read back and draw the same: %s", scene, craft, error.c_str());
            }
        }
    }
    // a generated craft that has none of a role, or whose things find no room where a hand-made kind stood: the kind opened
    // to it is the generator's own, by its name, and the map reads back (the town of generated-4: its catalogue has no
    // light; the works and the station of generated-1: its machinery finds no room where the engine and the machine stood)
    for (const auto& [scene, craft] : {std::pair<const char*, const char*>{"town", "generated-4"}, {"works", "generated-1"}, {"station", "generated-1"}}) {
        MapSpec m;
        CHECK(sample_map(scene, 1, m), "no sample map called %s", scene);
        const bool used = use_craft(m, scene, craft, nullptr, error);
        CHECK(used, "the %s in %s: %s", scene, craft, error.c_str());
        if (!used) continue;
        int opened = 0;
        for (const Building& b : m.objects) {
            const ObjectRecord* r = find_object_record(b.kind, nullptr);
            if (!r || r->lines.empty() || r->lines[0].word != "made") continue;
            ++opened;
            CHECK(b.kind.rfind(std::string(craft) + " ", 0) == 0 && *r == made_thing(*find_craft_record(craft, nullptr), r->lines[0].kind, r->w, r->h),
                  "the %s in %s: %s is not the kind opened to the craft", scene, craft, b.kind.c_str());
        }
        CHECK(opened > 0, "the %s in %s opens no hand-made kind", scene, craft);
        // (nothing the generator makes is carried; the objects as they are placed, each on the ground of its record)
        const std::string text = write_map(m);
        MapSpec again;
        error.clear();
        CHECK(!has(text, "define object " + std::string(craft)) && read_map(text, again, error) && write_map(again) == text && map_objects(again) == map_objects(m) && check_map(again, error),
              "the %s in %s does not read back as the same map: %s", scene, craft, error.c_str());
    }
    {
        // those names are the generator's as it writes them, on the grounds a thing may have; a file may carry the
        // generator's own record, which adds nothing, and no other of that name
        const ObjectRecord* lamp = find_object_record("generated-4 lamp 1 by 1", nullptr);
        CHECK(lamp && *lamp == made_thing(generated_craft(4), "lamp", 1, 1), "generated-4 lamp 1 by 1 is not the lamp opened to generated-4");
        for (const char* name : {"generated-4 lamp 01 by 1", "generated-4 lamp 4 by 1", "generated-4 lamp 1 by", "generated-4 tree 1 by 1", "generated-4 lamp 1 x 1"})
            CHECK(!find_object_record(name, nullptr), "'%s' is taken for a name of the generator", name);
        if (lamp) {
            Records same, other;
            ObjectRecord changed = *lamp;
            changed.note += " and more";
            CHECK(read_records(write_record(*lamp), same, error), "the generator's own lamp of generated-4 is refused: %s", error.c_str());
            CHECK(!read_records(write_record(changed), other, error) && has(error, "is a name of the generator"), "another lamp under the generator's name is taken: %s", error.c_str());
        }
    }
    // the rows of the golden table are made (they are checked by golden_tiles)
    CHECK(craft_golden_rows().size() >= 30, "the golden rows of things and crafts: %zu", craft_golden_rows().size());
}

// ================================================================= golden ==

std::vector<std::pair<std::string, uint64_t>> craft_golden_rows() {
    std::vector<std::pair<std::string, uint64_t>> out;
    // the inks of each built-in thing: by day at 32 and at 16 pixels, at dusk in a frame of its loop at 24
    for (const ObjectRecord& r : craft_builtin_records().objects) {
        uint64_t h = add(add(kStart, draw_thing(r, day(), 6, 1, 0, 32)), draw_thing(r, day(), 6, 1, 0, 16));
        h = add(h, draw_thing(r, dusk(), 6, 2, 2, 24));
        out.push_back({"craft/thing/" + r.name, h});
    }
    // the catalogue of each built-in craft and of three generated ones: its text, and its things drawn
    std::vector<std::pair<CraftRecord, uint64_t>> crafts;
    for (const CraftRecord& c : builtin_crafts()) crafts.push_back({c, 1});
    for (const uint64_t seed : {2, 5, 9}) crafts.push_back({generated_craft(seed), seed});
    for (const auto& [c, seed] : crafts) {
        out.push_back({"craft/catalogue/" + c.name + "/text", sgtest::fnv64(catalogue_text(c, seed), kStart)});
        uint64_t h = kStart;
        for (const ObjectRecord& r : catalogue(c, seed)) h = add(add(h, draw_thing(r, day(), 6, 1, 0, 32)), draw_thing(r, dusk(), 6, 1, 3, 16));
        out.push_back({"craft/catalogue/" + c.name + "/drawn", h});
    }
    // the reference of the kit, group by group: each record by day at 32 pixels and at dusk at 16 in a frame of its loop
    std::map<std::string, uint64_t> groups;
    for (const CraftReference& c : craft_reference()) {
        uint64_t& h = groups.emplace(c.group, kStart).first->second;
        h = add(add(h, draw_thing(c.record, day(), 6, 1, 0, 32)), draw_thing(c.record, dusk(), 6, 1, 5, 16));
    }
    for (const auto& [group, h] : groups) out.push_back({"craft/parts/" + group, h});
    // the thirteen hand-made kinds in three crafts: the things that stand in for them, drawn
    for (const CraftRecord& c : {*find_craft_record("copper and domes", nullptr), *find_craft_record("brass engines", nullptr), generated_craft(9)}) {
        uint64_t h = kStart;
        for (const char* kind : made_kinds())
            if (const ObjectRecord* r = kind_thing(c, 1, kind)) h = add(sgtest::fnv64(write_record(*r), h), draw_thing(*r, day(), 6, 1, 0, 32));
        out.push_back({"craft/kinds/" + c.name, h});
    }
    // a town baked with a craft, the village, and the yards of the works and the station
    for (const auto& [scene, craft] : {std::pair<const char*, const char*>{"town", "turned clay"}, {"village", "wicker and poles"}, {"works", "copper and domes"}, {"station", "brass engines"}}) {
        MapSpec spec;
        std::string error;
        if (!sample_map(scene, 1, spec) || !use_craft(spec, scene, craft, nullptr, error)) continue;
        out.push_back({std::string("craft/text/") + scene + "/" + craft, sgtest::fnv64(write_map(spec), kStart)});
        out.push_back({std::string("craft/baked/") + scene + "/" + craft, baked_hash(bake(spec))});
    }
    return out;
}
