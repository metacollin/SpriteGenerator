// Tile generator: the detail layer (see details.hpp). The set of things,
// their finish, and where they go.
#include "spritegen/tiles/details.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>

#include "details_internal.hpp"
#include "flora_internal.hpp"
#include "materials_internal.hpp"
#include "spritegen/detmath.hpp"
#include "spritegen/tiles/core.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {
// One pixel over another, mixing where the upper one is partly transparent
// (alpha is straight, not premultiplied). In whole numbers, so that every
// machine mixes alike.
void over_pixel(uint8_t* d, const uint8_t* s) {
    const int sa = s[3], da = d[3];
    if (sa == 0) return;
    if (sa == 255 || da == 0) {
        std::memcpy(d, s, 4);
        return;
    }
    const int rest = da * (255 - sa), total = sa * 255 + rest;  // the alpha that results, times 255
    for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>((s[k] * sa * 255 + d[k] * rest + total / 2) / total);
    d[3] = static_cast<uint8_t>((total + 127) / 255);
}
}  // namespace

// (a style darkens or lightens the shadow by its colour, not by its alphas: those stay the two of every style)
uint32_t thing_shadow(const Tint& tint) {
    const Style& style = style_of(tint);
    return style.classic() ? make_ramp(0.30, 0.050, 285)[2] : lch(std::clamp(0.11 - 0.5 * (style.shadow - 1), 0.0, 0.40), 0.045, 285);
}

void over_at(Image& dst, const Image& src, int x, int y) {
    for (int j = std::max(0, -y); j < src.height && y + j < dst.height; ++j)
        for (int i = std::max(0, -x); i < src.width && x + i < dst.width; ++i) over_pixel(dst.pixel(x + i, y + j), src.pixel(i, j));
}

