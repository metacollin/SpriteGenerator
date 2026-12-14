// Tile generator checks for the detail layer and for weather:
//  * details_things: every thing is a picture cut to what is drawn, with its foot in it; the kinds, how they are held,
//    their shadows; a thing has the colours of its world; trees stand tall, in flat tones; the seed shapes the things
//    and the tint colours them
//  * details_scatter: top-down, each kind keeps to its ground and to its distance from the border; things gather in
//    drifts, keep out of each other's way and come in drawing order; trees stand thick on the floor of a forest; a
//    piece of a map agrees with the whole of it
//  * details_side: things stand on floors, hang from ceilings and trail over edges, with free air before them; trees
//    grow under the open sky alone, dripstone in the rock of a cave
//  * details_biomes: a biome colours the things of its world and has its own habits (leaves all over an autumn, no
//    mushrooms in a frost, dead trees alone in the ashlands); what is put still stands by the rules
//  * weather_materials: moss grows out of the joints, more of it with the years; what is laid out stays where it is
//  * weather_terrain: weathered stacks fit together from tiles; only what is built changes; levels mix in one stack
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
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

int alpha(uint32_t colour) { return static_cast<int>(colour >> 24); }

// every colour of the ramps of some materials
std::set<uint32_t> colours_of(const std::vector<const char*>& materials, const Tint& tint) {
    std::set<uint32_t> out;
    for (const char* name : materials) {
        const Inks inks = find_material(name)->inks(tint);
        for (const Ramp& r : inks.ramps) out.insert(r.begin(), r.end());
    }
    return out;
}

// is `name` one of the words of `list`?
bool listed(const char* list, std::string_view name) {
    const std::string_view all(list);
    std::size_t at = 0;
    while (at < all.size()) {
        std::size_t end = all.find(' ', at);
        if (end == std::string_view::npos) end = all.size();
        if (all.substr(at, end - at) == name) return true;
        at = end + 1;
    }
    return false;
}

const Ground& ground_at(const Grid& g, const std::vector<Ground>& stack, int x, int y) { return stack[g.v[static_cast<std::size_t>(y) * g.w + x]]; }

// Is every pixel of the map within `reach` of (x, y), in a square, of one ground with it? Two grounds of one
// material that stand equally high are one (deep water and shallow).
bool all_one(const Grid& g, const std::vector<Ground>& stack, int x, int y, int reach) {
    const Ground& me = ground_at(g, stack, x, y);
    for (int j = std::max(0, y - reach); j <= std::min(g.h - 1, y + reach); ++j)
        for (int i = std::max(0, x - reach); i <= std::min(g.w - 1, x + reach); ++i) {
            const Ground& other = ground_at(g, stack, i, j);
            if (other.material != me.material || other.raised != me.raised) return false;
        }
    return true;
}

// a piece of a grid
Grid window(const Grid& g, int x0, int y0, int w, int h) {
    Grid out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) out.v[static_cast<std::size_t>(y) * w + x] = g.v[static_cast<std::size_t>(y0 + y) * g.w + x0 + x];
    return out;
}

bool same_placed(const Placed& a, const Placed& b) { return a.detail == b.detail && a.x == b.x && a.y == b.y; }

bool same_list(const std::vector<Placed>& a, const std::vector<Placed>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!same_placed(a[i], b[i])) return false;
    return true;
}

// The things of `whole` (scattered over a map) and of `piece` (over a window of it, with its corner at (x0, y0))
// that stand at least `margin` pixels inside the window: how many there are, and how many the two do not share.
struct Agreement {
    int inside = 0, apart = 0;
};
Agreement agreement(const std::vector<Placed>& whole, const std::vector<Placed>& piece, int x0, int y0, int w, int h, int margin) {
    Agreement out;
    const auto inner = [&](int x, int y) { return x >= margin && y >= margin && x < w - margin && y < h - margin; };
    for (const Placed& p : whole) {
        if (!inner(p.x - x0, p.y - y0)) continue;
        ++out.inside;
        bool found = false;
        for (const Placed& q : piece) found = found || same_placed(q, Placed{p.detail, p.x - x0, p.y - y0});
        out.apart += !found;
    }
    for (const Placed& q : piece) {
        if (!inner(q.x, q.y)) continue;
        bool found = false;
        for (const Placed& p : whole) found = found || same_placed(q, Placed{p.detail, p.x - x0, p.y - y0});
        out.apart += !found;
    }
    return out;
}

// pairs of things that stand in each other's room
long crowded(const DetailSet& set, const std::vector<Placed>& placed) {
    long close = 0;
    for (std::size_t a = 0; a < placed.size(); ++a)
        for (std::size_t b = a + 1; b < placed.size(); ++b) {
            const long dx = placed[a].x - placed[b].x, dy = placed[a].y - placed[b].y;
            const long room = set.details()[static_cast<std::size_t>(placed[a].detail)].radius + set.details()[static_cast<std::size_t>(placed[b].detail)].radius;
            close += dx * dx + dy * dy < room * room;
        }
    return close;
}

// Pairs of things of which one stands before the other and hides it: of another kind, as tall or taller, with its
// foot less than its height in front of the other's.
long hidden(const DetailSet& set, const std::vector<Placed>& placed) {
    long pairs = 0;
    for (std::size_t a = 0; a < placed.size(); ++a)
        for (std::size_t b = 0; b < placed.size(); ++b) {
            const Detail& front = set.details()[static_cast<std::size_t>(placed[a].detail)];
            const Detail& back = set.details()[static_cast<std::size_t>(placed[b].detail)];
            if (a == b || front.flat || back.flat || front.kind == back.kind || placed[a].y < placed[b].y) continue;
            const int dx = std::abs(placed[a].x - placed[b].x);
            pairs += front.foot_y >= back.foot_y && placed[a].y - placed[b].y < front.foot_y && dx < front.radius + back.radius;
        }
    return pairs;
}

// what lies flat comes first, and each of the two groups from the back of the map to the front
long out_of_order(const DetailSet& set, const std::vector<Placed>& placed) {
    long wrong = 0;
    for (std::size_t i = 1; i < placed.size(); ++i) {
        const bool flat = set.details()[static_cast<std::size_t>(placed[i].detail)].flat, before = set.details()[static_cast<std::size_t>(placed[i - 1].detail)].flat;
        wrong += (flat && !before) || (flat == before && placed[i].y < placed[i - 1].y);
    }
    return wrong;
}

struct TopCase {
    const char* name;
    std::vector<Ground> stack;
    TileMap (*map)(uint64_t, const Staging&);
    bool wooded = false;  // most of it is forest: trees stand thick there, and it is not calm
};
std::vector<TopCase> top_cases() {
    return {{"top", top_grounds(), top_map},
            {"village", village_grounds(), village_map},
            {"badlands", badlands_grounds(), badlands_map},
            {"raised", raised_grounds(), [](uint64_t seed, const Staging& g) { return raised_map(seed, g); }},
            {"woods", woods_grounds(), woods_map, true},
            {"maze", woods_grounds(), maze_map},
            {"town", town_grounds(), town_map},
            {"winter", winter_grounds(), winter_map}};
}

bool is_tree(const Detail& d) { return d.kind == "tree" || d.kind == "pine" || d.kind == "bare tree"; }

// A map with the grounds 0 to n - 1 in blocks of two by two corners, picked by a hash.
TileMap patchwork(int W, int H, const Staging& g, uint64_t seed, int n) {
    TileMap m(W, H, g, seed);
    const FeatureRng r(seed, salt("details_test"));
    for (int j = 0; j <= H; ++j)
        for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(r.fork(static_cast<uint64_t>((i + 1) / 2) * 64 + static_cast<uint64_t>(j / 2)).below(n));
    return m;
}

bool built(const Ground& g) {
    const std::string_view name = g.material ? g.material->name : "";
    return name == "cobble" || name == "planks" || name == "brick" || name == "wall" || name == "mosaic" || name == "glazed" || name == "shingles" || name == "ashlar";
}

}  // namespace

