// Tile generator checks for objects (see objects.hpp) and the patterns of a dry-stone wall (see lines.hpp):
//  * objects_kinds: every kind with every value of every choice and every size it may have (for the kinds of many
//    choices and sizes, every value and every size at least once), at 16, 24 and 32 pixels in two worlds: it draws
//    inside its rectangle and its kind's own reach (what stands up above its ground no higher than its kind says, its
//    shadow within building_reach, which every kind's reach keeps its shadow in), stands on its ground tiles (its
//    lowest row on the last row of them, nothing below or beside them), comes out the same twice, and has choices
//    that do not depend on the size of the tiles (it is as high and as wide in tiles at every size); in a pile of
//    goods a stack of two or more stands only before what is higher (a barrel counts as a crate), and crates stand
//    at most two high but on its back row; by day the glass of a lantern shows the sky (pale panes in a dark frame,
//    in two tones), at dusk its light; the grime of objects reads as moss or dirt in every biome (an olive of little
//    colour, never the teal of the moss of the ground at dusk)
//  * objects_view: every object is drawn in the view of what stands (tops at a half, as houses are): a crate of side c
//    shows c + c / 2 rows, a drum of radius r and height h shows h + r, a machine that is a lone box its front as many
//    rows as it is high and its top half as many as it is deep, at 16, 24 and 32; every kind tells of its tops as
//    ellipses half as deep as they are wide and of what faces the south as circles, where the view shows them. So are
//    lines and trees: a wall of dry stone from west to east shows its face as many rows as it is high and its top half
//    as many as it is deep (in the first view, as many), the hand wheel that lies level on a valve is an ellipse twice as
//    wide as it is deep (in the first view, a circle), a pipe from west to east is the cylinder of its section (the one
//    the inlets of objects draw) on the rows whose rays meet it, at 16, 24 and 32; a tree stands as tall as in the first view, its
//    crown less tall (the rows of its middles 0.79 of those of the first view, its clumps as large), and its shadow,
//    level discs where the view's light lays them, wider than deep, more so than in the first view
//  * objects_loop: a lamp lit at dusk flickers in a loop of kSmokeFrames frames (frame 8 is frame 0); a boiler lets
//    off steam and an engine turns in that loop in every world, every frame of it another, frame 8 frame 0, the
//    flywheel itself moving; an object that does not move (a tank, a machine) has one frame, every frame alike; a
//    map's frames are the longest loop of what stands on it
//  * objects_maps: a map with objects (the everyday kinds and boilers, tanks, engines and machines) reads from text
//    and writes back as the same map (the kind's own size left out, another written); the map baked is the map drawn
//    whole in every frame, at 32 and at 16; what stands is one layer, "standing", buildings and objects drawn north
//    to south; no thing of the detail layer stands on an object or covers a pixel of it, and a thin object keeps no
//    more than its own pixels clear (a lamp keeps less than a third of its box, the town most of its things); an
//    object may not share a ground tile with a building or another object, nor stand off the map, nor have a size
//    its kind has not; refusals name their reason and their line; the JSON and the map for Tiled list the objects
//    with their choices; a pipe that ends beside a machine runs on into it; the sample maps: lamps and signs in the
//    town, no lamp in the columns of a door of the house just north of it nor a column either side; in the works the
//    goods by the doors and a boiler, a tank, an engine and machines in the yard, each met by a copper pipe that ends
//    beside it, none on a line, before a door or on the walk
//  * lines_patterns: a long straight wall of dry stone in a baked map shows at least two patterns along it, each
//    way; every pattern differs from the plain tile at every size, and at 16 pixels every two patterns differ
//    clearly (in enough pixels whose lightness differs markedly: a stone relaid among stones of the same tones is
//    not enough); the patterns come from the seed and the place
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

namespace {

long differing_pixels(const Image& a, const Image& b) {
    if (a.width != b.width || a.height != b.height) return -1;
    long diff = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) diff += std::memcmp(&a.rgba[i], &b.rgba[i], 4) != 0;
    return diff;
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

// Does a kind have this size (within its ranges, and not refused: an antenna and a coil are square)?
bool has_size(const ObjectKind& k, int w, int h) {
    Building b;
    b.kind = k.name;
    b.w = w, b.h = h;
    std::string why;
    return check_object(b, 8, 8, why);
}

// Every object of every kind that its choices and sizes make, at 0, 0; for a kind of many choices and sizes (more
// than 64 together), every value of every choice and every size at least once, the others turning with them.
std::vector<Building> every_object() {
    std::vector<Building> out;
    for (const ObjectKind& k : object_kinds()) {
        const std::vector<BuildingChoice>& choices = object_choices(k.name);
        std::size_t combos = 1, most = 1;
        for (const BuildingChoice& c : choices) combos *= c.values.size(), most = std::max(most, c.values.size());
        std::vector<std::pair<int, int>> sizes;
        for (int h = k.min_h; h <= k.max_h; ++h)
            for (int w = k.min_w; w <= k.max_w; ++w)
                if (has_size(k, w, h)) sizes.push_back({w, h});
        const int many = static_cast<int>(sizes.size());
        if (combos * static_cast<std::size_t>(many) > 64) {
            const int n = std::max(static_cast<int>(most), many);
            for (int t = 0; t < n; ++t) {
                Building b;
                b.kind = k.name;
                b.w = sizes[static_cast<std::size_t>(t % many)].first, b.h = sizes[static_cast<std::size_t>(t % many)].second;
                b.seed = 11 + out.size();
                for (std::size_t c = 0; c < choices.size(); ++c) *object_choice(b, choices[c].key) = static_cast<int>((static_cast<std::size_t>(t) + c) % choices[c].values.size());
                out.push_back(b);
            }
            continue;
        }
        std::vector<int> count(choices.size(), 0);
        for (bool more = true; more;) {
            for (int w = k.min_w; w <= k.max_w; ++w)
                for (int h = k.min_h; h <= k.max_h; ++h) {
                    if (!has_size(k, w, h)) continue;
                    Building b;
                    b.kind = k.name;
                    b.w = w, b.h = h;
                    b.seed = 11 + out.size();
                    for (std::size_t c = 0; c < choices.size(); ++c) *object_choice(b, choices[c].key) = count[c];
                    out.push_back(b);
                }
            more = false;
            for (std::size_t c = 0; c < choices.size() && !more; ++c) {
                if (++count[c] < static_cast<int>(choices[c].values.size())) more = true;
                else count[c] = 0;
            }
        }
    }
    return out;
}

std::string name_of_object(const Building& b) {
    std::string s = b.kind + " " + std::to_string(b.w) + "x" + std::to_string(b.h);
    for (const BuildingChoice& c : object_choices(b.kind)) s += std::string(" ") + c.key + "=" + c.values[static_cast<std::size_t>(object_choice(b, c.key))];
    return s;
}

// A street with houses, crates, barrels, a lamp, a sign and goods on it.
const char* const kYard =
    "view top\n"
    "biome twilight\n"
    "seed 6\n"
    "style classic\n"
    "weather 1\n"
    "details 0\n"
    "building house 1 0 5 5\n"
    "building hall 9 0 6 6 smoke no\n"
    "# the kind's own size; another; choices\n"
    "object crate 1 6\n"
    "object barrel 3 6 make drum count 2 paint red\n"
    "object lamp 6 5 make lantern\n"
    "object sign 7 7 2 1 shows arrow points west\n"
    "object goods 11 6 3 1 high 3\n"
    "object goods 15 6 1 1 seed 9\n"
    "layer town\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "2222222222222222222\n"
    "3333333333333333333\n"
    "3333333333333333333\n"
    "3333333333333333333\n"
    "2222222222222222222\n";

// A yard of plant: a boiler, a tank, an engine and machines, and a pipe that ends beside the engine.
const char* const kPlant =
    "view top\n"
    "biome temperate\n"
    "seed 4\n"
    "style classic\n"
    "details 0\n"
    "object boiler 1 7 4 1 make lagged stack brick fire east size large\n"
    "object tank 7 6 3 2 high 4 roof cone paint red\n"
    "object engine 11 7 bed iron wheel west paint blue\n"
    "object machine 15 7 3 1 body upright metal copper paint ochre\n"
    "object machine 19 7\n"
    "layer works\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "2222222222222222222222\n"
    "lines pipe copper\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    ".....................\n"
    "...........###.......\n"
    ".....................\n";

}  // namespace

