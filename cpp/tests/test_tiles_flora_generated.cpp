// Tile generator checks for plants from a seed (see flora.hpp, generate_plant):
//  * flora_generated: for the seeds 1 to 400: the species of a seed is the same record every time, called
//    generated-N, with a note in words; a record printed and read back is the same record and draws the same;
//    hardly any species is drawn again, and only for what is broken (an empty picture, one too large); what is
//    technically broken does not occur, counted on the pictures of another set of individuals than the generator
//    looked at. And the space is covered, which is what the generator is for: every value of every setting occurs
//    (every course, way of branching, way an arm leaves, section of a stem and of its arms, run of its girth, top,
//    foot, mark on a body and on a part, every colour of a body, of a part, of a mark, of fruit), every kind of part
//    at every place and in every form, plants without a stem, plants that float, parts that float or hang, from
//    strict order to a tangle, and the ends of the ranges; no combination of a body (its section), a way of
//    branching and a first part takes more than a twentieth.
//  * the leanings: at pull 0 the records are those without leanings, to the bit (over the seeds 1 to 200), whatever
//    the leanings say; at pull 0.8 the species of one set of leanings are nearer to each other than to those of
//    another set, far from it (measured on their settings: the share of the choices on which two records differ,
//    and how far apart their numbers lie in their ranges); at pull 1 both ends of the ranges still occur, over
//    leanings that lean each way.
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

// The box of the ink of a picture, counted here.
struct InkBox {
    int wide = 0, tall = 0;
};
InkBox box_of(const Image& img) {
    int x0 = img.width, x1 = -1, y0 = img.height, y1 = -1;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x)
            if (ink(img, x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    return x1 < 0 ? InkBox{} : InkBox{x1 - x0 + 1, y1 - y0 + 1};
}

// What a record is, for comparing two: the choices it makes, and its numbers as places in their ranges (0 to 1).
struct Setting {
    std::vector<int> choices;
    std::vector<double> numbers;
};
double place(double v, double lo, double hi) { return std::clamp((v - lo) / (hi - lo), 0.0, 1.0); }
double ratio(double v, double lo, double hi) { return v <= 0 ? 0.0 : std::clamp(std::log(v / lo) / std::log(hi / lo), 0.0, 1.0); }
Setting setting_of(const PlantRecord& p) {
    Setting s;
    const auto role_family = [](PlantRole r) {
        if (r == PlantRole::leaf || r == PlantRole::needle) return 0;
        if (r == PlantRole::bark || r == PlantRole::pine_bark || r == PlantRole::pale_bark) return 1;
        if (r >= PlantRole::fruit && r <= PlantRole::red) return 2;
        return 3 + static_cast<int>(r) - static_cast<int>(PlantRole::glow);
    };
    s.choices = {static_cast<int>(p.habit), p.height_hi == 0, static_cast<int>(p.course), p.stems_hi > 1, static_cast<int>(p.section.kind), static_cast<int>(p.run), static_cast<int>(p.top),
                 static_cast<int>(p.foot), static_cast<int>(p.arms), static_cast<int>(p.attitude), static_cast<int>(p.arm_section.kind), p.order == 1.0, static_cast<int>(p.bears.size()),
                 static_cast<int>(p.mark.kind), role_family(p.bark)};
    for (std::size_t k = 0; k < 2; ++k) {
        const bool has = k < p.bears.size();
        s.choices.push_back(has ? static_cast<int>(p.bears[k].kind) : -1);
        s.choices.push_back(has ? static_cast<int>(p.bears[k].where) : -1);
        s.choices.push_back(has ? role_family(p.bears[k].role) : -1);
        s.choices.push_back(has ? static_cast<int>(p.bears[k].mark.kind) : -1);
        s.choices.push_back(has ? p.bears[k].form : -1);
    }
    const double height = (p.height_lo + p.height_hi) * 0.5;
    s.numbers = {ratio(std::max(0.05, height), 0.05, 3.2), ratio(p.girth / std::max(0.05, height), 0.01, 20), place(p.taper, 0, 0.95), place(p.order, 0, 1), place(p.course_by, 0, 1.5)};
    return s;
}
// How far apart two records are: the share of their choices on which they differ, and the mean distance of their
// numbers in their ranges.
double apart(const Setting& a, const Setting& b) {
    double differ = 0, numbers = 0;
    for (std::size_t k = 0; k < a.choices.size(); ++k) differ += a.choices[k] != b.choices[k];
    for (std::size_t k = 0; k < a.numbers.size(); ++k) numbers += std::abs(a.numbers[k] - b.numbers[k]);
    return differ / static_cast<double>(a.choices.size()) + numbers / static_cast<double>(a.numbers.size());
}

}  // namespace

