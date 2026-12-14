// Tile generator checks for the houses of architectures (see architecture.hpp):
//  * architecture_houses: in every built-in architecture, and in those that the seeds 1 to 60 make, houses keep what the
//    checks of houses assert of the classic ones (test_tiles_houses.cpp; the checking code is shared: the rules of a plan
//    in architecture_rules.cpp, the rest in tiles_houses_checks.hpp): the main block first, every volume under a roof,
//    inside its rectangle and on the screen, its shadow in the reach to the east and to the south; one door on the
//    street with nothing before it; fronts that are their own mirror image (but about a door that the record sets to one
//    side), and houses that are; over every rectangle and every choice, what check_building passes is laid out as it
//    was settled, and what it refuses is refused with a reason that names a size; drawn at 16, 24 and 32 pixels a house
//    stays inside its picture, comes out the same twice, has its openings where they are at 32, and the same choices.
//    The rules against pairs (no lone mirrored pair of lit windows; dormers one, or three and more) are asserted where
//    the record says so: of every house of the classic architecture and of every record whose `pairs` is 0; a record
//    whose `pairs` is 1 lets every house keep them, and there two dormers and lone pairs of lit windows do stand
//  * architecture_apart: the built-in architectures differ by what they build: on the plans of the same 60 houses in
//    each (the same rectangles and seeds), the mean height of the main roof over the height of its walls, the mean pitch
//    of the main roof, the mean width of fronts, the mean height of walls, the share of a front that is window, and the
//    shares of each plan, roof shape, roofing and wall; every pair differs clearly in two of these at the least, one of
//    them a matter of shape and proportion (not of roofing or wall alone)
//  * architecture_generated: the same seed makes the same record, and another seed another; printed and read back, a
//    record builds the same houses; for the seeds 1 to 100 the rules hold: the record can be built, every house of 200
//    fits or is refused with a reason, nine in ten fit at the least, the houses keep the rules of houses, doors and
//    windows fit under their storeys and within their bays, half of a door shows under its eaves, lengths lie on the
//    grid that keeps a front its own mirror image at 16 pixels; the leanings cover their ranges, extremes included
//    (roofs nearly flat and very steep, storeys low and very tall, eaves none and far out, windows from slits to large
//    panes, stout towers and thin under low caps and tall spires, one chimney or six; every plan, roof shape, roofing
//    and wall leads somewhere); a record is repaired or drawn again only when its trial fails: with a trial that fails
//    what is steep, the steep seeds are calmed round by round and the others kept as they were drawn, and with a trial
//    that fails everything the classic proportions are kept and the record says that it is not sound
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/tiles/architecture_internal.hpp"
#include "../src/tiles/buildings_internal.hpp"
#include "check.hpp"
#include "spritegen/tiles.hpp"
#include "tiles_houses_checks.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using building_detail::HousePlan;
using building_detail::plan_house;

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

Building a_house(int architecture, int w, int h, uint64_t seed) {
    Building b;
    b.x = 2, b.y = 3, b.w = w, b.h = h;
    b.seed = seed;
    b.architecture = architecture;
    return b;
}

// ---- what an architecture builds, measured on the plans of houses

// How high the main roof rises above its walls.
double roof_rise(const HousePlan::Volume& v) {
    switch (v.top) {
        case HousePlan::gable_x: return v.pitch * (v.y1 - v.y0) / 2;
        case HousePlan::hip: return v.pitch * std::min(v.x1 - v.x0, v.y1 - v.y0) / 2;
        default: return v.pitch * (v.x1 - v.x0) / 2;
    }
}

struct Measures {
    int houses = 0;
    // (the scalars: each a mean over the houses, or over their fronts)
    double roof = 0;     // the height of the main roof over the height of its walls
    double pitch = 0;    // the pitch of the main roof
    double front = 0;    // the width of a front, in metres
    double wall = 0;     // the height of the main walls, in metres
    double glass = 0;    // the share of a front (its width by the height of its walls) that is window
    // (the shares of the houses)
    std::array<double, 5> plan{};
    std::array<double, 3> shape{};
    std::array<double, 4> roofing{}, walls{};
};

constexpr int kMeasured = 60;

// The same 60 houses in every architecture: the rectangles of a town (5 to 8 tiles wide, 5 to 7 high), a few larger.
Measures measured(int architecture) {
    const ArchitectureRecord& A = architecture_record(architecture);
    Measures m;
    double fronts = 0, front_area = 0, glass = 0;
    for (int k = 0; k < kMeasured; ++k) {
        const int w = 5 + k % 4 + (k % 12 == 11 ? 3 : 0), h = 5 + (k / 4) % 3 + (k % 12 == 11 ? 2 : 0);
        const Building b = a_house(architecture, w, h, static_cast<uint64_t>(k) * 7919 + 3);
        std::string why;
        if (!check_building(b, w + 4, h + 4, why)) continue;
        const Building s = settled(b, 9);
        const HousePlan P = plan_house(s);
        ++m.houses;
        const HousePlan::Volume& main = P.volumes[0];
        m.roof += roof_rise(main) / main.zw;
        m.pitch += main.pitch;
        m.wall += main.zw;
        m.plan[static_cast<std::size_t>(s.plan)] += 1, m.shape[static_cast<std::size_t>(s.shape)] += 1;
        m.roofing[static_cast<std::size_t>(s.roof)] += 1, m.walls[static_cast<std::size_t>(s.wall)] += 1;
        for (const HousePlan::Front& f : P.fronts) {
            const HousePlan::Volume& v = P.volumes[static_cast<std::size_t>(f.volume)];
            if (v.role == HousePlan::tower) continue;
            fronts += 1, m.front += f.x1 - f.x0;
            front_area += (f.x1 - f.x0) * v.zw;
            for (std::size_t i = 0; i < f.slot.size(); ++i)
                glass += (f.low[i] ? A.house.window_w * A.house.window_h : 0.0) + (f.high[i] ? A.upper.window_w * A.upper.window_h : 0.0);
        }
    }
    const double n = std::max(1, m.houses);
    m.roof /= n, m.pitch /= n, m.wall /= n;
    m.front /= std::max(1.0, fronts);
    m.glass = glass / std::max(1.0, front_area);
    for (double& v : m.plan) v /= n;
    for (double& v : m.shape) v /= n;
    for (double& v : m.roofing) v /= n;
    for (double& v : m.walls) v /= n;
    return m;
}

