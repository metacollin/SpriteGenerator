// Tile generator checks for plants as records (see flora.hpp):
//  * flora_records: the built-in species read from their text, the four known kinds first; every one reads back
//    from the text that is written of it, the same record, and draws the same; the note before them explains every
//    line; `like` starts a copy; what is at the ends of what a record can say reads (closed rings, lone pairs, bare
//    skeletons, a tangle, arms that run down, nine stems, three parts; no stem, a plant that floats, a part off its
//    place, the ends of the counts and runs) and draws; each kind of refusal says its line and its reason, and
//    nothing is refused for how it looks; every value of every line occurs among the built-in species; generated-N
//    is the generator's name; a biome grows plants, carries those of one's own, and reads back
//  * flora_whole: every built-in species and individual, on tiles of 16, 24 and 32 pixels, in both views and all its
//    dresses: one piece that includes its foot; its foot on the lowest rows of what is drawn of it; inside its
//    picture with a clear pixel around; the same twice, another for another seed; of one size in tiles on every
//    tile size, within a quarter of a tile; its shadow no further than its height allows, and none from the side; no
//    limb thinner than a pixel, none lost; flat tones, a few to each of its inks; and what it bears shows on the
//    smallest tiles as on the largest
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "spritegen/rng.hpp"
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
    CHECK(read_records(text, r, why, known), "these records do not read: %s\n%s", why.c_str(), text.c_str());
    return r;
}

// The text of a record under another name.
std::string renamed(const PlantRecord& p, const std::string& name) {
    PlantRecord copy = p;
    copy.name = name;
    return write_record(copy);
}

int alpha(const Image& img, int x, int y) { return static_cast<int>(img.get(x, y) >> 24); }
// (What is drawn of a plant is opaque. Its shadow is not, nor are the in-between pixels that smooth its outline.)
bool ink(const Image& img, int x, int y) { return alpha(img, x, y) == 255; }

// What a picture shows, counted here and not by what drew it.
struct Seen {
    int pieces = 0;                               // pieces its ink falls into, neighbours by edge or corner
    int x0 = 0, x1 = -1, y0 = 0, y1 = -1;         // the box of its ink
    bool border_clear = true;                     // nothing at all in the first and last rows and columns
    // The tones it is drawn in: the colours of three pixels and more. (Where two inks meet, the smoothing of the
    // detail layer puts single pixels of colours in between; they are no tones.)
    int tones = 0;
    bool foot_in_piece = false;                   // its largest piece has ink on the rows of its foot, within the room of its foot
};
Seen look(const PlantPicture& p) {
    const Image& img = p.image;
    Seen s;
    s.x0 = img.width, s.y0 = img.height;
    std::vector<int> label(static_cast<std::size_t>(img.width) * img.height, 0);
    std::vector<int> size(1, 0);
    std::map<uint32_t, int> colours;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            const int a = alpha(img, x, y);
            if (a != 0 && (x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1)) s.border_clear = false;
            if (a != 255) continue;
            ++colours[img.get(x, y)];
            s.x0 = std::min(s.x0, x), s.x1 = std::max(s.x1, x), s.y0 = std::min(s.y0, y), s.y1 = std::max(s.y1, y);
            if (label[static_cast<std::size_t>(y) * img.width + x]) continue;
            // a new piece: all that hangs together with this pixel
            const int id = static_cast<int>(size.size());
            size.push_back(0);
            std::vector<int> open = {y * img.width + x};
            label[static_cast<std::size_t>(open[0])] = id;
            while (!open.empty()) {
                const int at = open.back();
                open.pop_back();
                ++size[static_cast<std::size_t>(id)];
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int i = at % img.width + dx, j = at / img.width + dy;
                        if (i < 0 || j < 0 || i >= img.width || j >= img.height || !ink(img, i, j) || label[static_cast<std::size_t>(j) * img.width + i]) continue;
                        label[static_cast<std::size_t>(j) * img.width + i] = id;
                        open.push_back(j * img.width + i);
                    }
            }
        }
    s.pieces = static_cast<int>(size.size()) - 1;
    for (const auto& [colour, count] : colours) s.tones += count >= 3;
    const int largest = static_cast<int>(std::max_element(size.begin(), size.end()) - size.begin());
    const int room = std::max(2, p.radius);
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -room; dx <= room; ++dx) {
            const int i = p.foot_x + dx, j = p.foot_y + dy;
            if (i >= 0 && j >= 0 && i < img.width && j < img.height && label[static_cast<std::size_t>(j) * img.width + i] == largest && largest > 0) s.foot_in_piece = true;
        }
    return s;
}

bool listed(const std::string& list, const char* name) { return (" " + list + " ").find(" " + std::string(name) + " ") != std::string::npos; }

}  // namespace