TEST_SUITE(objects_kinds) {
    const std::vector<Building> all = every_object();
    CHECK(object_kinds().size() == 13 && all.size() > 200, "%zu kinds of object, %zu objects with their choices", object_kinds().size(), all.size());
    for (const char* name : {"crate", "barrel", "lamp", "sign", "goods", "boiler", "tank", "engine", "machine", "console", "rack", "antenna", "coil"})
        CHECK(find_object_kind(name) != nullptr, "no kind of object called %s", name);
    CHECK(find_object_kind("house") == nullptr && object_choices("hall").empty(), "a building is taken for an object");
    // every value of every choice and every size of every kind is among them
    for (const ObjectKind& k : object_kinds()) {
        for (const BuildingChoice& c : object_choices(k.name))
            for (std::size_t v = 0; v < c.values.size(); ++v) {
                bool seen = false;
                for (const Building& b : all) seen = seen || (b.kind == k.name && object_choice(b, c.key) == static_cast<int>(v));
                CHECK(seen, "no %s with %s %s is checked", k.name, c.key, c.values[v]);
            }
        for (int w = k.min_w; w <= k.max_w; ++w)
            for (int h = k.min_h; h <= k.max_h; ++h) {
                if (!has_size(k, w, h)) continue;
                bool seen = false;
                for (const Building& b : all) seen = seen || (b.kind == k.name && b.w == w && b.h == h);
                CHECK(seen, "no %s of %d x %d is checked", k.name, w, h);
            }
        // a kind's reach: more than any of it stands, and its shadow from that high still within building_reach
        CHECK(k.reach >= 96 && building_detail::kShadowEast * k.reach <= kBuildingReach && building_detail::kShadowSouth * k.reach <= kBuildingReach,
              "the reach of a %s is %d pixels, whose shadow would fall beyond the %d of building_reach", k.name, k.reach, kBuildingReach);
    }
    CHECK(object_reach("tank", 32) >= 128 && object_reach("crate", 16) == 48 && object_reach("no such kind", 32) >= object_reach("tank", 32),
          "the reach of a kind: a tank %d at 32, a crate %d at 16", object_reach("tank", 32), object_reach("crate", 16));
    int broken = 0;
    for (const Building& b : all) {
        const std::string what = name_of_object(b);
        // its choices are made the same way however large the tiles are: it is as high and as wide in tiles at every size
        double high[3] = {0, 0, 0}, wide[3] = {0, 0, 0};
        int n = 0;
        for (const int T : tile_sizes()) {
            const int M = object_reach(b.kind, T), reach = building_reach(T);
            for (const char* biome : {"temperate", "frost"}) {
                const Tint tint{find_biome(biome), 5, 0};
                const Image img = draw_object(b, tint, 5, 1, 0, T);
                const Image again = draw_object(b, tint, 5, 1, 0, T);
                const bool same = img.rgba == again.rgba;
                const bool sized = img.width == b.w * T + 2 * M && img.height == b.h * T + 2 * M;
                const int stands_high = building_detail::object_def(b.kind)->height(building_detail::scale_of(T), settled_object(b, 5));
                // what is solid (the object) and what is not (its shadow, its smoothed edge); and how far what is solid
                // reaches across in the rows of its own tiles (above them, in the air, a lamp's arm or a coil's arcs may
                // reach out over the tiles beside it, within its reach)
                int x0 = 1 << 20, x1 = -1, y0 = 1 << 20, y1 = -1, gx0 = 1 << 20, gx1 = -1, shade_out = 0, border = 0;
                for (int y = 0; y < img.height; ++y)
                    for (int x = 0; x < img.width; ++x) {
                        const int a = alpha(img.get(x, y));
                        if (a == 0) continue;
                        const int gx = x - M, gy = y - M;  // in pixels of its rectangle
                        border += x == 0 || y == 0 || x == img.width - 1 || y == img.height - 1;
                        if (a == 255) {
                            x0 = std::min(x0, gx), x1 = std::max(x1, gx), y0 = std::min(y0, gy), y1 = std::max(y1, gy);
                            if (gy >= 0) gx0 = std::min(gx0, gx), gx1 = std::max(gx1, gx);
                        } else {
                            shade_out += gx < -reach || gy < -M || gx >= b.w * T + reach || gy >= b.h * T + reach;
                        }
                    }
                // it stands on its ground: its lowest row on the last row of its tiles, nothing below them or beside them;
                // what stands up no higher than its kind says it stands, and that within its reach
                const bool stands = y1 >= (b.h - 1) * T && y1 < b.h * T && gx0 >= -1 && gx1 <= b.w * T;
                const bool high_enough = -y0 <= stands_high && stands_high <= M;
                const bool ok = same && sized && border == 0 && shade_out == 0 && stands && high_enough && x1 >= 0;
                if (!ok && ++broken <= 12)
                    CHECK(false, "%s at %d in %s: %s%s%d pixels at the edge of the picture, %d of shadow beyond the reach; its solid part spans %d..%d x %d..%d (it says it stands %d high, its reach %d)",
                          what.c_str(), T, biome, same ? "" : "not the same twice; ", sized ? "" : "a picture of another size; ", border, shade_out, x0, x1, y0, y1, stands_high, M);
                if (std::string(biome) == "temperate" && x1 >= 0) {
                    high[n] = static_cast<double>(y1 - y0 + 1) / T;
                    wide[n] = static_cast<double>(x1 - x0 + 1) / T;
                }
            }
            ++n;
        }
        const double hmin = std::min({high[0], high[1], high[2]}), hmax = std::max({high[0], high[1], high[2]});
        const double wmin = std::min({wide[0], wide[1], wide[2]}), wmax = std::max({wide[0], wide[1], wide[2]});
        if ((hmax - hmin > 0.25 || wmax - wmin > 0.25) && ++broken <= 12)
            CHECK(false, "%s: %.2f to %.2f tiles high and %.2f to %.2f wide at 16, 24 and 32 pixels: its choices change with the size", what.c_str(), hmin, hmax, wmin, wmax);
    }
    CHECK(broken == 0, "%d objects break the rules", broken);
    // the choices: every one made, the same again, kept where given; checked against their lists
    for (const Building& b : all) {
        Building open = b;
        for (const BuildingChoice& c : object_choices(b.kind)) *object_choice(open, c.key) = -1;
        const Building s = settled_object(open, 3), t = settled_object(open, 3);
        bool made = s == t;
        for (const BuildingChoice& c : object_choices(b.kind)) made = made && object_choice(s, c.key) >= 0;
        CHECK(made, "%s: the choices left to the seed are not made, or not made the same way twice", name_of_object(b).c_str());
        CHECK(settled_object(b, 3) == b, "%s: a choice that is made is not kept", name_of_object(b).c_str());
    }
    std::string why;
    Building wrong;
    wrong.kind = "crate", wrong.w = 1, wrong.h = 1, wrong.wall = 2;
    CHECK(!check_object(wrong, 8, 8, why) && has(why, "its make is 2"), "a make of crate that is not one: %s", why.c_str());
    // goods: a stack in front of another is lower than what stands there (a barrel, on the ground, counts as a crate),
    // so nothing of the pile hides behind it; a single crate, lower than a cell is deep, may stand before anything. (A
    // pile lies on cells a metre square, two rows of them to a tile: a tile is two metres back.)
    int piles = 0, before = 0, hidden = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed)
        for (const int w : {3, 2, 1})
            for (int high = 0; high < 3; ++high) {
                Building g;
                g.kind = "goods", g.w = w, g.h = 1, g.storeys = high, g.seed = seed;
                const int h = building_detail::goods_rows(g);
                std::vector<int> tall(static_cast<std::size_t>(w * h), 0);  // how high each cell stands, in crates
                for (const building_detail::Good& q : building_detail::plan_goods(g)) {
                    const std::size_t c = static_cast<std::size_t>(static_cast<int>(q.y) * w + static_cast<int>(q.x));
                    tall[c] = std::max(tall[c], q.what == 1 ? 1 : q.level + 1);
                }
                for (int c = w; c < w * h; ++c) {
                    const int front = tall[static_cast<std::size_t>(c)], back = tall[static_cast<std::size_t>(c - w)];
                    if (front < 2 || back == 0) continue;
                    ++before;
                    hidden += front >= back;
                }
                ++piles;
            }
    CHECK(before > 0 && hidden == 0, "goods: of %d stacks of two or more before another, in %d piles, %d are as high as what stands behind them",
          before, piles, hidden);
    // goods: crates stand three high only on the back row of a pile two rows deep, with something before them; two high
    // elsewhere (three in the open, alone, look like a pillar)
    int threes = 0, pillars = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed)
        for (const int w : {3, 2, 1}) {
            Building g;
            g.kind = "goods", g.w = w, g.h = 1, g.storeys = 2, g.seed = seed;
            const int h = building_detail::goods_rows(g);
            const std::vector<building_detail::Good> pile = building_detail::plan_goods(g);
            std::vector<int> taken(static_cast<std::size_t>(w * h), 0);
            for (const building_detail::Good& q : pile) taken[static_cast<std::size_t>(static_cast<int>(q.y) * w + static_cast<int>(q.x))] = 1;
            for (const building_detail::Good& q : pile) {
                if (q.what != 0 || q.level < 2) continue;
                const int row = static_cast<int>(q.y), col = static_cast<int>(q.x);
                const bool backed = row == 0 && h >= 2 && taken[static_cast<std::size_t>(w + col)];
                (backed ? threes : pillars)++;
            }
        }
    CHECK(threes > 0 && pillars == 0, "goods: %d stacks of three crates on the back row with something before them, %d elsewhere", threes, pillars);

    // the lantern by day: its glass shows the sky, pale panes in a dark frame, in two tones; at dusk its light, warm
    for (const int T : tile_sizes()) {
        const Scale S = building_detail::scale_of(T);
        Building lantern;
        lantern.kind = "lamp", lantern.w = 1, lantern.h = 1, lantern.wall = 0, lantern.seed = 3;
        const int M = object_reach("lamp", T);
        // the south face of its glass, as its round thing gives it (its middle, and half its width), 13/32 of a tile high
        const std::vector<building_detail::Round> lights = building_detail::round_things(S, settled_object(lantern, 3), 0);
        if (lights.size() != 1) {
            CHECK(false, "a lantern at %d has %zu lights", T, lights.size());
            continue;
        }
        const double half = lights[0].r, glass = S.d(13.0);
        const int xa = static_cast<int>(std::ceil(lights[0].x - half - 0.5)) + M, xb = static_cast<int>(std::floor(lights[0].x + half - 0.5)) + M;
        const int ya = static_cast<int>(std::ceil(lights[0].y - glass / 2 - 0.5)) + M, yb = static_cast<int>(std::floor(lights[0].y + glass / 2 - 0.5)) + M;
        for (const bool dusk : {false, true}) {
            const Image img = draw_object(lantern, dusk ? Tint{find_biome("twilight"), 3, 0} : Tint{0, 3, 0}, 3, 0, 0, T);
            double pane = 0, frame = 0;
            int panes = 0, frames = 0, warm = 0;
            std::map<uint32_t, int> tones;
            for (int y = ya; y <= yb; ++y)
                for (int x = xa; x <= xb; ++x) {
                    const uint32_t c = img.get(x, y);
                    const OkLab lab = rgba_to_oklab(c | 0xFF000000u);
                    if (x == xa || x == xb || y == ya || y == yb) {
                        frame += lab.L, ++frames;
                    } else {
                        pane += lab.L, ++panes;
                        ++tones[c];
                        const int r = static_cast<int>(c & 0xFF), b = static_cast<int>((c >> 16) & 0xFF);
                        warm += r > b + 30;
                    }
                }
            pane /= std::max(1, panes), frame /= std::max(1, frames);
            std::vector<int> counts;
            for (const auto& [c, k] : tones) counts.push_back(k);
            std::sort(counts.rbegin(), counts.rend());
            const int two = counts.empty() ? 0 : counts[0] + (counts.size() > 1 ? counts[1] : 0);
            if (!dusk)
                CHECK(panes >= 8 && pane > frame + 0.25 && pane > 0.65 && counts.size() >= 2 && two * 100 >= panes * 85,
                      "the lantern by day at %d: %d pixels of panes of lightness %.2f in a frame of %.2f, %zu tones, the commonest two %d of them (they should show "
                      "the sky: pale, in two tones)",
                      T, panes, pane, frame, counts.size(), two);
            else
                CHECK(warm * 4 >= panes * 3 && pane > 0.6, "the lantern at dusk at %d: %d of %d pixels of its panes warm, lightness %.2f", T, warm, panes, pane);
        }
    }

    // the grime of objects reads as moss or dirt in every biome: an olive of little colour, never the teal or the blue
    // that the moss of the ground turns at dusk
    for (const Biome& biome : biomes())
        for (const int64_t style : {0, 5}) {
            const Inks inks = building_detail::building_inks(Tint{find_biome(biome.name), 4, style});
            for (const int tone : {3, 4, 5}) {
                const OkLch c = to_lch(rgba_to_oklab(inks.ramps[building_detail::kGrime][static_cast<std::size_t>(tone)]));
                const double hue = std::fmod(c.h * 360.0 + 720.0, 360.0);
                const bool reads = c.C < 0.03 || (hue >= 45 && hue <= 150);
                CHECK(reads, "the grime of objects in %s (style %d), tone %d: chroma %.3f at hue %.0f degrees: it reads as neither moss nor dirt", biome.name,
                      static_cast<int>(style), tone, c.C, hue);
            }
        }
}

