// Tile generator checks for plants from a seed (see flora.hpp, generate_plant):
//  * flora_generated: for the seeds 1 to 200: the species of a seed is the same record every time, called
//    generated-N, with a note in words; what is technically broken does not occur (every individual is a picture
//    that is not empty, one piece on its foot, inside the largest size, with no limb lost: by the generator's own
//    account under another set of individuals than it looked at, and counted here on the pictures); a record
//    printed and read back is the same record and draws the same; hardly any species is drawn again; a species
//    has the size the generator says, measured on the plant and not on its picture. And the space
//    is wide, which is what the generator is for: every course, every way of branching, every way an arm leaves,
//    both parts at every place, every profile of tiers, nothing borne and three parts borne, closed rings and rings
//    open to every side, bare skeletons of every kind, lone pairs, fruit in twos, strict order and tangles, and
//    the ends of the ranges all occur; no combination takes more than a fifth
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/flora_internal.hpp"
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

bool ink(const Image& img, int x, int y) { return x >= 0 && y >= 0 && x < img.width && y < img.height && (img.get(x, y) >> 24) == 255; }

// The pieces the ink of a picture falls into (neighbours by edge or corner), the box of its ink, and the open
// pixels of that box that its ink encloses (the eye of a ring): counted here, not by what drew it.
struct Seen {
    int pieces = 0, wide = 0, tall = 0, enclosed = 0;
};
Seen look(const Image& img) {
    Seen s;
    std::vector<uint8_t> done(static_cast<std::size_t>(img.width) * img.height, 0);
    int x0 = img.width, x1 = -1, y0 = img.height, y1 = -1;
    const auto flood = [&](int from, bool of_ink, int reach) {
        std::vector<int> open = {from};
        done[static_cast<std::size_t>(from)] = 1;
        long n = 0;
        bool border = false;
        while (!open.empty()) {
            const int at = open.back();
            open.pop_back();
            ++n;
            const int x = at % img.width, y = at / img.width;
            border = border || x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if (reach == 4 && dx != 0 && dy != 0) continue;
                    const int i = x + dx, j = y + dy;
                    if (i < 0 || j < 0 || i >= img.width || j >= img.height || done[static_cast<std::size_t>(j) * img.width + i] || ink(img, i, j) != of_ink) continue;
                    done[static_cast<std::size_t>(j) * img.width + i] = 1;
                    open.push_back(j * img.width + i);
                }
        }
        return border ? -n : n;
    };
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            if (!ink(img, x, y)) continue;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            if (!done[static_cast<std::size_t>(y) * img.width + x]) flood(y * img.width + x, true, 8), ++s.pieces;
        }
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (!ink(img, x, y) && !done[static_cast<std::size_t>(y) * img.width + x]) {
                const long n = flood(y * img.width + x, false, 4);
                if (n > 0) s.enclosed += static_cast<int>(n);  // (it does not reach the border of the picture)
            }
    s.wide = x1 - x0 + 1, s.tall = y1 - y0 + 1;
    return s;
}

}  // namespace