TEST_SUITE(flora_records) {
    const std::vector<PlantRecord>& all = builtin_plants();
    // ---- the built-in species: the four known kinds first, then at least ten that are no known trees
    {
        const std::vector<std::string> known = {"tree", "pine", "bare tree", "bush"};
        CHECK(known_plants() == known, "the known plants are not tree, pine, bare tree and bush");
        CHECK(all.size() >= 14, "%zu built-in species", all.size());
        for (std::size_t k = 0; k < known.size() && k < all.size(); ++k) CHECK(all[k].name == known[k], "built-in species %zu is %s", k, all[k].name.c_str());
        std::set<std::string> names;
        for (const PlantRecord& p : all) {
            CHECK(names.insert(p.name).second, "two built-in species are called %s", p.name.c_str());
            CHECK(!p.note.empty(), "%s has no note", p.name.c_str());
            CHECK(plant_fault(p).empty(), "%s: %s", p.name.c_str(), plant_fault(p).c_str());
            CHECK(find_plant_record(p.name) == &p, "%s is not found by its name", p.name.c_str());
        }
        CHECK(find_plant_record("no such plant") == nullptr, "a plant that is not there is found");
        // between them they use every course, every way of branching, every way an arm leaves, both parts at every
        // place, every profile of tiers; closed rings and open ones; and some bear nothing
        std::set<int> courses, arms, attitudes, places, profiles;
        int closed = 0, open = 0, bare = 0, wild = 0;
        for (const PlantRecord& p : all) {
            courses.insert(static_cast<int>(p.course));
            arms.insert(static_cast<int>(p.arms));
            if (p.arms != Arms::none && p.arms != Arms::fork && p.arms != Arms::wild) attitudes.insert(static_cast<int>(p.attitude));
            bare += p.bears.empty();
            wild += p.order < 0.34;
            for (const PlantPart& part : p.bears) {
                places.insert(static_cast<int>(part.kind) * 4 + static_cast<int>(part.where));
                if (part.kind == PlantPartKind::tiers) profiles.insert(static_cast<int>(part.profile));
                closed += part.hollow > 0 && part.gap == 0;
                open += part.hollow > 0 && part.gap > 0;
            }
        }
        CHECK(courses.size() == kStemCourses && arms.size() == kArmWays && attitudes.size() == 4, "the built-in species use %zu of %d courses, %zu of %d ways of branching, %zu of 4 ways an arm leaves",
              courses.size(), kStemCourses, arms.size(), kArmWays, attitudes.size());
        CHECK(profiles.size() == kTierProfiles, "the built-in species bear tiers in %zu of %d profiles", profiles.size(), kTierProfiles);
        CHECK(closed >= 2 && open >= 1 && bare >= 5 && wild >= 1, "of the built-in species %d bear closed rings, %d open ones, %d bear nothing, %d are tangles", closed, open, bare, wild);
        // ... and every kind of part, every place, every section, run, top, foot and mark, every colour (of a body, a
        // part or a mark), plants without a stem and plants that float
        std::set<int> kinds, wheres, sections, runs, tops, feet, marks, roles;
        int stemless = 0, floating = 0, square_arms = 0;
        for (const PlantRecord& p : all) {
            sections.insert(static_cast<int>(p.section.kind));
            runs.insert(static_cast<int>(p.run));
            tops.insert(static_cast<int>(p.top));
            feet.insert(static_cast<int>(p.foot));
            marks.insert(static_cast<int>(p.mark.kind));
            roles.insert(static_cast<int>(p.bark));
            if (p.mark.kind != MarkKind::none) roles.insert(static_cast<int>(p.mark.role));
            stemless += p.height_hi == 0;
            floating += p.foot == FootKind::floats;
            square_arms += p.arm_section.kind != Section::round;
            for (const PlantPart& part : p.bears) {
                kinds.insert(static_cast<int>(part.kind));
                wheres.insert(static_cast<int>(part.where));
                roles.insert(static_cast<int>(part.role));
                marks.insert(static_cast<int>(part.mark.kind));
                if (part.mark.kind != MarkKind::none) roles.insert(static_cast<int>(part.mark.role));
                floating += part.lift > 0;
            }
        }
        CHECK(kinds.size() == kPlantPartKinds && wheres.size() == kPlantPlaces, "the built-in species bear %zu of %d kinds of part, at %zu of %d places", kinds.size(), kPlantPartKinds, wheres.size(),
              kPlantPlaces);
        CHECK(sections.size() == kSections && runs.size() == kStemRuns && tops.size() == kStemTops && feet.size() == kFootKinds && marks.size() == kMarkKinds,
              "the built-in species use %zu of %d sections, %zu of %d runs, %zu of %d tops, %zu of %d feet, %zu of %d marks", sections.size(), kSections, runs.size(), kStemRuns, tops.size(), kStemTops,
              feet.size(), kFootKinds, marks.size(), kMarkKinds);
        CHECK(roles.size() == kPlantRoles, "the built-in species use %zu of %d colours", roles.size(), kPlantRoles);
        CHECK(stemless >= 2 && floating >= 2 && square_arms >= 1, "%d built-in species have no stem, %d float (or bear what floats), %d have arms of another section", stemless, floating, square_arms);
    }

    // ---- the note before them explains every line of a record
    {
        const std::string text = flora_text();
        for (const char* key : {"note", "like", "habit", "height", "stems", "stem", "section", "top", "foot", "course", "arms", "order", "bears", "fruit", "bark", "marks", "on", "thick", "plenty", "drifts"})
            CHECK(text.find(std::string("#   ") + key + " ") != std::string::npos, "the note before the built-in species does not explain `%s`", key);
        for (const char* word : {"beads", "spindles", "drums", "waist", "club", "square", "flat", "twist", "ribbed", "hollow", "inside", "pads", "fork", "point", "round", "open", "flared", "fins", "stilts",
                                 "bulb", "mound", "floats", "cap", "shelf", "plate", "pod", "tube", "bell", "spike", "orb", "dome", "disc", "cone", "funnel", "umbrella", "egg", "drop", "trumpet", "burst",
                                 "fan", "faces", "rays", "hangs", "float", "at foot", "under", "streaks", "rings", "scales", "spots", "ribs", "bands", "thorns", "veins", "glow", "crystal", "flesh", "moss",
                                 "height 0"})
            CHECK(text.find(word) != std::string::npos, "the note before the built-in species does not say `%s`", word);
        for (const char* word : {"lean", "bow", "wavy", "zigzag", "spiral", "arch", "whorls", "alternate", "fork", "wild", "rise", "level", "droop", "crest", "square", "hollow", "open", "shape", "flat below",
                                 "flat above", "shrink", "profile", "spaced", "plates", "at top", "at tips", "along arms", "around stem", "swell", "joints", "taper", "spread"})
            CHECK(text.find(word) != std::string::npos, "the note before the built-in species does not say `%s`", word);
    }

    // ---- every species reads back from the text written of it: the same record, which draws the same. (A copy under
    // its own name is that record, and adds nothing; under another name it is a plant of one's own.)
    for (const PlantRecord& p : all) {
        const Records same = read_ok(write_record(p));
        CHECK(same.plants.empty(), "a copy of %s under its name is another plant", p.name.c_str());
        const Records mine = read_ok(renamed(p, "my " + p.name));
        if (mine.plants.size() != 1) {
            CHECK(false, "%s under another name: %zu plants", p.name.c_str(), mine.plants.size());
            continue;
        }
        PlantRecord back = mine.plants[0];
        back.name = p.name;
        CHECK(back == p, "%s does not read back as it is:\n%s", p.name.c_str(), write_record(back).c_str());
        CHECK(renamed(mine.plants[0], p.name) == write_record(p), "%s is written differently the second time", p.name.c_str());
        const Tint tint{0, 1, 0};
        CHECK(differing_pixels(draw_plant(back, tint, 3, 5, View::top, 32, kOnBare).image, draw_plant(p, tint, 3, 5, View::top, 32, kOnBare).image) == 0, "%s read back draws differently", p.name.c_str());
    }

    // ---- `like`: a copy, which the lines after it change
    {
        const Records r = read_ok("define plant tall parasol\nlike parasol\nheight 1.8 2\nend\n"
                                  "define plant taller\nlike tall parasol\nnote one more\nbears mass at top wide 0.5 tall 0.5 of pink\nend\n");
        const PlantRecord* parasol = find_plant_record("parasol");
        CHECK(r.plants.size() == 2 && parasol, "%zu plants like the parasol", r.plants.size());
        if (r.plants.size() == 2 && parasol) {
            PlantRecord want = *parasol;
            want.name = "tall parasol", want.height_lo = 1.8, want.height_hi = 2;
            CHECK(r.plants[0] == want, "like parasol with another height is not the parasol with another height");
            // (a `bears` line of its own: the parts of the copy go, and its own are counted from one)
            CHECK(r.plants[1].bears.size() == 1 && r.plants[1].bears[0].role == PlantRole::pink && r.plants[1].height_hi == 2 && r.plants[1].note == "one more",
                  "like a plant of one's own with another part: %zu parts", r.plants[1].bears.size());
        }
    }

    // ---- the ends of what a record can say: all of these are plants
    {
        const char* const kEnds[] = {
            "define plant ring\nbears mass at top wide 1 tall 1 hollow 0.6 of leaf\nend\n",                                     // a closed ring
            "define plant crack\nbears mass at top wide 1 tall 1 hollow 0.9 open above 0.9 of leaf\nend\n",                    // open nearly all around
            "define plant pair\narms fork 1 long 0.5 angle 90\nbears mass at tips wide 0.4 tall 0.4 of leaf\nfruit 2 on 8 of red\nend\n",  // a lone pair, fruit in twos
            "define plant nothing\nheight 0.05\nstem girth 0.02\nbears nothing\nend\n",                                        // the least plant there is
            "define plant stick\nheight 3.2\nstem girth 0.02 taper 0.95\nend\n",                                               // very tall and thin
            "define plant drum\nheight 0.3\nstem girth 1.5 taper 0\nend\n",                                                    // squat and broad
            "define plant nine\nstems 9 spread 2\nheight 0.6\ncourse arch 1.2\nend\n",                                         // nine arches from one foot
            "define plant down\narms top 16 long 1 rise -80\norder 0\nend\n",                                                  // sixteen arms that run down, a tangle
            "define plant deep\nheight 0.4\narms fork 6 long 0.15 angle 0 shrink 1.3\nend\n",                                    // a fork that does not open, growing
            "define plant coil\ncourse spiral 0.6 turns 10\nend\n",
            ("define plant three\narms whorls 2 of 3 long 0.4 droop 3 crest 1\nbears tiers at tips 1 wide 0.3 profile lens plates of white\nbears tiers along arms 2 wide 0.2 tall 0.1 of needle\n"
             "bears mass around stem 12 from 0 wide 0.2 tall 0.2 shape 0.6 flat below -0.8 flat above -0.8 shrink 1.1 of red\nend\n"),
            "define plant twigs\narms wild long 0.8 wide 0.5\nbears tiers at tips 2 wide 0.2 of leaf\nbears mass along arms 2 wide 0.1 tall 0.1 of yellow\nend\n",
            // ... and of part b: no stem at all, all of it floating, a part off its place, the ends of the counts and runs
            "define plant ground\nheight 0\nbears spike at top 24 wide 0.06 long 0.5 burst faces 3 of crystal\nbears cap at foot 24 wide 0.1 of flesh\nend\n",
            "define plant cloud\nheight 0.3\nstem girth 0.4 taper 0\nsection round\ntop round\nfoot floats 2\nbears pod under 3 wide 0.1 of glow\nend\n",
            "define plant moon\nheight 0.8\nstem girth 0.05\nbears orb at top wide 0.6 rays 64 float 1.2 of glow\nbears mass at foot 3 wide 0.3 tall 0.2 float 0.4 of moss\nend\n",
            "define plant chain\nheight 2\nstem girth 0.3 beads 24 spindles\nsection ribbed 16 deep 0.7\ntop open\nfoot fins 12 tall 2\nmarks thorns 64 in red\nend\n",
            "define plant fan\nheight 1.2\nstem girth 0.4 taper 0\nsection pads 5 fork thick 1\nbears tube at tips 3 wide 0.05 tall 0.2 trumpet marks veins in glow of pink\nend\n",
            "define plant tower\nheight 1.4\nstem girth 1.2 taper 0 drums 16 by 0.9\nsection hollow 0.9 inside glow\nfoot stilts 16 from 0.9 of crystal\nend\n",
            "define plant twist\nheight 2.4\nstem girth 0.3 waist 0.1\nsection flat thin 0.05 twist 4\ntop round\nfoot bulb 6\narms alternate 16 long 0.3 level section ribbed 3\nend\n",
        };
        for (const char* text : kEnds) {
            Records r;
            std::string why;
            CHECK(read_records(text, r, why) && r.plants.size() == 1, "refused: %s\n%s", why.c_str(), text);
            if (r.plants.size() != 1) continue;
            // ... that draw: one piece on its foot, on every size of tile and in both views
            CHECK(plant_drawn_fault(r.plants[0], 1).empty(), "%s: %s", r.plants[0].name.c_str(), plant_drawn_fault(r.plants[0], 1).c_str());
            Records back;
            CHECK(read_records(write_record(r.plants[0]), back, why) && back.plants == r.plants, "%s does not read back: %s", r.plants[0].name.c_str(), why.c_str());
        }
    }

    // ---- what is larger than the largest plant there may be, or bears more parts than a picture holds, is set to the
    // largest as it is read (its counts lowered, then its lengths by one factor, so that its proportions stay)
    {
        const char* const kLarge[] = {
            "define plant x\nheight 3.2\nbears mass at top wide 3 tall 3 of leaf\nend\n",
            "define plant x\nheight 0.5\narms top 9 long 2.5 level\nend\n",
            "define plant x\nstems 9 spread 0.5\narms whorls 8 of 12 long 0.3\nbears mass along arms 8 wide 0.1 tall 0.1 of leaf\nend\n",
        };
        for (int k = 0; k < 3; ++k) {
            Records r;
            std::string why;
            CHECK(read_records(kLarge[k], r, why) && r.plants.size() == 1, "refused: %s\n%s", why.c_str(), kLarge[k]);
            if (r.plants.size() != 1) continue;
            const PlantRecord& p = r.plants[0];
            CHECK(plant_fault(p).empty() && plant_drawn_fault(p, 1).empty(), "%s is not set to the largest: %s %s", kLarge[k], plant_fault(p).c_str(), plant_drawn_fault(p, 1).c_str());
            if (k == 0) CHECK(p.height_hi < 3.2 && std::abs(p.height_hi / p.bears[0].wide - 3.2 / 3) < 0.06 && p.bears[0].wide == p.bears[0].tall, "set to the largest: height %g, a mass %g wide", p.height_hi, p.bears[0].wide);
            if (k == 1) CHECK(p.arm_long < 2.5 && std::abs(p.height_hi / p.arm_long - 0.5 / 2.5) < 0.03, "set to the largest: height %g, arms %g long", p.height_hi, p.arm_long);
            if (k == 2) CHECK(p.stems_hi < 9 || p.whorls_hi < 8 || p.arms_hi < 12 || p.bears[0].count_hi < 8, "the counts of a plant with too many parts are not lowered");
            Records back;
            CHECK(read_records(write_record(p), back, why) && back.plants.size() == 1 && back.plants[0] == p, "%s set to the largest does not read back: %s", kLarge[k], why.c_str());
        }
    }

    // ---- any mix of the lines of two records reads and draws: the lines of two built-in species crossed, each line
    // (a setting, or a part) from the one or the other, as a helper that makes kin species crosses them
    {
        const std::vector<PlantRecord>& all = builtin_plants();
        const auto lines_of = [](const std::string& text, std::map<std::string, std::string>& one, std::vector<std::string>& keys, std::vector<std::string>& parts) {
            std::size_t at = 0;
            while (at < text.size()) {
                const std::size_t end = text.find('\n', at);
                const std::string line = text.substr(at, end - at);
                at = end + 1;
                const std::string key = line.substr(0, line.find(' '));
                if (key == "define" || key == "end" || key == "note") continue;
                if (key == "bears") parts.push_back(line);
                else if (one.emplace(key, line).second) keys.push_back(key);
            }
        };
        FeatureRng rc(16, 2);
        int crossed = 0, fitted = 0;
        for (int k = 0; k < 120; ++k) {
            const int a = rc.below(static_cast<int>(all.size()));
            const int b = rc.below(static_cast<int>(all.size()));
            std::map<std::string, std::string> one_a, one_b;
            std::vector<std::string> keys_a, keys_b, parts_a, parts_b;
            lines_of(write_record(all[static_cast<std::size_t>(a)]), one_a, keys_a, parts_a);
            lines_of(write_record(all[static_cast<std::size_t>(b)]), one_b, keys_b, parts_b);
            std::string text = "define plant kin\n";
            std::vector<std::string> keys = keys_a;
            for (const std::string& key : keys_b)
                if (!one_a.count(key)) keys.push_back(key);
            for (const std::string& key : keys) {
                const bool from_a = rc.chance(0.5);
                const auto& from = from_a ? one_a : one_b;
                if (from.count(key)) text += from.at(key) + "\n";
            }
            for (std::size_t q = 0; q < std::max(parts_a.size(), parts_b.size()); ++q) {
                const bool from_a = rc.chance(0.5);
                const auto& from = from_a ? parts_a : parts_b;
                if (q < from.size()) text += from[q] + "\n";
            }
            text += "end\n";
            Records r;
            std::string why;
            const bool read = read_records(text, r, why);
            CHECK(read && r.plants.size() == 1, "%s crossed with %s is refused: %s\n%s", all[static_cast<std::size_t>(a)].name.c_str(), all[static_cast<std::size_t>(b)].name.c_str(), why.c_str(), text.c_str());
            if (!read || r.plants.size() != 1) continue;
            const std::string fault = plant_drawn_fault(r.plants[0], 1);
            CHECK(fault.empty() && plant_broken(r.plants[0]).empty(), "%s crossed with %s: %s %s\n%s", all[static_cast<std::size_t>(a)].name.c_str(), all[static_cast<std::size_t>(b)].name.c_str(), fault.c_str(),
                  plant_broken(r.plants[0]).c_str(), text.c_str());
            ++crossed;
            // (set to the largest as it was read: a line of it is not a line of the text)
            std::map<std::string, std::string> one_r;
            std::vector<std::string> keys_r, parts_r;
            lines_of(write_record(r.plants[0]), one_r, keys_r, parts_r);
            bool same = true;
            for (const auto& [key, line] : one_r) same = same && text.find(line + "\n") != std::string::npos;
            for (const std::string& line : parts_r) same = same && text.find(line + "\n") != std::string::npos;
            fitted += !same;
        }
        CHECK(crossed == 120, "%d of 120 crossed records read and draw", crossed);
        std::printf("flora_records: 120 records crossed line by line from two built-in species read and draw (%d of them set to the largest)\n", fitted);
    }

    // ---- what is refused, on which line, and why: what cannot be read, and what cannot be drawn
    {
        struct Bad {
            const char* text;
            const char* says;  // how the refusal starts
            const char* and_says;
        };
        const std::vector<Bad> bad = {
            {"define plant x\nleaves green\nend\n", "line 2: 'leaves' is not something a plant says (note, like, habit, height", "drifts, end)"},
            {"define plant x\nheight 9\nend\n", "line 2: the height of a stem, in tiles (0: no stem) 9: from 0 to 3.2", ""},
            {"define plant x\nheight tall\nend\n", "line 2: 'tall' is not a number", ""},
            {"define plant x\nheight 1\nheight 2\nend\n", "line 3: this plant says its height twice (lines 2 and 3)", ""},
            {"define plant x\nhabit vine\nend\n", "line 2: habit tree, or habit shrub", ""},
            {"define plant x\ncourse loop 2\nend\n", "line 2: 'loop' is not a course (course straight | lean BY", "arch SPAN)"},
            {"define plant x\narms top 3\nend\n", "line 2: arms say how long they are: long L", ""},
            {"define plant x\narms top 40 long 0.5\nend\n", "line 2: the arms of a wheel 40: from 1 to 16", ""},
            {"define plant x\narms fork 3 long 0.5\nend\n", "line 2: a fork says its angle", ""},
            {"define plant x\narms top 5 long 0.5 rise 95\nend\n", "line 2: how far the arms rise", "from -80 to 89"},
            {"define plant x\narms top 5 long 0.5 droop 1 crest 3\nend\n", "line 2: how high drooping arms rise", "from 0 to 1"},
            {"define plant x\norder 2\nend\n", "line 2: the order of its growth", "from 0 to 1"},
            {"define plant x\nstems 12\nend\n", "line 2: the stems from one foot 12: from 1 to 9", ""},
            {"define plant x\nstem girth 0.1 joints 99\nend\n", "line 2: the joints of a stem 99: from 1 to 24", ""},
            {"define plant x\nbears frond at top wide 1 of leaf\nend\n", "line 2: 'frond' is not a part a plant bears (mass, tiers, cap, shelf, plate, pod, tube, bell, spike, orb", ""},
            {"define plant x\nbears mass on top wide 1 tall 1 of leaf\nend\n", "line 2: a part says where it sits: at top, at tips, at foot N, along arms N, around stem N or under", ""},
            {"define plant x\nbears mass at top tall 1 of leaf\nend\n", "line 2: a mass says how wide and how tall it is", ""},
            {"define plant x\nbears mass at top wide 1 tall 1 open left of leaf\nend\n", "line 2: open left says where a hollow mass is open, and this mass is not hollow", ""},
            {"define plant x\nbears mass at top wide 1 tall 1 of gold\nend\n", "line 2: 'gold' is not a colour for a mass", "leaf, needle, bark, pine bark, pale bark, fruit, white, yellow, pink, violet, red, glow, crystal, flesh, moss"},
            {"define plant x\nbears mass at top wide 1 tall 1\nend\n", "line 2: a mass says its colour last", ""},
            {"define plant x\nbears tiers around stem 3 wide 1 profile pear of needle\nend\n", "line 2: the profile of tiers is cone, column, lens, funnel or hourglass", ""},
            {"define plant x\nbears mass at top wide 0.3 tall 0.3 of leaf\nbears mass at tips wide 0.3 tall 0.3 of leaf\nbears tiers at top wide 0.3 of leaf\nbears tiers at tips wide 0.3 of leaf\n"
             "bears cap at top wide 0.3 of red\nbears pod under wide 0.1 of glow\nbears orb at top wide 0.3 of white\nend\n",
             "line 8: a plant bears six parts at most", ""},
            // the lines of part b: a section, a top, a foot, marks, the runs of a stem, the other kinds of part
            {"define plant x\nsection oval\nend\n", "line 2: 'oval' is not a section (section round | square | flat", ""},
            {"define plant x\nsection ribbed 40\nend\n", "line 2: the ribs of a ribbed body 40: from 3 to 16", ""},
            {"define plant x\nsection pads 6 fork\nend\n", "line 2: a fork of pads has 5 levels at most", ""},
            {"define plant x\nsection hollow 0.5 inside gold\nend\n", "line 2: 'gold' is not a colour for the inside of a hollow body", ""},
            {"define plant x\narms top 3 long 0.4 level section pads 3\nend\n", "line 2: arms are not made of pads", ""},
            {"define plant x\ntop spire\nend\n", "line 2: top point, top round, top flat or top open", ""},
            {"define plant x\nfoot wheels 3\nend\n", "line 2: 'wheels' is not a foot (foot plain | flared", ""},
            {"define plant x\nfoot floats\nend\n", "line 2: how far over the ground the plant floats, in tiles wants a number", ""},
            {"define plant x\nfoot stilts 40\nend\n", "line 2: the stilts of a foot 40: from 2 to 16", ""},
            {"define plant x\nmarks stars in red\nend\n", "line 2: 'stars' is not a mark (marks none | marks KIND", ""},
            {"define plant x\nmarks spots of red\nend\n", "line 2: a mark says its colour: spots in COLOUR", ""},
            {"define plant x\nstem girth 0.2 beads 4 drums 3\nend\n", "line 2: a stem runs one way beyond its taper", ""},
            {"define plant x\nstem girth 0.2 club 9\nend\n", "line 2: how many times as thick a club is at its top 9: from 1.1 to 5", ""},
            {"define plant x\nbears cap at top wide 0.4 hexagon of red\nend\n", "line 2: 'hexagon' is not something a cap can say", "dome | disc | bell | cone | funnel | umbrella"},
            {"define plant x\nbears spike at top 3 wide 0.1 long 0.4 faces 12 of crystal\nend\n", "line 2: the faces of a spike 12: from 3 to 8", ""},
            {"define plant x\nbears pod at foot wide 0.1 of red\nend\n", "line 2: 'wide' is not a number: how many pods there are at the place is a number from 1 to 24", ""},
            {"define plant x\nbears tube at top 40 wide 0.1 of red\nend\n", "line 2: how many tubes there are at the place 40: from 1 to 24", ""},
            {"define plant x\nbears pod at top tall 0.2 of red\nend\n", "line 2: a pod says how wide it is: wide W, in tiles", ""},
            {"define plant x\nbears orb at top wide 0.4 float 3 of white\nend\n", "line 2: how far a part floats from what carries it, in tiles 3: from 0 to 2", ""},
            {"define plant x\nbears bell under wide 0.2 marks rings in of red\nend\n", "line 2: a mark says its colour", ""},
            {"define plant x\non grass moon\nend\n", "line 2: 'moon' is not a ground a plant stands on", ""},
            {"define plant x\nfruit 3 on 2\nend\n", "line 2: fruit says its colour last", ""},
            {"define plant x\nbark rough of bark\nend\n", "line 2: bark streaks of COLOUR, or bark plain of COLOUR", ""},
            // names
            {"define plant generated-5\nheight 1\nend\n", "line 1: 'generated-5' is a name of the generator (generated-N is the plant that seed N makes)", "a plant of your own needs a name of its own"},
            {"define plant tree\nheight 1\nend\n", "line 1: 'tree' is the name of a built-in plant", ""},
            {"define plant X\nheight 1\nend\n", "line 1: 'X' is not a name for a plant", ""},
            {"define plant x\nheight 1\nend\ndefine plant x\nheight 2\nend\n", "line 4: the plant 'x' is defined twice, differently (lines 1 and 4)", ""},
            {"define plant x\nheight 1\nlike parasol\nend\n", "line 3: `like` comes first in a record", ""},
            {"define plant x\nlike nothing\nend\n", "line 2: like nothing: there is no plant called 'nothing'", ""},
            {"define plant x\nheight 1\n", "line 1: the plant 'x' has no end", ""},
            // a biome and its plants
            {"define biome b\nlike temperate\ngrows nothing\nend\n", "line 3: grows nothing: there is no plant called 'nothing'", "generated-N, the plant that seed N makes"},
            {"define biome b\nlike temperate\ngrows parasol 40\nend\n", "line 3: the share of parasol 40: from 0 (none of it) to 16", ""},
            {"define biome b\nlike temperate\ngrows parasol\ngrows parasol 2\nend\n", "line 4: this biome says that it grows parasol twice (lines 3 and 4)", ""},
            {"define biome b\nlike temperate\nplenty parasol 2\nplenty nothing 2\nend\n", "line 4: no kind of thing called 'nothing'", "and the plants: tree, pine, bare tree, bush, parasol"},
        };
        for (const Bad& b : bad) {
            Records r;
            std::string why;
            const bool read = read_records(b.text, r, why);
            CHECK(!read && why.find(b.says) == 0 && why.find(b.and_says) != std::string::npos, "the records\n%sare %s: '%s' (wanted: %s ... %s)", b.text, read ? "read" : "refused", why.c_str(), b.says,
                  b.and_says);
        }
    }

    // ---- generated-N is the plant that seed N makes: known by its name, and taken as a name of one's own (but a copy
    // of that plant under its name is that plant)
    {
        const PlantRecord* g = find_plant_record("generated-17");
        CHECK(g && g->name == "generated-17" && *g == generated_plant(17) && !g->note.empty(), "generated-17 is not the plant of seed 17");
        if (g) {
            const Records copy = read_ok(write_record(*g));
            CHECK(copy.plants.empty(), "a copy of generated-17 under its name is another plant");
        }
    }

    // ---- a biome grows plants. One that says none grows the four known kinds; one that says some grows those, with
    // their shares, and carries the records of those that are of one's own.
    {
        const std::vector<FloraEntry> known = flora_of(Tint{0, 1, 0});
        CHECK(known.size() == 4 && known[0].plant.name == "tree" && known[1].plant.name == "pine" && known[2].plant.name == "bare tree" && known[3].plant.name == "bush" && known[0].share == 1,
              "temperate grows %zu plants", known.size());
        const std::string text = "define plant puff\nlike spire\nbears mass at top wide 0.5 tall 0.5 of white\nend\n"
                                 "define biome odd\nlike temperate\ngrows puff 2\ngrows parasol 0.5\ngrows generated-17\ngrows wreath\ngrows wreath 0\nplenty puff 1.5\nend\n";
        Records r;
        std::string why;
        // (`grows wreath 0` after `grows wreath`: the same thing said twice, which is refused; said once it grows none)
        CHECK(!read_records(text, r, why) && why.find("line 11: this biome says that it grows wreath twice (lines 10 and 11)") == 0, "a biome that says a plant twice: %s", why.c_str());
        const std::string once = "define plant puff\nlike spire\nbears mass at top wide 0.5 tall 0.5 of white\nend\n"
                                 "define biome odd\nlike temperate\ngrows puff 2\ngrows parasol 0.5\ngrows generated-17\ngrows wreath 0\nplenty puff 1.5\nend\n";
        r = read_ok(once);
        CHECK(r.plants.size() == 1 && r.biomes.size() == 1, "%zu plants and %zu biomes", r.plants.size(), r.biomes.size());
        if (r.biomes.size() == 1 && r.plants.size() == 1) {
            const BiomeRecord& b = r.biomes[0];
            const auto grows = [&](std::size_t k, const char* plant, double share) { return k < b.grows.size() && b.grows[k].plant == plant && b.grows[k].share == share; };
            CHECK(b.grows.size() == 3 && grows(0, "puff", 2) && grows(1, "parasol", 0.5) && grows(2, "generated-17", 1), "the biome grows %zu plants", b.grows.size());
            // (it carries the plant of one's own; the built-in one and the generated one are known everywhere)
            CHECK(b.plants.size() == 1 && b.plants[0] == r.plants[0], "the biome carries %zu plants", b.plants.size());
            Tint tint{0, 1, 0};
            tint.biome = register_biome(b);
            const std::vector<FloraEntry> flora = flora_of(tint);
            CHECK(flora.size() == 3 && flora[0].plant == r.plants[0] && flora[0].share == 2 && flora[1].plant.name == "parasol" && flora[1].share == 0.5 && flora[2].plant == generated_plant(17),
                  "the registered biome grows %zu plants", flora.size());
            // the biome alone is complete in itself: written out, its plant is written before it, and it reads back
            Records only;
            only.biomes.push_back(b);
            const Records alone = read_ok(write_records(only));
            CHECK(alone.biomes.size() == 1 && alone.biomes[0] == b && alone.plants.size() == 1 && alone.plants[0] == r.plants[0], "the biome written alone reads back as %zu biomes and %zu plants",
                  alone.biomes.size(), alone.plants.size());
            const Records again = read_ok(write_records(r));
            CHECK(again == r, "the records of the biome and its plant do not read back");
            // a biome like it grows what it grows; a line of its own takes the place of the other's
            const Records child = read_ok("define biome odder\nlike odd\ngrows puff 0\ngrows cane\nend\n", &r);
            CHECK(child.biomes.size() == 1 && child.biomes[0].grows.size() == 3 && child.biomes[0].grows[0].plant == "parasol" && child.biomes[0].grows[2].plant == "cane" &&
                      child.biomes[0].plants.empty(),
                  "a biome like one that grows plants");
        }
    }

    // ---- the sample of plants of one's own reads, with three plants and a biome that grows them
    {
        const Records sample = read_ok(flora_sample_text());
        CHECK(sample.plants.size() == 3 && sample.biomes.size() == 1, "the sample holds %zu plants and %zu biomes", sample.plants.size(), sample.biomes.size());
        if (sample.biomes.size() == 1) {
            const BiomeRecord& b = sample.biomes[0];
            int own = 0, generated = 0, builtin = 0;
            for (const Grows& g : b.grows) {
                uint64_t seed = 0;
                if (sample.plant(g.plant)) ++own;
                else if (generated_seed(g.plant, 0, seed)) ++generated;
                else ++builtin;
            }
            CHECK(own == 3 && generated >= 1 && builtin >= 10 && b.plants.size() == 3, "the biome of the sample grows %d plants of its own, %d from seeds and %d built-in ones", own, generated, builtin);
            for (const PlantRecord& p : sample.plants) CHECK(plant_drawn_fault(p, 1).empty(), "%s of the sample: %s", p.name.c_str(), plant_drawn_fault(p, 1).c_str());
            CHECK(read_ok(write_records(sample)) == sample, "the sample does not read back");
        }
    }
}