TEST_SUITE(details_things) {
    struct Expect {
        const char* kind;
        Hold hold;
        bool flat;
        uint8_t suits;  // of all the things of the kind together
    };
    const uint8_t snow = kOnSnow;
    const std::vector<Expect> top = {
        {"boulder", Hold::stands, false, kOnBare | kOnGrass | snow}, {"stone", Hold::stands, false, kOnBare | kOnGrass | snow}, {"tall grass", Hold::stands, false, kOnGrass},
        {"dry grass", Hold::stands, false, kOnBare | snow},          {"flowers", Hold::stands, false, kOnGrass},                {"lily pads", Hold::stands, true, kOnWater},
        {"reeds", Hold::stands, false, kOnWater},                    {"puddle", Hold::stands, true, kOnBare},                   {"leaves", Hold::stands, true, kOnBare | kOnGrass | kOnWater},
        {"mushrooms", Hold::stands, false, kOnBare | kOnGrass},
        {"tree", Hold::stands, false, kOnBare | kOnGrass},           {"pine", Hold::stands, false, kOnBare | kOnGrass | snow},  {"bare tree", Hold::stands, false, kOnBare | kOnGrass | snow},
        {"bush", Hold::stands, false, kOnBare | kOnGrass},
    };
    const std::vector<Expect> side = {
        {"tuft", Hold::stands, false, kOnGrass}, {"flowers", Hold::stands, false, kOnGrass}, {"toadstools", Hold::stands, false, kOnBare | kOnGrass},
        {"stone", Hold::stands, false, kOnBare | kOnGrass}, {"vine", Hold::hangs, false, kOnBare}, {"creeper", Hold::trails, false, kOnBare},
        {"roots", Hold::hangs, false, kOnBare},  {"hanging moss", Hold::hangs, false, kOnBare},
        {"stalactite", Hold::hangs, false, kOnBare}, {"stalagmite", Hold::stands, false, kOnBare},
        {"tree", Hold::stands, false, kOnGrass}, {"pine", Hold::stands, false, kOnGrass}, {"bare tree", Hold::stands, false, kOnBare | kOnGrass},
        {"bush", Hold::stands, false, kOnGrass},
    };
    // the shadow of a thing: one dark colour (that of the style of its tint), in two steps of alpha
    const int kCore = 92, kFringe = 46;

    for (int v = 0; v < 2; ++v)
        for (int world = 0; world < 2; ++world) {
            const View view = v ? View::side : View::top;
            const uint64_t seed = 11 + static_cast<uint64_t>(world);
            const Tint tint{world, seed};
            const DetailSet set(view, tint, seed);
            const uint32_t shadow = thing_shadow(tint) & 0xFFFFFFu;
            const std::vector<Expect>& expect = v ? side : top;
            CHECK(set.view() == view, "view %d: the set says it is of the other view", v);

            const std::vector<std::string> kinds = set.kinds();
            CHECK(kinds.size() == expect.size(), "view %d: %zu kinds", v, kinds.size());
            CHECK(std::set<std::string>(kinds.begin(), kinds.end()).size() == kinds.size(), "view %d: a kind is named twice", v);

            long ragged = 0, footless = 0, unheld = 0, roomless = 0, unknown = 0, misplaced_foot = 0;
            for (const Detail& d : set.details()) {
                const Expect* e = nullptr;
                for (const Expect& x : expect)
                    if (d.kind == x.kind) e = &x;
                if (!e) {
                    ++unknown;
                    continue;
                }
                // cut to what is drawn, with one clear pixel around it
                int x0 = d.image.width, y0 = d.image.height, x1 = -1, y1 = -1;
                for (int y = 0; y < d.image.height; ++y)
                    for (int x = 0; x < d.image.width; ++x)
                        if (alpha(d.image.get(x, y)) != 0) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                ragged += !(x0 == 1 && y0 == 1 && x1 == d.image.width - 2 && y1 == d.image.height - 2);
                footless += !(d.foot_x >= 1 && d.foot_y >= 1 && d.foot_x <= d.image.width - 2 && d.foot_y <= d.image.height - 2);
                unheld += d.hold != e->hold || d.flat != e->flat || (d.suits & ~e->suits) != 0 || d.suits == 0;
                roomless += d.radius < 1 || d.radius > 24;
                // side view: what stands has its foot near the bottom of its picture (a few rows are sunk in the
                // ground), what hangs or trails near the top
                if (v == 1) misplaced_foot += d.hold == Hold::stands ? d.image.height - 1 - d.foot_y > 4 : d.foot_y > 5 || d.image.height - d.foot_y < 5;
            }
            CHECK(unknown == 0, "view %d: %ld things of a kind that is not expected", v, unknown);
            CHECK(ragged == 0, "view %d: %ld pictures are not cut to what is drawn", v, ragged);
            CHECK(footless == 0, "view %d: %ld things have their foot beside what is drawn", v, footless);
            CHECK(unheld == 0, "view %d: %ld things are held, lie or dressed as their kind is not", v, unheld);
            CHECK(roomless == 0, "view %d: %ld things take no room, or too much", v, roomless);
            CHECK(misplaced_foot == 0, "side view: %ld things have their foot at the wrong end", misplaced_foot);
            for (const Expect& e : expect) {
                int n = 0;
                uint8_t suits = 0;
                for (const Detail& d : set.details())
                    if (d.kind == e.kind) ++n, suits |= d.suits;
                CHECK(n >= 6, "view %d: %d things of kind %s", v, n, e.kind);
                CHECK(suits == e.suits, "view %d, %s: drawn for the grounds %d, not %d", v, e.kind, suits, e.suits);
                CHECK(std::find(kinds.begin(), kinds.end(), e.kind) != kinds.end(), "view %d: kinds() does not name %s", v, e.kind);
            }

            // A thing has the colours of its world: the share of its opaque pixels in the colours of the materials
            // it is made of (the rest are the in-between pixels of the smoothing, moss, flowers).
            struct Belongs {
                const char* kind;
                std::vector<const char*> materials;
                int percent;
            };
            // (The leaves of a tree are those of the hedges; its trunk is its own. Dripstone is the rock it grows from.)
            const std::vector<Belongs> belongs = v == 0 ? std::vector<Belongs>{{"boulder", {"cobble", "grass"}, 75}, {"stone", {"cobble", "grass"}, 85},
                                                                             {"tall grass", {"grass"}, 95},        {"dry grass", {"thatch"}, 95},
                                                                             {"tree", {"hedge", "grass"}, 90},     {"bush", {"hedge", "grass"}, 95}}
                                                        : std::vector<Belongs>{{"tuft", {"soil"}, 90},          {"stone", {"rock", "soil"}, 75}, {"vine", {"soil"}, 90},
                                                                               {"tree", {"hedge", "soil"}, 85}, {"bush", {"hedge", "soil"}, 95}, {"stalactite", {"rock"}, 95},
                                                                               {"stalagmite", {"rock"}, 95}};
            for (const Belongs& b : belongs) {
                const std::set<uint32_t> colours = colours_of(b.materials, tint);
                long opaque = 0, of_world = 0;
                for (const Detail& d : set.details()) {
                    if (d.kind != b.kind) continue;
                    for (int y = 0; y < d.image.height; ++y)
                        for (int x = 0; x < d.image.width; ++x)
                            if (alpha(d.image.get(x, y)) == 255) ++opaque, of_world += colours.count(d.image.get(x, y)) > 0;
                }
                CHECK(opaque > 0 && of_world * 100 >= opaque * b.percent, "view %d world %d, %s: %ld of %ld opaque pixels have the colours of the world", v, world, b.kind,
                      of_world, opaque);
            }

            // What has height: a tree stands taller than a bush. Both are drawn in flat tones, a few to a crown:
            // shading that runs smoothly would take hundreds of colours.
            long squat = 0, lanky = 0, blended = 0, tall_things = 0;
            for (const Detail& d : set.details()) {
                if (!is_tree(d) && d.kind != "bush") continue;
                ++tall_things;
                std::set<uint32_t> colours;
                for (int y = 0; y < d.image.height; ++y)
                    for (int x = 0; x < d.image.width; ++x)
                        if (alpha(d.image.get(x, y)) == 255) colours.insert(d.image.get(x, y));
                squat += is_tree(d) && d.foot_y < 24;
                lanky += d.kind == "bush" && d.foot_y > 24;
                blended += colours.size() > 40;
            }
            CHECK(tall_things >= 24 && squat == 0 && lanky == 0, "view %d: of %ld trees and bushes, %ld trees stand lower than 24 pixels and %ld bushes higher", v, tall_things,
                  squat, lanky);
            CHECK(blended == 0, "view %d: %ld trees and bushes are drawn in more than 40 colours", v, blended);

            // Top-down, what stands casts a shadow in two steps; that of a stone lies down and to the right of it.
            if (v == 0) {
                long unshaded = 0, wrong_way = 0;
                for (const Detail& d : set.details()) {
                    if (d.flat || d.kind == "reeds") continue;  // (reeds stand in water: a glint of them lies on it)
                    bool core = false, fringe = false;
                    double sx = 0, sy = 0, ox = 0, oy = 0;
                    long sn = 0, on = 0;
                    for (int y = 0; y < d.image.height; ++y)
                        for (int x = 0; x < d.image.width; ++x) {
                            const uint32_t c = d.image.get(x, y);
                            if (alpha(c) == 255) ox += x, oy += y, ++on;
                            if ((c & 0xFFFFFFu) != shadow || (alpha(c) != kCore && alpha(c) != kFringe)) continue;
                            (alpha(c) == kCore ? core : fringe) = true;
                            sx += x, sy += y, ++sn;
                        }
                    unshaded += !core || !fringe;
                    if ((d.kind == "boulder" || d.kind == "stone") && sn > 0 && on > 0) wrong_way += !(sx / sn > ox / on && sy / sn > oy / on);
                }
                CHECK(unshaded == 0, "world %d: %ld things that stand cast no shadow in two steps", world, unshaded);
                CHECK(wrong_way == 0, "world %d: the shadows of %ld stones do not lie down and to the right", world, wrong_way);
            }
        }

    // ---- the seed shapes the things, the tint colours them (and the style of the tint sizes the clumps of the
    // crowns: the cold world has the same style, that of seed 21)
    for (int v = 0; v < 2; ++v) {
        const View view = v ? View::side : View::top;
        // (a caller's tint has the seed of its world as a rule: the two must not cancel each other)
        const DetailSet first(view, Tint{0, 21}, 21), again(view, Tint{0, 21}, 21), next(view, Tint{0, 22}, 22), cold(view, Tint{1, 99, 21}, 21);
        const std::size_t n = first.details().size();
        CHECK(n > 0 && again.details().size() == n && next.details().size() == n && cold.details().size() == n, "view %d: sets of %zu, %zu, %zu and %zu things", v, n,
              again.details().size(), next.details().size(), cold.details().size());
        long same = 0, changed = 0, reshaped = 0, recoloured = 0;
        // the shape of a thing: the size of its picture, where its foot is, and what of it is opaque
        const auto same_shape = [](const Detail& a, const Detail& b) {
            bool shape = a.image.width == b.image.width && a.image.height == b.image.height && a.foot_x == b.foot_x && a.foot_y == b.foot_y && a.kind == b.kind;
            for (std::size_t k = 3; shape && k < a.image.rgba.size(); k += 4) shape = (a.image.rgba[k] == 255) == (b.image.rgba[k] == 255);
            return shape;
        };
        for (std::size_t i = 0; i < n && i < again.details().size() && i < next.details().size() && i < cold.details().size(); ++i) {
            const Detail& a = first.details()[i];
            const Detail& b = again.details()[i];
            const Detail& c = cold.details()[i];
            same += differing_pixels(a.image, b.image) == 0 && a.kind == b.kind && a.foot_x == b.foot_x && a.foot_y == b.foot_y && a.flat == b.flat && a.suits == b.suits &&
                    a.hold == b.hold && a.radius == b.radius;
            changed += !same_shape(a, next.details()[i]);
            // in another world: the same shape in other colours
            reshaped += !same_shape(a, c);
            recoloured += differing_pixels(a.image, c.image) != 0;
        }
        CHECK(same == static_cast<long>(n), "view %d: only %ld of %zu things come out the same twice", v, same, n);
        CHECK(changed * 4 >= static_cast<long>(n) * 3, "view %d: another seed changes the shape of only %ld of %zu things", v, changed, n);
        CHECK(reshaped == 0, "view %d: another tint changes the shape of %ld things", v, reshaped);
        CHECK(recoloured * 4 >= static_cast<long>(n) * 3, "view %d: another tint changes the colours of only %ld of %zu things", v, recoloured, n);
    }

    // ---- over_at: over() for a picture of any size at any place; what falls outside is left out
    {
        const FeatureRng r(7, salt("over_at"));
        Image ground, thing;
        ground.resize(9, 6);
        thing.resize(4, 3);
        const int alphas[] = {0, 255, 128, 37, 255, 200};
        for (int y = 0; y < ground.height; ++y)
            for (int x = 0; x < ground.width; ++x) {
                const uint32_t rgb = static_cast<uint32_t>(r.fork(static_cast<uint64_t>(y * 16 + x)).below(1 << 24));
                ground.set(x, y, rgb | static_cast<uint32_t>(alphas[(x + 2 * y) % 6]) << 24);
            }
        for (int y = 0; y < thing.height; ++y)
            for (int x = 0; x < thing.width; ++x) {
                const uint32_t rgb = static_cast<uint32_t>(r.fork(1000 + static_cast<uint64_t>(y * 16 + x)).below(1 << 24));
                thing.set(x, y, rgb | static_cast<uint32_t>(alphas[(3 * x + y) % 6]) << 24);
            }
        const int places[][2] = {{0, 0}, {3, 2}, {-2, -1}, {7, 4}, {-4, 0}, {9, 6}, {2, -3}, {5, 5}, {-1, 4}};
        for (const auto& at : places) {
            Image got = ground;
            over_at(got, thing, at[0], at[1]);
            // the same with over(): the thing laid into a clear picture of the ground's size
            Image full;
            full.resize(ground.width, ground.height);
            for (int y = 0; y < thing.height; ++y)
                for (int x = 0; x < thing.width; ++x)
                    if (at[0] + x >= 0 && at[1] + y >= 0 && at[0] + x < ground.width && at[1] + y < ground.height) full.set(at[0] + x, at[1] + y, thing.get(x, y));
            Image want = ground;
            over(want, full);
            CHECK(differing_pixels(got, want) == 0, "over_at at (%d, %d): %ld pixels differ from over()", at[0], at[1], differing_pixels(got, want));
        }
    }
}