namespace detail {

namespace {
// The shadow of a thing: a dark blue-violet (the dark end of every ramp leans
// that way) with alpha, in two steps.
const int kCoreAlpha = 92, kFringeAlpha = 46;
}  // namespace

Image finish(const Scale& S, const Sprite& s, const Inks& inks, const Tint& tint) {
    Image img = render(s.c, inks, sprite_smoothing(S.T));
    const uint32_t dark = thing_shadow(tint);
    for (int y = 0; y < s.h(); ++y)
        for (int x = 0; x < s.w(); ++x) {
            const int step = s.shade.get(x, y);
            if (!step) continue;
            // the thing (its smoothed outline, here) over its shadow
            uint8_t px[4] = {static_cast<uint8_t>(dark & 0xFF), static_cast<uint8_t>((dark >> 8) & 0xFF), static_cast<uint8_t>((dark >> 16) & 0xFF),
                             static_cast<uint8_t>(step == 2 ? kCoreAlpha : kFringeAlpha)};
            over_pixel(px, img.pixel(x, y));
            std::memcpy(img.pixel(x, y), px, 4);
        }
    return img;
}

Inks inks(View view, const Tint& t) {
    Inks k;
    k.ramps.resize(kRampCount);
    const double gj = hue_jitter(t, "grass_hue", 6.0);
    if (view == View::top) {
        const Inks stone = cobble_inks(t), green = grass_inks(t), water = water_inks(t);
        for (int i = 0; i < 4; ++i) k.ramps[static_cast<std::size_t>(kStoneCool + i)] = stone.ramps[static_cast<std::size_t>(1 + i)];
        for (int i = 0; i < 6; ++i) k.ramps[static_cast<std::size_t>(kGrass + i)] = green.ramps[static_cast<std::size_t>(i)];
        // standing water takes the colour of its ground: the water's hue, muted
        k.ramps[kWater] = world_of(t) == 0 ? ramp_of(t, Stuff::water, 0.540, 0.070, 238 + hue_jitter(t, "water_hue", 8.0)) : ramp_of(t, Stuff::water, 0.500, 0.060, 216 + hue_jitter(t, "water_hue", 8.0));
        k.ramps[kGlint] = water.ramps[2];
        k.ramps[kStraw] = thatch_inks(t).ramps[0];
    } else {
        const Inks stone = rock_inks(t), earth = soil_inks(t);
        for (int i = 0; i < 3; ++i) k.ramps[static_cast<std::size_t>(kStoneCool + i)] = stone.ramps[static_cast<std::size_t>(1 + i)];
        k.ramps[kStoneSand] = stone.ramps[2];
        for (int i = 0; i < 6; ++i) k.ramps[static_cast<std::size_t>(kGrass + i)] = earth.ramps[static_cast<std::size_t>(5 + i)];
        k.ramps[kWater] = water_inks(t).ramps[0];
        k.ramps[kGlint] = water_inks(t).ramps[2];
        k.ramps[kStraw] = ramp_of(t, Stuff::straw, 0.740, 0.090, 84 + gj);
    }
    const bool cold = world_of(t) != 0;
    k.ramps[kViolet] = ramp_of(t, Stuff::bloom, 0.600, 0.130, 300 + 2 * gj);
    k.ramps[kRed] = ramp_of(t, Stuff::bloom, 0.600, 0.180, 28 + gj);
    k.ramps[kCattail] = ramp_of(t, Stuff::wood, 0.440, 0.070, 52 + gj);
    k.ramps[kPad] = cold ? ramp_of(t, Stuff::moss, 0.600, 0.095, 164 + gj) : ramp_of(t, Stuff::moss, 0.640, 0.125, 146 + gj);
    k.ramps[kLeafGold] = ramp_of(t, Stuff::litter, 0.760, 0.135, 82 + gj);
    k.ramps[kLeafRust] = ramp_of(t, Stuff::litter, 0.620, 0.150, 50 + gj);
    k.ramps[kLeafBrown] = ramp_of(t, Stuff::litter, 0.500, 0.085, 42 + gj);
    k.ramps[kCapRed] = ramp_of(t, Stuff::bloom, 0.560, 0.175, 27 + gj);
    k.ramps[kMoss] = cold ? ramp_of(t, Stuff::moss, 0.560, 0.105, 152 + gj) : ramp_of(t, Stuff::moss, 0.580, 0.140, 132 + gj);
    k.ramps[kRoot] = ramp_of(t, Stuff::wood, 0.560, 0.072, 58 + gj);
    const Inks leaf = foliage_inks(t);
    for (int i = 0; i < 5; ++i) k.ramps[static_cast<std::size_t>(kLeaf + i)] = leaf.ramps[static_cast<std::size_t>(i)];
    k.ramps[kBark] = cold ? ramp_of(t, Stuff::wood, 0.450, 0.045, 40 + gj) : ramp_of(t, Stuff::wood, 0.470, 0.055, 55 + gj);
    k.ramps[kBarkPine] = cold ? ramp_of(t, Stuff::wood, 0.430, 0.065, 35 + gj) : ramp_of(t, Stuff::wood, 0.440, 0.070, 42 + gj);
    k.ramps[kBarkPale] = ramp_of(t, Stuff::wood, 0.600, 0.030, 70 + gj);
    k.ramps[kFruit] = ramp_of(t, Stuff::bloom, 0.580, 0.190, 25 + gj);
    const Inks snow = snow_inks(t);
    k.ramps[kSnow] = snow.ramps[0];
    k.ramps[kSnowShade] = snow.ramps[1];
    // The colours of plants that are no trees, each from a stuff the biome paints, so that a biome of its own (or one
    // from a seed, which turns every stuff by its scheme) paints them too: what glows takes the hue of the flowers,
    // lightened to a light (the accent of a generated biome's scheme); crystal that of the ice, pale and cool (the
    // hue of its water); the flesh of fungi that of the earth, pale (the hue of its soil); moss is the moss's.
    k.ramps[kGlow] = ramp_of(t, Stuff::bloom, 0.800, 0.165, 72 + gj);
    k.ramps[kCrystal] = ramp_of(t, Stuff::ice, 0.700, 0.085, 282 + 2 * gj, 1.25);
    k.ramps[kFlesh] = ramp_of(t, Stuff::earth, 0.760, 0.055, 60 + gj);
    return k;
}

Grid lump(int w, int h, FeatureRng r, int cuts) {
    struct Cut {
        double nx, ny, d;
    };
    std::vector<Cut> cut;
    for (int i = 0; i < cuts; ++i) {
        FeatureRng ri = r.fork(static_cast<uint64_t>(i));
        const double turn = ri.uniform();
        const double d = ri.range(0.62, 0.90);
        cut.push_back({detmath::cos_turns(turn), detmath::sin_turns(turn), d});
    }
    Grid g(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double u = (x + 0.5 - w * 0.5) / (w * 0.5), v = (y + 0.5 - h * 0.5) / (h * 0.5);
            bool in = u * u + v * v <= 1.0;
            for (const Cut& c : cut) in = in && u * c.nx + v * c.ny <= c.d;
            g.at(x, y) = in ? 1 : 0;
        }
    if (w >= 6 && h >= 4) g = life_like(g, life_rule("B5678/S45678"), 1, false);
    // one piece: the largest, and no holes (each row runs from its first cell to its last)
    const Labels pieces = label_pieces(g, false);
    std::vector<int> size(static_cast<std::size_t>(w) * h + 2, 0);
    for (const uint16_t l : pieces.v)
        if (Labels::region(l)) ++size[l];
    const int best = static_cast<int>(std::max_element(size.begin(), size.end()) - size.begin());
    for (int y = 0; y < h; ++y) {
        int first = w, last = -1;
        for (int x = 0; x < w; ++x)
            if (pieces.v[static_cast<std::size_t>(y) * w + x] == best) first = std::min(first, x), last = x;
        for (int x = 0; x < w; ++x) g.at(x, y) = x >= first && x <= last ? 1 : 0;
    }
    return g;
}

void add(const Scale& S, std::vector<Made>& out, const Sprite& s, const Inks& inks, const Tint& tint, const char* kind_name, int kind, uint8_t dresses, int radius, bool flat) {
    const Image whole = finish(S, s, inks, tint);
    int x0 = whole.width, y0 = whole.height, x1 = -1, y1 = -1;
    for (int y = 0; y < whole.height; ++y)
        for (int x = 0; x < whole.width; ++x)
            if (whole.pixel(x, y)[3] != 0) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    if (x1 < 0) return;  // nothing was drawn
    Made m;
    m.detail.kind = kind_name;
    m.detail.flat = flat;
    m.detail.image.resize(x1 - x0 + 3, y1 - y0 + 3);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) m.detail.image.set(x - x0 + 1, y - y0 + 1, whole.get(x, y));
    m.detail.foot_x = s.foot_x - x0 + 1;
    m.detail.foot_y = s.foot_y - y0 + 1;
    m.detail.suits = dresses;
    m.detail.radius = radius;
    m.kind = kind;
    m.dresses = dresses;
    m.radius = radius;
    out.push_back(std::move(m));
}

}  // namespace detail

