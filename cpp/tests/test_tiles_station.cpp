// Tile generator checks for the objects of a station (see objects.hpp), the machine in the look of the station, the
// station's yard, and the follow-ups of round 14b. They run in the suites of the objects (test_tiles_objects.cpp and
// test_tiles_machines.cpp check every kind in general; these the station's in particular):
//  * objects_kinds: the console (1 x 1 to 3 x 1, small or large), the rack (1 x 1 to 4 x 1), the antenna and the coil
//    (1 x 1 or 2 x 1: a tile is two metres back; other sizes refused with the reason) with all their choices, each of
//    which changes the picture; a machine is of
//    the works unless its map says station, and one of the station has a core; the banks of a rack are as wide as their
//    doors have room for where the rule has orbits there (rule 30 on a rack of 4 tiles: 7), their generations an orbit
//    of the rule on a ring, a period of 2, 4 or 8; the mast stands 4.5 to 5 m, its shadow from its reach within
//    building_reach
//  * objects_loop: a rack, an antenna, a coil and a machine of the station move by day and at dusk: frame 8 is frame 0
//    (and 16, and -8), each changes over the loop; the banks of a rack scroll (row k + 1 of frame f is row k of frame
//    f + 1, in the bank and in the pixels at 16); the core's automaton has settled (every cell moves on a state at every
//    step); an object that does not move (a console, a machine of the works) has one frame
//  * objects_motifs: over many seeds and every frame, no row of a bank (and no row of a rack, all its banks together)
//    shows exactly two lit lights, in the plan and in the pixels at 16; a console shows one screen or three and more,
//    and no row of its keys exactly two lit; an antenna shows one light; the ring of a coil shows no dark middle; a
//    core is a slot or a band on the middle, never round; at 16 pixels at dusk no row of a machine of the station
//    shows exactly two lit marks; no machine of the station shows a pair of round things side by side
//  * objects_symmetry: machines of the station are their own mirror images (volumes, cells, the core on the middle, the
//    solid pixels at 16), and differ from seed to seed
//  * objects_maps: a map with consoles, racks, antennas, coils and machines of the station reads from text and writes
//    back as the same map; refusals name their reason and their line; the station's yard: every console, rack, coil and
//    machine met by one conduit that runs on into it, none on the decks, the pit or its walk, none before the door of a
//    module; baked, the station is the station drawn whole; a pipe or a conduit that runs on into an object meets it
//    exactly (in the works, the station and a yard of every kind that takes lines, from every side, at 32, 24 and 16:
//    the line's pixels at the edge of its tile, the object's just across it, no ground between; along the edge the
//    body of the inlet covers just the pixels the body of the line covers, and its shadow falls only where the line's
//    does: lines and objects are seen in one view); a puff of steam behind a solid nearer than it is hidden there, one
//    in front of it is not
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../src/tiles/objects_internal.hpp"
#include "check.hpp"
#include "spritegen/palette.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;
using building_detail::MachinePlan;
using building_detail::Round;

namespace {

int alpha(uint32_t c) { return static_cast<int>(c >> 24); }

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

Building make(const char* kind, int w, int h, uint64_t seed, std::initializer_list<std::pair<const char*, const char*>> choices = {}) {
    Building b;
    b.kind = kind;
    b.w = w, b.h = h;
    b.seed = seed;
    for (const auto& [key, value] : choices)
        for (const BuildingChoice& c : object_choices(kind))
            if (std::string(c.key) == key)
                for (std::size_t v = 0; v < c.values.size(); ++v)
                    if (std::string(c.values[v]) == value) *object_choice(b, key) = static_cast<int>(v);
    return b;
}

// The colours that glow in a world: the inks of light (and of a bulb) from tone `from` up.
std::set<uint32_t> lit_colours(const Tint& tint, int from) {
    const Inks inks = building_detail::building_inks(tint);
    std::set<uint32_t> out;
    for (const uint8_t r : {building_detail::kCyan, building_detail::kAmber, building_detail::kLime, building_detail::kCrimson, building_detail::kBulb})
        for (int t = from; t < kTones; ++t) out.insert(inks.ramps[r][static_cast<std::size_t>(t)]);
    return out;
}

// Runs of lit pixels along a row of a picture (pixels of `lit`), between x0 and x1.
int lit_runs(const Image& img, int y, int x0, int x1, const std::set<uint32_t>& lit) {
    int runs = 0;
    bool in = false;
    for (int x = x0; x < x1; ++x) {
        const bool on = lit.count(img.get(x, y)) != 0;
        runs += on && !in;
        in = on;
    }
    return runs;
}

const Tint kDay{0, 3, 0};
const Tint kDusk{find_biome("twilight"), 3, 0};

// A yard of every kind that takes lines, fed from every side: a map to read, write and bake.
const char* const kYard =
    "view top\n"
    "biome temperate\n"
    "seed 5\n"
    "style classic\n"
    "details 0\n"
    "object console 1 2 2 1 screens row shows grid light lime make dark\n"
    "object rack 5 2 3 1 rule 110 doors mesh\n"
    "object antenna 10 1 2 1 make mast paint bands\n"
    "object coil 14 1 2 1 arcs white\n"
    "object machine 18 1 2 1 make station body upright\n"
    "object console 1 8 1 1 screens wide shows trace\n"
    "object machine 6 8 3 1 make station body lying paint ochre\n"
    "object rack 12 7 2 1 seed 4\n"
    "object coil 17 7\n"
    "layer station\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "1111111111111111111111\n"
    "lines conduit\n"
    "......#..............\n"
    "......#.....##......#\n"
    "....................#\n"
    ".#..................#\n"
    "##...................\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    "..####......#....#...\n"
    "............#....#...\n";

}  // namespace