namespace {

// Where the top-down kinds may stand.
struct TopRule {
    const char* kind;
    const char* on;                // the materials its foot may stand on
    int inside_min, inside_max;    // how far its foot keeps from the border of its ground (0: no limit)
};
const std::vector<TopRule>& top_rules() {
    static const std::vector<TopRule> rules = {
        {"boulder", "grass dirt sand cracked forest snow", 9, 0}, {"stone", "grass dirt sand cracked forest snow", 4, 0}, {"tall grass", "grass", 5, 0},
        {"dry grass", "dirt sand cracked snow", 5, 0},            {"flowers", "grass", 9, 0},                             {"lily pads", "water", 8, 40},
        {"reeds", "water", 3, 6},                                 {"puddle", "dirt", 10, 0},
        {"leaves", "grass cobble planks forest mosaic glazed ashlar", 6, 0},
        {"mushrooms", "grass forest", 5, 0},                      {"tree", "grass forest", 8, 0},                         {"pine", "grass forest snow", 8, 0},
        {"bare tree", "grass cracked forest snow", 8, 0},         {"bush", "grass forest", 6, 0},
    };
    return rules;
}

// Top-down things put on a map stand by the rules: each on the map, on the ground of its kind and drawn for it, at
// its distance from the border, with room for what it stands on, out of the way of the others, in drawing order.
// The kinds met are added to `seen`.
void check_top_placement(const char* what, const DetailSet& set, const std::vector<Placed>& placed, const Grid& grounds, const std::vector<Ground>& stack,
                         std::set<std::string>& seen) {
    long outside = 0, off_ground = 0, undressed = 0, too_near = 0, too_far = 0, cramped = 0;
    for (const Placed& p : placed) {
        if (p.detail < 0 || p.detail >= static_cast<int>(set.details().size()) || p.x < 0 || p.y < 0 || p.x >= grounds.w || p.y >= grounds.h) {
            ++outside;
            continue;
        }
        const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
        seen.insert(d.kind);
        const TopRule* rule = nullptr;
        for (const TopRule& r : top_rules())
            if (d.kind == r.kind) rule = &r;
        const Ground& on = ground_at(grounds, stack, p.x, p.y);
        const std::string_view material = on.material ? on.material->name : "";
        if (!rule || !listed(rule->on, material)) {
            ++off_ground;
            continue;
        }
        // it is drawn for the ground it stands on
        undressed += !(d.suits & (material == "grass" ? kOnGrass : (material == "water" ? kOnWater : (material == "snow" ? kOnSnow : kOnBare))));
        // its foot is `inside_min` pixels inside its ground at least: counting the pixels along the border as
        // the first, all within inside_min - 1 of it are of its ground
        too_near += !all_one(grounds, stack, p.x, p.y, rule->inside_min - 1);
        too_far += rule->inside_max > 0 && all_one(grounds, stack, p.x, p.y, rule->inside_max);
        // what keeps well inside its ground lies on it with all that it stands on
        cramped += rule->inside_min >= 4 && !all_one(grounds, stack, p.x, p.y, std::min(d.radius + 1, 47));
    }
    CHECK(outside == 0, "%s: %ld things are put outside the map", what, outside);
    CHECK(off_ground == 0, "%s: %ld things stand on ground that is not theirs", what, off_ground);
    CHECK(undressed == 0, "%s: %ld things are not drawn for the ground they stand on", what, undressed);
    CHECK(too_near == 0, "%s: %ld things stand too near the border of their ground", what, too_near);
    CHECK(too_far == 0, "%s: %ld things stand too far from the border of their ground", what, too_far);
    CHECK(cramped == 0, "%s: %ld things reach over the border of their ground", what, cramped);
    CHECK(crowded(set, placed) == 0, "%s: %ld pairs of things stand in each other's room", what, crowded(set, placed));
    CHECK(hidden(set, placed) == 0, "%s: %ld things stand before one of another kind and hide it", what, hidden(set, placed));
    CHECK(out_of_order(set, placed) == 0, "%s: %ld things are out of drawing order", what, out_of_order(set, placed));
}

// how many things of a kind were put
int count_of(const DetailSet& set, const std::vector<Placed>& placed, std::string_view kind) {
    int n = 0;
    for (const Placed& p : placed) n += set.details()[static_cast<std::size_t>(p.detail)].kind == kind;
    return n;
}

// Things of two sets, one for one: how many differ in shape (size, foot, kind, what is opaque), how many of the
// others in the alpha of their smoothed outline (the smoothing leaves an edge alone where the colours on its two
// sides come close, and what colours come close is the biome's), and how many in colour.
struct Likeness {
    int reshaped = 0, resmoothed = 0, recoloured = 0;
};
Likeness likeness(const DetailSet& a, const DetailSet& b) {
    Likeness out;
    if (a.details().size() != b.details().size()) return {static_cast<int>(a.details().size() + b.details().size()), 0, 0};
    for (std::size_t i = 0; i < a.details().size(); ++i) {
        const Detail& x = a.details()[i];
        const Detail& y = b.details()[i];
        bool same = x.kind == y.kind && x.image.width == y.image.width && x.image.height == y.image.height && x.foot_x == y.foot_x && x.foot_y == y.foot_y &&
                    x.flat == y.flat && x.suits == y.suits && x.hold == y.hold && x.radius == y.radius;
        bool outline = true;
        for (std::size_t p = 3; same && p < x.image.rgba.size(); p += 4) {
            same = (x.image.rgba[p] == 255) == (y.image.rgba[p] == 255);
            outline = outline && x.image.rgba[p] == y.image.rgba[p];
        }
        out.reshaped += !same;
        out.resmoothed += same && !outline;
        out.recoloured += same && x.image.rgba != y.image.rgba;
    }
    return out;
}

}  // namespace