TEST_SUITE(flora_generated) {
    const uint64_t kSeeds = 400;
    const Tint tint{0, 1, 0};
    std::set<int> habits, courses, arms, attitudes, sections, arm_sections, runs, tops, feet, body_marks, part_marks, body_roles, part_roles, mark_roles, fruit_roles, foot_roles, inside_roles, profiles,
        opens, lines, places, kinds, wheres;
    std::map<int, std::set<int>> forms;
    std::map<std::string, int> combinations, why;
    std::set<std::string> notes;
    int redrawn = 0, closed = 0, bare = 0, strict = 0, tangles = 0, shrubs = 0, several = 0, stemless = 0, floating = 0, lifted = 0, hanging = 0, glowing = 0, faced = 0, rayed = 0, twisted = 0,
        forked_pads = 0, spindles = 0, inside = 0, resized = 0;
    double height_lo = 9, height_hi = 0, girth_lo = 9, girth_hi = 0, taper_lo = 9, taper_hi = 0, lift_hi = 0, size_lo = 99, size_hi = 0;
    int stems_hi = 0, arms_hi = 0, fork_hi = 0, turns_hi = 0, ribs_lo = 99, ribs_hi = 0, beads_lo = 99, beads_hi = 0, drums_hi = 0, pads_hi = 0, fins_hi = 0, stilts_hi = 0, count_hi = 0;
    for (uint64_t n = 1; n <= kSeeds; ++n) {
        const GeneratedPlant& g = generated_plant_info(n);
        const PlantRecord& p = g.record;
        const std::string name = "generated-" + std::to_string(n);
        const char* const w = name.c_str();
        CHECK(p.name == name && &p == &generated_plant(n) && find_plant_record(name) == &p, "%s is called %s", w, p.name.c_str());
        CHECK(!p.note.empty() && p.note == plant_note(p), "%s has no note of what it is", w);
        notes.insert(p.note);
        redrawn += g.draws > 1;
        if (g.draws > 1) ++why[g.why.substr(g.why.find(':') + 1)];
        resized += g.fitted != 1.0;
        CHECK(g.draws >= 1 && (g.draws == 1) == g.why.empty(), "%s: drawn %d times, because '%s'", w, g.draws, g.why.c_str());
        // the same seed, the same record (one seed in twenty: making a species means drawing all its individuals)
        if (n % 20 == 1) CHECK(generate_plant(n).record == p, "%s is another plant the second time", w);

        // ---- what is technically broken does not occur (the generator looked at the individuals of the seed 0; these
        // are those of another set: one seed in four, every individual at every size in both views)
        CHECK(plant_fault(p).empty(), "%s: %s", w, plant_fault(p).c_str());
        if (n % 4 == 0) {
            const std::string fault = plant_drawn_fault(p, 1);
            CHECK(fault.empty(), "%s: %s", w, fault.c_str());
        }
        const int i = static_cast<int>(n % kIndividuals);
        const PlantPicture small = draw_plant(p, tint, 5, i, View::top, 16, kOnBare), large = draw_plant(p, tint, 5, i, View::top, 32, kOnBare);
        const InkBox b16 = box_of(small.image), b32 = box_of(large.image);
        CHECK(b16.wide > 0 && b32.wide > 0 && small.pieces == 1 && large.pieces == 1, "%s individual %d: %d pieces on tiles of 16, %d on tiles of 32", w, i, small.pieces, large.pieces);
        CHECK(small.foot_inked && large.foot_inked && small.limbs_drawn == small.limbs, "%s individual %d: it does not stand, or a limb is lost (%d of %d)", w, i, small.limbs_drawn, small.limbs);
        CHECK(b32.wide <= (kPlantWide + 0.5) * 32 && b32.tall <= (kPlantTall + 0.5) * 32, "%s individual %d is %d x %d pixels on tiles of 32", w, i, b32.wide, b32.tall);
        size_lo = std::min(size_lo, std::max(b32.wide, b32.tall) / 32.0), size_hi = std::max(size_hi, std::max(b32.wide, b32.tall) / 32.0);

        // ---- a record printed and read back is the same record, and draws the same
        {
            PlantRecord mine = p;
            mine.name = "mine";
            Records back;
            std::string err;
            const bool read = read_records(write_record(mine), back, err) && back.plants.size() == 1;
            CHECK(read && back.plants[0] == mine, "%s does not read back: %s\n%s", w, err.c_str(), write_record(p).c_str());
            if (read && n % 8 == 0) {
                PlantRecord again = back.plants[0];
                again.name = p.name;
                CHECK(differing_pixels(draw_plant(again, tint, 5, i, View::top, 32, kOnBare).image, large.image) == 0, "%s read back draws differently", w);
            }
            if (n % 40 == 0) {
                Records copy;
                CHECK(read_records(write_record(p), copy, err) && copy.plants.empty(), "a copy of %s under its name: %s", w, err.c_str());
            }
        }

        // ---- what the space holds
        habits.insert(static_cast<int>(p.habit));
        courses.insert(static_cast<int>(p.course));
        arms.insert(static_cast<int>(p.arms));
        if (p.arms == Arms::top || p.arms == Arms::whorls || p.arms == Arms::alternate) attitudes.insert(static_cast<int>(p.attitude));
        sections.insert(static_cast<int>(p.section.kind));
        if (p.arms != Arms::none && p.arms != Arms::wild) arm_sections.insert(static_cast<int>(p.arm_section.kind));
        runs.insert(static_cast<int>(p.run));
        tops.insert(static_cast<int>(p.top));
        feet.insert(static_cast<int>(p.foot));
        body_marks.insert(static_cast<int>(p.mark.kind));
        body_roles.insert(static_cast<int>(p.bark));
        if (p.mark.kind != MarkKind::none) mark_roles.insert(static_cast<int>(p.mark.role));
        if (p.fruit) fruit_roles.insert(static_cast<int>(p.fruit_role));
        if (p.foot_role_set) foot_roles.insert(static_cast<int>(p.foot_role));
        if (p.section.inside_set) inside_roles.insert(static_cast<int>(p.section.inside)), ++inside;
        lines.insert(static_cast<int>(p.bears.size()));
        bare += p.bears.empty();
        strict += p.order == 1.0;
        tangles += p.order < 0.34;
        shrubs += p.habit == PlantHabit::shrub;
        several += p.stems_hi > 1;
        stemless += p.height_hi == 0;
        floating += p.foot == FootKind::floats;
        twisted += p.section.kind == Section::flat && p.section.twist != 0;
        forked_pads += p.section.kind == Section::pads && p.section.fork;
        spindles += p.run == StemRun::beads && p.spindles;
        glowing += p.bark == PlantRole::glow;
        std::string first = "none";
        for (const PlantPart& part : p.bears) {
            kinds.insert(static_cast<int>(part.kind));
            wheres.insert(static_cast<int>(part.where));
            places.insert(static_cast<int>(part.kind) * kPlantPlaces + static_cast<int>(part.where));
            forms[static_cast<int>(part.kind)].insert(part.form);
            part_marks.insert(static_cast<int>(part.mark.kind));
            part_roles.insert(static_cast<int>(part.role));
            if (part.mark.kind != MarkKind::none) mark_roles.insert(static_cast<int>(part.mark.role));
            lifted += part.lift > 0;
            hanging += part.hangs;
            faced += part.faces != 0;
            rayed += part.rays != 0;
            glowing += part.role == PlantRole::glow;
            lift_hi = std::max(lift_hi, part.lift);
            count_hi = std::max(count_hi, part.count_hi);
            if (part.kind == PlantPartKind::tiers) profiles.insert(static_cast<int>(part.profile));
            if (part.kind == PlantPartKind::mass && part.hollow > 0 && part.gap == 0) ++closed;
            if (part.kind == PlantPartKind::mass && part.hollow > 0 && part.gap > 0) opens.insert(static_cast<int>(part.open));
        }
        if (!p.bears.empty()) first = part_kind_name(p.bears[0].kind);
        ++combinations[std::string(section_name(p.section.kind)) + " / " + arms_name(p.arms) + " / " + first];
        if (p.height_hi > 0) height_lo = std::min(height_lo, p.height_lo), height_hi = std::max(height_hi, p.height_hi);
        girth_lo = std::min(girth_lo, p.girth), girth_hi = std::max(girth_hi, p.girth);
        taper_lo = std::min(taper_lo, p.taper), taper_hi = std::max(taper_hi, p.taper);
        stems_hi = std::max(stems_hi, p.stems_hi);
        if (p.arms == Arms::top || p.arms == Arms::alternate) arms_hi = std::max(arms_hi, p.arms_hi);
        if (p.arms == Arms::fork) fork_hi = std::max(fork_hi, p.arms_hi);
        if (p.course == StemCourse::spiral) turns_hi = std::max(turns_hi, p.course_n);
        if (p.section.kind == Section::ribbed) ribs_lo = std::min(ribs_lo, p.section.n), ribs_hi = std::max(ribs_hi, p.section.n);
        if (p.section.kind == Section::pads) pads_hi = std::max(pads_hi, p.section.n);
        if (p.run == StemRun::beads) beads_lo = std::min(beads_lo, p.run_n), beads_hi = std::max(beads_hi, p.run_n);
        if (p.run == StemRun::drums) drums_hi = std::max(drums_hi, p.run_n);
        if (p.foot == FootKind::fins) fins_hi = std::max(fins_hi, p.foot_n);
        if (p.foot == FootKind::stilts) stilts_hi = std::max(stilts_hi, p.foot_n);
    }

    // ---- hardly any species is drawn again (only what is broken is), and the notes tell them apart
    std::string whys;
    for (const auto& [reason, count] : why) whys += std::to_string(count) + " for" + reason + "; ";
    CHECK(redrawn <= 4, "%d of %d species were drawn again (%s)", redrawn, static_cast<int>(kSeeds), whys.c_str());
    CHECK(notes.size() >= kSeeds - 4, "%zu notes for %d species", notes.size(), static_cast<int>(kSeeds));

    // ---- the space is covered: every value of every setting occurs
    CHECK(habits.size() == 2 && courses.size() == kStemCourses && arms.size() == kArmWays && attitudes.size() == 4, "%zu habits, %zu of %d courses, %zu of %d ways of branching, %zu of 4 attitudes",
          habits.size(), courses.size(), kStemCourses, arms.size(), kArmWays, attitudes.size());
    CHECK(sections.size() == kSections && arm_sections.size() == kSections - 1 && runs.size() == kStemRuns && tops.size() == kStemTops && feet.size() == kFootKinds,
          "%zu of %d sections (%zu of %d of arms), %zu of %d runs, %zu of %d tops, %zu of %d feet", sections.size(), kSections, arm_sections.size(), kSections - 1, runs.size(), kStemRuns, tops.size(),
          kStemTops, feet.size(), kFootKinds);
    CHECK(body_marks.size() == kMarkKinds && part_marks.size() == kMarkKinds, "%zu of %d marks on a body, %zu on a part", body_marks.size(), kMarkKinds, part_marks.size());
    CHECK(body_roles.size() == kPlantRoles && part_roles.size() == kPlantRoles && mark_roles.size() == kPlantRoles, "%zu of %d colours of a body, %zu of a part, %zu of a mark", body_roles.size(), kPlantRoles,
          part_roles.size(), mark_roles.size());
    CHECK(fruit_roles.size() >= 6 && foot_roles.size() >= 8 && inside_roles.size() >= 4, "%zu colours of fruit, %zu of a foot, %zu of the inside of a hollow", fruit_roles.size(), foot_roles.size(),
          inside_roles.size());
    CHECK(kinds.size() == kPlantPartKinds && wheres.size() == kPlantPlaces && places.size() == static_cast<std::size_t>(kPlantPartKinds * kPlantPlaces),
          "%zu of %d kinds of part, %zu of %d places, %zu of %d kinds at places", kinds.size(), kPlantPartKinds, wheres.size(), kPlantPlaces, places.size(), kPlantPartKinds * kPlantPlaces);
    for (int k = 0; k < kPlantPartKinds; ++k)
        CHECK(static_cast<int>(forms[k].size()) == part_forms(static_cast<PlantPartKind>(k)), "%s occurs in %zu of its %d forms", part_kind_name(static_cast<PlantPartKind>(k)), forms[k].size(),
              part_forms(static_cast<PlantPartKind>(k)));
    CHECK(profiles.size() == kTierProfiles && opens.size() == kMassOpens && closed >= 4, "%zu of %d profiles of tiers, rings open to %zu of %d sides, %d closed rings", profiles.size(), kTierProfiles,
          opens.size(), kMassOpens, closed);
    CHECK(lines.size() == 4 && bare >= 20, "species bear %zu of the four counts of parts, none to three; %d bear nothing", lines.size(), bare);
    CHECK(stemless >= 10 && floating >= 10 && lifted >= 10 && hanging >= 5 && glowing >= 20, "%d without a stem, %d that float, %d parts that float, %d that hang, %d bodies and parts that glow", stemless,
          floating, lifted, hanging, glowing);
    CHECK(twisted >= 3 && forked_pads >= 3 && spindles >= 2 && inside >= 5 && faced >= 5 && rayed >= 5, "%d twisting, %d forking pads, %d spindles, %d hollows of their own colour inside, %d spikes with faces, %d orbs with threads", twisted,
          forked_pads, spindles, inside, faced, rayed);
    CHECK(strict >= 100 && tangles >= 30 && shrubs >= 30 && several >= 60, "%d in strict order, %d tangles, %d shrubs, %d of several stems", strict, tangles, shrubs, several);
    // the ends of the ranges
    CHECK(height_lo <= 0.1 && height_hi >= 1.8 && girth_lo <= 0.03 && girth_hi >= 1.0 && taper_lo == 0 && taper_hi >= 0.9, "stems %.2f to %.2f tiles tall, %.2f to %.2f thick, tapering %.2f to %.2f",
          height_lo, height_hi, girth_lo, girth_hi, taper_lo, taper_hi);
    CHECK(stems_hi >= 8 && arms_hi >= 14 && fork_hi >= 5 && turns_hi >= 8 && count_hi >= 12, "at most %d stems, %d arms, forks of %d levels, spirals of %d turns, %d parts at a place", stems_hi, arms_hi, fork_hi,
          turns_hi, count_hi);
    CHECK(ribs_lo == 3 && ribs_hi == 16 && beads_lo == 2 && beads_hi >= 20 && drums_hi >= 12 && pads_hi >= 6 && fins_hi >= 10 && stilts_hi >= 12 && lift_hi >= 0.5,
          "ribs %d to %d, beads %d to %d, drums to %d, pads to %d, fins to %d, stilts to %d, a part floats up to %.2f tiles off", ribs_lo, ribs_hi, beads_lo, beads_hi, drums_hi, pads_hi, fins_hi, stilts_hi,
          lift_hi);
    CHECK(size_lo <= 0.5 && size_hi >= 2.5, "individuals from %.2f to %.2f tiles", size_lo, size_hi);
    CHECK(resized >= 200, "%d species were set to their size", resized);
    // no combination of a body, a way of branching and a first part takes more than a twentieth
    int most = 0;
    std::string commonest;
    for (const auto& [what, count] : combinations)
        if (count > most) most = count, commonest = what;
    CHECK(most * 20 <= static_cast<int>(kSeeds) && combinations.size() >= 200, "%zu combinations; the commonest, %s, %d times", combinations.size(), commonest.c_str(), most);
    if (sgtest::print_mode())
        std::printf("flora_generated: %d of %d drawn again (%s); %zu combinations, the commonest %d times (%s); %d without a stem, %d floating, %d parts floating, %d bare, %d strict, %d tangles; sizes %.2f to %.2f tiles\n",
                    redrawn, static_cast<int>(kSeeds), whys.c_str(), combinations.size(), most, commonest.c_str(), stemless, floating, lifted, bare, strict, tangles, size_lo, size_hi);

    // ---- leanings. At pull 0 nothing moves, whatever they say.
    for (uint64_t n = 1; n <= 200; ++n) {
        const Leanings lean{0.03 * static_cast<double>(n % 31), 1.0 - 0.02 * static_cast<double>(n % 47), 0.9, 0.1, static_cast<double>(n % 2), 0.37, 0.0};
        CHECK(generate_plant(n, lean).record == generated_plant(n), "generated-%d with leanings at pull 0 is another record", static_cast<int>(n));
    }
    // At pull 0.8, the species of one set of leanings are nearer to each other than to those of another set far from
    // it: by the share of their choices on which they differ and how far apart their numbers lie in their ranges.
    {
        const Leanings a{0.95, 0.15, 0.9, 0.85, 0.9, 0.9, 0.8}, b{0.05, 0.9, 0.1, 0.1, 0.1, 0.05, 0.8};
        std::vector<Setting> of_a, of_b;
        for (uint64_t n = 1; n <= 24; ++n) {
            of_a.push_back(setting_of(generate_plant(1000 + n, a).record));
            of_b.push_back(setting_of(generate_plant(1000 + n, b).record));
        }
        double within_a = 0, within_b = 0, between = 0;
        long na = 0, nb = 0, nab = 0;
        for (std::size_t i = 0; i < of_a.size(); ++i)
            for (std::size_t j = 0; j < of_a.size(); ++j) {
                if (j > i) within_a += apart(of_a[i], of_a[j]), within_b += apart(of_b[i], of_b[j]), ++na, ++nb;
                between += apart(of_a[i], of_b[j]), ++nab;
            }
        within_a /= static_cast<double>(na), within_b /= static_cast<double>(nb), between /= static_cast<double>(nab);
        CHECK(within_a < 0.9 * between && within_b < 0.9 * between, "the species of one theme are %.3f and %.3f apart, those of the two themes %.3f", within_a, within_b, between);
        // ... and without leanings, the seeds of one set are no nearer to each other than to those of another
        std::vector<Setting> plain;
        for (uint64_t n = 1; n <= 24; ++n) plain.push_back(setting_of(generated_plant(n)));
        double free_apart = 0;
        long nf = 0;
        for (std::size_t i = 0; i < plain.size(); ++i)
            for (std::size_t j = i + 1; j < plain.size(); ++j) free_apart += apart(plain[i], plain[j]), ++nf;
        free_apart /= static_cast<double>(nf);
        CHECK(within_a < free_apart && within_b < free_apart, "the species of a theme (%.3f, %.3f apart) are no nearer to each other than species without leanings (%.3f)", within_a, within_b, free_apart);
        if (sgtest::print_mode()) std::printf("flora_generated: leanings at pull 0.8: within a theme %.3f and %.3f, between two themes %.3f, without leanings %.3f\n", within_a, within_b, between, free_apart);
    }
    // At pull 1, both ends of the ranges still occur, over leanings that lean each way.
    {
        double taper0 = 9, taper1 = 0, order0 = 9, order1 = 0;
        int ribs0 = 99, ribs1 = 0, counts0 = 99, counts1 = 0, stemless1 = 0, round_ = 0, angular = 0;
        (void)stemless1;
        for (const double side : {0.0, 1.0}) {
            const Leanings lean{side, side, side, side, side, side, 1.0};
            for (uint64_t n = 1; n <= 60; ++n) {
                const PlantRecord p = generate_plant(2000 + n, lean).record;
                taper0 = std::min(taper0, p.taper), taper1 = std::max(taper1, p.taper);
                order0 = std::min(order0, p.order), order1 = std::max(order1, p.order);
                if (p.section.kind == Section::ribbed) ribs0 = std::min(ribs0, p.section.n), ribs1 = std::max(ribs1, p.section.n);
                for (const PlantPart& part : p.bears) counts0 = std::min(counts0, part.count), counts1 = std::max(counts1, part.count_hi);
                stemless1 += p.height_hi == 0;
                round_ += p.section.kind == Section::round, angular += p.section.kind == Section::square;
            }
        }
        CHECK(taper0 == 0 && taper1 >= 0.9 && order0 <= 0.05 && order1 == 1.0 && counts0 == 1 && counts1 >= 10, "at pull 1: tapers %.2f to %.2f, orders %.2f to %.2f, parts at a place %d to %d", taper0,
              taper1, order0, order1, counts0, counts1);
        CHECK(ribs0 <= 4 && ribs1 >= 14 && round_ > 0 && angular > 0, "at pull 1: ribs %d to %d; %d round sections and %d square ones", ribs0, ribs1, round_, angular);
    }
}