TEST_SUITE(objects_kinds) {
    // the kinds of the station, their sizes and refusals
    const struct {
        const char* name;
        int w, h, min_w, min_h, max_w, max_h;
    } sizes[] = {{"console", 2, 1, 1, 1, 3, 1}, {"rack", 2, 1, 1, 1, 4, 1}, {"antenna", 1, 1, 1, 1, 2, 1}, {"coil", 1, 1, 1, 1, 2, 1}};
    for (const auto& k : sizes) {
        const ObjectKind* kind = find_object_kind(k.name);
        CHECK(kind && kind->w == k.w && kind->h == k.h && kind->min_w == k.min_w && kind->min_h == k.min_h && kind->max_w == k.max_w && kind->max_h == k.max_h,
              "the %s has other sizes", k.name);
    }
    // an antenna and a coil stand on 1 x 1 or 2 x 1 tiles (two tiles of a metre across and two back are a square of ground)
    for (const char* square : {"antenna", "coil"}) {
        std::string why;
        CHECK(!check_object(make(square, 2, 2, 1), 8, 8, why) && has(why, "is 2 x 2 tiles; ") && has(why, " is 1 x 1 to 2 x 1 tiles"), "the %s of 2 x 2 is not refused so: %s", square,
              why.c_str());
        CHECK(!check_object(make(square, 1, 2, 1), 8, 8, why) && has(why, "is 1 x 2 tiles"), "the %s of 1 x 2 is not refused so: %s", square, why.c_str());
        CHECK(check_object(make(square, 2, 1, 1), 8, 8, why) && check_object(make(square, 1, 1, 1), 8, 8, why), "the square %s is refused: %s", square, why.c_str());
    }
    // every value of every choice of the new kinds changes the picture (at 32, by day and at dusk; the rack's rule at
    // 16 too, where its lights are single pixels)
    for (const char* kind : {"console", "rack", "antenna", "coil", "machine"}) {
        for (const BuildingChoice& c : object_choices(kind)) {
            std::set<uint64_t> looks;
            for (std::size_t v = 0; v < c.values.size(); ++v) {
                Building b = make(kind, std::string(kind) == "antenna" || std::string(kind) == "coil" ? 2 : 3, 1, 21);
                if (std::string(kind) == "machine") *object_choice(b, "make") = 1;  // (the station's look; its make turns below)
                *object_choice(b, c.key) = static_cast<int>(v);
                looks.insert(image_hash(draw_object(b, kDusk, 3, 1, 0, 32)) ^ image_hash(draw_object(b, kDay, 3, 1, 0, 16)));
            }
            CHECK(looks.size() == c.values.size(), "the %s's %s: %zu of %zu values look different", kind, c.key, looks.size(), c.values.size());
        }
    }
    // a machine is of the works unless its map says station (its seed does not choose: a machine keeps its look); one of
    // the station has a core on its body's face
    int cores = 0, stations = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        Building b = make("machine", 1 + static_cast<int>(seed % 4), 1 + static_cast<int>(seed % 2), seed * 31);
        const Building works = settled_object(b, 1);
        CHECK(object_choice(works, "make") == 0 && !building_detail::plan_machine(works).station, "a machine left to its seed (%d) is not of the works", static_cast<int>(seed));
        *object_choice(b, "make") = 1;
        const MachinePlan p = building_detail::plan_machine(settled_object(b, 1));
        ++stations;
        cores += p.station && p.core_face == 0 && p.valve_face < 0;
    }
    CHECK(cores * 10 >= stations * 9, "of %d machines of the station %d have a core (and no valve)", stations, cores);
    // the banks of a rack: as wide as the room of a door where the rule has orbits there, an orbit of the rule on a ring
    std::map<std::pair<int, int>, int> widths;
    int broken = 0;
    for (const int w : {1, 2, 3, 4})
        for (const char* rule : {"30", "110"})
            for (uint64_t seed = 1; seed <= 12; ++seed) {
                const Building b = settled_object(make("rack", w, 1, seed * 977, {{"rule", rule}}), 1);
                const building_detail::RackBank k = building_detail::rack_bank(b);
                widths[std::make_pair(w, std::stoi(rule))] = k.width;
                bool ok = k.width <= k.room && static_cast<int>(k.gens.size()) == building_detail::rack_cabinets(w) && (k.period == 2 || k.period == 4 || k.period == 8);
                for (const auto& orbit : k.gens) {
                    ok = ok && 8 % static_cast<int>(orbit.size()) == 0 && orbit.size() > 1;
                    for (std::size_t g = 0; g < orbit.size() && ok; ++g)
                        ok = static_cast<int>(orbit[g].size()) == k.width && elementary_step(orbit[g], k.rule) == orbit[(g + 1) % orbit.size()];
                }
                if (!ok && ++broken <= 6) CHECK(false, "a rack of %d tiles, rule %s, seed %d: a bank of %d (room %d), period %d, not an orbit of its rule", w, rule, static_cast<int>(seed), k.width, k.room, k.period);
            }
    CHECK(broken == 0, "%d racks with banks that are not orbits of their rule", broken);
    const int w4_30 = widths[std::make_pair(4, 30)], w4_110 = widths[std::make_pair(4, 110)], w2_30 = widths[std::make_pair(2, 30)], w1_110 = widths[std::make_pair(1, 110)];
    CHECK(w4_30 == 7 && w4_110 == 4 && w2_30 == 4 && w1_110 == 4, "the banks are %d, %d, %d, %d wide (rule 30 on 4 tiles, 110 on 4, 30 on 2, 110 on 1)", w4_30, w4_110, w2_30,
          w1_110);
    // the mast: 4.5 to 5 m, so that its shadow from the top of its reach falls within building_reach
    {
        const Building mast = settled_object(make("antenna", 2, 1, 3, {{"make", "mast"}}), 1);
        const int high = building_detail::object_def("antenna")->height(building_detail::scale_of(32), mast);
        CHECK(high >= 144 && high <= object_reach("antenna", 32) && 0.4 * object_reach("antenna", 32) <= building_reach(32),
              "the mast stands %d pixels high at 32, its reach %d", high, object_reach("antenna", 32));
    }
}