TEST_SUITE(details_scatter) {
    const Staging g;
    const int T = g.T;
    const std::vector<TopRule>& rules = top_rules();
    std::set<std::string> seen;
    for (const TopCase& sc : top_cases())
        for (uint64_t seed = 1; seed <= 3; ++seed) {
            const Tint tint{static_cast<int>(seed % 2), seed};
            Tiler tiler(sc.stack, g, tint, seed);
            const TileMap m = sc.map(seed, g);
            const Grid grounds = tiler.grounds(m);
            CHECK(grounds.w == m.W * T && grounds.h == m.H * T, "%s: the grounds of a map of %d x %d tiles are %d x %d", sc.name, m.W, m.H, grounds.w, grounds.h);
            const DetailSet set(View::top, tint, seed);
            const std::vector<Placed> placed = set.scatter(grounds, sc.stack, seed);

            const std::string what = std::string(sc.name) + " seed " + std::to_string(seed);
            check_top_placement(what.c_str(), set, placed, grounds, sc.stack, seen);

            // most of the map stays calm, and where there is much of a thing it stands close
            std::vector<int> per_tile(static_cast<std::size_t>(m.W) * m.H, 0);
            for (const Placed& p : placed)
                if (p.x >= 0 && p.y >= 0 && p.x < grounds.w && p.y < grounds.h) ++per_tile[static_cast<std::size_t>(p.y / T) * m.W + p.x / T];
            const int empty = static_cast<int>(std::count(per_tile.begin(), per_tile.end(), 0));
            const int most = *std::max_element(per_tile.begin(), per_tile.end());
            // (not so in a forest: see below)
            CHECK(!placed.empty() && (sc.wooded || empty * 2 >= m.W * m.H), "%s seed %d: %zu things; %d of %d tiles are empty", sc.name, static_cast<int>(seed), placed.size(),
                  empty, m.W * m.H);
            CHECK(placed.size() < 100 || most >= 4, "%s seed %d: %zu things, and at most %d on a tile", sc.name, static_cast<int>(seed), placed.size(), most);

            // Trees stand thick on the floor of a forest: one to every two tiles of it at the least, and half again
            // as many to a tile as on the lawns beside it.
            if (sc.wooded) {
                const auto name_at = [&](int x, int y) { return std::string_view(name_of(ground_at(grounds, sc.stack, x, y))); };
                long forest = 0, lawn = 0, in_forest = 0, on_lawn = 0;
                for (int y = 0; y < grounds.h; ++y)
                    for (int x = 0; x < grounds.w; ++x) forest += name_at(x, y) == "forest", lawn += name_at(x, y) == "grass";
                for (const Placed& p : placed) {
                    if (!is_tree(set.details()[static_cast<std::size_t>(p.detail)])) continue;
                    in_forest += name_at(p.x, p.y) == "forest", on_lawn += name_at(p.x, p.y) == "grass";
                }
                const long tile = static_cast<long>(T) * T;
                CHECK(forest >= 100 * tile && lawn >= 50 * tile, "%s seed %d: %ld pixels of forest and %ld of lawn", sc.name, static_cast<int>(seed), forest, lawn);
                CHECK(in_forest * 2 * tile >= forest && in_forest * lawn * 2 >= on_lawn * forest * 3, "%s seed %d: %ld trees on %ld tiles of forest, %ld on %ld tiles of lawn", sc.name,
                      static_cast<int>(seed), in_forest, forest / tile, on_lawn, lawn / tile);
            }

            // the same again; more and fewer of everything; another seed
            CHECK(same_list(placed, set.scatter(grounds, sc.stack, seed)), "%s seed %d: the same map is dressed differently the second time", sc.name, static_cast<int>(seed));
            ScatterOptions none, less, more, below;
            none.density = 0.0, less.density = 0.5, more.density = 2.0, below.density = -1.0;
            const std::size_t fewer = set.scatter(grounds, sc.stack, seed, less).size(), twice = set.scatter(grounds, sc.stack, seed, more).size();
            CHECK(set.scatter(grounds, sc.stack, seed, none).empty() && set.scatter(grounds, sc.stack, seed, below).empty(), "%s: things at density 0", sc.name);
            // (A forest that is full holds no more: its plants keep their distances, and of twice as many candidates the
            // broad ones take the room of several narrow ones. There, about as many.)
            CHECK(fewer < placed.size() && (sc.wooded ? placed.size() * 19 <= twice * 20 : placed.size() < twice), "%s seed %d: %zu things at density 0.5, %zu at 1, %zu at 2", sc.name,
                  static_cast<int>(seed), fewer, placed.size(), twice);
            const std::vector<Placed> dense = set.scatter(grounds, sc.stack, seed, more);
            CHECK(crowded(set, dense) == 0 && hidden(set, dense) == 0, "%s seed %d: at density 2, %ld pairs of things stand in each other's room and %ld hide another", sc.name,
                  static_cast<int>(seed), crowded(set, dense), hidden(set, dense));
            CHECK(!same_list(placed, set.scatter(grounds, sc.stack, seed + 100)), "%s seed %d: another seed puts the same things at the same places", sc.name,
                  static_cast<int>(seed));
        }
    for (const TopRule& r : rules) CHECK(seen.count(r.kind) == 1, "no %s on any of the maps", r.kind);

    // ---- A piece of a map agrees with the whole: what stands at a place depends on the ground within a few tiles of
    // it. The whole map lies somewhere in a world (its corner at a place below zero, here), the piece at its place in
    // it; things further inside the piece than the grounds are read and the largest thing has room are the same.
    {
        const uint64_t seed = 1;
        const Tint tint{0, seed};
        const std::vector<Ground> stack = raised_grounds();
        Tiler tiler(stack, g, tint, seed);
        const Grid grounds = tiler.grounds(raised_map(seed, g));
        const DetailSet set(View::top, tint, seed);
        int reach = 0, tall = 0;
        for (const Detail& d : set.details()) reach = std::max(reach, d.radius), tall = std::max(tall, d.foot_y);
        const int margin = 48 + std::max(2 * reach, tall) + 2;
        ScatterOptions world;
        world.origin_x = -1000, world.origin_y = -777;
        const std::vector<Placed> whole = set.scatter(grounds, stack, seed, world);
        CHECK(whole.size() > 100, "the raised map holds %zu things", whole.size());
        // (the place of the map in the world matters: the drifts lie in the world, not on the map)
        CHECK(!same_list(whole, set.scatter(grounds, stack, seed)), "a map is dressed alike wherever it lies in its world");
        // (as large as the map allows: the margin is wide, for a tree is tall)
        const int pieces[][4] = {{53, 37, 600, 460}, {160, 64, 544, 448}, {7, 30, 520, 470}};
        for (const auto& p : pieces) {
            ScatterOptions here = world;
            here.origin_x += p[0], here.origin_y += p[1];
            const std::vector<Placed> piece = set.scatter(window(grounds, p[0], p[1], p[2], p[3]), stack, seed, here);
            const Agreement a = agreement(whole, piece, p[0], p[1], p[2], p[3], margin);
            CHECK(a.inside >= 10 && a.apart == 0, "a piece at (%d, %d): of %d things well inside it, %d are not those of the whole map", p[0], p[1], a.inside, a.apart);
        }
    }

    // ---- drawing: every thing goes over the picture with its foot on its place, and nothing else changes
    {
        const uint64_t seed = 2;
        const Tint tint{0, seed};
        const std::vector<Ground> stack = top_grounds();
        Tiler tiler(stack, g, tint, seed);
        const TileMap m = top_map(seed, g);
        const Image bare = tiler.assemble(m);
        const DetailSet set(View::top, tint, seed);
        std::vector<Placed> placed = set.scatter(tiler.grounds(m), stack, seed);
        // (and two that hang over the rim of the map: what falls outside is left out)
        placed.push_back({0, 0, 0});
        placed.push_back({0, bare.width - 1, bare.height - 1});
        Image dressed = bare;
        set.draw(dressed, placed);
        Grid covered(bare.width, bare.height);
        for (const Placed& p : placed) {
            const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
            for (int y = 0; y < d.image.height; ++y)
                for (int x = 0; x < d.image.width; ++x) {
                    const int mx = p.x - d.foot_x + x, my = p.y - d.foot_y + y;
                    if (alpha(d.image.get(x, y)) != 0 && covered.inside(mx, my)) covered.v[static_cast<std::size_t>(my) * covered.w + mx] = 1;
                }
        }
        long stray = 0, changed = 0, clear = 0;
        for (int y = 0; y < bare.height; ++y)
            for (int x = 0; x < bare.width; ++x) {
                const bool differs = dressed.get(x, y) != bare.get(x, y);
                changed += differs;
                stray += differs && !covered.v[static_cast<std::size_t>(y) * covered.w + x];
                clear += alpha(dressed.get(x, y)) != 255;
            }
        CHECK(stray == 0, "drawing changes %ld pixels that no thing covers", stray);
        CHECK(changed > 500, "drawing %zu things changes %ld pixels", placed.size(), changed);
        CHECK(clear == 0, "%ld pixels of the dressed map are not opaque", clear);
        Image untouched = bare;
        set.draw(untouched, {});
        CHECK(differing_pixels(untouched, bare) == 0, "drawing nothing changes the picture");
    }
}