// How far apart two architectures are in each measure: the scalars by how much the larger is above the smaller (0.25:
// a quarter more), the shares by how much of the houses would have to change (half the sum of the differences).
std::array<double, 9> apart(const Measures& a, const Measures& b) {
    const auto more = [](double x, double y) { return std::max(x, y) / std::max(1e-9, std::min(x, y)) - 1; };
    const auto moved = [](const double* x, const double* y, std::size_t n) {
        double sum = 0;
        for (std::size_t k = 0; k < n; ++k) sum += std::fabs(x[k] - y[k]);
        return sum / 2;
    };
    return {more(a.roof, b.roof),
            more(a.pitch, b.pitch),
            more(a.front, b.front),
            more(a.wall, b.wall),
            more(a.glass, b.glass),
            moved(a.plan.data(), b.plan.data(), 5),
            moved(a.shape.data(), b.shape.data(), 3),
            moved(a.roofing.data(), b.roofing.data(), 4),
            moved(a.walls.data(), b.walls.data(), 4)};
}
const char* const kMeasureNames[9] = {"roof over wall", "pitch", "width of fronts", "height of walls", "window in a front", "plans", "roof shapes", "roofings", "walls"};
// What is clearly apart: a scalar a fifth more (the share of window: a third more), shares when three houses in ten
// would have to change. The first seven are matters of shape and proportion.
const double kClearly[9] = {0.2, 0.2, 0.2, 0.2, 0.33, 0.3, 0.3, 0.3, 0.3};
constexpr std::size_t kMeasures = 9, kOfShape = 7;

}  // namespace