TEST_SUITE(objects_loop) {
    // what moves, by day and at dusk: frame f + 8 is frame f, and the loop changes
    const struct {
        Building b;
        std::size_t least;  // different frames at least
    } movers[] = {{make("rack", 3, 1, 5, {{"rule", "30"}}), 4},       {make("rack", 4, 1, 6, {{"rule", "110"}}), 2},
                  {make("rack", 1, 1, 7, {{"rule", "110"}}), 2},      {make("antenna", 2, 1, 8, {{"make", "mast"}}), 2},
                  {make("antenna", 1, 1, 9, {{"make", "whip"}}), 2},  {make("coil", 1, 1, 10), 6},
                  {make("coil", 2, 1, 11), 6},                        {make("machine", 2, 1, 12, {{"make", "station"}, {"body", "box"}}), 8},
                  {make("machine", 3, 1, 13, {{"make", "station"}, {"body", "lying"}}), 8}};
    for (const auto& m : movers)
        for (const Tint& world : {kDay, kDusk})
            for (const int T : tile_sizes()) {
                const std::string what = m.b.kind + " " + std::to_string(m.b.w) + "x" + std::to_string(m.b.h) + " at " + std::to_string(T);
                CHECK(object_moves(m.b, world, 2) && object_frames({m.b}, world, 2) == kSmokeFrames, "%s: it does not move", what.c_str());
                std::set<uint64_t> looks;
                int off_loop = 0;
                for (int f = 0; f < kSmokeFrames; ++f) {
                    const Image one = draw_object(m.b, world, 2, 1, f, T);
                    looks.insert(image_hash(one));
                    off_loop += draw_object(m.b, world, 2, 1, f + kSmokeFrames, T).rgba != one.rgba || draw_object(m.b, world, 2, 1, f - kSmokeFrames, T).rgba != one.rgba;
                }
                CHECK(off_loop == 0, "%s: %d frames are not those %d later or earlier", what.c_str(), off_loop, kSmokeFrames);
                CHECK(looks.size() >= m.least, "%s: %zu different frames in the loop (%zu at least)", what.c_str(), looks.size(), m.least);
            }
    // the banks scroll: row k + 1 of frame f is row k of frame f + 1, in the bank and in the pixels at 16
    for (const int w : {1, 2, 3, 4})
        for (const char* rule : {"30", "110"}) {
            const Building b = settled_object(make("rack", w, 1, 40 + static_cast<uint64_t>(w), {{"rule", rule}}), 1);
            const building_detail::RackBank k = building_detail::rack_bank(b);
            int off = 0;
            for (int c = 0; c < k.cabinets; ++c)
                for (int f = 0; f < kSmokeFrames; ++f)
                    for (int row = 0; row + 1 < building_detail::kBankRows; ++row)
                        for (int i = 0; i < k.width; ++i) off += k.lit(c, row + 1, i, f) != k.lit(c, row, i, f + 1);
            const Scale S = building_detail::scale_of(16);
            const building_detail::RackPixels q = building_detail::rack_pixels(S, b);
            const int M = object_reach("rack", 16);
            int pixels = 0;
            for (int f = 0; f < kSmokeFrames; ++f) {
                const Image now = draw_object(b, kDusk, 1, 0, f, 16), next = draw_object(b, kDusk, 1, 0, f + 1, 16);
                for (int c = 0; c < q.n; ++c)
                    for (int row = 0; row + 1 < building_detail::kBankRows; ++row)
                        for (int i = 0; i < k.width; ++i) {
                            const int x = M + q.bx0[static_cast<std::size_t>(c)] + i * q.px, y = M + q.by0 + row * q.py;
                            pixels += now.get(x, y + q.py) != next.get(x, y);
                        }
            }
            CHECK(off == 0 && pixels == 0, "a rack of %d tiles, rule %s: its banks do not scroll a row a frame (%d lights, %d pixels off)", w, rule, off, pixels);
        }
    // the core's automaton has settled: every cell moves on a state at every step
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        bool settled = false;
        const Grid g = building_detail::core_waves(seed * 7919, &settled);
        const Grid next = cyclic(g, kSmokeFrames, 1, true, 1);
        int stuck = 0;
        for (std::size_t i = 0; i < g.v.size(); ++i) stuck += next.v[i] != (g.v[i] + 1) % kSmokeFrames;
        CHECK(settled && stuck == 0, "the core of seed %d: settled %d, %d cells that do not move on", static_cast<int>(seed), settled, stuck);
    }
    // what does not move has one frame
    for (const Building& still : {make("console", 2, 1, 3), make("console", 3, 1, 4, {{"screens", "row"}, {"size", "large"}}), make("machine", 2, 1, 5)}) {
        CHECK(object_frames({still}, kDusk, 2) == 1 && object_frames({still}, kDay, 2) == 1, "a %s moves", still.kind.c_str());
        CHECK(draw_object(still, kDusk, 2, 1, 5).rgba == draw_object(still, kDusk, 2, 1, 0).rgba, "a %s is not the same in every frame", still.kind.c_str());
    }
}