TEST_SUITE(flora_generated) {
    const uint64_t kSeeds = 200;
    const Tint tint{0, 1, 0};
    std::set<int> courses, arms, attitudes, places, profiles, opens, lines;
    std::map<std::string, int> combinations;
    std::set<std::string> notes;
    int redrawn = 0, closed = 0, bare = 0, bare_armed = 0, bare_wild = 0, strict = 0, tangles = 0, pairs = 0, fruit_in_twos = 0, shrubs = 0, several = 0, rings_seen = 0, descending = 0, stars = 0,
        squares = 0, bloom = 0, resized = 0;
    double height_lo = 9, height_hi = 0, girth_lo = 9, girth_hi = 0, droop_hi = 0, size_lo = 9, size_hi = 0;
    int stems_hi = 0, arms_hi = 0, fork_hi = 0, turns_hi = 0, parts_hi = 0;
    for (uint64_t n = 1; n <= kSeeds; ++n) {
        const GeneratedPlant& g = generated_plant_info(n);
        const PlantRecord& p = g.record;
        const std::string name = "generated-" + std::to_string(n);
        const char* const w = name.c_str();
        CHECK(p.name == name && &p == &generated_plant(n) && find_plant_record(name) == &p, "%s is called %s", w, p.name.c_str());
        CHECK(!p.note.empty() && p.note == plant_note(p), "%s has no note of what it is", w);
        notes.insert(p.note);
        redrawn += g.draws > 1;
        resized += g.fitted != 1.0;
        CHECK(g.draws >= 1 && (g.draws == 1) == g.why.empty(), "%s: drawn %d times, because '%s'", w, g.draws, g.why.c_str());
        // the same seed, the same record (one seed in ten: making a species means drawing all its individuals)
        if (n % 10 == 1) CHECK(generate_plant(n).record == p, "%s is another plant the second time", w);

        // ---- what is technically broken does not occur
        CHECK(plant_fault(p).empty(), "%s: %s", w, plant_fault(p).c_str());
        // (the generator looked at the individuals of the seed 0; these are those of another set)
        const std::string fault = plant_drawn_fault(p, 1);
        CHECK(fault.empty(), "%s: %s", w, fault.c_str());
        const int i = static_cast<int>(n % kIndividuals);
        const PlantPicture small = draw_plant(p, tint, 5, i, View::top, 16, kOnBare), large = draw_plant(p, tint, 5, i, View::top, 32, kOnBare);
        const Seen s16 = look(small.image), s32 = look(large.image);
        CHECK(s16.pieces == 1 && s32.pieces == 1, "%s individual %d: %d pieces on tiles of 16, %d on tiles of 32", w, i, s16.pieces, s32.pieces);
        CHECK(small.foot_inked && large.foot_inked && small.thinnest >= 1 && small.limbs_drawn == small.limbs, "%s individual %d: it does not stand, or a limb is lost (%d of %d, the thinnest %d)", w, i,
              small.limbs_drawn, small.limbs, small.thinnest);
        // (a little over the largest size is no fault: the record is measured on the individuals of one set)
        CHECK(s32.wide <= (kPlantWide + 0.5) * 32 && s32.tall <= (kPlantTall + 0.5) * 32, "%s individual %d is %d x %d pixels on tiles of 32", w, i, s32.wide, s32.tall);
        size_lo = std::min(size_lo, std::max(s32.wide, s32.tall) / 32.0), size_hi = std::max(size_hi, std::max(s32.wide, s32.tall) / 32.0);

        // ---- its size is the one the generator says: the larger of the width and the height of its largest
        // individual, of the plant itself (its skeleton and the bodies of what it bears: the margin that a picture
        // keeps for the leaves is no part of it); a tree half a tile to nearly four tiles, a shrub a third of a
        // tile to two (a twentieth of a tile more or less is the hundredths that a record is written in)
        {
            const detail::PlantReach reach = detail::plant_reach(p);
            const double size = std::max(reach.wide, reach.tall) - detail::kReachMargin;
            const bool shrub = p.habit == PlantHabit::shrub;
            CHECK(size >= (shrub ? 0.3 : 0.5) - 0.05 && size <= (shrub ? 2.0 : 3.7) + 0.05, "%s, a %s, measures %.2f tiles", w, shrub ? "shrub" : "tree", size);
        }

        // ---- a record printed and read back is the same record, and draws the same
        {
            PlantRecord mine = p;
            mine.name = "mine";
            Records back;
            std::string why;
            const bool read = read_records(write_record(mine), back, why) && back.plants.size() == 1;
            CHECK(read && back.plants[0] == mine, "%s does not read back: %s\n%s", w, why.c_str(), write_record(p).c_str());
            if (read && n % 4 == 0) {
                PlantRecord again = back.plants[0];
                again.name = p.name;
                CHECK(differing_pixels(draw_plant(again, tint, 5, i, View::top, 32, kOnBare).image, large.image) == 0, "%s read back draws differently", w);
            }
            // (and under its own name it is the generator's plant, which adds nothing)
            if (n % 20 == 0) {
                Records copy;
                CHECK(read_records(write_record(p), copy, why) && copy.plants.empty(), "a copy of %s under its name: %s", w, why.c_str());
            }
        }

        // ---- what the space holds
        courses.insert(static_cast<int>(p.course));
        arms.insert(static_cast<int>(p.arms));
        const bool wheel = p.arms == Arms::top || p.arms == Arms::whorls || p.arms == Arms::alternate;
        if (wheel) attitudes.insert(static_cast<int>(p.attitude));
        descending += wheel && p.attitude == Attitude::rise && p.attitude_by < 0;
        lines.insert(static_cast<int>(p.bears.size()));
        bare += p.bears.empty();
        bare_armed += p.bears.empty() && p.arms != Arms::none && p.arms != Arms::wild;
        bare_wild += p.bears.empty() && p.arms == Arms::wild;
        strict += p.order == 1.0;
        tangles += p.order < 0.34;
        shrubs += p.habit == PlantHabit::shrub;
        several += p.stems_hi > 1;
        fruit_in_twos += p.fruit == 2;
        std::string parts;
        for (const PlantPart& part : p.bears) {
            places.insert(static_cast<int>(part.kind) * 4 + static_cast<int>(part.where));
            parts += std::string(part.kind == PlantPartKind::mass ? " mass " : " tiers ") + where_name(part.where);
            bloom += part.role >= PlantRole::white;
            if (part.kind == PlantPartKind::tiers) {
                profiles.insert(static_cast<int>(part.profile));
                continue;
            }
            stars += part.shape < 1.0;
            squares += part.shape >= 4.0;
            if (part.hollow > 0 && part.gap == 0) ++closed;
            if (part.hollow > 0 && part.gap > 0) opens.insert(static_cast<int>(part.open));
        }
        ++combinations[std::string(course_name(p.course)) + " / " + arms_name(p.arms) + " /" + parts];
        // a lone pair: an individual that bears two masses and no more; a ring that shows its eye
        pairs += large.masses == 2 && large.masses_drawn == 2;
        bool ring = false;
        for (const PlantPart& part : p.bears) ring = ring || (part.kind == PlantPartKind::mass && part.hollow > 0 && part.gap == 0);
        rings_seen += ring && s32.enclosed >= 4;
        height_lo = std::min(height_lo, p.height_lo), height_hi = std::max(height_hi, p.height_hi);
        girth_lo = std::min(girth_lo, p.girth), girth_hi = std::max(girth_hi, p.girth);
        stems_hi = std::max(stems_hi, p.stems_hi), parts_hi = std::max(parts_hi, large.masses + large.tiers);
        if (p.arms == Arms::top || p.arms == Arms::alternate) arms_hi = std::max(arms_hi, p.arms_hi);
        if (p.arms == Arms::fork) fork_hi = std::max(fork_hi, p.arms_hi);
        if (p.course == StemCourse::spiral) turns_hi = std::max(turns_hi, p.course_n);
        if (wheel && p.attitude == Attitude::droop) droop_hi = std::max(droop_hi, p.attitude_by);
    }

    // ---- hardly any species is drawn again (only what is broken is), and the notes tell them apart
    CHECK(redrawn <= 4, "%d of %d species were drawn again", redrawn, static_cast<int>(kSeeds));
    CHECK(notes.size() >= 190, "%zu notes for %d species", notes.size(), static_cast<int>(kSeeds));

    // ---- the space is wide: everything the model can draw occurs
    CHECK(courses.size() == kStemCourses, "%zu of %d courses occur", courses.size(), kStemCourses);
    CHECK(arms.size() == kArmWays, "%zu of %d ways of branching occur", arms.size(), kArmWays);
    CHECK(attitudes.size() == 4 && descending >= 1, "%zu of 4 ways an arm leaves the stem occur, and %d species have arms that run down", attitudes.size(), descending);
    CHECK(places.size() == static_cast<std::size_t>(kPlantPartKinds) * 4, "parts occur at %zu of %d places (masses and tiers: at top, at tips, along arms, around stem)", places.size(), kPlantPartKinds * 4);
    CHECK(profiles.size() == kTierProfiles, "%zu of %d profiles of tiers occur", profiles.size(), kTierProfiles);
    CHECK(lines.size() == 4, "species bear %zu of the four counts of parts, none to three", lines.size());
    // closed rings, and rings open to every side
    CHECK(closed >= 8 && rings_seen >= 2 && opens.size() == kMassOpens, "%d closed rings (%d show their eye on tiles of 32), rings open to %zu of %d sides", closed, rings_seen, opens.size(), kMassOpens);
    // bare skeletons: of all kinds, not the known bare tree alone
    CHECK(bare >= 10 && bare_armed >= 3 && bare_wild >= 1, "%d species bear nothing: %d of them on arms in order, %d on wild limbs", bare, bare_armed, bare_wild);
    // lone pairs, and fruit in twos
    CHECK(pairs >= 3 && fruit_in_twos >= 1, "%d individuals bear two masses alone, %d species bear fruit in twos", pairs, fruit_in_twos);
    // from crystal order to a tangle
    CHECK(strict >= 50 && tangles >= 15 && strict + tangles < static_cast<int>(kSeeds), "%d species in strict order, %d tangles", strict, tangles);
    CHECK(shrubs >= 15 && shrubs <= 80 && several >= 30 && several <= 150, "%d shrubs, %d species of several stems", shrubs, several);
    CHECK(stars >= 1 && squares >= 5 && bloom >= 20, "%d masses are stars, %d squares, %d parts in bloom", stars, squares, bloom);
    // the ends of the ranges: very tall and thin, squat and broad, many stems, many arms, deep forks, tight spirals,
    // long droops, an individual with many parts; small plants and large ones
    CHECK(height_lo <= 0.1 && height_hi >= 1.8, "stems from %.2f to %.2f tiles tall", height_lo, height_hi);
    CHECK(girth_lo <= 0.03 && girth_hi >= 1.0, "stems from %.2f to %.2f tiles thick", girth_lo, girth_hi);
    CHECK(stems_hi >= 8 && arms_hi >= 14 && fork_hi >= 5 && turns_hi >= 8, "at most %d stems, %d arms, forks of %d levels, spirals of %d turns", stems_hi, arms_hi, fork_hi, turns_hi);
    CHECK(droop_hi >= 1.2 && parts_hi >= 40, "the longest droop is %.2f of the arm's length, the most parts on an individual %d", droop_hi, parts_hi);
    CHECK(size_lo <= 0.5 && size_hi >= 2.5, "individuals from %.2f to %.2f tiles", size_lo, size_hi);
    // (most species are set to their size by a factor: their proportions are drawn first)
    CHECK(resized >= 100, "%d species were set to their size", resized);
    // no combination of a course, a way of branching and parts takes more than a fifth; most are met once
    int most = 0;
    std::string commonest;
    for (const auto& [what, count] : combinations)
        if (count > most) most = count, commonest = what;
    CHECK(most * 5 <= static_cast<int>(kSeeds) && combinations.size() >= 150, "%zu combinations; the commonest, %s, %d times", combinations.size(), commonest.c_str(), most);
    if (sgtest::print_mode())
        std::printf("flora_generated: %d of %d drawn again; %zu combinations, the commonest %d times (%s); %d closed rings, %d bare, %d pairs, %d in strict order, %d tangles; sizes %.2f to %.2f tiles\n", redrawn,
                    static_cast<int>(kSeeds), combinations.size(), most, commonest.c_str(), closed, bare, pairs, strict, tangles, size_lo, size_hi);
}