TEST_SUITE(flora_whole) {
    const Tint tint{0, 1, 0};
    const uint64_t seed = 1;
    // Species whose parts are counted otherwise on tiles of another size, and why.
    //  * wild limbs are grown on the pixels of a tile: other limbs, with other twigs, on tiles of another size (the
    //    known bare tree has always been so); what sits on the twigs goes with them.
    //  * the sixty-four tufts of the fan tree lie in each other, and those of the tangle where its seed puts them:
    //    how many of them have pixels of their own is a matter of the tile.
    const auto counted_freely = [](const PlantRecord& p) { return p.arms == Arms::wild || p.name == "fan tree" || p.name == "tangle"; };
    long pictures = 0;
    for (const PlantRecord& p : builtin_plants()) {
        const bool snowy = listed(p.on, "snow") && !p.bears.empty();
        int moved = 0;
        for (int i = 0; i < kIndividuals; ++i) {
            for (const View view : {View::top, View::side}) {
                const char* const from = view == View::top ? "top-down" : "from the side";
                double wide[3] = {0, 0, 0}, tall[3] = {0, 0, 0};
                int masses[3] = {0, 0, 0}, tiers[3] = {0, 0, 0};
                int t = 0;
                for (const int tile : {16, 24, 32}) {
                    for (const uint8_t dress : {kOnBare, kOnGrass, kOnSnow}) {
                        if (dress == kOnSnow && (!snowy || view == View::side)) continue;
                        const PlantPicture q = draw_plant(p, tint, seed, i, view, tile, dress);
                        const Seen s = look(q);
                        ++pictures;
                        const std::string who = p.name + " " + std::to_string(i) + " on tiles of " + std::to_string(tile) + " " + from + (dress == kOnBare ? "" : (dress == kOnGrass ? ", in grass" : ", in snow"));
                        const char* const w = who.c_str();
                        if (s.x1 < 0) {
                            CHECK(false, "%s: nothing is drawn", w);
                            continue;
                        }
                        // one piece that includes its foot (blades of grass before its foot stand by themselves; what floats by
                        // design is held to what carries it by its gap, which the picture does not show)
                        if (dress != kOnGrass) CHECK((s.pieces == 1 || q.floats) && q.pieces == 1, "%s: %d pieces (it counts %d)", w, s.pieces, q.pieces);
                        CHECK(q.foot_inked && (s.foot_in_piece || p.foot == FootKind::floats), "%s: it does not stand on its foot", w);
                        // its foot on the lowest rows of what is drawn of it: nothing of it lies more than a pixel below its
                        // foot on bare ground (in grass, the blades before it); on the far foot of an arch that runs away
                        // from the viewer, the near one lies lower by half its span
                        // (a plant that floats has its foot on the ground under it, below what is drawn of it)
                        const bool floats = p.foot == FootKind::floats;
                        if (dress == kOnBare && p.course != StemCourse::arch && !(p.attitude == Attitude::rise && p.attitude_by < 0) && !floats)
                            CHECK(s.y1 - q.foot_y >= 0 && s.y1 - q.foot_y <= std::max(2, tile / 8), "%s: its foot is on row %d, the lowest row of its ink is %d", w, q.foot_y, s.y1);
                        CHECK(q.foot_x >= s.x0 - 1 && q.foot_x <= s.x1 + 1 && q.foot_y >= s.y0 && (q.foot_y <= s.y1 + 1 || floats), "%s: its foot (%d, %d) is outside what is drawn of it", w, q.foot_x, q.foot_y);
                        if (floats) CHECK(q.foot_y > s.y1, "%s: it floats, and its foot (row %d) is not under what is drawn of it (down to row %d)", w, q.foot_y, s.y1);
                        CHECK(q.lowest == s.y1 || dress != kOnBare, "%s: its lowest row is %d, it says %d", w, s.y1, q.lowest);
                        // inside its picture, with a clear pixel around
                        CHECK(s.border_clear, "%s: something is drawn on the border of its picture", w);
                        // no limb thinner than a pixel, and none lost
                        // (a plant without a stem may have no limb at all)
                        CHECK((q.thinnest >= 1 || q.limbs == 0) && q.limbs_drawn == q.limbs && (q.limbs >= 1 || p.height_hi == 0), "%s: %d of %d limbs are drawn, the thinnest %d pixels across", w, q.limbs_drawn,
                              q.limbs, q.thinnest);
                        // what it bears shows, every line of it something of its own, top-down (from the side, where depth does
                        // not show, what stands behind may be hidden)
                        if (view == View::top)
                            for (std::size_t line = 0; line < p.bears.size(); ++line)
                                CHECK(line < q.part_px.size() && q.part_px[line] > 0, "%s: nothing of what it bears on line %zu shows", w, line + 1);
                        // flat tones, a few to each of its inks (leaf in the light, in shade and between, bark, fruit)
                        CHECK(s.tones <= 36, "%s: drawn in %d tones", w, s.tones);
                        // its shadow: no further east than its height allows (a point so high casts 0.4 of its height to
                        // the east; a quarter of a tile more, for a shadow is as broad as what casts it), and none from
                        // the side
                        if (view == View::top) CHECK(q.shadow_reach <= 0.4 * q.height + 0.25, "%s: its shadow reaches %.2f tiles east of it, and it is %.2f tiles high", w, q.shadow_reach, q.height);
                        else CHECK(q.shadow_reach == 0, "%s: a shadow from the side, %.2f tiles", w, q.shadow_reach);
                        if (dress != kOnBare) continue;
                        wide[t] = (s.x1 - s.x0 + 1) / static_cast<double>(tile), tall[t] = (s.y1 - s.y0 + 1) / static_cast<double>(tile);
                        masses[t] = q.masses_drawn, tiers[t] = q.tiers_drawn;
                        // the same twice
                        if (tile == 16 || i == 3) CHECK(differing_pixels(q.image, draw_plant(p, tint, seed, i, view, tile, dress).image) == 0, "%s: another picture the second time", w);
                        // another for another seed
                        if (tile == 32 && view == View::top) moved += differing_pixels(q.image, draw_plant(p, tint, seed + 1, i, view, tile, dress).image) != 0;
                        // from the side depth does not show: as wide, and no taller, than top-down
                        CHECK(wide[t] <= kPlantWide && tall[t] <= kPlantTall, "%s: %.2f x %.2f tiles", w, wide[t], tall[t]);
                    }
                    ++t;
                }
                // the same size in tiles on every size of tile, within a quarter of a tile (with wild limbs, which are
                // other limbs on other tiles, within 0.35)
                const double slack = p.arms == Arms::wild ? 0.35 : 0.25;
                for (int k = 0; k < 2; ++k)
                    CHECK(std::abs(wide[k] - wide[2]) <= slack && std::abs(tall[k] - tall[2]) <= slack, "%s %d %s: %.2f x %.2f tiles on tiles of %d, %.2f x %.2f on tiles of 32", p.name.c_str(), i, from,
                          wide[k], tall[k], k == 0 ? 16 : 24, wide[2], tall[2]);
                // what it bears shows on the smallest tiles as on the largest: as many masses with pixels of their own
                // within one top-down (from the side, where depth does not show and the far ones stand behind the near
                // ones, within two), and every tier
                if (!counted_freely(p)) {
                    const int within = view == View::top ? 1 : 2;
                    for (int k = 0; k < 2; ++k)
                        CHECK(std::abs(masses[k] - masses[2]) <= within && tiers[k] == tiers[2], "%s %d %s: %d masses and %d tiers show on tiles of %d, %d and %d on tiles of 32", p.name.c_str(), i,
                              from, masses[k], tiers[k], k == 0 ? 16 : 24, masses[2], tiers[2]);
                }
            }
        }
        // another seed, another plant: of the eight individuals nearly all
        CHECK(moved >= 6, "%s: only %d of %d individuals are others for another seed", p.name.c_str(), moved, kIndividuals);
    }
    CHECK(pictures >= 40 * 8 * 2 * 3 * 2, "%ld pictures looked at", pictures);
    if (sgtest::print_mode()) std::printf("flora_whole: %ld pictures of %zu species looked at\n", pictures, builtin_plants().size());
}