TEST_SUITE(architecture_houses) {
    struct Tried {
        std::string name;
        int number;
        bool built_in;
        uint64_t seed;
    };
    std::vector<Tried> all;
    for (const ArchitectureRecord& r : builtin_architectures()) all.push_back({r.name, register_architecture(r), true, 0});
    for (uint64_t seed = 1; seed <= 60; ++seed) all.push_back({generated_name(seed), register_architecture(generated_architecture(seed)), false, seed});
    const Tint tint{0, 5};
    long houses = 0, refused = 0, passed = 0, drawn = 0, mirrored = 0, lit = 0, dormered = 0;
    // (the rules against pairs: the houses that keep them and those that let pairs stand; among the latter, those with
    // two dormers and those with a lone mirrored pair of lit windows; the houses whose door is set to one side)
    long strict = 0, loose = 0, two_dormers = 0, lone_pairs = 0, aside = 0;
    int every_choice = 0;
    std::set<int> plans, shapes, numbers;
    for (const Tried& a : all) {
        const char* const name = a.name.c_str();
        const ArchitectureRecord& A = architecture_record(a.number);
        CHECK(a.number >= 0 && numbers.insert(a.number).second, "'%s' has the number %d, as another has", name, a.number);
        // ---- the seed's own houses on rectangles of every size (other seeds and another map than the generator tries a
        // record on): each fits or is refused with a reason, and one that fits keeps every rule of a plan
        int fit = 0;
        for (int k = 0; k < 140; ++k) {
            const int w = 3 + k % 10, h = 4 + (k / 10) % 7;
            const Building b = a_house(a.number, w, h, static_cast<uint64_t>(k) * 104729 + static_cast<uint64_t>(a.number) * 31 + 5);
            std::string why;
            if (!check_building(b, w + 4, h + 4, why)) {
                ++refused;
                CHECK(why.find("needs") != std::string::npos && (a.number == 0 || why.find("in the architecture '" + a.name + "'") != std::string::npos),
                      "'%s': a house %d x %d is refused, and the reason does not name a size or the architecture: %s", name, w, h, why.c_str());
                continue;
            }
            ++fit, ++houses;
            const Building s = settled(b, 5);
            CHECK(s.architecture == a.number && settled(s, 5) == s, "'%s': a house %d x %d settled loses its architecture, or settles anew otherwise", name, w, h);
            const HousePlan P = plan_house(s);
            CHECK(P.architecture == a.number, "'%s': the plan of a house is in the architecture %d", name, P.architecture);
            std::string broken = building_detail::house_volumes_broken(s, P);
            if (broken.empty()) broken = building_detail::house_door_broken(s, P, 5);
            if (broken.empty()) broken = building_detail::house_mirror_broken(P);
            if (broken.empty()) broken = building_detail::house_lights_broken(P);
            if (broken.empty()) broken = building_detail::house_dormers_broken(P);
            CHECK(broken.empty(), "'%s': a house %d x %d (seed %d): %s", name, w, h, static_cast<int>(b.seed), broken.c_str());
            CHECK(building_detail::house_rule_broken(s, 5) == broken, "'%s': the rules of a house taken together say otherwise than one by one", name);
            plans.insert(s.plan), shapes.insert(s.shape);
            lit += building_detail::house_lit_windows(P) > 0;
            dormered += !P.dormers.empty();
            // the rules against pairs hold where the record says so: a house lets pairs stand by its record's chance (never
            // in the classic one), and one that does not keeps the rules as they are (asserted above: house_lights_broken
            // and house_dormers_broken ask them of every house that does not let pairs stand); a door stands to one side
            // by the record's weight (where its front has the bays for it)
            CHECK((A.house.pairs > 0 || !P.pairs) && (A.house.pairs < 1 || P.pairs) && (A.weight.front[1] > 0 || !P.aside),
                  "'%s': a house %d x %d (seed %d) %s, and its record says pairs %s and weight front aside %s", name, w, h, static_cast<int>(b.seed),
                  P.pairs ? "lets pairs stand" : (P.aside ? "has its door to one side" : "keeps the rules against pairs"), architecture_number_text(A.house.pairs).c_str(),
                  architecture_number_text(A.weight.front[1]).c_str());
            CHECK(a.number != 0 || (!P.pairs && !P.aside), "a house of the classic architecture lets pairs stand, or has its door to one side");
            if (P.pairs) {
                HousePlan kept = P;
                kept.pairs = false;
                ++loose, two_dormers += P.dormers.size() == 2, lone_pairs += !building_detail::house_lights_broken(kept).empty();
            } else {
                ++strict;
                CHECK(P.dormers.size() != 2, "'%s': a house %d x %d (seed %d) that keeps the rules against pairs has two dormers", name, w, h, static_cast<int>(b.seed));
            }
            aside += P.aside;
            // a house that is its own mirror image is drawn as one at 16 pixels (the lengths of the record lie on the grid
            // that lets it); a share of them, for time
            if (P.symmetric && s.smoke == 0 && (a.built_in || k % 3 == 0) && broken.empty()) {
                ++mirrored;
                const std::string as_drawn = house_checks::house_mirror_drawn_broken(s, P, tint, 5);
                CHECK(as_drawn.empty(), "'%s': a house %d x %d (seed %d) that is its own mirror image: %s", name, w, h, static_cast<int>(b.seed), as_drawn.c_str());
            }
            // drawn at 16, 24 and 32 pixels: inside its picture and its reach, the same twice, its openings where they are
            // at 32, its choices the same; a few of each architecture
            if (k % (a.built_in ? 20 : 70) == 7 && broken.empty()) {
                ++drawn;
                // (nothing at the edge of its picture: the reach is two tiles, and a tall house under a steep roof casts
                // its shadow further south than the tile and a half that the houses of test_tiles_houses.cpp keep to)
                const std::string as_drawn = house_checks::house_drawn_broken(s, tint, 5, 1, 3, 2.0);
                CHECK(as_drawn.empty(), "'%s': a house %d x %d (seed %d) %s", name, w, h, static_cast<int>(b.seed), as_drawn.c_str());
            }
        }
        CHECK(fit * 10 >= 140 * 9, "'%s': %d of 140 houses fit", name, fit);
        // ---- every rectangle and every choice (given, or left to the seed): what is passed is laid out as it was settled,
        // what is refused says what it needs (in every built-in architecture and in every fifth of the seeds', for time)
        if (!a.built_in && (a.seed % 5) != 1) continue;
        int these = 0;
        const std::vector<std::string> wrong = house_checks::houses_not_as_settled(a.number, 1, these);
        passed += these, ++every_choice;
        for (std::size_t k = 0; k < wrong.size() && k < 3; ++k) CHECK(false, "'%s': %s", name, wrong[k].c_str());
        CHECK(these > 3000 && wrong.empty(), "'%s': %d houses passed over every rectangle and choice, %zu of them not laid out as settled", name, these, wrong.size());
    }
    if (sgtest::print_mode())
        std::printf("%zu architectures: %ld houses of the seed's own (%ld refused), %ld over every choice, %ld drawn at three sizes, %ld mirrored, %ld lit, %ld with dormers; %zu plans, %zu "
                    "shapes; %ld keep the rules against pairs, %ld let pairs stand (%ld of them have two dormers, %ld a lone mirrored pair of lit windows), %ld have the door to one side; every "
                    "choice in %d architectures\n",
                    all.size(), houses, refused, passed, drawn, mirrored, lit, dormered, plans.size(), shapes.size(), strict, loose, two_dormers, lone_pairs, aside, every_choice);
    CHECK(all.size() >= 66 && houses > 8000 && every_choice >= 19 && passed > 150000 && drawn >= 90 && mirrored >= 150 && plans.size() == 5 && shapes.size() == 3 && lit * 2 > houses &&
              dormered >= 200,
          "%zu architectures: %ld houses of the seed's own (%ld refused), %ld over every choice in %d of them, %ld drawn at three sizes, %ld mirrored, %ld lit, %ld with dormers; %zu plans, %zu "
          "shapes",
          all.size(), houses, refused, passed, every_choice, drawn, mirrored, lit, dormered, plans.size(), shapes.size());
    // the rules against pairs are kept where records say so, and where they do not, pairs do stand
    CHECK(strict >= 1000 && loose >= 1000 && two_dormers >= 10 && lone_pairs >= 10 && aside >= 100,
          "%ld houses keep the rules against pairs, %ld let pairs stand: %ld of them have two dormers, %ld a lone mirrored pair of lit windows; %ld have the door to one side", strict, loose,
          two_dormers, lone_pairs, aside);
}