TEST_SUITE(details_side) {
    Staging g;
    g.codes = 6;
    const std::vector<Ground> stack = side_grounds();
    struct Rule {
        const char* kind;
        const char* on;    // the materials it grows from
        bool sky = false;  // it grows under the open sky alone
    };
    const std::vector<Rule> rules = {{"tuft", "soil"},       {"flowers", "soil"},     {"toadstools", "soil deep rock"}, {"stone", "soil deep"},
                                     {"vine", "soil deep"},  {"roots", "soil deep"},  {"hanging moss", "rock brick"},   {"creeper", "soil"},
                                     {"stalactite", "rock"}, {"stalagmite", "rock"},  {"tree", "soil", true},           {"pine", "soil", true},
                                     {"bare tree", "soil deep", true},                {"bush", "soil"}};
    const int kSky = 192;  // how far up a tree looks for open sky, in pixels
    // The scenes: the hill with its house, and the cave, under four seeds each; and the cave in the ashlands, where
    // the trees are dead ones (the two worlds have few of those).
    struct Scene {
        bool cave;
        uint64_t seed;
        int biome;
        std::string name;
    };
    std::vector<Scene> scenes;
    for (uint64_t seed = 1; seed <= 4; ++seed) scenes.push_back({false, seed, static_cast<int>(seed % 2), "hill seed " + std::to_string(seed)});
    for (uint64_t seed = 1; seed <= 4; ++seed) scenes.push_back({true, seed, static_cast<int>(seed % 2), "cave seed " + std::to_string(seed)});
    for (std::size_t b = 0; b < builtin_biomes().size(); ++b)
        if (std::string_view(builtin_biomes()[b].name) == "ashlands") scenes.push_back({true, 1, static_cast<int>(b), "cave in the ashlands"});
    CHECK(scenes.size() == 9, "%zu scenes", scenes.size());
    std::set<std::string> seen;
    for (const Scene& scene : scenes) {
        const uint64_t seed = scene.seed;
        const char* const what = scene.name.c_str();
        const Tint tint{scene.biome, seed};
        Tiler tiler(stack, g, tint, seed);
        const SideMaps maps = scene.cave ? cave_maps(seed, g) : side_maps(seed, g);
        const Grid grounds = tiler.grounds(maps.terrain);
        const DetailSet set(View::side, tint, seed);
        const std::vector<Placed> placed = set.scatter(grounds, stack, seed);
        const auto air = [&](int x, int y) { return grounds.inside(x, y) && ground_at(grounds, stack, x, y).air; };
        const auto solid = [&](int x, int y) { return grounds.inside(x, y) && !ground_at(grounds, stack, x, y).air; };
        const auto material = [&](int x, int y) -> std::string_view {
            const Ground& on = ground_at(grounds, stack, x, y);
            return on.material ? on.material->name : "";
        };
        long outside = 0, footing = 0, off_ground = 0, undressed = 0, blocked = 0, roofed = 0;
        for (const Placed& p : placed) {
            if (p.detail < 0 || p.detail >= static_cast<int>(set.details().size()) || !grounds.inside(p.x, p.y)) {
                ++outside;
                continue;
            }
            const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
            seen.insert(d.kind);
            const Rule* rule = nullptr;
            for (const Rule& r : rules)
                if (d.kind == r.kind) rule = &r;
            if (!rule) {
                ++off_ground;
                continue;
            }
            const int below = d.image.height - 2 - d.foot_y;  // rows of what is drawn below the foot
            if (d.hold == Hold::stands) {
                // on the topmost pixel of a floor, with free air above it as high as it stands
                footing += !(solid(p.x, p.y) && air(p.x, p.y - 1));
                off_ground += !listed(rule->on, material(p.x, p.y));
                undressed += !(d.suits & (material(p.x, p.y) == "soil" ? kOnGrass : kOnBare));
                for (int k = 4; k <= d.foot_y - 1; ++k) blocked += !air(p.x, p.y - k);
                // a tree has the open sky over it: nothing but air, up to the top of the map or as far as it looks
                bool roof = false;
                for (int k = 4; rule->sky && k <= kSky && p.y - k >= 0; ++k) roof = roof || !air(p.x, p.y - k);
                roofed += roof;
            } else if (d.hold == Hold::hangs) {
                // from the lowest pixel of a ceiling, with free air below it as far as it hangs
                footing += !(solid(p.x, p.y) && air(p.x, p.y + 1));
                off_ground += !listed(rule->on, material(p.x, p.y));
                for (int k = 5; k <= below; ++k) blocked += !air(p.x, p.y + k);
            } else {
                // in the air beside the end of a floor of its ground, and in the air all the way down
                const bool left = solid(p.x - 1, p.y) && air(p.x - 1, p.y - 1), right = solid(p.x + 1, p.y) && air(p.x + 1, p.y - 1);
                footing += !(air(p.x, p.y) && (left || right));
                off_ground += !((left && listed(rule->on, material(p.x - 1, p.y))) || (right && listed(rule->on, material(p.x + 1, p.y))));
                for (int k = 0; k <= below; ++k) blocked += !air(p.x, p.y + k);
            }
        }
        CHECK(placed.size() >= 10, "%s: %zu things in the side view", what, placed.size());
        CHECK(outside == 0, "%s: %ld things are put outside the map", what, outside);
        CHECK(footing == 0, "%s: %ld things neither stand on a floor, hang from a ceiling nor trail over an edge", what, footing);
        CHECK(off_ground == 0, "%s: %ld things grow from ground that is not theirs", what, off_ground);
        CHECK(undressed == 0, "%s: %ld things are not drawn for the ground they stand on", what, undressed);
        CHECK(blocked == 0, "%s: the ground is in the way of things at %ld pixels", what, blocked);
        CHECK(roofed == 0, "%s: %ld trees stand under a roof", what, roofed);
        // in a cave there is dripstone, and trees on the hill over it
        if (scene.cave) {
            int trees = 0;
            for (const Placed& p : placed) trees += is_tree(set.details()[static_cast<std::size_t>(p.detail)]);
            CHECK(count_of(set, placed, "stalactite") >= 3 && trees >= 1, "%s: %d stalactites, %d stalagmites and %d trees", what, count_of(set, placed, "stalactite"),
                  count_of(set, placed, "stalagmite"), trees);
        }
        CHECK(crowded(set, placed) == 0, "%s: %ld pairs of things stand in each other's room", what, crowded(set, placed));
        CHECK(out_of_order(set, placed) == 0, "%s: %ld things are out of drawing order", what, out_of_order(set, placed));

        CHECK(same_list(placed, set.scatter(grounds, stack, seed)), "%s: the same map is dressed differently the second time", what);
        ScatterOptions none, more;
        none.density = 0.0, more.density = 2.0;
        const std::vector<Placed> twice = set.scatter(grounds, stack, seed, more);
        CHECK(set.scatter(grounds, stack, seed, none).empty(), "%s: things at density 0", what);
        CHECK(twice.size() > placed.size() && crowded(set, twice) == 0, "%s: %zu things at density 1, %zu at 2, %ld pairs too close", what, placed.size(), twice.size(),
              crowded(set, twice));
        CHECK(!same_list(placed, set.scatter(grounds, stack, seed + 100)), "%s: another seed puts the same things at the same places", what);

        // A piece of the map agrees with the whole, further inside than the longest thing hangs and the widest
        // stands (at twice the density, to have more to compare). (A tree looks further up than that; but over
        // these maps the sky is open, and the piece is cut from below the top of it.)
        int tall = 0, wide = 0;
        for (const Detail& d : set.details()) tall = std::max(tall, d.image.height), wide = std::max(wide, d.radius);
        const int margin = tall + 2 * wide + 16;
        ScatterOptions world = more;
        world.origin_x = 4000, world.origin_y = -300;
        const std::vector<Placed> whole = set.scatter(grounds, stack, seed, world);
        const int x0 = 29, y0 = 11, w = grounds.w - 60, h = grounds.h - 20;
        ScatterOptions here = world;
        here.origin_x += x0, here.origin_y += y0;
        const Agreement a = agreement(whole, set.scatter(window(grounds, x0, y0, w, h), stack, seed, here), x0, y0, w, h, margin);
        CHECK(a.inside >= 5 && a.apart == 0, "%s: of %d things well inside a piece of the map, %d are not those of the whole map", what, a.inside, a.apart);
    }
    for (const Rule& r : rules) CHECK(seen.count(r.kind) == 1, "no %s on any of the side maps", r.kind);

    // ---- The open sky, on a map made for it: a floor of soil, and over the left of it a roof of soil four tiles
    // up. A tree would have room under the roof; none grows there, and trees grow beside it. At its right end
    // the floor is of rock, under the open sky: small things stand on it, and no tree (trees want soil). In the
    // two worlds, and in the ashlands, where the trees are dead ones, which stand on bare ground too.
    for (const char* where : {"the two worlds", "the ashlands"}) {
        const int W = 28, H = 9, edge = 10, stone = 20;
        const int ashlands = find_biome("ashlands");
        long under = 0, beside = 0, small_under = 0, trees_on_rock = 0, small_on_rock = 0;
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            const Tint tint{where[4] == 't' ? static_cast<int>(seed % 2) : ashlands, seed};
            TileMap m(W, H, g, seed);
            for (int j = 0; j <= H; ++j)
                for (int i = 0; i <= W; ++i) m.at(i, j) = static_cast<uint8_t>(j >= 7 ? (i >= stone ? 3 : 1) : (j <= 2 && i <= edge ? 1 : 0));
            fit_codes(m, stack, g);
            Tiler tiler(stack, g, tint, seed);
            const Grid grounds = tiler.grounds(m);
            const DetailSet set(View::side, tint, seed);
            ScatterOptions more;
            more.density = 2.0;
            for (const Placed& p : set.scatter(grounds, stack, seed, more)) {
                const Detail& d = set.details()[static_cast<std::size_t>(p.detail)];
                if (d.hold != Hold::stands) continue;
                // (the roof ends at a border that winds: a tile to either side of it is left out)
                const bool left = p.x < (edge - 1) * g.T, right = p.x >= (edge + 1) * g.T;
                const Ground& on = ground_at(grounds, stack, p.x, p.y);
                const bool rocky = on.material && std::string_view(on.material->name) == "rock";
                under += is_tree(d) && left;
                beside += is_tree(d) && right && !rocky;
                small_under += !is_tree(d) && left;
                trees_on_rock += is_tree(d) && rocky;
                small_on_rock += !is_tree(d) && rocky;
            }
        }
        CHECK(under == 0 && beside >= 8, "the open sky, %s: %ld trees under a roof, %ld beside it", where, under, beside);
        CHECK(small_under >= 8, "the open sky, %s: only %ld small things under the roof", where, small_under);
        CHECK(trees_on_rock == 0 && small_on_rock >= 8, "the open sky, %s: %ld trees and %ld small things stand on rock", where, trees_on_rock, small_on_rock);
    }
}