// ============================================================== the set ==

struct DetailSet::Impl {
    View view;
    Tint tint;
    uint64_t seed;
    Scale S;
    std::vector<detail::Made> made;
    std::vector<Detail> details;
    // The plants that the biome of the set grows, and the table of its kinds: the small kinds of the view, then one
    // kind to a species (whose rule points into its record here).
    std::vector<FloraEntry> flora;
    std::vector<detail::KindRule> rules;
    std::vector<double> share;  // of each kind: how much of it the biome grows (1 for the small kinds)
};

DetailSet::DetailSet(View view, const Tint& tint, uint64_t seed, int tile) : impl_(new Impl{view, tint, seed, Scale{tile}, {}, {}, {}, {}, {}}) {
    const Inks inks = detail::inks(view, tint);
    if (view == View::top)
        detail::make_top(impl_->made, inks, tint, seed, impl_->S, building_detail::standing_view(0.0));
    else detail::make_side(impl_->made, inks, tint, seed, impl_->S);
    impl_->rules = view == View::top ? detail::kinds_top() : detail::kinds_side();
    impl_->share.assign(impl_->rules.size(), 1.0);
    impl_->flora = flora_of(tint);
    detail::make_flora(impl_->made, inks, tint, seed, impl_->S, view, impl_->flora, static_cast<int>(impl_->rules.size()));
    for (const FloraEntry& f : impl_->flora) {
        impl_->rules.push_back(detail::flora_rule(f.plant, view));
        impl_->share.push_back(f.share);
    }
    const std::vector<detail::KindRule>& rules = impl_->rules;
    for (detail::Made& m : impl_->made) {
        m.detail.hold = static_cast<Hold>(rules[static_cast<std::size_t>(m.kind)].hangs);
        impl_->details.push_back(m.detail);
    }
}

DetailSet::~DetailSet() = default;

View DetailSet::view() const { return impl_->view; }

int DetailSet::tile() const { return impl_->S.T; }

const std::vector<Detail>& DetailSet::details() const { return impl_->details; }

const std::vector<std::string>& detail_kinds() {
    static const std::vector<std::string> all = [] {
        // the small kinds top-down, the four known plants (see known_plants in flora.hpp), the small kinds of the side
        // view alone
        std::vector<std::string> out;
        for (const detail::KindRule& r : detail::kinds_top()) out.push_back(r.name);
        for (const std::string& plant : known_plants()) out.push_back(plant);
        for (const detail::KindRule& r : detail::kinds_side())
            if (std::find(out.begin(), out.end(), r.name) == out.end()) out.push_back(r.name);
        return out;
    }();
    return all;
}

std::vector<std::string> DetailSet::kinds() const {
    std::vector<std::string> out;
    for (const Detail& d : impl_->details)
        if (std::find(out.begin(), out.end(), d.kind) == out.end()) out.push_back(d.kind);
    return out;
}

void DetailSet::draw(Image& map, const std::vector<Placed>& placed) const {
    for (const Placed& p : placed) {
        const Detail& d = impl_->details[static_cast<std::size_t>(p.detail)];
        over_at(map, d.image, p.x - d.foot_x, p.y - d.foot_y);
    }
}