TEST_SUITE(objects_view) {
    // Every object is drawn in the view of what stands, as houses are: a height shows as tall as it is, a run straight
    // back on the ground half as long. (In the first view a run back showed as long as it is: a crate would be 2 c rows
    // high, a drum h + 2 r.) The solid pixels of a drawing (its shadow and its smoothed edge aside) span:
    const auto solid = [](const Image& img, int& x0, int& x1, int& y0, int& y1) {
        x0 = y0 = 1 << 20, x1 = y1 = -1;
        for (int y = 0; y < img.height; ++y)
            for (int x = 0; x < img.width; ++x)
                if (alpha(img.get(x, y)) == 255) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    };
    int machines = 0;
    for (const int T : tile_sizes()) {
        const Scale S = building_detail::scale_of(T);
        const building_detail::Projection V = building_detail::object_view(S, Building{"crate", 0, 0, 1, 1});
        CHECK(V.a == building_detail::kStandingTops && V.b == 1.0 && V.yf == T, "at %d: an object of one tile is seen with depth at %.2f, heights at %.2f, from row %.1f",
              T, V.a, V.b, V.yf);
        int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        // a crate of side c: c columns, and c + c / 2 rows (its front as high as it is, its top half as deep)
        Building crate;
        crate.kind = "crate", crate.w = crate.h = 1, crate.wall = 0, crate.storeys = 0, crate.seed = 5;
        solid(draw_object(crate, Tint{0, 3, 0}, 1, 0, 0, T), x0, x1, y0, y1);
        const double c = building_detail::crate_side(S);
        CHECK(std::fabs((x1 - x0 + 1) - c) <= 1.5 && std::fabs((y1 - y0 + 1) - 1.5 * c) <= 1.5, "at %d: a crate of %.0f shows %d x %d pixels (%.0f x %.0f wanted)", T, c,
              x1 - x0 + 1, y1 - y0 + 1, c, 1.5 * c);
        // a drum of radius r and height h: 2 r columns, and h + r rows (its top an ellipse r rows deep, its foot the front
        // half of one); its top, as it tells of it, r across and r / 2 down the screen, where the view shows it
        Building drum;
        drum.kind = "barrel", drum.w = drum.h = 1, drum.wall = 1, drum.storeys = 0, drum.paint = 1, drum.seed = 5;
        solid(draw_object(drum, Tint{0, 3, 0}, 1, 0, 0, T), x0, x1, y0, y1);
        const double r = S.d(9.0), h = S.d(28.8);
        CHECK(std::fabs((x1 - x0 + 1) - 2 * r) <= 1.5 && std::fabs((y1 - y0 + 1) - (h + r)) <= 1.5, "at %d: a drum of radius %.1f, %.1f high, shows %d x %d pixels (%.1f x %.1f wanted)",
              T, r, h, x1 - x0 + 1, y1 - y0 + 1, 2 * r, h + r);
        const std::vector<building_detail::Round> top = building_detail::round_things(S, settled_object(drum, 1), 0);
        const int M = object_reach("barrel", T);
        CHECK(top.size() == 1 && std::fabs(top[0].r - r) < 1e-9 && std::fabs(top[0].ry - r / 2) < 1e-9 && std::fabs(top[0].y - (V.row(building_detail::V3{0, T * 0.5, h}))) < 1e-9 &&
                  std::fabs(top[0].y - top[0].ry + M - y0) <= 1.0,
              "at %d: the top of a drum is told at row %.1f, %.1f across and %.1f down (its first row drawn %d)", T, top.empty() ? 0.0 : top[0].y,
              top.empty() ? 0.0 : top[0].r, top.empty() ? 0.0 : top[0].ry, y0 - M);
        // a machine that is a lone box: as many rows of front as it is high, half as many of top as it is deep
        for (uint64_t seed = 1; seed <= 400; ++seed) {
            Building m;
            m.kind = "machine", m.w = 2, m.h = 1, m.shape = 0, m.seed = seed * 31 + 7;
            const Building ms = settled_object(m, 1);
            const building_detail::MachinePlan p = building_detail::plan_machine(ms);
            if (p.volumes.size() != 1 || p.volumes[0].kind != building_detail::MachinePlan::box) continue;
            const building_detail::MachinePlan::Volume& v = p.volumes[0];
            solid(draw_object(ms, Tint{0, 3, 0}, 1, 0, 0, T), x0, x1, y0, y1);
            const double front = (v.z1 - v.z0) * T, deep = V.rows_back((v.y1 - v.y0) * T), wide = (v.x1 - v.x0) * T;
            const int M2 = object_reach("machine", T);
            const double foot = V.row(building_detail::V3{0, v.y1 * T, 0});
            CHECK(std::fabs((x1 - x0 + 1) - wide) <= 2.0 && std::fabs((y1 - y0 + 1) - (front + deep)) <= 1.5 && std::fabs(y1 + 1 - M2 - foot) <= 1.0,
                  "at %d: a machine that is a box %.1f wide, %.1f deep and %.1f high shows %d x %d pixels, its foot on row %d (%.1f x %.1f wanted, from row %.1f)", T, wide,
                  (v.y1 - v.y0) * T, front, x1 - x0 + 1, y1 - y0 + 1, y1 + 1 - M2, wide, front + deep, foot);
            ++machines;
            break;
        }
    }
    CHECK(machines == 3, "a machine that is a lone box was found at %d sizes of 3", machines);
    // the round things every kind tells of: its tops (level circles) half as deep on the screen as they are wide, what
    // faces the south (wheels, lamps, the ends of pins) as high as it is wide
    int rounds = 0, wrong = 0;
    for (const ObjectKind& k : object_kinds())
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            Building b;
            b.kind = k.name;
            b.w = k.min_w + static_cast<int>(seed % static_cast<uint64_t>(k.max_w - k.min_w + 1));
            b.h = k.min_h + static_cast<int>((seed / 2) % static_cast<uint64_t>(k.max_h - k.min_h + 1));
            b.seed = seed * 7717 + 3;
            for (const int T : tile_sizes())
                for (const building_detail::Round& r : building_detail::round_things(building_detail::scale_of(T), settled_object(b, 1), 0)) {
                    ++rounds;
                    const double want = r.what == building_detail::Round::top ? r.r * building_detail::kStandingTops : r.r;
                    if (std::fabs(r.ry - want) > 1e-9 && ++wrong <= 6) CHECK(false, "a %s at %d tells of a round thing %.2f across and %.2f down (%.2f wanted)", k.name, T, r.r, r.ry, want);
                }
        }
    CHECK(rounds > 300 && wrong == 0, "%d round things told, %d of them not as the view of what stands shows them", rounds, wrong);

    // Lines are seen in the same view. A wall of dry stone from west to east, knee high: in a column of a straight tile its
    // face shows as many rows as it is high (9, 13, 17 pixels at 16, 24, 32) and its top half as many as it is deep (4, 5,
    // 6 pixels: 2, 3, 3 rows; in the first view 4, 5, 6)
    for (const int T : tile_sizes()) {
        const int h = T == 16 ? 9 : (T == 24 ? 13 : 17), d = T == 16 ? 4 : (T == 24 ? 5 : 6);
        for (const bool first : {false, true}) {
            LineLook look;
            look.kind = "wall";
            look.tile = T;
            look.tint = Tint{0, 4, 0};
            look.seed = 4;
            look.first_view = first;
            LineDrawer drawer(look);
            const Image& tile = drawer.tile(LineTile{kLineE | kLineW, 0, 0});
            const int x = T / 8;  // (in the run, away from the node)
            int rows = 0;
            for (int y = 0; y < T; ++y) rows += alpha(tile.get(x, y)) == 255;
            const int want = h + (first ? d : static_cast<int>(std::lround(d / 2.0)));
            CHECK(rows == want, "at %d%s: a wall from west to east shows %d rows in a column, not %d (a face %d high and a top %d deep)", T, first ? " in the first view" : "", rows,
                  want, h, d);
        }
    }
    // the hand wheel of a valve on an iron pipe from west to east lies level: an ellipse twice as wide as it is deep (a
    // circle in the first view): its red pixels span 2 r + 1 columns and r or r + 1 rows (r: 2, 3, 4 pixels at 16, 24, 32)
    for (const int T : tile_sizes()) {
        const int r = T == 16 ? 2 : (T == 24 ? 3 : 4);
        for (const bool first : {false, true}) {
            LineLook look;
            look.kind = "pipe";
            look.design = 0;
            look.tile = T;
            look.tint = Tint{0, 4, 0};
            look.seed = 4;
            look.first_view = first;
            LineDrawer drawer(look);
            const Image& tile = drawer.tile(LineTile{kLineE | kLineW, 2, 0});
            int x0 = T, x1 = -1, y0 = T, y1 = -1;
            for (int y = 0; y < T; ++y)
                for (int x = 0; x < T; ++x) {
                    const uint32_t c = tile.get(x, y);
                    const int red = static_cast<int>(c & 0xFF), green = static_cast<int>((c >> 8) & 0xFF), blue = static_cast<int>((c >> 16) & 0xFF);
                    if (alpha(c) == 255 && red > green + 40 && red > blue + 40) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            const int wide = x1 - x0 + 1, deep = y1 - y0 + 1;
            const bool level = first ? deep == wide : (wide == 2 * r + 1 && (deep == r || deep == r + 1));
            CHECK(x1 >= 0 && level, "at %d%s: the hand wheel of a valve shows %d x %d pixels (a level circle of radius %d wanted: %s)", T, first ? " in the first view" : "",
                  wide, deep, r, first ? "a circle" : "twice as wide as it is deep");
        }
    }
    // a pipe from west to east is the cylinder of its section, as an object draws the pipe that runs into it (see
    // line_section): in a column of a straight tile, away from its brackets, it shows just the rows whose rays meet a
    // circle of the section's radius round its axis, the section's height up over the middle of its ground row (in the
    // view of what stands 2 x 1.118 r rows, in the first view 2 x 1.414 r)
    for (const int T : tile_sizes()) {
        const LineSection sec = line_section("pipe", T);
        for (const bool first : {false, true}) {
            LineLook look;
            look.kind = "pipe";
            look.design = 0;
            look.tile = T;
            look.tint = Tint{0, 4, 0};
            look.seed = 4;
            look.first_view = first;
            LineDrawer drawer(look);
            const Image& tile = drawer.tile(LineTile{kLineE | kLineW, 0, 0});
            const building_detail::Projection V = first ? building_detail::hall_view() : building_detail::standing_view(T);
            const double axis = V.row(building_detail::V3{0, V.ground(0, sec.ny + 0.5).y, sec.height});
            const building_detail::V3 ray = V.ray();
            const double reach = sec.half * std::sqrt(ray.y * ray.y + ray.z * ray.z);
            const int want0 = static_cast<int>(std::ceil(axis - reach - 0.5)), want1 = static_cast<int>(std::floor(axis + reach - 0.5));
            const int x = T / 8;  // (west of the bracket)
            int y0 = T, y1 = -1;
            for (int y = 0; y < T; ++y)
                if (alpha(tile.get(x, y)) == 255) y0 = std::min(y0, y), y1 = std::max(y1, y);
            CHECK(y0 == want0 && y1 == want1, "at %d%s: a pipe from west to east shows rows %d to %d, not %d to %d (a cylinder of radius %.0f, %.0f up)", T,
                  first ? " in the first view" : "", y0, y1, want0, want1, sec.half, sec.height);
        }
    }
    // Trees too: as tall as in the first view (the rows of a picture over its foot: on average to a pixel, each to three),
    // every crown less tall, and on average over the rows the view gives a crown round in its north-south section (the
    // rows of its middles 0.79 of those of the first view; its clumps keep their size, so the crown keeps a little more:
    // 0.70 to 0.92 of the rows of its leaves); the shadow, cast by the view's light as level discs, wider than deep, and
    // more so than in the first view
    for (const int T : tile_sizes()) {
        const Tint tint{0, 6, 0};
        const DetailSet now(View::top, tint, 6, T), first(View::top, tint, 6, T, true);
        std::set<uint32_t> leaves;
        {
            const Inks foliage = foliage_inks(tint);
            for (int k = 0; k < 3; ++k) leaves.insert(foliage.ramps[static_cast<std::size_t>(k)].begin(), foliage.ramps[static_cast<std::size_t>(k)].end());
        }
        const auto crown_rows = [&](const Detail& d) {
            int y0 = d.image.height, y1 = -1;
            for (int y = 0; y < d.image.height; ++y)
                for (int x = 0; x < d.image.width; ++x)
                    if (alpha(d.image.get(x, y)) == 255 && leaves.count(d.image.get(x, y))) y0 = std::min(y0, y), y1 = std::max(y1, y);
            return y1 - y0 + 1;
        };
        // the shadow: the pixels of its two steps, across and down
        const auto shadow_span = [&](const Detail& d, int& across, int& down) {
            const uint32_t dark = thing_shadow(tint) & 0xFFFFFFu;
            int x0 = d.image.width, x1 = -1, y0 = d.image.height, y1 = -1;
            for (int y = 0; y < d.image.height; ++y)
                for (int x = 0; x < d.image.width; ++x) {
                    const uint32_t c = d.image.get(x, y);
                    if ((c & 0xFFFFFFu) == dark && (alpha(c) == 92 || alpha(c) == 46)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            across = x1 - x0 + 1, down = y1 - y0 + 1;
        };
        int trees = 0, taller = 0, crowned = 0, flat = 0;
        double rise = 0, ratio = 0;
        for (std::size_t k = 0; k < now.details().size(); ++k) {
            const Detail &a = now.details()[k], &b = first.details()[k];
            if (a.kind != "tree") continue;
            ++trees;
            rise += a.foot_y - b.foot_y;
            taller += std::abs(a.foot_y - b.foot_y) > 3;
            crowned += crown_rows(a) >= crown_rows(b);
            ratio += static_cast<double>(crown_rows(a)) / crown_rows(b);
            int wa = 0, da = 0, wb = 0, db = 0;
            shadow_span(a, wa, da);
            shadow_span(b, wb, db);
            flat += !(wa >= 1.6 * da && wa * db > wb * da);
        }
        rise /= std::max(1, trees), ratio /= std::max(1, trees);
        CHECK(trees >= 16 && taller == 0 && std::fabs(rise) <= 1.0, "at %d: of %d trees, %d stand more than three pixels taller or shorter than in the first view (%.2f on average)",
              T, trees, taller, rise);
        CHECK(crowned == 0 && ratio >= 0.70 && ratio <= 0.92, "at %d: %d crowns are as tall as in the first view or taller; on average a crown shows %.2f of the rows it showed",
              T, crowned, ratio);
        CHECK(flat == 0, "at %d: the shadows of %d trees are not wider than deep, or not more so than in the first view", T, flat);
    }
}

TEST_SUITE(objects_loop) {
    const Tint dusk{find_biome("twilight"), 2, 0}, day{0, 2, 0};
    Building lamp;
    lamp.kind = "lamp", lamp.x = 1, lamp.y = 1, lamp.w = 1, lamp.h = 1;
    for (const int make : {0, 1})
        for (const int T : tile_sizes()) {
            lamp.wall = make;
            const std::string what = std::string(make ? "an electric lamp" : "a lantern") + " at " + std::to_string(T);
            CHECK(object_moves(lamp, dusk, 2) && !object_moves(lamp, day, 2), "%s: moves by day, or not at dusk", what.c_str());
            CHECK(object_frames({lamp}, dusk, 2) == kSmokeFrames && object_frames({lamp}, day, 2) == 1, "%s: %d frames at dusk, %d by day", what.c_str(),
                  object_frames({lamp}, dusk, 2), object_frames({lamp}, day, 2));
            std::set<uint64_t> looks;
            for (int f = 0; f < kSmokeFrames; ++f) looks.insert(image_hash(draw_object(lamp, dusk, 2, 0, f, T)));
            CHECK(looks.size() > 1, "%s: its light does not flicker at dusk", what.c_str());
            // the loop comes round: every frame f is frame f + 8 and f + 16 (and f - 8)
            int off_loop = 0;
            for (int f = 0; f < kSmokeFrames; ++f) {
                const Image one = draw_object(lamp, dusk, 2, 0, f, T);
                off_loop += draw_object(lamp, dusk, 2, 0, f + kSmokeFrames, T).rgba != one.rgba || draw_object(lamp, dusk, 2, 0, f + 2 * kSmokeFrames, T).rgba != one.rgba ||
                            draw_object(lamp, dusk, 2, 0, f - kSmokeFrames, T).rgba != one.rgba;
            }
            CHECK(off_loop == 0, "%s: %d frames of the loop are not those %d frames later or earlier (frame %d is not frame 0)", what.c_str(), off_loop, kSmokeFrames,
                  kSmokeFrames);
            for (int f = 1; f < kSmokeFrames; ++f)
                CHECK(draw_object(lamp, day, 2, 0, f, T).rgba == draw_object(lamp, day, 2, 0, 0, T).rgba, "%s: by day its frame %d is not frame 0", what.c_str(), f);
        }
    // a boiler lets off steam and an engine turns, in every world: every frame of the loop another, frame f + 8 is frame
    // f; the flywheel itself moves (its middle stays, its spokes turn)
    for (const Building& kind : {Building{"boiler", 1, 1, 3, 1}, Building{"engine", 1, 1, 3, 1}, Building{"engine", 1, 1, 2, 2}})
        for (const Tint& world : {day, dusk})
            for (const int T : tile_sizes()) {
                const std::string what = (kind.kind == "engine" ? "an " : "a ") + kind.kind + " " + std::to_string(kind.w) + " x " + std::to_string(kind.h) + " at " + std::to_string(T);
                CHECK(object_moves(kind, world, 2) && object_frames({kind}, world, 2) == kSmokeFrames, "%s: it does not move, or has %d frames", what.c_str(),
                      object_frames({kind}, world, 2));
                std::set<uint64_t> looks;
                int off_loop = 0;
                for (int f = 0; f < kSmokeFrames; ++f) {
                    const Image one = draw_object(kind, world, 2, 1, f, T);
                    looks.insert(image_hash(one));
                    off_loop += draw_object(kind, world, 2, 1, f + kSmokeFrames, T).rgba != one.rgba || draw_object(kind, world, 2, 1, f - kSmokeFrames, T).rgba != one.rgba;
                }
                CHECK(looks.size() == static_cast<std::size_t>(kSmokeFrames) && off_loop == 0, "%s: %zu different frames of %d, %d frames not those %d later", what.c_str(),
                      looks.size(), kSmokeFrames, off_loop, kSmokeFrames);
                if (kind.kind != "engine") continue;
                // the wheel: the pixels inside its rim differ from frame to frame, and frame 8 is frame 0 there too
                const Building s = settled_object(kind, 2);
                const std::vector<building_detail::Round> rounds = building_detail::round_things(building_detail::scale_of(T), s, 0);
                if (rounds.empty() || rounds[0].what != building_detail::Round::wheel) {
                    CHECK(false, "%s: no wheel among its round things", what.c_str());
                    continue;
                }
                const building_detail::Round& w = rounds[0];
                const int M = object_reach("engine", T), r = static_cast<int>(w.r - w.rim) - 1;
                const auto wheel = [&](int f) {
                    const Image img = draw_object(kind, world, 2, 1, f, T);
                    std::vector<uint32_t> px;
                    for (int y = -r; y <= r; ++y)
                        for (int x = -r; x <= r; ++x)
                            if (x * x + y * y <= r * r) px.push_back(img.get(static_cast<int>(std::floor(w.x)) + M + x, static_cast<int>(std::floor(w.y)) + M + y));
                    return px;
                };
                int moved = 0;
                for (int f = 0; f + 1 < kSmokeFrames; ++f) moved += wheel(f) != wheel(f + 1);
                CHECK(moved == kSmokeFrames - 1 && wheel(0) == wheel(kSmokeFrames), "%s: its wheel moves in %d of %d steps of the loop", what.c_str(), moved, kSmokeFrames - 1);
            }
    // what does not move has one frame, in every world
    for (const Building& kind : {Building{"crate", 1, 1, 1, 1}, Building{"barrel", 1, 1, 1, 1}, Building{"sign", 1, 1, 2, 1}, Building{"goods", 1, 1, 3, 2},
                                 Building{"tank", 1, 1, 2, 2}, Building{"machine", 1, 1, 3, 2}}) {
        CHECK(object_frames({kind}, dusk, 2) == 1 && object_frames({kind}, day, 2) == 1, "a %s moves", kind.kind.c_str());
        CHECK(draw_object(kind, dusk, 2, 1, 5).rgba == draw_object(kind, dusk, 2, 1, 0).rgba, "a %s is not the same in every frame", kind.kind.c_str());
    }
    // the frames of what stands: the longest loop of its buildings and objects
    Building hall;
    hall.kind = "hall", hall.x = 4, hall.y = 0, hall.w = 6, hall.h = 6, hall.smoke = 0;
    CHECK(standing_frames({hall}, {}, dusk, 2) == 1 && standing_frames({hall}, {lamp}, dusk, 2) == kSmokeFrames && standing_frames({hall}, {lamp}, day, 2) == 1,
          "the frames of what stands are not the longest loop of its parts");
}

TEST_SUITE(objects_maps) {
    MapSpec spec;
    std::string error;
    const bool ok = read_map(kYard, spec, error);
    CHECK(ok, "the yard does not read: %s", error.c_str());
    if (!ok) return;
    CHECK(spec.objects.size() == 6 && spec.buildings.size() == 2, "the yard reads with %zu objects and %zu buildings", spec.objects.size(), spec.buildings.size());
    if (spec.objects.size() != 6) return;
    // a size left out is the kind's own; the choices as written
    CHECK(spec.objects[0].w == 1 && spec.objects[0].h == 1 && spec.objects[4].w == 3 && spec.objects[4].h == 1 && spec.objects[3].w == 2,
          "the sizes of the objects are read wrongly");
    const std::vector<Building>& read = spec.objects;
    CHECK(object_choice(read[1], "make") == 1 && object_choice(read[1], "paint") == 2 && object_choice(read[3], "points") == 1 && read[5].seed == 9 &&
              object_choice(read[0], "stack") == -1,
          "the choices of the objects are read wrongly");
    // written and read back: the same map; the own size not written
    const std::string text = write_map(spec);
    MapSpec back;
    CHECK(read_map(text, back, error) && back.objects == spec.objects && back.buildings == spec.buildings && back.layers[0].ground == spec.layers[0].ground,
          "the yard does not read back as the same map: %s", error.c_str());
    CHECK(has(text, "object crate 1 6\n") && has(text, "object barrel 3 6 make drum count 2 paint red\n") && has(text, "object sign 7 7 2 1 shows arrow points west\n") &&
              has(text, "object goods 15 6 seed 9\n") == false && has(text, "object goods 15 6 1 1 seed 9\n"),
          "the objects as text:\n%s", text.c_str());

    // baked: one layer of what stands, after the ground; every frame of the map baked is the map drawn whole
    for (const int T : {32, 16}) {
        spec.tile = T;
        const Baked b = bake(spec);
        CHECK(b.layers.size() == 2 && b.layers[1].whole && !b.layers[1].poles && b.layers[1].name == "standing", "at %d: the yard bakes into %zu layers", T, b.layers.size());
        CHECK(b.frames == kSmokeFrames && b.objects.size() == 6 && object_choice(static_cast<const Building&>(b.objects[0]), "stack") >= 0,
              "at %d: %d frames; the objects of the baked map", T, b.frames);
        for (int f = 0; f < kSmokeFrames; ++f) {
            const long diff = differing_pixels(b.picture(f), render_map(spec, f));
            CHECK(diff == 0, "at %d, frame %d: the yard baked differs from the yard drawn whole in %ld pixels", T, f, diff);
        }
        // the files: the JSON lists the objects with their choices, the map for Tiled has them as objects
        const std::string json = baked_json(b, "yard"), tmx = baked_tmx(b, "yard");
        CHECK(has(json, "\"kind\": \"standing\"") && has(json, "\"objects\": [\n    {\"kind\": \"crate\", \"x\": 1, \"y\": 6, \"w\": 1, \"h\": 1, \"make\": ") &&
                  has(json, "\"kind\": \"sign\", \"x\": 7, \"y\": 7, \"w\": 2, \"h\": 1, \"shows\": \"arrow\", \"points\": \"west\""),
              "at %d: the JSON does not list the objects", T);
        CHECK(has(tmx, "<objectgroup") && has(tmx, "name=\"goods\" type=\"goods\" x=\"" + std::to_string(11 * T) + "\" y=\"" + std::to_string(6 * T) + "\" width=\"" +
                                                       std::to_string(3 * T) + "\" height=\"" + std::to_string(1 * T) + "\"") &&
                  has(tmx, "<property name=\"high\" value=\"3\"/>") && has(tmx, "nextobjectid=\"7\""),
              "at %d: the map for Tiled does not list the objects", T);
    }
    spec.tile = 32;

    // a lamp in front of a building stands in front of it: drawn after it, over it
    {
        MapSpec street = spec;
        street.objects = {spec.objects[2]};
        street.buildings = {spec.buildings[0]};
        street.objects[0].x = 3, street.objects[0].y = 5;  // in the street before the house's door
        CHECK(check_map(street, error), "a lamp before a house is refused: %s", error.c_str());
        const Image house = draw_standing(street.buildings, {}, street.W, street.H, tint_of(street), street.seed, 1, 0);
        const Image both = draw_standing(street.buildings, street.objects, street.W, street.H, tint_of(street), street.seed, 1, 0);
        const Image lamp = draw_standing({}, street.objects, street.W, street.H, tint_of(street), street.seed, 1, 0);
        int over = 0, under = 0;
        for (int y = 0; y < both.height; ++y)
            for (int x = 0; x < both.width; ++x)
                if (alpha(lamp.get(x, y)) == 255 && alpha(house.get(x, y)) == 255) (both.get(x, y) == lamp.get(x, y) ? over : under)++;
        CHECK(over > 20 && under == 0, "a lamp before a house: %d of its pixels over the house, %d under it", over, under);
    }

    // no thing of the detail layer stands on an object, or comes near what it draws
    {
        MapSpec dressed = spec;
        dressed.details = 3;
        dressed.biome = "temperate";
        const Baked d = bake(dressed);
        const Image objects = draw_standing({}, dressed.objects, dressed.W, dressed.H, tint_of(dressed), dressed.seed, dressed.weather, 0);
        int on = 0;
        for (const BakedPlaced& p : d.placed) {
            const BakedThing& t = d.thing[static_cast<std::size_t>(p.thing)];
            const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y;
            bool hit = false;
            for (int y = std::max(0, y0); y < std::min(objects.height, y0 + t.h) && !hit; ++y)
                for (int x = std::max(0, x0); x < std::min(objects.width, x0 + t.w) && !hit; ++x) hit = alpha(objects.get(x, y)) != 0;
            on += hit;
        }
        CHECK(!d.placed.empty() && on == 0, "%zu things placed, %d of them on an object or its shadow", d.placed.size(), on);
        CHECK(differing_pixels(d.picture(0), render_map(dressed, 0)) == 0, "the dressed yard baked is not the yard drawn whole");
    }

    // what is refused, and why: off the map, of a size its kind has not, on a building's tile or another object's
    struct Wrong {
        const char* line;
        const char* says;
    };
    const Wrong wrong[] = {
        {"object crate 19 1", "does not lie inside the map"},
        {"object crate 1 1 2 2", "is 2 x 2 tiles; a crate is 1 x 1 tiles"},
        {"object goods 1 1 4 1", "are 4 x 1 tiles; goods are 1 x 1 to 3 x 1 tiles"},
        {"object goods 1 1 3 2", "are 3 x 2 tiles; goods are 1 x 1 to 3 x 1 tiles"},
        {"object anvil 1 1", "no kind of object called 'anvil'"},
        {"object lamp 1 1 make gas", "'gas' is not a make of a lamp"},
        {"object lamp 1 1 colour red", "'colour' is not a choice of a lamp"},
        {"object lamp 1 1 make", "has no value"},
        {"object crate 1 1 1", "size is two whole numbers"},
        {"object crate 7 2", "stands on a tile of the house at 6, 1"},
        {"object goods 1 1 3 1\nobject barrel 3 1", "the barrel at 3, 1 stands on a tile of the goods at 1, 1"},
        {"object boiler 1 1 5 1", "is 5 x 1 tiles; a boiler is 2 x 1 to 4 x 1 tiles"},
        {"object boiler 1 1 4 2", "is 4 x 2 tiles; a boiler is 2 x 1 to 4 x 1 tiles"},
        {"object boiler 1 1 size huge", "'huge' is not a size of a boiler"},
        {"object engine 1 1 1 1", "is 1 x 1 tiles; an engine is 2 x 1 to 3 x 1 tiles"},
        {"object tank 1 1 3 3", "is 3 x 3 tiles; a tank is 1 x 1 to 3 x 2 tiles"},
        {"object tank 1 1 high 5", "'5' is not a high of a tank"},
        {"object machine 1 1 body round", "'round' is not a body of a machine"},
        {"object engine 1 1 colour red", "'colour' is not a choice of an engine"},
        {"object machine 1 1 5 3", "is 5 x 3 tiles; a machine is 1 x 1 to 4 x 2 tiles"},
        {"object machine 1 1 4 3", "is 4 x 3 tiles; a machine is 1 x 1 to 4 x 2 tiles"},
    };
    for (const Wrong& w : wrong) {
        const std::string bad = "view top\nbuilding house 6 1 4 4\n" + std::string(w.line) + "\nlayer town\n" + std::string(20, '2') + "\n" + std::string(20, '2') + "\n" +
                                std::string(20, '2') + "\n" + std::string(20, '2') + "\n" + std::string(20, '2') + "\n" + std::string(20, '2') + "\n";
        MapSpec s;
        std::string e;
        const bool read = read_map(bad, s, e);
        CHECK(!read && has(e, w.says), "the line \"%s\" is %s (%s)", w.line, read ? "read" : "refused, but not as it should be", e.c_str());
        const bool alone = std::string(w.line).find('\n') == std::string::npos && !has(w.says, "stands on");
        if (alone) CHECK(e.rfind("line 3:", 0) == 0, "the error for \"%s\" does not name its line: %s", w.line, e.c_str());
    }
    // the sample maps' objects: on the town's quay and streets and by the works' doors, off the lines and the buildings,
    // the way in to every hall clear: no object on its door's tiles, nor a tile either side of them, in front of it
    for (const uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL, 5ULL})
        for (const char* scene : {"town", "works"}) {
            MapSpec s;
            sample_map(scene, seed, s);
            CHECK(check_map(s, error), "%s, seed %d: %s", scene, static_cast<int>(seed), error.c_str());
            int on_line = 0, kinds = 0, blocking = 0;
            std::set<std::string> seen;
            for (const Building& o : s.objects) {
                seen.insert(o.kind);
                for (const MapLines& l : s.lines)
                    for (int j = o.y; j < o.y + o.h; ++j)
                        for (int i = o.x; i < o.x + o.w; ++i) on_line += l.on[static_cast<std::size_t>(j) * s.W + i] != 0;
                for (const Building& h : s.buildings) {
                    if (h.kind != "hall") continue;
                    const BuildingOpening door = building_openings(h, s.seed)[0];
                    const int d0 = door.x0 / 32 - 1, d1 = (door.x1 - 1) / 32 + 1, y = h.y + h.h;
                    blocking += o.x < d1 + 1 && o.x + o.w > d0 && o.y <= y + 1 && o.y + o.h > y;
                }
            }
            kinds = static_cast<int>(seen.size());
            const bool town = std::string(scene) == "town";
            CHECK(on_line == 0 && blocking == 0 &&
                      (town ? seen.count("lamp") && seen.count("sign")
                            : seen.count("goods") && seen.count("boiler") && seen.count("tank") && seen.count("engine") && seen.count("machine") && kinds == 5),
                  "%s, seed %d: %zu objects of %d kinds, %d tiles of them on a line, %d before a door", scene, static_cast<int>(seed), s.objects.size(), kinds, on_line,
                  blocking);
            if (town) {
                // no lamp before a door: in the columns of the door of the house just north of it, or a column either side
                int before_door = 0, lamps = 0;
                for (const Building& o : s.objects) {
                    if (o.kind != "lamp") continue;
                    ++lamps;
                    for (const Building& h : s.buildings) {
                        if (h.kind != "house" || h.y + h.h > o.y || h.y + h.h < o.y - 3 || o.x < h.x - 1 || o.x > h.x + h.w) continue;
                        const BuildingOpening door = building_openings(h, s.seed)[0];
                        if (o.x >= door.x0 / 32 - 1 && o.x <= (door.x1 - 1) / 32 + 1) {
                            ++before_door;
                            CHECK(false, "town, seed %d: the lamp at %d, %d stands before the door of the house at %d, %d", static_cast<int>(seed), o.x, o.y, h.x, h.y);
                        }
                    }
                }
                CHECK(lamps >= 8 && before_door == 0, "town, seed %d: %d lamps, %d before a door", static_cast<int>(seed), lamps, before_door);
                continue;
            }
            // the works: every machine of the yard is met by a copper pipe that ends beside it and runs on into it, and none
            // stands on the walk (tread plate from the apron down to the canal)
            std::vector<int> met(s.objects.size(), 0);
            for (std::size_t k = 0; k < s.lines.size(); ++k) {
                if (s.lines[k].kind != "pipe") continue;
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
            int unmet = 0, plant = 0, on_walk = 0;
            for (const Building& o : s.objects)
                for (int j = std::max(o.y, 11); j < o.y + o.h; ++j)
                    for (int i = o.x; i < o.x + o.w; ++i) {
                        const auto corner = [&](int x, int y) { return s.layers[0].ground[static_cast<std::size_t>(y) * (s.W + 1) + x]; };
                        on_walk += corner(i, j) == 3 && corner(i + 1, j) == 3 && corner(i, j + 1) == 3 && corner(i + 1, j + 1) == 3;
                    }
            CHECK(on_walk == 0, "works, seed %d: %d tiles of objects on the walk or round the pit", static_cast<int>(seed), on_walk);
            for (std::size_t o = 0; o < s.objects.size(); ++o) {
                if (!object_takes_pipes(s.objects[o].kind)) continue;
                ++plant;
                if (met[o] != 1) {
                    ++unmet;
                    CHECK(false, "works, seed %d: the %s at %d, %d is met by %d pipes", static_cast<int>(seed), s.objects[o].kind.c_str(), s.objects[o].x, s.objects[o].y, met[o]);
                }
            }
            CHECK(plant >= 5 && unmet == 0, "works, seed %d: %d machines in the yard, %d not met by a pipe", static_cast<int>(seed), plant, unmet);
        }
    // a yard of plant: read, written back the same; baked, the map drawn whole; the pipe that ends beside the engine runs
    // on into it, at both its ends
    {
        MapSpec plant;
        CHECK(read_map(kPlant, plant, error), "the yard of plant does not read: %s", error.c_str());
        if (plant.objects.size() == 5) {
            const std::vector<Building>& po = plant.objects;
            CHECK(po[2].w == 3 && po[2].h == 1 && po[4].w == 2 && po[4].h == 1 && object_choice(po[1], "high") == 2 && object_choice(po[3], "body") == 1 &&
                      object_choice(po[0], "fire") == 1 && object_choice(po[0], "size") == 1,
                  "the sizes or choices of the plant are read wrongly");
            const std::string text = write_map(plant);
            MapSpec back;
            CHECK(read_map(text, back, error) && back.objects == plant.objects && back.lines.size() == 1 && back.lines[0].on == plant.lines[0].on,
                  "the yard of plant does not read back as the same map: %s", error.c_str());
            CHECK(has(text, "object boiler 1 7 4 1 make lagged stack brick fire east size large\n") && has(text, "object engine 11 7 bed iron wheel west paint blue\n") &&
                      has(text, "object machine 19 7\n") && has(text, "object tank 7 6 3 2 high 4 roof cone paint red\n"),
                  "the plant as text:\n%s", text.c_str());
            const LineGrid g = line_grid(plant, 0);
            CHECK(g.mask(11, 8) == (kLineN | kLineE) && g.mask(13, 8) == (kLineN | kLineW) && g.mask(12, 8) == (kLineE | kLineW),
                  "the pipe beside the engine: masks %d, %d, %d (it should run on into the engine at both its ends)", g.mask(11, 8), g.mask(12, 8), g.mask(13, 8));
            for (const int T : {32, 16}) {
                plant.tile = T;
                const Baked b = bake(plant);
                CHECK(b.frames == kSmokeFrames, "the plant at %d has %d frames (a boiler and an engine move)", T, b.frames);
                for (const int f : {0, 3, 7}) {
                    const long diff = differing_pixels(b.picture(f), render_map(plant, f));
                    CHECK(diff == 0, "the plant at %d, frame %d: baked and drawn whole differ in %ld pixels", T, f, diff);
                }
                CHECK(has(baked_json(b, "plant"), "\"kind\": \"boiler\", \"x\": 1, \"y\": 7, \"w\": 4, \"h\": 1, \"make\": \"lagged\", \"stack\": \"brick\", \"fire\": \"east\", \"size\": \"large\""),
                      "at %d: the JSON does not list the boiler with its choices", T);
            }
        } else {
            CHECK(false, "the yard of plant reads with %zu objects", plant.objects.size());
        }
    }

    // a thin object keeps no more than its own pixels clear: a lamp keeps clear less than a third of the box round it
    // and its shadow (the keep-out it had before); the town keeps most of its things; still no thing covers an object
    {
        Building lamp;
        lamp.kind = "lamp", lamp.x = 2, lamp.y = 4, lamp.w = 1, lamp.h = 1, lamp.wall = 0;
        const std::vector<uint8_t> off = object_keep_out({lamp}, 6, 6, Tint{0, 2, 0}, 2, 0, 32);
        long kept = 0;
        for (const uint8_t v : off) kept += v;
        const double high = 92.0 + 2, box = (32 + 8 + std::ceil(0.4 * high)) * (32 + high + 8 + std::ceil(0.2 * high));
        CHECK(kept > 100 && kept * 3 < box, "a lamp keeps %ld pixels clear, of a box of %.0f round it and its shadow", kept, box);
        for (const uint64_t seed : {1ULL, 2ULL}) {
            MapSpec town;
            sample_map("town", seed, town);
            const Baked with = bake(town);
            MapSpec bare = town;
            bare.objects.clear();
            const Baked without = bake(bare);
            CHECK(with.placed.size() * 100 >= without.placed.size() * 80, "town, seed %d: %zu things with its objects, %zu without them",
                  static_cast<int>(seed), with.placed.size(), without.placed.size());
            const Image objects = draw_standing({}, town.objects, town.W, town.H, tint_of(town), town.seed, town.weather, 0, town.tile);
            int on = 0;
            for (const BakedPlaced& p : with.placed) {
                const BakedThing& t = with.thing[static_cast<std::size_t>(p.thing)];
                const int x0 = p.x - t.foot_x, y0 = p.y - t.foot_y;
                bool hit = false;
                for (int y = std::max(0, y0); y < std::min(objects.height, y0 + t.h) && !hit; ++y)
                    for (int x = std::max(0, x0); x < std::min(objects.width, x0 + t.w) && !hit; ++x) hit = alpha(objects.get(x, y)) != 0;
                on += hit;
            }
            CHECK(on == 0, "town, seed %d: %d things on an object or its shadow", static_cast<int>(seed), on);
        }
    }

    // a building may not stand on an object's tile either, nor a pole
    {
        MapSpec s = spec;
        Building over = s.buildings[0];
        over.x = 0, over.y = 2, over.w = 4, over.h = 5;
        s.buildings = {over};
        CHECK(!check_map(s, error) && has(error, "the crate at 1, 6 stands on a tile of the house at 0, 2"), "an object under a house: %s", error.c_str());
        s = spec;
        s.poles = {PoleLine{{{6, 5}, {6, 8}}}};
        CHECK(!check_map(s, error) && has(error, "the pole at 6, 5 stands on the lamp at 6, 5"), "a pole on a lamp: %s", error.c_str());
    }
}

TEST_SUITE(lines_patterns) {
    const LineKind& wall = *find_line_kind("wall");
    CHECK(wall.patterns == 4, "the wall has %d patterns", wall.patterns);
    for (const LineKind& k : line_kinds())
        if (std::string(k.name) != "wall") CHECK(k.patterns == 1, "a %s has patterns", k.name);
    // every pattern differs from the plain tile, and from the others, at every size, each way
    for (const int T : tile_sizes()) {
        LineLook look;
        look.kind = "wall";
        look.tile = T;
        look.tint = Tint{0, 4, 0};
        look.seed = 4;
        LineDrawer d(look);
        for (const uint8_t m : {static_cast<uint8_t>(kLineE | kLineW), static_cast<uint8_t>(kLineN | kLineS)}) {
            std::set<uint64_t> looks;
            for (int p = 0; p < d.patterns(); ++p) looks.insert(image_hash(d.tile(LineTile{m, 0, static_cast<uint8_t>(p)})));
            CHECK(static_cast<int>(looks.size()) == d.patterns(), "at %d, mask %d: of %d patterns %zu differ", T, m, d.patterns(), looks.size());
            // a pattern does not go with a fitting, nor on a tile that is not straight
            CHECK(d.tile(LineTile{m, 1, 2}).rgba == d.tile(LineTile{m, 1, 0}).rgba && d.tile(LineTile{kLineN | kLineE, 0, 2}).rgba == d.tile(LineTile{kLineN | kLineE, 0, 0}).rgba,
                  "at %d: a pattern changes a tile with a fitting, or a corner", T);
        }
    }
    // at 16 pixels every two patterns differ clearly, each way and in a few worlds: in enough pixels whose lightness
    // differs markedly (more than 24 of 255), not by stones relaid among stones of the same tones (which the patterns
    // of round 14a did, too subtly: 14 and 0 such pixels between the closest two of them)
    const auto luma = [](uint32_t c) {
        if ((c >> 24) == 0) return -100.0;
        return 0.2126 * static_cast<double>(c & 0xFF) + 0.7152 * static_cast<double>((c >> 8) & 0xFF) + 0.0722 * static_cast<double>((c >> 16) & 0xFF);
    };
    for (const uint64_t seed : {1ULL, 4ULL, 9ULL})
        for (const char* biome : {"temperate", "autumn", "twilight"}) {
            LineLook look;
            look.kind = "wall";
            look.tile = 16;
            look.tint = Tint{find_biome(biome), seed, 0};
            look.seed = seed;
            LineDrawer d(look);
            for (const uint8_t m : {static_cast<uint8_t>(kLineE | kLineW), static_cast<uint8_t>(kLineN | kLineS)}) {
                std::vector<Image> tiles;
                for (int p = 0; p < d.patterns(); ++p) tiles.push_back(d.tile(LineTile{m, 0, static_cast<uint8_t>(p)}));
                int least = 1 << 30, pa = 0, pb = 0;
                for (int a = 0; a < d.patterns(); ++a)
                    for (int b = a + 1; b < d.patterns(); ++b) {
                        int n = 0;
                        for (int y = 0; y < 16; ++y)
                            for (int x = 0; x < 16; ++x) n += std::fabs(luma(tiles[static_cast<std::size_t>(a)].get(x, y)) - luma(tiles[static_cast<std::size_t>(b)].get(x, y))) > 24;
                        if (n < least) least = n, pa = a, pb = b;
                    }
                const int need = m == (kLineE | kLineW) ? 24 : 10;
                CHECK(least >= need, "the wall at 16, seed %d, %s, mask %d: patterns %d and %d differ markedly in %d pixels (at least %d wanted)", static_cast<int>(seed), biome,
                      m, pa, pb, least, need);
            }
        }
    // a long straight wall in a baked map: at least two patterns along it, each way; the map baked is the map drawn whole
    MapSpec spec;
    spec.W = 16;
    spec.H = 12;
    spec.seed = 8;
    spec.style = 0;
    spec.details = 0;
    spec.layers = {{"top", std::vector<uint8_t>(static_cast<std::size_t>(17 * 13), 4)}};
    MapLines line;
    line.kind = "wall";
    line.on.assign(static_cast<std::size_t>(16 * 12), 0);
    for (int i = 1; i <= 14; ++i) line.on[static_cast<std::size_t>(3 * 16 + i)] = 1;  // from west to east
    for (int j = 3; j <= 11; ++j) line.on[static_cast<std::size_t>(j * 16 + 14)] = 1;  // and down the east side
    spec.lines = {line};
    std::string why;
    CHECK(check_map(spec, why), "the wall is refused: %s", why.c_str());
    for (const int T : tile_sizes()) {
        spec.tile = T;
        const Baked b = bake(spec);
        if (b.layers.size() != 2) {
            CHECK(false, "at %d: the wall bakes into %zu layers", T, b.layers.size());
            continue;
        }
        const BakedLayer& layer = b.layers[1];
        std::set<int> ew, ns;
        for (int j = 0; j < spec.H; ++j)
            for (int i = 0; i < spec.W; ++i) {
                const int k = layer.index[static_cast<std::size_t>(j * spec.W + i)];
                if (k < 0) continue;
                const LineTile& t = layer.line[static_cast<std::size_t>(k)];
                if (t.variant == 0 && t.mask == (kLineE | kLineW)) ew.insert(t.pattern);
                if (t.variant == 0 && t.mask == (kLineN | kLineS)) ns.insert(t.pattern);
            }
        CHECK(ew.size() >= 2 && ns.size() >= 2, "at %d: the straight wall shows %zu patterns from west to east and %zu from north to south", T, ew.size(), ns.size());
        CHECK(differing_pixels(b.picture(0), render_map(spec, 0)) == 0, "at %d: the wall baked is not the wall drawn whole", T);
        CHECK(has(baked_json(b, "wall"), "\"patterns\": 4") && has(baked_json(b, "wall"), "\"pattern\": "), "at %d: the JSON does not tell of the patterns", T);
    }
    // the patterns come from the seed and the place: the same again, others with another seed or another salt
    LineGrid g(16, 12);
    g.on = line.on;
    fit_fittings(g, wall, 8);
    LineGrid again = g, other = g, salted = g;
    fit_fittings(again, wall, 8);
    fit_fittings(other, wall, 9);
    fit_fittings(salted, wall, 8, 1);
    CHECK(again.pattern == g.pattern && other.pattern != g.pattern && salted.pattern != g.pattern, "the patterns do not come from the seed and the place");
    int off = 0;
    for (int j = 0; j < g.H; ++j)
        for (int i = 0; i < g.W; ++i) off += g.pattern[static_cast<std::size_t>(j * g.W + i)] != 0 && !straight_mask(g.mask(i, j));
    CHECK(off == 0, "%d tiles that are not straight have a pattern", off);
}