TEST_SUITE(details_biomes) {
    // (in the classic style, whose habits the biomes were tuned with: a style is shared by a biome and its world,
    // and that most of a map stays calm in every style and biome is checked in test_tiles_style.cpp)
    const Staging g;
    Staging tall;
    tall.codes = 6;
    const uint64_t seed = 1;
    const std::vector<Biome>& all = builtin_biomes();
    // the ground under every pixel of two maps (it is the same in every biome: see palettes_terrain)
    const TopCase coast = top_cases()[0], village = top_cases()[1];
    const Grid coast_grounds = Tiler(coast.stack, g, Tint{0, seed, 0}, seed).grounds(coast.map(seed, g));
    const Grid village_grounds = Tiler(village.stack, g, Tint{0, seed, 0}, seed).grounds(village.map(seed, g));
    const std::vector<Ground> side_stack = side_grounds();
    const Grid side_ground = Tiler(side_stack, tall, Tint{0, seed, 0}, seed).grounds(side_maps(seed, tall).terrain);

    // how many of each kind there are on the two maps together, and in the side view
    struct Counts {
        std::vector<Placed> coast, village, side;
    };
    const auto dressed = [&](const DetailSet& top, const DetailSet& side) {
        return Counts{top.scatter(coast_grounds, coast.stack, seed), top.scatter(village_grounds, village.stack, seed), side.scatter(side_ground, side_stack, seed)};
    };
    const auto on_maps = [&](const DetailSet& top, const Counts& c, const char* kind) { return count_of(top, c.coast, kind) + count_of(top, c.village, kind); };

    std::set<std::string> seen;
    for (std::size_t b = 2; b < all.size(); ++b) {
        const char* const name = all[b].name;
        const Tint tint{static_cast<int>(b), seed, 0}, world{all[b].world, seed, 0};
        const DetailSet top(View::top, tint, seed), side(View::side, tint, seed);
        const DetailSet world_top(View::top, world, seed), world_side(View::side, world, seed);

        // ---- the things are those of its world in other colours
        const Likeness lt = likeness(top, world_top), ls = likeness(side, world_side);
        CHECK(lt.reshaped == 0 && ls.reshaped == 0, "%s: %d top-down things and %d side-view things have another shape than in its world", name, lt.reshaped, ls.reshaped);
        CHECK((lt.resmoothed + ls.resmoothed) * 20 <= static_cast<int>(top.details().size() + side.details().size()),
              "%s: the outlines of %d top-down things and %d side-view things are smoothed otherwise than in its world", name, lt.resmoothed, ls.resmoothed);
        CHECK(lt.recoloured * 2 >= static_cast<int>(top.details().size()) && ls.recoloured * 2 >= static_cast<int>(side.details().size()),
              "%s: only %d of %zu top-down things and %d of %zu side-view things have other colours than in its world", name, lt.recoloured, top.details().size(),
              ls.recoloured, side.details().size());

        // ---- what it puts stands by the rules, and the same every time
        const Counts mine = dressed(top, side), base = dressed(world_top, world_side);
        check_top_placement((std::string(name) + ", coast").c_str(), top, mine.coast, coast_grounds, coast.stack, seen);
        check_top_placement((std::string(name) + ", village").c_str(), top, mine.village, village_grounds, village.stack, seen);
        CHECK(same_list(mine.coast, top.scatter(coast_grounds, coast.stack, seed)), "%s: the coast is dressed differently the second time", name);
        CHECK(crowded(side, mine.side) == 0, "%s, side view: %ld pairs of things stand in each other's room", name, crowded(side, mine.side));
        CHECK(!mine.coast.empty() && !mine.village.empty() && !mine.side.empty(), "%s: %zu, %zu and %zu things on the coast, in the village and in the side view", name,
              mine.coast.size(), mine.village.size(), mine.side.size());
        // Most of the map stays calm in every biome: nothing stands on half of the tiles. (What lies flat may lie
        // all over it: the leaves of an autumn.)
        for (const auto& [placed, grounds] : {std::pair{&mine.coast, &coast_grounds}, std::pair{&mine.village, &village_grounds}}) {
            const int W = grounds->w / g.T, H = grounds->h / g.T;
            std::vector<int> per_tile(static_cast<std::size_t>(W) * H, 0);
            for (const Placed& p : *placed)
                if (!top.details()[static_cast<std::size_t>(p.detail)].flat) ++per_tile[static_cast<std::size_t>(p.y / g.T) * W + p.x / g.T];
            const int empty = static_cast<int>(std::count(per_tile.begin(), per_tile.end(), 0));
            CHECK(empty * 2 >= W * H, "%s: something stands on all but %d of %d tiles", name, empty, W * H);
        }

        // ---- its habits
        struct Habit {
            const char* biome;
            const char* kind;
            int times;  // at least so many times as many as in its world; 0: none at all; -1: fewer than in its world
        };
        static const Habit habits[] = {
            {"autumn", "leaves", 4},     {"autumn", "mushrooms", 1},   {"autumn", "flowers", -1},   {"frost", "mushrooms", 0}, {"frost", "lily pads", 0},
            {"frost", "flowers", -1},    {"savanna", "mushrooms", 0},  {"savanna", "tall grass", -1}, {"savanna", "stone", 1}, {"swamp", "mushrooms", 2},
            {"swamp", "puddle", 2},      {"ashlands", "leaves", 0},    {"ashlands", "lily pads", 0}, {"ashlands", "tall grass", -1}, {"ashlands", "boulder", 1},
            {"twilight", "mushrooms", 2}, {"lagoon", "flowers", 1},
            // the trees: dead ones where it is cold, wet or burnt, and pines only where they grow
            {"autumn", "bare tree", 1},  {"frost", "bare tree", 2},    {"frost", "tree", -1},       {"savanna", "pine", 0},    {"swamp", "bare tree", 2},
            {"ashlands", "tree", 0},     {"ashlands", "pine", 0},      {"ashlands", "bare tree", 3}, {"twilight", "pine", -1}, {"lagoon", "pine", 0},
        };
        int known = 0;
        for (const Habit& h : habits) {
            if (std::string_view(h.biome) != name) continue;
            ++known;
            const int n = on_maps(top, mine, h.kind), was = on_maps(world_top, base, h.kind);
            if (h.times == 0) CHECK(n == 0 && was > 0, "%s: %d %s (its world has %d)", name, n, h.kind, was);
            else if (h.times < 0) CHECK(n < was, "%s: %d %s, its world has %d", name, n, h.kind, was);
            else CHECK(n > was && n >= h.times * was, "%s: %d %s, its world has %d (at least %d times as many are its habit)", name, n, h.kind, was, h.times);
        }
        CHECK(known > 0, "%s: none of its habits is known here", name);
        if (std::string_view(name) == "frost")
            CHECK(count_of(side, mine.side, "toadstools") == 0 && count_of(side, mine.side, "flowers") <= count_of(world_side, base.side, "flowers"),
                  "frost, side view: %d toadstools and %d flowers (its world has %d flowers)", count_of(side, mine.side, "toadstools"), count_of(side, mine.side, "flowers"),
                  count_of(world_side, base.side, "flowers"));
    }

    // ---- the two worlds have of everything as it was tuned, whatever the biomes do: a tint beyond the list is the
    // nearest biome, things and habits
    {
        const DetailSet first(View::top, Tint{0, seed, 0}, seed), below(View::top, Tint{-4, seed, 0}, seed);
        const DetailSet last(View::top, Tint{static_cast<int>(all.size()) - 1, seed, 0}, seed), beyond(View::top, Tint{static_cast<int>(all.size()) + 7, seed, 0}, seed);
        const Likeness low = likeness(first, below), high = likeness(last, beyond);
        CHECK(low.reshaped == 0 && low.recoloured == 0 && high.reshaped == 0 && high.recoloured == 0, "a biome beyond the list has things of its own: %d, %d, %d, %d",
              low.reshaped, low.recoloured, high.reshaped, high.recoloured);
        CHECK(same_list(first.scatter(coast_grounds, coast.stack, seed), below.scatter(coast_grounds, coast.stack, seed)) &&
                  same_list(last.scatter(coast_grounds, coast.stack, seed), beyond.scatter(coast_grounds, coast.stack, seed)),
              "a biome beyond the list has habits of its own");
        // ... and of trees: leaves in the one, needles on the pine coast
        const DetailSet coast_set(View::top, Tint{1, seed, 0}, seed);
        const Counts lawns = dressed(first, DetailSet(View::side, Tint{0, seed, 0}, seed)), pines = dressed(coast_set, DetailSet(View::side, Tint{1, seed, 0}, seed));
        CHECK(on_maps(first, lawns, "tree") > 2 * on_maps(first, lawns, "pine") && on_maps(first, lawns, "pine") > 0, "temperate: %d trees and %d pines",
              on_maps(first, lawns, "tree"), on_maps(first, lawns, "pine"));
        CHECK(on_maps(coast_set, pines, "pine") > on_maps(coast_set, pines, "tree") && on_maps(coast_set, pines, "tree") > 0, "pine coast: %d pines and %d trees",
              on_maps(coast_set, pines, "pine"), on_maps(coast_set, pines, "tree"));
    }
}