// ============================================================ scattering ==

namespace {

using detail::KindRule;
using detail::Made;

// (for 32-pixel tiles; in proportion for others)
const int kCell = 8;        // one candidate to a cell of this many pixels each way
const int kDriftCell = 96;  // the fields of drifts change over about this many pixels
const int kDepthCap = 48;
const int kThickTimes = 3;    // where a kind stands thick: this many times as many of it,
const int kThickWider = 480;  // and its drifts reach this much further down their field

// Side view: over a thing that grows under the open sky, the air is free so
// many pixels up from its foot (or up to the top of the map).
const int kSkyRows = 192;

uint64_t cell_hash(uint64_t seed, uint64_t what, int cx, int cy) {
    return mix64(seed ^ mix64(what ^ (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32 | static_cast<uint32_t>(cy))));
}

// A field of drifts: a smooth random value from 0 to 1024 at every pixel of
// the world, which changes over about P pixels.
int drift(uint64_t seed, int field, int wx, int wy, int P) {
    const int cx = floor_div(wx, P), cy = floor_div(wy, P), fx = wx - cx * P, fy = wy - cy * P;
    const auto corner = [&](int i, int j) {
        return static_cast<int64_t>(cell_hash(seed, salt("detail_drift") + static_cast<uint64_t>(field), cx + i, cy + j) % 1025);
    };
    const int64_t top = corner(0, 0) * (P - fx) + corner(1, 0) * fx, bottom = corner(0, 1) * (P - fx) + corner(1, 1) * fx;
    return static_cast<int>((top * (P - fy) + bottom * fy + P * P / 2) / (P * P));
}

// How much of a kind there is at a place, of 1024: all of it where its field
// of drifts lies above `low`, none where the field lies below.
int share(const KindRule& rule, int low, uint64_t seed, int wx, int wy, int P) {
    if (rule.drift < 0) return 1024;
    const int v = drift(seed, rule.drift, wx, wy, P);
    return v <= low ? 0 : std::min(1024, (v - low) * 32);
}

// How many more of a kind a style wants, by the family of things it is of:
// trees and bushes, boulders and stones, tall grass and flowers, dry grass,
// reeds and lily pads. (The others: as many as the biome has.) A plant is
// weighed by what it is, not by its name: a shrub with the bushes, a bearer
// of tiers with the conifers, the others with the trees.
double style_times(const Style& st, const KindRule& rule) {
    const std::string_view kind = rule.name;
    // (the mix of the trees: conifers and bushes against the trees that bear masses of leaves, about as many in all)
    if (rule.family == 2) return st.conifers == 1.0 ? st.trees : st.trees * detmath::exp2(0.6 * detmath::log2(st.conifers));
    if (rule.family == 3) return st.bushes == 1.0 ? st.trees : st.trees * detmath::exp2(0.6 * detmath::log2(st.bushes));
    if (rule.family == 1 && (st.conifers != 1.0 || st.bushes != 1.0))
        return st.trees * detmath::exp2(-0.45 * detmath::log2(st.conifers) - 0.45 * detmath::log2(st.bushes));
    if (rule.family != 0) return st.trees;
    if (kind == "boulder" || kind == "stone") return st.rocks;
    if (kind == "tall grass" || kind == "flowers" || kind == "tuft") return st.grasses;
    if (kind == "dry grass") return st.dry_grass;
    if (kind == "reeds" || kind == "lily pads") return st.water_plants;
    return 1.0;
}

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

struct Candidate {
    int x = 0, y = 0;  // on the grid
    int made = 0;
    int radius = 0;
    uint64_t rank = 0;
    bool flat = false;
    int kind = 0;
    int tall = 0;  // top-down: how far it stands up over its foot, in rows of the picture (0: it hides nothing)
};

// Do two candidates want the same room? They do if what they stand on
// overlaps; and, top-down, if one of them would stand before the other and
// hide it: a thing of another kind, as tall or taller, with its foot less
// than its height in front of the other's. (Tufts of one kind stand before
// each other and make a thicket.)
bool in_the_way(const Candidate& a, const Candidate& b) {
    const int64_t dx = a.x - b.x, dy = a.y - b.y, room = a.radius + b.radius;
    if (dx * dx + dy * dy < room * room) return true;
    if (a.flat || b.flat || a.kind == b.kind) return false;
    const Candidate& front = a.y >= b.y ? a : b;
    const Candidate& back = a.y >= b.y ? b : a;
    return front.tall >= back.tall && front.y - back.y < front.tall && (dx < 0 ? -dx : dx) < room;
}

// Of candidates that want the same room the one of the highest rank stays.
// Each is judged against the candidates around it alone, whether or not they
// stay themselves: what stands at a place depends on nothing far away.
std::vector<Candidate> thin(const std::vector<Candidate>& all, int cell) {
    if (all.empty()) return {};
    int reach = 0, tall = 0, x1 = 0, y1 = 0;
    for (const Candidate& c : all) reach = std::max(reach, c.radius), tall = std::max(tall, c.tall), x1 = std::max(x1, c.x), y1 = std::max(y1, c.y);
    const int box = std::max({cell, 2 * reach, tall});  // two candidates in boxes that do not touch are out of each other's way
    const int nx = x1 / box + 1, ny = y1 / box + 1;
    std::vector<std::vector<int>> boxes(static_cast<std::size_t>(nx) * ny);
    for (std::size_t i = 0; i < all.size(); ++i) boxes[static_cast<std::size_t>(all[i].y / box) * nx + all[i].x / box].push_back(static_cast<int>(i));
    std::vector<Candidate> out;
    for (std::size_t a = 0; a < all.size(); ++a) {
        bool stays = true;
        for (int by = std::max(0, all[a].y / box - 1); by <= std::min(ny - 1, all[a].y / box + 1) && stays; ++by)
            for (int bx = std::max(0, all[a].x / box - 1); bx <= std::min(nx - 1, all[a].x / box + 1) && stays; ++bx)
                for (const int b : boxes[static_cast<std::size_t>(by) * nx + bx]) {
                    const Candidate& other = all[static_cast<std::size_t>(b)];
                    if (static_cast<std::size_t>(b) == a || other.rank < all[a].rank || !in_the_way(all[a], other)) continue;
                    // (of two with the same rank, the one further up, then further left, stays)
                    if (other.rank > all[a].rank || other.y < all[a].y || (other.y == all[a].y && other.x < all[a].x)) {
                        stays = false;
                        break;
                    }
                }
        if (stays) out.push_back(all[a]);
    }
    return out;
}

// A full stand: where the plants that may stand at a place want more of it than the small things leave, each plant
// gets its part of what is left by its part of what is wanted, weighed by the room it takes. (A broad plant loses more
// of its candidates to the others in the way: the room it takes, against that of the others, is what it is weighed by,
// so that it ends with about its share of the plants of the stand.) The parts of the plants are `want` (0 where a
// kind does not apply there); `room` what the small things leave; `reach` the room each takes, in pixels. Where the
// plants want no more than the room, their parts stay as they are.
void share_the_stand(std::vector<int64_t>& want, const std::vector<int>& family, const std::vector<double>& reach, int64_t room) {
    int64_t plants = 0;
    double mean = 0;
    for (std::size_t k = 0; k < want.size(); ++k)
        if (family[k] != 0 && want[k] > 0) plants += want[k], mean += static_cast<double>(want[k]) * reach[k];
    if (plants <= room || room <= 0 || plants <= 0) return;
    mean /= static_cast<double>(plants);
    std::vector<double> weight(want.size(), 0.0);
    double total = 0;
    for (std::size_t k = 0; k < want.size(); ++k) {
        if (family[k] == 0 || want[k] <= 0) continue;
        // how much room it takes among the others, against what one of the mean takes
        double mine = 0, mid = 0;
        for (std::size_t b = 0; b < want.size(); ++b) {
            if (family[b] == 0 || want[b] <= 0) continue;
            const double w = static_cast<double>(want[b]);
            mine += w * (reach[k] + reach[b]) * (reach[k] + reach[b]);
            mid += w * (mean + reach[b]) * (mean + reach[b]);
        }
        weight[k] = static_cast<double>(want[k]) * (mid > 0 ? mine / mid : 1.0);
        total += weight[k];
    }
    for (std::size_t k = 0; k < want.size(); ++k)
        if (family[k] != 0 && want[k] > 0) want[k] = static_cast<int64_t>(static_cast<double>(room) * weight[k] / total);
}

std::vector<Placed> in_order(std::vector<Candidate> kept) {
    std::sort(kept.begin(), kept.end(), [](const Candidate& a, const Candidate& b) {
        if (a.flat != b.flat) return a.flat;
        if (a.y != b.y) return a.y < b.y;
        if (a.x != b.x) return a.x < b.x;
        return a.made < b.made;
    });
    std::vector<Placed> out;
    for (const Candidate& c : kept) out.push_back({c.made, c.x, c.y});
    return out;
}

}  // namespace