TEST_SUITE(objects_motifs) {
    // racks: no row of a bank, nor of the rack (all its banks together), shows exactly two lit lights, in every frame;
    // in the plan, and in the pixels at 16 (at dusk, where they are brightest)
    const std::set<uint32_t> lit = lit_colours(kDusk, 6);
    int racks = 0, pairs = 0, pixel_pairs = 0;
    for (const int w : {1, 2, 3, 4})
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            const Building b = settled_object(make("rack", w, 1, seed * 131 + static_cast<uint64_t>(w)), 1);
            const building_detail::RackBank k = building_detail::rack_bank(b);
            ++racks;
            for (int f = 0; f < kSmokeFrames; ++f)
                for (int row = 0; row < building_detail::kBankRows; ++row) {
                    int all = 0;
                    for (int c = 0; c < k.cabinets; ++c) {
                        int one = 0;
                        for (int i = 0; i < k.width; ++i) one += k.lit(c, row, i, f);
                        pairs += one == 2;
                        all += one;
                    }
                    pairs += all == 2;
                }
            if (seed > 5) continue;
            const building_detail::RackPixels q = building_detail::rack_pixels(building_detail::scale_of(16), b);
            const int M = object_reach("rack", 16);
            for (int f = 0; f < kSmokeFrames; ++f) {
                const Image img = draw_object(b, kDusk, 1, 0, f, 16);
                for (int row = 0; row < building_detail::kBankRows; ++row) pixel_pairs += lit_runs(img, M + q.by0 + row * q.py, 0, img.width, lit) == 2;
            }
        }
    CHECK(pairs == 0 && pixel_pairs == 0, "of %d racks, %d rows of banks with two lit lights in the plan, %d in the pixels at 16", racks, pairs, pixel_pairs);
    // consoles: one screen or three and more; no row of keys with exactly two lit (in the plan, and in the pixels at 16)
    int consoles = 0, screens_off = 0, keys_off = 0, key_pixels = 0;
    for (int w = 1; w <= 3; ++w)
        for (int size = 0; size <= 1; ++size)
            for (uint64_t seed = 1; seed <= 12; ++seed) {
                const Building b = settled_object(make("console", w, 1, seed * 101 + static_cast<uint64_t>(w * 10 + size), {{"size", size ? "large" : "small"}}), 1);
                ++consoles;
                for (const int T : tile_sizes()) {
                    const Scale S = building_detail::scale_of(T);
                    const std::size_t n = building_detail::console_screens(S, b).size();
                    screens_off += n == 2 || n == 0;
                    for (const std::vector<uint8_t>& row : building_detail::console_keys(S, b)) {
                        int on = 0;
                        for (const uint8_t k : row) on += k;
                        keys_off += on == 2;
                    }
                }
                // at 16, under the screens: no pixel row of the keys with exactly two lit
                const Image img = draw_object(b, kDusk, 1, 0, 0, 16);
                const int M = object_reach("console", 16);
                const auto [k0, k1] = building_detail::console_key_rows(building_detail::scale_of(16), b);
                for (int y = k0; y <= k1; ++y) key_pixels += lit_runs(img, M + y, 0, img.width, lit) == 2;
            }
    CHECK(screens_off == 0 && keys_off == 0 && key_pixels == 0, "of %d consoles, %d show two screens (or none), %d rows of keys two lit, %d rows of pixels two lit at 16", consoles,
          screens_off, keys_off, key_pixels);
    // antennas: one light, in every frame
    int antennas = 0, lights_off = 0;
    for (const char* kind : {"mast", "whip", "array"})
        for (const int w : {1, 2})
            for (uint64_t seed = 1; seed <= 4; ++seed) {
                const Building b = settled_object(make("antenna", w, 1, seed * 17 + static_cast<uint64_t>(w), {{"make", kind}}), 1);
                ++antennas;
                for (const int T : tile_sizes()) {
                    const std::vector<Round> r = building_detail::round_things(building_detail::scale_of(T), b, 0);
                    lights_off += r.size() != 1 || r[0].what != Round::lamp;
                    // in the pixels: the lit light is one mark, when it is lit (frame 0)
                    const Image img = draw_object(b, kDusk, 1, 0, 0, T);
                    int rows_lit = 0, runs = 0;
                    for (int y = 0; y < img.height; ++y) {
                        const int n = lit_runs(img, y, 0, img.width, lit);
                        rows_lit += n > 0;
                        runs = std::max(runs, n);
                    }
                    lights_off += runs != 1 || rows_lit < 1 || rows_lit > 2;
                }
            }
    CHECK(lights_off == 0, "of %d antennas, %d show other than one light", antennas, lights_off);
    // coils: the ring shows no dark middle: the middle of its top is as light as the ring round it, or lighter
    int dark = 0;
    for (const int w : {1, 2})
        for (const char* base : {"box", "drum"})
            for (const int T : tile_sizes()) {
                const Building b = settled_object(make("coil", w, 1, 3 + static_cast<uint64_t>(w), {{"base", base}}), 1);
                const std::vector<Round> r = building_detail::round_things(building_detail::scale_of(T), b, 0);
                if (r.size() != 1 || r[0].what != Round::top || !r[0].plain) {
                    CHECK(false, "a coil at %d does not say its ring is plain", T);
                    continue;
                }
                const Image img = draw_object(b, kDay, 1, 0, 3, T);
                const int M = object_reach("coil", T);
                // the top of the ring on the screen: an ellipse round the middle of its top (a level ring shows half as
                // deep as it is wide), some two thirds of its edge
                const double cx = r[0].x, cy = r[0].y, R = r[0].r * 0.6, Ry = r[0].ry * 0.6, squash = r[0].r / r[0].ry;
                double ring = 0, middle = 0;
                int nr = 0, nm = 0;
                for (int y = static_cast<int>(cy - Ry) - 1; y <= static_cast<int>(cy + Ry) + 1; ++y)
                    for (int x = static_cast<int>(cx - R) - 1; x <= static_cast<int>(cx + R) + 1; ++x) {
                        const uint32_t c = img.get(x + M, y + M);
                        if (alpha(c) != 255) continue;
                        const double d = std::hypot(x + 0.5 - cx, (y + 0.5 - cy) * squash), L = rgba_to_oklab(c).L;
                        if (d < R * 0.3) middle += L, ++nm;
                        else if (d > R * 0.5 && d < R) ring += L, ++nr;
                    }
                if (nm && nr && middle / nm < ring / nr - 0.04) {
                    ++dark;
                    CHECK(false, "a coil %d x 1 (%s) at %d: the middle of its ring (%.2f) is darker than the ring (%.2f)", w, base, T, middle / nm, ring / nr);
                }
            }
    CHECK(dark == 0, "%d rings with a dark middle", dark);
    // machines of the station: a core is a slot or a band on the middle, never round; at 16 at dusk no row of pixels shows
    // exactly two lit marks; no pair of round things side by side
    const auto eye = [](const Round& r) { return r.what == Round::wheel || r.what == Round::lamp || r.what == Round::hatch || !r.plain; };
    int machines = 0, round_cores = 0, twos = 0, round_pairs = 0;
    for (int w = 1; w <= 4; ++w)
        for (int h = 1; h <= 2; ++h)
            for (uint64_t seed = 1; seed <= 10; ++seed) {
                const Building b = settled_object(make("machine", w, h, seed * 7907 + static_cast<uint64_t>(w * 10 + h), {{"make", "station"}}), 1);
                const MachinePlan p = building_detail::plan_machine(b);
                ++machines;
                if (p.core_face >= 0) {
                    const MachinePlan::Face& f = p.faces[static_cast<std::size_t>(p.core_face)];
                    const bool slot = p.core_cols <= 2 && p.core_rows >= 2, band = p.core_rows == 1 && p.core_cols >= 3;
                    const bool middle = 2 * p.core_col + p.core_cols == f.cols;
                    if (!(slot || band) || !middle) {
                        ++round_cores;
                        CHECK(false, "a machine %d x %d (seed %d): its core is %d x %d cells at column %d of %d", w, h, static_cast<int>(seed), p.core_cols, p.core_rows, p.core_col, f.cols);
                    }
                }
                const Image img = draw_object(b, kDusk, 1, 0, 0, 16);
                for (int y = 0; y < img.height; ++y)
                    if (lit_runs(img, y, 0, img.width, lit) == 2) {
                        ++twos;
                        CHECK(twos > 4, "a machine of the station %d x %d (seed %d): row %d of its picture at 16 shows two lit marks", w, h, static_cast<int>(seed), y);
                        break;
                    }
                for (const int T : tile_sizes()) {
                    const std::vector<Round> rounds = building_detail::round_things(building_detail::scale_of(T), b, 0);
                    for (std::size_t a = 0; a < rounds.size(); ++a) {
                        if (!eye(rounds[a])) continue;
                        int in_row = 0;
                        bool beside = false;
                        for (std::size_t c = 0; c < rounds.size(); ++c) {
                            if (!eye(rounds[c]) || std::fabs(rounds[c].y - rounds[a].y) > std::max(1.0, 0.5 * std::max(rounds[a].ry, rounds[c].ry))) continue;
                            ++in_row;
                            beside = beside || (c != a && std::fabs(rounds[c].x - rounds[a].x) < 8 * std::max(rounds[a].r, rounds[c].r));
                        }
                        round_pairs += beside && in_row < 3;
                    }
                }
            }
    CHECK(round_cores == 0 && twos == 0 && round_pairs == 0, "of %d machines of the station, %d with a core that is not a slot or a band on the middle, %d with two lit marks in a row at 16, %d pairs of round things",
          machines, round_cores, twos, round_pairs);
}