TEST_SUITE(architecture_apart) {
    const std::vector<ArchitectureRecord>& all = builtin_architectures();
    std::vector<Measures> of;
    for (std::size_t k = 0; k < all.size(); ++k) of.push_back(measured(static_cast<int>(k)));
    if (sgtest::print_mode()) {
        std::printf("%-20s %6s %6s %6s %6s %6s  %-24s %-15s %-20s %-20s\n", "", "roof", "pitch", "front", "wall", "glass", "plans", "shapes", "roofings", "walls");
        for (std::size_t k = 0; k < all.size(); ++k) {
            const Measures& m = of[k];
            std::printf("%-20s %6.3f %6.3f %6.3f %6.3f %6.3f  %.2f %.2f %.2f %.2f %.2f  %.2f %.2f %.2f  %.2f %.2f %.2f %.2f  %.2f %.2f %.2f %.2f  (%d houses)\n", all[k].name.c_str(), m.roof,
                        m.pitch, m.front, m.wall, m.glass, m.plan[0], m.plan[1], m.plan[2], m.plan[3], m.plan[4], m.shape[0], m.shape[1], m.shape[2], m.roofing[0], m.roofing[1], m.roofing[2], m.roofing[3],
                        m.walls[0], m.walls[1], m.walls[2], m.walls[3], m.houses);
        }
    }
    for (std::size_t k = 0; k < all.size(); ++k) CHECK(of[k].houses >= kMeasured * 9 / 10, "'%s': %d of %d houses fit to be measured", all[k].name.c_str(), of[k].houses, kMeasured);
    // every pair: clearly apart in two measures at the least, one of them of shape and proportion (the first seven)
    int pairs = 0, least = static_cast<int>(kMeasures), least_built = static_cast<int>(kOfShape);
    for (std::size_t a = 0; a < all.size(); ++a)
        for (std::size_t b = a + 1; b < all.size(); ++b) {
            const std::array<double, 9> d = apart(of[a], of[b]);
            int clearly = 0, built = 0;
            std::string in;
            for (std::size_t k = 0; k < kMeasures; ++k)
                if (d[k] >= kClearly[k]) {
                    ++clearly, built += k < kOfShape;
                    in += (in.empty() ? "" : ", ") + std::string(kMeasureNames[k]);
                }
            if (sgtest::print_mode()) std::printf("%-20s %-20s %d (%d): %s\n", all[a].name.c_str(), all[b].name.c_str(), clearly, built, in.c_str());
            ++pairs, least = std::min(least, clearly), least_built = std::min(least_built, built);
            CHECK(clearly >= 2 && built >= 1, "'%s' and '%s' are clearly apart in %d measures, %d of them of shape and proportion (%s)", all[a].name.c_str(), all[b].name.c_str(), clearly,
                  built, in.c_str());
        }
    CHECK(pairs >= 15 && least >= 2 && least_built >= 1, "%d pairs of architectures; the nearest are apart in %d measures, %d of shape and proportion", pairs, least, least_built);
    // what each is called for shows in its measures
    const auto at = [&](const char* name) {
        for (std::size_t k = 0; k < all.size(); ++k)
            if (all[k].name == name) return of[k];
        CHECK(false, "there is no built-in architecture called '%s'", name);
        return Measures{};
    };
    const Measures classic = at("classic"), thatch = at("steep thatch"), pantiles = at("tall pantiles"), boards = at("boards and porches"), spires = at("slate spires"),
                   hips = at("broad hips"), brick = at("brick rows");
    CHECK(thatch.roof > 1.4 * classic.roof && thatch.roofing[3] > 0.7 && thatch.wall < classic.wall, "steep thatch: roof over wall %.3f (classic %.3f), %.2f under thatch", thatch.roof, classic.roof,
          thatch.roofing[3]);
    CHECK(pantiles.roof < 0.7 * classic.roof && pantiles.wall > 1.25 * classic.wall && pantiles.roofing[2] > 0.7 && pantiles.glass > 1.3 * classic.glass,
          "tall pantiles: roof over wall %.3f, walls %.3f high (classic %.3f), window %.3f of a front (classic %.3f)", pantiles.roof, pantiles.wall, classic.wall, pantiles.glass, classic.glass);
    CHECK(boards.shape[2] > 0.6 && boards.walls[3] > 0.7, "boards and porches: %.2f of the gables face the street, %.2f of the walls are of boards", boards.shape[2], boards.walls[3]);
    CHECK(spires.plan[4] > 0.35 && spires.roofing[1] > 0.9 && spires.pitch > 1.5 * classic.pitch, "slate spires: %.2f of the houses have a tower, the pitch of the roofs %.3f (classic %.3f)",
          spires.plan[4], spires.pitch, classic.pitch);
    CHECK(hips.shape[1] > 0.7 && hips.front > 1.15 * classic.front && hips.wall < classic.wall, "broad hips: %.2f of the roofs are hipped, fronts %.3f wide (classic %.3f)", hips.shape[1], hips.front,
          classic.front);
    CHECK(brick.walls[2] > 0.8 && brick.plan[0] > 0.6 && brick.glass > 1.3 * classic.glass, "brick rows: %.2f of the walls are of brick, %.2f of the houses plain blocks, window %.3f of a front",
          brick.walls[2], brick.plan[0], brick.glass);
}