TEST_SUITE(weather_materials) {
    // On a torus of each built material, as laid (0), worn (1) and old (2).
    for (const char* name : {"cobble", "planks", "brick", "wall"})
        for (const uint64_t seed : {5ULL, 9ULL}) {
            const Material* mat = find_material(name);
            CHECK(mat != nullptr, "no material %s", name);
            if (!mat) continue;
            // moss has a ramp of its own: the last of the material's
            const int moss = static_cast<int>(mat->inks(Tint{}).ramps.size()) - 1;
            const int n = 96;
            std::vector<Canvas> c;
            for (const int level : {0, 1, 2, 3, -1}) {
                TorusLayout L(n, n, seed);
                Where where;
                where.weather = level;
                c.push_back(mat->draw(L, where));
            }
            {
                TorusLayout L(n, n, seed);
                const Canvas plain = mat->draw(L, Where{});
                CHECK(plain.px == c[0].px, "%s: level 0 is not the material as it is drawn without a level", name);
            }
            // a level beyond the last counts as the last, one below the first as the first
            CHECK(c[3].px == c[2].px && c[3].under == c[2].under, "%s: level 3 differs from level 2", name);
            CHECK(c[4].px == c[0].px, "%s: level -1 differs from level 0", name);

            long green[3] = {0, 0, 0}, soft[3] = {0, 0, 0}, far[3] = {0, 0, 0}, joints = 0, lost[3] = {0, 0, 0}, older[3] = {0, 0, 0};
            for (int level = 0; level <= 2; ++level) {
                const Canvas& k = c[static_cast<std::size_t>(level)];
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x) {
                        const std::size_t i = k.idx(x, y);
                        const Ink was = c[0].base_at(i);
                        if (level == 0) joints += was.kind == 0;
                        // what was a joint (a gap, mortar) is one still, under whatever grows in it
                        lost[level] += was.kind == 0 && k.base_at(i).kind != 0;
                        older[level] += !(k.px[i] == c[0].px[i]);
                        if (k.px[i].ramp != moss) continue;
                        ++green[level];
                        soft[level] += k.px[i].kind != kCrisp;
                        // moss comes out of a joint (old boards have shrunk apart: there are more of them): there
                        // is one within three pixels
                        bool near = false;
                        for (int dy = -3; dy <= 3; ++dy)
                            for (int dx = -3; dx <= 3; ++dx) near = near || k.base(x + dx, y + dy).kind == 0;
                        far[level] += !near;
                    }
            }
            const int s = static_cast<int>(seed);
            const long all = static_cast<long>(n) * n;
            CHECK(joints * 20 > all && joints * 3 < all, "%s seed %d: %ld of %ld pixels are joints", name, s, joints, all);
            CHECK(green[0] == 0, "%s seed %d: %ld pixels of moss on what has just been laid", name, s, green[0]);
            CHECK(green[1] * 100 >= all && green[2] >= 2 * green[1] && green[2] * 4 <= all, "%s seed %d: %ld pixels of moss when worn, %ld when old, of %ld", name, s, green[1],
                  green[2], all);
            CHECK(soft[1] == 0 && soft[2] == 0, "%s seed %d: %ld pixels of moss are not crisp", name, s, soft[1] + soft[2]);
            CHECK(far[1] == 0 && far[2] == 0, "%s seed %d: %ld and %ld pixels of moss lie far from any joint", name, s, far[1], far[2]);
            CHECK(lost[1] == 0 && lost[2] == 0, "%s seed %d: %ld joints are gone", name, s, lost[1] + lost[2]);
            // the years show on more than the moss (stains, faded boards, chips), and more so on what is old
            CHECK(older[1] * 2 > green[1] * 3 && older[2] > older[1], "%s seed %d: %ld pixels changed when worn (%ld of moss), %ld when old", name, s, older[1], green[1], older[2]);
        }

    // The stones of the cobbles do not move, and a stone keeps its ramp: weather changes tones only.
    {
        std::vector<Canvas> c;
        for (int level = 0; level <= 2; ++level) {
            TorusLayout L(96, 96, 14);
            Where where;
            where.weather = level;
            c.push_back(draw_cobble(L, where));
        }
        long moved = 0;
        for (std::size_t i = 0; i < c[0].px.size(); ++i)
            for (int level = 1; level <= 2; ++level) {
                const Ink now = c[static_cast<std::size_t>(level)].base_at(i), was = c[0].base_at(i);
                moved += now.kind != was.kind || now.ramp != was.ramp;
            }
        CHECK(moved == 0, "cobble: weather moves %ld pixels to another stone or ramp", moved);
    }

    // Moss shows only where its material does: nothing of it on the ground beside a pavement.
    for (const char* name : {"cobble", "planks"}) {
        const Material* mat = find_material(name);
        const int moss = static_cast<int>(mat->inks(Tint{}).ramps.size()) - 1;
        const int n = 96;
        Grid cover(n, n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n / 2; ++x) cover.at(x, y) = 1;  // the left half
        TorusLayout L(n, n, 5);
        Where where;
        where.weather = 2;
        where.cover = &cover;
        const Canvas c = mat->draw(L, where);
        long in = 0, out = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (c.get(x, y).ramp == moss) (x < n / 2 ? in : out) += 1;
        CHECK(in > 100 && out == 0, "%s: %ld pixels of moss where it shows, %ld where it does not", name, in, out);
    }
}