std::vector<Placed> DetailSet::scatter(const Grid& grounds, const std::vector<Ground>& stack, uint64_t seed, const ScatterOptions& o) const {
    const std::vector<Made>& made = impl_->made;
    const bool top = impl_->view == View::top;
    const std::vector<KindRule>& rules = impl_->rules;
    const int w = grounds.w, h = grounds.h;
    if (w == 0 || h == 0 || made.empty() || o.density <= 0.0) return {};
    // the things of each kind and dress
    std::vector<std::vector<int>> of(rules.size() * detail::kDressCount);
    for (std::size_t i = 0; i < made.size(); ++i)
        for (int d = 0; d < detail::kDressCount; ++d)
            if (made[i].dresses >> d & 1) of[static_cast<std::size_t>(made[i].kind) * detail::kDressCount + static_cast<std::size_t>(d)].push_back(static_cast<int>(i));
    const auto material = [&](int x, int y) -> std::string_view {
        const uint8_t g = grounds.v[static_cast<std::size_t>(y) * w + x];
        return g < stack.size() && stack[g].material ? std::string_view(stack[g].material->name) : std::string_view();
    };
    const auto is_air = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return false;
        const uint8_t g = grounds.v[static_cast<std::size_t>(y) * w + x];
        return g < stack.size() && stack[g].air;
    };
    const int scale = static_cast<int>(o.density * 1024.0 + 0.5);
    // lengths for the size of the tiles
    const Scale& S = impl_->S;
    const int cell = S.px(kCell), drift_cell = S.px(kDriftCell), depth_cap = S.px(kDepthCap);
    // How much of each kind the biome has, and how far its drifts reach. A
    // style that wants more of a kind makes its drifts thicker, and one that
    // wants fewer makes them thinner and puts them in fewer places: so most
    // of a map stays calm in every style. Where a kind stands thick (trees on
    // the floor of a forest) it is there in full measure. (A kind that has no
    // drifts: as many more or fewer as the style wants.)
    const Style& style = style_of(impl_->tint);
    std::vector<int> per_mille(rules.size()), low(rules.size()), thick_mille(rules.size());
    for (std::size_t k = 0; k < rules.size(); ++k) {
        Plenty plenty = plenty_of(impl_->tint, rules[k].name);
        plenty.times *= impl_->share[k];  // (a plant: its share of what the biome grows)
        const double times = style_times(style, rules[k]);
        // (a kind whose drifts are full already, tall grass, stays as it is: more of it would only fill their edges)
        const double thicker = times == 1.0 || rules[k].drift < 0 ? times
                               : (times > 1.0 && rules[k].per_mille * plenty.times >= 600 ? 1.0 : detmath::exp2(0.5 * detmath::log2(times)));
        per_mille[k] = std::min(1000, static_cast<int>(rules[k].per_mille * plenty.times * thicker + 0.5));
        thick_mille[k] = times == 1.0 ? std::min(1000, per_mille[k] * kThickTimes)
                                      : std::min(1000, static_cast<int>(rules[k].per_mille * plenty.times * times * kThickTimes + 0.5));
        low[k] = rules[k].drift_low - plenty.wider;
        if (times < 1.0 && rules[k].drift >= 0) low[k] += static_cast<int>(std::lround(-80 * detmath::log2(times)));
    }
    std::vector<Candidate> all;
    // (the plants of a full stand: their families, and the room the things of each take, by dress)
    std::vector<int> family(rules.size(), 0);
    std::vector<double> reach(rules.size() * detail::kDressCount, 0.0);
    for (std::size_t k = 0; k < rules.size(); ++k) {
        family[k] = rules[k].family;
        for (int d = 0; d < detail::kDressCount; ++d) {
            const std::vector<int>& things = of[k * detail::kDressCount + static_cast<std::size_t>(d)];
            double sum = 0;
            for (const int i : things) sum += made[static_cast<std::size_t>(i)].radius;
            reach[k * detail::kDressCount + static_cast<std::size_t>(d)] = things.empty() ? 0.0 : sum / static_cast<double>(things.size());
        }
    }
    std::vector<int64_t> want(rules.size(), 0);
    std::vector<double> reach_here(rules.size(), 0.0);
    const int64_t kRoom = 1000LL * 1024 * 1024;

    if (top) {
        // Two grounds are one for a thing that stands on them if they are of one
        // material and stand equally high. How deep in its ground every pixel
        // lies: 1 beside another ground, and so on up to a cap.
        std::vector<int> cls(stack.size(), 0);
        for (std::size_t g = 0; g < stack.size(); ++g) {
            cls[g] = static_cast<int>(g);
            for (std::size_t f = 0; f < g; ++f)
                if (stack[f].material == stack[g].material && stack[f].raised == stack[g].raised) {
                    cls[g] = cls[f];
                    break;
                }
        }
        const auto cls_at = [&](int x, int y) {
            const uint8_t g = grounds.v[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)];
            return g < stack.size() ? cls[g] : -1;
        };
        Grid depth(w, h, static_cast<uint8_t>(depth_cap));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int me = cls_at(x, y);
                bool edge = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) edge = edge || cls_at(x + dx, y + dy) != me;
                if (edge) depth.at(x, y) = 1;
            }
        const auto relax = [&](int x, int y, int dx, int dy) {
            if (x + dx < 0 || y + dy < 0 || x + dx >= w || y + dy >= h) return;
            const int via = depth.v[static_cast<std::size_t>(y + dy) * w + x + dx] + 1;
            uint8_t& d = depth.v[static_cast<std::size_t>(y) * w + x];
            if (via < d) d = static_cast<uint8_t>(via);
        };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) relax(x, y, -1, 0), relax(x, y, -1, -1), relax(x, y, 0, -1), relax(x, y, 1, -1);
        for (int y = h - 1; y >= 0; --y)
            for (int x = w - 1; x >= 0; --x) relax(x, y, 1, 0), relax(x, y, 1, 1), relax(x, y, 0, 1), relax(x, y, -1, 1);

        const int cx0 = floor_div(o.origin_x, cell), cy0 = floor_div(o.origin_y, cell);
        const int cx1 = floor_div(o.origin_x + w - 1, cell), cy1 = floor_div(o.origin_y + h - 1, cell);
        for (int cy = cy0; cy <= cy1; ++cy)
            for (int cx = cx0; cx <= cx1; ++cx) {
                const uint64_t hash = cell_hash(seed, salt("detail_top"), cx, cy);
                const int wx = cx * cell + static_cast<int>(hash % static_cast<uint64_t>(cell)), wy = cy * cell + static_cast<int>((hash >> 3) % static_cast<uint64_t>(cell));
                const int x = wx - o.origin_x, y = wy - o.origin_y;
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                const std::string_view on = material(x, y);
                const int deep = depth.v[static_cast<std::size_t>(y) * w + x];
                const detail::Dress dress = on == "grass" ? detail::kInGrass : (on == "water" ? detail::kInWater : (on == "snow" ? detail::kInSnow : detail::kBare));
                const int64_t lot = static_cast<int64_t>((hash >> 8) % 1000) * 1024 * 1024;
                // what each kind wants of the place (and, where the plants want more than is left, their shares of it)
                int64_t small = 0;
                for (std::size_t k = 0; k < rules.size(); ++k) {
                    const KindRule& rule = rules[k];
                    want[k] = 0;
                    if (!listed(rule.on, on) || deep < S.px(rule.inside_min) || (rule.inside_max > 0 && deep > S.px(rule.inside_max))) continue;
                    if (of[k * detail::kDressCount + dress].empty()) continue;
                    const bool thick = listed(rule.thick, on);
                    const int most = thick ? thick_mille[k] : per_mille[k];
                    want[k] = static_cast<int64_t>(most) * scale * share(rule, thick ? low[k] - kThickWider : low[k], seed, wx, wy, drift_cell);
                    if (rule.family == 0) small += want[k];
                    reach_here[k] = reach[k * detail::kDressCount + dress];
                }
                share_the_stand(want, family, reach_here, kRoom - small);
                int64_t sum = 0;
                for (std::size_t k = 0; k < rules.size(); ++k) {
                    const KindRule& rule = rules[k];
                    if (!listed(rule.on, on) || deep < S.px(rule.inside_min) || (rule.inside_max > 0 && deep > S.px(rule.inside_max))) continue;
                    const std::vector<int>& choice = of[k * detail::kDressCount + dress];
                    if (choice.empty()) continue;
                    sum += want[k];
                    if (lot >= sum) continue;
                    const int which = choice[static_cast<std::size_t>((hash >> 24) % choice.size())];
                    // room for what it stands on (but a kind that keeps to the border of its ground stands where it is put)
                    if (rule.inside_min >= 4 && deep < std::min(made[static_cast<std::size_t>(which)].radius + S.px(2), depth_cap)) break;
                    const Made& m = made[static_cast<std::size_t>(which)];
                    all.push_back({x, y, which, m.radius, (static_cast<uint64_t>(rule.order) << 40) | (hash >> 24), m.detail.flat, m.kind, m.detail.flat ? 0 : m.detail.foot_y});
                    break;
                }
            }
    } else {
        // Side view: things stand on floors, hang from ceilings, and hang over
        // the edges of floors. A candidate looks for the surfaces in its column
        // of its cell, and for the first edge in its cell.
        const auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && !is_air(x, y); };
        const auto lottery = [&](int x, int y, int wx, int wy, int hangs, uint64_t pick, int side) {
            const std::string_view on = material(x, y);
            const int64_t lot = static_cast<int64_t>((pick >> 8) % 1000) * 1024 * 1024;
            // (as top-down: where the plants want more of the place than is left, each has its share of it)
            const std::size_t dress = hangs == 0 && on == "soil" ? detail::kInGrass : detail::kBare;
            int64_t small = 0;
            for (std::size_t k = 0; k < rules.size(); ++k) {
                const KindRule& rule = rules[k];
                want[k] = 0;
                if (rule.hangs != hangs || !listed(rule.on, on) || of[k * detail::kDressCount + dress].empty()) continue;
                want[k] = static_cast<int64_t>(per_mille[k]) * scale * share(rule, low[k], seed, wx, wy, drift_cell);
                if (rule.family == 0) small += want[k];
                reach_here[k] = reach[k * detail::kDressCount + dress];
            }
            share_the_stand(want, family, reach_here, kRoom - small);
            int64_t sum = 0;
            for (std::size_t k = 0; k < rules.size(); ++k) {
                const KindRule& rule = rules[k];
                if (rule.hangs != hangs || !listed(rule.on, on)) continue;
                // (what stands on soil stands in its turf)
                const std::vector<int>& choice = of[k * detail::kDressCount + dress];
                if (choice.empty()) continue;
                sum += want[k];
                if (lot >= sum) continue;
                const int which = choice[static_cast<std::size_t>((pick >> 24) % choice.size())];
                const Made& m = made[static_cast<std::size_t>(which)];
                bool fits = true;
                int px = x;
                if (hangs == 2) {
                    // over an edge: it hangs in the air beside the wall, all its length
                    px = x + side;
                    const int reach = m.detail.image.height - m.detail.foot_y;
                    for (int d = 0; d <= reach && fits; d += 2) fits = is_air(px, y + d) && is_air(px + side, y + d);
                } else {
                    // Room: the surface runs on about level to both sides of the foot, and the
                    // air before it is free as far as the thing reaches.
                    const int out = hangs ? 1 : -1;  // the way from the surface into the air
                    const int reach = hangs ? m.detail.image.height - m.detail.foot_y : m.detail.foot_y;
                    const int slack = S.px(hangs ? 3 : 2);  // (what hangs is rooted deeper)
                    for (int dx = -m.radius; dx <= m.radius && fits; ++dx) {
                        bool level = false;
                        for (int dy = -slack; dy <= slack && !level; ++dy) level = solid(x + dx, y + dy) && is_air(x + dx, y + dy + out);
                        fits = level;
                        for (int d = slack + 2; d <= reach && fits; d += 2) fits = is_air(x + dx, y + out * d);
                    }
                    if (rule.sky)
                        for (int d = reach + 2; d <= S.px(kSkyRows) && y - d >= 0 && fits; d += 2) fits = is_air(x, y - d);
                }
                if (fits) all.push_back({px, y, which, m.radius, (static_cast<uint64_t>(rule.order) << 40) | (pick >> 24), false, m.kind, 0});
                return;
            }
        };
        const int cx0 = floor_div(o.origin_x, cell), cy0 = floor_div(o.origin_y, cell);
        const int cx1 = floor_div(o.origin_x + w - 1, cell), cy1 = floor_div(o.origin_y + h - 1, cell);
        for (int cy = cy0; cy <= cy1; ++cy)
            for (int cx = cx0; cx <= cx1; ++cx) {
                const uint64_t hash = cell_hash(seed, salt("detail_side"), cx, cy);
                const int wx = cx * cell + static_cast<int>(hash % static_cast<uint64_t>(cell));
                const int x = wx - o.origin_x;
                bool edge = false;
                for (int row = 0; row < cell; ++row) {
                    const int wy = cy * cell + row, y = wy - o.origin_y;
                    if (y < 0 || y >= h) continue;
                    if (x >= 0 && x < w && solid(x, y)) {
                        if (is_air(x, y - 1)) lottery(x, y, wx, wy, 0, mix64(hash ^ 0x7374616EULL), 0);
                        if (is_air(x, y + 1)) lottery(x, y, wx, wy, 1, mix64(hash ^ 0x68616E67ULL), 0);
                    }
                    // an edge: the floor ends and the air goes on down beside it
                    for (int col = 0; col < cell && !edge; ++col) {
                        const int ex = cx * cell + col - o.origin_x;
                        if (!solid(ex, y) || !is_air(ex, y - 1)) continue;
                        for (int side = -1; side <= 1 && !edge; side += 2) {
                            if (!is_air(ex + side, y) || !is_air(ex + side, y + S.px(6)) || !is_air(ex + side, y - 1)) continue;
                            edge = true;
                            lottery(ex, y, cx * cell + col, wy, 2, mix64(hash ^ 0x65646765ULL), side);
                        }
                    }
                }
            }
    }
    return in_order(thin(all, cell));
}

}  // namespace spritegen::tiles