TEST_SUITE(architecture_generated) {
    constexpr int kSeeds = 100;
    std::vector<GeneratedArchitecture> made;
    for (uint64_t seed = 1; seed <= kSeeds; ++seed) made.push_back(generate_architecture(seed));
    // ---- the same seed makes the same record; the record kept by its name is that record
    for (const uint64_t seed : {1, 2, 3, 50, 91, 100}) {
        const GeneratedArchitecture again = generate_architecture(seed), &first = made[seed - 1];
        CHECK(again.record == first.record && again.draws == first.draws && again.repairs == first.repairs && again.fit == first.fit, "seed %d makes another record the second time",
              static_cast<int>(seed));
        CHECK(generated_architecture(seed) == first.record && generated_architecture_info(seed).draws == first.draws && find_architecture_record(generated_name(seed)) &&
                  *find_architecture_record(generated_name(seed)) == first.record,
              "generated-%d by its name is not what seed %d makes", static_cast<int>(seed), static_cast<int>(seed));
    }
    std::set<std::string> texts, shapes_of;
    int first_draw = 0, repaired = 0, drawn_again = 0, fit_least = 200, unsound = 0, most_draws = 0;
    // (what the leanings reach)
    double pitch_lo = 9, pitch_hi = 0, storey_lo = 9, storey_hi = 0, eaves_lo = 9, eaves_hi = 0, glass_lo = 9, glass_hi = 0, bay_lo = 9, bay_hi = 0, radius_lo = 9, radius_hi = 0, cone_lo = 9,
           cone_hi = 0, two_lo = 9, two_hi = 0, dormers_lo = 9, dormers_hi = 0, full_hi = 0, least_lo = 9, least_hi = 0, rise_lo = 9, rise_hi = 0;
    double slim_lo = 9, form_hi = 0, tower_lo = 9, tower_hi = 0, chimneys_lo = 99, chimneys_hi = 0, row_lo = 99, row_hi = 0, pairs_lo = 9, pairs_hi = 0, aside_lo = 9, aside_hi = 0, door_lo = 9,
           door_hi = 0, wall_lo = 9, wall_hi = 0, spire_lo = 9, spire_hi = 0;
    // (how far a record lies from the nearest built-in one, in the numbers that shape a house: the least of the seeds)
    double nearest_lo = 99, nearest_hi = 0;
    int far_from_all = 0;
    std::array<int, 5> plan_leads{};
    std::array<int, 3> shape_leads{};
    std::array<int, 4> roof_leads{}, wall_leads{}, first_addition{};
    for (int seed = 1; seed <= kSeeds; ++seed) {
        const GeneratedArchitecture& g = made[static_cast<std::size_t>(seed - 1)];
        const ArchitectureRecord& r = g.record;
        const ArchitectureRecord::House& h = r.house;
        CHECK(r.name == "generated-" + std::to_string(seed) && !r.note.empty() && r.note.size() < 450, "seed %d: the record is called '%s', its note: %s", seed, r.name.c_str(), r.note.c_str());
        // ---- the rules: it can be built; every house of 200 fits or is refused with a reason, nine in ten fit; the houses
        // keep the rules of houses; halls and modules fit the rectangles of the sample scenes, and the scenes can be built
        const std::string cannot = check_architecture(r);
        CHECK(cannot.empty(), "seed %d: the record cannot be built: %s", seed, cannot.c_str());
        CHECK(g.sound && g.draws >= 1 && g.draws <= 8 && g.repairs >= 0 && g.repairs <= 4, "seed %d: no draw passed the rules (%d draws, %d rounds of repair)", seed, g.draws, g.repairs);
        CHECK((g.draws == 1 && g.repairs == 0) == g.why.empty(), "seed %d: %d draws and %d rounds of repair, and the reason is: %s", seed, g.draws, g.repairs, g.why.c_str());
        const ArchitectureTrial t = try_architecture(r);
        CHECK(t.passes() && t.tried == 200 && t.fit + t.refused == 200 && t.fit * 10 >= 1800 && t.barren == 0 && t.broken.empty() && t.other.empty() && t.fit == g.fit && t.tried == g.tried,
              "seed %d: %d of %d houses fit, %d rectangles take none; %s %s", seed, t.fit, t.tried, t.barren, t.broken.c_str(), t.other.c_str());
        // a door under its storey with the wall its head needs, and half of it to be seen under the eaves (where the
        // storey has room, the whole door under their edge); windows under their storeys and within their bays
        const double hidden = (0.5 + h.pitch) * h.eaves;
        CHECK(h.door_h + 0.25 <= h.storey + 1e-9 && hidden + h.door_h / 2 <= h.storey + 1e-9 && (h.door_h <= 1 || h.door_h <= h.storey - h.pitch * h.eaves + 1e-9),
              "seed %d: a door %s high does not fit under a storey of %s, or under eaves that hide %s of it", seed, architecture_number_text(h.door_h).c_str(),
              architecture_number_text(h.storey).c_str(), architecture_number_text(hidden).c_str());
        CHECK(h.sill + h.window_h + 0.25 <= h.storey + 1e-9 && r.upper.sill + r.upper.window_h + 0.25 <= h.upper + 1e-9 && h.plinth + 0.125 <= h.sill + 1e-9,
              "seed %d: a window %s high over a sill at %s does not fit under a storey of %s, or an upper one under %s", seed, architecture_number_text(h.window_h).c_str(),
              architecture_number_text(h.sill).c_str(), architecture_number_text(h.storey).c_str(), architecture_number_text(h.upper).c_str());
        CHECK(std::max(h.window_w, r.upper.window_w) + 0.25 <= h.bay + 1e-9 && std::max(h.window_w, r.upper.window_w) / 2 + 0.125 <= h.clear + 1e-9 &&
                  (r.dress.shutters < 0.5 || h.window_w + 0.45 <= h.bay + 1e-9),
              "seed %d: a window %s wide does not fit a bay of %s with its shutters", seed, architecture_number_text(h.window_w).c_str(), architecture_number_text(h.bay).c_str());
        // a house of one storey, as shallow as it may be, stands in a rectangle four tiles high with its chimney
        CHECK(h.storey + h.thick + r.main.least * (0.25 + h.pitch / 2) <= 4 + 1e-9 && h.storey + h.thick + r.main.least * (0.25 + h.pitch / 2) + r.chimney.rise + r.chimney.d / 4 <= 4.5 + 1e-9,
              "seed %d: the least house does not stand in a rectangle four tiles high", seed);
        // lengths on the grid: across in sixteenths, pitches and shares in twentieths
        const auto on = [](double v, double steps) { return std::fabs(v * steps - std::round(v * steps)) < 1e-9; };
        CHECK(on(h.eaves, 16) && on(h.bay, 8) && on(h.clear, 16) && on(h.door_w, 16) && on(h.window_w, 16) && on(r.main.width, 4) && on(r.wing.width, 4) && on(r.tower.radius, 8) &&
                  on(r.turret.radius, 16) && on(r.chimney.w, 16) && on(r.dormer.w, 16) && on(r.porch.width, 8) && on(r.annex.width, 4),
              "seed %d: a length across is off its grid", seed);
        CHECK(on(h.pitch, 20) && on(r.tower.pitch, 8) && on(h.storey, 16) && on(h.upper, 16) && on(h.door_h, 16) && on(h.window_h, 16) && on(h.sill, 16) && on(h.plinth, 16) && on(h.thick, 32) &&
                  on(r.chimney.rise, 16) && on(h.full, 20) && on(r.dormer.often, 20) && on(r.tower.round, 20),
              "seed %d: a pitch, a height or a share is off its grid", seed);
        // ---- printed and read back: the same record (and under a name of one's own, a record that builds the same)
        const std::string text = write_record(r);
        {
            Records back, kept;
            std::string error;
            CHECK(read_records(text, back, error) && back.architectures.empty(), "seed %d: the record as it is printed is refused, or is not the generator's own: %s", seed, error.c_str());
            std::string mine = text;
            mine.replace(mine.find(r.name), r.name.size(), "kept " + std::to_string(seed));
            CHECK(read_records(mine, kept, error) && kept.architectures.size() == 1, "seed %d: the record under a name of one's own: %s", seed, error.c_str());
            if (kept.architectures.size() == 1) {
                ArchitectureRecord same = kept.architectures[0];
                same.name = r.name;
                CHECK(same == r && write_record(same) == text, "seed %d: the record read back from its text is another", seed);
                if (seed % 10 == 3) {
                    const int a = register_architecture(r), b = register_architecture(kept.architectures[0]);
                    CHECK(a >= 0 && b >= 0 && a != b, "seed %d: the record and its copy have the numbers %d and %d", seed, a, b);
                    for (int k = 0; k < 6; ++k) {
                        const int w = 5 + k % 4, hh = 5 + k % 3;
                        const Building x = a_house(a, w, hh, static_cast<uint64_t>(k) * 31 + 7), y = a_house(b, w, hh, static_cast<uint64_t>(k) * 31 + 7);
                        std::string why;
                        if (!check_building(x, w + 4, hh + 4, why)) continue;
                        Building sy = settled(y, 3);
                        sy.architecture = a;
                        CHECK(check_building(y, w + 4, hh + 4, why) && settled(x, 3) == sy && differing_pixels(draw_building(x, Tint{}, 3, 0, 0, 16), draw_building(y, Tint{}, 3, 0, 0, 16)) == 0,
                              "seed %d: a house %d x %d is built otherwise in the record read back", seed, w, hh);
                    }
                }
            }
        }
        // ---- what the seeds reach
        ArchitectureRecord unnamed = r;
        unnamed.name.clear(), unnamed.note.clear();
        texts.insert(write_record(unnamed));
        shapes_of.insert(architecture_number_text(h.pitch) + " " + architecture_number_text(h.storey) + " " + architecture_number_text(h.eaves) + " " + architecture_number_text(h.window_w) + " " +
                         architecture_number_text(h.bay));
        first_draw += g.draws == 1 && g.repairs == 0, repaired += g.repairs > 0, drawn_again += g.draws > 1, unsound += !g.sound;
        fit_least = std::min(fit_least, g.fit), most_draws = std::max(most_draws, g.draws);
        const auto reach = [](double v, double& lo, double& hi) { lo = std::min(lo, v), hi = std::max(hi, v); };
        reach(h.pitch, pitch_lo, pitch_hi), reach(h.storey, storey_lo, storey_hi), reach(h.eaves, eaves_lo, eaves_hi), reach(h.window_w * h.window_h, glass_lo, glass_hi);
        reach(h.bay, bay_lo, bay_hi), reach(r.tower.radius, radius_lo, radius_hi), reach(r.tower.pitch, cone_lo, cone_hi), reach(r.weight.storeys[1], two_lo, two_hi);
        reach(r.dormer.often, dormers_lo, dormers_hi), reach(r.main.least, least_lo, least_hi), reach(r.chimney.rise, rise_lo, rise_hi);
        full_hi = std::max(full_hi, h.full);
        slim_lo = std::min(slim_lo, h.window_w), form_hi = std::max(form_hi, h.window_h);
        reach(r.tower.rise, tower_lo, tower_hi), reach(r.chimney.most, chimneys_lo, chimneys_hi), reach(r.dormer.most, row_lo, row_hi), reach(h.pairs, pairs_lo, pairs_hi);
        reach(r.weight.front[1], aside_lo, aside_hi), reach(h.door_w, door_lo, door_hi), reach(r.rampart.tall, wall_lo, wall_hi), reach(r.rampart.pitch, spire_lo, spire_hi);
        {
            // far from every built-in architecture: in one of the pitch, the storey, the eaves and the size of a window
            // at the least it is half as much again, or a third less, than each of them
            double nearest = 99;
            for (const ArchitectureRecord& b : builtin_architectures()) {
                const auto ratio = [](double x, double y) { return std::max(x, y) / std::max(1e-9, std::min(x, y)); };
                const double d = std::max({ratio(h.pitch, b.house.pitch), ratio(h.storey, b.house.storey), ratio(h.eaves + 0.125, b.house.eaves + 0.125),
                                           ratio(h.window_w * h.window_h, b.house.window_w * b.house.window_h)});
                nearest = std::min(nearest, d);
            }
            reach(nearest, nearest_lo, nearest_hi);
            far_from_all += nearest >= 1.5;
        }
        const auto leader = [](const double* w, std::size_t n) { return static_cast<std::size_t>(std::max_element(w, w + n) - w); };
        ++plan_leads[leader(r.weight.plan.data(), 5)], ++shape_leads[leader(r.weight.shape.data(), 3)], ++roof_leads[leader(r.weight.roof.data(), 4)], ++wall_leads[leader(r.weight.wall.data(), 4)];
        const double often[4] = {r.behind.often, r.annex.often, r.porch.often, r.turret.often};
        ++first_addition[leader(often, 4)];
        // the weights lean: one plan, roof shape, roofing and wall leads with half the houses or more
        CHECK(*std::max_element(r.weight.plan.begin(), r.weight.plan.end()) >= 0.5 && *std::max_element(r.weight.shape.begin(), r.weight.shape.end()) >= 0.6 &&
                  *std::max_element(r.weight.roof.begin(), r.weight.roof.end()) >= 0.6 && *std::max_element(r.weight.wall.begin(), r.weight.wall.end()) >= 0.55,
              "seed %d: its weights do not lean toward one plan, roof shape, roofing and wall", seed);
    }
    if (sgtest::print_mode())
        std::printf("%d seeds: %d kept at the first draw, %d repaired, %d drawn again (%d draws at the most), %d not sound; the fewest houses that fit: %d of 200; %zu different records, %zu "
                    "different in pitch, storey, eaves, window and bay\n  pitch %.2f to %.2f, storey %.4f to %.4f, eaves %.4f to %.4f, window %.3f to %.3f, bay %.3f to %.3f, tower radius %.3f to "
                    "%.3f, cone %.2f to %.2f, two storeys %.2f to %.2f, least depth %.3f to %.3f, chimney rise %.4f to %.4f\n  plans lead %d %d %d %d %d, shapes %d %d %d, roofings %d %d %d %d, "
                    "walls %d %d %d %d, additions %d %d %d %d\n  dormers %.2f to %.2f, full bays up to %.2f; windows from %.4f wide, up to %.4f high; towers rise %.3f to %.3f; chimneys %g to %g, "
                    "dormers in a row %g to %g; pairs %.2f to %.2f, doors aside %.2f to %.2f, doors %.4f to %.4f wide; town walls %.3f to %.3f high, their towers under roofs of %.3f to %.3f\n  "
                    "from the nearest built-in architecture: %.2f to %.2f times in the pitch, the storey, the eaves or the window; %d of %d seeds half as much again at the least\n",
                    kSeeds, first_draw, repaired, drawn_again, most_draws, unsound, fit_least, texts.size(), shapes_of.size(), pitch_lo, pitch_hi, storey_lo, storey_hi, eaves_lo, eaves_hi, glass_lo,
                    glass_hi, bay_lo, bay_hi, radius_lo, radius_hi, cone_lo, cone_hi, two_lo, two_hi, least_lo, least_hi, rise_lo, rise_hi, plan_leads[0], plan_leads[1], plan_leads[2], plan_leads[3],
                    plan_leads[4], shape_leads[0], shape_leads[1], shape_leads[2], roof_leads[0], roof_leads[1], roof_leads[2], roof_leads[3], wall_leads[0], wall_leads[1], wall_leads[2],
                    wall_leads[3], first_addition[0], first_addition[1], first_addition[2], first_addition[3], dormers_lo, dormers_hi, full_hi, slim_lo, form_hi, tower_lo, tower_hi, chimneys_lo,
                    chimneys_hi, row_lo, row_hi, pairs_lo, pairs_hi, aside_lo, aside_hi, door_lo, door_hi, wall_lo, wall_hi, spire_lo, spire_hi, nearest_lo, nearest_hi, far_from_all, kSeeds);
    // ---- a hundred seeds, a hundred architectures; most kept as they were first drawn
    CHECK(texts.size() == kSeeds && shapes_of.size() >= kSeeds * 9 / 10, "%zu different records of %d seeds, %zu different in pitch, storey, eaves, window and bay", texts.size(), kSeeds,
          shapes_of.size());
    CHECK(unsound == 0 && first_draw * 2 >= kSeeds && fit_least >= 180, "%d of %d seeds kept at the first draw, %d not sound, the fewest houses that fit %d of 200", first_draw, kSeeds, unsound,
          fit_least);
    // ---- the leanings cover their ranges, extremes included: roofs nearly flat and very steep, storeys low and very tall,
    // eaves none and far out, windows from slits to large panes, close together and far apart, towers from stubs to tall
    // ones, stout and thin, under low caps and tall spires, one storey and two, one chimney or six, dormers everywhere
    // and nowhere, alone or twelve in a row, every bay full somewhere, pairs kept out and let stand, doors in the middle
    // and to one side, town walls low and as high as their shadow lets them be
    CHECK(pitch_lo <= 0.2 && pitch_hi >= 2.75, "the pitches of the roofs go from %.2f to %.2f", pitch_lo, pitch_hi);
    CHECK(storey_lo <= 1.625 && storey_hi >= 3.0, "the storeys go from %.4f to %.4f", storey_lo, storey_hi);
    CHECK(eaves_lo <= 0 && eaves_hi >= 0.625, "the eaves go from %.4f to %.4f", eaves_lo, eaves_hi);
    CHECK(glass_lo <= 0.1 && glass_hi >= 3.0 && slim_lo <= 0.25 && form_hi >= 2.25, "the windows go from %.3f to %.3f square metres, from %.4f wide, up to %.4f high", glass_lo, glass_hi, slim_lo,
          form_hi);
    CHECK(bay_lo <= 0.75 && bay_hi >= 2.5 && door_lo <= 0.625 && door_hi >= 1.75, "the bays go from %.3f to %.3f, the doors from %.4f to %.4f wide", bay_lo, bay_hi, door_lo, door_hi);
    CHECK(radius_lo <= 0.625 && radius_hi >= 1.75 && cone_lo <= 0.5 && cone_hi >= 5.0 && tower_lo <= 0.25 && tower_hi >= 4.0,
          "the towers go from a radius of %.3f to %.3f, their cones from a pitch of %.2f to %.2f, their rise from %.3f to %.3f", radius_lo, radius_hi, cone_lo, cone_hi, tower_lo, tower_hi);
    CHECK(two_lo <= 0.15 && two_hi >= 0.85 && dormers_lo <= 0.05 && dormers_hi >= 0.95 && full_hi >= 0.9, "two storeys from %.2f to %.2f of the houses, dormers from %.2f to %.2f, full bays up to %.2f",
          two_lo, two_hi, dormers_lo, dormers_hi, full_hi);
    CHECK(least_lo <= 1.25 && least_hi >= 3.0 && rise_lo <= 0.25 && rise_hi >= 2.0, "the least depth of a house goes from %.3f to %.3f, the rise of a chimney from %.4f to %.4f", least_lo, least_hi,
          rise_lo, rise_hi);
    CHECK(chimneys_lo == 1 && chimneys_hi == 6 && row_lo == 1 && row_hi == 12 && pairs_lo <= 0.05 && pairs_hi >= 0.95 && aside_lo <= 0.05 && aside_hi >= 0.95,
          "chimneys from %g to %g, dormers in a row from %g to %g, pairs from %.2f to %.2f, doors to one side from %.2f to %.2f", chimneys_lo, chimneys_hi, row_lo, row_hi, pairs_lo, pairs_hi,
          aside_lo, aside_hi);
    CHECK(wall_lo <= 2.5 && wall_hi >= 4.25 && spire_lo <= 0.5 && spire_hi >= 3.0, "town walls from %.3f to %.3f high, the roofs of their towers from a pitch of %.3f to %.3f", wall_lo, wall_hi, spire_lo,
          spire_hi);
    // a seed can land far from every built-in architecture: most do (half as much again, or a third less, in the pitch,
    // the storey, the eaves or the size of a window than the nearest of them), and some lie several times as far
    CHECK(far_from_all * 10 >= kSeeds * 8 && nearest_hi >= 4.0, "%d of %d seeds are far from every built-in architecture; the nearest lies %.2f times away, the furthest %.2f", far_from_all, kSeeds,
          nearest_lo, nearest_hi);
    // every plan, roof shape, roofing and wall leads somewhere, and every kind of addition comes first somewhere
    CHECK(*std::min_element(plan_leads.begin(), plan_leads.end()) >= 5 && *std::min_element(shape_leads.begin(), shape_leads.end()) >= 15 &&
              *std::min_element(roof_leads.begin(), roof_leads.end()) >= 10 && *std::min_element(wall_leads.begin(), wall_leads.end()) >= 10 &&
              *std::min_element(first_addition.begin(), first_addition.end()) >= 5,
          "of %d seeds, the plans lead %d %d %d %d %d times, the roof shapes %d %d %d, the roofings %d %d %d %d, the walls %d %d %d %d, the additions %d %d %d %d", kSeeds, plan_leads[0],
          plan_leads[1], plan_leads[2], plan_leads[3], plan_leads[4], shape_leads[0], shape_leads[1], shape_leads[2], roof_leads[0], roof_leads[1], roof_leads[2], roof_leads[3], wall_leads[0],
          wall_leads[1], wall_leads[2], wall_leads[3], first_addition[0], first_addition[1], first_addition[2], first_addition[3]);
    // ---- a record is repaired, or drawn again, only when its trial fails. With a trial that fails what is steep (as if
    // no roof of a pitch above 1.2 stayed on the screen), the seeds whose roofs are steeper are calmed toward the classic
    // numbers, a round at a time, until they pass: the same draws worked out again, their weights and their dress as
    // they were; the other seeds are kept as they were first drawn. With a trial that fails everything, the classic
    // proportions are kept with the seed's weights, and the record says that it is not sound.
    {
        const char* const kNoSteep = "this trial lets no roof be steeper than 1.2";
        const auto no_steep = [&](const ArchitectureRecord& r, ArchitectureTrial& t) {
            t = try_architecture(r, 20);
            return r.house.pitch > 1.2 ? std::string(kNoSteep) : t.why();
        };
        int calmed = 0, kept = 0, most_rounds = 0;
        for (uint64_t seed = 1; seed <= 30; ++seed) {
            const GeneratedArchitecture& real = made[seed - 1];
            if (real.draws != 1 || real.repairs != 0) continue;
            const GeneratedArchitecture g = generate_architecture_tried(seed, no_steep);
            const ArchitectureRecord& a = real.record;
            const ArchitectureRecord& b = g.record;
            if (a.house.pitch <= 1.2) {
                ++kept;
                CHECK(b == a && g.draws == 1 && g.repairs == 0 && g.why.empty() && g.sound, "seed %d passes its trial and is not kept as it was drawn (%d draws, %d rounds of repair): %s",
                      static_cast<int>(seed), g.draws, g.repairs, g.why.c_str());
                continue;
            }
            ++calmed, most_rounds = std::max(most_rounds, g.repairs);
            CHECK(g.sound && g.draws == 1 && g.repairs >= 1 && g.repairs <= 4 && g.why == kNoSteep && b.house.pitch <= 1.2 && b.house.pitch >= ArchitectureRecord{}.house.pitch - 1e-9,
                  "seed %d (pitch %s) fails its trial: %d draws, %d rounds of repair, pitch %s; %s", static_cast<int>(seed), architecture_number_text(a.house.pitch).c_str(), g.draws, g.repairs,
                  architecture_number_text(b.house.pitch).c_str(), g.why.c_str());
            CHECK(b.name == a.name && b.weight == a.weight && b.dress == a.dress && b.parts == a.parts && b.house.pairs == a.house.pairs && b.house.full == a.house.full &&
                      b.dormer.most == a.dormer.most && b.chimney.most == a.chimney.most && check_architecture(b).empty(),
                  "seed %d repaired is not the same draws worked out again", static_cast<int>(seed));
        }
        CHECK(calmed >= 5 && kept >= 5 && most_rounds >= 2, "of 30 seeds, %d were calmed (%d rounds at the most) and %d kept as drawn", calmed, most_rounds, kept);
        const GeneratedArchitecture none = generate_architecture_tried(7, [](const ArchitectureRecord&, ArchitectureTrial& t) {
            t = ArchitectureTrial{};
            return std::string("nothing passes this trial");
        });
        const ArchitectureRecord classic;
        CHECK(!none.sound && none.draws == 8 && none.repairs == 4 && none.why == "nothing passes this trial" && none.record.name == "generated-7" && none.record.house == classic.house &&
                  none.record.main == classic.main && none.record.tower == classic.tower && none.record.rampart == classic.rampart && none.record.weight.roof == made[6].record.weight.roof &&
                  none.record.weight.wall == made[6].record.weight.wall && none.record.weight.plan == made[6].record.weight.plan && check_architecture(none.record).empty(),
              "a seed whose every draw fails its trial does not keep the classic proportions with its own weights (%d draws, %d rounds, sound %d)", none.draws, none.repairs, none.sound ? 1 : 0);
    }
    // another seed, far away, and the seed that a map has: records all the same
    for (const uint64_t seed : {uint64_t{123456789}, uint64_t{1} << 40, uint64_t{0}}) {
        const ArchitectureRecord& r = generated_architecture(seed);
        CHECK(r.name == generated_name(seed) && check_architecture(r).empty() && generated_architecture_info(seed).sound, "the seed %llu makes '%s'", static_cast<unsigned long long>(seed),
              r.name.c_str());
    }
}