TEST_SUITE(objects_symmetry) {
    int machines = 0, broken = 0;
    std::set<uint64_t> looks;
    for (int w = 1; w <= 4; ++w)
        for (int h = 1; h <= 2; ++h)
            for (uint64_t seed = 1; seed <= 8; ++seed) {
                const Building s = settled_object(make("machine", w, h, seed * 6007 + static_cast<uint64_t>(w * 10 + h), {{"make", "station"}}), 1);
                const MachinePlan p = building_detail::plan_machine(s);
                const double mid = s.w / 2.0;
                std::string why;
                for (std::size_t k = 0; k < p.volumes.size(); ++k) {
                    const MachinePlan::Volume& v = p.volumes[k];
                    if (v.mirror < 0 || v.mirror >= static_cast<int>(p.volumes.size())) {
                        why += "a volume without a mirror; ";
                        continue;
                    }
                    const MachinePlan::Volume& m = p.volumes[static_cast<std::size_t>(v.mirror)];
                    if (std::fabs(v.x0 + m.x1 - 2 * mid) > 1e-9 || std::fabs(v.x1 + m.x0 - 2 * mid) > 1e-9 || v.kind != m.kind) why += "a volume not its mirror's image; ";
                }
                for (const MachinePlan::Face& f : p.faces)
                    for (int r = 0; r < f.rows; ++r)
                        for (int c = 0; c < f.cols; ++c)
                            if (f.at(r, c) != f.at(r, f.cols - 1 - c)) why += "a row of a face not its own mirror image; ";
                if (p.core_face >= 0 && 2 * p.core_col + p.core_cols != p.faces[static_cast<std::size_t>(p.core_face)].cols) why += "the core off the middle; ";
                const Image img = draw_object(s, kDay, 1, 1, 0, 16);
                const int M = object_reach("machine", 16), W = s.w * 16;
                int odd = 0;
                for (int y = 0; y < img.height; ++y)
                    for (int x = 0; x < W; ++x) odd += (alpha(img.get(M + x, y)) == 255) != (alpha(img.get(M + W - 1 - x, y)) == 255);
                if (odd) why += std::to_string(odd) + " solid pixels without their mirror image at 16; ";
                looks.insert(image_hash(img));
                ++machines;
                if (!why.empty() && ++broken <= 8) CHECK(false, "the machine of the station of seed %d, %d x %d: %s", static_cast<int>(s.seed % 100000), w, h, why.c_str());
            }
    CHECK(broken == 0, "%d of %d machines of the station are not their own mirror images", broken, machines);
    CHECK(looks.size() == static_cast<std::size_t>(machines), "of %d machines of the station of different seeds %zu look different", machines, looks.size());
}