TEST_SUITE(weather_terrain) {
    // ---- weathered() ages what is built and nothing else
    {
        struct Stack {
            const char* name;
            std::vector<Ground> stack;
            int built;
        };
        const Stack stacks[] = {{"top", top_grounds(), 2},       {"raised", raised_grounds(), 2}, {"village", village_grounds(), 2}, {"badlands", badlands_grounds(), 1},
                                {"town", town_grounds(), 5},     {"winter", winter_grounds(), 1}, {"woods", woods_grounds(), 1},     {"side", side_grounds(), 1},
                                {"wall", wall_grounds(), 1},     {"platform", platform_grounds(), 0}};
        for (const Stack& s : stacks)
            for (const int level : {0, 1, 2, 5, -3}) {
                const std::vector<Ground> old = weathered(s.stack, level);
                const int want = std::clamp(level, 0, 2);
                int aged = 0, wrong = 0;
                CHECK(old.size() == s.stack.size(), "%s: weathered() changes the number of grounds", s.name);
                for (std::size_t k = 0; k < old.size() && k < s.stack.size(); ++k) {
                    aged += built(old[k]);
                    wrong += old[k].weather != (built(old[k]) ? want : 0) || old[k].material != s.stack[k].material || old[k].raised != s.stack[k].raised;
                }
                CHECK(aged == s.built && wrong == 0, "%s at level %d: %d built grounds, %d grounds with the wrong level or changed otherwise", s.name, level, aged, wrong);
            }
    }

    // ---- weathered stacks fit together from tiles, in both views and worlds, at both levels
    {
        struct Case {
            int kind;  // 0 top, 1 village, 2 side, 3 the wall in the background, 4 the town
            int W, H, codes, level, biome;
            uint64_t seed;
        };
        const Case cases[] = {{0, 6, 5, 3, 1, 0, 61}, {0, 5, 4, 2, 2, 1, 62}, {1, 6, 5, 3, 2, 0, 63}, {1, 5, 4, 1, 1, 1, 64},
                              {2, 5, 4, 6, 1, 0, 65}, {2, 5, 4, 6, 2, 1, 66}, {3, 4, 3, 6, 2, 0, 67}, {3, 4, 3, 2, 1, 1, 68},
                              {4, 12, 5, 3, 2, 0, 69}, {4, 12, 4, 1, 1, 1, 70}};
        for (const Case& c : cases) {
            Staging g;
            g.codes = c.codes;
            const std::vector<Ground> plain =
                c.kind == 0 ? top_grounds() : (c.kind == 1 ? village_grounds() : (c.kind == 2 ? side_grounds() : (c.kind == 3 ? wall_grounds() : town_grounds())));
            const std::vector<Ground> stack = weathered(plain, c.level);
            TileMap m = patchwork(c.W, c.H, g, c.seed, static_cast<int>(stack.size()));
            if (c.kind >= 2) m.at(0, 0) = 0;  // (open air at a corner)
            // (and a tile or more of everything that is built)
            int column = 1;
            for (std::size_t k = 0; k < stack.size(); ++k) {
                if (!built(stack[k])) continue;
                for (int j = 1; j <= 2; ++j)
                    for (int i = column; i <= column + 1; ++i) m.at(i, j) = static_cast<uint8_t>(k);
                column += 2;
            }
            fit_codes(m, stack, g);
            Tiler tiler(stack, g, Tint{c.biome, c.seed}, c.seed);
            const Image tiles = tiler.assemble(m), whole = tiler.render(m);
            CHECK(differing_pixels(tiles, whole) == 0, "stack %d at level %d, %d codes, seed %d: %ld pixels differ between the map and its tiles", c.kind, c.level, c.codes,
                  static_cast<int>(c.seed), differing_pixels(tiles, whole));
            // the years show on what is built
            const Grid grounds = tiler.grounds(m);
            long on_built = 0;
            for (int y = 0; y < grounds.h; ++y)
                for (int x = 0; x < grounds.w; ++x) on_built += built(ground_at(grounds, stack, x, y));
            Tiler young(plain, g, Tint{c.biome, c.seed}, c.seed);
            const long aged = differing_pixels(tiles, young.assemble(m));
            CHECK(on_built > 800 && aged * 50 > on_built, "stack %d at level %d: of %ld pixels of built ground, only %ld differ from the map as it was laid", c.kind, c.level,
                  on_built, aged);
            // level 0 is the stack as it is (once for each stack)
            if (c.level != 1) continue;
            Tiler same(weathered(plain, 0), g, Tint{c.biome, c.seed}, c.seed);
            CHECK(differing_pixels(same.assemble(m), young.assemble(m)) == 0, "stack %d: weathered to level 0, the map is another", c.kind);
        }
    }

    // ---- In a scene only what is built changes: every pixel further from built ground than a crisp detail reaches
    // is the same at every level; and of the built ground, more changes with the years.
    {
        const Staging g;
        const uint64_t seed = 3;
        const Tint tint{0, seed};
        const std::vector<Ground> plain = village_grounds();
        // a small village: a lawn, a cobbled square, a floor of boards with a rug on it, and a path between the two
        TileMap m(9, 6, g, seed);
        for (int j = 0; j <= m.H; ++j)
            for (int i = 0; i <= m.W; ++i) {
                uint8_t ground = 2;
                if (j == 3 && i >= 3 && i <= 6) ground = 1;
                if (i >= 1 && i <= 3 && j >= 1 && j <= 3) ground = 3;
                if (i >= 6 && i <= 8 && j >= 2 && j <= 5) ground = 4;
                if (i == 7 && (j == 3 || j == 4)) ground = 5;
                m.at(i, j) = ground;
            }
        fit_codes(m, plain, g);
        Tiler young(plain, g, tint, seed);
        const Image laid = young.assemble(m);
        const Grid grounds = young.grounds(m);
        // how near built ground every pixel lies: within kCrispReach + 1 of it, in a square, or not
        Grid near(grounds.w, grounds.h);
        long on_built = 0, far = 0;
        for (int y = 0; y < grounds.h; ++y)
            for (int x = 0; x < grounds.w; ++x) {
                if (!built(ground_at(grounds, plain, x, y))) continue;
                ++on_built;
                for (int j = std::max(0, y - kCrispReach - 1); j <= std::min(grounds.h - 1, y + kCrispReach + 1); ++j)
                    for (int i = std::max(0, x - kCrispReach - 1); i <= std::min(grounds.w - 1, x + kCrispReach + 1); ++i) near.v[static_cast<std::size_t>(j) * near.w + i] = 1;
            }
        for (const uint8_t n : near.v) far += n == 0;
        CHECK(on_built * 10 > static_cast<long>(grounds.w) * grounds.h && far * 10 > static_cast<long>(grounds.w) * grounds.h,
              "the village has %ld pixels of built ground, and %ld far from all of it", on_built, far);
        long changed[3] = {0, 0, 0};
        for (int level = 1; level <= 2; ++level) {
            const std::vector<Ground> stack = weathered(plain, level);
            Tiler tiler(stack, g, tint, seed);
            const Image old = tiler.assemble(m);
            CHECK(tiler.grounds(m) == grounds, "weather moves the grounds of a map");
            long stray = 0;
            for (int y = 0; y < laid.height; ++y)
                for (int x = 0; x < laid.width; ++x) {
                    if (old.get(x, y) == laid.get(x, y)) continue;
                    if (!near.v[static_cast<std::size_t>(y) * near.w + x]) ++stray;
                    else changed[level] += built(ground_at(grounds, plain, x, y));
                }
            CHECK(stray == 0, "level %d: %ld pixels change far from all that is built", level, stray);
        }
        CHECK(changed[1] * 20 > on_built && changed[2] > changed[1], "of %ld pixels of built ground, %ld change when worn and %ld when old", on_built, changed[1], changed[2]);
    }

    // ---- A level is a ground's own: new paving and old lie side by side in one stack, and fit together.
    {
        const Staging g;
        const std::vector<Ground> s = top_grounds();
        std::vector<Ground> stack = {s[4], s[5], s[5], s[6], s[6]};  // grass; cobbles new and old; planks new and old
        stack[2].weather = 2, stack[2].label = "old cobble";
        stack[4].weather = 2, stack[4].label = "old planks";
        for (uint64_t seed = 71; seed <= 73; ++seed) {
            TileMap m = patchwork(8, 6, g, seed, static_cast<int>(stack.size()));
            fit_codes(m, stack, g);
            const std::set<int> used(m.ground.begin(), m.ground.end());
            CHECK(used.size() == stack.size(), "seed %d: %zu of the grounds are in the map", static_cast<int>(seed), used.size());
            Tiler tiler(stack, g, Tint{0, seed}, seed);
            const Image tiles = tiler.assemble(m), whole = tiler.render(m);
            CHECK(differing_pixels(tiles, whole) == 0, "new and old paving, seed %d: %ld pixels differ between the map and its tiles", static_cast<int>(seed),
                  differing_pixels(tiles, whole));
            // moss on the old paving, none on the new: count the pixels in the colours of the moss alone
            const Inks inks = cobble_inks(Tint{0, seed});
            std::set<uint32_t> moss(inks.ramps.back().begin(), inks.ramps.back().end());
            for (std::size_t k = 0; k + 1 < inks.ramps.size(); ++k)
                for (const uint32_t colour : inks.ramps[k]) moss.erase(colour);
            const Grid grounds = tiler.grounds(m);
            // (a stone lies whole on the paving it belongs to and may reach a pixel or two over the line between them)
            long on_new = 0, on_old = 0;
            for (int y = 0; y < tiles.height; ++y)
                for (int x = 0; x < tiles.width; ++x) {
                    if (!moss.count(tiles.get(x, y))) continue;
                    const int ground = grounds.v[static_cast<std::size_t>(y) * grounds.w + x];
                    on_old += ground == 2;
                    if (ground != 1) continue;
                    bool beside = false;
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) beside = beside || (grounds.inside(x + dx, y + dy) && grounds.v[static_cast<std::size_t>(y + dy) * grounds.w + x + dx] == 2);
                    on_new += !beside;
                }
            CHECK(on_old > 50 && on_new == 0, "seed %d: %ld pixels of moss on the old cobbles, %ld well inside the new", static_cast<int>(seed), on_old, on_new);
        }
    }
}