TEST_SUITE(objects_maps) {
    // a yard of every kind that takes lines: read, written back the same, baked the same as drawn whole
    MapSpec yard;
    std::string error;
    CHECK(read_map(kYard, yard, error), "the yard of the station does not read: %s", error.c_str());
    if (yard.objects.size() == 9) {
        const std::vector<Building>& o = yard.objects;
        CHECK(o[0].w == 2 && o[0].h == 1 && object_choice(o[0], "screens") == 1 && object_choice(o[0], "shows") == 2 && object_choice(o[0], "light") == 2 && object_choice(o[0], "make") == 1 &&
                  object_choice(o[1], "rule") == 1 && object_choice(o[1], "doors") == 1 && object_choice(o[2], "make") == 0 && object_choice(o[2], "paint") == 1 &&
                  object_choice(o[3], "arcs") == 1 && object_choice(o[4], "make") == 1 && object_choice(o[4], "body") == 1 && o[7].seed == 4 && o[8].w == 1,
              "the yard's objects are read wrongly");
        const std::string text = write_map(yard);
        MapSpec back;
        CHECK(read_map(text, back, error) && back.objects == yard.objects && back.lines.size() == 1 && back.lines[0].on == yard.lines[0].on,
              "the yard does not read back as the same map: %s", error.c_str());
        CHECK(has(text, "object console 1 2 screens row shows grid light lime make dark\n") && has(text, "object antenna 10 1 2 1 make mast paint bands\n") &&
                  has(text, "object coil 17 7\n") && has(text, "object machine 6 8 3 1 body lying paint ochre make station\n") &&
                  has(text, "object console 1 8 1 1 screens wide shows trace\n"),
              "the yard as text:\n%s", text.c_str());
        for (const int T : {32, 16}) {
            yard.tile = T;
            const Baked b = bake(yard);
            CHECK(b.frames == kSmokeFrames, "the yard at %d has %d frames", T, b.frames);
            for (const int f : {0, 5}) {
                const Image whole = render_map(yard, f), baked = b.picture(f);
                long diff = 0;
                for (std::size_t i = 0; i < whole.rgba.size(); i += 4) diff += std::memcmp(&whole.rgba[i], &baked.rgba[i], 4) != 0;
                CHECK(diff == 0 && whole.width == baked.width, "the yard at %d, frame %d: baked and drawn whole differ in %ld pixels", T, f, diff);
            }
        }
        yard.tile = 32;
    } else {
        CHECK(false, "the yard of the station reads with %zu objects", yard.objects.size());
    }
    // refusals, each with its reason and its line
    struct Wrong {
        const char* line;
        const char* says;
    };
    const Wrong wrong[] = {
        {"object antenna 1 1 2 2", "is 2 x 2 tiles; an antenna is 1 x 1 to 2 x 1 tiles"},
        {"object coil 1 1 1 2", "is 1 x 2 tiles; a coil is 1 x 1 to 2 x 1 tiles"},
        {"object console 1 1 4 1", "is 4 x 1 tiles; a console is 1 x 1 to 3 x 1 tiles"},
        {"object console 1 1 2 2", "is 2 x 2 tiles; a console is 1 x 1 to 3 x 1 tiles"},
        {"object console 1 1 size huge", "'huge' is not a size of a console"},
        {"object rack 1 1 1 2", "is 1 x 2 tiles; a rack is 1 x 1 to 4 x 1 tiles"},
        {"object rack 1 1 rule 90", "'90' is not a rule of a rack"},
        {"object console 1 1 screens two", "'two' is not a screens of a console"},
        {"object antenna 1 1 make dish", "'dish' is not a make of an antenna"},
        {"object machine 1 1 make steam", "'steam' is not a make of a machine"},
        {"object coil 1 1 arcs red", "'red' is not a arcs of a coil"},
    };
    for (const Wrong& w : wrong) {
        const std::string bad = "view top\n" + std::string(w.line) + "\nlayer station\n" + std::string(20, '1') + "\n" + std::string(20, '1') + "\n" + std::string(20, '1') + "\n" +
                                std::string(20, '1') + "\n";
        MapSpec s;
        std::string e;
        const bool read = read_map(bad, s, e);
        CHECK(!read && has(e, w.says) && e.rfind("line 2:", 0) == 0, "the line \"%s\" is %s (%s)", w.line, read ? "read" : "refused, but not as it should be", e.c_str());
    }
    // the station's yard: every console, rack, coil and machine met by one conduit that runs on into it; none on a deck,
    // the pit or its walk; none before the door of a module; of every kind; baked, the map drawn whole
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL, 5ULL}) {
        MapSpec s;
        sample_map("station", seed, s);
        CHECK(check_map(s, error), "station, seed %d: %s", static_cast<int>(seed), error.c_str());
        std::vector<int> met(s.objects.size(), 0);
        std::set<std::string> kinds;
        for (std::size_t k = 0; k < s.lines.size(); ++k) {
            if (s.lines[k].kind != "conduit") continue;
            const LineGrid g = line_grid(s, k);
            for (int j = 0; j < g.H; ++j)
                for (int i = 0; i < g.W; ++i) {
                    const uint8_t into = g.into[static_cast<std::size_t>(j) * g.W + i];
                    if (!into) continue;
                    const int bi = i + ((into & kLineE) ? 1 : (into & kLineW) ? -1 : 0), bj = j + ((into & kLineS) ? 1 : (into & kLineN) ? -1 : 0);
                    for (std::size_t o = 0; o < s.objects.size(); ++o) {
                        const Building& b = s.objects[o];
                        if (bi >= b.x && bi < b.x + b.w && bj >= b.y && bj < b.y + b.h) ++met[o];
                    }
                }
        }
        int fed = 0, unmet = 0, off_plating = 0, before_door = 0;
        for (std::size_t o = 0; o < s.objects.size(); ++o) {
            const Building& b = s.objects[o];
            kinds.insert(b.kind == "machine" && object_choice(b, "make") == 1 ? "station machine" : b.kind);
            if (object_takes_line(b.kind, "conduit")) {
                ++fed;
                if (met[o] != 1) {
                    ++unmet;
                    CHECK(false, "station, seed %d: the %s at %d, %d is met by %d conduits", static_cast<int>(seed), b.kind.c_str(), b.x, b.y, met[o]);
                }
            }
            // on plating (ground 1 at all four corners of each of its tiles)
            for (int j = b.y; j < b.y + b.h; ++j)
                for (int i = b.x; i < b.x + b.w; ++i)
                    for (int dj = 0; dj <= 1; ++dj)
                        for (int di = 0; di <= 1; ++di) off_plating += s.layers[0].ground[static_cast<std::size_t>(j + dj) * (s.W + 1) + i + di] != 1;
            for (const Building& m : s.buildings) {
                const BuildingOpening door = building_openings(m, s.seed)[0];
                const int d0 = door.x0 / 32 - 1, d1 = (door.x1 - 1) / 32 + 1, y = m.y + m.h;
                before_door += b.x < d1 + 1 && b.x + b.w > d0 && b.y <= y + 1 && b.y + b.h > y;
            }
        }
        CHECK(fed >= 5 && unmet == 0 && off_plating == 0 && before_door == 0 && kinds.count("console") && kinds.count("rack") && kinds.count("antenna") && kinds.count("coil") &&
                  kinds.count("station machine"),
              "station, seed %d: %zu objects of %zu kinds, %d fed and %d of them not met by a conduit, %d corners off the plating, %d before a door", static_cast<int>(seed),
              s.objects.size(), kinds.size(), fed, unmet, off_plating, before_door);
        if (seed == 1)
            for (const int T : {32, 16}) {
                s.tile = T;
                const Baked b = bake(s);
                for (const int f : {0, 3}) {
                    const Image whole = render_map(s, f), baked = b.picture(f);
                    long diff = 0;
                    for (std::size_t i = 0; i < whole.rgba.size(); i += 4) diff += std::memcmp(&whole.rgba[i], &baked.rgba[i], 4) != 0;
                    CHECK(diff == 0, "the station at %d, frame %d: baked and drawn whole differ in %ld pixels", T, f, diff);
                }
            }
    }
    // a pipe or a conduit that runs on into an object meets it: at the edge of the line's tile, the line's pixels; just
    // across it, the object's; no ground between. And the inlet lies across from the line, exactly: along the edge, just
    // across from every pixel of the line's body something solid stands (the inlet, or the object where it stands in
    // front of the inlet), the solid pixels the inlet adds lie across from the line's body and nowhere else, and the
    // shadow it adds lies within the line's there (in the works, the station and the yard above, at every size)
    {
        int ends = 0, apart = 0, shown = 0, astray = 0;
        std::vector<std::pair<std::string, MapSpec>> maps;
        for (const char* scene : {"works", "station"})
            for (const uint64_t seed : {1ULL, 2ULL, 3ULL}) {
                MapSpec s;
                sample_map(scene, seed, s);
                maps.push_back({std::string(scene) + " " + std::to_string(seed), s});
            }
        maps.push_back({"the yard", yard});
        for (auto& [name, s] : maps)
            for (const int T : tile_sizes()) {
                s.tile = T;
                const Image standing = draw_standing(s.buildings, s.objects, s.W, s.H, tint_of(s), s.seed, s.weather, 0, T, map_inlets(s));
                const Image bare = draw_standing(s.buildings, s.objects, s.W, s.H, tint_of(s), s.seed, s.weather, 0, T, {});  // with no inlets
                // the ramps of what stands, by colour: an object's own pixel that the inlet beside it shades, or whose outline
                // it changes, stays on its ramp
                std::map<uint32_t, std::set<int>> ramps_of;
                {
                    const Inks inks = building_detail::building_inks(tint_of(s));
                    for (std::size_t r = 0; r < inks.ramps.size(); ++r)
                        for (const uint32_t c : inks.ramps[r]) ramps_of[c].insert(static_cast<int>(r));
                }
                const auto same_ramp = [&](uint32_t a, uint32_t b) {
                    const auto fa = ramps_of.find(a), fb = ramps_of.find(b);
                    if (fa == ramps_of.end() || fb == ramps_of.end()) return false;
                    for (const int r : fa->second)
                        if (fb->second.count(r)) return true;
                    return false;
                };
                for (std::size_t k = 0; k < s.lines.size(); ++k) {
                    const LineSection sec = line_section(s.lines[k].kind, T);
                    if (sec.half <= 0) continue;
                    LineLook look;
                    look.kind = s.lines[k].kind;
                    look.design = s.lines[k].design;
                    look.tint = tint_of(s);
                    look.weather = s.weather;
                    look.tile = T;
                    look.seed = s.seed;
                    const LineGrid g = line_grid(s, k);
                    const Image line = LineDrawer(look).draw(g, 0);
                    for (int j = 0; j < g.H; ++j)
                        for (int i = 0; i < g.W; ++i) {
                            const uint8_t into = g.into[static_cast<std::size_t>(j) * g.W + i];
                            if (!into) continue;
                            ++ends;
                            // the pixel of the line at the edge of its tile and the object's just across it, on the line's
                            // middle on the screen (a run from north to south: its middle column; one from west to east:
                            // the row of its top's middle)
                            const int row = j * T + sec.ny - static_cast<int>(std::lround(sec.height)) + (sec.round ? 0 : 1);
                            int lx = 0, ly = 0, ox = 0, oy = 0;
                            if (into & kLineN) lx = ox = i * T + sec.nx, ly = j * T, oy = j * T - 1;
                            if (into & kLineS) lx = ox = i * T + sec.nx, ly = (j + 1) * T - 1, oy = (j + 1) * T;
                            if (into & kLineE) ly = oy = row, lx = (i + 1) * T - 1, ox = (i + 1) * T;
                            if (into & kLineW) ly = oy = row, lx = i * T, ox = i * T - 1;
                            // the line is there at its edge, or the object stands over it there; the object is just across it
                            const bool line_there = alpha(line.get(lx, ly)) == 255 || alpha(standing.get(lx, ly)) == 255;
                            const bool object_there = alpha(standing.get(ox, oy)) == 255;
                            if (!line_there || !object_there) {
                                ++apart;
                                if (apart <= 8)
                                    CHECK(false, "%s at %d: the %s that ends at %d, %d running %s meets no object (line %d, object %d at %d, %d)", name.c_str(), T, s.lines[k].kind.c_str(), i, j,
                                          (into & kLineN) ? "north" : (into & kLineS) ? "south" : (into & kLineE) ? "east" : "west", line_there, object_there, ox, oy);
                            }
                            // along the edge (its columns for a run from north to south, its rows for one from west to
                            // east): the span of the line's own body (its solid pixels) at it and of its shadow, and those
                            // of the body and the shadow the inlet adds just across it (none where the object hides the
                            // inlet there: a line that comes in from behind). What the inlet adds is told by itself: a
                            // solid pixel where the object had none or had one of another ramp, a pixel of shadow (a step
                            // of it) where it had none; not the object's own pixels, which the inlet may shade or whose
                            // outline it may change, nor the smoothing of the object's edge beside it.
                            int lo = T, hi = -1, s_lo = T, s_hi = -1, in_lo = T, in_hi = -1, in_s_lo = T, in_s_hi = -1;
                            for (int t = 0; t < T; ++t) {
                                if (into & kLineN) lx = ox = i * T + t, ly = j * T, oy = j * T - 1;
                                if (into & kLineS) lx = ox = i * T + t, ly = (j + 1) * T - 1, oy = (j + 1) * T;
                                if (into & kLineE) ly = oy = j * T + t, lx = (i + 1) * T - 1, ox = (i + 1) * T;
                                if (into & kLineW) ly = oy = j * T + t, lx = i * T, ox = i * T - 1;
                                const int a_line = alpha(line.get(lx, ly)), a_in = alpha(standing.get(ox, oy)), a_bare = alpha(bare.get(ox, oy));
                                if (a_line == 255) lo = std::min(lo, t), hi = std::max(hi, t);
                                else if (a_line > 0) s_lo = std::min(s_lo, t), s_hi = std::max(s_hi, t);
                                const uint32_t c_in = standing.get(ox, oy), c_bare = bare.get(ox, oy);
                                if (a_in == 255 && c_in != c_bare && (a_bare != 255 || !same_ramp(c_in, c_bare))) in_lo = std::min(in_lo, t), in_hi = std::max(in_hi, t);
                                else if ((a_in == 92 || a_in == 46) && a_bare == 0) in_s_lo = std::min(in_s_lo, t), in_s_hi = std::max(in_s_hi, t);
                            }
                            // just across from the line's body: something solid, every pixel of it
                            int open = 0;
                            for (int t = std::max(0, lo); t <= hi; ++t) {
                                if (into & kLineN) ox = i * T + t, oy = j * T - 1;
                                if (into & kLineS) ox = i * T + t, oy = (j + 1) * T;
                                if (into & kLineE) oy = j * T + t, ox = (i + 1) * T;
                                if (into & kLineW) oy = j * T + t, ox = i * T - 1;
                                open += alpha(standing.get(ox, oy)) != 255;
                            }
                            if (in_hi < 0 && open == 0) continue;  // the object stands in front of the inlet there
                            ++shown;
                            if (hi < 0 || open > 0 || in_lo < lo || in_hi > hi || (in_s_hi >= 0 && (s_hi < 0 || in_s_lo < std::min(s_lo, lo) || in_s_hi > std::max(s_hi, hi)))) {
                                ++astray;
                                if (astray <= 8)
                                    CHECK(false, "%s at %d: the inlet of the %s that ends at %d, %d running %s shows its body along the edge from %d to %d and its shadow from %d to %d, "
                                          "the line its body from %d to %d and its shadow from %d to %d; %d pixels across from the line's body are open",
                                          name.c_str(), T, s.lines[k].kind.c_str(), i, j, (into & kLineN) ? "north" : (into & kLineS) ? "south" : (into & kLineE) ? "east" : "west",
                                          in_lo, in_hi, in_s_lo, in_s_hi, lo, hi, s_lo, s_hi, open);
                            }
                        }
                }
            }
        CHECK(ends >= 60 && apart == 0 && astray == 0 && shown * 4 >= ends * 3, "%d ends of lines that run on into objects, %d of them with ground between; the inlet shows at the edge at %d, "
              "not exactly across from the line at %d", ends, apart, shown, astray);
    }
    // a puff of steam behind a solid that stands nearer than it is hidden there; one in front of it is not
    {
        const Scale S = building_detail::scale_of(32);
        int hidden = 0, shown = 0, wrong_ = 0;
        for (const double gy : {20.0, 60.0}) {
            building_detail::Pic p(64, 64, 64);
            building_detail::Solids so(p, building_detail::standing_view(64));  // (in the view of what stands)
            // a stack standing at depth 40 on the ground, 60 high; the steam rises from a mouth at its height
            so.cylinder(building_detail::V3{32, 40, 0}, 6, 60, [](const building_detail::Surf& f) { return building_detail::Paint{building_detail::kIron, f.band}; });
            for (int f = 0; f < kSmokeFrames; ++f) {
                building_detail::Pic q = p;
                building_detail::steam(S, q, building_detail::V3{30, gy, 20}, f, so);  // a mouth 20 pixels up, behind the stack or before it
                for (int y = -40; y < 40; ++y)
                    for (int x = 20; x < 44; ++x) {
                        if (so.owner(x, y) < 0) continue;  // over the stack only
                        const bool steam = q.get(x, y).ramp != p.get(x, y).ramp;
                        if (gy < 40) hidden += !steam, wrong_ += steam;  // behind the stack: the stack shows
                        else shown += steam;                             // before it: the steam shows
                    }
            }
        }
        CHECK(wrong_ == 0 && hidden > 50 && shown > 50, "steam behind a stack shows over it in %d pixels (%d hidden); before it, in %d", wrong_, hidden, shown);
    }
}
